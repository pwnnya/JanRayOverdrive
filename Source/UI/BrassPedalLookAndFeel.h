#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace janray::ui
{

/**
 * Custom vector LookAndFeel inspired by a brushed solid-brass boutique guitar overdrive pedal
 * (Vemuram Jan Ray aesthetic): dark fluted Bakelite/Davies knobs with brass top caps,
 * recessed top-edge saturation trimmer, vintage hardware controls, and engraved silkscreen styling.
 */
class BrassPedalLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    BrassPedalLookAndFeel();
    ~BrassPedalLookAndFeel() override = default;

    // Color palette constants
    static juce::Colour brassHighlight() noexcept { return juce::Colour (0xFFE5C878); }
    static juce::Colour brassMid()       noexcept { return juce::Colour (0xFFC39C49); }
    static juce::Colour brassDark()      noexcept { return juce::Colour (0xFF8C6723); }
    static juce::Colour inkDark()        noexcept { return juce::Colour (0xFF1A140C); }
    static juce::Colour inkSoft()        noexcept { return juce::Colour (0xFF3A2C18); }
    static juce::Colour creamText()      noexcept { return juce::Colour (0xFFF4E8C6); }
    static juce::Colour ledCrimson()     noexcept { return juce::Colour (0xFFFF2424); }

    void drawRotarySlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider& slider) override;

    void drawButtonBackground (juce::Graphics& g,
                               juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;

    void drawButtonText (juce::Graphics& g,
                         juce::TextButton& button,
                         bool shouldDrawButtonAsHighlighted,
                         bool shouldDrawButtonAsDown) override;

    /** Helper to paint the recessed saturation trimmer knob (TRIM 10k). */
    static void drawRecessedTrimmer (juce::Graphics& g,
                                     juce::Rectangle<float> bounds,
                                     float sliderPosProportional,
                                     float startAngle,
                                     float endAngle,
                                     bool isHovered);

    /** Helper to paint the 5mm red LED (D5) with realistic radial bloom when active. */
    static void drawLedIndicator (juce::Graphics& g,
                                  juce::Rectangle<float> bounds,
                                  bool isLit,
                                  float signalIntensity);

    /** Helper to paint a realistic vector 3PDT mechanical stomp footswitch. */
    static void drawStompFootswitch (juce::Graphics& g,
                                     juce::Rectangle<float> bounds,
                                     bool isDown,
                                     bool isHovered);

    /** Helper to paint a Phillips-head corner enclosure screw. */
    static void drawEnclosureScrew (juce::Graphics& g, juce::Point<float> centre, float radius);

    /** Property key set on sliders that should render as the recessed saturation trimmer. */
    static inline const juce::Identifier kIsTrimmerProperty { "isTrimmerKnob" };
};

} // namespace janray::ui
