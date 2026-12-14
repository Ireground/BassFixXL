#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "IregroundTheme.h"

namespace bxlui
{
constexpr int W = 1120, H = 720;

// Look & feel that follows the shared Ireground theme (knob style, colours)
class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    void refresh();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
};

//==============================================================================
// Per-note view: keyboard, Draw curve (editable), learned and live corrections,
// the Quick curve, and where the Sub and Harmonics play.
class NoteDisplay : public juce::Component
{
public:
    explicit NoteDisplay (BassFixXLProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void resized() override { bgVersion = -1; }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverNote = -1; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> plot() const;
    juce::Rectangle<float> lanes() const;
    juce::Rectangle<float> keys() const;
    float colX (int i) const;           // centre of note column i
    float colW() const;
    int noteAt (float x) const;
    float yForDb (double db) const;
    double dbForY (float y) const;
    void paintAt (juce::Point<float> p, bool erase);
    void drawBackground (juce::Graphics&, float scale);

    BassFixXLProcessor& proc;
    int hoverNote = -1, lastPaintNote = -1;
    float lastPaintDb = 0;
    juce::Image bg;
    int bgVersion = -1;
    float bgScale = 0;
};

//==============================================================================
// Theme panel (shared Ireground theme: skins + VerseCut-style adjusters)
class ThemePanel : public juce::Component
{
public:
    ThemePanel() = default;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void()> onClose;

private:
    void hit (juce::Point<float> p, bool drag);
    int dragging = 0;   // 1 = brightness, 2 = tint strength
};
}

//==============================================================================
class BassFixXLEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BassFixXLEditor (BassFixXLProcessor&);
    ~BassFixXLEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void refreshTheme();

private:
    struct Content : public juce::Component
    {
        explicit Content (BassFixXLEditor& e) : ed (e) {}
        void paint (juce::Graphics& g) override { ed.paintContent (g); }
        void mouseDown (const juce::MouseEvent&) override;
        BassFixXLEditor& ed;
    };

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
        int module = 0;
    };
    struct Combo
    {
        juce::ComboBox box;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att;
        int module = 0;
    };
    struct Toggle
    {
        juce::TextButton button;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
        int module = 0;
    };

    void timerCallback() override;
    void paintContent (juce::Graphics&);
    void drawStatic (juce::Graphics&);
    void drawNowPanel (juce::Graphics&);
    void layout();
    void updateModuleAlpha();

    Knob& addKnob (const char* id, const juce::String& label, int module, juce::Colour col, bool big = false);
    Combo& addCombo (const char* id, int module);
    Toggle& addToggle (const char* id, const juce::String& text, int module, juce::Colour col);
    void placeKnob (Knob&, float x, float y, float w, float knobSize = 50);

    void savePreset();
    void loadPreset();
    void showSizeMenu();
    void showClearMenu();

    BassFixXLProcessor& proc;
    bxlui::Look look;
    Content content { *this };
    bxlui::NoteDisplay display;
    bxlui::ThemePanel themePanel;

    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Combo>> combos;
    std::vector<std::unique_ptr<Toggle>> toggles;
    juce::TextButton learnBtn { "LEARN" }, clearBtn { "CLEAR" }, saveBtn { "SAVE" }, loadBtn { "LOAD" },
                     sizeBtn { "SIZE" }, themeBtn { "THEME" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this, 500 };

    juce::Image staticImg;
    int staticVersion = -1;
    float staticScale = 0;
    int themeVersion = -1, themePoll = 0;
    float meterL = 0, meterR = 0;
    bool wasLearning = false;
    bool sizeReady = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassFixXLEditor)
};
