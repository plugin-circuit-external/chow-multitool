/*
    ChowMultiTool's editor as ui.wasm.

    The original editor runs on the original's processor, which never processes audio here. The kit's bridge carries the
    parameters and states. The rest is the glue in this file, see sync.h: the user's presets, what the state has beside
    parameters, and the input of the spectrum analysers.

    The exports at the end are called from webclap-ui.js.
*/

#include <emscripten.h>

#include <wclap_juce/editor.h>
#include <wclap_juce/editor_bridge.h>

#include "WebFonts.h"
#include "sync.h"

EM_JS (void, wclap_js_send, (const void* data, int size), {
    const host = Module["webclapHost"];
    if (host && host.send)
        host.send (HEAPU8.slice (data, data + size));
});

namespace
{
using namespace multitool_sync;

void sendToHost (const void* data, size_t size) { wclap_js_send (data, (int) size); }

struct App final
{
    explicit App (double ratio) : pixelRatio (ratio) {}

    void start()
    {
        plugin = std::make_unique<ChowMultiTool>();
        prepareAnalysers (48000.0); // until the module's rate comes

        bridge = std::make_unique<juce::webclap::ProcessorBridge> (*plugin, sendToHost);
        bridge->onPluginFrame = [this] (auto type, const auto* payload, auto size)
        { receivePluginFrame (type, payload, size); };
        bridge->sendStateChange = []
        { return true; }; // kValues carries them

        for (auto* value : plugin->getState().nonParams.getStateValues())
            listeners += { value->changeBroadcaster.connect ([this, value]
                                                             { changedValues.addIfNotAlreadyThere (value); }) };
        bridge->sendHello();
    }

    void receive (const juce::uint8* data, size_t size)
    {
        bridge->receive (data, size);

        // What a state from the module has changed here is no news for it
        if (size > 0 && (data[0] == juce::webclap::protocol::state || data[0] == juce::webclap::protocol::snapshot))
            changedValues.clear();
    }

    int frame (double timeMs)
    {
        if (startTime < 0)
            startTime = timeMs;

        // It reads its size when it is made. Without an answer from the module after a second, it shows the defaults
        if (editor == nullptr && ((bridge->getSnapshotsReceived() > 0 && filesReceived) || timeMs - startTime > 1000.0))
            createEditor();

        const auto changed = juce::webclap::tick (timeMs);

        if (editor != nullptr)
            followSize();
        files.sendChanges ([this] (const auto& f)
                           { bridge->sendPluginFrame (kFile, f.data(), f.size()); },
                           4 << 20);
        sendValues(); // before the parameters: a preset sets these, too
        bridge->flush();
        return changed ? (int) juce::webclap::getDirtyRects().size() : 0;
    }

    std::unique_ptr<ChowMultiTool> plugin;
    std::unique_ptr<juce::webclap::ProcessorBridge> bridge;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    double pixelRatio;

private:
    void createEditor()
    {
        editor.reset (plugin->createEditorIfNeeded());
        editor->setTopLeftPosition (0, 0);
        lastSize = editor->getLocalBounds().getBottomRight();
        isLate = bridge->getSnapshotsReceived() == 0;
        juce::webclap::setDesktop (lastSize.x, lastSize.y, pixelRatio);

        editor->addToDesktop (0);
        editor->setVisible (true);
        bridge->sendResize (lastSize.x, lastSize.y);
    }

    void followSize()
    {
        // The module's size comes after the editor was made if the host starts it late
        if (isLate && bridge->getSnapshotsReceived() > 0)
        {
            isLate = false;
            const auto size = plugin->getState().nonParams.editorBounds.get();
            editor->setSize (size.x, size.y);
        }

        const auto size = editor->getLocalBounds().getBottomRight();
        if (size == lastSize)
            return;

        lastSize = size;
        bridge->sendResize (size.x, size.y);
    }

    void sendValues()
    {
        if (changedValues.isEmpty())
            return;

        auto list = nlohmann::json::array();
        for (const auto presetsTurn : { true, false }) // it sets the others
            for (auto* value : changedValues)
                if ((dynamic_cast<chowdsp::presets::PresetState*> (value) != nullptr) == presetsTurn)
                    value->serialize (list);
        changedValues.clear();

        const auto text = list.dump();
        bridge->sendPluginFrame (kValues, text.data(), text.size());
    }

    void receivePluginFrame (juce::uint8 type, const juce::uint8* payload, size_t size)
    {
        if (type == kFile)
        {
            files.receive (payload, size);
        }
        else if (type == kFiles)
        {
            filesReceived = true;
            juce::PopupMenu::dismissAllActiveMenus(); // it points to the presets it was made from
            plugin->getPresetManager().loadUserPresetsFromFolder (getPresetFolder());
        }
        else if (double rate = 0; type == kAudio && size == sizeof (rate))
        {
            std::memcpy (&rate, payload, size);
            if (rate >= 1000.0 && rate <= 1.0e6)
                prepareAnalysers (rate);
        }
        else if (juce::uint32 number = 0; type == kSpectrum && size > sizeof (number) && size % sizeof (float) == 0)
        {
            std::memcpy (&number, payload, sizeof (number));
            samples.setSize (1, (int) (size / sizeof (float)) - 1, false, false, true);
            std::memcpy (samples.getWritePointer (0), payload + sizeof (number), size - sizeof (number));
            forEachAnalyser (*plugin, [&] (juce::uint32 i, auto& task)
                             {
                                 if (i != number)
                                     return;
                                 for (int start = 0; start < samples.getNumSamples(); start += blockSize)
                                 {
                                     const auto numSamples = juce::jmin (blockSize, samples.getNumSamples() - start);
                                     task.pushSamples (0, samples.getReadPointer (0, start), numSamples);
                                 } });
        }
    }

    /** All that prepareToPlay does for the editor. */
    void prepareAnalysers (double sampleRate)
    {
        plugin->setRateAndBufferSizeDetails (sampleRate, blockSize);
        forEachAnalyser (*plugin, [&] (juce::uint32, auto& task)
                         { task.prepare (sampleRate, blockSize, 1); }); // the module sends the sum of the channels
    }

    static constexpr int blockSize = 512;
    wclap_juce::FileSync files { getPresetFolder() };
    chowdsp::ScopedCallbackList listeners;
    juce::Array<chowdsp::StateValueBase*> changedValues;
    juce::AudioBuffer<float> samples;
    juce::Point<int> lastSize;
    bool filesReceived = false, isLate = false;
    double startTime = -1.0;
};

std::unique_ptr<juce::ScopedJuceInitialiser_GUI> juceInitialiser;
App* app = nullptr;
} // namespace

extern "C"
{
    EMSCRIPTEN_KEEPALIVE void wclap_ui_set_screen (int width, int height)
    {
        juce::webclap::setScreenSize (width, height);
    }

    EMSCRIPTEN_KEEPALIVE int wclap_ui_init (double pixelRatio)
    {
        if (app != nullptr)
            return 1;

        juce::webclap::registerFont (WebFonts::DejaVuSans_ttf, (size_t) WebFonts::DejaVuSans_ttfSize, true);
        juce::webclap::registerFont (WebFonts::DejaVuSansBold_ttf, (size_t) WebFonts::DejaVuSansBold_ttfSize);
        juce::webclap::setDesktop (16, 16, pixelRatio);

        juceInitialiser = std::make_unique<juce::ScopedJuceInitialiser_GUI>();
        app = new App (pixelRatio);
        app->start();
        return 1;
    }

    /** Returns the number of dirty rectangles to copy to the canvas. */
    EMSCRIPTEN_KEEPALIVE int wclap_ui_frame (double timeMs) { return app != nullptr ? app->frame (timeMs) : 0; }

    EMSCRIPTEN_KEEPALIVE void wclap_ui_set_desktop (int width, int height, double pixelRatio)
    {
        if (app != nullptr)
            app->pixelRatio = pixelRatio;

        juce::webclap::setDesktop (width, height, pixelRatio);
    }

    EMSCRIPTEN_KEEPALIVE const uint8_t* wclap_ui_framebuffer() { return juce::webclap::getFramebuffer(); }
    EMSCRIPTEN_KEEPALIVE int wclap_ui_framebuffer_width() { return juce::webclap::getFramebufferWidth(); }
    EMSCRIPTEN_KEEPALIVE int wclap_ui_framebuffer_height() { return juce::webclap::getFramebufferHeight(); }

    /** x, y, width, height per rectangle, physical pixels. */
    EMSCRIPTEN_KEEPALIVE const int* wclap_ui_dirty_rects()
    {
        return reinterpret_cast<const int*> (juce::webclap::getDirtyRects().data());
    }

    EMSCRIPTEN_KEEPALIVE void wclap_ui_mouse (int type, float x, float y, int buttons, int modifiers)
    {
        juce::webclap::mouse ((juce::webclap::MouseEventType) type, x, y, buttons, modifiers);
    }

    EMSCRIPTEN_KEEPALIVE int wclap_ui_wheel (float x, float y, float deltaX, float deltaY, int isSmooth, int modifiers)
    {
        return juce::webclap::wheel (x, y, deltaX, deltaY, isSmooth != 0, modifiers) ? 1 : 0;
    }

    EMSCRIPTEN_KEEPALIVE int wclap_ui_key (int isDown, int keyCode, int textCharacter, int modifiers)
    {
        return juce::webclap::key (isDown != 0, keyCode, (juce::juce_wchar) textCharacter, modifiers) ? 1 : 0;
    }

    EMSCRIPTEN_KEEPALIVE void wclap_ui_focus (int hasFocus) { juce::webclap::focus (hasFocus != 0); }

    EMSCRIPTEN_KEEPALIVE void wclap_ui_clipboard (const char* utf8)
    {
        juce::webclap::setClipboardText (juce::String::fromUTF8 (utf8));
    }

    /** A protocol frame from the DSP side (relayed by the host). */
    EMSCRIPTEN_KEEPALIVE void wclap_ui_receive (const uint8_t* data, int size)
    {
        if (app != nullptr)
            app->receive (data, (size_t) size);
    }

    /** Parameter list as JSON, for test hosts that have no DSP module to ask. Not part of the protocol. */
    EMSCRIPTEN_KEEPALIVE const char* wclap_ui_describe()
    {
        static std::string json;

        if (app == nullptr)
            return "[]";

        juce::Array<juce::var> list;

        for (auto* parameter : app->plugin->getParameters())
        {
            auto* object = new juce::DynamicObject();
            object->setProperty ("id", (juce::int64) juce::webclap::ProcessorBridge::clapIdFor (*parameter));
            object->setProperty ("name", parameter->getName (64));
            object->setProperty ("value", parameter->getValue());
            object->setProperty ("text", parameter->getCurrentValueAsText());
            list.add (juce::var (object));
        }

        json = juce::JSON::toString (juce::var (list), true).toStdString();
        return json.c_str();
    }

    /** Display text for a normalised value, for the same test hosts. */
    EMSCRIPTEN_KEEPALIVE const char* wclap_ui_value_text (uint32_t clapId, double value)
    {
        static std::string text;

        if (app == nullptr)
            return "";

        if (auto* parameter = app->bridge->findParameter (clapId))
            text = parameter->getText ((float) value, 32).toStdString();
        else
            text.clear();

        return text.c_str();
    }
}
