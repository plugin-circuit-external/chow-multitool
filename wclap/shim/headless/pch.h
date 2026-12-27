// The original's pch.h for module.wasm, which has no editor: without what only that needs.

#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

#include <chowdsp_eq/chowdsp_eq.h>
#include <chowdsp_plugin_base/chowdsp_plugin_base.h>
#include <chowdsp_plugin_state/chowdsp_plugin_state.h>
#include <chowdsp_plugin_utils/chowdsp_plugin_utils.h>
#include <chowdsp_presets_v2/chowdsp_presets_v2.h>
#include <chowdsp_simd/chowdsp_simd.h>
#include <chowdsp_sources/chowdsp_sources.h>
#include <chowdsp_waveshapers/chowdsp_waveshapers.h>

#include <chowdsp_wdf/chowdsp_wdf.h>

namespace chowdsp
{
/** From chowdsp_visualizers: the waveshaper's curves have its bounds. */
struct WaveshaperPlotParams
{
    float xMin, xMax, yMin, yMax;
};
} // namespace chowdsp

#include <cmrc/cmrc.hpp>
CMRC_DECLARE (presets);

#include "state/ParameterVersionHints.h"

const juce::String settingsFilePath = "ChowdhuryDSP/ChowMultiTool/.plugin_settings.json";
