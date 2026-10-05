#include "PluginEditor.h"
#include "Presets.h"

#if ROOM_EMBEDDED_FONTS
 #include "BinaryData.h"
#endif

namespace
{
constexpr int kWidth = 940;
constexpr int kHeight = 660;
constexpr int kMargin = 32;

const float kStartAngle = juce::MathConstants<float>::pi * 1.25f;  // 7 o'clock
const float kEndAngle = juce::MathConstants<float>::pi * 2.75f;    // 5 o'clock

#if ROOM_EMBEDDED_FONTS
juce::Typeface::Ptr loadEmbeddedFont (const char* fileName)
{
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        if (juce::String (BinaryData::originalFilenames[i]) == fileName)
        {
            int size = 0;
            if (auto* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size))
                return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
        }
    return {};
}
#endif

float textWidth (const juce::Font& font, const juce::String& text)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (font, text, 0.0f, 0.0f);
    return glyphs.getBoundingBox (0, -1, true).getWidth();
}

// Small spaced capitals used for section names and captions.
void drawCaption (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area,
                  juce::Justification just = juce::Justification::centredLeft)
{
    g.setColour (look::dim);
    g.setFont (look::font (13.0f, false, 0.14f));
    g.drawText (text, area, just, false);
}

void drawCreamKnob (juce::Graphics& g, juce::Point<float> c, float r, float angle)
{
    juce::Path disc;
    disc.addEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.5f), juce::jmax (4, (int) (r * 0.25f)),
                      { 0, juce::jmax (2, (int) (r * 0.08f)) }).drawForPath (g, disc);

    // Knurled skirt.
    g.setColour (juce::Colour (0xffdcd3be));
    g.fillPath (disc);
    g.setColour (juce::Colour (0xffb9af97));
    const int ridges = r > 50.0f ? 72 : 40;
    for (int i = 0; i < ridges; ++i)
    {
        const float a = angle + juce::MathConstants<float>::twoPi * (float) i / (float) ridges;
        g.drawLine ({ c.getPointOnCircumference (r * 0.80f, a), c.getPointOnCircumference (r - 0.5f, a) },
                    juce::jmax (1.0f, r * 0.05f));
    }
    g.setColour (juce::Colours::black.withAlpha (0.3f));
    g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 1.0f);

    // Domed cap.
    const float cr = r * 0.74f;
    juce::ColourGradient dome (juce::Colour (0xfffffbf1), c.x - cr * 0.3f, c.y - cr * 0.45f,
                               juce::Colour (0xffcbc1a9), c.x + cr * 0.7f, c.y + cr * 0.85f, true);
    dome.addColour (0.55, juce::Colour (0xffe8e0cc));
    g.setGradientFill (dome);
    g.fillEllipse (c.x - cr, c.y - cr, cr * 2.0f, cr * 2.0f);

    // Pointer line.
    const float w = juce::jmax (2.0f, r * 0.065f);
    juce::Path line;
    line.addRoundedRectangle (c.x - w * 0.5f, c.y - r * 0.9f, w, r * 0.4f, w * 0.5f);
    g.setColour (look::pointer);
    g.fillPath (line, juce::AffineTransform::rotation (angle, c.x, c.y));
}

juce::Path makeLogo()
{
    // The Amberleg mark, drawn on a 1200 x 1200 grid: a ring around a
    // T / Y cut out of a disc.
    juce::Path logo, ring;
    ring.addEllipse (175.0f, 175.0f, 850.0f, 850.0f);
    juce::PathStrokeType (34.0f).createStrokedPath (logo, ring);

    auto angleOf = [] (float x, float y) { return std::atan2 (x - 600.0f, 600.0f - y); };

    juce::Path p;
    p.addCentredArc (600.0f, 600.0f, 372.0f, 372.0f, 0.0f, angleOf (290, 392), angleOf (910, 392), true);
    p.closeSubPath();

    p.addTriangle (330, 456, 570, 456, 570, 680);
    p.addTriangle (630, 456, 870, 456, 630, 680);

    p.startNewSubPath (258, 465);
    p.lineTo (570, 762);
    p.lineTo (570, 962);
    p.addCentredArc (600.0f, 600.0f, 365.0f, 365.0f, 0.0f, angleOf (570, 962), angleOf (258, 465), false);
    p.closeSubPath();

    p.startNewSubPath (942, 465);
    p.lineTo (630, 762);
    p.lineTo (630, 962);
    p.addCentredArc (600.0f, 600.0f, 365.0f, 365.0f, 0.0f, angleOf (630, 962), angleOf (942, 465), false);
    p.closeSubPath();

    logo.addPath (p);
    return logo;
}
} // namespace

//==============================================================================
juce::Font look::font (float height, bool bold, float kerning)
{
   #if ROOM_EMBEDDED_FONTS
    static juce::Typeface::Ptr semiBold = loadEmbeddedFont ("BarlowSemiCondensed-SemiBold.ttf");
    static juce::Typeface::Ptr boldFace = loadEmbeddedFont ("BarlowSemiCondensed-Bold.ttf");
    if (auto tf = bold ? boldFace : semiBold)
        return juce::Font (juce::FontOptions().withTypeface (tf).withHeight (height)).withExtraKerningFactor (kerning);
   #endif

    return juce::Font (juce::FontOptions().withName ("Avenir Next Condensed")
                                          .withStyle (bold ? "Bold" : "Demi Bold")
                                          .withHeight (height))
               .withExtraKerningFactor (kerning);
}

RoomLookAndFeel::RoomLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, look::panel.brighter (0.15f));
    setColour (juce::PopupMenu::textColourId, look::ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, look::ink);
    setColour (juce::PopupMenu::highlightedTextColourId, look::panel);
}

//==============================================================================
CreamKnob::CreamKnob (juce::RangedAudioParameter& p, juce::String l, float d, bool text)
    : param (p), label (std::move (l)), diameter (d), showText (text)
{
    setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setRotaryParameters (kStartAngle, kEndAngle, true);
    setMouseDragSensitivity (220);
    setTitle (label);
}

int CreamKnob::preferredWidth() const   { return showText ? juce::jmax ((int) diameter + 24, 68) : (int) diameter; }
int CreamKnob::preferredHeight() const  { return showText ? (int) diameter + 48 : (int) diameter; }

void CreamKnob::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    const float angle = kStartAngle + (float) valueToProportionOfLength (getValue()) * (kEndAngle - kStartAngle);

    if (! showText)
    {
        drawCreamKnob (g, b.getCentre(), diameter * 0.5f, angle);
        return;
    }

    g.setColour (look::ink);
    g.setFont (look::font (diameter >= 70.0f ? 16.0f : 15.0f));
    g.drawText (label, b.removeFromTop (20.0f), juce::Justification::centred, false);

    g.setFont (look::font (diameter >= 70.0f ? 16.0f : 15.0f, true));
    g.drawText (param.getCurrentValueAsText(), b.removeFromBottom (20.0f), juce::Justification::centred, false);

    drawCreamKnob (g, b.getCentre(), diameter * 0.5f, angle);
}

//==============================================================================
RoomSwitch::RoomSwitch()
{
    setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setRotaryParameters (kStartAngle, kEndAngle, true);
    setMouseDragSensitivity (160);
    setTitle ("Room");
}

void RoomSwitch::paint (juce::Graphics& g)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    const int count = juce::jmax (2, (int) getMaximum());
    const int current = juce::roundToInt (getValue());

    // Numbers around the switch.
    for (int i = 1; i <= count; ++i)
    {
        const float a = kStartAngle + (kEndAngle - kStartAngle) * (float) (i - 1) / (float) (count - 1);
        const auto p = c.getPointOnCircumference (54.0f, a);
        g.setColour (i == current ? look::ink : look::dim.withAlpha (0.8f));
        g.setFont (look::font (12.0f, i == current));
        g.drawText (juce::String (i), juce::Rectangle<float> (18.0f, 14.0f).withCentre (p), juce::Justification::centred, false);
    }

    // The black knob.
    const float r = 32.0f;
    juce::Path disc;
    disc.addEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.55f), 8, { 0, 3 }).drawForPath (g, disc);
    juce::ColourGradient body (juce::Colour (0xff4a4744), c.x - r * 0.25f, c.y - r * 0.4f,
                               juce::Colour (0xff141210), c.x + r * 0.8f, c.y + r * 0.9f, true);
    body.addColour (0.6, juce::Colour (0xff26231f));
    g.setGradientFill (body);
    g.fillPath (disc);
    g.setColour (look::ink.withAlpha (0.25f));
    g.drawEllipse (c.x - r - 1.0f, c.y - r - 1.0f, r * 2.0f + 2.0f, r * 2.0f + 2.0f, 2.0f);

    const float angle = kStartAngle + (float) valueToProportionOfLength (getValue()) * (kEndAngle - kStartAngle);
    juce::Path line;
    line.addRoundedRectangle (c.x - 3.0f, c.y - r + 5.0f, 6.0f, 22.0f, 3.0f);
    g.setColour (look::ink);
    g.fillPath (line, juce::AffineTransform::rotation (angle, c.x, c.y));
}

//==============================================================================
void RoomAudioProcessorEditor::PowerSwitch::paintButton (juce::Graphics& g, bool, bool)
{
    const bool on = ! getToggleState(); // the parameter is "bypass"
    auto b = getLocalBounds().toFloat();

    // Pilot lamp.
    const auto lamp = juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ b.getX() + 10.0f, b.getCentreY() });
    if (on)
    {
        g.setColour (juce::Colour (0xffff5032).withAlpha (0.35f));
        g.fillEllipse (lamp.expanded (5.0f));
    }
    g.setColour (juce::Colour (0xff0b1018));
    g.fillEllipse (lamp.expanded (2.0f));
    juce::ColourGradient glow (on ? juce::Colour (0xffff8a70) : juce::Colour (0xff5a2a24), lamp.getX() + 4.0f, lamp.getY() + 4.0f,
                               on ? juce::Colour (0xff8e1a0c) : juce::Colour (0xff2a1210), lamp.getRight(), lamp.getBottom(), true);
    g.setGradientFill (glow);
    g.fillEllipse (lamp);

    g.setColour (on ? look::ink : look::dim);
    g.setFont (look::font (14.0f, true, 0.14f));
    g.drawText (on ? "ON" : "OFF", juce::Rectangle<float> (b.getX() + 26.0f, b.getY(), 40.0f, b.getHeight()),
                juce::Justification::centredLeft, false);

    // Bat-handle toggle: lever up when on, down when off.
    const juce::Point<float> nut (b.getRight() - 16.0f, b.getCentreY());
    juce::Path lever;
    lever.addRoundedRectangle (nut.x - 5.0f, nut.y - 22.0f, 10.0f, 22.0f, 5.0f);
    if (! on)
        lever.applyTransform (juce::AffineTransform::verticalFlip (nut.y * 2.0f));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff8c8f94), nut.x - 5.0f, 0.0f, juce::Colour (0xffa3a6ab), nut.x + 5.0f, 0.0f, false));
    g.fillPath (lever);
    g.setColour (juce::Colours::white.withAlpha (0.6f));
    g.fillRect (nut.x - 1.0f, on ? nut.y - 20.0f : nut.y + 2.0f, 2.0f, 18.0f);

    juce::ColourGradient metal (juce::Colour (0xfff4f4f4), nut.x - 3.0f, nut.y - 4.0f, juce::Colour (0xff6e7176), nut.x + 11.0f, nut.y + 11.0f, true);
    metal.addColour (0.6, juce::Colour (0xffa9acb1));
    g.setGradientFill (metal);
    g.fillEllipse (nut.x - 11.0f, nut.y - 11.0f, 22.0f, 22.0f);
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.drawEllipse (nut.x - 8.0f, nut.y - 8.0f, 16.0f, 16.0f, 1.5f);
}

void RoomAudioProcessorEditor::TapeButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    // Embossed label-maker tape.
    auto b = getLocalBounds().toFloat().reduced (2.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.55f), 5, { 0, 2 }).drawForRectangle (g, b.toNearestInt());
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c2c2c), 0.0f, b.getY(), juce::Colour (0xff0d0d0d), 0.0f, b.getBottom(), false));
    g.fillRoundedRectangle (b, 2.0f);
    g.setColour (juce::Colours::white.withAlpha (over || down ? 0.18f : 0.1f));
    g.drawHorizontalLine ((int) b.getY() + 1, b.getX() + 2.0f, b.getRight() - 2.0f);

    auto textArea = b.reduced (16.0f, 0.0f).withTrimmedRight (14.0f);
    const auto text = getButtonText().toUpperCase();
    g.setFont (look::font (15.0f, true, 0.14f));
    g.setColour (juce::Colours::black.withAlpha (0.9f));
    g.drawText (text, textArea.translated (0.0f, -1.0f), juce::Justification::centred, true);
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.drawText (text, textArea.translated (0.0f, 1.0f), juce::Justification::centred, true);
    g.setColour (juce::Colour (0xfff4efe2));
    g.drawText (text, textArea, juce::Justification::centred, true);

    juce::Path arrow;
    const float ax = b.getRight() - 18.0f, ay = b.getCentreY();
    arrow.addTriangle (ax - 5.0f, ay - 3.0f, ax + 5.0f, ay - 3.0f, ax, ay + 4.0f);
    g.fillPath (arrow);
}

void RoomAudioProcessorEditor::RoomWindow::paintButton (juce::Graphics& g, bool over, bool)
{
    // A recessed window set into the panel.
    auto b = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colours::black.withAlpha (0.2f));
    g.fillRoundedRectangle (b, 4.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.35f), 0.0f, b.getY(),
                                             juce::Colours::transparentBlack, 0.0f, b.getY() + 7.0f, false));
    g.fillRoundedRectangle (b.withHeight (8.0f), 4.0f);
    g.setColour (look::ink.withAlpha (over ? 0.4f : 0.22f));
    g.drawRoundedRectangle (b, 4.0f, 1.0f);

    g.setColour (look::ink);
    g.setFont (look::font (22.0f, true));
    g.drawText (getButtonText(), b.reduced (14.0f, 0.0f).withTrimmedRight (20.0f), juce::Justification::centredLeft, true);

    juce::Path chevron;
    const float cx = b.getRight() - 18.0f, cy = b.getCentreY();
    chevron.startNewSubPath (cx - 5.0f, cy - 2.5f);
    chevron.lineTo (cx, cy + 2.5f);
    chevron.lineTo (cx + 5.0f, cy - 2.5f);
    g.setColour (look::dim);
    g.strokePath (chevron, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void RoomAudioProcessorEditor::ArrowKey::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto b = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (look::ink.withAlpha (down ? 0.18f : over ? 0.12f : 0.07f));
    g.fillRoundedRectangle (b, 3.0f);
    g.setColour (look::ink.withAlpha (0.3f));
    g.drawRoundedRectangle (b, 3.0f, 1.0f);

    juce::Path t;
    const auto c = b.getCentre();
    if (left)  t.addTriangle (c.x + 2.5f, c.y - 4.0f, c.x + 2.5f, c.y + 4.0f, c.x - 2.5f, c.y);
    else       t.addTriangle (c.x - 2.5f, c.y - 4.0f, c.x - 2.5f, c.y + 4.0f, c.x + 2.5f, c.y);
    g.setColour (look::ink);
    g.fillPath (t);
}

void RoomAudioProcessorEditor::TextLink::paintButton (juce::Graphics& g, bool over, bool)
{
    auto b = getLocalBounds().toFloat();
    const auto font = look::font (14.0f);
    g.setFont (font);
    g.setColour (over ? juce::Colours::white : look::ink);
    g.drawText (getButtonText(), b, juce::Justification::centred, false);
    const float w = textWidth (font, getButtonText());
    g.fillRect (b.getCentreX() - w * 0.5f, b.getCentreY() + 8.0f, w, 1.0f);
}

//==============================================================================
RoomAudioProcessorEditor::RoomAudioProcessorEditor (RoomAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      passes (*p.params.getParameter ("passes"), "Passes", 160.0f, false)
{
    setLookAndFeel (&lookAndFeel);
    logo = makeLogo();

    // A faint grain over the panel, so it reads as a painted surface rather than a screen.
    grain = juce::Image (juce::Image::ARGB, kWidth, kHeight, true);
    {
        juce::Random rng (7);
        juce::Image::BitmapData pixels (grain, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < kHeight; y += 3)
            for (int x = 0; x < kWidth; x += 3)
                pixels.setPixelColour (juce::jmin (kWidth - 1, x + rng.nextInt (3)),
                                       juce::jmin (kHeight - 1, y + rng.nextInt (3)),
                                       juce::Colours::white.withAlpha (0.025f + 0.04f * rng.nextFloat()));
    }

    auto attach = [this] (juce::Slider& s, const juce::String& id)
    {
        sliderAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.params, id, s));
        auto* param = processor.params.getParameter (id);
        s.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    };

    addAndMakeVisible (passes);
    attach (passes, "passes");
    passes.setMouseDragSensitivity (320);

    addAndMakeVisible (roomSwitch);
    attach (roomSwitch, "room");

    addAndMakeVisible (power);
    power.setTitle ("Power");
    powerAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.params, "bypass", power);

    addAndMakeVisible (presetButton);
    presetButton.onClick = [this] { showPresetMenu(); };

    addAndMakeVisible (roomWindow);
    roomWindow.onClick = [this] { showRoomMenu(); };

    for (auto* b : { &previousRoom, &nextRoom })
        addAndMakeVisible (*b);
    previousRoom.onClick = [this] { setRoom (currentRoom() - 1); };
    nextRoom.onClick = [this] { setRoom (currentRoom() + 1); };

    for (auto* b : { &openFolder, &rescan })
        addAndMakeVisible (*b);
    openFolder.onClick = [] { getRoomsFolder().startAsProcess(); };
    rescan.onClick = [this] { processor.rescanRooms(); repaint(); };

    // The controls, grouped the way the panel is printed.
    if constexpr (edition::isPro)
    {
        groups.push_back ({ "THE ROOM", { &addKnob ("speaker", "Speaker", 54), &addKnob ("depth", "Depth", 54),
                                          &addKnob ("length", "Length", 54), &addKnob ("focus", "Focus", 54),
                                          &addKnob ("damping", "Damping", 54) }, {} });
        groups.push_back ({ "TONE", { &addKnob ("lowcut", "Low cut", 46), &addKnob ("highcut", "High cut", 46),
                                      &addKnob ("tilt", "Tilt", 46) }, {} });
        groups.push_back ({ "SPACE", { &addKnob ("predelay", "Pre-delay", 46), &addKnob ("width", "Width", 46),
                                       &addKnob ("ducking", "Ducking", 46) }, {} });
        groups.push_back ({ "OUT", { &addKnob ("mix", "Mix", 46), &addKnob ("output", "Output", 46) }, {} });
    }
    else
    {
        groups.push_back ({ "THE ROOM", { &addKnob ("speaker", "Speaker", 80) }, {} });
        groups.push_back ({ "TONE", { &addKnob ("lowcut", "Low cut", 80), &addKnob ("highcut", "High cut", 80) }, {} });
        groups.push_back ({ "SPACE", { &addKnob ("ducking", "Ducking", 80) }, {} });
        groups.push_back ({ "OUT", { &addKnob ("mix", "Mix", 80), &addKnob ("output", "Output", 80) }, {} });
    }

    setSize (kWidth, kHeight);
    timerCallback();
    startTimerHz (30);
}

RoomAudioProcessorEditor::~RoomAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

CreamKnob& RoomAudioProcessorEditor::addKnob (const juce::String& id, const juce::String& label, float diameter)
{
    knobs.push_back (std::make_unique<CreamKnob> (*processor.params.getParameter (id), label, diameter, true));
    auto& knob = *knobs.back();
    addAndMakeVisible (knob);
    sliderAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.params, id, knob));
    auto* param = processor.params.getParameter (id);
    knob.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    return knob;
}

int RoomAudioProcessorEditor::currentRoom() const
{
    auto* param = processor.params.getParameter ("room");
    return juce::roundToInt (param->convertFrom0to1 (param->getValue()));
}

void RoomAudioProcessorEditor::setRoom (int number)
{
    const int count = juce::jmax (1, (int) processor.getRooms().size());
    number = juce::jlimit (1, count, number);
    auto* param = processor.params.getParameter ("room");
    param->beginChangeGesture();
    param->setValueNotifyingHost (param->convertTo0to1 ((float) number));
    param->endChangeGesture();
}

void RoomAudioProcessorEditor::showRoomMenu()
{
    juce::PopupMenu menu;
    const auto& rooms = processor.getRooms();
    const int current = currentRoom();
    for (int i = 0; i < (int) rooms.size(); ++i)
        menu.addItem (i + 1, juce::String (i + 1) + "   " + rooms[(size_t) i].name, true, i + 1 == current);

    juce::Component::SafePointer<RoomAudioProcessorEditor> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&roomWindow),
                        [safe] (int chosen) { if (safe != nullptr && chosen > 0) safe->setRoom (chosen); });
}

void RoomAudioProcessorEditor::showPresetMenu()
{
    juce::PopupMenu menu;
    const auto& list = presets::factory();
    for (int i = 0; i < (int) list.size(); ++i)
        menu.addItem (i + 1, list[(size_t) i].name, true, i == processor.getCurrentProgram());

    juce::Component::SafePointer<RoomAudioProcessorEditor> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetButton),
                        [safe] (int chosen) { if (safe != nullptr && chosen > 0) safe->processor.applyPreset (chosen - 1); });
}

void RoomAudioProcessorEditor::timerCallback()
{
    const auto& rooms = processor.getRooms();
    const int room = currentRoom();
    if (juce::isPositiveAndNotGreaterThan (room, (int) rooms.size()))
        roomWindow.setButtonText (rooms[(size_t) room - 1].name);

    presetButton.setButtonText (juce::String (juce::CharPointer_UTF8 ("Preset  \xc2\xb7  ")) + processor.getProgramName (processor.getCurrentProgram()));
    repaint();
}

//==============================================================================
void RoomAudioProcessorEditor::resized()
{
    const int right = kWidth - kMargin;

    // Header.
    presetButton.setBounds (right - 290, 26, 290, 44);
    power.setBounds (presetButton.getX() - 22 - 104, 24, 104, 48);

    // Room selector and chart.
    roomSwitch.setBounds (kMargin, 102, 124, 124);
    roomWindow.setBounds (172, 126, 268, 46);
    previousRoom.setBounds (172, 182, 36, 28);
    nextRoom.setBounds (214, 182, 36, 28);
    chartArea = { 468, 100, right - 468, 144 };

    // Passes and its counter.
    passes.setBounds (67, 296, 160, 160);
    counterArea = { 67, 488, 160, 70 };

    // Knob groups.
    const int x0 = 288, width = right - x0;
    auto placeGroup = [] (Group& gr, juce::Rectangle<int> area)
    {
        gr.area = area;
        auto knobRow = area.withTrimmedTop (22);
        const int n = (int) gr.knobs.size();
        for (int j = 0; j < n; ++j)
        {
            auto* k = gr.knobs[(size_t) j];
            const int cx = knobRow.getX() + (int) ((float) knobRow.getWidth() * ((float) j + 0.5f) / (float) n);
            k->setBounds (cx - k->preferredWidth() / 2, knobRow.getY(), k->preferredWidth(), k->preferredHeight());
        }
    };

    if constexpr (edition::isPro)
    {
        placeGroup (groups[0], { x0, 272, width, 124 });
        placeGroup (groups[1], { x0, 414, 210, 116 });
        placeGroup (groups[2], { x0 + 230, 414, 210, 116 });
        placeGroup (groups[3], { x0 + 460, 414, 140, 116 });
    }
    else
    {
        const int colA = (width - 28) / 3, colB = width - 28 - colA;
        placeGroup (groups[0], { x0, 272, colA, 150 });
        placeGroup (groups[1], { x0 + colA + 28, 272, colB, 150 });
        placeGroup (groups[2], { x0, 432, colA, 150 });
        placeGroup (groups[3], { x0 + colA + 28, 432, colB, 150 });
    }

    // Footer.
    statusArea = { kMargin, 610, 520, 26 };
    rescan.setBounds (right - 70, 608, 70, 30);
    openFolder.setBounds (rescan.getX() - 110, 608, 110, 30);
}

void RoomAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (look::panel);
    g.drawImageAt (grain, 0, 0);

    const int right = kWidth - kMargin;

    // Header: logo, name, maker.
    g.setColour (look::ink);
    g.fillPath (logo, juce::AffineTransform::scale (46.0f / 1200.0f).translated ((float) kMargin, 25.0f));

    const auto titleFont = look::font (28.0f, true, 0.16f);
    const juce::String title = juce::String (edition::name).toUpperCase();
    g.setFont (titleFont);
    g.drawText (title, 94, 28, 300, 40, juce::Justification::centredLeft, false);
    g.setColour (look::dim);
    g.setFont (look::font (14.0f));
    g.drawText ("Amberleg Technology Audio", 94 + (int) textWidth (titleFont, title) + 16, 33, 260, 34,
                juce::Justification::centredLeft, false);

    g.setColour (look::rule);
    g.fillRect ((float) kMargin, 84.0f, (float) (right - kMargin), 1.5f);

    // Room caption and type.
    const auto& rooms = processor.getRooms();
    const int room = currentRoom();
    drawCaption (g, "ROOM " + juce::String (room) + " OF " + juce::String ((int) rooms.size()), { 172.0f, 104.0f, 268.0f, 16.0f });
    if (juce::isPositiveAndNotGreaterThan (room, (int) rooms.size()))
    {
        g.setColour (look::dim);
        g.setFont (look::font (14.0f));
        g.drawText (rooms[(size_t) room - 1].isModelled() ? "Modelled room" : "Recorded room",
                    262, 182, 180, 28, juce::Justification::centredLeft, false);
    }

    // Chart recorder.
    {
        auto area = chartArea.toFloat();
        auto top = area.removeFromTop (16.0f);
        drawCaption (g, "WHAT THE ROOM IS LEAVING", top);
        drawCaption (g, "PASS " + juce::String (processor.getPlayingPasses(), 1), top, juce::Justification::centredRight);

        auto labels = area.removeFromBottom (16.0f);
        g.setColour (look::dim);
        g.setFont (look::font (12.0f));
        g.drawText ("40 Hz", labels, juce::Justification::bottomLeft, false);
        g.drawText ("16 kHz", labels, juce::Justification::bottomRight, false);

        drawSpectrum (g, area.withTrimmedTop (4.0f).withTrimmedBottom (2.0f));
    }

    g.setColour (look::rule);
    g.fillRect ((float) kMargin, 258.0f, (float) (right - kMargin), 1.5f);

    // Passes: dots around the knob, counter below.
    drawPassDots (g);
    drawCounter (g, counterArea.toFloat());

    // Group headings: a spaced caption and a thin rule to the end of the group.
    for (auto& gr : groups)
    {
        auto strip = gr.area.toFloat().removeFromTop (16.0f);
        drawCaption (g, gr.name, strip);
        const float tw = textWidth (look::font (13.0f, false, 0.14f), gr.name);
        g.setColour (look::ink.withAlpha (0.3f));
        g.fillRect (strip.getX() + tw + 10.0f, strip.getCentreY(), strip.getWidth() - tw - 10.0f, 1.5f);
    }

    // Footer.
    g.setColour (look::rule);
    g.fillRect ((float) kMargin, 600.0f, (float) (right - kMargin), 1.5f);

    const auto snap = processor.getBuildingSnapshot();
    juce::String status;
    if (snap->problem.isNotEmpty())
        status = snap->problem;
    else if (snap->passesWanted == 0 || snap->passesReady() == 0)
        status = "Listening to the room...";
    else if (! snap->isComplete())
        status = "Building passes: " + juce::String (snap->passesReady()) + " of " + juce::String (snap->passesWanted);
    else
        status = "All " + juce::String (snap->passesWanted) + " passes ready";

    g.setColour (look::dim);
    g.setFont (look::font (14.0f));
    g.drawText (status, statusArea, juce::Justification::centredLeft, true);
}

void RoomAudioProcessorEditor::drawPassDots (juce::Graphics& g)
{
    // One dot per pass around the Passes knob: bright up to the pass you're
    // hearing, dimmer once a pass is built, faint until then.
    const auto snap = processor.getPlayingSnapshot();
    const int ready = snap != nullptr ? snap->passesReady() : 0;
    const int heard = (int) std::floor (processor.getPlayingPasses());
    const auto c = passes.getBounds().toFloat().getCentre();

    for (int i = 1; i <= edition::maxPasses; ++i)
    {
        const float a = kStartAngle + (kEndAngle - kStartAngle) * (float) (i - 1) / (float) (edition::maxPasses - 1);
        const auto p = c.getPointOnCircumference (100.0f, a);
        const float alpha = (ready > 0 && i <= heard) ? 0.95f : (i <= ready ? 0.32f : 0.1f);
        g.setColour (look::ink.withAlpha (alpha));
        g.fillEllipse (p.x - 2.5f, p.y - 2.5f, 5.0f, 5.0f);
    }
}

void RoomAudioProcessorEditor::drawCounter (juce::Graphics& g, juce::Rectangle<float> area)
{
    // A mechanical tape counter: 07.3
    const juce::String text = juce::String::formatted ("%04.1f", (double) processor.getPlayingPasses());
    const float digitW = 30.0f, digitH = 42.0f, dotW = 10.0f, gap = 3.0f;
    float total = 0.0f;
    for (auto ch : text)
        total += (ch == '.' ? dotW : digitW) + gap;
    total -= gap;

    float x = area.getCentreX() - total * 0.5f;
    const float y = area.getY();

    for (auto ch : text)
    {
        if (ch == '.')
        {
            g.setColour (look::ink);
            g.fillEllipse (x + dotW * 0.5f - 2.5f, y + digitH - 8.0f, 5.0f, 5.0f);
            x += dotW + gap;
            continue;
        }

        juce::Rectangle<float> box (x, y, digitW, digitH);
        g.setColour (look::ink.withAlpha (0.2f));
        g.drawRoundedRectangle (box.expanded (1.0f), 4.0f, 1.5f);
        juce::ColourGradient drum (juce::Colour (0xff07090d), 0.0f, box.getY(), juce::Colour (0xff07090d), 0.0f, box.getBottom(), false);
        drum.addColour (0.3, juce::Colour (0xff1c222c));
        drum.addColour (0.7, juce::Colour (0xff1c222c));
        g.setGradientFill (drum);
        g.fillRoundedRectangle (box, 3.0f);

        g.setColour (look::ink);
        g.setFont (look::font (30.0f, true));
        g.drawText (juce::String::charToString (ch), box, juce::Justification::centred, false);
        x += digitW + gap;
    }

    drawCaption (g, juce::String (juce::CharPointer_UTF8 ("PASSES  \xc2\xb7  OF ")) + juce::String (edition::maxPasses),
                 { area.getX() - 40.0f, y + digitH + 8.0f, area.getWidth() + 80.0f, 16.0f }, juce::Justification::centred);
}

void RoomAudioProcessorEditor::drawSpectrum (juce::Graphics& g, juce::Rectangle<float> area)
{
    // Chart paper.
    g.setColour (look::paper);
    g.fillRoundedRectangle (area, 6.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.35f), 0.0f, area.getY(),
                                             juce::Colours::transparentBlack, 0.0f, area.getY() + 8.0f, false));
    g.fillRoundedRectangle (area.withHeight (10.0f), 6.0f);

    auto plot = area.reduced (10.0f, 8.0f);
    g.setColour (look::grid.withAlpha (0.5f));
    for (float y = plot.getY() + 11.0f; y < plot.getBottom(); y += 11.0f)
        g.fillRect (plot.getX(), y, plot.getWidth(), 0.6f);
    for (int i = 0; i <= 10; ++i)
        g.fillRect (plot.getX() + plot.getWidth() * (float) i / 10.0f, plot.getY(), 0.6f, plot.getHeight());

    const auto snap = processor.getPlayingSnapshot();
    const int ready = snap != nullptr ? snap->passesReady() : 0;
    if (ready == 0)
        return;

    // Blend the spectra of the two passes either side of the knob.
    const float p = juce::jlimit (1.0f, (float) ready, processor.getPlayingPasses());
    const int lo = (int) std::floor (p);
    const int hi = juce::jmin (lo + 1, ready);
    const float t = p - (float) lo;
    const auto& a = *snap->spectra[(size_t) lo - 1];
    const auto& b = *snap->spectra[(size_t) hi - 1];

    const float floorDb = -48.0f;
    juce::Path line;
    for (int i = 0; i < ata::kSpectrumPoints; ++i)
    {
        const float db = juce::jmax (floorDb, a[(size_t) i] * (1.0f - t) + b[(size_t) i] * t);
        const float x = plot.getX() + plot.getWidth() * (float) i / (float) (ata::kSpectrumPoints - 1);
        const float y = plot.getY() + plot.getHeight() * (db / floorDb);
        if (i == 0)
            line.startNewSubPath (x, y);
        else
            line.lineTo (x, y);
    }

    g.setColour (look::trace);
    g.strokePath (line, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
