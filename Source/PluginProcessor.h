#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "DSP/JanRayChannelDSP.h"

#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace janray
{

namespace ParamIDs
{
    inline constexpr const char* volume          = "volume";
    inline constexpr const char* gain            = "gain";
    inline constexpr const char* bass            = "bass";
    inline constexpr const char* treble          = "treble";
    inline constexpr const char* saturation      = "saturation";
    inline constexpr const char* bypass          = "bypass";
    inline constexpr const char* oversampling    = "oversampling";
    inline constexpr const char* bassModernBoost = "bassModernBoost";
}

class JanRayAudioProcessor final : public juce::AudioProcessor
{
public:
    JanRayAudioProcessor();
    ~JanRayAudioProcessor() override = default;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==========================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==========================================================================
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }

    //==========================================================================
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    //==========================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    //==========================================================================
    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts_; }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    /** Real-time output level for optional subtle LED modulation / diagnostics. */
    float getLastOutputPeak() const noexcept { return lastOutputPeak_.load (std::memory_order_relaxed); }

private:
    static constexpr int kMaxChannels = 2;
    static constexpr int kMaxDryDelaySamples = 512;

    void updateOversamplingState (int modeIndex, bool forceReset);
    void configureSmoothers (double baseSampleRate, int osFactor, bool snapToTarget);
    void processOversampledBlock (juce::dsp::AudioBlock<double>& osBlock,
                                  int activeChannels,
                                  bool bassModernBoost);

    juce::AudioProcessorValueTreeState apvts_;

    // Cached atomic parameter pointers (safe to read on audio thread)
    std::atomic<float>* volumeParam_          = nullptr;
    std::atomic<float>* gainParam_            = nullptr;
    std::atomic<float>* bassParam_            = nullptr;
    std::atomic<float>* trebleParam_          = nullptr;
    std::atomic<float>* saturationParam_      = nullptr;
    std::atomic<float>* bypassParam_          = nullptr;
    std::atomic<float>* oversamplingParam_    = nullptr;
    std::atomic<float>* bassModernBoostParam_ = nullptr;

    // Dual-mono independent analog circuit channels
    std::array<dsp::JanRayChannelDSP, kMaxChannels> channels_;

    // Pre-allocated linear-phase FIR oversamplers (4x and 8x)
    std::unique_ptr<juce::dsp::Oversampling<double>> oversampler4x_;
    std::unique_ptr<juce::dsp::Oversampling<double>> oversampler8x_;

    // Pre-allocated double-precision scratch buffer (zero audio-thread allocations)
    juce::AudioBuffer<double> doubleBuffer_;

    // Sample-accurate dry delay line for phase-aligned click-free bypass crossfade
    std::array<std::array<double, kMaxDryDelaySamples>, kMaxChannels> dryDelayLine_ {};
    int dryDelayWritePos_ = 0;

    // Parameter smoothers (zipper-noise elimination)
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear> smoothVolume_;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear> smoothGain_;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear> smoothBass_;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear> smoothTreble_;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear> smoothSaturation_;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear> smoothWetMix_;

    double baseSampleRate_   = 48000.0;
    int preparedBlockSize_   = 512;
    int preparedNumChannels_ = 2;
    int activeOsMode_        = 1; // 0 = Off (1x), 1 = 4x, 2 = 8x
    int currentLatency_      = 0;

    std::atomic<float> lastOutputPeak_ { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JanRayAudioProcessor)
};

} // namespace janray
