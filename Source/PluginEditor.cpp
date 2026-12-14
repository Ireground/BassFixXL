#include "PluginEditor.h"

using namespace bxlui;

namespace
{
    ith::Palette& T = ith::palette();

    juce::Font font (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }

    juce::String noteText (double hz)
    {
        if (hz <= 0) return "--";
        const int midi = (int) std::lround (bxl::hzToMidi (hz));
        return juce::String (bxl::noteName (midi)) + juce::String (midi / 12 - 1);
    }

    juce::String noteNameMidi (int midi) { return juce::String (bxl::noteName (midi)) + juce::String (midi / 12 - 1); }

    juce::String dbText (double db, int dec = 1)
    {
        if (std::abs (db) < 0.05) return "0.0 dB";
        return (db > 0 ? "+" : "") + juce::String (db, dec) + " dB";
    }

    // module panels: QUICK, LEVEL, SUB, HARMONICS, GRIT, OUTPUT
    constexpr float modY = 364, modH = 340, modW = 173, modGap = 10;
    juce::Rectangle<float> modRect (int i) { return { 16 + i * (modW + modGap), modY, modW, modH }; }
    const char* modTitles[] = { "QUICK", "LEVEL", "SUB LAYER", "HARMONICS", "GRIT", "OUTPUT" };
    const char* modOnIds[]  = { "qOn", "lvOn", "subOn", "hOn", "gOn", nullptr };

    const juce::Rectangle<float> displayRect (16, 66, 820, 286);
    const juce::Rectangle<float> nowRect (848, 66, 256, 286);

    // brushed metal (Cobalt) or flat panel
    void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, float radius, int seed)
    {
        g.setColour (juce::Colours::black.withAlpha (0.35f * T.shadow));
        g.fillRoundedRectangle (r.translated (0, 3), radius);
        if (T.style == 1)
        {
            g.setGradientFill (juce::ColourGradient (T.panel.brighter (0.35f), r.getX(), r.getY(),
                                                     T.panel.darker (0.2f), r.getX(), r.getBottom(), false));
            g.fillRoundedRectangle (r, radius);
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path clip; clip.addRoundedRectangle (r, radius);
            g.reduceClipRegion (clip);
            juce::Random rnd (seed);
            for (float y = r.getY(); y < r.getBottom(); y += 1.0f)
            {
                const float a = rnd.nextFloat() * 0.05f;
                g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (a));
                g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
            }
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + radius, r.getRight() - radius);
            g.setColour (juce::Colours::black.withAlpha (0.8f));
            g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
        }
        else
        {
            g.setColour (T.panel);
            g.fillRoundedRectangle (r, radius);
        }
    }

    // speaker-grille dot texture (Cobalt)
    void drawGrille (juce::Graphics& g, juce::Rectangle<float> r, float spacing = 6.0f)
    {
        for (float y = r.getY() + spacing * 0.5f; y < r.getBottom(); y += spacing)
            for (float x = r.getX() + spacing * 0.5f; x < r.getRight(); x += spacing)
            {
                g.setColour (juce::Colours::white.withAlpha (0.045f));
                g.fillEllipse (x - 1.5f, y - 1.0f, 3.0f, 3.0f);
                g.setColour (juce::Colours::black.withAlpha (0.75f));
                g.fillEllipse (x - 1.2f, y - 1.2f, 2.4f, 2.4f);
            }
    }

    // display colours that stay distinct in every skin (Cobalt's accent is amber)
    juce::Colour learnedColour() { return T.style == 1 ? T.label : T.orange; }
    juce::Colour quickColour()   { return T.style == 1 ? T.green : T.teal; }

    juce::Colour moduleColour (int m)
    {
        switch (m)
        {
            case 1: return T.orange;
            case 3: return T.teal;
            case 4: return T.purple;
            case 5: return T.red;
            default: return T.accent;
        }
    }
}

//==============================================================================
// Look & feel
Look::Look() { refresh(); }

void Look::refresh()
{
    setColour (juce::Slider::textBoxTextColourId, T.value);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, T.accent.withAlpha (0.4f));
    setColour (juce::Label::textColourId, T.label);
    setColour (juce::TextEditor::textColourId, T.text);
    setColour (juce::TextEditor::backgroundColourId, T.inset);
    setColour (juce::TextEditor::highlightColourId, T.accent.withAlpha (0.4f));
    setColour (juce::CaretComponent::caretColourId, T.accent);
    setColour (juce::ComboBox::textColourId, T.text);
    setColour (juce::PopupMenu::backgroundColourId, T.panel);
    setColour (juce::PopupMenu::textColourId, T.text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, T.accent.withAlpha (0.35f));
    setColour (juce::PopupMenu::highlightedTextColourId, T.text);
    setColour (juce::PopupMenu::headerTextColourId, T.label);
    setColour (juce::TooltipWindow::backgroundColourId, T.panel);
    setColour (juce::TooltipWindow::textColourId, T.text);
    setColour (juce::TooltipWindow::outlineColourId, T.line);
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                             float start, float end, juce::Slider& s)
{
    auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
    const float size = std::min (b.getWidth(), b.getHeight());
    b = b.withSizeKeepingCentre (size, size);
    const auto c = b.getCentre();
    const float r = size * 0.5f;
    const bool big = (bool) s.getProperties()["big"];
    const bool bipolar = s.getMinimum() < 0 && s.getMaximum() > 0;
    const float zeroAng = bipolar ? start + (end - start) * (float) s.valueToProportionOfLength (0.0) : start;
    const float ang = start + pos * (end - start);
    const float alpha = s.isEnabled() ? 1.0f : 0.4f;

    auto arc = [&] (float radius, float a0, float a1, juce::Colour col, float thick)
    {
        juce::Path p;
        p.addCentredArc (c.x, c.y, radius, radius, 0, a0, a1, true);
        g.setColour (col);
        g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };

    if (T.knobStyle == 3)
    {
        const float thick = std::max (2.5f, r * 0.12f);
        if (big)
        {
            // big black knob with a glowing cyan ring + dot
            const juce::Colour glow = T.highlight;
            arc (r - thick * 0.5f, start, end, juce::Colours::black.withAlpha (0.6f), thick);
            arc (r - thick * 0.5f, std::min (zeroAng, ang), std::max (zeroAng, ang), glow.withAlpha (0.25f * alpha), thick * 2.2f);
            arc (r - thick * 0.5f, std::min (zeroAng, ang), std::max (zeroAng, ang), glow.withAlpha (alpha), thick);
            auto kb = b.reduced (thick * 1.8f);
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.fillEllipse (kb.translated (0, 2));
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3d42), kb.getCentreX(), kb.getY(),
                                                     juce::Colour (0xff050506), kb.getCentreX(), kb.getBottom(), false));
            g.fillEllipse (kb);
            g.setColour (juce::Colour (0xff1c1e21));
            g.fillEllipse (kb.reduced (kb.getWidth() * 0.12f));
            const float dr = kb.getWidth() * 0.32f;
            const juce::Point<float> d (c.x + dr * std::sin (ang), c.y - dr * std::cos (ang));
            g.setColour (glow.withAlpha (0.3f * alpha));
            g.fillEllipse (d.x - 6, d.y - 6, 12, 12);
            g.setColour (glow.withAlpha (alpha));
            g.fillEllipse (d.x - 3, d.y - 3, 6, 6);
        }
        else
        {
            // small chrome knob with an orange value arc
            arc (r - thick * 0.5f, start, end, juce::Colours::black.withAlpha (0.55f), thick);
            arc (r - thick * 0.5f, std::min (zeroAng, ang), std::max (zeroAng, ang), T.accent.withAlpha (alpha), thick);
            auto kb = b.reduced (thick * 1.9f);
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillEllipse (kb.translated (0, 1.5f));
            g.setGradientFill (juce::ColourGradient (T.knobTop, kb.getX(), kb.getY(), T.knobBottom, kb.getRight(), kb.getBottom(), false));
            g.fillEllipse (kb);
            g.setGradientFill (juce::ColourGradient (T.knobBottom, kb.getX(), kb.getY(), T.knobTop, kb.getRight(), kb.getBottom(), false));
            g.fillEllipse (kb.reduced (kb.getWidth() * 0.1f));
            const float pr = kb.getWidth() * 0.4f;
            g.setColour (T.knobPointer);
            g.drawLine (c.x + pr * 0.25f * std::sin (ang), c.y - pr * 0.25f * std::cos (ang),
                        c.x + pr * std::sin (ang), c.y - pr * std::cos (ang), 2.2f);
        }
        return;
    }

    const auto col = s.findColour (juce::Slider::rotarySliderFillColourId);
    const float thick = std::max (2.5f, r * (big ? 0.11f : 0.13f));
    arc (r - thick * 0.5f, start, end, T.track, thick);
    arc (r - thick * 0.5f, std::min (zeroAng, ang), std::max (zeroAng, ang), col.withAlpha (alpha), thick);
    auto kb = b.reduced (thick * 1.7f);
    g.setColour (juce::Colours::black.withAlpha (0.35f * T.shadow));
    g.fillEllipse (kb.translated (0, 1.5f));
    g.setGradientFill (juce::ColourGradient (T.knobTop, c.x, kb.getY(), T.knobBottom, c.x, kb.getBottom(), false));
    g.fillEllipse (kb);
    if (T.knobStyle == 1)
    {
        // tape-machine knob: knurled edge
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        for (int i = 0; i < 24; ++i)
        {
            const float a = i * juce::MathConstants<float>::twoPi / 24.0f;
            const float r1 = kb.getWidth() * 0.5f, r0 = r1 * 0.86f;
            g.drawLine (c.x + r0 * std::sin (a), c.y - r0 * std::cos (a), c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), 1.0f);
        }
        g.setColour (T.knobFace);
        g.fillEllipse (kb.reduced (kb.getWidth() * 0.14f));
    }
    const float pr = kb.getWidth() * 0.42f;
    g.setColour (T.knobPointer.withAlpha (alpha));
    g.drawLine (c.x + pr * 0.3f * std::sin (ang), c.y - pr * 0.3f * std::cos (ang),
                c.x + pr * std::sin (ang), c.y - pr * std::cos (ang), std::max (2.0f, thick * 0.6f));
}

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const auto col = b.findColour (juce::TextButton::buttonOnColourId);
    if (on) g.setColour (over ? col.brighter (0.1f) : col);
    else    g.setColour (down ? T.hover : over ? T.inset2.brighter (0.06f) : T.inset2);
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    if (T.style == 1 && ! on)
    {
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
    }
}

void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool on = b.getToggleState();
    juce::String text = b.getButtonText();
    if ((bool) b.getProperties()["onoff"]) text = on ? "ON" : "OFF";
    g.setColour (on ? ith::onColour (b.findColour (juce::TextButton::buttonOnColourId)) : T.text);
    g.setFont (font (std::min (12.0f, b.getHeight() * 0.48f), true));
    g.drawText (text, b.getLocalBounds(), juce::Justification::centred);
}

void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (box.isMouseOver() ? T.hover : T.inset2);
    g.fillRoundedRectangle (r, 5.0f);
    if (T.style == 1) { g.setColour (juce::Colours::black.withAlpha (0.7f)); g.drawRoundedRectangle (r, 5.0f, 1.0f); }
    juce::Path arrow;
    const float ax = (float) w - 13.0f, ay = h * 0.5f;
    arrow.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
    g.setColour (T.accent);
    g.fillPath (arrow);
}

juce::Font Look::getComboBoxFont (juce::ComboBox&) { return font (12.5f, true); }
juce::Font Look::getPopupMenuFont() { return font (14.0f); }

void Look::positionComboBoxText (juce::ComboBox& box, juce::Label& l)
{
    l.setBounds (6, 0, box.getWidth() - 22, box.getHeight());
    l.setFont (getComboBoxFont (box));
    l.setJustificationType (juce::Justification::centredLeft);
}

juce::Label* Look::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setColour (juce::Label::textColourId, T.value);
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setFont (font (12.0f, true));
    return l;
}

//==============================================================================
// Note display
static constexpr double kDbRange = 12.0;

juce::Rectangle<float> NoteDisplay::plot() const
{
    auto r = getLocalBounds().toFloat().reduced (10.0f, 8.0f);
    r.removeFromTop (18.0f);
    r.removeFromLeft (30.0f);
    r.removeFromBottom (44.0f + 26.0f);
    return r;
}
juce::Rectangle<float> NoteDisplay::lanes() const
{
    auto p = plot();
    return { p.getX(), p.getBottom() + 3.0f, p.getWidth(), 22.0f };
}
juce::Rectangle<float> NoteDisplay::keys() const
{
    auto p = plot();
    return { p.getX(), p.getBottom() + 28.0f, p.getWidth(), 40.0f };
}
float NoteDisplay::colW() const { return plot().getWidth() / bxl::kNumNotes; }
float NoteDisplay::colX (int i) const { return plot().getX() + (i + 0.5f) * colW(); }
int NoteDisplay::noteAt (float x) const { return juce::jlimit (0, bxl::kNumNotes - 1, (int) std::floor ((x - plot().getX()) / colW())); }
float NoteDisplay::yForDb (double db) const
{
    auto a = plot();
    return a.getCentreY() - (float) (juce::jlimit (-kDbRange, kDbRange, db) / kDbRange) * a.getHeight() * 0.5f;
}
double NoteDisplay::dbForY (float y) const
{
    auto a = plot();
    return (double) ((a.getCentreY() - y) / (a.getHeight() * 0.5f)) * kDbRange;
}

void NoteDisplay::drawBackground (juce::Graphics& g, float)
{
    auto all = getLocalBounds().toFloat();
    g.setColour (T.inset);
    g.fillRoundedRectangle (all, 8.0f);
    if (T.style == 1)
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip; clip.addRoundedRectangle (all, 8.0f);
        g.reduceClipRegion (clip);
        drawGrille (g, all);
        g.setColour (T.inset.withAlpha (0.55f));
        g.fillRect (plot().expanded (2));
    }
    g.setColour (T.style == 1 ? juce::Colours::black : T.line);
    g.drawRoundedRectangle (all.reduced (0.5f), 8.0f, 1.0f);

    const auto a = plot();
    // dB grid
    g.setFont (font (10.5f));
    for (int db = -12; db <= 12; db += 3)
    {
        const float y = yForDb (db);
        g.setColour (db == 0 ? T.track : T.beat.withAlpha (db % 6 == 0 ? 0.8f : 0.35f));
        g.drawHorizontalLine ((int) y, a.getX(), a.getRight());
        if (db % 6 == 0)
        {
            g.setColour (T.label.withAlpha (0.8f));
            g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (a.getX() - 30, y - 7, 26, 14), juce::Justification::centredRight);
        }
    }
    // octave lines at every C
    for (int i = 0; i < bxl::kNumNotes; ++i)
        if ((i + bxl::kLowNote) % 12 == 0)
        {
            const float x = a.getX() + i * colW();
            g.setColour (T.beat.withAlpha (0.7f));
            g.drawVerticalLine ((int) x, a.getY(), keys().getBottom());
        }

    // lane labels
    auto ln = lanes();
    g.setFont (font (9.5f, true));
    g.setColour (T.teal);
    g.drawText ("SUB", juce::Rectangle<float> (ln.getX() - 32, ln.getY(), 30, 11), juce::Justification::centredRight);
    g.setColour (T.purple);
    g.drawText ("HARM", juce::Rectangle<float> (ln.getX() - 32, ln.getY() + 11, 30, 11), juce::Justification::centredRight);

    // keyboard
    auto k = keys();
    for (int i = 0; i < bxl::kNumNotes; ++i)
    {
        const int pc = (i + bxl::kLowNote) % 12;
        const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        auto kr = juce::Rectangle<float> (k.getX() + i * colW() + 0.5f, k.getY(), colW() - 1.0f, k.getHeight());
        g.setColour (black ? juce::Colour (0xff15171b) : juce::Colour (0xffe9ecf0));
        g.fillRoundedRectangle (black ? kr.withTrimmedBottom (12) : kr, 2.0f);
        if (pc == 0)
        {
            g.setColour (juce::Colour (0xff444a55));
            g.setFont (font (9.5f, true));
            g.drawText (noteNameMidi (i + bxl::kLowNote), kr.withTrimmedTop (kr.getHeight() - 14).expanded (6, 0), juce::Justification::centred);
        }
    }
}

void NoteDisplay::paint (juce::Graphics& g)
{
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (bgVersion != T.version || std::abs (bgScale - scale) > 0.01f || ! bg.isValid())
    {
        bg = juce::Image (juce::Image::ARGB, std::max (1, juce::roundToInt (getWidth() * scale)), std::max (1, juce::roundToInt (getHeight() * scale)), true);
        juce::Graphics bgG (bg);
        bgG.addTransform (juce::AffineTransform::scale (scale));
        drawBackground (bgG, scale);
        bgVersion = T.version; bgScale = scale;
    }
    g.drawImage (bg, getLocalBounds().toFloat());

    const auto a = plot();
    const float cw = colW();
    const bool qOn = proc.pf ("qOn") > 0.5f;
    const bool learnedMode = (int) proc.pf ("lvMode") == 1;
    const bool lvOn = proc.pf ("lvOn") > 0.5f;

    // legend
    {
        g.setFont (font (10.5f, true));
        float x = a.getX();
        auto item = [&] (const juce::String& t, juce::Colour c)
        {
            g.setColour (c); g.fillRoundedRectangle (x, 11, 10, 8, 2);
            g.setColour (T.label); g.drawText (t, juce::Rectangle<float> (x + 14, 7, 90, 16), juce::Justification::centredLeft);
            x += 14 + juce::GlyphArrangement::getStringWidth (font (10.5f, true), t) + 16;
        };
        item ("LIVE", T.accent);
        item ("LEARNED", learnedColour());
        item ("DRAWN TARGET", T.highlight);
        if (qOn) item ("QUICK", quickColour());
        g.setFont (font (10.5f));
        g.setColour (T.label.withAlpha (0.8f));
        g.drawText ("draw: drag  |  erase: right-drag  |  clear: double-click",
                    juce::Rectangle<float> (a.getRight() - 340, 7, 340, 16), juce::Justification::centredRight);
    }

    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (a.expanded (2, 4).toNearestInt());

    // learned corrections
    if (proc.hasLearned.load())
    {
        for (int i = 0; i < bxl::kNumNotes; ++i)
        {
            const float v = proc.learned[(size_t) i].load();
            const bool measured = proc.learnedHits[(size_t) i].load() > 0;
            const float y0 = yForDb (0), y1 = yForDb (v);
            g.setColour (learnedColour().withAlpha ((measured ? 0.55f : 0.22f) * (learnedMode && lvOn ? 1.0f : 0.45f)));
            g.fillRect (juce::Rectangle<float> (colX (i) - cw * 0.36f, std::min (y0, y1), cw * 0.72f, std::max (1.5f, std::abs (y1 - y0))));
        }
    }

    // live (what Level actually applied, fades out over a few seconds)
    for (int i = 0; i < bxl::kNumNotes; ++i)
    {
        const float age = proc.liveNoteAge[(size_t) i].load();
        if (age > 4.0f) continue;
        const float v = proc.liveNoteDb[(size_t) i].load();
        const float fade = 1.0f - age / 4.0f;
        const float y0 = yForDb (0), y1 = yForDb (v);
        g.setColour (T.accent.withAlpha (0.85f * fade));
        g.fillRect (juce::Rectangle<float> (colX (i) - cw * 0.14f, std::min (y0, y1), cw * 0.28f, std::max (2.0f, std::abs (y1 - y0))));
    }

    // Quick curve
    if (qOn)
    {
        const auto cp = proc.getCurveParams();
        juce::Path p;
        for (int px = 0; px <= (int) a.getWidth(); px += 2)
        {
            const double midi = bxl::kLowNote - 0.5 + (px / a.getWidth()) * bxl::kNumNotes;
            const float y = yForDb (bxl::correctionDb (bxl::midiToHz (midi), cp));
            if (px == 0) p.startNewSubPath (a.getX() + px, y); else p.lineTo (a.getX() + px, y);
        }
        g.setColour (quickColour().withAlpha (0.9f));
        g.strokePath (p, juce::PathStrokeType (1.6f));
    }

    // Draw curve (target offsets)
    {
        juce::Path p;
        for (int i = 0; i < bxl::kNumNotes; ++i)
        {
            const float y = yForDb (proc.drawn[(size_t) i].load());
            if (i == 0) p.startNewSubPath (colX (i), y); else p.lineTo (colX (i), y);
        }
        g.setColour (T.highlight.withAlpha (0.25f));
        g.strokePath (p, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (T.highlight);
        g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        for (int i = 0; i < bxl::kNumNotes; ++i)
        {
            const float v = proc.drawn[(size_t) i].load();
            if (std::abs (v) < 0.05f && i != hoverNote) continue;
            const float y = yForDb (v);
            const float rr = i == hoverNote ? 5.0f : 3.5f;
            g.setColour (T.highlight);
            g.fillEllipse (colX (i) - rr, y - rr, rr * 2, rr * 2);
            g.setColour (T.inset);
            g.drawEllipse (colX (i) - rr, y - rr, rr * 2, rr * 2, 1.0f);
        }
    }

    // current note
    const float pitch = proc.uiPitch.load();
    int curIdx = -1;
    if (pitch > 0)
    {
        const double midi = bxl::hzToMidi (pitch);
        curIdx = (int) std::lround (midi) - bxl::kLowNote;
        const float x = a.getX() + (float) ((midi - bxl::kLowNote + 0.5) * cw);
        g.setColour (T.text.withAlpha (0.08f));
        g.fillRect (juce::Rectangle<float> (x - cw * 0.5f, a.getY(), cw, a.getHeight()));
        const float y = yForDb (proc.uiBellDb.load());
        g.setColour (T.text);
        g.fillEllipse (x - 5, y - 5, 10, 10);
        g.setColour (T.accent);
        g.drawEllipse (x - 7, y - 7, 14, 14, 2.0f);
    }

    // hover readout
    if (hoverNote >= 0)
    {
        juce::String s = noteNameMidi (hoverNote + bxl::kLowNote) + "   target " + dbText (proc.drawn[(size_t) hoverNote].load());
        if (proc.hasLearned.load()) s << "   learned " << dbText (proc.learned[(size_t) hoverNote].load());
        g.setFont (font (11.5f, true));
        auto box = juce::Rectangle<float> (a.getX() + 6, a.getY() + 4, juce::GlyphArrangement::getStringWidth (font (11.5f, true), s) + 16, 20);
        g.setColour (T.panel.withAlpha (0.9f));
        g.fillRoundedRectangle (box, 4);
        g.setColour (T.text);
        g.drawText (s, box, juce::Justification::centred);
    }

    // lanes: where Sub and Harmonics play
    g.restoreState();
    g.saveState();
    {
        auto ln = lanes();
        const bool subOn = proc.pf ("subOn") > 0.5f, hOn = proc.pf ("hOn") > 0.5f;
        const double div = (int) proc.pf ("subOct") == 0 ? 2.0 : 4.0;
        for (int i = 0; i < bxl::kNumNotes; ++i)
        {
            const double f0 = bxl::midiToHz (i + bxl::kLowNote);
            const float x = ln.getX() + i * cw + 1;
            const double sw = bxl::subWeight (f0, proc.pf ("subAbove"), proc.pf ("subRange"), f0 / div, proc.pf ("subLowest"));
            const double hw = bxl::harmWeight (f0, proc.pf ("hLowFocus") * 0.01) * proc.pf ("hAmount") * 0.01;
            g.setColour (T.teal.withAlpha ((float) (0.08 + 0.85 * sw) * (subOn ? 1.0f : 0.3f)));
            g.fillRect (x, ln.getY(), cw - 2, 9.0f);
            g.setColour (T.purple.withAlpha ((float) (0.08 + 0.85 * hw) * (hOn ? 1.0f : 0.3f)));
            g.fillRect (x, ln.getY() + 11, cw - 2, 9.0f);
        }
    }

    // lit key
    if (curIdx >= 0 && curIdx < bxl::kNumNotes)
    {
        auto k = keys();
        const int pc = (curIdx + bxl::kLowNote) % 12;
        const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        auto kr = juce::Rectangle<float> (k.getX() + curIdx * cw + 0.5f, k.getY(), cw - 1.0f, k.getHeight());
        if (black) kr = kr.withTrimmedBottom (12);
        g.setColour (T.accent);
        g.fillRoundedRectangle (kr, 2.0f);
    }
}

void NoteDisplay::paintAt (juce::Point<float> p, bool erase)
{
    const int n = noteAt (p.x);
    float db = erase ? 0.0f : (float) juce::jlimit (-kDbRange, kDbRange, dbForY (p.y));
    db = std::round (db * 2.0f) * 0.5f;
    if (lastPaintNote >= 0 && lastPaintNote != n)
    {
        // fill the notes skipped by a fast drag
        const int step = n > lastPaintNote ? 1 : -1;
        for (int i = lastPaintNote + step; i != n; i += step)
        {
            const float t = (float) (i - lastPaintNote) / (float) (n - lastPaintNote);
            proc.drawn[(size_t) i] = erase ? 0.0f : std::round ((lastPaintDb + t * (db - lastPaintDb)) * 2.0f) * 0.5f;
        }
    }
    proc.drawn[(size_t) n] = db;
    lastPaintNote = n; lastPaintDb = db;
    hoverNote = n;
    repaint();
}

void NoteDisplay::mouseDown (const juce::MouseEvent& e)
{
    if (! plot().expanded (0, 6).contains (e.position)) return;
    lastPaintNote = -1;
    paintAt (e.position, e.mods.isPopupMenu());
}
void NoteDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (lastPaintNote < 0) return;
    paintAt ({ e.position.x, juce::jlimit (plot().getY(), plot().getBottom(), e.position.y) }, e.mods.isPopupMenu());
}
void NoteDisplay::mouseUp (const juce::MouseEvent&) { lastPaintNote = -1; }
void NoteDisplay::mouseMove (const juce::MouseEvent& e)
{
    const int h = plot().expanded (0, 6).contains (e.position) ? noteAt (e.position.x) : -1;
    if (h != hoverNote) { hoverNote = h; repaint(); }
}
void NoteDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (plot().contains (e.position)) { proc.clearDrawn(); repaint(); }
}

//==============================================================================
// Theme panel
namespace
{
    constexpr float tpW = 344, tpH = 332;
    juce::Rectangle<float> skinPill (int i) { const float pw = (tpW - 32 - 12) / 3.0f; return { 16 + i * (pw + 6), 36, pw, 26 }; }
    constexpr float brY = 100, tsY = 254, slX = 22, slW = tpW - 44;
    juce::Point<float> accentDot (int i) { return { 28.0f + i * 34.0f, 148.0f }; }
    juce::Point<float> tintDot (int i)   { return { 26.0f + i * 32.0f, 202.0f }; }
    const juce::Rectangle<float> resetR (16, tpH - 42, 100, 26), doneR (tpW - 116, tpH - 42, 100, 26);

    void pillDraw (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& t, bool on)
    {
        g.setColour (on ? T.accent : T.inset2);
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (on ? ith::onColour (T.accent) : T.text);
        g.setFont (font (11.5f, true));
        g.drawText (t, r, juce::Justification::centred);
    }

    void sliderDraw (juce::Graphics& g, float y, float v)
    {
        g.setColour (T.track);
        g.fillRoundedRectangle (slX, y - 2, slW, 4, 2);
        g.setColour (T.accent);
        g.fillRoundedRectangle (slX, y - 2, std::max (4.0f, v * slW), 4, 2);
        const float hx = slX + v * slW;
        g.fillEllipse (hx - 7, y - 7, 14, 14);
        g.setColour (T.text);
        g.drawEllipse (hx - 6.25f, y - 6.25f, 12.5f, 12.5f, 1.5f);
    }
}

void ThemePanel::paint (juce::Graphics& g)
{
    auto& st = ith::state();
    auto& a = st.cur();
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (r.reduced (2).translated (2, 4), 10);
    drawPanel (g, r.reduced (2), 10, 77);
    g.setColour (T.line);
    g.drawRoundedRectangle (r.reduced (2.5f), 10, 1.0f);
    g.setFont (font (14.0f, true)); g.setColour (T.title);
    g.drawText ("THEME", juce::Rectangle<float> (16, 10, 200, 18), juce::Justification::centredLeft);

    auto label = [&] (float y, const juce::String& l, const juce::String& rt)
    {
        g.setFont (font (11.0f, true)); g.setColour (T.label);
        g.drawText (l, juce::Rectangle<float> (16, y, tpW - 32, 14), juce::Justification::centredLeft);
        g.setFont (font (11.0f));
        g.drawText (rt, juce::Rectangle<float> (16, y, tpW - 32, 14), juce::Justification::centredRight);
    };

    for (int i = 0; i < ith::numSkins; ++i) pillDraw (g, skinPill (i), juce::String (ith::skins[i].name).toUpperCase(), st.skin == i);

    label (74, "BRIGHTNESS", "light <-> dark");
    sliderDraw (g, brY, a.bright);

    label (118, "ACCENT COLOUR", "last dot = any colour");
    for (int i = 0; i <= ith::numAccents; ++i)
    {
        const auto c = accentDot (i); const float rr = 11;
        const bool custom = i == ith::numAccents;
        bool sel = custom;
        if (custom) { for (int k = 0; k < ith::numAccents; ++k) if (a.accent == juce::Colour (ith::accents[k])) sel = false; }
        else sel = a.accent == juce::Colour (ith::accents[i]);
        if (custom)
        {
            juce::ColourGradient rainbow (juce::Colours::red, c.x - rr, c.y, juce::Colours::blue, c.x + rr, c.y, false);
            rainbow.addColour (0.33, juce::Colours::yellow); rainbow.addColour (0.66, juce::Colours::lime);
            g.setGradientFill (rainbow);
            g.fillEllipse (c.x - rr, c.y - rr, 2 * rr, 2 * rr);
            g.setColour (a.accent);
            g.fillEllipse (c.x - rr * 0.55f, c.y - rr * 0.55f, rr * 1.1f, rr * 1.1f);
        }
        else
        {
            g.setColour (juce::Colour (ith::accents[i]));
            g.fillEllipse (c.x - rr, c.y - rr, 2 * rr, 2 * rr);
        }
        if (sel) { g.setColour (T.text); g.drawEllipse (c.x - rr - 3, c.y - rr - 3, 2 * rr + 6, 2 * rr + 6, 2.0f); }
    }

    label (172, "BACKGROUND TINT", "");
    for (int i = 0; i < ith::numTints; ++i)
    {
        const auto c = tintDot (i); const float rr = 11;
        const auto& t = ith::tints[i];
        g.setColour (ith::hsl (t.hue, std::min (100.0f, t.sat * 1.8f), t.sat > 60 ? 48.0f : 62.0f));
        g.fillEllipse (c.x - rr, c.y - rr, 2 * rr, 2 * rr);
        if (a.tint == i) { g.setColour (T.text); g.drawEllipse (c.x - rr - 3, c.y - rr - 3, 2 * rr + 6, 2 * rr + 6, 2.0f); }
    }

    label (228, "TINT STRENGTH", juce::String (juce::roundToInt (a.tintStrength * 100)) + "%");
    sliderDraw (g, tsY, a.tintStrength);

    pillDraw (g, resetR, "RESET", false);
    pillDraw (g, doneR, "DONE", true);
}

void ThemePanel::hit (juce::Point<float> p, bool drag)
{
    auto& st = ith::state();
    auto& a = st.cur();
    auto changed = [&] { ith::rebuild(); ith::save(); if (auto* top = getTopLevelComponent()) top->repaint(); };

    if (drag)
    {
        const float v = juce::jlimit (0.0f, 1.0f, (p.x - slX) / slW);
        if (dragging == 1) a.bright = v;
        if (dragging == 2) a.tintStrength = v;
        ith::rebuild();
        if (auto* top = getTopLevelComponent()) top->repaint();
        return;
    }

    for (int i = 0; i < ith::numSkins; ++i) if (skinPill (i).contains (p)) { st.skin = i; changed(); return; }
    if (std::abs (p.y - brY) < 10 && p.x > slX - 8 && p.x < slX + slW + 8) { dragging = 1; hit (p, true); return; }
    if (std::abs (p.y - tsY) < 10 && p.x > slX - 8 && p.x < slX + slW + 8) { dragging = 2; hit (p, true); return; }
    for (int i = 0; i <= ith::numAccents; ++i)
    {
        if (accentDot (i).getDistanceFrom (p) > 12) continue;
        if (i < ith::numAccents) { a.accent = juce::Colour (ith::accents[i]); changed(); return; }

        struct Picker : public juce::ColourSelector, private juce::ChangeListener
        {
            std::function<void (juce::Colour)> onPick;
            Picker() : juce::ColourSelector (juce::ColourSelector::showColourspace | juce::ColourSelector::showSliders)
            { setSize (300, 280); addChangeListener (this); }
            void changeListenerCallback (juce::ChangeBroadcaster*) override { if (onPick) onPick (getCurrentColour()); }
        };
        auto pk = std::make_unique<Picker>();
        pk->setCurrentColour (a.accent, juce::dontSendNotification);
        pk->setColour (juce::ColourSelector::backgroundColourId, T.panel);
        juce::Component::SafePointer<ThemePanel> safe (this);
        pk->onPick = [safe] (juce::Colour c)
        {
            if (safe == nullptr) return;
            ith::state().cur().accent = c.withAlpha (1.0f);
            ith::rebuild(); ith::save();
            if (auto* top = safe->getTopLevelComponent()) top->repaint();
        };
        const auto dot = accentDot (i);
        juce::CallOutBox::launchAsynchronously (std::move (pk), localAreaToGlobal (juce::Rectangle<float> (dot.x - 11, dot.y - 11, 22, 22)).toNearestInt(), nullptr);
        return;
    }
    for (int i = 0; i < ith::numTints; ++i) if (tintDot (i).getDistanceFrom (p) <= 12) { a.tint = i; changed(); return; }
    if (resetR.contains (p)) { a = ith::State::defaults (st.skin); changed(); return; }
    if (doneR.contains (p)) { if (onClose) onClose(); return; }
}

void ThemePanel::mouseDown (const juce::MouseEvent& e) { dragging = 0; hit (e.position, false); }
void ThemePanel::mouseDrag (const juce::MouseEvent& e) { if (dragging != 0) hit (e.position, true); }
void ThemePanel::mouseUp (const juce::MouseEvent&) { if (dragging != 0) { dragging = 0; ith::save(); } }

//==============================================================================
// Editor
BassFixXLEditor::BassFixXLEditor (BassFixXLProcessor& p)
    : AudioProcessorEditor (p), proc (p), display (p)
{
    ith::ensureLoaded();
    look.refresh();
    setLookAndFeel (&look);
    addAndMakeVisible (content);
    content.addAndMakeVisible (display);

    // ---- header buttons
    for (auto* b : { &learnBtn, &clearBtn, &saveBtn, &loadBtn, &sizeBtn, &themeBtn })
        content.addAndMakeVisible (*b);
    learnBtn.setTooltip ("Play the whole song (or loop the bass part) while LEARN is on, then press it again.\n"
                         "BassFix XL measures every note and switches Level to Learned.");
    learnBtn.onClick = [this]
    {
        const bool start = ! proc.learning.load();
        proc.learning = start;
    };
    clearBtn.setTooltip ("Clear the learned notes or the drawn curve");
    clearBtn.onClick = [this] { showClearMenu(); };
    saveBtn.setTooltip ("Save a preset file (Save As)");
    saveBtn.onClick = [this] { savePreset(); };
    loadBtn.setTooltip ("Load a preset file");
    loadBtn.onClick = [this] { loadPreset(); };
    sizeBtn.onClick = [this] { showSizeMenu(); };
    themeBtn.setClickingTogglesState (false);
    themeBtn.onClick = [this]
    {
        themePanel.setVisible (! themePanel.isVisible());
        themeBtn.setToggleState (themePanel.isVisible(), juce::dontSendNotification);
    };

    // ---- QUICK
    addKnob ("boomNote",  "BOOM BELOW", 1, T.orange);
    addKnob ("boomDepth", "BOOM CUT",   1, T.orange);
    addKnob ("bodyNote",  "BODY ABOVE", 1, T.teal);
    addKnob ("bodyDepth", "BODY BOOST", 1, T.teal);
    addKnob ("range",     "RANGE",      1, T.accent);
    // ---- LEVEL
    addCombo ("lvMode", 2);
    addKnob ("lvAmount",   "AMOUNT",    2, T.accent, true);
    addKnob ("lvMaxBoost", "MAX BOOST", 2, T.teal);
    addKnob ("lvMaxCut",   "MAX CUT",   2, T.orange);
    addKnob ("speed",      "SPEED",     2, T.accent);
    addKnob ("lvGate",     "GATE",      2, T.accent);
    addKnob ("focus",      "FOCUS",     2, T.accent);
    // ---- SUB
    addCombo ("subOct", 3);
    addCombo ("subWave", 3);
    addKnob ("subLevel",  "LEVEL",  3, T.teal, true);
    addKnob ("subAbove",  "ABOVE",  3, T.teal);
    addKnob ("subRange",  "FADE",   3, T.teal);
    addKnob ("subLowest", "LOWEST", 3, T.teal);
    // ---- HARMONICS
    addKnob ("hAmount",   "AMOUNT",    4, T.purple, true);
    addKnob ("hTone",     "WARM / BRIGHT", 4, T.purple);
    addKnob ("hLowFocus", "LOW FOCUS", 4, T.purple);
    // ---- GRIT
    addKnob ("gDrive",  "DRIVE",  5, T.red, true);
    addKnob ("gWarmth", "WARMTH", 5, T.red);
    addKnob ("gMix",    "MIX",    5, T.red);
    addCombo ("osLive", 5);
    addCombo ("osRender", 5);
    // ---- OUTPUT
    addKnob ("mix", "MIX",    6, T.accent);
    addKnob ("out", "OUTPUT", 6, T.accent);
    addKnob ("monoFreq", "MONO BELOW", 6, T.accent);
    addToggle ("monoOn", "MONO", 6, T.accent);
    addToggle ("autoGain", "AUTO GAIN", 6, T.accent);
    addToggle ("lookahead", "LOOKAHEAD", 6, T.accent);
    addToggle ("delta", "DELTA", 6, T.highlight);
    // ---- module on/off
    for (int m = 0; m < 5; ++m)
    {
        auto& t = addToggle (modOnIds[m], "", m + 1, T.accent);
        t.button.getProperties().set ("onoff", true);
        t.module = -(m + 1);   // marks the on/off pill of module m+1
    }
    // ---- pitch
    addCombo ("src", 0);
    addKnob ("bend", "BEND", 0, T.accent);

    // tooltips
    auto tip = [this] (const char* id, const char* text)
    {
        for (auto& k : knobs) if (k->att != nullptr && k->slider.getName() == id) k->slider.setTooltip (text);
        for (auto& c : combos) if (c->box.getName() == id) c->box.setTooltip (text);
        for (auto& t : toggles) if (t->button.getName() == id) t->button.setTooltip (text);
    };
    tip ("lvAmount", "How strongly each note is pulled toward its target");
    tip ("lvMaxBoost", "Most a weak note can be boosted");
    tip ("lvMaxCut", "Most a boomy note can be cut");
    tip ("speed", "How fast corrections move (boosts move half as fast as cuts, so nothing pumps)");
    tip ("lvGate", "Below this level nothing is boosted (tails, noise, silence)");
    tip ("focus", "Width of the correction bell. Higher = only the fundamental");
    tip ("lvMode", "Follow: evens out notes live.  Learned: uses what LEARN measured (steadier)");
    tip ("subAbove", "The sub layer fades in above this note");
    tip ("subRange", "Semitones it takes to reach the full sub level");
    tip ("subLowest", "The sub never plays below this frequency (no useless rumble)");
    tip ("hTone", "Warm: mostly 2nd/3rd harmonics.  Bright: more 4th/5th");
    tip ("hLowFocus", "Puts more harmonics on low notes (the hardest to hear on small speakers)");
    tip ("osLive", "Oversampling while you play");
    tip ("osRender", "Oversampling when REAPER renders");
    tip ("src", "Auto uses MIDI when the track sends notes, otherwise it listens to the audio");
    tip ("bend", "Pitch-bend range of your synth, in semitones");
    tip ("monoFreq", "Everything below this frequency is made mono");
    tip ("autoGain", "Keeps the output as loud as the input, so you judge the tone and not the level");
    tip ("lookahead", "Delays the audio 50 ms so corrections land right on the note (REAPER compensates)");
    tip ("delta", "Listen only to what BassFix XL changes");

    content.addChildComponent (themePanel);
    themePanel.onClose = [this] { themePanel.setVisible (false); themeBtn.setToggleState (false, juce::dontSendNotification); };

    refreshTheme();
    layout();

    // size: remembered per instance
    setResizable (true, true);
    setResizeLimits (W / 2, H / 2, W * 2, H * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) W / (double) H);
    const int w0 = proc.editorWidth.load() > 0 ? proc.editorWidth.load() : W;
    setSize (w0, juce::roundToInt (w0 * (double) H / W));
    sizeReady = true;
    resized();

    startTimerHz (30);
}

BassFixXLEditor::~BassFixXLEditor() { setLookAndFeel (nullptr); }

BassFixXLEditor::Knob& BassFixXLEditor::addKnob (const char* id, const juce::String& label, int module, juce::Colour col, bool big)
{
    auto k = std::make_unique<Knob>();
    k->module = module;
    k->slider.setName (id);
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 16);
    k->slider.setColour (juce::Slider::rotarySliderFillColourId, col);
    k->slider.getProperties().set ("big", big);
    k->slider.setPopupDisplayEnabled (false, false, nullptr);
    k->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k->slider);
    if (auto* p = proc.apvts.getParameter (id))
    {
        k->slider.textFromValueFunction = [p] (double v)
        {
            auto t = p->getText (p->convertTo0to1 ((float) v), 32);
            const auto lab = p->getLabel();
            return lab.isEmpty() ? t : t + " " + lab;
        };
        k->slider.valueFromTextFunction = [p] (const juce::String& s) { return (double) s.getFloatValue(); };
        k->slider.updateText();
        k->slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }
    k->label.setText (label, juce::dontSendNotification);
    k->label.setJustificationType (juce::Justification::centred);
    k->label.setFont (font (11.0f, true));
    k->label.setInterceptsMouseClicks (false, false);
    content.addAndMakeVisible (k->slider);
    content.addAndMakeVisible (k->label);
    knobs.push_back (std::move (k));
    return *knobs.back();
}

BassFixXLEditor::Combo& BassFixXLEditor::addCombo (const char* id, int module)
{
    auto c = std::make_unique<Combo>();
    c->module = module;
    c->box.setName (id);
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id)))
        c->box.addItemList (p->choices, 1);
    c->att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id, c->box);
    content.addAndMakeVisible (c->box);
    combos.push_back (std::move (c));
    return *combos.back();
}

BassFixXLEditor::Toggle& BassFixXLEditor::addToggle (const char* id, const juce::String& text, int module, juce::Colour col)
{
    auto t = std::make_unique<Toggle>();
    t->module = module;
    t->button.setName (id);
    t->button.setButtonText (text);
    t->button.setClickingTogglesState (true);
    t->button.setColour (juce::TextButton::buttonOnColourId, col);
    t->att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, t->button);
    content.addAndMakeVisible (t->button);
    toggles.push_back (std::move (t));
    return *toggles.back();
}

void BassFixXLEditor::placeKnob (Knob& k, float x, float y, float w, float knobSize)
{
    k.label.setBounds (juce::Rectangle<float> (x - 6, y, w + 12, 14).toNearestInt());
    k.slider.setBounds (juce::Rectangle<float> (x, y + 14, w, knobSize + 17).toNearestInt());
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, (int) w + 10, 16);
}

void BassFixXLEditor::layout()
{
    content.setBounds (0, 0, W, H);
    display.setBounds (displayRect.toNearestInt());
    themePanel.setBounds (760, 52, (int) tpW, (int) tpH);

    learnBtn.setBounds (586, 18, 108, 28);
    clearBtn.setBounds (700, 18, 70, 28);
    saveBtn.setBounds (776, 18, 62, 28);
    loadBtn.setBounds (844, 18, 62, 28);
    sizeBtn.setBounds (912, 18, 88, 28);
    themeBtn.setBounds (1006, 18, 88, 28);

    auto knob = [this] (const char* id) -> Knob& { for (auto& k : knobs) if (k->slider.getName() == id) return *k; return *knobs.front(); };
    auto combo = [this] (const char* id) -> Combo& { for (auto& c : combos) if (c->box.getName() == id) return *c; return *combos.front(); };
    auto toggle = [this] (const char* id) -> Toggle& { for (auto& t : toggles) if (t->button.getName() == id) return *t; return *toggles.front(); };

    const float cw = 78;
    auto colX = [&] (int m, int col) { return modRect (m).getX() + 7 + col * (cw + 3); };
    auto top = [&] (int m) { return modRect (m).getY() + 36; };

    // on/off pills in the title bars
    for (int m = 0; m < 5; ++m)
    {
        auto r = modRect (m);
        toggle (modOnIds[m]).button.setBounds (juce::Rectangle<float> (r.getRight() - 54, r.getY() + 7, 46, 20).toNearestInt());
    }

    // QUICK
    placeKnob (knob ("boomNote"),  colX (0, 0), top (0), cw);
    placeKnob (knob ("boomDepth"), colX (0, 1), top (0), cw);
    placeKnob (knob ("bodyNote"),  colX (0, 0), top (0) + 94, cw);
    placeKnob (knob ("bodyDepth"), colX (0, 1), top (0) + 94, cw);
    placeKnob (knob ("range"),     colX (0, 0) + (cw + 3) * 0.5f, top (0) + 188, cw);

    // LEVEL
    combo ("lvMode").box.setBounds (juce::Rectangle<float> (colX (1, 0), top (1), 2 * cw + 3, 24).toNearestInt());
    placeKnob (knob ("lvAmount"),   colX (1, 0), top (1) + 30, cw, 54);
    placeKnob (knob ("lvMaxBoost"), colX (1, 1), top (1) + 30, cw, 46);
    placeKnob (knob ("lvMaxCut"),   colX (1, 0), top (1) + 120, cw, 46);
    placeKnob (knob ("speed"),      colX (1, 1), top (1) + 120, cw, 46);
    placeKnob (knob ("lvGate"),     colX (1, 0), top (1) + 202, cw, 46);
    placeKnob (knob ("focus"),      colX (1, 1), top (1) + 202, cw, 46);

    // SUB
    combo ("subOct").box.setBounds (juce::Rectangle<float> (colX (2, 0), top (2), cw, 24).toNearestInt());
    combo ("subWave").box.setBounds (juce::Rectangle<float> (colX (2, 1), top (2), cw, 24).toNearestInt());
    placeKnob (knob ("subLevel"),  colX (2, 0) + (cw + 3) * 0.5f, top (2) + 30, cw, 62);
    placeKnob (knob ("subAbove"),  colX (2, 0), top (2) + 128, cw, 46);
    placeKnob (knob ("subRange"),  colX (2, 1), top (2) + 128, cw, 46);
    placeKnob (knob ("subLowest"), colX (2, 0) + (cw + 3) * 0.5f, top (2) + 210, cw, 46);

    // HARMONICS
    placeKnob (knob ("hAmount"),   colX (3, 0) + (cw + 3) * 0.5f, top (3) + 4, cw, 70);
    placeKnob (knob ("hTone"),     colX (3, 0), top (3) + 116, cw, 50);
    placeKnob (knob ("hLowFocus"), colX (3, 1), top (3) + 116, cw, 50);

    // GRIT
    placeKnob (knob ("gDrive"),  colX (4, 0) + (cw + 3) * 0.5f, top (4) + 4, cw, 62);
    placeKnob (knob ("gWarmth"), colX (4, 0), top (4) + 106, cw, 46);
    placeKnob (knob ("gMix"),    colX (4, 1), top (4) + 106, cw, 46);
    combo ("osLive").box.setBounds (juce::Rectangle<float> (colX (4, 0), top (4) + 222, cw, 24).toNearestInt());
    combo ("osRender").box.setBounds (juce::Rectangle<float> (colX (4, 1), top (4) + 222, cw, 24).toNearestInt());

    // OUTPUT
    placeKnob (knob ("mix"),      colX (5, 0), top (5), cw, 46);
    placeKnob (knob ("out"),      colX (5, 1), top (5), cw, 46);
    placeKnob (knob ("monoFreq"), colX (5, 0), top (5) + 86, cw, 46);
    toggle ("monoOn").button.setBounds (juce::Rectangle<float> (colX (5, 1) + 6, top (5) + 116, cw - 12, 24).toNearestInt());
    toggle ("autoGain").button.setBounds (juce::Rectangle<float> (colX (5, 0), top (5) + 182, 2 * cw + 3, 26).toNearestInt());
    toggle ("lookahead").button.setBounds (juce::Rectangle<float> (colX (5, 0), top (5) + 214, 2 * cw + 3, 26).toNearestInt());
    toggle ("delta").button.setBounds (juce::Rectangle<float> (colX (5, 0), top (5) + 246, 2 * cw + 3, 26).toNearestInt());

    // pitch (in the NOW panel)
    combo ("src").box.setBounds (juce::Rectangle<float> (nowRect.getX() + 14, nowRect.getBottom() - 38, 116, 24).toNearestInt());
    placeKnob (knob ("bend"), nowRect.getX() + 140, nowRect.getBottom() - 84, 60, 36);
}

void BassFixXLEditor::refreshTheme()
{
    themeVersion = T.version;
    look.refresh();
    for (auto& k : knobs)
    {
        k->label.setColour (juce::Label::textColourId, T.label);
        k->slider.setColour (juce::Slider::textBoxTextColourId, T.value);
    }
    for (auto& c : combos) c->box.setColour (juce::ComboBox::textColourId, T.text);
    // module colours follow the theme
    for (auto& k : knobs)
    {
        juce::Colour c = moduleColour (k->module);
        const auto id = k->slider.getName();
        if (id == "boomDepth" || id == "boomNote" || id == "lvMaxCut") c = T.orange;
        if (id == "bodyDepth" || id == "bodyNote" || id == "lvMaxBoost") c = T.teal;
        k->slider.setColour (juce::Slider::rotarySliderFillColourId, c);
    }
    for (auto& t : toggles)
        t->button.setColour (juce::TextButton::buttonOnColourId, t->button.getName() == "delta" ? T.highlight : T.accent);
    learnBtn.setColour (juce::TextButton::buttonOnColourId, T.red);
    themeBtn.setColour (juce::TextButton::buttonOnColourId, T.accent);
    staticVersion = -1;
    repaint();
    content.repaint();
}

void BassFixXLEditor::updateModuleAlpha()
{
    float a[7] = { 1, 1, 1, 1, 1, 1, 1 };
    for (int m = 0; m < 5; ++m) a[m + 1] = proc.pf (modOnIds[m]) > 0.5f ? 1.0f : 0.42f;
    for (auto& k : knobs)  { const float v = a[juce::jlimit (0, 6, k->module)]; k->slider.setAlpha (v); k->label.setAlpha (v); }
    for (auto& c : combos) c->box.setAlpha (a[juce::jlimit (0, 6, c->module)]);
    for (auto& t : toggles) if (t->module > 0) t->button.setAlpha (a[juce::jlimit (0, 6, t->module)]);
    // mono frequency only matters when MONO is on
    for (auto& k : knobs) if (k->slider.getName() == "monoFreq")
    {
        const float v = proc.pf ("monoOn") > 0.5f ? 1.0f : 0.42f;
        k->slider.setAlpha (v); k->label.setAlpha (v);
    }
}

void BassFixXLEditor::timerCallback()
{
    if (++themePoll >= 30) { themePoll = 0; if (! themePanel.isVisible()) ith::poll(); }
    if (themeVersion != T.version) refreshTheme();

    // learning: button state, and switch to Learned when it finishes with something
    const bool isLearning = proc.learning.load();
    learnBtn.setToggleState (isLearning, juce::dontSendNotification);
    learnBtn.setButtonText (isLearning ? "STOP LEARN" : "LEARN");
    if (wasLearning && ! isLearning)
    {
        juce::Component::SafePointer<BassFixXLEditor> safe (this);
        juce::Timer::callAfterDelay (120, [safe]
        {
            if (safe == nullptr || ! safe->proc.hasLearned.load()) return;
            if (auto* p = safe->proc.apvts.getParameter ("lvMode"))
            {
                p->beginChangeGesture(); p->setValueNotifyingHost (1.0f); p->endChangeGesture();
            }
        });
    }
    wasLearning = isLearning;

    // meters
    const float l = proc.uiOutL.exchange (0.0f), r = proc.uiOutR.exchange (0.0f);
    meterL = std::max (l, meterL * 0.86f);
    meterR = std::max (r, meterR * 0.86f);

    updateModuleAlpha();
    content.repaint();
}

void BassFixXLEditor::paint (juce::Graphics& g)
{
    g.fillAll (T.bg);
}

void BassFixXLEditor::resized()
{
    const float s = (float) getWidth() / (float) W;
    content.setTransform (juce::AffineTransform::scale (s));
    sizeBtn.setButtonText ("SIZE " + juce::String (juce::roundToInt (s * 100)) + "%");
    if (sizeReady)
    {
        proc.editorWidth = getWidth();
        proc.editorHeight = getHeight();
    }
}

void BassFixXLEditor::Content::mouseDown (const juce::MouseEvent&)
{
    // click anywhere outside closes the theme panel
    if (ed.themePanel.isVisible()) ed.themePanel.onClose();
}

void BassFixXLEditor::drawStatic (juce::Graphics& g)
{
    const juce::Rectangle<float> all (0, 0, (float) W, (float) H);
    if (T.style == 1)
    {
        juce::ColourGradient grad (T.bgTop, all.getCentreX(), all.getCentreY() * 0.8f, T.bg, 0, 0, true);
        g.setGradientFill (grad);
        g.fillRect (all);
    }
    else
    {
        g.setGradientFill (juce::ColourGradient (T.bgTop, 0, 0, T.bg, 0, (float) H, false));
        g.fillRect (all);
    }

    // header
    const juce::Rectangle<float> header (16, 10, 1088, 44);
    drawPanel (g, header, 8, 11);
    if (T.style == 1)
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (juce::Rectangle<float> (360, 14, 210, 36).toNearestInt());
        drawGrille (g, { 360, 14, 210, 36 }, 5.0f);
    }
    g.setFont (font (25.0f, true));
    g.setColour (T.text);
    g.drawText ("BASSFIX", juce::Rectangle<float> (30, 10, 140, 44), juce::Justification::centredLeft);
    g.setColour (T.highlight);
    const float bw = juce::GlyphArrangement::getStringWidth (font (25.0f, true), "BASSFIX");
    g.drawText ("XL", juce::Rectangle<float> (30 + bw + 6, 10, 60, 44), juce::Justification::centredLeft);
    g.setFont (font (11.5f, true));
    g.setColour (T.label);
    g.drawText ("PITCH-AWARE BASS FIXER", juce::Rectangle<float> (30 + bw + 48, 12, 220, 42), juce::Justification::centredLeft);

    // now panel
    drawPanel (g, nowRect, 8, 23);
    g.setFont (font (12.0f, true));
    g.setColour (T.title);
    g.drawText ("NOW PLAYING", juce::Rectangle<float> (nowRect.getX() + 14, nowRect.getY() + 8, 160, 16), juce::Justification::centredLeft);
    g.setFont (font (10.5f, true));
    g.setColour (T.label);
    g.drawText ("PITCH SOURCE", juce::Rectangle<float> (nowRect.getX() + 14, nowRect.getBottom() - 56, 116, 14), juce::Justification::centredLeft);
    g.drawText ("OUT", juce::Rectangle<float> (nowRect.getRight() - 46, nowRect.getY() + 8, 36, 14), juce::Justification::centred);

    // module panels
    for (int m = 0; m < 6; ++m)
    {
        auto r = modRect (m);
        drawPanel (g, r, 8, 100 + m);
        g.setFont (font (12.5f, true));
        g.setColour (T.title);
        g.drawText (modTitles[m], juce::Rectangle<float> (r.getX() + 12, r.getY() + 8, r.getWidth() - 70, 18), juce::Justification::centredLeft);
        g.setColour (T.style == 1 ? juce::Colours::black.withAlpha (0.6f) : T.line.withAlpha (0.6f));
        g.drawHorizontalLine ((int) r.getY() + 32, r.getX() + 10, r.getRight() - 10);
    }

    // small captions
    g.setFont (font (10.0f, true));
    g.setColour (T.label);
    auto g4 = modRect (4);
    g.drawText ("LIVE", juce::Rectangle<float> (g4.getX() + 7, g4.getY() + 36 + 206, 78, 14), juce::Justification::centred);
    g.drawText ("RENDER", juce::Rectangle<float> (g4.getX() + 88, g4.getY() + 36 + 206, 78, 14), juce::Justification::centred);
    g.setFont (font (10.0f));
    g.setColour (T.label.withAlpha (0.75f));
    auto h3 = modRect (3);
    g.drawFittedText ("Exact 2nd-5th harmonics of each note.\nHelps phones and laptops hear the bass.",
                      juce::Rectangle<float> (h3.getX() + 10, h3.getBottom() - 64, h3.getWidth() - 20, 56).toNearestInt(),
                      juce::Justification::centred, 3);
}

void BassFixXLEditor::drawNowPanel (juce::Graphics& g)
{
    const auto r = nowRect;
    const float pitch = proc.uiPitch.load();
    const int src = proc.uiSource.load();

    // big note
    g.setFont (font (46.0f, true));
    g.setColour (pitch > 0 ? T.value : T.label.withAlpha (0.5f));
    g.drawText (noteText (pitch), juce::Rectangle<float> (r.getX() + 14, r.getY() + 26, 140, 50), juce::Justification::centredLeft);
    g.setFont (font (12.0f, true));
    g.setColour (T.label);
    g.drawText (pitch > 0 ? juce::String (pitch, 1) + " Hz" : juce::String ("no note"),
                juce::Rectangle<float> (r.getX() + 16, r.getY() + 74, 100, 16), juce::Justification::centredLeft);
    if (src > 0)
    {
        auto chip = juce::Rectangle<float> (r.getX() + 120, r.getY() + 74, 56, 16);
        g.setColour (src == 1 ? T.teal : T.purple);
        g.fillRoundedRectangle (chip, 8);
        g.setColour (ith::onColour (src == 1 ? T.teal : T.purple));
        g.setFont (font (10.0f, true));
        g.drawText (src == 1 ? "MIDI" : "AUDIO", chip, juce::Justification::centred);
    }

    // readouts
    auto row = [&] (int i, const juce::String& name, const juce::String& val, juce::Colour c, bool on = true)
    {
        const float y = r.getY() + 96 + i * 19.0f;
        g.setFont (font (11.0f, true));
        g.setColour (T.label.withAlpha (on ? 1.0f : 0.45f));
        g.drawText (name, juce::Rectangle<float> (r.getX() + 16, y, 90, 16), juce::Justification::centredLeft);
        g.setColour (on ? c : T.label.withAlpha (0.45f));
        g.setFont (font (12.0f, true));
        g.drawText (val, juce::Rectangle<float> (r.getX() + 96, y, 96, 16), juce::Justification::centredRight);
    };
    const bool qOn = proc.pf ("qOn") > 0.5f, lvOn = proc.pf ("lvOn") > 0.5f;
    row (0, "LEVEL", dbText (proc.uiLevelDb.load()), T.value, lvOn);
    row (1, "QUICK", dbText (proc.uiQuickDb.load()), T.value, qOn);
    row (2, "TOTAL EQ", dbText (proc.uiBellDb.load()), T.text, lvOn || qOn);
    const float sub = proc.uiSubAmt.load(), harm = proc.uiHarmAmt.load();
    row (3, "SUB", sub > 1e-4f ? juce::String (juce::Decibels::gainToDecibels (sub, -60.0f), 1) + " dB" : juce::String ("-"), T.teal, proc.pf ("subOn") > 0.5f);
    row (4, "HARMONICS", harm > 1e-4f ? juce::String (juce::roundToInt (harm * 100)) + "%" : juce::String ("-"), T.purple, proc.pf ("hOn") > 0.5f);
    if (proc.pf ("autoGain") > 0.5f) row (5, "AUTO GAIN", dbText (proc.uiAutoGainDb.load()), T.text);

    // learning / learned status
    {
        juce::String s; juce::Colour c = T.label;
        if (proc.learning.load())
        {
            const bool blink = (juce::Time::getMillisecondCounter() / 400) % 2 == 0;
            s = "LEARNING  " + juce::String (proc.learnNotesSeen.load()) + " notes";
            c = blink ? T.red : T.red.withAlpha (0.55f);
        }
        else if (proc.hasLearned.load())
        {
            int n = 0; for (auto& h : proc.learnedHits) if (h.load() > 0) ++n;
            s = "LEARNED  " + juce::String (n) + " notes";
            c = (int) proc.pf ("lvMode") == 1 ? T.value : T.label;
        }
        else if ((int) proc.pf ("lvMode") == 1) { s = "Nothing learned: using Follow"; c = T.label; }
        g.setFont (font (11.0f, true));
        g.setColour (c);
        g.drawText (s, juce::Rectangle<float> (r.getX() + 16, r.getY() + 210, 190, 16), juce::Justification::centredLeft);
    }

    // output meters
    auto meter = [&] (float x, float v)
    {
        const juce::Rectangle<float> m (x, r.getY() + 26, 12, r.getHeight() - 40);
        const float db = juce::Decibels::gainToDecibels (v, -60.0f);
        const float norm = juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 54.0f);
        g.setColour (T.inset);
        g.fillRoundedRectangle (m.expanded (2), 3);
        if (T.style == 1)
        {
            const int segs = 30;
            const float sh = m.getHeight() / segs;
            for (int i = 0; i < segs; ++i)
            {
                const float t = (i + 0.5f) / segs;
                const juce::Colour c = t > 0.9f ? T.red : t > 0.75f ? juce::Colour (0xffffc23a) : T.green;
                const bool lit = t <= norm;
                g.setColour (lit ? c : c.withAlpha (0.12f));
                g.fillRect (m.getX(), m.getBottom() - (i + 1) * sh + 1, m.getWidth(), sh - 1.5f);
            }
        }
        else
        {
            const float hgt = m.getHeight() * norm;
            g.setGradientFill (juce::ColourGradient (T.red, m.getX(), m.getY(), T.green, m.getX(), m.getBottom(), false));
            g.fillRoundedRectangle (m.withTop (m.getBottom() - hgt), 2);
        }
    };
    meter (r.getRight() - 42, meterL);
    meter (r.getRight() - 26, meterR);
}

void BassFixXLEditor::paintContent (juce::Graphics& g)
{
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (staticVersion != T.version || std::abs (staticScale - scale) > 0.01f || ! staticImg.isValid())
    {
        staticImg = juce::Image (juce::Image::ARGB, juce::roundToInt (W * scale), juce::roundToInt (H * scale), true);
        juce::Graphics sg (staticImg);
        sg.addTransform (juce::AffineTransform::scale (scale));
        drawStatic (sg);
        staticVersion = T.version; staticScale = scale;
    }
    g.drawImage (staticImg, juce::Rectangle<float> (0, 0, (float) W, (float) H));
    drawNowPanel (g);
}

//==============================================================================
void BassFixXLEditor::savePreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Save BassFix XL preset", juce::File(), "*.bfxl");
    juce::Component::SafePointer<BassFixXLEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                          | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe] (const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        auto f = fc.getResult();
        if (f == juce::File()) return;
        if (! f.hasFileExtension ("bfxl")) f = f.withFileExtension ("bfxl");
        f.replaceWithText (safe->proc.presetXml());
    });
}

void BassFixXLEditor::loadPreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Load BassFix XL preset", juce::File(), "*.bfxl");
    juce::Component::SafePointer<BassFixXLEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe] (const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        const auto f = fc.getResult();
        if (! f.existsAsFile()) return;
        if (! safe->proc.loadPresetXml (f.loadFileAsString()))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "BassFix XL", "That file is not a BassFix XL preset.");
        safe->repaint();
    });
}

void BassFixXLEditor::showSizeMenu()
{
    juce::PopupMenu m;
    const int sizes[] = { 60, 75, 90, 100, 115, 130, 150, 175, 200 };
    const int curPct = juce::roundToInt (getWidth() * 100.0f / W);
    for (int s : sizes) m.addItem (s, juce::String (s) + "%", true, std::abs (s - curPct) <= 1);
    juce::Component::SafePointer<BassFixXLEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&sizeBtn), [safe] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        safe->setSize (juce::roundToInt (W * r / 100.0f), juce::roundToInt (H * r / 100.0f));
    });
}

void BassFixXLEditor::showClearMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Clear learned notes", proc.hasLearned.load());
    m.addItem (2, "Clear drawn curve");
    juce::Component::SafePointer<BassFixXLEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&clearBtn), [safe] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) safe->proc.clearLearned();
        if (r == 2) safe->proc.clearDrawn();
        safe->content.repaint();
    });
}
