#pragma once

#include "PluginProcessor.h"
#include "UI/BrassPedalLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <memory>

namespace janray
{

class JanRayAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                         private juce::Timer
{
public:
    explicit JanRayAudioProcessorEditor (JanRayAudioProcessor& processor);
    ~JanRayAudioProcessorEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    class StompFootswitchComponent final : public juce::Button
    {
    public:
        StompFootswitchComponent() : juce::Button ("BypassFootswitch")
        {
            setClickingTogglesState (true);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        void paintButton (juce::Graphics& g, bool isHovered, bool isDown) override
        {
            ui::BrassPedalLookAndFeel::drawStompFootswitch (g, getLocalBounds().toFloat(), isDown, isHovered);
        }
    };

    void timerCallback() override;
    void configureKnob (juce::Slider& slider, juce::Label& label, const juce::String& title, bool isTrimmer);
    void updateControlStatesFromParameters();
    void updateStatusReadout (const juce::String& text);

    JanRayAudioProcessor& processor_;
    ui::BrassPedalLookAndFeel lookAndFeel_;
    juce::TooltipWindow tooltipWindow_ { this, 550 };

    // 4 primary knobs + 1 recessed top-edge saturation trimmer
    juce::Slider volumeSlider_;
    juce::Slider gainSlider_;
    juce::Slider bassSlider_;
    juce::Slider trebleSlider_;
    juce::Slider saturationSlider_;

    juce::Label volumeLabel_;
    juce::Label gainLabel_;
    juce::Label bassLabel_;
    juce::Label trebleLabel_;
    juce::Label saturationLabel_;

    // Utility controls: Oversampling selector (Off / 4x / 8x) + Bass taper toggle
    std::array<juce::TextButton, 3> osButtons_;
    juce::TextButton bassModeButton_;

    // Mechanical stomp bypass footswitch
    StompFootswitchComponent footswitch_;

    // APVTS attachments
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAttachment> volumeAttachment_;
    std::unique_ptr<SliderAttachment> gainAttachment_;
    std::unique_ptr<SliderAttachment> bassAttachment_;
    std::unique_ptr<SliderAttachment> trebleAttachment_;
    std::unique_ptr<SliderAttachment> saturationAttachment_;
    std::unique_ptr<ButtonAttachment> bypassAttachment_;
    std::unique_ptr<ButtonAttachment> bassModeAttachment_;

    // Layout geometry cached for painting
    juce::Rectangle<float> ledBounds_;
    juce::Rectangle<float> statusStripBounds_;
    juce::String statusText_ { "CIRCUIT READY  •  9V ASYMMETRICAL VR (~3.56V)" };
    float smoothedLedPulse_ = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JanRayAudioProcessorEditor)
};

} // namespace janray
