/*
    module.wasm has no spectrum analysers, the page has them (src/gui/Shared/SpectrumAnalyserTask.cpp). In their place, the
    processors write into this buffer what the analysers of the original get. module.cpp sends it.
*/

#pragma once

#include <pch.h>

namespace gui
{
class SpectrumAnalyserTask
{
public:
    void prepareToPlay (double, int, int) {}

    /** Audio thread. */
    void processBlockInput (const juce::AudioBuffer<float>& buffer) noexcept { spectrumAnalyserUITask.write (buffer); }

    struct SpectrumAnalyserBackgroundTask
    {
        void setDBRange (float, float) {}

        void write (const juce::AudioBuffer<float>& buffer) noexcept
        {
            auto position = writePosition.load (std::memory_order_relaxed);
            const auto numChannels = buffer.getNumChannels();
            const auto gain = 1.0f / (float) numChannels;
            for (int i = 0; i < buffer.getNumSamples(); ++i, ++position)
            {
                auto sum = 0.0f;
                for (int ch = 0; ch < numChannels; ++ch)
                    sum += buffer.getReadPointer (ch)[i];
                samples[position % size].store (sum * gain, std::memory_order_relaxed);
            }
            writePosition.store (position, std::memory_order_release);
        }

        /** Main thread: what came since the last call. If that was long ago, the newest. */
        void read (std::vector<float>& result)
        {
            const auto end = writePosition.load (std::memory_order_acquire);
            if (end - readPosition > size / 2)
                readPosition = end - size / 2;
            result.clear();
            for (; readPosition != end; ++readPosition)
                result.push_back (samples[readPosition % size].load (std::memory_order_relaxed));
        }

        static constexpr juce::uint32 size = 1 << 16;
        std::vector<std::atomic<float>> samples = std::vector<std::atomic<float>> (size);
        std::atomic<juce::uint32> writePosition { 0 };
        juce::uint32 readPosition = 0;
    } spectrumAnalyserUITask;

    using OptionalBackgroundTask = std::optional<std::reference_wrapper<SpectrumAnalyserBackgroundTask>>;
    using PrePostPair = std::pair<OptionalBackgroundTask, OptionalBackgroundTask>;
};
} // namespace gui
