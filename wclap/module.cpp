/*
    ChowMultiTool as module.wasm: the original's processor, wrapped by the kit's plugin.cpp. CHOWMULTITOOL_HEADLESS leaves out the
    editor, which is ui.wasm (editor.cpp). sync.h lists what the two exchange beside parameters and states.
*/

#include "sync.h"

#include <wclap_juce/plugin.h>

#include <clap/plugin-features.h>

namespace
{
using namespace multitool_sync;

/** Runs on the main thread, while the audio thread may be processing. */
struct Page final : wclap_juce::PageExtension
{
    void receive (juce::AudioProcessor& processor, std::uint8_t type, const void* payload, std::size_t size) override
    {
        if (type == kFile)
            files.receive (payload, size);
        else if (type == kValues)
            pageEditedState = setValues (static_cast<ChowMultiTool&> (processor), payload, size);
    }

    void opened() override
    {
        files.forget();
        justOpened = sendingFiles = true;
    }

    void update (juce::AudioProcessor& processor, const Sender& send) override
    {
        auto& plugin = static_cast<ChowMultiTool&> (processor);

        if (sendingFiles && files.sendChanges ([&] (const auto& frame)
                                               { send (kFile, frame.data(), frame.size()); },
                                               1 << 20))
        {
            sendingFiles = false;
            send (kFiles, nullptr, 0);
        }

        if (const auto rate = plugin.getSampleRate(); rate > 0.0 && (justOpened || ! juce::exactlyEqual (rate, sentRate)))
        {
            sentRate = rate;
            send (kAudio, &rate, sizeof (rate));
        }

        auto& state = plugin.getState().nonParams;
        for (auto* isEditorOpen : { &state.eqExtraState->isEditorOpen, &state.analogEqExtraState->isEditorOpen, &state.brickwallExtraState->isEditorOpen, &state.svfExtraState->isEditorOpen, &state.bandSplitterExtraState->isEditorOpen })
            isEditorOpen->store (true);

        forEachAnalyser (plugin, [&] (juce::uint32 number, auto& task)
                         {
                             task.read (samples);
                             if (samples.empty() || justOpened)
                                 return;
                             frame.resize (sizeof (number) + samples.size() * sizeof (float));
                             std::memcpy (frame.data(), &number, sizeof (number));
                             std::memcpy (frame.data() + sizeof (number), samples.data(), samples.size() * sizeof (float));
                             send (kSpectrum, frame.data(), frame.size()); });
        justOpened = false;
    }

private:
    static bool setValues (ChowMultiTool& plugin, const void* payload, std::size_t size)
    {
        try
        {
            const auto text = static_cast<const char*> (payload);
            const auto list = nlohmann::json::parse (text, text + size);
            for (size_t i = 0; i + 1 < list.size(); i += 2)
                for (auto* value : plugin.getState().nonParams.getStateValues())
                    if (list[i] == std::string (value->name))
                        value->deserialize (list[i + 1]);
            return true;
        }
        catch (const std::exception&) // not from our page
        {
            return false;
        }
    }

    wclap_juce::FileSync files { getPresetFolder() };
    std::vector<float> samples;
    std::vector<char> frame;
    double sentRate = 0.0;
    bool justOpened = false, sendingFiles = false;
};
} // namespace

std::unique_ptr<wclap_juce::PageExtension> wclap_juce::createPageExtension() { return std::make_unique<Page>(); }

const wclap_juce::PluginInfo& wclap_juce::getPluginInfo()
{
    static const char* const features[] = { CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, nullptr }; // the original's

    static const PluginInfo info {
        "org.chowdsp.ChowMultiTool",
        "ChowMultiTool",
        "chowdsp",
        "https://github.com/Chowdhury-DSP/ChowMultiTool",
        JucePlugin_VersionString,
        "Equalisers, waveshaper, signal generator, band splitter, brickwall and state variable filter in one plugin",
        features,
        "/ui/index.html",
        750,
        500
    };

    return info;
}
