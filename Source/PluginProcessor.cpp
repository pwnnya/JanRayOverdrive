#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace janray
{

namespace
{
    int osModeToFactor (int modeIndex) noexcept
    {
        switch (modeIndex)
        {
            case 0:  return 1;
            case 2:  return 8;
            case 1:
            default: return 4;
        }
    }
}

JanRayAudioProcessor::JanRayAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_ (*this, nullptr, "JanRayParameters", createParameterLayout())
{
    volumeParam_          = apvts_.getRawParameterValue (ParamIDs::volume);
    gainParam_            = apvts_.getRawParameterValue (ParamIDs::gain);
    bassParam_            = apvts_.getRawParameterValue (ParamIDs::bass);
    trebleParam_          = apvts_.getRawParameterValue (ParamIDs::treble);
    saturationParam_      = apvts_.getRawParameterValue (ParamIDs::saturation);
    bypassParam_          = apvts_.getRawParameterValue (ParamIDs::bypass);
    oversamplingParam_    = apvts_.getRawParameterValue (ParamIDs::oversampling);
    bassModernBoostParam_ = apvts_.getRawParameterValue (ParamIDs::bassModernBoost);
}

juce::AudioProcessorValueTreeState::ParameterLayout JanRayAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.reserve (8);

    auto knobRange = juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f);

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::volume, 1 },
        "Volume",
        knobRange,
        5.0f,
        juce::AudioParameterFloatAttributes().withLabel ("")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::gain, 1 },
        "Gain",
        knobRange,
        4.5f,
        juce::AudioParameterFloatAttributes().withLabel ("")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::bass, 1 },
        "Bass",
        knobRange,
        4.0f,
        juce::AudioParameterFloatAttributes().withLabel ("")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::treble, 1 },
        "Treble",
        knobRange,
        5.5f,
        juce::AudioParameterFloatAttributes().withLabel ("")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::saturation, 1 },
        "Saturation",
        knobRange,
        5.0f,
        juce::AudioParameterFloatAttributes().withLabel ("")));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::bypass, 1 },
        "Bypass",
        false));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::oversampling, 1 },
        "Oversampling",
        juce::StringArray { "Off", "4x", "8x" },
        1));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::bassModernBoost, 1 },
        "Bass Modern Boost",
        false));

    return { params.begin(), params.end() };
}

juce::AudioProcessorParameter* JanRayAudioProcessor::getBypassParameter() const
{
    return apvts_.getParameter (ParamIDs::bypass);
}

bool JanRayAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& mainOut = layouts.getMainOutputChannelSet();
    const auto& mainIn  = layouts.getMainInputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono()
        && mainOut != juce::AudioChannelSet::stereo())
        return false;

    return mainIn == mainOut;
}

void JanRayAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    baseSampleRate_      = std::max (8000.0, sampleRate);
    preparedBlockSize_   = std::max (1, samplesPerBlock);
    preparedNumChannels_ = std::clamp (getTotalNumOutputChannels(), 1, kMaxChannels);

    const auto numCh = static_cast<size_t> (preparedNumChannels_);

    // Pre-allocate linear-phase FIR oversamplers (4x = 2^2, 8x = 2^3) for active bus width
    oversampler4x_ = std::make_unique<juce::dsp::Oversampling<double>> (
        numCh, 2u,
        juce::dsp::Oversampling<double>::filterHalfBandFIREquiripple,
        true, false);

    oversampler8x_ = std::make_unique<juce::dsp::Oversampling<double>> (
        numCh, 3u,
        juce::dsp::Oversampling<double>::filterHalfBandFIREquiripple,
        true, false);

    oversampler4x_->initProcessing (static_cast<size_t> (preparedBlockSize_));
    oversampler8x_->initProcessing (static_cast<size_t> (preparedBlockSize_));

    doubleBuffer_.setSize (preparedNumChannels_, preparedBlockSize_, false, true, false);

    const int requestedOsMode = juce::roundToInt (oversamplingParam_->load (std::memory_order_relaxed));
    updateOversamplingState (requestedOsMode, true);
}

void JanRayAudioProcessor::releaseResources()
{
    reset();
}

void JanRayAudioProcessor::reset()
{
    for (auto& ch : channels_)
        ch.reset();

    if (oversampler4x_ != nullptr)
        oversampler4x_->reset();
    if (oversampler8x_ != nullptr)
        oversampler8x_->reset();

    for (auto& line : dryDelayLine_)
        line.fill (0.0);
    dryDelayWritePos_ = 0;

    lastOutputPeak_.store (0.0f, std::memory_order_relaxed);
}

void JanRayAudioProcessor::configureSmoothers (double baseSampleRate, int osFactor, bool snapToTarget)
{
    const double osRate = baseSampleRate * static_cast<double> (osFactor);
    constexpr double knobRampSeconds = 0.015;   // 15 ms smooth knob ramp
    constexpr double bypassRampSeconds = 0.006; // 6 ms click-free stomp crossfade

    smoothVolume_.reset (osRate, knobRampSeconds);
    smoothGain_.reset (osRate, knobRampSeconds);
    smoothBass_.reset (osRate, knobRampSeconds);
    smoothTreble_.reset (osRate, knobRampSeconds);
    smoothSaturation_.reset (osRate, knobRampSeconds);
    smoothWetMix_.reset (baseSampleRate, bypassRampSeconds);

    const double vol  = static_cast<double> (volumeParam_->load (std::memory_order_relaxed)) * 0.1;
    const double gain = static_cast<double> (gainParam_->load (std::memory_order_relaxed)) * 0.1;
    const double bass = static_cast<double> (bassParam_->load (std::memory_order_relaxed)) * 0.1;
    const double treb = static_cast<double> (trebleParam_->load (std::memory_order_relaxed)) * 0.1;
    const double sat  = static_cast<double> (saturationParam_->load (std::memory_order_relaxed)) * 0.1;
    const double wet  = (bypassParam_->load (std::memory_order_relaxed) >= 0.5f) ? 0.0 : 1.0;

    if (snapToTarget)
    {
        smoothVolume_.setCurrentAndTargetValue (vol);
        smoothGain_.setCurrentAndTargetValue (gain);
        smoothBass_.setCurrentAndTargetValue (bass);
        smoothTreble_.setCurrentAndTargetValue (treb);
        smoothSaturation_.setCurrentAndTargetValue (sat);
        smoothWetMix_.setCurrentAndTargetValue (wet);
    }
    else
    {
        smoothVolume_.setTargetValue (vol);
        smoothGain_.setTargetValue (gain);
        smoothBass_.setTargetValue (bass);
        smoothTreble_.setTargetValue (treb);
        smoothSaturation_.setTargetValue (sat);
        smoothWetMix_.setTargetValue (wet);
    }
}

void JanRayAudioProcessor::updateOversamplingState (int modeIndex, bool forceReset)
{
    const int clampedMode = std::clamp (modeIndex, 0, 2);
    if (! forceReset && clampedMode == activeOsMode_)
        return;

    activeOsMode_ = clampedMode;
    const int osFactor = osModeToFactor (activeOsMode_);
    const double osRate = baseSampleRate_ * static_cast<double> (osFactor);

    for (auto& ch : channels_)
        ch.prepare (osRate);

    if (oversampler4x_ != nullptr)
        oversampler4x_->reset();
    if (oversampler8x_ != nullptr)
        oversampler8x_->reset();

    for (auto& line : dryDelayLine_)
        line.fill (0.0);
    dryDelayWritePos_ = 0;

    int newLatency = 0;
    if (activeOsMode_ == 1 && oversampler4x_ != nullptr)
        newLatency = juce::roundToInt (oversampler4x_->getLatencyInSamples());
    else if (activeOsMode_ == 2 && oversampler8x_ != nullptr)
        newLatency = juce::roundToInt (oversampler8x_->getLatencyInSamples());

    currentLatency_ = std::clamp (newLatency, 0, kMaxDryDelaySamples - 1);
    setLatencySamples (currentLatency_);

    configureSmoothers (baseSampleRate_, osFactor, forceReset);
}

void JanRayAudioProcessor::processOversampledBlock (juce::dsp::AudioBlock<double>& osBlock,
                                                    int activeChannels,
                                                    bool bassModernBoost)
{
    const auto numOsSamples = osBlock.getNumSamples();
    dsp::JanRayChannelDSP::Parameters p;
    p.bassModernBoost = bassModernBoost;

    double* chPtrs[kMaxChannels] = { nullptr, nullptr };
    for (int ch = 0; ch < activeChannels; ++ch)
        chPtrs[ch] = osBlock.getChannelPointer (static_cast<size_t> (ch));

    for (size_t i = 0; i < numOsSamples; ++i)
    {
        p.volumeNorm     = smoothVolume_.getNextValue();
        p.gainNorm       = smoothGain_.getNextValue();
        p.bassNorm       = smoothBass_.getNextValue();
        p.trebleNorm     = smoothTreble_.getNextValue();
        p.saturationNorm = smoothSaturation_.getNextValue();

        for (int ch = 0; ch < activeChannels; ++ch)
            chPtrs[ch][i] = channels_[static_cast<size_t> (ch)].processSample (chPtrs[ch][i], p);
    }
}

void JanRayAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    for (int ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch)
        buffer.clear (ch, 0, numSamples);

    if (numSamples <= 0)
        return;

    const int activeChannels = std::min ({ totalNumOutputChannels, preparedNumChannels_, kMaxChannels });
    if (activeChannels <= 0)
        return;

    // Check if user changed oversampling mode
    const int requestedOsMode = juce::roundToInt (oversamplingParam_->load (std::memory_order_relaxed));
    if (requestedOsMode != activeOsMode_)
        updateOversamplingState (requestedOsMode, false);

    // Update target parameter values for smoothers
    smoothVolume_.setTargetValue (static_cast<double> (volumeParam_->load (std::memory_order_relaxed)) * 0.1);
    smoothGain_.setTargetValue (static_cast<double> (gainParam_->load (std::memory_order_relaxed)) * 0.1);
    smoothBass_.setTargetValue (static_cast<double> (bassParam_->load (std::memory_order_relaxed)) * 0.1);
    smoothTreble_.setTargetValue (static_cast<double> (trebleParam_->load (std::memory_order_relaxed)) * 0.1);
    smoothSaturation_.setTargetValue (static_cast<double> (saturationParam_->load (std::memory_order_relaxed)) * 0.1);

    const bool isBypassed = bypassParam_->load (std::memory_order_relaxed) >= 0.5f;
    const bool bassModernBoost = bassModernBoostParam_->load (std::memory_order_relaxed) >= 0.5f;
    smoothWetMix_.setTargetValue (isBypassed ? 0.0 : 1.0);

    float blockPeak = 0.0f;

    // Process in chunks <= preparedBlockSize_ so variable/oversized host buffers never allocate
    int sampleOffset = 0;
    while (sampleOffset < numSamples)
    {
        const int chunkSize = std::min (preparedBlockSize_, numSamples - sampleOffset);

        // Copy float input into pre-allocated double buffer
        for (int ch = 0; ch < activeChannels; ++ch)
        {
            const float* src = buffer.getReadPointer (ch, sampleOffset);
            double* dst      = doubleBuffer_.getWritePointer (ch);
            for (int i = 0; i < chunkSize; ++i)
                dst[i] = static_cast<double> (src[i]);
        }

        // Only run oversampled analog DSP when engaged or crossfading
        const bool runWetPath = (! isBypassed) || smoothWetMix_.isSmoothing();
        if (runWetPath)
        {
            juce::dsp::AudioBlock<double> baseBlock (
                doubleBuffer_.getArrayOfWritePointers(),
                static_cast<size_t> (preparedNumChannels_),
                0u,
                static_cast<size_t> (chunkSize));

            if (activeOsMode_ == 1 && oversampler4x_ != nullptr)
            {
                auto osBlock = oversampler4x_->processSamplesUp (baseBlock);
                processOversampledBlock (osBlock, activeChannels, bassModernBoost);
                oversampler4x_->processSamplesDown (baseBlock);
            }
            else if (activeOsMode_ == 2 && oversampler8x_ != nullptr)
            {
                auto osBlock = oversampler8x_->processSamplesUp (baseBlock);
                processOversampledBlock (osBlock, activeChannels, bassModernBoost);
                oversampler8x_->processSamplesDown (baseBlock);
            }
            else
            {
                processOversampledBlock (baseBlock, activeChannels, bassModernBoost);
            }
        }
        else
        {
            // Keep smoothers advancing smoothly even while fully bypassed
            const int osSamplesToSkip = chunkSize * osModeToFactor (activeOsMode_);
            smoothVolume_.skip (osSamplesToSkip);
            smoothGain_.skip (osSamplesToSkip);
            smoothBass_.skip (osSamplesToSkip);
            smoothTreble_.skip (osSamplesToSkip);
            smoothSaturation_.skip (osSamplesToSkip);
        }

        // Latency-aligned click-free wet/dry bypass blend + write back to float buffer
        for (int i = 0; i < chunkSize; ++i)
        {
            const double wetMix = smoothWetMix_.getNextValue();
            const double dryMix = 1.0 - wetMix;
            const int readPos = (dryDelayWritePos_ - currentLatency_ + kMaxDryDelaySamples) % kMaxDryDelaySamples;

            for (int ch = 0; ch < activeChannels; ++ch)
            {
                auto& line = dryDelayLine_[static_cast<size_t> (ch)];
                float* io  = buffer.getWritePointer (ch, sampleOffset);
                const double dryIn = static_cast<double> (io[i]);

                line[static_cast<size_t> (dryDelayWritePos_)] = dryIn;
                const double delayedDry = (currentLatency_ > 0)
                                              ? line[static_cast<size_t> (readPos)]
                                              : dryIn;

                const double wetSample = runWetPath ? doubleBuffer_.getSample (ch, i) : delayedDry;
                const double outSample = wetMix * wetSample + dryMix * delayedDry;
                const float outFloat = std::isfinite (outSample) ? static_cast<float> (outSample) : 0.0f;
                io[i] = outFloat;

                blockPeak = std::max (blockPeak, std::abs (outFloat));
            }

            dryDelayWritePos_ = (dryDelayWritePos_ + 1) % kMaxDryDelaySamples;
        }

        sampleOffset += chunkSize;
    }

    lastOutputPeak_.store (blockPeak, std::memory_order_relaxed);
}

void JanRayAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int activeChannels = std::min ({ getTotalNumOutputChannels(), preparedNumChannels_, kMaxChannels });

    if (numSamples <= 0 || activeChannels <= 0 || currentLatency_ <= 0)
        return;

    // Maintain exact declared PDC latency when host invokes processBlockBypassed
    for (int i = 0; i < numSamples; ++i)
    {
        const int readPos = (dryDelayWritePos_ - currentLatency_ + kMaxDryDelaySamples) % kMaxDryDelaySamples;
        for (int ch = 0; ch < activeChannels; ++ch)
        {
            auto& line = dryDelayLine_[static_cast<size_t> (ch)];
            float* io  = buffer.getWritePointer (ch);
            line[static_cast<size_t> (dryDelayWritePos_)] = static_cast<double> (io[i]);
            io[i] = static_cast<float> (line[static_cast<size_t> (readPos)]);
        }
        dryDelayWritePos_ = (dryDelayWritePos_ + 1) % kMaxDryDelaySamples;
    }
}

juce::AudioProcessorEditor* JanRayAudioProcessor::createEditor()
{
    return new JanRayAudioProcessorEditor (*this);
}

void JanRayAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts_.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    if (xml != nullptr)
        copyXmlToBinary (*xml, destData);
}

void JanRayAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts_.state.getType()))
        apvts_.replaceState (juce::ValueTree::fromXml (*xmlState));
}

} // namespace janray

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new janray::JanRayAudioProcessor();
}
