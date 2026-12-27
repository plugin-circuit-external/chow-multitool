#pragma once

#include "dsp/MultiToolProcessor.h"
#include "state/PluginRemoteControls.h"
#include "state/PluginState.h"

class ChowMultiTool : public chowdsp::PluginBase<State>
{
public:
    ChowMultiTool();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override { processor.reset(); }
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiBuffer) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    void processAudioBlock (juce::AudioBuffer<float>&) override {}
    bool isBusesLayoutSupported (const BusesLayout& layout) const override;
    bool acceptsMidi() const override { return true; }
    dsp::MultiToolProcessor& getProcessor() { return processor; }

    juce::AudioProcessorEditor* createEditor() override;
#if JUCE_WASM
    juce::String getWrapperTypeString() const override { return "CLAP"; } // what the start page shows. JUCE doesn't know this format
#endif

#if HAS_CLAP_JUCE_EXTENSIONS
    // CLAP extensions
    bool supportsRemoteControls() const noexcept override { return true; }
    uint32_t remoteControlsPageCount() noexcept override { return (uint32_t) remoteControls.getNumPages(); }
    bool remoteControlsPageFill (uint32_t pageIndex,
                                 juce::String& sectionName,
                                 uint32_t& pageID,
                                 juce::String& pageName,
                                 std::array<juce::AudioProcessorParameter*, CLAP_REMOTE_CONTROLS_COUNT>& params) noexcept override;
#endif

private:
    static BusesProperties createBusLayout();

#if ! JUCE_WASM
    chowdsp::PluginLogger logger;
#endif
    chowdsp::SharedPluginSettings pluginSettings;

    dsp::MultiToolProcessor processor { *this, state };
#if HAS_CLAP_JUCE_EXTENSIONS
    state::RemoteControlsHelper remoteControls { state, state.params, this };
#endif

    juce::UndoManager undoManager { 500000 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChowMultiTool)
};
