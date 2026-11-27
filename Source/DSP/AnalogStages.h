#pragma once

#include "CircuitConstants.h"

#include <algorithm>
#include <cmath>

namespace janray::dsp
{

/**
 * C2-continuous asymmetrical op-amp rail saturator.
 * Linear inside [-knee*vNeg, +knee*vPos] to match high open-loop op-amp linearity,
 * then smoothly compresses asymptotically into the asymmetrical rails derived from VR.
 */
inline double applyAsymmetricalRailClip (double v, double vPos, double vNeg, double kneeRatio = 0.72) noexcept
{
    if (v >= 0.0)
    {
        const double vk = kneeRatio * vPos;
        if (v <= vk)
            return v;
        const double span = vPos - vk;
        return vk + span * std::tanh ((v - vk) / span);
    }
    else
    {
        const double vk = kneeRatio * vNeg;
        if (-v <= vk)
            return v;
        const double span = vNeg - vk;
        return -(vk + span * std::tanh ((-v - vk) / span));
    }
}

/**
 * C2-continuous LM4558N slew-rate limiter.
 * Preserves linear slope for normal audio transients and smoothly rounds
 * extreme dv/dt edges that exceed the LM4558N ~1.0 V/us slew limit.
 */
class OpAmpSlewLimiter
{
public:
    void prepare (double sampleRate, double slewRateVPerSec = SchematicConstants::LM4558_SlewRate) noexcept
    {
        maxStep_ = std::max (1.0e-4, slewRateVPerSec / std::max (1.0, sampleRate));
        kneeStep_ = 0.75 * maxStep_;
        spanStep_ = maxStep_ - kneeStep_;
        reset();
    }

    void reset() noexcept { prevOut_ = 0.0; }

    inline double process (double target) noexcept
    {
        const double dv = target - prevOut_;
        const double absDv = std::abs (dv);
        double limitedDv = dv;

        if (absDv > kneeStep_)
        {
            const double sign = (dv >= 0.0) ? 1.0 : -1.0;
            limitedDv = sign * (kneeStep_ + spanStep_ * std::tanh ((absDv - kneeStep_) / spanStep_));
        }

        prevOut_ += limitedDv;
        return prevOut_;
    }

private:
    double maxStep_  = 2.6;
    double kneeStep_ = 1.95;
    double spanStep_ = 0.65;
    double prevOut_  = 0.0;
};

/**
 * Input Stage:
 *   v_src --[R_src]--> n1 --[C2 47nF]--> n2 (IC1B Pin 5)
 *                       |                |--> [C1 22pF] -> GND
 *                     [R1 1M]            |--> [R2 1M]   -> VR (AC GND)
 *                       |
 *                      GND
 * Solved exactly using trapezoidal (Tustin) nodal companion models.
 */
class InputStage
{
public:
    void prepare (double sampleRate) noexcept
    {
        using C = SchematicConstants;
        const double T = 1.0 / std::max (1.0, sampleRate);

        gSrc_ = 1.0 / C::R_SourceNom;
        gR1_  = 1.0 / C::R1_PullDown;
        gR2_  = 1.0 / C::R2_InputBias;
        gC2_  = 2.0 * C::C2_InputCouple / T;
        gC1_  = 2.0 * C::C1_RfFilter / T;

        // Precompute 2x2 nodal admittance matrix inverse:
        // [ gSrc + gR1 + gC2,   -gC2            ] [ v1 ] = [ gSrc*vin - ieqC2 ]
        // [ -gC2,               gC2 + gC1 + gR2 ] [ v2 ] = [ ieqC2 - ieqC1    ]
        a11_ = gSrc_ + gR1_ + gC2_;
        a22_ = gC2_ + gC1_ + gR2_;
        invDet_ = 1.0 / (a11_ * a22_ - gC2_ * gC2_);

        reset();
    }

    void reset() noexcept
    {
        ieqC2_ = 0.0;
        ieqC1_ = 0.0;
    }

    inline double process (double vSrc) noexcept
    {
        const double b1 = gSrc_ * vSrc - ieqC2_;
        const double b2 = ieqC2_ - ieqC1_;

        const double v1 = (a22_ * b1 + gC2_ * b2) * invDet_;
        const double v2 = (gC2_ * b1 + a11_ * b2) * invDet_;

        const double vC2 = v1 - v2;
        const double iC2 = gC2_ * vC2 + ieqC2_;
        ieqC2_ = -gC2_ * vC2 - iC2;

        const double iC1 = gC1_ * v2 + ieqC1_;
        ieqC1_ = -gC1_ * v2 - iC1;

        return v2;
    }

private:
    double gSrc_ = 0.0, gR1_ = 0.0, gR2_ = 0.0, gC2_ = 0.0, gC1_ = 0.0;
    double a11_ = 1.0, a22_ = 1.0, invDet_ = 1.0;
    double ieqC2_ = 0.0, ieqC1_ = 0.0;
};

/**
 * Stage 1 — Non-Inverting Clipping Amplifier (IC1B, LM4558N)
 *
 * Exact schematic topology:
 *  - Shunt network (Pin 6 -> VR):
 *      Pin 6 --[ R3 (9.1k) || (R12 (680R) + TRIM (0..10k)) ]--> Node A
 *      Node A --[ C5 (39nF) ]--> VR
 *      Node A --[ BASS (0..50k) + C4 (1uF) ]--> VR
 *  - Nonlinear feedback network (Pin 7 -> Pin 6):
 *      C3 (47pF) || (R4 (3.3k) + GAIN (0..500k)) || (D1+D2) || (D4+D3)
 *      where D1..D4 are 1N4148 silicon diodes modeled by the exact Shockley equation:
 *      I_diodes(v_fb) = 2 * Is * sinh(v_fb / (2 * eta * Vt))
 *  - Solved per sample with exact trapezoidal companion models + damped Newton-Raphson,
 *    followed by LM4558N slew-rate limiting and asymmetrical VR-referenced rail saturation.
 */
class Stage1ClippingAmp
{
public:
    void prepare (double sampleRate, const PowerSupplyOperatingPoint& supply) noexcept
    {
        using C = SchematicConstants;
        const double T = 1.0 / std::max (1.0, sampleRate);

        supply_ = supply;
        gC5_    = 2.0 * C::C5_MidShunt / T;
        rC4_    = T / (2.0 * C::C4_BassShunt);
        gC3_    = 2.0 * C::C3_Feedback / T;
        gR3_    = 1.0 / C::R3_ShuntUpper;

        twoEtaVt_    = C::SeriesDiodes * C::Diode_Eta * C::Thermal_Vt;
        invTwoEtaVt_ = 1.0 / twoEtaVt_;
        twoIs_       = 2.0 * C::Diode_Is;
        twoIsScaled_ = twoIs_ * invTwoEtaVt_;

        slewLimiter_.prepare (sampleRate, C::LM4558_SlewRate);
        reset();
    }

    void reset() noexcept
    {
        ieqC5_ = 0.0;
        veqC4_ = 0.0;
        ieqC3_ = 0.0;
        vFbPrev_ = 0.0;
        slewLimiter_.reset();
    }

    /**
     * @param vIn         Input voltage at IC1B Pin 5 (AC-referenced to VR)
     * @param gainNorm    GAIN knob [0, 1] -> R_gain = 0..500k Ohm
     * @param bassResOhm  BASS pot effective resistance [0, 50k Ohm]
     * @param trimResOhm  TRIM pot effective resistance [0, 10k Ohm] (0 = max saturation)
     */
    inline double process (double vIn, double gainNorm, double bassResOhm, double trimResOhm) noexcept
    {
        using C = SchematicConstants;

        // 1. Exact linear trapezoidal nodal solution of shunt network (Pin 6 -> Node A -> VR)
        const double gTop  = gR3_ + 1.0 / (C::R12_TrimMin + trimResOhm);
        const double gBass = 1.0 / (bassResOhm + rC4_);

        const double vA = (gTop * vIn - ieqC5_ + gBass * veqC4_) / (gTop + gC5_ + gBass);
        const double iShunt = gTop * (vIn - vA);

        // Update shunt capacitor companion states
        const double iC5 = gC5_ * vA + ieqC5_;
        ieqC5_ = -gC5_ * vA - iC5;

        const double iC4 = gBass * (vA - veqC4_);
        const double vC4 = vA - bassResOhm * iC4;
        veqC4_ = 2.0 * vC4 - veqC4_;

        // 2. Nonlinear feedback loop KCL at Pin 6:
        //    (G_fb + G_C3) * v_fb + 2*Is*sinh(v_fb / (2*eta*Vt)) = i_shunt - Ieq_C3
        const double rFb  = C::R4_GainMin + gainNorm * C::R_GainPotMax;
        const double gLin = (1.0 / rFb) + gC3_;
        const double rhs  = iShunt - ieqC3_;

        // Guaranteed-bounded initial guess combining previous state and analytic envelope
        const double vLinGuess = rhs / gLin;
        const double absRhs = std::abs (rhs);
        const double vDioBound = twoEtaVt_ * std::asinh (absRhs / twoIs_);
        const double maxAbsV   = std::min (std::abs (vLinGuess), vDioBound);

        double v = vFbPrev_;
        if (std::abs (v) > maxAbsV || (v * rhs < 0.0 && maxAbsV > 0.05))
            v = (rhs >= 0.0 ? 1.0 : -1.0) * maxAbsV;
        v = std::clamp (v, -2.5, 2.5);

        // Strictly monotone, C-infinity Newton-Raphson with step damping
        constexpr double maxExpArg = 35.0;
        constexpr double maxStepV  = 0.25;
        constexpr double tolV      = 1.0e-10;

        for (int iter = 0; iter < 16; ++iter)
        {
            const double x = std::clamp (v * invTwoEtaVt_, -maxExpArg, maxExpArg);
            const double ex = std::exp (x);
            const double emx = 1.0 / ex;
            const double sinhX = 0.5 * (ex - emx);
            const double coshX = 0.5 * (ex + emx);

            const double f  = gLin * v + twoIs_ * sinhX - rhs;
            const double df = gLin + twoIsScaled_ * coshX;

            const double dv = std::clamp (f / df, -maxStepV, maxStepV);
            v -= dv;

            if (std::abs (dv) < tolV)
                break;
        }

        if (! std::isfinite (v))
            v = 0.0;

        vFbPrev_ = v;

        // Update C3 (47pF) companion state
        const double iC3 = gC3_ * v + ieqC3_;
        ieqC3_ = -gC3_ * v - iC3;

        // 3. Ideal op-amp output + LM4558N slew-rate limiting + asymmetrical VR rail saturation
        const double vIdeal = vIn + v;
        const double vSlewed = slewLimiter_.process (vIdeal);
        return applyAsymmetricalRailClip (vSlewed, supply_.vSwingPos, supply_.vSwingNeg);
    }

private:
    PowerSupplyOperatingPoint supply_;
    double gC5_ = 0.0, rC4_ = 0.0, gC3_ = 0.0, gR3_ = 0.0;
    double twoEtaVt_ = 0.090578, invTwoEtaVt_ = 11.04, twoIs_ = 5.04e-9, twoIsScaled_ = 5.56e-8;
    double ieqC5_ = 0.0, veqC4_ = 0.0, ieqC3_ = 0.0, vFbPrev_ = 0.0;
    OpAmpSlewLimiter slewLimiter_;
};

/**
 * Inter-Stage Passive Treble Cut:
 *   v_out1 --[ TREBLE (0..10k) + R5 (1.2k) ]--> n_pin3 --[ C7 (47nF) ]--> GND
 * Exact 1st-order trapezoidal RC filter (fc = 302 Hz to 2.82 kHz).
 * Clockwise treble reduces resistance (more brightness), matching Jan Ray V1.0 schematic.
 */
class InterStageTrebleCut
{
public:
    void prepare (double sampleRate) noexcept
    {
        const double T = 1.0 / std::max (1.0, sampleRate);
        gC7_ = 2.0 * SchematicConstants::C7_TrebleShunt / T;
        reset();
    }

    void reset() noexcept { ieqC7_ = 0.0; }

    inline double process (double vIn, double trebleNorm) noexcept
    {
        using C = SchematicConstants;
        const double rSeries = C::R5_TrebleMin + (1.0 - trebleNorm) * C::R_TreblePotMax;
        const double gSeries = 1.0 / rSeries;

        const double vOut = (gSeries * vIn - ieqC7_) / (gSeries + gC7_);
        const double iC7 = gC7_ * vOut + ieqC7_;
        ieqC7_ = -gC7_ * vOut - iC7;
        return vOut;
    }

private:
    double gC7_ = 0.0;
    double ieqC7_ = 0.0;
};

/**
 * Stage 2 — Recovery Amplifier (IC1A, LM4558N):
 *   Non-inverting gain stage:
 *     R6 (3.3k) || C8 (150pF) in feedback, R7 (3.3k) to VR.
 *   Transfer function:
 *     H(s) = 1 + (R6 / R7) / (1 + s * R6 * C8) = (2 + s * R6 * C8) / (1 + s * R6 * C8)
 *   (+6.02 dB clean recovery gain + high-frequency smoothing shelf, followed by
 *    LM4558N slew-rate limiting and asymmetrical VR-referenced rail saturation).
 */
class Stage2RecoveryAmp
{
public:
    void prepare (double sampleRate, const PowerSupplyOperatingPoint& supply) noexcept
    {
        using C = SchematicConstants;
        const double T = 1.0 / std::max (1.0, sampleRate);

        supply_ = supply;
        gR6_ = 1.0 / C::R6_RecFeedback;
        gR7_ = 1.0 / C::R7_RecShunt;
        gC8_ = 2.0 * C::C8_RecSmooth / T;
        invGFeedback_ = 1.0 / (gR6_ + gC8_);

        slewLimiter_.prepare (sampleRate, C::LM4558_SlewRate);
        reset();
    }

    void reset() noexcept
    {
        ieqC8_ = 0.0;
        slewLimiter_.reset();
    }

    inline double process (double vIn) noexcept
    {
        // KCL at Pin 2 (virtual short v2 = vIn):
        // i_shunt = gR7 * vIn = (gR6 + gC8) * v_fb + ieqC8
        const double vFb = (gR7_ * vIn - ieqC8_) * invGFeedback_;

        const double iC8 = gC8_ * vFb + ieqC8_;
        ieqC8_ = -gC8_ * vFb - iC8;

        const double vIdeal = vIn + vFb;
        const double vSlewed = slewLimiter_.process (vIdeal);
        return applyAsymmetricalRailClip (vSlewed, supply_.vSwingPos, supply_.vSwingNeg);
    }

private:
    PowerSupplyOperatingPoint supply_;
    double gR6_ = 0.0, gR7_ = 0.0, gC8_ = 0.0, invGFeedback_ = 1.0;
    double ieqC8_ = 0.0;
    OpAmpSlewLimiter slewLimiter_;
};

/**
 * Output Stage:
 *   IC1A Pin 1 --[ C9 (1uF) ]--> VOLUME (10kB || R_load) --> smooth audio taper --> OUT
 * Plus a gentle 5 Hz final DC blocker to strip any tiny residual DC shift from
 * asymmetrical rail saturation.
 */
class OutputStage
{
public:
    void prepare (double sampleRate) noexcept
    {
        using C = SchematicConstants;
        const double fs = std::max (1.0, sampleRate);
        const double T = 1.0 / fs;

        // Exact C9 (1uF) + (VOLUME 10k || R_load 1M) trapezoidal high-pass (~16.07 Hz)
        const double rTotal = (C::R_VolumePot * C::R_LoadNom) / (C::R_VolumePot + C::R_LoadNom);
        gLoad_ = 1.0 / rTotal;
        gC9_   = 2.0 * C::C9_OutCouple / T;
        invGTotal_ = 1.0 / (gC9_ + gLoad_);

        // Final 5 Hz 1-pole DC blocker
        constexpr double twoPi = 6.28318530717958647692;
        dcCoeff_ = std::exp (-twoPi * 5.0 / fs);

        reset();
    }

    void reset() noexcept
    {
        ieqC9_ = 0.0;
        dcPrevIn_ = 0.0;
        dcPrevOut_ = 0.0;
    }

    /**
     * Maps normalized linear volume [0, 1] to a smooth boutique audio taper:
     * 0.0 -> 0.0 (-inf dB), 0.5 -> ~0.24 (-12.4 dB), 1.0 -> 1.0 (0 dB).
     */
    static inline double mapAudioTaper (double volumeNorm) noexcept
    {
        const double p = std::clamp (volumeNorm, 0.0, 1.0);
        if (p <= 0.0)
            return 0.0;
        // Classic 10:1 logarithmic audio taper (smooth down to true zero)
        return (std::pow (10.0, p) - 1.0) / 9.0;
    }

    inline double process (double vIn, double volumeNorm) noexcept
    {
        // C9 (1uF) + 10k pot high-pass
        const double vPotTop = (gC9_ * vIn + ieqC9_) * invGTotal_;
        const double vC9 = vIn - vPotTop;
        const double iC9 = gC9_ * vC9 + ieqC9_;
        ieqC9_ = -gC9_ * vC9 - iC9;

        const double vVol = vPotTop * mapAudioTaper (volumeNorm);

        // Final DC blocker
        const double y = vVol - dcPrevIn_ + dcCoeff_ * dcPrevOut_;
        dcPrevIn_ = vVol;
        dcPrevOut_ = y;
        return y;
    }

private:
    double gLoad_ = 0.0, gC9_ = 0.0, invGTotal_ = 1.0;
    double ieqC9_ = 0.0;
    double dcCoeff_ = 0.999;
    double dcPrevIn_ = 0.0, dcPrevOut_ = 0.0;
};

} // namespace janray::dsp
