#include "PluginEditor.h"
#include "Presets.h"

using namespace juce;

namespace bl
{
// ---- StepGrid --------------------------------------------------------------------------------

StepGrid::StepGrid (BoogieLowProcessor& p, BoogieLowContent& o) : proc (p), owner (o)
{
    setTooltip ("Accent pattern, one step per 16th note, locked to the host. Click or drag to toggle steps. "
                "Notes that start on a lit step are accented when Accent Source is Pattern or Both.");
}

Rectangle<float> StepGrid::cell (int i) const
{
    const float gap = 4.0f, groupGap = 10.0f;
    const float w = (getWidth() - 15 * gap - 3 * (groupGap - gap)) / 16.0f;
    const float x = i * (w + gap) + (i / 4) * (groupGap - gap);
    return { x, 14.0f, w, (float) getHeight() - 14.0f };
}

int StepGrid::cellAt (Point<float> p) const
{
    for (int i = 0; i < kSteps; ++i) if (cell (i).expanded (2, 0).contains (p)) return i;
    return -1;
}

void StepGrid::paint (Graphics& g)
{
    const auto& t = owner.theme();
    const auto mask = proc.getAccentMask();
    const int cur = proc.getEngine().currentStep();
    g.setFont (Font (FontOptions (10.0f, Font::bold)));
    for (int i = 0; i < kSteps; ++i)
    {
        auto r = cell (i);
        const bool on = (mask >> i) & 1u;
        g.setColour (t.textDim);
        g.drawText (String (i + 1), r.withY (0).withHeight (12).toNearestInt(), Justification::centred);
        if (i == cur) { g.setColour (t.accent.withAlpha (0.35f)); g.fillRoundedRectangle (r.expanded (2.5f), t.corner * 0.5f); }
        g.setColour (on ? t.stepOn : t.stepOff);
        g.fillRoundedRectangle (r, t.corner * 0.4f);
        if (on) { g.setColour (Colours::white.withAlpha (0.25f)); g.fillRoundedRectangle (r.withHeight (r.getHeight() * 0.35f).reduced (3, 2), 2.0f); }
        g.setColour (i == cur ? t.accent : t.panelEdge.withAlpha (0.6f));
        g.drawRoundedRectangle (r, t.corner * 0.4f, i == cur ? 2.0f : 1.0f);
    }
}

void StepGrid::mouseDown (const MouseEvent& e)
{
    const int i = cellAt (e.position);
    if (i < 0) return;
    dragTarget = ((proc.getAccentMask() >> i) & 1u) ? 0 : 1;
    proc.toggleAccentStep (i);
    lastDragged = i;
    repaint();
}

void StepGrid::mouseDrag (const MouseEvent& e)
{
    const int i = cellAt (e.position);
    if (i < 0 || i == lastDragged || dragTarget < 0) return;
    lastDragged = i;
    const bool on = (proc.getAccentMask() >> i) & 1u;
    if ((int) on != dragTarget) proc.toggleAccentStep (i);
    repaint();
}

void StepGrid::tick()
{
    const int cur = proc.getEngine().currentStep();
    const auto mask = proc.getAccentMask();
    if (cur != shownStep || mask != shownMask) { shownStep = cur; shownMask = mask; repaint(); }
}

// ---- Scope -------------------------------------------------------------------------------------

void Scope::paint (Graphics& g)
{
    const auto& t = owner.theme();
    auto r = getLocalBounds().toFloat();
    g.setColour (t.scopeBg);
    g.fillRoundedRectangle (r, t.corner * 0.6f);
    g.setColour (t.scope.withAlpha (0.12f));
    for (int i = 1; i < 4; ++i) g.drawHorizontalLine ((int) (r.getHeight() * i / 4), 4.0f, r.getWidth() - 4);

    proc.getEngine().copyScope (buf.data(), (int) buf.size());
    const int show = 900;
    int start = (int) buf.size() - show - 1;
    for (int i = start; i > 1; --i)
        if (buf[(size_t) i - 1] < 0 && buf[(size_t) i] >= 0) { start = i; break; }
    float pk = 0.05f;
    for (int i = 0; i < show; ++i) pk = jmax (pk, std::abs (buf[(size_t) (start + i)]));
    Path p;
    for (int i = 0; i < show; ++i)
    {
        const float x = r.getX() + 4 + (r.getWidth() - 8) * i / (float) (show - 1);
        const float y = r.getCentreY() - buf[(size_t) (start + i)] / pk * r.getHeight() * 0.42f;
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    g.setColour (t.scope.withAlpha (0.25f));
    g.strokePath (p, PathStrokeType (4.0f));
    g.setColour (t.scope);
    g.strokePath (p, PathStrokeType (1.6f));
}

// ---- OctaveButton ----------------------------------------------------------------------------

void OctaveButton::set (bool on)
{
    if (auto* p = proc.apvts.getParameter ("oct_jump"))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (on ? 1.0f : 0.0f);
        p->endChangeGesture();
    }
}

void OctaveButton::mouseDown (const MouseEvent& e)
{
    const bool on = proc.apvts.getRawParameterValue ("oct_jump")->load() > 0.5f;
    set (latch ? ! on : true);
    TextButton::mouseDown (e);
}

void OctaveButton::mouseUp (const MouseEvent& e)
{
    if (! latch) set (false);
    TextButton::mouseUp (e);
}

// ---- Content ---------------------------------------------------------------------------------

BoogieLowContent::BoogieLowContent (BoogieLowProcessor& p)
    : proc (p), steps (p, *this), scope (p, *this), octButton (p),
      keyboard (p.keyboardState, MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lnf);

    addKnob ("WAVE", "wave", "Saw to square. The square uses Pulse Width.");
    addKnob ("WIDTH", "pulse_width", "Pulse width of the square. Narrow is nasal and hollow.");
    addKnob ("SUB", "sub", "Sub oscillator, one octave down.");
    addKnob ("OCTAVE", "octave", "Transposes the whole synth by octaves.");
    addKnob ("FINE", "fine", "Fine tune in cents.").slider.getProperties().set ("bipolar", true);
    addKnob ("CUTOFF", "cutoff", "Base cutoff of the 4-pole ladder filter.");
    addKnob ("RESO", "reso", "Resonance. Past 85% it starts to whistle and squelch.");
    addKnob ("ENV", "env_amt", "How far the filter envelope opens the filter on each note (up to 5.5 octaves).");
    addKnob ("DECAY", "f_decay", "Filter envelope decay. Accented notes decay faster for that snap.");
    addKnob ("KEY", "key_track", "Cutoff follows the keyboard. 100% tracks pitch exactly.");
    addKnob ("DRIVE", "drive", "Saturates the filter input and the output stage.");
    addKnob ("ACCENT", "accent", "How hard accents hit: extra filter sweep, shorter decay, more level and slap. "
                                 "Back-to-back accents charge up for the classic squelch.");
    addKnob ("SLAP", "slap", "Slap transient layer: a thumb pop plus a fret click on each new note.");
    addKnob ("TONE", "slap_tone", "Slap brightness: dark thump to bright click.");
    addKnob ("PLUCK", "pluck", "Pluck: a quick pitch twang and a transient boost at the start of each note.");
    addKnob ("ATTACK", "attack", "Amp attack.");
    addKnob ("DECAY ", "a_decay", "Amp decay to the sustain level.");
    addKnob ("SUSTAIN", "sustain", "Amp sustain level.");
    addKnob ("RELEASE", "release", "Amp release.");
    addKnob ("GLIDE", "glide", "Glide time. Glide only happens between overlapping (legato) notes; detached notes jump.");
    addKnob ("BEND", "bend_range", "Pitch wheel range in semitones.");
    addKnob ("OUTPUT", "output", "Output level.").slider.getProperties().set ("bipolar", true);

    addBox (subWaveBox, "sub_wave", subWaveAtt, "Sub oscillator shape.");
    addBox (accentSrcBox, "accent_src", accentSrcAtt, "What makes a note accented: velocity 100 or more, the step pattern, or both.");
    addBox (octModeBox, "oct_mode", octModeAtt, "OCT JUMP mode: up an octave, down an octave, or every other note up (funk octave runs).");

    addAndMakeVisible (steps);
    addAndMakeVisible (scope);
    addAndMakeVisible (octButton);
    octButton.setTooltip ("Hold while you play to jump an octave (or turn on Latch). In Alternate mode every other note jumps.");
    addAndMakeVisible (latchToggle);
    latchToggle.setTooltip ("Latch: OCT JUMP stays on until you click it again.");
    latchToggle.onClick = [this] { octButton.latch = latchToggle.getToggleState(); };

    for (auto* b : { &clearButton, &fourButton })
    {
        addAndMakeVisible (*b);
    }
    clearButton.onClick = [this] { proc.setAccentMask (0); steps.repaint(); };
    clearButton.setTooltip ("Clear all accent steps.");
    fourButton.onClick = [this] { proc.setAccentMask (maskFromString ("x...x...x...x...")); steps.repaint(); };
    fourButton.setTooltip ("Accent every beat.");

    keyboard.setAvailableRange (24, 72);
    keyboard.setLowestVisibleKey (24);
    keyboard.setOctaveForMiddleC (4);
    keyboard.setKeyWidth (W / 28.0f - 0.5f);
    addAndMakeVisible (keyboard);

    addAndMakeVisible (presetButton);
    presetButton.onClick = [this] { showPresetMenu(); };
    presetButton.setTooltip ("Presets");
    for (auto* b : { &prevButton, &nextButton, &saveButton }) addAndMakeVisible (*b);
    prevButton.onClick = [this] { proc.stepPreset (-1); };
    nextButton.onClick = [this] { proc.stepPreset (1); };
    saveButton.onClick = [this] { savePresetDialog(); };

    for (size_t i = 0; i < themes().size(); ++i) themeBox.addItem (themes()[i].name, (int) i + 1);
    themeBox.onChange = [this] { applyTheme (themeBox.getSelectedItemIndex()); };
    addAndMakeVisible (themeBox);
    themeBox.setTooltip ("UI theme");
    const float scales[] = { 0.75f, 1.0f, 1.25f, 1.5f };
    for (int i = 0; i < 4; ++i) scaleBox.addItem (String (roundToInt (scales[i] * 100)) + "%", i + 1);
    scaleBox.setSelectedItemIndex (proc.uiScale < 0.9f ? 0 : proc.uiScale < 1.1f ? 1 : proc.uiScale < 1.4f ? 2 : 3, dontSendNotification);
    scaleBox.onChange = [this, scales]
    {
        proc.uiScale = scales[jlimit (0, 3, scaleBox.getSelectedItemIndex())];
        if (onScaleChange) onScaleChange (proc.uiScale);
    };
    addAndMakeVisible (scaleBox);
    scaleBox.setTooltip ("UI size");

    noteLabel.setJustificationType (Justification::centred);
    addAndMakeVisible (noteLabel);

    themeBox.setSelectedItemIndex (jlimit (0, (int) themes().size() - 1, proc.themeIndex), dontSendNotification);
    applyTheme (themeBox.getSelectedItemIndex());
    setSize (W, H);
    startTimerHz (30);
}

BoogieLowContent::~BoogieLowContent()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

BoogieLowContent::Knob& BoogieLowContent::addKnob (const String& label, const char* paramId, const String& tip)
{
    auto k = std::make_unique<Knob>();
    k->label = label.trim();
    k->slider.setName (label);
    k->slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (Slider::TextBoxBelow, false, 80, 16);
    k->slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    k->slider.setTooltip (tip);
    k->slider.setPopupDisplayEnabled (false, false, this);
    addAndMakeVisible (k->slider);
    k->attach = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramId, k->slider);
    if (auto* p = proc.apvts.getParameter (paramId))
        k->slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    knobs.push_back (std::move (k));
    return *knobs.back();
}

BoogieLowContent::Knob* BoogieLowContent::knob (const String& label)
{
    for (auto& k : knobs) if (k->slider.getName() == label) return k.get();
    jassertfalse;
    return nullptr;
}

void BoogieLowContent::addBox (ComboBox& box, const char* paramId, std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment>& att, const String& tip)
{
    if (auto* p = dynamic_cast<AudioParameterChoice*> (proc.apvts.getParameter (paramId)))
        box.addItemList (p->choices, 1);
    box.setTooltip (tip);
    addAndMakeVisible (box);
    att = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, paramId, box);
}

void BoogieLowContent::placeKnobs (const std::vector<Knob*>& list, Rectangle<int> area)
{
    const int n = (int) list.size();
    const int w = area.getWidth() / jmax (1, n);
    for (int i = 0; i < n; ++i)
        list[(size_t) i]->slider.setBounds (Rectangle<int> (area.getX() + i * w, area.getY() + 16, w, area.getHeight() - 16).reduced (4, 0));
}

void BoogieLowContent::resized()
{
    panels.clear();
    auto panel = [this] (const String& title, int x, int y, int w, int h) { panels.push_back ({ title, { x, y, w, h } }); return Rectangle<int> (x + 10, y + 26, w - 20, h - 34); };

    // header
    presetButton.setBounds (370, 16, 260, 32);
    prevButton.setBounds (334, 16, 32, 32);
    nextButton.setBounds (634, 16, 32, 32);
    saveButton.setBounds (672, 16, 64, 32);
    themeBox.setBounds (W - 250, 20, 140, 26);
    scaleBox.setBounds (W - 102, 20, 82, 26);

    const int knobH = 106;
    // row 1
    auto osc = panel ("OSCILLATORS", 16, 70, 438, 150);
    placeKnobs ({ knob ("WAVE"), knob ("WIDTH"), knob ("SUB"), knob ("OCTAVE"), knob ("FINE") }, osc.withHeight (knobH - 12));
    subWaveBox.setBounds (osc.getX() + 2 * osc.getWidth() / 5 + 6, osc.getY() + knobH - 10, osc.getWidth() / 5 - 12, 20);
    auto fil = panel ("FILTER", 466, 70, 518, 150);
    placeKnobs ({ knob ("CUTOFF"), knob ("RESO"), knob ("ENV"), knob ("DECAY"), knob ("KEY"), knob ("DRIVE") }, fil.withHeight (knobH - 12));

    // row 2
    auto acc = panel ("ACCENT", 16, 232, 590, 150);
    knob ("ACCENT")->slider.setBounds (Rectangle<int> (acc.getX(), acc.getY() + 16, 84, knobH - 30));
    accentSrcBox.setBounds (acc.getX() + 2, acc.getBottom() - 22, 84, 22);
    steps.setBounds (acc.getX() + 100, acc.getY() + 6, acc.getWidth() - 100, 70);
    clearButton.setBounds (acc.getX() + 100, acc.getBottom() - 32, 64, 26);
    fourButton.setBounds (acc.getX() + 170, acc.getBottom() - 32, 52, 26);
    auto slap = panel ("SLAP & PLUCK", 618, 232, 366, 150);
    placeKnobs ({ knob ("SLAP"), knob ("TONE"), knob ("PLUCK") }, slap.withWidth (230).withHeight (knobH));
    scope.setBounds (slap.getX() + 236, slap.getY() + 4, slap.getWidth() - 236, slap.getHeight() - 8);

    // row 3
    auto amp = panel ("AMP", 16, 394, 360, 150);
    placeKnobs ({ knob ("ATTACK"), knob ("DECAY "), knob ("SUSTAIN"), knob ("RELEASE") }, amp.withHeight (knobH));
    auto gl = panel ("GLIDE & OCTAVE", 388, 394, 380, 150);
    placeKnobs ({ knob ("GLIDE"), knob ("BEND") }, gl.withWidth (170).withHeight (knobH));
    octButton.setBounds (gl.getX() + 184, gl.getY() + 4, gl.getWidth() - 184, 62);
    octModeBox.setBounds (gl.getX() + 184, gl.getY() + 74, 110, 22);
    latchToggle.setBounds (gl.getX() + 300, gl.getY() + 74, 70, 22);
    auto out = panel ("OUTPUT", 780, 394, 204, 150);
    placeKnobs ({ knob ("OUTPUT") }, out.withWidth (90).withHeight (knobH));
    noteLabel.setBounds (out.getX() + 92, out.getY() + 20, out.getWidth() - 92, 60);

    keyboard.setBounds (16, 556, W - 32, H - 556 - 12);
    background = {};
}

void BoogieLowContent::paint (Graphics& g)
{
    const auto& t = theme();
    if (background.isNull())
    {
        background = Image (Image::ARGB, W, H, true);
        Graphics bg (background);
        lnf.paintBackdrop (bg, W, H);
    }
    g.drawImageAt (background, 0, 0);

    // logo
    g.setColour (t.accent);
    g.setFont (Font (FontOptions (34.0f, Font::bold)).withExtraKerningFactor (0.06f).withHorizontalScale (1.1f));
    g.drawText ("BOOGIE LOW", 18, 10, 300, 40, Justification::centredLeft);
    g.setColour (t.textDim);
    g.setFont (Font (FontOptions (11.0f, Font::bold)).withExtraKerningFactor (0.2f));
    g.drawText ("ELECTROFUNK BASS", 20, 46, 300, 14, Justification::centredLeft);

    for (const auto& p : panels)
    {
        auto r = p.bounds.toFloat();
        g.setColour (Colours::black.withAlpha (0.18f));
        g.fillRoundedRectangle (r.translated (0, 3), t.corner);
        g.setColour (t.panel);
        g.fillRoundedRectangle (r, t.corner);
        g.setColour (t.panelEdge);
        g.drawRoundedRectangle (r.reduced (0.5f), t.corner, 1.2f);
        g.setColour (t.accent);
        g.setFont (Font (FontOptions (12.0f, Font::bold)).withExtraKerningFactor (0.12f));
        g.drawText (p.title, p.bounds.getX() + 12, p.bounds.getY() + 6, p.bounds.getWidth() - 24, 16, Justification::centredLeft);
    }

    // knob labels
    g.setFont (Font (FontOptions (11.0f, Font::bold)).withExtraKerningFactor (0.08f));
    for (const auto& k : knobs)
    {
        auto b = k->slider.getBounds();
        g.setColour (t.textDim);
        g.drawText (k->label, b.getX() - 6, b.getY() - 16, b.getWidth() + 12, 14, Justification::centred);
    }

    // accent lamp
    auto lamp = Rectangle<float> (802.0f, 500.0f, 14.0f, 14.0f).withX ((float) noteLabel.getX() + 8).withY ((float) noteLabel.getBottom() + 8);
    const bool lit = shownGate && shownAccent;
    if (lit) { g.setColour (t.accent2.withAlpha (0.35f)); g.fillEllipse (lamp.expanded (4)); }
    g.setColour (lit ? t.accent2 : t.track);
    g.fillEllipse (lamp);
    g.setColour (t.textDim);
    g.setFont (Font (FontOptions (11.0f, Font::bold)));
    g.drawText ("ACCENT", (int) lamp.getRight() + 6, (int) lamp.getY() - 1, 70, 16, Justification::centredLeft);
}

void BoogieLowContent::applyTheme (int index)
{
    index = jlimit (0, (int) themes().size() - 1, index);
    proc.themeIndex = index;
    lnf.setTheme (themes()[(size_t) index]);
    const auto& t = theme();
    for (auto& k : knobs)
    {
        k->slider.setColour (Slider::textBoxTextColourId, t.text);
        k->slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    }
    noteLabel.setColour (Label::textColourId, t.text);
    noteLabel.setFont (Font (FontOptions (26.0f, Font::bold)));
    background = {};
    sendLookAndFeelChange();
    repaint();
}

void BoogieLowContent::showPresetMenu()
{
    PopupMenu m;
    m.addSectionHeader ("Factory");
    const auto& f = factoryPresets();
    for (int i = 0; i < (int) f.size(); ++i) m.addItem (i + 1, f[(size_t) i].name, true, proc.getPresetName() == String (f[(size_t) i].name));
    const auto users = proc.userPresets();
    if (! users.isEmpty())
    {
        m.addSectionHeader ("User");
        for (int i = 0; i < users.size(); ++i) m.addItem (1000 + i, users[i].getFileNameWithoutExtension());
    }
    m.addSeparator();
    m.addItem (2000, "Reveal preset folder");
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (presetButton), [this, users] (int r)
    {
        if (r >= 1 && r < 1000) proc.loadFactoryPreset (r - 1);
        else if (r >= 1000 && r < 2000) proc.loadUserPreset (users[r - 1000]);
        else if (r == 2000) { auto d = BoogieLowProcessor::userPresetFolder(); d.createDirectory(); d.revealToUser(); }
    });
}

void BoogieLowContent::savePresetDialog()
{
    saveWindow = std::make_unique<AlertWindow> ("Save preset", "Name:", MessageBoxIconType::NoIcon, this);
    saveWindow->addTextEditor ("name", proc.getPresetName());
    saveWindow->addButton ("Save", 1, KeyPress (KeyPress::returnKey));
    saveWindow->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    saveWindow->enterModalState (true, ModalCallbackFunction::create ([this] (int r)
    {
        if (r == 1 && saveWindow != nullptr) proc.saveUserPreset (saveWindow->getTextEditorContents ("name"));
        saveWindow.reset();
    }), false);
}

void BoogieLowContent::timerCallback()
{
    steps.tick();
    scope.repaint();
    const auto name = proc.getPresetName();
    if (name != shownPreset) { shownPreset = name; presetButton.setButtonText (name); }
    const bool on = proc.apvts.getRawParameterValue ("oct_jump")->load() > 0.5f;
    if (octButton.getToggleState() != on) octButton.setToggleState (on, dontSendNotification);

    const auto& e = proc.getEngine();
    const bool gate = e.noteSounding(), accent = e.lastNoteAccented();
    const int note = e.lastNote();
    noteLabel.setText (note >= 0 && gate ? MidiMessage::getMidiNoteName (note, true, true, 4) : String ("-"), dontSendNotification);
    if (gate != shownGate || accent != shownAccent) { shownGate = gate; shownAccent = accent; repaint (noteLabel.getBounds().expanded (0, 40)); }
}

// ---- Editor ----------------------------------------------------------------------------------

BoogieLowEditor::BoogieLowEditor (BoogieLowProcessor& p) : AudioProcessorEditor (p), proc (p), content (p)
{
    addAndMakeVisible (content);
    content.onScaleChange = [this] (float s) { setScale (s); };
    setScale (proc.uiScale);
}

void BoogieLowEditor::setScale (float s)
{
    content.setTransform (AffineTransform::scale (s));
    setSize (roundToInt (BoogieLowContent::W * s), roundToInt (BoogieLowContent::H * s));
}

void BoogieLowEditor::resized() { content.setBounds (0, 0, BoogieLowContent::W, BoogieLowContent::H); }
} // namespace bl
