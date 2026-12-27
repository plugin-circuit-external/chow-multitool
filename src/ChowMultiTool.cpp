#include "ChowMultiTool.h"
#if ! CHOWMULTITOOL_HEADLESS
#include "gui/PluginEditor.h"
#endif
#include "state/presets/PresetManager.h"

namespace
{
const juce::String logFileSubDir = "ChowdhuryDSP/ChowMultiTool/Logs";
const juce::String logFileNameRoot = "ChowMultiTool_Log_";

/** One sample that is no finite number, or a huge one, would stay in the filters and silence the plugin from then on. */
void sanitiseInput (juce::AudioBuffer<float>& buffer, int numChannels)
{
    constexpr auto limit = 1.0e5f; // 100 dBFS
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* data = buffer.getWritePointer (ch);
        for (int n = 0; n < buffer.getNumSamples(); ++n)
            data[n] = std::isfinite (data[n]) ? juce::jlimit (-limit, limit, data[n]) : 0.0f;
    }
}

bool isFinite (const juce::AudioBuffer<float>& buffer)
{
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        for (int n = 0; n < buffer.getNumSamples(); ++n)
            if (! std::isfinite (buffer.getSample (ch, n)))
                return false;
    return true;
}
} // namespace

ChowMultiTool::ChowMultiTool() : chowdsp::PluginBase<State> (&undoManager, createBusLayout())
#if ! JUCE_WASM
    , logger (logFileSubDir, logFileNameRoot)
#endif
{
#if ! JUCE_WASM
    juce::Logger::writeToLog (chowdsp::PluginDiagnosticInfo::getDiagnosticsString (*this));
#endif
    pluginSettings->initialise (settingsFilePath);

    presetManager = std::make_unique<state::presets::PresetManager> (*this);
    programAdaptor = std::make_unique<chowdsp::presets::frontend::PresetsProgramAdapter> (presetManager);

#if HAS_CLAP_JUCE_EXTENSIONS
    presetManager->clapPresetLoadedBroadcaster.connect (
        [this] (uint32_t location_kind,
                const char* location,
                const char* load_key)
        {
            reportPresetLoaded (location_kind, location, load_key);
        });
#endif
}

juce::AudioProcessor::BusesProperties ChowMultiTool::createBusLayout()
{
    return BusesProperties()
        .withInput ("Main", juce::AudioChannelSet::stereo(), true)
        .withOutput ("Main", juce::AudioChannelSet::stereo(), true)
        .withOutput ("Band-Split (Low)", juce::AudioChannelSet::stereo(), true)
        .withOutput ("Band-Split (Mid)", juce::AudioChannelSet::stereo(), true)
        .withOutput ("Band-Split (High)", juce::AudioChannelSet::stereo(), true)
        .withOutput ("Band-Split (LowMid", juce::AudioChannelSet::stereo(), true)
        .withOutput ("Band-Split (HighMid", juce::AudioChannelSet::stereo(), true);
}

bool ChowMultiTool::isBusesLayoutSupported (const BusesLayout& layout) const
{
    const auto mainInputLayout = layout.getMainInputChannelSet();
    if (mainInputLayout.isDisabled() || mainInputLayout.isDiscreteLayout())
        return false;

    for (const auto& bus : layout.outputBuses)
    {
        if (bus.isDiscreteLayout() || bus.isDisabled())
            return false;
    }

    return true;
}

void ChowMultiTool::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    processor.prepare ({ sampleRate, (uint32_t) samplesPerBlock, (uint32_t) getMainBusNumInputChannels() });
}

void ChowMultiTool::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiBuffer)
{
    juce::ScopedNoDenormals noDenormals;

    state.getParameterListeners().callAudioThreadBroadcasters();

    sanitiseInput (buffer, getMainBusNumInputChannels());
    processor.processBlock (buffer, midiBuffer);

    // a waveshaper curve can reach any value, and what overflows would stay in the filters
    if (! isFinite (buffer))
        processor.reset();

    chowdsp::BufferMath::sanitizeBuffer (buffer);
}

void ChowMultiTool::setStateInformation (const void* data, int sizeInBytes)
{
    juce::MemoryBlock previousState;
    getStateInformation (previousState);
    try
    {
        chowdsp::PluginBase<State>::setStateInformation (data, sizeInBytes);
    }
    catch (const std::exception&) // a damaged state changes nothing
    {
        chowdsp::PluginBase<State>::setStateInformation (previousState.getData(), (int) previousState.getSize());
    }
}

juce::AudioProcessorEditor* ChowMultiTool::createEditor()
{
#if CHOWMULTITOOL_HEADLESS
    return nullptr;
#else
    return new gui::PluginEditor { *this };
#endif
}

#if HAS_CLAP_JUCE_EXTENSIONS
bool ChowMultiTool::remoteControlsPageFill (uint32_t pageIndex,
                                            juce::String& sectionName,
                                            uint32_t& pageID,
                                            juce::String& pageName,
                                            std::array<juce::AudioProcessorParameter*, CLAP_REMOTE_CONTROLS_COUNT>& params) noexcept
{
    remoteControls.pageFill (pageIndex, sectionName, pageID, pageName, params);
    return true;
}
#endif

// This creates new instances of the plugin
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ChowMultiTool();
}

#if HAS_CLAP_JUCE_EXTENSIONS
#include "state/presets/PresetDiscovery.h"

// bool BYOD::presetLoadFromLocation (uint32_t location_kind, const char* location, const char* load_key) noexcept
// {
//     return preset_discovery::presetLoadFromLocation (*presetManager, location_kind, location, load_key);
// }

static const clap_preset_discovery_factory chowmultitool_preset_discovery_factory {
    .count = state::presets::discovery::count,
    .get_descriptor = state::presets::discovery::get_descriptor,
    .create = state::presets::discovery::create,
};

const void* JUCE_CALLTYPE clapJuceExtensionCustomFactory (const char* factory_id)
{
    if (strcmp (factory_id, CLAP_PRESET_DISCOVERY_FACTORY_ID) == 0
        || strcmp (factory_id, CLAP_PRESET_DISCOVERY_FACTORY_ID_COMPAT) == 0)
    {
        return &chowmultitool_preset_discovery_factory;
    }
    return nullptr;
}
#endif
