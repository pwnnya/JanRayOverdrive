#include "DSP/JanRayChannelDSP.h"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
constexpr double kTwoPi = 6.28318530717958647692;

void expect (bool condition, const std::string& msg)
{
    if (! condition)
        throw std::runtime_error ("TEST FAILED: " + msg);
}

double measureSineRms (janray::dsp::JanRayChannelDSP& dsp,
                       double sampleRate,
                       double freqHz,
                       double amplitude,
                       const janray::dsp::JanRayChannelDSP::Parameters& params,
                       int settleSamples = 8000,
                       int measureSamples = 16000)
{
    dsp.prepare (sampleRate);
    double sumSq = 0.0;
    const int total = settleSamples + measureSamples;
    for (int n = 0; n < total; ++n)
    {
        const double x = amplitude * std::sin (kTwoPi * freqHz * static_cast<double> (n) / sampleRate);
        const double y = dsp.processSample (x, params);
        expect (std::isfinite (y), "Output must remain finite");
        if (n >= settleSamples)
            sumSq += y * y;
    }
    return std::sqrt (sumSq / static_cast<double> (measureSamples));
}

void testPowerSupplyAsymmetry()
{
    const auto op = janray::dsp::PowerSupplyOperatingPoint::solve (9.0, true);
    const double expectedRatio = 7500.0 / (9100.0 + 7500.0);
    const double actualRatio = op.vr / op.vcc;

    expect (op.vcc > 7.5 && op.vcc < 8.4, "VCC after D6 + R8 should be ~7.9V");
    expect (std::abs (actualRatio - expectedRatio) < 1.0e-6, "VR/VCC ratio must match R10/(R9+R10)");
    expect (op.vSwingPos > op.vSwingNeg * 1.2, "Positive rail swing must exceed negative swing due to R9/R10 bias");
    std::cout << "[PASS] Power supply & asymmetrical VR bias (VCC=" << op.vcc
              << "V, VR=" << op.vr << "V, +" << op.vSwingPos << "V / -" << op.vSwingNeg << "V)\n";
}

void testInterStageTrebleCutCornerFrequencies()
{
    const double fs = 192000.0; // 4x oversampled 48kHz
    janray::dsp::InterStageTrebleCut tc;

    auto measureGainDb = [&] (double trebleNorm, double freqHz)
    {
        tc.prepare (fs);
        const int settle = 12000;
        const int measure = 24000;
        double inSq = 0.0, outSq = 0.0;
        for (int n = 0; n < settle + measure; ++n)
        {
            const double x = std::sin (kTwoPi * freqHz * static_cast<double> (n) / fs);
            const double y = tc.process (x, trebleNorm);
            if (n >= settle)
            {
                inSq += x * x;
                outSq += y * y;
            }
        }
        return 10.0 * std::log10 (outSq / inSq);
    };

    // Min treble: R = 11.2k, C7 = 47nF -> fc = 302.3 Hz (-3.01 dB)
    const double gainMinAt302 = measureGainDb (0.0, 302.34);
    expect (std::abs (gainMinAt302 - (-3.01)) < 0.25, "Min treble -3dB point should be ~302 Hz");

    // Max treble: R = 1.2k, C7 = 47nF -> fc = 2822 Hz (-3.01 dB)
    const double gainMaxAt2822 = measureGainDb (1.0, 2821.8);
    expect (std::abs (gainMaxAt2822 - (-3.01)) < 0.25, "Max treble -3dB point should be ~2822 Hz");

    std::cout << "[PASS] Inter-stage treble cut corners (" << gainMinAt302
              << " dB @ 302Hz, " << gainMaxAt2822 << " dB @ 2822Hz)\n";
}

void testStage2RecoveryGain()
{
    const double fs = 192000.0;
    const auto op = janray::dsp::PowerSupplyOperatingPoint::solve (9.0, true);
    janray::dsp::Stage2RecoveryAmp stage2;
    stage2.prepare (fs, op);

    double inSq = 0.0, outSq = 0.0;
    for (int n = 0; n < 10000; ++n)
    {
        const double x = 0.1 * std::sin (kTwoPi * 1000.0 * static_cast<double> (n) / fs);
        const double y = stage2.process (x);
        if (n >= 2000)
        {
            inSq += x * x;
            outSq += y * y;
        }
    }
    const double gainDb = 10.0 * std::log10 (outSq / inSq);
    expect (std::abs (gainDb - 6.02) < 0.05, "Stage 2 clean recovery gain must be +6.02 dB");
    std::cout << "[PASS] Stage 2 IC1A recovery gain (" << gainDb << " dB)\n";
}

void testBassTaperAndSaturationBehavior()
{
    janray::dsp::JanRayChannelDSP dsp;
    const double fs = 192000.0;

    // Small signal so we measure clean pre-clipping EQ response
    janray::dsp::JanRayChannelDSP::Parameters p;
    p.volumeNorm = 1.0;
    p.gainNorm = 0.35;
    p.trebleNorm = 1.0;
    p.saturationNorm = 0.5;

    // Classic Timmy/Jan Ray Cut Mode: higher bass knob -> higher resistance -> LESS bass
    p.bassModernBoost = false;
    p.bassNorm = 0.0;
    const double lowBassAt0Classic = measureSineRms (dsp, fs, 85.0, 0.02, p);
    p.bassNorm = 1.0;
    const double lowBassAt1Classic = measureSineRms (dsp, fs, 85.0, 0.02, p);
    expect (lowBassAt0Classic > lowBassAt1Classic * 1.5,
            "Classic Bass Cut mode must reduce 85 Hz gain as knob increases");

    // Modern Boost Mode: higher bass knob -> lower resistance -> MORE bass
    p.bassModernBoost = true;
    p.bassNorm = 0.0;
    const double lowBassAt0Modern = measureSineRms (dsp, fs, 85.0, 0.02, p);
    p.bassNorm = 1.0;
    const double lowBassAt1Modern = measureSineRms (dsp, fs, 85.0, 0.02, p);
    expect (lowBassAt1Modern > lowBassAt0Modern * 1.5,
            "Modern Boost mode must increase 85 Hz gain as knob increases");

    // Saturation trimmer (TRIM 10k) increases Stage 1 small-signal drive gain by ~7.5x
    // Use small linear amplitude (0.001 = 1.5 mV) well below diode conduction threshold
    p.bassModernBoost = false;
    p.bassNorm = 0.0;
    p.gainNorm = 0.25;
    p.saturationNorm = 0.0;
    const double rmsLowSat = measureSineRms (dsp, fs, 1000.0, 0.001, p);
    p.saturationNorm = 1.0;
    const double rmsHighSat = measureSineRms (dsp, fs, 1000.0, 0.001, p);
    expect (rmsHighSat > rmsLowSat * 5.0,
            "Saturation trimmer must substantially raise Stage 1 drive gain");

    std::cout << "[PASS] Pre-clipping Bass taper (Cut/Boost) & Saturation TRIM response\n";
}

void testClippingHarmonicsDcAndStability()
{
    janray::dsp::JanRayChannelDSP dsp;
    janray::dsp::JanRayChannelDSP::Parameters p;
    p.volumeNorm = 0.8;
    p.gainNorm = 1.0;
    p.bassNorm = 0.0;
    p.trebleNorm = 1.0;
    p.saturationNorm = 1.0;

    // Volume = 0 must output silence
    auto pZero = p;
    pZero.volumeNorm = 0.0;
    const double silentRms = measureSineRms (dsp, 192000.0, 440.0, 0.5, pZero, 4000, 4000);
    expect (silentRms < 1.0e-12, "Volume = 0 must produce true silence");

    // Test high-drive clipping + residual DC blocking + stability across sample rates
    const double rates[] = { 44100.0, 48000.0, 176400.0, 192000.0, 384000.0 };
    for (double fs : rates)
    {
        dsp.prepare (fs);
        double dcSum = 0.0;
        double peak = 0.0;
        const int settle = static_cast<int> (fs * 0.4);
        const int measure = static_cast<int> (fs * 0.2);

        // Hit with an extreme +20 dBFS transient first to stress-test Newton-Raphson solver
        for (int i = 0; i < 64; ++i)
        {
            const double y = dsp.processSample ((i % 2 == 0) ? 10.0 : -10.0, p);
            expect (std::isfinite (y), "Solver must survive +/-10.0 extreme impulse without NaN/Inf");
        }

        for (int n = 0; n < settle + measure; ++n)
        {
            const double x = 0.8 * std::sin (kTwoPi * 440.0 * static_cast<double> (n) / fs);
            const double y = dsp.processSample (x, p);
            expect (std::isfinite (y) && std::abs (y) < 10.0, "Clipped output must stay bounded");
            if (n >= settle)
            {
                dcSum += y;
                peak = std::max (peak, std::abs (y));
            }
        }
        const double dcMean = std::abs (dcSum / static_cast<double> (measure));
        expect (peak > 0.3 && peak < 2.5, "Clipped output peak should stay in realistic overdrive range");
        expect (dcMean < 5.0e-3, "Final DC blocker must eliminate residual asymmetrical DC offset");
    }

    std::cout << "[PASS] Nonlinear clipping, DC blocking, silence floor, and multi-rate stability\n";
}

} // namespace

int main()
{
    try
    {
        testPowerSupplyAsymmetry();
        testInterStageTrebleCutCornerFrequencies();
        testStage2RecoveryGain();
        testBassTaperAndSaturationBehavior();
        testClippingHarmonicsDcAndStability();
        std::cout << "ALL JAN RAY V1.0 DSP VERIFICATION TESTS PASSED.\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
