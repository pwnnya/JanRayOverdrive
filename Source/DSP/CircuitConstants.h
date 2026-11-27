#pragma once

#include <algorithm>
#include <cmath>

namespace janray::dsp
{

/**
 * Exact component specifications traced from the Vemuram Jan Ray V1.0 schematic
 * (Unit #408, traced 3-6-2013). All values are in standard SI units
 * (Ohms, Farads, Volts, Amperes, V/s).
 */
struct SchematicConstants
{
    // --- Power Supply & Asymmetrical Bias Network ---
    static constexpr double V_UPlus        = 9.0;       // External 9V DC supply (U+)
    static constexpr double R8_Supply      = 100.0;     // R8: 100 Ohm supply series filter resistor
    static constexpr double R9_BiasUpper   = 9100.0;    // R9: 9.1k Ohm VR divider upper resistor
    static constexpr double R10_BiasLower  = 7500.0;    // R10: 7.5k Ohm VR divider lower resistor (~4.07V/9V ratio)
    static constexpr double R11_LedLimit   = 9100.0;    // R11: 9.1k Ohm LED current limiting resistor
    static constexpr double V_LedForward   = 1.85;      // D5: 5mm Red LED forward drop
    static constexpr double I_LM4558_Quiesc = 3.5e-3;   // Dual LM4558N typical quiescent current (~3.5 mA)

    // --- Input Stage ---
    static constexpr double R_SourceNom    = 6800.0;    // Typical guitar pickup / cable source impedance
    static constexpr double R1_PullDown    = 1.0e6;     // R1: 1M Ohm input pull-down to GND
    static constexpr double C2_InputCouple = 47.0e-9;   // C2: 47nF AC coupling capacitor
    static constexpr double C1_RfFilter    = 22.0e-12;  // C1: 22pF RF shunt capacitor to GND
    static constexpr double R2_InputBias   = 1.0e6;     // R2: 1M Ohm bias resistor to VR

    // --- Stage 1: IC1B (LM4558N) Non-Inverting Clipping Amplifier ---
    static constexpr double C3_Feedback    = 47.0e-12;  // C3: 47pF feedback stability / high-freq cap
    static constexpr double R4_GainMin     = 3300.0;    // R4: 3.3k Ohm minimum feedback resistor
    static constexpr double R_GainPotMax   = 500.0e3;   // GAIN: 500kB Linear potentiometer
    static constexpr double R3_ShuntUpper  = 9100.0;    // R3: 9.1k Ohm parallel shunt resistor
    static constexpr double R12_TrimMin    = 680.0;     // R12: 680 Ohm series saturation floor resistor
    static constexpr double R_TrimPotMax   = 10.0e3;    // TRIM: 10k internal saturation trimmer
    static constexpr double C5_MidShunt    = 39.0e-9;   // C5: 39nF shunt capacitor from shared node to VR
    static constexpr double R_BassPotMax   = 50.0e3;    // BASS: 50kB Linear pre-clipping bass-cut pot
    static constexpr double C4_BassShunt   = 1.0e-6;    // C4: 1uF bass shunt capacitor to VR

    // --- 1N4148 Silicon Diode SPICE Parameters (D1, D2, D3, D4, D6) ---
    static constexpr double Diode_Is       = 2.52e-9;   // Saturation current (2.52 nA)
    static constexpr double Diode_Eta      = 1.752;     // Emission coefficient
    static constexpr double Thermal_Vt     = 0.02585;   // Thermal voltage at 300K (25.85 mV)
    static constexpr double SeriesDiodes   = 2.0;       // D1+D2 opposing D4+D3 (2 series diodes per polarity)

    // --- LM4558N Op-Amp Physical Characteristics ---
    static constexpr double LM4558_RailDrop = 1.25;     // Output saturation headroom from VCC / GND rails (V)
    static constexpr double LM4558_SlewRate = 1.0e6;    // Typical LM4558N slew rate (~1.0 V/us)

    // --- Inter-Stage Passive Treble Cut ---
    static constexpr double R_TreblePotMax = 10.0e3;    // TREBLE: 10kB Linear pot
    static constexpr double R5_TrebleMin   = 1200.0;    // R5: 1.2k Ohm series resistor
    static constexpr double C7_TrebleShunt = 47.0e-9;   // C7: 47nF shunt capacitor to GND

    // --- Stage 2: IC1A (LM4558N) Recovery Amplifier ---
    static constexpr double R6_RecFeedback = 3300.0;    // R6: 3.3k Ohm feedback resistor
    static constexpr double C8_RecSmooth   = 150.0e-12; // C8: 150pF feedback HF smoothing capacitor
    static constexpr double R7_RecShunt    = 3300.0;    // R7: 3.3k Ohm shunt resistor to VR (+6 dB gain)

    // --- Output Stage ---
    static constexpr double C9_OutCouple   = 1.0e-6;    // C9: 1uF output DC blocking capacitor
    static constexpr double R_VolumePot    = 10.0e3;    // VOLUME: 10kB Linear pot (mapped with audio taper)
    static constexpr double R_LoadNom      = 1.0e6;     // Downstream amplifier / interface input impedance

    // --- Digital Full-Scale <-> Analog Voltage Reference ---
    // 0 dBFS = 1.5 V peak (-12 dBFS guitar DI = 0.375 V peak single-coil, -6 dBFS = 0.75 V humbucker)
    static constexpr double V_RefFullScale = 1.5;
};

/**
 * Exact DC operating point of the Jan Ray power supply (U+ -> D6 -> R8 -> VCC -> R9/R10 -> VR).
 * Because R9 (9.1k) > R10 (7.5k), VR sits at 45.18% of VCC (~3.56V under load, ~4.07V at 9V),
 * creating subtle asymmetrical positive vs. negative headroom in LM4558N Stages 1 and 2.
 */
struct PowerSupplyOperatingPoint
{
    double vcc       = 7.88; // Rail voltage at IC1 Pin 8 after D6 (1N4148) and R8 (100 Ohm)
    double vr        = 3.56; // Asymmetrical virtual ground reference (R10 / (R9 + R10) * VCC)
    double vSwingPos = 3.07; // Positive output swing above VR before positive rail saturation
    double vSwingNeg = 2.31; // Negative output swing magnitude below VR before negative rail saturation

    static PowerSupplyOperatingPoint solve (double vSupply = SchematicConstants::V_UPlus,
                                            bool ledEngaged = true) noexcept
    {
        using C = SchematicConstants;
        const double etaVt = C::Diode_Eta * C::Thermal_Vt;
        const double invRDiv = 1.0 / (C::R9_BiasUpper + C::R10_BiasLower);
        const double invRLed = ledEngaged ? (1.0 / C::R11_LedLimit) : 0.0;

        // Solve VCC + V_D6(I_total) + I_total * R8 = V_UPlus via Newton-Raphson
        double vcc = vSupply - 1.0;
        for (int i = 0; i < 24; ++i)
        {
            const double iDiv = vcc * invRDiv;
            const double iLed = (ledEngaged && vcc > C::V_LedForward)
                                    ? (vcc - C::V_LedForward) * invRLed
                                    : 0.0;
            const double iTotal = std::max (1.0e-6, C::I_LM4558_Quiesc + iDiv + iLed);
            const double vD6 = etaVt * std::log (iTotal / C::Diode_Is + 1.0);
            const double residual = vcc + vD6 + iTotal * C::R8_Supply - vSupply;

            const double diDv = invRDiv + ((ledEngaged && vcc > C::V_LedForward) ? invRLed : 0.0);
            const double deriv = 1.0 + (etaVt / (iTotal + C::Diode_Is) + C::R8_Supply) * diDv;

            const double step = residual / deriv;
            vcc -= step;
            if (std::abs (step) < 1.0e-12)
                break;
        }

        const double vr = vcc * (C::R10_BiasLower / (C::R9_BiasUpper + C::R10_BiasLower));
        const double vHigh = std::max (vr + 0.5, vcc - C::LM4558_RailDrop);
        const double vLow  = std::min (vr - 0.5, C::LM4558_RailDrop);

        PowerSupplyOperatingPoint op;
        op.vcc       = vcc;
        op.vr        = vr;
        op.vSwingPos = vHigh - vr;
        op.vSwingNeg = vr - vLow;
        return op;
    }
};

} // namespace janray::dsp
