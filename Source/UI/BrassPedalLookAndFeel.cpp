#include "BrassPedalLookAndFeel.h"

#include <cmath>

namespace janray::ui
{

BrassPedalLookAndFeel::BrassPedalLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, inkDark());
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, inkDark());
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xFF211A10));
    setColour (juce::TooltipWindow::textColourId, creamText());
    setColour (juce::TooltipWindow::outlineColourId, brassMid());
}

void BrassPedalLookAndFeel::drawRotarySlider (juce::Graphics& g,
                                              int x, int y, int width, int height,
                                              float sliderPosProportional,
                                              float rotaryStartAngle,
                                              float rotaryEndAngle,
                                              juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();

    if (static_cast<bool> (slider.getProperties().getWithDefault (kIsTrimmerProperty, false)))
    {
        drawRecessedTrimmer (g, bounds, sliderPosProportional,
                             rotaryStartAngle, rotaryEndAngle,
                             slider.isMouseOverOrDragging());
        return;
    }

    const float side = std::min (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const float outerRadius = side * 0.46f;
    const float knobRadius  = outerRadius * 0.80f;
    const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

    // 1. Engraved radial scale ticks around the dial (0..10 -> 11 ticks)
    for (int i = 0; i <= 10; ++i)
    {
        const float t = static_cast<float> (i) / 10.0f;
        const float tickAngle = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
        const bool isMajor = (i == 0 || i == 5 || i == 10);
        const float rInner = outerRadius * (isMajor ? 0.88f : 0.91f);
        const float rOuter = outerRadius * (isMajor ? 1.03f : 0.99f);

        const float sinA = std::sin (tickAngle);
        const float cosA = -std::cos (tickAngle);
        const juce::Point<float> p1 (centre.x + sinA * rInner, centre.y + cosA * rInner);
        const juce::Point<float> p2 (centre.x + sinA * rOuter, centre.y + cosA * rOuter);

        g.setColour (inkDark().withAlpha (isMajor ? 0.85f : 0.50f));
        g.drawLine ({ p1, p2 }, isMajor ? 1.8f : 1.1f);
    }

    // 2. Soft ambient + directional cast shadow on the brushed brass enclosure
    g.setColour (juce::Colours::black.withAlpha (0.36f));
    g.fillEllipse (centre.x - knobRadius + 3.5f,
                   centre.y - knobRadius + 5.5f,
                   knobRadius * 2.0f,
                   knobRadius * 2.0f);

    // 3. Fluted vintage black Bakelite skirted body (12 subtle scallops)
    {
        juce::Path skirtPath;
        constexpr int numFlutes = 12;
        constexpr int steps = numFlutes * 8;
        for (int i = 0; i <= steps; ++i)
        {
            const float theta = angle + (static_cast<float> (i) / static_cast<float> (steps)) * juce::MathConstants<float>::twoPi;
            const float ripple = 0.032f * std::cos (static_cast<float> (numFlutes) * (theta - angle));
            const float r = knobRadius * (0.985f + ripple);
            const float px = centre.x + std::sin (theta) * r;
            const float py = centre.y - std::cos (theta) * r;
            if (i == 0)
                skirtPath.startNewSubPath (px, py);
            else
                skirtPath.lineTo (px, py);
        }
        skirtPath.closeSubPath();

        juce::ColourGradient bodyGrad (juce::Colour (0xFF3A352E), centre.x - knobRadius * 0.55f, centre.y - knobRadius * 0.55f,
                                       juce::Colour (0xFF100E0C), centre.x + knobRadius * 0.65f, centre.y + knobRadius * 0.65f,
                                       false);
        g.setGradientFill (bodyGrad);
        g.fillPath (skirtPath);

        g.setColour (juce::Colour (0xFF5A5246).withAlpha (slider.isMouseOverOrDragging() ? 0.75f : 0.45f));
        g.strokePath (skirtPath, juce::PathStrokeType (1.0f));
    }

    // 4. Inner brushed brass/gold metallic top cap
    const float capRadius = knobRadius * 0.72f;
    {
        juce::ColourGradient capGrad (brassHighlight(), centre.x - capRadius * 0.6f, centre.y - capRadius * 0.7f,
                                      brassDark(),      centre.x + capRadius * 0.7f, centre.y + capRadius * 0.7f,
                                      false);
        capGrad.addColour (0.48, brassMid());
        g.setGradientFill (capGrad);
        g.fillEllipse (centre.x - capRadius, centre.y - capRadius, capRadius * 2.0f, capRadius * 2.0f);

        // Subtle concentric lathe sheen rings
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.drawEllipse (centre.x - capRadius * 0.85f, centre.y - capRadius * 0.85f,
                       capRadius * 1.70f, capRadius * 1.70f, 0.7f);

        g.setColour (inkDark().withAlpha (0.55f));
        g.drawEllipse (centre.x - capRadius, centre.y - capRadius, capRadius * 2.0f, capRadius * 2.0f, 1.1f);
    }

    // 5. High-contrast vintage cream/ivory pointer indicator line
    {
        juce::Path pointer;
        const float pointerLen = knobRadius * 0.78f;
        const float pointerW   = std::max (2.2f, knobRadius * 0.085f);
        pointer.addRoundedRectangle (-pointerW * 0.5f, -knobRadius * 0.92f, pointerW, pointerLen * 0.58f, pointerW * 0.45f);
        pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));

        g.setColour (inkDark().withAlpha (0.45f));
        g.fillPath (pointer, juce::AffineTransform::translation (0.8f, 1.0f));

        g.setColour (creamText());
        g.fillPath (pointer);
    }
}

void BrassPedalLookAndFeel::drawRecessedTrimmer (juce::Graphics& g,
                                                 juce::Rectangle<float> bounds,
                                                 float sliderPosProportional,
                                                 float startAngle,
                                                 float endAngle,
                                                 bool isHovered)
{
    const float side = std::min (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const float wellRadius = side * 0.44f;
    const float dialRadius = wellRadius * 0.76f;
    const float angle = startAngle + sliderPosProportional * (endAngle - startAngle);

    // Subtle scale arc around the recessed well
    {
        juce::Path arc;
        arc.addCentredArc (centre.x, centre.y, wellRadius * 1.12f, wellRadius * 1.12f,
                           0.0f, startAngle, endAngle, true);
        g.setColour (inkDark().withAlpha (0.45f));
        g.strokePath (arc, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path activeArc;
        activeArc.addCentredArc (centre.x, centre.y, wellRadius * 1.12f, wellRadius * 1.12f,
                                 0.0f, startAngle, angle, true);
        g.setColour (inkDark().withAlpha (0.90f));
        g.strokePath (activeArc, juce::PathStrokeType (1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Recessed dark cavity bezel
    {
        juce::ColourGradient wellGrad (juce::Colour (0xFF0E0B07), centre.x - wellRadius * 0.5f, centre.y - wellRadius * 0.5f,
                                       juce::Colour (0xFF3E301B), centre.x + wellRadius * 0.6f, centre.y + wellRadius * 0.6f,
                                       false);
        g.setGradientFill (wellGrad);
        g.fillEllipse (centre.x - wellRadius, centre.y - wellRadius, wellRadius * 2.0f, wellRadius * 2.0f);

        g.setColour (brassHighlight().withAlpha (isHovered ? 0.75f : 0.45f));
        g.drawEllipse (centre.x - wellRadius, centre.y - wellRadius, wellRadius * 2.0f, wellRadius * 2.0f, 1.1f);
    }

    // Slotted brass trimmer shaft
    {
        juce::ColourGradient headGrad (brassHighlight(), centre.x - dialRadius * 0.5f, centre.y - dialRadius * 0.6f,
                                       brassDark(),      centre.x + dialRadius * 0.6f, centre.y + dialRadius * 0.6f,
                                       false);
        g.setGradientFill (headGrad);
        g.fillEllipse (centre.x - dialRadius, centre.y - dialRadius, dialRadius * 2.0f, dialRadius * 2.0f);

        // Screwdriver slot + indicator dot
        juce::Path slot;
        const float slotW = dialRadius * 0.28f;
        const float slotH = dialRadius * 1.56f;
        slot.addRoundedRectangle (-slotW * 0.5f, -slotH * 0.5f, slotW, slotH, 1.0f);
        slot.applyTransform (juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));
        g.setColour (juce::Colour (0xFF1A140C));
        g.fillPath (slot);

        // Bright pointer tip on the upper end of the slot
        const float dotR = dialRadius * 0.16f;
        const float dotDist = dialRadius * 0.64f;
        const float dx = centre.x + std::sin (angle) * dotDist;
        const float dy = centre.y - std::cos (angle) * dotDist;
        g.setColour (creamText());
        g.fillEllipse (dx - dotR, dy - dotR, dotR * 2.0f, dotR * 2.0f);
    }
}

void BrassPedalLookAndFeel::drawLedIndicator (juce::Graphics& g,
                                              juce::Rectangle<float> bounds,
                                              bool isLit,
                                              float signalIntensity)
{
    const float side = std::min (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const float bezelR = side * 0.34f;
    const float ledR   = bezelR * 0.68f;

    // Multi-layered crimson bloom when active (D5 5mm Red LED)
    if (isLit)
    {
        const float pulse = std::clamp (signalIntensity, 0.0f, 1.0f);
        const float glowR = side * (0.64f + 0.08f * pulse);
        juce::ColourGradient outerGlow (ledCrimson().withAlpha (0.48f + 0.14f * pulse), centre.x, centre.y,
                                        ledCrimson().withAlpha (0.0f), centre.x + glowR, centre.y,
                                        true);
        g.setGradientFill (outerGlow);
        g.fillEllipse (centre.x - glowR, centre.y - glowR, glowR * 2.0f, glowR * 2.0f);
    }

    // Chrome/steel mounting bezel
    {
        juce::ColourGradient bezelGrad (juce::Colour (0xFFEBEBEB), centre.x - bezelR * 0.6f, centre.y - bezelR * 0.6f,
                                        juce::Colour (0xFF3E3B36), centre.x + bezelR * 0.7f, centre.y + bezelR * 0.7f,
                                        false);
        g.setGradientFill (bezelGrad);
        g.fillEllipse (centre.x - bezelR, centre.y - bezelR, bezelR * 2.0f, bezelR * 2.0f);

        g.setColour (inkDark().withAlpha (0.7f));
        g.drawEllipse (centre.x - bezelR, centre.y - bezelR, bezelR * 2.0f, bezelR * 2.0f, 1.0f);
    }

    // 5mm Red LED dome
    if (isLit)
    {
        juce::ColourGradient domeGrad (juce::Colour (0xFFFFD8D0), centre.x - ledR * 0.25f, centre.y - ledR * 0.25f,
                                       juce::Colour (0xFFB00808), centre.x + ledR * 0.85f, centre.y + ledR * 0.85f,
                                       true);
        domeGrad.addColour (0.45, ledCrimson());
        g.setGradientFill (domeGrad);
        g.fillEllipse (centre.x - ledR, centre.y - ledR, ledR * 2.0f, ledR * 2.0f);
    }
    else
    {
        juce::ColourGradient offGrad (juce::Colour (0xFF6B1E1E), centre.x - ledR * 0.3f, centre.y - ledR * 0.3f,
                                      juce::Colour (0xFF280909), centre.x + ledR * 0.8f, centre.y + ledR * 0.8f,
                                      true);
        g.setGradientFill (offGrad);
        g.fillEllipse (centre.x - ledR, centre.y - ledR, ledR * 2.0f, ledR * 2.0f);
    }

    // Specular glass highlight
    g.setColour (juce::Colours::white.withAlpha (isLit ? 0.65f : 0.22f));
    g.fillEllipse (centre.x - ledR * 0.45f, centre.y - ledR * 0.50f, ledR * 0.36f, ledR * 0.28f);
}

void BrassPedalLookAndFeel::drawStompFootswitch (juce::Graphics& g,
                                                 juce::Rectangle<float> bounds,
                                                 bool isDown,
                                                 bool isHovered)
{
    const float side = std::min (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const float washerR  = side * 0.44f;
    const float hexR     = side * 0.37f;
    const float collarR  = side * 0.27f;
    const float plungerR = side * (isDown ? 0.195f : 0.21f);

    // Ground cast shadow
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (centre.x - washerR + 2.5f, centre.y - washerR + 4.0f, washerR * 2.0f, washerR * 2.0f);

    // Outer white/steel mounting washer
    {
        juce::ColourGradient washerGrad (juce::Colour (0xFFE2DFD7), centre.x - washerR * 0.6f, centre.y - washerR * 0.6f,
                                         juce::Colour (0xFF706B61), centre.x + washerR * 0.7f, centre.y + washerR * 0.7f,
                                         false);
        g.setGradientFill (washerGrad);
        g.fillEllipse (centre.x - washerR, centre.y - washerR, washerR * 2.0f, washerR * 2.0f);
        g.setColour (inkDark().withAlpha (0.55f));
        g.drawEllipse (centre.x - washerR, centre.y - washerR, washerR * 2.0f, washerR * 2.0f, 1.0f);
    }

    // Hexagonal chrome mounting nut
    {
        juce::Path hex;
        for (int i = 0; i < 6; ++i)
        {
            const float a = static_cast<float> (i) * juce::MathConstants<float>::pi / 3.0f + juce::MathConstants<float>::pi / 6.0f;
            const float px = centre.x + std::cos (a) * hexR;
            const float py = centre.y + std::sin (a) * hexR;
            if (i == 0) hex.startNewSubPath (px, py);
            else        hex.lineTo (px, py);
        }
        hex.closeSubPath();

        juce::ColourGradient hexGrad (juce::Colour (0xFFF4F4F4), centre.x - hexR * 0.6f, centre.y - hexR * 0.7f,
                                      juce::Colour (0xFF5A5D62), centre.x + hexR * 0.7f, centre.y + hexR * 0.7f,
                                      false);
        g.setGradientFill (hexGrad);
        g.fillPath (hex);
        g.setColour (juce::Colour (0xFF2B2D30));
        g.strokePath (hex, juce::PathStrokeType (1.1f));
    }

    // Threaded inner bushing collar
    {
        juce::ColourGradient colGrad (juce::Colour (0xFF42454A), centre.x - collarR, centre.y - collarR,
                                      juce::Colour (0xFFC8CCD2), centre.x + collarR, centre.y + collarR,
                                      false);
        g.setGradientFill (colGrad);
        g.fillEllipse (centre.x - collarR, centre.y - collarR, collarR * 2.0f, collarR * 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawEllipse (centre.x - collarR, centre.y - collarR, collarR * 2.0f, collarR * 2.0f, 1.0f);
    }

    // Brushed steel dome actuator plunger
    const float yOff = isDown ? 1.5f : 0.0f;
    {
        g.setColour (juce::Colours::black.withAlpha (isDown ? 0.25f : 0.45f));
        g.fillEllipse (centre.x - plungerR + 1.0f, centre.y - plungerR + (isDown ? 1.5f : 3.5f),
                       plungerR * 2.0f, plungerR * 2.0f);

        juce::ColourGradient domeGrad (isHovered ? juce::Colours::white : juce::Colour (0xFFF0F2F5),
                                       centre.x - plungerR * 0.45f, centre.y - plungerR * 0.55f + yOff,
                                       juce::Colour (0xFF6B7078),
                                       centre.x + plungerR * 0.75f, centre.y + plungerR * 0.75f + yOff,
                                       true);
        domeGrad.addColour (0.55, juce::Colour (0xFFC7CCD4));
        g.setGradientFill (domeGrad);
        g.fillEllipse (centre.x - plungerR, centre.y - plungerR + yOff, plungerR * 2.0f, plungerR * 2.0f);

        g.setColour (juce::Colour (0xFF34373B));
        g.drawEllipse (centre.x - plungerR, centre.y - plungerR + yOff, plungerR * 2.0f, plungerR * 2.0f, 1.0f);
    }
}

void BrassPedalLookAndFeel::drawEnclosureScrew (juce::Graphics& g, juce::Point<float> centre, float radius)
{
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (centre.x - radius + 1.0f, centre.y - radius + 1.5f, radius * 2.0f, radius * 2.0f);

    juce::ColourGradient screwGrad (juce::Colour (0xFFE3C884), centre.x - radius * 0.5f, centre.y - radius * 0.5f,
                                    juce::Colour (0xFF5A4319), centre.x + radius * 0.6f, centre.y + radius * 0.6f,
                                    false);
    g.setGradientFill (screwGrad);
    g.fillEllipse (centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f);

    g.setColour (inkDark().withAlpha (0.65f));
    g.drawEllipse (centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f, 0.9f);

    // Cross-head slot rotated slightly for authentic hand-assembled look
    const float slotLen = radius * 0.58f;
    g.setColour (inkDark().withAlpha (0.75f));
    g.drawLine (centre.x - slotLen * 0.7f, centre.y - slotLen * 0.7f,
                centre.x + slotLen * 0.7f, centre.y + slotLen * 0.7f, 1.3f);
    g.drawLine (centre.x - slotLen * 0.7f, centre.y + slotLen * 0.7f,
                centre.x + slotLen * 0.7f, centre.y - slotLen * 0.7f, 1.3f);
}

void BrassPedalLookAndFeel::drawButtonBackground (juce::Graphics& g,
                                                  juce::Button& button,
                                                  const juce::Colour& /*backgroundColour*/,
                                                  bool shouldDrawButtonAsHighlighted,
                                                  bool shouldDrawButtonAsDown)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const bool toggled = button.getToggleState();

    const juce::Colour fill = toggled
                                  ? inkDark()
                                  : (shouldDrawButtonAsDown
                                         ? inkDark().withAlpha (0.28f)
                                         : (shouldDrawButtonAsHighlighted
                                                ? inkDark().withAlpha (0.16f)
                                                : inkDark().withAlpha (0.08f)));

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, 4.0f);

    g.setColour (inkDark().withAlpha (toggled ? 0.95f : 0.45f));
    g.drawRoundedRectangle (bounds, 4.0f, 1.1f);
}

void BrassPedalLookAndFeel::drawButtonText (juce::Graphics& g,
                                            juce::TextButton& button,
                                            bool /*shouldDrawButtonAsHighlighted*/,
                                            bool /*shouldDrawButtonAsDown*/)
{
    const bool toggled = button.getToggleState();
    g.setFont (juce::Font (juce::FontOptions().withHeight (11.5f).withStyle ("Bold")));
    g.setColour (toggled ? brassHighlight() : inkDark());
    g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (4, 1),
                      juce::Justification::centred, 1);
}

} // namespace janray::ui
