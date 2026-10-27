#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "EditorTypes.h"
#include "DesignTokens.h"
#include <deque>

#if defined(MELATONIN_INSPECTOR_ENABLED)
#include <melatonin_inspector/melatonin_inspector.h>
#endif

// Builds a JUCE font from a design token spec. A null family means the
// system default face.
inline juce::Font tokenFont (const seoului::design::type::FontSpec& spec)
{
    auto options = juce::FontOptions().withStyle (spec.style).withHeight (spec.height)
                       .withKerningFactor (spec.kerning);
    if (spec.family != nullptr)
        options = options.withName (spec.family);
    if (spec.horizontalScale != 1.0f)
        options = options.withHorizontalScale (spec.horizontalScale);
    return juce::Font (options);
}

class WavetableEditorComponent : public juce::Component
{
public:
    explicit WavetableEditorComponent (HybridWavetableAudioProcessor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    // Presentation state is pushed by the owning editor; audio behaviour and
    // the control set never change with the selected type.
    void setSkin (const seoului::Skin& skinToUse)
    {
        skin = &skinToUse;
        theme = seoului::design::themeFor (*skin);
        repaint();
    }

    // Edit-history snapshots of frame 0 (the only frame this editor draws).
    void pushUndoSnapshot();
    void undo();
    void redo();
    bool canUndo() const noexcept { return ! undoStack.empty(); }
    bool canRedo() const noexcept { return ! redoStack.empty(); }
private:
    void restoreFrame (const std::array<float, WavetableData::tableSize>& frame);

    HybridWavetableAudioProcessor& processor;
    const seoului::Skin* skin = &seoului::skins()[(size_t) 0];
    seoului::design::Theme theme = seoului::design::themeFor (seoului::skins()[(size_t) 0]);
    std::deque<std::array<float, WavetableData::tableSize>> undoStack, redoStack;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WavetableEditorComponent)
};

// Rotary slider that drops to quarter sensitivity while Shift or Alt is held.
// JUCE re-reads the drag sensitivity on every mouse event, so toggling the
// modifier mid-drag scales deltas without a value jump.
class FineSlider final : public juce::Slider
{
public:
    using juce::Slider::Slider;
    void mouseDrag (const juce::MouseEvent& e) override
    {
        setMouseDragSensitivity (250 * ((e.mods.isShiftDown() || e.mods.isAltDown()) ? 4 : 1));
        juce::Slider::mouseDrag (e);
    }

    // Drags snap to this step (whole semitones, whole unison voices) unless
    // Shift or Alt is held, which keeps continuous fine adjustment available.
    void setDragSnap (double step) noexcept { dragSnap = step; }

    double snapValue (double attemptedValue, DragMode dragMode) override
    {
        const auto mods = juce::ModifierKeys::currentModifiers;
        if (dragSnap > 0.0 && dragMode != notDragging && ! (mods.isShiftDown() || mods.isAltDown()))
            return std::round (attemptedValue / dragSnap) * dragSnap;
        return attemptedValue;
    }

private:
    double dragSnap = 0.0;
};

// Compact output level meter with a clip indicator (Plan C UX-2). The audio
// thread publishes the peak and clip flag as atomics; this polls them on a
// timer, so nothing here touches the audio callback.
class OutputMeterComponent : public juce::Component,
                            public juce::SettableTooltipClient,
                            private juce::Timer
{
public:
    explicit OutputMeterComponent (HybridWavetableAudioProcessor& p) : processor (p)
    {
        setTooltip ("Output level. Click to clear the clip indicator.");
        startTimerHz (seoului::design::meter::refreshHz);
    }

    // The meter reads the same semantic roles as every other component, so
    // it restyles with the skin instead of carrying its own palette.
    void setTheme (const seoului::design::Theme& newTheme)
    {
        theme = newTheme;
        repaint();
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        processor.clearOutputClip();
        clipShown = false;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        g.setColour (juce::Colour (theme.meterTrack));
        g.fillRoundedRectangle (area, seoului::design::meter::corner);
        g.setColour (juce::Colour (theme.panelLine));
        g.drawRoundedRectangle (area.reduced (0.5f), seoului::design::meter::corner, 1.0f);

        auto label = area.removeFromLeft (seoului::design::meter::labelWidth);
        g.setColour (juce::Colour (theme.meterLabel));
        g.setFont (tokenFont (seoului::design::type::caption));
        g.drawText ("OUT", label, juce::Justification::centred);
        auto led = area.removeFromRight (seoului::design::meter::ledWidth)
                       .reduced (seoului::design::meter::ledInset);
        g.setColour (clipShown ? juce::Colour (theme.meterClip) : juce::Colour (theme.meterLedOff));
        g.fillRoundedRectangle (led, seoului::design::meter::ledCorner);
        g.setColour (juce::Colour (theme.meterLedText));
        g.drawText ("CLIP", led, juce::Justification::centred);

        auto bar = area.reduced (seoului::design::meter::barInsetX, seoului::design::meter::barInsetY);
        g.setColour (juce::Colour (theme.backgroundBottom));
        g.fillRoundedRectangle (bar, seoului::design::meter::barCorner);
        const auto proportion = juce::jlimit (0.0f, 1.0f, (displayDb - seoului::design::meter::floorDb)
                                            / -seoului::design::meter::floorDb);
        if (proportion > 0.0f)
        {
            g.setColour (displayDb > -0.5f ? juce::Colour (theme.meterClip) : juce::Colour (theme.meterSafe));
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * proportion), seoului::design::meter::barCorner);
        }
    }

private:
    void timerCallback() override
    {
        const auto peak = processor.outputPeakLevel();
        const auto peakDb = peak > 1.0e-6f ? juce::Decibels::gainToDecibels (peak) : -100.0f;
        // Fast attack, slow release, so a short peak stays visible.
        const auto next = juce::jmax (peakDb, displayDb - seoului::design::meter::releasePerFrame);
        const auto clip = processor.outputClipActive();
        const bool changed = std::abs (next - displayDb) > 0.25f || clip != clipShown;
        displayDb = next;
        clipShown = clip;
        if (changed)
            repaint();
    }

    HybridWavetableAudioProcessor& processor;
    seoului::design::Theme theme = seoului::design::themeFor (seoului::skins()[(size_t) 0]);
    float displayDb = -100.0f;
    bool clipShown = false;
};

// The editor renders one of 90 user-selectable types: 30 skins, 30 layouts
// (6 skeletons x 5 densities) and 30 curated skin+layout pairings. The look
// and feel is parameterised by the active theme so every knob, button and
// combo restyles together; audio parameters stay identical in all types.
class CyberpunkLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    CyberpunkLookAndFeel();
    void setSkin (const seoului::Skin& newSkin);

    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    void setAlwaysShowValues (bool shouldShow) { alwaysShowValues = shouldShow; }

private:
    seoului::Skin currentSkin = seoului::skins()[(size_t) 0];
    seoului::design::Theme theme = seoului::design::themeFor (seoului::skins()[(size_t) 0]);
    bool alwaysShowValues = false;
    juce::Colour c (std::uint32_t argb) const { return juce::Colour (argb); }
};

class HybridWavetableAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit HybridWavetableAudioProcessorEditor (HybridWavetableAudioProcessor&);
    ~HybridWavetableAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    // Pushes the processor's uiType into the presentation state. Used by the
    // editor itself, host-side state changes and offline snapshot tooling.
    void applyUiType (int type);

    // A/B compare: swaps between two in-memory parameter snapshots. Session
    // state and the preset schema are untouched.
    void toggleAB();

    // The lower page area switches between the envelopes and four pages that
    // hold every parameter the main knob row has no room for, so no parameter
    // is reachable only through host automation.
    static constexpr int pageCount = 5; // Env, Osc, Mod, FX, Arp
    void setActivePage (int page);
    int getActivePage() const noexcept { return activePage; }

private:
    // Rebuilds the item menu for one bank (0 skins, 1 layouts, 2 curated).
    void populateUiTypeItems (int bank);
    void applyFactoryPresetStep (int step);
    void bindPageSlider (FineSlider& slider, int page, const juce::String& parameterID,
                         const juce::String& shortName, const juce::String& tooltip);
    void bindPageCombo (juce::ComboBox& box, int page, const juce::String& parameterID,
                        const juce::StringArray& items, const juce::String& tooltip);
    void layoutPageArea (juce::Rectangle<int> area);
    std::vector<juce::Component*> pageKnobs (int page);
    std::vector<juce::Component*> pageStrip (int page);

    HybridWavetableAudioProcessor& processor;
   CyberpunkLookAndFeel lookAndFeel;

   juce::TextButton loadButton { "Load Audio" }, presetButton { "Save Preset" }, loadPresetButton { "Load Preset" };
   juce::TextButton valuesButton { "Values" }, undoButton { "Undo" }, redoButton { "Redo" };
   juce::TextButton presetPrevButton { "<" }, presetNextButton { ">" }, abButton { "A" };
   juce::ComboBox scaleMenu;
   juce::TextButton midiLearnButton { "Learn CC" };
   juce::ComboBox midiLearnParameter, factoryPresetMenu, uiBankMenu, uiTypeMenu;
   FineSlider osc1, osc2, osc3, cutoff, resonance, drive, saturation, filterEnvAmount, output;
   FineSlider osc1Detune, osc2Detune, osc3Detune, unisonKeyTrack;
   // Track A/B performance controls: velocity response, legato glide and the
   // analog character switch, plus the two LFO waveform choices.
   FineSlider velocitySense, glideTime, analog;
   juce::ComboBox lfo1Shape, lfo2Shape;
   std::array<FineSlider, 8> envelopeSliders;
juce::ComboBox filterType, slope;
juce::Label title, signatureLabel, wavetableSection, oscillatorSection, filterSection, envelopeSection, factoryPresetLabel, uiTypeLabel;
juce::Label midiLearnLabel, filterTypeLabel, slopeLabel;
std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a1, a2, a3, ac, ar, ad, as, afe, ao;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> ad1, ad2, ad3, akt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> avs, agl, aan;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 8> envelopeAttachments;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> at, asl;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> alfo1, alfo2;
    WavetableEditorComponent wavetableEditor;
    OutputMeterComponent outputMeter;

    // Page area. Declared after the main controls so the page attachments are
    // destroyed before the sliders they drive.
    std::array<juce::TextButton, pageCount> pageTabs;
    int activePage = 0;
    std::array<FineSlider, 12> oscPageKnobs;   // level, tune, unison, spread x 3
    std::array<FineSlider, 7> modPageKnobs;    // LFO rate/depth x 2, drift, random phase
    std::array<FineSlider, 7> fxPageKnobs;     // delay x 3, reverb x 3, width
    std::array<FineSlider, 2> arpPageKnobs;    // rate, gate
    juce::ComboBox lfo1Destination, lfo2Destination, saturationQuality, arpPattern;
    juce::TextButton arpEnabledButton { "Arp Off" };
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> pageSliderAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> pageComboAttachments;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> arpEnabledAttachment;
    juce::Rectangle<int> pageArea;
    // Wave, knob band and page panels, painted from the laid-out geometry.
    std::array<juce::Rectangle<float>, 3> panelRects;

    const seoului::Skin* activeSkin = &seoului::skins()[(size_t) 0];
    seoului::design::Theme activeTheme = seoului::design::themeFor (seoului::skins()[(size_t) 0]);
    seoului::Layout activeLayout = seoului::layouts()[(size_t) 0];
    int uiType = 0;
    int uiTypeBank = -1; // bank currently loaded into uiTypeMenu
    juce::ValueTree presetA, presetB;
    bool showingB = false;

#if defined(MELATONIN_INSPECTOR_ENABLED)
    melatonin::Inspector inspector { *this, false };
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HybridWavetableAudioProcessorEditor)
};
