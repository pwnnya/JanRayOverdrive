#include "PluginEditor.h"

#include <cmath>

namespace janray
{

JanRayAudioProcessorEditor::JanRayAudioProcessorEditor (JanRayAudioProcessor& p)
    : AudioProcessorEditor (&p), processor_ (p)
{
    setLookAndFeel (&lookAndFeel_);

    configureKnob (volumeSlider_,     volumeLabel_,     "VOLUME",     false);
    configureKnob (gainSlider_,       gainLabel_,       "GAIN",       false);
    configureKnob (bassSlider_,       bassLabel_,       "BASS",       false);
    configureKnob (trebleSlider_,     trebleLabel_,     "TREBLE",     false);
    configureKnob (saturationSlider_, saturationLabel_, "SATURATION", true);

    volumeSlider_.setTooltip ("Output Level (10kB Audio Taper)");
    gainSlider_.setTooltip ("Pre-Clipper Feedback Gain (3.3k + 500kB)");
    bassSlider_.setTooltip ("Pre-Clipping Bass Control (50kB + 1uF)");
    trebleSlider_.setTooltip ("Inter-Stage Passive Treble Cut (10kB + 1.2k + 47nF)");
    saturationSlider_.setTooltip ("Internal Saturation Trimmer (TRIM 10k || R3 9.1k)");

    auto attachReadout = [this] (juce::Slider& s, const juce::String& name)
    {
        s.onValueChange = [this, &s, name]
        {
            updateStatusReadout (name + "  " + juce::String (s.getValue(), 1) + " / 10");
        };
    };

    attachReadout (volumeSlider_,     "VOLUME");
    attachReadout (gainSlider_,       "GAIN");
    attachReadout (bassSlider_,       "BASS");
    attachReadout (trebleSlider_,     "TREBLE");
    attachReadout (saturationSlider_, "SATURATION TRIM");

    // Oversampling segmented buttons (Off / 4x / 8x)
    const std::array<juce::String, 3> osLabels { "OFF", "4x", "8x" };
    for (size_t i = 0; i < osButtons_.size(); ++i)
    {
        auto& btn = osButtons_[i];
        btn.setButtonText (osLabels[i]);
        btn.setRadioGroupId (1001, juce::dontSendNotification);
        btn.setClickingTogglesState (false);
        btn.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        btn.setTooltip ("Linear-Phase FIR Oversampling (" + osLabels[i] + ")");
        btn.onClick = [this, idx = static_cast<int> (i), label = osLabels[i]]
        {
            if (auto* param = processor_.getAPVTS().getParameter (ParamIDs::oversampling))
            {
                const float norm = param->convertTo0to1 (static_cast<float> (idx));
                param->beginChangeGesture();
                param->setValueNotifyingHost (norm);
                param->endChangeGesture();
            }
            updateControlStatesFromParameters();
            updateStatusReadout ("OVERSAMPLING  " + label + " LINEAR-PHASE FIR");
        };
        addAndMakeVisible (btn);
    }

    // Subtle Bass taper direction toggle (Classic Timmy/Jan Ray Cut vs. Modern CW Boost)
    bassModeButton_.setClickingTogglesState (true);
    bassModeButton_.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    bassModeButton_.setTooltip (
        "Toggle BASS knob taper:\n"
        "• CUT (Authentic Timmy/Jan Ray): clockwise increases resistance to cut pre-clipping bass.\n"
        "• BOOST (Modern CW+): clockwise decreases resistance to boost pre-clipping bass.");
    bassModeButton_.onClick = [this]
    {
        updateControlStatesFromParameters();
        const bool isModern = bassModeButton_.getToggleState();
        updateStatusReadout (isModern ? "BASS TAPER  MODERN CW-BOOST"
                                      : "BASS TAPER  CLASSIC PRE-CLIP CUT");
    };
    addAndMakeVisible (bassModeButton_);

    // Stomp bypass footswitch
    footswitch_.setTooltip ("Stomp Bypass Footswitch (Synced with Host Bypass)");
    footswitch_.onClick = [this]
    {
        const bool bypassed = footswitch_.getToggleState();
        updateStatusReadout (bypassed ? "PEDAL BYPASSED" : "PEDAL ENGAGED  •  LED D5 ON");
        repaint();
    };
    addAndMakeVisible (footswitch_);

    // Bind APVTS attachments
    auto& apvts = processor_.getAPVTS();
    volumeAttachment_     = std::make_unique<SliderAttachment> (apvts, ParamIDs::volume,     volumeSlider_);
    gainAttachment_       = std::make_unique<SliderAttachment> (apvts, ParamIDs::gain,       gainSlider_);
    bassAttachment_       = std::make_unique<SliderAttachment> (apvts, ParamIDs::bass,       bassSlider_);
    trebleAttachment_     = std::make_unique<SliderAttachment> (apvts, ParamIDs::treble,     trebleSlider_);
    saturationAttachment_ = std::make_unique<SliderAttachment> (apvts, ParamIDs::saturation, saturationSlider_);
    bypassAttachment_     = std::make_unique<ButtonAttachment> (apvts, ParamIDs::bypass,     footswitch_);
    bassModeAttachment_   = std::make_unique<ButtonAttachment> (apvts, ParamIDs::bassModernBoost, bassModeButton_);

    updateControlStatesFromParameters();

    setSize (440, 644);
    setResizable (false, false);

    startTimerHz (30);
}

JanRayAudioProcessorEditor::~JanRayAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void JanRayAudioProcessorEditor::configureKnob (juce::Slider& slider,
                                                juce::Label& label,
                                                const juce::String& title,
                                                bool isTrimmer)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                juce::MathConstants<float>::pi * 2.75f,
                                true);
    slider.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    slider.setDoubleClickReturnValue (true, isTrimmer ? 5.0 : 5.0);
    if (isTrimmer)
        slider.getProperties().set (ui::BrassPedalLookAndFeel::kIsTrimmerProperty, true);
    addAndMakeVisible (slider);

    label.setText (title, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (juce::Font (juce::FontOptions()
                                   .withHeight (isTrimmer ? 10.5f : 13.0f)
                                   .withStyle ("Bold")));
    label.setColour (juce::Label::textColourId, ui::BrassPedalLookAndFeel::inkDark());
    label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (label);
}

void JanRayAudioProcessorEditor::updateControlStatesFromParameters()
{
    const auto* osRaw = processor_.getAPVTS().getRawParameterValue (ParamIDs::oversampling);
    const int osIndex = (osRaw != nullptr) ? juce::roundToInt (osRaw->load (std::memory_order_relaxed)) : 1;

    for (size_t i = 0; i < osButtons_.size(); ++i)
        osButtons_[i].setToggleState (static_cast<int> (i) == osIndex, juce::dontSendNotification);

    const auto* bassModeRaw = processor_.getAPVTS().getRawParameterValue (ParamIDs::bassModernBoost);
    const bool isModern = (bassModeRaw != nullptr) && (bassModeRaw->load (std::memory_order_relaxed) >= 0.5f);
    bassModeButton_.setButtonText (isModern ? "BASS: CW+" : "BASS: CUT");
}

void JanRayAudioProcessorEditor::updateStatusReadout (const juce::String& text)
{
    statusText_ = text;
    repaint (statusStripBounds_.toNearestInt().expanded (4));
}

void JanRayAudioProcessorEditor::timerCallback()
{
    updateControlStatesFromParameters();

    const float peak = processor_.getLastOutputPeak();
    smoothedLedPulse_ = 0.72f * smoothedLedPulse_ + 0.28f * std::min (1.0f, peak * 1.4f);

    repaint (ledBounds_.toNearestInt().expanded (14));
}

void JanRayAudioProcessorEditor::paint (juce::Graphics& g)
{
    using LF = ui::BrassPedalLookAndFeel;
    const auto fullBounds = getLocalBounds().toFloat();

    // 1. Dark studio backdrop behind the brass pedal chassis
    g.fillAll (juce::Colour (0xFF14110D));

    // 2. Brushed solid-brass boutique enclosure with 3D chamfered bevel
    const auto chassis = fullBounds.reduced (12.0f);
    {
        // Outer drop shadow
        g.setColour (juce::Colours::black.withAlpha (0.60f));
        g.fillRoundedRectangle (chassis.translated (0.0f, 4.0f), 14.0f);

        // Primary vertical/diagonal brushed brass metallic gradient
        juce::ColourGradient brassGrad (LF::brassHighlight(), chassis.getX(), chassis.getY(),
                                        LF::brassDark(),      chassis.getRight(), chassis.getBottom(),
                                        false);
        brassGrad.addColour (0.28, juce::Colour (0xFFD3AE5B));
        brassGrad.addColour (0.55, LF::brassMid());
        brassGrad.addColour (0.82, juce::Colour (0xFFAD8433));
        g.setGradientFill (brassGrad);
        g.fillRoundedRectangle (chassis, 14.0f);

        // Horizontal brushed metallic micro-grain texture (deterministic, clipped to chassis)
        {
            juce::Graphics::ScopedSaveState state (g);
            juce::Path clipPath;
            clipPath.addRoundedRectangle (chassis, 14.0f);
            g.reduceClipRegion (clipPath);

            // Soft specular sheen band across upper third
            juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.14f), chassis.getX(), chassis.getY() + 70.0f,
                                        juce::Colours::transparentWhite,        chassis.getX(), chassis.getY() + 260.0f,
                                        false);
            g.setGradientFill (sheen);
            g.fillRect (chassis);

            // Fine horizontal brushed brass lines
            for (int y = static_cast<int> (chassis.getY()); y < static_cast<int> (chassis.getBottom()); y += 2)
            {
                const float h = std::sin (static_cast<float> (y) * 0.37f) * std::cos (static_cast<float> (y) * 0.13f);
                const float alpha = 0.018f + 0.022f * std::abs (h);
                g.setColour ((h >= 0.0f ? juce::Colours::white : juce::Colours::black).withAlpha (alpha));
                g.drawHorizontalLine (y, chassis.getX(), chassis.getRight());
            }
        }

        // Chamfered metallic outer bevel
        g.setColour (LF::brassHighlight().withAlpha (0.75f));
        g.drawRoundedRectangle (chassis.reduced (0.75f), 13.5f, 1.5f);
        g.setColour (LF::inkDark().withAlpha (0.75f));
        g.drawRoundedRectangle (chassis, 14.0f, 1.4f);
    }

    // 3. Four corner Phillips-head enclosure screws
    const float screwInset = 22.0f;
    LF::drawEnclosureScrew (g, { chassis.getX() + screwInset,     chassis.getY() + screwInset },     6.5f);
    LF::drawEnclosureScrew (g, { chassis.getRight() - screwInset, chassis.getY() + screwInset },     6.5f);
    LF::drawEnclosureScrew (g, { chassis.getX() + screwInset,     chassis.getBottom() - screwInset }, 6.5f);
    LF::drawEnclosureScrew (g, { chassis.getRight() - screwInset, chassis.getBottom() - screwInset }, 6.5f);

    // 4. Silkscreened vintage inner border frame (cleanly below the top-edge recessed trimmer)
    const auto frame = juce::Rectangle<float> (chassis.getX() + 18.0f,
                                               chassis.getY() + 76.0f,
                                               chassis.getWidth() - 36.0f,
                                               chassis.getHeight() - 96.0f);
    g.setColour (LF::inkDark().withAlpha (0.72f));
    g.drawRoundedRectangle (frame, 7.0f, 1.4f);
    g.setColour (LF::inkDark().withAlpha (0.28f));
    g.drawRoundedRectangle (frame.reduced (3.5f), 5.0f, 0.8f);

    // 5. Header typography inside the upper frame
    const float headerY = chassis.getY() + 86.0f;
    g.setColour (LF::inkDark());
    g.setFont (juce::Font (juce::FontOptions().withHeight (26.0f).withStyle ("Bold")));
    g.drawFittedText ("JAN RAY",
                      juce::Rectangle<int> (static_cast<int> (chassis.getX()),
                                            static_cast<int> (headerY),
                                            static_cast<int> (chassis.getWidth()), 30),
                      juce::Justification::centred, 1);

    g.setFont (juce::Font (juce::FontOptions().withHeight (10.5f).withStyle ("Bold")));
    g.setColour (LF::inkSoft());
    g.drawFittedText ("V1.0  •  BOUTIQUE OVERDRIVE  •  LM4558N",
                      juce::Rectangle<int> (static_cast<int> (chassis.getX()),
                                            static_cast<int> (headerY + 29.0f),
                                            static_cast<int> (chassis.getWidth()), 15),
                      juce::Justification::centred, 1);

    // Decorative hairline under title
    g.setColour (LF::inkDark().withAlpha (0.45f));
    g.drawLine (chassis.getCentreX() - 120.0f, headerY + 49.0f,
                chassis.getCentreX() + 120.0f, headerY + 49.0f, 1.0f);

    // 6. Utility section labels ("OVERSAMPLING" and "PRE-CLIP BASS")
    g.setFont (juce::Font (juce::FontOptions().withHeight (9.5f).withStyle ("Bold")));
    g.setColour (LF::inkSoft());
    g.drawFittedText ("OVERSAMPLING",
                      juce::Rectangle<int> (static_cast<int> (frame.getX() + 16.0f),
                                            static_cast<int> (chassis.getY() + 382.0f),
                                            134, 14),
                      juce::Justification::centred, 1);

    g.drawFittedText ("PRE-CLIP BASS",
                      juce::Rectangle<int> (static_cast<int> (frame.getRight() - 122.0f),
                                            static_cast<int> (chassis.getY() + 382.0f),
                                            106, 14),
                      juce::Justification::centred, 1);

    // 7. Glowing Red LED Indicator (D5)
    const bool isEngaged = ! footswitch_.getToggleState();
    LF::drawLedIndicator (g, ledBounds_, isEngaged, smoothedLedPulse_);

    // 8. Engraved pedal status strip inside lower frame
    {
        g.setColour (LF::inkDark().withAlpha (0.10f));
        g.fillRoundedRectangle (statusStripBounds_, 4.0f);
        g.setColour (LF::inkDark().withAlpha (0.35f));
        g.drawRoundedRectangle (statusStripBounds_, 4.0f, 0.8f);

        g.setFont (juce::Font (juce::FontOptions().withHeight (10.0f).withStyle ("Bold")));
        g.setColour (LF::inkDark().withAlpha (0.85f));
        g.drawFittedText (statusText_, statusStripBounds_.toNearestInt().reduced (6, 0),
                          juce::Justification::centred, 1);
    }

    // Engraved Bypass / Engaged legend directly under footswitch
    g.setFont (juce::Font (juce::FontOptions().withHeight (10.0f).withStyle ("Bold")));
    g.setColour (LF::inkDark().withAlpha (0.78f));
    g.drawFittedText (isEngaged ? "ENGAGED" : "BYPASS",
                      juce::Rectangle<int> (static_cast<int> (chassis.getCentreX() - 48.0f),
                                            static_cast<int> (chassis.getY() + 547.0f),
                                            96, 14),
                      juce::Justification::centred, 1);
}

void JanRayAudioProcessorEditor::resized()
{
    const auto chassis = getLocalBounds().reduced (12);
    const int cx = chassis.getCentreX();

    // Recessed top-edge SATURATION trimmer (TRIM 10k) cleanly above the silkscreen frame
    const int trimSize = 44;
    saturationSlider_.setBounds (cx - trimSize / 2, chassis.getY() + 12, trimSize, trimSize);
    saturationLabel_.setBounds  (cx - 56, chassis.getY() + 57, 112, 13);

    // 4 Primary Knobs in balanced 2x2 boutique pedal grid
    const int knobSize = 96;
    const int colOffset = 92;
    const int row1Y = chassis.getY() + 148;
    const int row2Y = chassis.getY() + 264;

    volumeSlider_.setBounds (cx - colOffset - knobSize / 2, row1Y, knobSize, knobSize);
    volumeLabel_.setBounds  (cx - colOffset - 50, row1Y + knobSize - 2, 100, 18);

    gainSlider_.setBounds   (cx + colOffset - knobSize / 2, row1Y, knobSize, knobSize);
    gainLabel_.setBounds    (cx + colOffset - 50, row1Y + knobSize - 2, 100, 18);

    bassSlider_.setBounds   (cx - colOffset - knobSize / 2, row2Y, knobSize, knobSize);
    bassLabel_.setBounds    (cx - colOffset - 50, row2Y + knobSize - 2, 100, 18);

    trebleSlider_.setBounds (cx + colOffset - knobSize / 2, row2Y, knobSize, knobSize);
    trebleLabel_.setBounds  (cx + colOffset - 50, row2Y + knobSize - 2, 100, 18);

    // Utility Row (Oversampling Off / 4x / 8x + Bass Taper Toggle)
    const int utilY = chassis.getY() + 398;
    const int frameLeft  = chassis.getX() + 34;
    const int frameRight = chassis.getRight() - 34;

    const int osBtnW = 42;
    const int osGap  = 4;
    for (size_t i = 0; i < osButtons_.size(); ++i)
    {
        osButtons_[i].setBounds (frameLeft + static_cast<int> (i) * (osBtnW + osGap), utilY, osBtnW, 24);
    }

    bassModeButton_.setBounds (frameRight - 106, utilY, 106, 24);

    // Glowing Red LED (D5) centered above footswitch
    ledBounds_ = juce::Rectangle<float> (static_cast<float> (cx - 18),
                                         static_cast<float> (chassis.getY() + 432),
                                         36.0f, 36.0f);

    // Mechanical Stomp Footswitch
    const int stompSize = 76;
    footswitch_.setBounds (cx - stompSize / 2, chassis.getY() + 469, stompSize, stompSize);

    // Bottom status readout strip cleanly inside the lower silkscreen border
    statusStripBounds_ = juce::Rectangle<float> (static_cast<float> (chassis.getX() + 36),
                                                 static_cast<float> (chassis.getY() + 567),
                                                 static_cast<float> (chassis.getWidth() - 72),
                                                 21.0f);
}

} // namespace janray
