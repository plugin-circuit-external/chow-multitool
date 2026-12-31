# ChowMultiTool as a WCLAP, see circuit-forge/cmake/circuit-forge.cmake for the two configurations.
# Submodules it needs: chowdsp_utils, chowdsp_wdf and eigen. Not JUCE, clap-juce-extensions or melatonin_inspector.
cmake_minimum_required(VERSION 3.25)
project(chow-multitool-wclap VERSION 1.1.0 LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CIRCUIT_FORGE "${CMAKE_CURRENT_LIST_DIR}/../../circuit-forge" CACHE PATH "circuit-forge checkout")

set(CIRCUIT_FORGE_JUCE_DEFINITIONS
    JucePlugin_Name="ChowMultiTool" JucePlugin_Desc="ChowMultiTool" JucePlugin_Manufacturer="chowdsp"
    JucePlugin_VersionString="${PROJECT_VERSION}" JucePlugin_IsSynth=0 JucePlugin_WantsMidiInput=1
    JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0 JucePlugin_EditorRequiresKeyboardFocus=0
    JUCE_WEBCLAP_CLAP_JUCE_EXTENSIONS_IDS=1 # the parameter ids of the original's CLAP
    JUCE_WEBCLAP_EXACT_SMOOTHING=1) # as in the original's JUCE: a very small change of a parameter starts the ramp again, too
include("${CIRCUIT_FORGE}/cmake/circuit-forge-juce.cmake")

set(ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
set(MODULES_DIR "${ROOT}/modules")
set(SRC "${ROOT}/src")
set(CHOWDSP "${MODULES_DIR}/chowdsp_utils/modules")
set(BUNDLE "${CMAKE_BINARY_DIR}/chow-multitool.wclap")

# xsimd 10 has no WebAssembly, but SSE. Emscripten has these intrinsics on WebAssembly's 128 bit, as plain headers that
# wasi-sdk's clang takes as well. SSE4.1 is what the original is built for on Intel Macs.
set(SSE "${CIRCUIT_FORGE_ROOT}/.toolchains/emsdk-7.0.0/upstream/emscripten/system/include/compat")
foreach(header xmmintrin emmintrin pmmintrin tmmintrin smmintrin)
    file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/sse/${header}.h" CONTENT "#include \"${SSE}/${header}.h\"\n")
endforeach()

# patched(<file in modules/> <copy, below PATCHED> <old> <new>...): the libraries are of the time of JUCE 7.0.5. A few lines of
# them don't compile with JUCE 8 or for the web. They are changed in copies, which find the files beside them through the
# include path.
set(PATCHED "${CMAKE_BINARY_DIR}/patched")
function(patched from to)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MODULES_DIR}/${from}")
    file(READ "${MODULES_DIR}/${from}" text)
    math(EXPR last "${ARGC} - 1")
    if(ARGC GREATER 2)
        foreach(i RANGE 2 ${last} 2)
            math(EXPR j "${i} + 1")
            string(FIND "${text}" "${ARGV${i}}" position)
            if(position EQUAL -1)
                message(FATAL_ERROR "${from} has no \"${ARGV${i}}\"")
            endif()
            string(REPLACE "${ARGV${i}}" "${ARGV${j}}" text "${text}")
        endforeach()
    endif()
    set(before)
    if(EXISTS "${PATCHED}/${to}")
        file(READ "${PATCHED}/${to}" before)
    endif()
    if(NOT "${before}" STREQUAL "${text}")
        file(WRITE "${PATCHED}/${to}" "${text}")
    endif()
endfunction()

patched(chowdsp_utils/modules/common/chowdsp_core/chowdsp_core.h original_core/chowdsp_core.h) # shim/chowdsp_core includes it
patched(chowdsp_utils/modules/common/chowdsp_core/DataStructures/chowdsp_GraphicsHelpers.h original_core/DataStructures/chowdsp_GraphicsHelpers.h
    "r.h;" "r.height;" "r.w;" "r.width;") # members that aren't there. Older compilers didn't look

# Reading the numbers of a version is from an answer on Stack Overflow in the original: shim/version_number.h does it here
set(NUMBERS chowdsp_utils/modules/plugin/chowdsp_version)
patched(${NUMBERS}/chowdsp_version.h chowdsp_version/chowdsp_version.h "Version/chowdsp_VersionDetail.h" "version_number.h")
patched(${NUMBERS}/chowdsp_version.cpp chowdsp_version/chowdsp_version.cpp)
patched(${NUMBERS}/Version/chowdsp_Version.h chowdsp_version/Version/chowdsp_Version.h "version_detail::stoi" "version_detail::firstNumberIn")
patched(${NUMBERS}/Version/chowdsp_Version.cpp chowdsp_version/Version/chowdsp_Version.cpp)
patched(${NUMBERS}/Version/chowdsp_VersionComparisons.h chowdsp_version/Version/chowdsp_VersionComparisons.h)

# So are two functions for atomic booleans. Nothing uses them: they aren't in the copy
set(ATOMICS chowdsp_utils/modules/common/chowdsp_core/DataStructures/chowdsp_AtomicHelpers.h)
file(READ "${MODULES_DIR}/${ATOMICS}" text)
string(FIND "${text}" "\n    /**\n     * Implementation of std::fetch_or" begin)
string(FIND "${text}" "} // namespace AtomicHelpers" end)
math(EXPR length "${end} - ${begin}")
string(SUBSTRING "${text}" ${begin} ${length} booleans)
patched(${ATOMICS} original_core/DataStructures/chowdsp_AtomicHelpers.h "${booleans}" "")

set(UTILS chowdsp_utils/modules/plugin/chowdsp_plugin_utils)
patched(${UTILS}/chowdsp_plugin_utils.h chowdsp_plugin_utils/chowdsp_plugin_utils.h)
patched(${UTILS}/chowdsp_plugin_utils.cpp chowdsp_plugin_utils/chowdsp_plugin_utils.cpp)
# The settings are for all instances, in a file that is read again every second. A page and its module have no such place
patched(${UTILS}/SharedUtils/chowdsp_GlobalPluginSettings.cpp chowdsp_plugin_utils/SharedUtils/chowdsp_GlobalPluginSettings.cpp
    "(getSettingsFile (settingsFile), timerSeconds, *this)" "(getSettingsFile (settingsFile), 0, *this)"
    "if (! loadSettingsFromFile())\n        writeSettingsToFile();" ""
    "if (fileListener == nullptr)\n        return;\n\n    const juce::ScopedLock sl (lock);\n    auto& settingsFile" "return;\n    const juce::ScopedLock sl (lock);\n    auto& settingsFile")

# The spectrum analysers' thread is a timer: pages have no threads
patched(${UTILS}/Threads/chowdsp_AudioUIBackgroundTask.h chowdsp_plugin_utils/Threads/chowdsp_AudioUIBackgroundTask.h
    "struct TimeSliceBackgroundTask : private juce::TimeSliceClient" "struct TimeSliceBackgroundTask : private juce::Timer"
    "        void setTimeSliceThreadToUse (juce::TimeSliceThread* newTimeSliceThreadToUse);\n\n        int useTimeSlice() override { return runTaskOnBackgroundThread(); }\n"
    "        void timerCallback() override { startTimer (runTaskOnBackgroundThread()); }\n"
    "[[nodiscard]] bool isBackgroundTaskRunning() const;\n        void startTask();\n        void stopTask();\n\n    private:\n        struct TimeSliceThread : juce::TimeSliceThread\n        {\n            TimeSliceThread() : juce::TimeSliceThread (\"Audio UI Background Thread\") {}\n        };\n\n        juce::SharedResourcePointer<TimeSliceThread> sharedTimeSliceThread;\n        juce::TimeSliceThread* timeSliceThreadToUse = sharedTimeSliceThread;"
    "[[nodiscard]] bool isBackgroundTaskRunning() const { return isTimerRunning(); }\n        void startTask() { startTimer (1); }\n        void stopTask() { stopTimer(); }"
    "        detail::TimeSliceBackgroundTask::setTimeSliceThreadToUse (thread);\n" "        juce::ignoreUnused (thread);\n")
file(READ "${MODULES_DIR}/${UTILS}/Threads/chowdsp_AudioUIBackgroundTask.cpp" text)
string(FIND "${text}" "    void TimeSliceBackgroundTask::setTimeSliceThreadToUse" begin)
string(FIND "${text}" "} // namespace detail" end)
math(EXPR length "${end} - ${begin}")
string(SUBSTRING "${text}" ${begin} ${length} thread_code)
patched(${UTILS}/Threads/chowdsp_AudioUIBackgroundTask.cpp chowdsp_plugin_utils/Threads/chowdsp_AudioUIBackgroundTask.cpp "${thread_code}" "")

# The waveshapers' tables are filled at once instead of by threads that prepare() waits for
set(SHAPERS chowdsp_utils/modules/dsp/chowdsp_waveshapers)
patched(${SHAPERS}/chowdsp_waveshapers.h chowdsp_waveshapers/chowdsp_waveshapers.h)
patched(${SHAPERS}/Waveshapers/chowdsp_ADAAWaveshaper.h chowdsp_waveshapers/Waveshapers/chowdsp_ADAAWaveshaper.h
    "lutLoadingFutures.push_back (std::async (std::launch::async, [&," "([&," "(size_t) N); }));" "(size_t) N); })();")

# The linear phase equaliser calculates its impulse response in a thread. Here the main thread does it
set(EQ chowdsp_utils/modules/dsp/chowdsp_eq)
patched(${EQ}/chowdsp_eq.h chowdsp_eq/chowdsp_eq.h)
patched(${EQ}/EQ/chowdsp_LinearPhaseEQ.h chowdsp_eq/EQ/chowdsp_LinearPhaseEQ.h
    "juce::HighResolutionTimer" "juce::Timer" "hiResTimerCallback" "timerCallback"
    "    /** Process a buffer of audio data. */" "    /** Clears the audio, for the plugin's reset(). */
    void reset() { for (auto& engine : engines) engine->reset(); }

    /** Process a buffer of audio data. */")
patched(${EQ}/EQ/chowdsp_LinearPhaseEQ.cpp chowdsp_eq/EQ/chowdsp_LinearPhaseEQ.cpp "hiResTimerCallback" "timerCallback")

set(STATE chowdsp_utils/modules/plugin/chowdsp_plugin_state)
patched(${STATE}/chowdsp_plugin_state.h chowdsp_plugin_state/chowdsp_plugin_state.h)
patched(${STATE}/chowdsp_plugin_state.cpp chowdsp_plugin_state/chowdsp_plugin_state.cpp)
patched(${STATE}/Backend/chowdsp_NonParamState.h chowdsp_plugin_state/Backend/chowdsp_NonParamState.h # for sync.h
    "private:\n    void validate" "    const std::vector<StateValueBase*>& getStateValues() const { return values; }\n\nprivate:\n    void validate")
# The preset in a state comes last and sets the waveshaper's curves again, so the original loses those that were drawn since the
# preset was loaded. Here the preset is read first
patched(${STATE}/Backend/chowdsp_NonParamState.cpp chowdsp_plugin_state/Backend/chowdsp_NonParamState.cpp
    "        for (int i = 0; i < numNamesAndVals; i += 2)" "        for (const auto isPresetsTurn : { true, false })\n        for (int i = 0; i < numNamesAndVals; i += 2)"
    "Serializer::getChildElement (deserial, i), name);" "Serializer::getChildElement (deserial, i), name);\n            if (name.startsWith (\"chowdsp_preset_manager\") != isPresetsTurn)\n                continue;")

set(MODULES dsp/chowdsp_buffers dsp/chowdsp_math dsp/chowdsp_dsp_data_structures dsp/chowdsp_filters dsp/chowdsp_dsp_utils
    plugin/chowdsp_parameters plugin/chowdsp_presets_v2 plugin/chowdsp_version)
set(AVAILABLE core data_structures json listeners reflection serialization buffers math simd dsp_data_structures dsp_utils eq filters
    sources waveshapers parameters plugin_base plugin_state plugin_utils presets_v2 version)
if(CIRCUIT_FORGE_VARIANT STREQUAL "editor")
    list(APPEND MODULES gui/chowdsp_visualizers)
    list(APPEND AVAILABLE gui visualizers)
endif()
list(TRANSFORM MODULES REPLACE "(.+)/(.+)" "${CHOWDSP}/\\1/\\2/\\2.cpp")
list(TRANSFORM MODULES REPLACE ".+/chowdsp_version/" "${PATCHED}/chowdsp_version/")
list(TRANSFORM AVAILABLE REPLACE "(.+)" "JUCE_MODULE_AVAILABLE_chowdsp_\\1=1")

set(CMAKE_POLICY_VERSION_MINIMUM 3.5) # CMakeRC asks for 3.3, which CMake 4 no longer has
add_subdirectory("${ROOT}/res" resources)
foreach(library gui-resources presets-resources)
    target_compile_options(${library} PRIVATE ${CIRCUIT_FORGE_COMPILE_OPTIONS})
endforeach()

file(GLOB_RECURSE PROCESSORS "${SRC}/dsp/*.cpp")
if(NOT CIRCUIT_FORGE_VARIANT STREQUAL "editor")
    list(FILTER PROCESSORS EXCLUDE REGEX "EQOptimiser")
endif()
add_library(multitool_processor OBJECT "${SRC}/ChowMultiTool.cpp" "${SRC}/state/PluginState.cpp"
    "${SRC}/state/presets/PresetManager.cpp" ${PROCESSORS} ${MODULES} "${PATCHED}/chowdsp_plugin_utils/chowdsp_plugin_utils.cpp"
    "${PATCHED}/chowdsp_plugin_state/chowdsp_plugin_state.cpp")
target_include_directories(multitool_processor PUBLIC "${CMAKE_BINARY_DIR}/sse" "${CMAKE_CURRENT_LIST_DIR}/shim" "${PATCHED}"
    "${CMAKE_CURRENT_LIST_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/generated" "${SRC}"
    "${CHOWDSP}/common" "${CHOWDSP}/dsp" "${CHOWDSP}/gui" "${CHOWDSP}/plugin" "${CHOWDSP}/plugin/chowdsp_plugin_utils"
    "${CHOWDSP}/plugin/chowdsp_plugin_utils/SharedUtils"
    "${CHOWDSP}/common/chowdsp_core" "${CHOWDSP}/dsp/chowdsp_eq" "${CHOWDSP}/dsp/chowdsp_waveshapers"
    "${CHOWDSP}/plugin/chowdsp_plugin_state" "${CHOWDSP}/plugin/chowdsp_plugin_state/Backend"
    "${MODULES_DIR}/chowdsp_wdf/include")
target_compile_definitions(multitool_processor PUBLIC ${AVAILABLE} __SSE__=1 __SSE2__=1 __SSE3__=1 __SSSE3__=1 __SSE4_1__=1)
target_compile_options(multitool_processor PRIVATE -w)
target_link_libraries(multitool_processor PUBLIC circuit_forge_juce presets-resources)

if(CIRCUIT_FORGE_VARIANT STREQUAL "editor")
    set(GUI chowdsp_utils/modules/gui/chowdsp_gui)
    patched(${GUI}/chowdsp_gui.h chowdsp_gui/chowdsp_gui.h)
    patched(${GUI}/chowdsp_gui.cpp chowdsp_gui/chowdsp_gui.cpp)
    patched(${GUI}/InfoUtils/chowdsp_SystemInfo.h chowdsp_gui/InfoUtils/chowdsp_SystemInfo.h
        "#if JUCE_WINDOWS" "#if JUCE_WASM\n        return \"Web\";\n#elif JUCE_WINDOWS" "N/A" "WASM")
    set(WIDTH "juce::GlyphArrangement::getStringWidthInt")
    patched(${GUI}/PluginComponents/chowdsp_InfoComp.cpp chowdsp_gui/PluginComponents/chowdsp_InfoComp.cpp
        "g.getCurrentFont().getStringWidthFloat (totalStr)" "juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), totalStr)"
        "font.getStringWidth (text)" "${WIDTH} (font, text)")
    patched(${GUI}/PluginComponents/chowdsp_InfoComp.h chowdsp_gui/PluginComponents/chowdsp_InfoComp.h)
    patched(${GUI}/PluginComponents/chowdsp_TitleComp.cpp chowdsp_gui/PluginComponents/chowdsp_TitleComp.cpp
        "curFont.getStringWidth (text)" "${WIDTH} (curFont, text)")
    patched(${GUI}/PluginComponents/chowdsp_TooltipComp.cpp chowdsp_gui/PluginComponents/chowdsp_TooltipComp.cpp
        "font.getStringWidth (whitespace)" "${WIDTH} (font, whitespace)" "font.getStringWidth (name + \": \")" "${WIDTH} (font, name + \": \")")

    # The equaliser's optimiser in steps instead of in a thread: stops after every call of the function to minimise. See shim/Steps.h
    set(STOP "\n            co_await std::suspend_always {}")
    patched(LBFGSpp/include/LBFGSB.h LBFGSB.h
        "#include <stdexcept>" "#include \"Steps.h\"\n#include <stdexcept>"
        "inline int minimize(" "inline Steps<int> minimize("
        "fx = f(x, m_grad);" "fx = f(x, m_grad);${STOP};"
        "return 1;" "co_return 1;" "return k;" "co_return k;"
        "LineSearch<Scalar>::LineSearch(" "co_await LineSearch<Scalar>::LineSearch(")
    patched(LBFGSpp/include/LBFGSpp/LineSearchMoreThuente.h LBFGSpp/LineSearchMoreThuente.h
        "static void LineSearch(" "static Steps<bool> LineSearch("
        "fx = f(x, grad);" "fx = f(x, grad);${STOP};" "return;" "co_return true;"
        "maximum number of iterations\");" "maximum number of iterations\");\n        co_return true;")
    target_sources(multitool_processor PRIVATE "${PATCHED}/chowdsp_gui/chowdsp_gui.cpp")
    target_include_directories(multitool_processor PUBLIC "${CHOWDSP}/gui/chowdsp_gui" "${CHOWDSP}/gui/chowdsp_gui/PluginComponents"
        "${CHOWDSP}/gui/chowdsp_gui/Presets" "${MODULES_DIR}/LBFGSpp/include" "${MODULES_DIR}/exprtk")
    target_include_directories(multitool_processor SYSTEM PUBLIC "${MODULES_DIR}/eigen")
    target_compile_options(multitool_processor PUBLIC -Wno-missing-template-arg-list-after-template-kw) # an error in exprtk otherwise
    target_compile_definitions(multitool_processor PUBLIC EIGEN_DONT_VECTORIZE=1 EIGEN_MPL2_ONLY=1) # its SSE code needs more headers than the above
    target_link_libraries(multitool_processor PUBLIC gui-resources)

    set(FONTS "${CIRCUIT_FORGE}/.toolchains/fonts/DejaVuSans.ttf" "${CIRCUIT_FORGE}/.toolchains/fonts/DejaVuSans-Bold.ttf")
    circuit_forge_binary_data(WEB_FONTS WebFonts ${FONTS})
    file(GLOB_RECURSE EDITOR "${SRC}/gui/*.cpp")
    add_executable(multitool_editor editor.cpp WebPresets.cpp ${EDITOR} ${WEB_FONTS})
    target_compile_options(multitool_editor PRIVATE -w)
    target_precompile_headers(multitool_editor PRIVATE "${SRC}/pch.h")
    target_link_libraries(multitool_editor PRIVATE multitool_processor)
    circuit_forge_editor(multitool_editor BUNDLE "${BUNDLE}" PAGE "${CMAKE_CURRENT_LIST_DIR}/index.html")
else()
    target_compile_definitions(multitool_processor PUBLIC CHOWMULTITOOL_HEADLESS=1)
    target_include_directories(multitool_processor BEFORE PUBLIC "${CMAKE_CURRENT_LIST_DIR}/shim/headless")
    add_executable(multitool_module module.cpp "${CIRCUIT_FORGE}/modules/wclap_juce/plugin.cpp")
    target_compile_options(multitool_module PRIVATE -w)
    target_link_libraries(multitool_module PRIVATE multitool_processor)
    circuit_forge_module(multitool_module BUNDLE "${BUNDLE}")
    add_custom_command(TARGET multitool_module POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy "${ROOT}/LICENSE" "${BUNDLE}/LICENSE" VERBATIM)
endif()
