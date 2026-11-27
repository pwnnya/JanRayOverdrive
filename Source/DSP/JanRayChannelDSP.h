#pragma once

#include "AnalogStages.h"

#include <algorithm>
#include <cmath>

namespace janray::dsp
{

/**
 * Complete single-channel Vemuram Jan Ray V1.0 analog circuit emulation.
 * Instantiate two independent instances for true dual-mono stereo processing.
 * Designed to run at either native sample rate or 4x/8x oversampled rate.
 */
class JanRayChannelDSP
{
public:
    struct Parameters
    {
        double volumeNorm     = 0.5;   // [0, 1]
        double gainNorm       = 0.45;  // [0, 1]
        double bassNorm       = 0.5;   // [0, 1]
        double trebleNorm     = 0.55;  // [0, 1]
        double saturationNorm = 0.5;   // [0, 1] (1.0 = max saturation / 0 Ohm trimmer)
        bool   bassModernBoost = false; // false = authentic Timmy/Jan Ray CW bass cut; true = modern CW bass boost
    };

    void prepare (double oversampledSampleRate) noexcept
    {
        sampleRate_ = std::max (1.0, oversampledSampleRate);
        supply_ = PowerSupplyOperatingPoint::solve (SchematicConstants::V_UPlus, true);

        inputStage_.prepare (sampleRate_);
        stage1_.prepare (sampleRate_, supply_);
        trebleCut_.prepare (sampleRate_);
        stage2_.prepare (sampleRate_, supply_);
        outputStage_.prepare (sampleRate_);
    }

    void reset() noexcept
    {
        inputStage_.reset();
        stage1_.reset();
        trebleCut_.reset();
        stage2_.reset();
        outputStage_.reset();
    }

    const PowerSupplyOperatingPoint& getSupplyOperatingPoint() const noexcept { return supply_; }

    /**
     * Process a single sample at the active (oversampled) sample rate.
     * Input and output are in normalized digital full-scale units (1.0 == 0 dBFS == V_RefFullScale).
     */
    inline double processSample (double inputSample, const Parameters& params) noexcept
    {
        using C = SchematicConstants;

        // Convert normalized digital audio to analog guitar pickup voltage
        const double vSrc = inputSample * C::V_RefFullScale;

        // Map BASS pot resistance:
        //  - Authentic Timmy/Jan Ray cut mode: CW increases resistance -> reduces low-end gain into clippers
        //  - Modern boost mode: CW decreases resistance -> increases low-end gain into clippers
        const double bassClamped = std::clamp (params.bassNorm, 0.0, 1.0);
        const double bassResOhm  = params.bassModernBoost
                                       ? (1.0 - bassClamped) * C::R_BassPotMax
                                       : bassClamped * C::R_BassPotMax;

        // Map SATURATION trimmer (TRIM 10k): CW increases saturation -> reduces R_trim toward 0 Ohm
        const double satClamped = std::clamp (params.saturationNorm, 0.0, 1.0);
        const double trimResOhm = (1.0 - satClamped) * C::R_TrimPotMax;

        const double gainClamped   = std::clamp (params.gainNorm, 0.0, 1.0);
        const double trebleClamped = std::clamp (params.trebleNorm, 0.0, 1.0);
        const double volClamped    = std::clamp (params.volumeNorm, 0.0, 1.0);

        // Full circuit signal path:
        // IN -> InputStage -> Stage 1 (IC1B Clipping) -> Treble Cut -> Stage 2 (IC1A +6dB) -> OutputStage
        const double vPin5 = inputStage_.process (vSrc);
        const double vPin7 = stage1_.process (vPin5, gainClamped, bassResOhm, trimResOhm);
        const double vPin3 = trebleCut_.process (vPin7, trebleClamped);
        const double vPin1 = stage2_.process (vPin3);
        const double vOut  = outputStage_.process (vPin1, volClamped);

        // Convert analog voltage back to normalized digital full-scale
        const double digitalOut = vOut / C::V_RefFullScale;
        return std::isfinite (digitalOut) ? digitalOut : 0.0;
    }

private:
    double sampleRate_ = 192000.0;
    PowerSupplyOperatingPoint supply_;

    InputStage          inputStage_;
    Stage1ClippingAmp   stage1_;
    InterStageTrebleCut trebleCut_;
    Stage2RecoveryAmp   stage2_;
    OutputStage         outputStage_;
};

} // namespace janray::dsp
