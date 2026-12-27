/*
    What the editor (ui.wasm) and the engine (module.wasm) exchange beside parameters, and states. Both sides hold
    a ChowMultiTool. The editor's never plays: it is what the editor edits and shows.

        file     both           a preset of the user, see wclap_juce/file_sync.h. To the module when one is saved, loaded from a
                                file or deleted; back when a page opens
        files    module -> UI   empty: those were all of them
        values   UI -> module   what the state has beside parameters and what changed of it: curves of the waveshaper, preset, ...
                                JSON as in the state: [name, value, name, value, ...]
        audio    module -> UI   f64: the sample rate, when it changes
        spectrum module -> UI   u32 number of the analyser (forEachAnalyser), f32...: its samples since the last frame

    Everything here runs on the main thread.
*/

#pragma once

#include "ChowMultiTool.h"
#include "state/presets/PresetManager.h"

#include <wclap_juce/file_sync.h>
#include <wclap_juce/protocol.h>

#include <cstring>

namespace multitool_sync
{
enum Frame : uint8_t
{
    kFile = juce::webclap::protocol::firstPluginType,
    kFiles,
    kValues,
    kAudio,
    kSpectrum
};

/** The folder of state::presets::PresetManager for the presets of the user. */
inline juce::File getPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Chowdhury DSP/Presets/ChowMultiTool");
}

/** Calls callback (number, task) for the spectrum analysers of every tool. */
template <typename Callback>
void forEachAnalyser (ChowMultiTool& plugin, Callback&& callback)
{
    auto& tools = plugin.getProcessor().getTools();
    juce::uint32 number = 0;

    const auto call = [&] (auto tasks)
    {
        for (auto& task : { tasks.first, tasks.second })
            if (task.has_value())
                callback (number++, task->get());
    };
    call (std::get<dsp::eq::EQProcessor> (tools).getSpectrumAnalyserTasks());
    call (std::get<dsp::analog_eq::AnalogEQProcessor> (tools).getSpectrumAnalyserTasks());
    call (std::get<dsp::brickwall::BrickwallProcessor> (tools).getSpectrumAnalyserTasks());
    call (std::get<dsp::svf::SVFProcessor> (tools).getSpectrumAnalyserTasks());

    using Band = dsp::band_splitter::SpectrumBandID;
    auto& bands = std::get<dsp::band_splitter::BandSplitterProcessor> (tools).getAnalyzerTasks();
    for (auto band : { Band::Low, Band::Mid, Band::High, Band::LowMid, Band::HighMid })
        callback (number++, (*bands[band])->spectrumAnalyserUITask);
}
} // namespace multitool_sync
