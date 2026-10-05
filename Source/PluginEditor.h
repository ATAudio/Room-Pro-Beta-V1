#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

// The look: a dark navy panel with a faint grain, warm off-white type in a
// condensed industrial face (like the lettering on 1980s Japanese tape gear),
// cream bakelite knobs, a black rotary room switch, a tape counter and a
// chart-recorder trace on paper.
namespace look
{
const juce::Colour panel  { 0xff1f2b40 };   // dark navy, like a WW2 navy fighter
const juce::Colour ink    { 0xffeee7d5 };   // warm off-white
const juce::Colour dim    { 0xffcfc8b6 };   // secondary text
const juce::Colour rule   = ink.withAlpha (0.35f);
const juce::Colour paper  { 0xffefe9da };
const juce::Colour grid   { 0xff7d93ab };
const juce::Colour trace  { 0xffa8452a };
const juce::Colour pointer { 0xff1e2635 };

// Barlow Semi Condensed if the font files were built in, otherwise Avenir Next
// Condensed, which every Mac has. `kerning` adds letter spacing (0.14 = 14%).
juce::Font font (float height, bool bold = false, float kerning = 0.0f);
}

class RoomLookAndFeel : public juce::LookAndFeel_V4
{
public:
    RoomLookAndFeel();
    juce::Font getPopupMenuFont() override { return look::font (16.0f); }
};

// A cream bakelite knob, with its label above and value below.
class CreamKnob : public juce::Slider
{
public:
    CreamKnob (juce::RangedAudioParameter& param, juce::String label, float diameter, bool showText);
    void paint (juce::Graphics&) override;
    int preferredWidth() const;
    int preferredHeight() const;

private:
    juce::RangedAudioParameter& param;
    juce::String label;
    float diameter;
    bool showText;
};

// The black rotary room switch, with the room numbers printed around it.
class RoomSwitch : public juce::Slider
{
public:
    RoomSwitch();
    void paint (juce::Graphics&) override;
};

class RoomAudioProcessorEditor : public juce::AudioProcessorEditor,
                                 private juce::Timer
{
public:
    explicit RoomAudioProcessorEditor (RoomAudioProcessor&);
    ~RoomAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    // Small custom-drawn buttons.
    struct PowerSwitch : juce::ToggleButton   { void paintButton (juce::Graphics&, bool, bool) override; };
    struct TapeButton : juce::Button          { TapeButton() : Button ("Preset") {} void paintButton (juce::Graphics&, bool, bool) override; };
    struct RoomWindow : juce::Button          { RoomWindow() : Button ("Room") {} void paintButton (juce::Graphics&, bool, bool) override; };
    struct ArrowKey : juce::Button            { explicit ArrowKey (bool l) : Button (l ? "Previous room" : "Next room"), left (l) {} void paintButton (juce::Graphics&, bool, bool) override; bool left; };
    struct TextLink : juce::Button            { explicit TextLink (const juce::String& t) : Button (t) {} void paintButton (juce::Graphics&, bool, bool) override; };

    struct Group
    {
        juce::String name;
        std::vector<CreamKnob*> knobs;
        juce::Rectangle<int> area;   // header strip + knobs below it
    };

    void timerCallback() override;
    void setRoom (int number);
    int currentRoom() const;
    void showRoomMenu();
    void showPresetMenu();
    CreamKnob& addKnob (const juce::String& id, const juce::String& label, float diameter);

    void drawSpectrum (juce::Graphics&, juce::Rectangle<float> paperArea);
    void drawPassDots (juce::Graphics&);
    void drawCounter (juce::Graphics&, juce::Rectangle<float> area);

    RoomAudioProcessor& processor;
    RoomLookAndFeel lookAndFeel;
    juce::Image grain;
    juce::Path logo;

    CreamKnob passes;
    RoomSwitch roomSwitch;
    PowerSwitch power;
    TapeButton presetButton;
    RoomWindow roomWindow;
    ArrowKey previousRoom { true }, nextRoom { false };
    TextLink openFolder { "Rooms folder" }, rescan { "Rescan" };

    std::vector<std::unique_ptr<CreamKnob>> knobs;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAttachments;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAttachment;
    std::vector<Group> groups;

    juce::Rectangle<int> chartArea, counterArea, statusArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoomAudioProcessorEditor)
};
