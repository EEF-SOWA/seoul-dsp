#include "PluginEditor.h"

namespace
{
// Skin-aware helpers shared by the editor painting code. All presentation
// decisions flow from the active seoului::design::Theme; nothing is
// hard-coded to the default palette so the 30 skins stay visually distinct.
juce::Colour skinColour (std::uint32_t argb) { return juce::Colour (argb); }
}

CyberpunkLookAndFeel::CyberpunkLookAndFeel()
{
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
}

void CyberpunkLookAndFeel::setSkin (const seoului::Skin& newSkin)
{
    currentSkin = newSkin;
    theme = seoului::design::themeFor (newSkin);
    setColour (juce::Slider::rotarySliderFillColourId, c (theme.accent));
    setColour (juce::Slider::rotarySliderOutlineColourId, c (theme.panelLine));
    setColour (juce::Slider::textBoxTextColourId, c (theme.text));
    setColour (juce::Slider::textBoxBackgroundColourId, c (theme.backgroundBottom));
    setColour (juce::Slider::textBoxOutlineColourId, c (theme.panelLine));
    setColour (juce::Label::textColourId, c (theme.text));
    setColour (juce::ComboBox::backgroundColourId, c (theme.backgroundBottom));
    setColour (juce::ComboBox::outlineColourId, c (theme.panelLine));
    setColour (juce::ComboBox::textColourId, c (theme.text));
    setColour (juce::TextButton::buttonColourId, c (theme.panel));
    setColour (juce::TextButton::buttonOnColourId, c (theme.panel).brighter (0.25f));
    setColour (juce::TextButton::textColourOffId, c (theme.text));
}

void CyberpunkLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                             float sliderPosProportional, float rotaryStartAngle,
                                             float rotaryEndAngle, juce::Slider& slider)
{
    namespace dk = seoului::design;

    const auto componentBounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
    const auto labelBounds = componentBounds.reduced (dk::knob::labelInset).withHeight (dk::knob::labelHeight);
    const auto valueBounds = componentBounds.reduced (dk::knob::valueInset)
                                 .withTop (componentBounds.getBottom() - dk::knob::valueBottomGap)
                                 .withHeight (dk::knob::valueHeight);
    // The label and value bands reserve fixed vertical space, but a short knob
    // (the grid branch packs sixteen of them into one column) would be left
    // with a dial smaller than the insets cut from it, which turned the prism
    // radii negative. Cap the trims at a fraction of the control so the dial
    // always keeps a drawable area.
    const auto trimTop    = juce::jmin (dk::knob::dialTrimTop,    componentBounds.getHeight() * 0.20f);
    const auto trimBottom = juce::jmin (dk::knob::dialTrimBottom, componentBounds.getHeight() * 0.26f);
    const auto dialInset  = juce::jmin (dk::knob::dialInset,
                                        juce::jmin (componentBounds.getWidth(),
                                                    componentBounds.getHeight()) * 0.25f);
    const auto dialBounds = componentBounds.withTrimmedTop (trimTop)
                                .withTrimmedBottom (trimBottom)
                                .reduced (dialInset);
    const auto diameter = juce::jmax (0.0f, juce::jmin (dialBounds.getWidth(), dialBounds.getHeight()));
    const auto knob = juce::Rectangle<float> (dialBounds.getCentreX() - diameter * dk::knob::dialScale * 0.5f,
                                              dialBounds.getCentreY() - diameter * dk::knob::dialScale * 0.5f,
                                              diameter * dk::knob::dialScale, diameter * dk::knob::dialScale);
    // Drive and saturation are the two "warm" controls: they get the second
    // accent so the performer can tell them apart from the cool parameters.
    const bool warm = slider.getName().containsIgnoreCase ("drive") || slider.getName().containsIgnoreCase ("saturation");
    const auto accent = skinColour (warm ? theme.accentAlt : theme.accent);
    const auto body = c (theme.knobBody);
    const auto outline = c (theme.panelLine);

    g.setFont (tokenFont (dk::type::label));
    g.setColour (c (theme.textMuted));
    g.drawFittedText (slider.getName().toUpperCase(), labelBounds.toNearestInt(), juce::Justification::centred, 1, dk::knob::labelMaxWidth);

    if (theme.glow)
    {
        g.setColour (accent.withAlpha (dk::knob::glowAlpha));
        g.fillEllipse (knob.expanded (dk::knob::glowSpread));
    }
    if (theme.knobStyle != dk::prism::knobStyle) // the prism knob draws its own body
    {
        g.setColour (body);
        g.fillEllipse (knob);
        g.setColour (outline);
        g.drawEllipse (knob, dk::stroke::regular);
    }

    // JUCE rotary angles are clockwise from 12 o'clock (the convention
    // addCentredArc uses), so a point on the dial at angle a is centre +
    // r * (sin a, -cos a). Using (cos a, sin a) put the pointer, jewel, dot
    // ring and tick skirt a quarter turn clockwise of the value arc.
    const auto angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    const float arcRadius = juce::jmax (0.0f, knob.reduced (dk::knob::arcInset).getWidth() * 0.5f);
    const auto centre = knob.getCentre();

    switch (theme.knobStyle)
    {
        case 1: // dot ring: value shown as accent dots around the dial
        {
            constexpr int dotCount = dk::knob::dotCount;
            for (int dot = 0; dot < dotCount; ++dot)
            {
                const float t = (float) dot / (float) (dotCount - 1);
                const float dotAngle = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
                const bool lit = t <= sliderPosProportional;
                g.setColour (lit ? accent : outline.withAlpha (dk::knob::dotIdleAlpha));
                const auto p = centre + juce::Point<float> (std::sin (dotAngle), -std::cos (dotAngle)) * (arcRadius + 1.0f);
                g.fillEllipse (p.x - dk::knob::dotSize * 0.5f, p.y - dk::knob::dotSize * 0.5f, dk::knob::dotSize, dk::knob::dotSize);
            }
            break;
        }
        case 2: // bar meter across the top of the dial
        {
            const auto track = juce::Rectangle<float> (knob.getX(), knob.getY() - dk::knob::barGap,
                                                       knob.getWidth(), dk::knob::barHeight);
            g.setColour (outline.withAlpha (dk::knob::barTrackAlpha));
            g.fillRoundedRectangle (track, dk::knob::barCorner);
            g.setColour (accent);
            g.fillRoundedRectangle (track.withWidth (track.getWidth() * sliderPosProportional), dk::knob::barCorner);
            break;
        }
        case 3: // thin needle, terminal style
        {
            juce::Path trackArc;
            trackArc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
            g.setColour (outline.withAlpha (dk::knob::needleTrackAlpha));
            g.strokePath (trackArc, juce::PathStrokeType (dk::knob::needleWidth));
            juce::Path valueArc;
            valueArc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, rotaryStartAngle, angle, true);
            g.setColour (accent);
            g.strokePath (valueArc, juce::PathStrokeType (dk::knob::needleWidth));
            break;
        }
        case 4: // split gauge: two opposing fill arcs
        {
            const float mid = (rotaryStartAngle + rotaryEndAngle) * 0.5f;
            juce::Path lowerArc, upperArc;
            if (sliderPosProportional < 0.5f)
            {
                lowerArc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                                        mid - sliderPosProportional * (mid - rotaryStartAngle) * 2.0f, mid, true);
                g.setColour (accent);
                g.strokePath (lowerArc, juce::PathStrokeType (dk::knob::splitWidth));
            }
            else
            {
                upperArc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, mid,
                                        mid + (sliderPosProportional - 0.5f) * (rotaryEndAngle - mid) * 2.0f, true);
                g.setColour (accent);
                g.strokePath (upperArc, juce::PathStrokeType (dk::knob::splitWidth));
            }
            g.setColour (outline.withAlpha (dk::knob::splitBaseAlpha));
            juce::Path baseArc;
            baseArc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
            g.strokePath (baseArc, juce::PathStrokeType (dk::knob::splitBaseWidth));
            break;
        }
        case 5: // ONYX PRISM: dark steel bezel under a cyan->magenta value arc
        {
            const float outerRadius = knob.getWidth() * 0.5f;
            const float prismArcRadius = juce::jmax (0.5f, outerRadius - dk::prism::arcInset);

            // 1. Fine machined tick skirt (64 ticks outside the arc)
            {
                constexpr int tickCount = dk::prism::tickCount;
                const float skirtOuter = outerRadius + dk::prism::skirtOuterOffset;
                const float skirtInner = skirtOuter - dk::prism::skirtWidth;
                juce::Path ticks;
                for (int i = 0; i < tickCount; ++i)
                {
                    const float t = (float) i / (float) tickCount;
                    const float a = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
                    ticks.startNewSubPath (centre + juce::Point<float> (std::sin (a), -std::cos (a)) * skirtInner);
                    ticks.lineTo (centre + juce::Point<float> (std::sin (a), -std::cos (a)) * skirtOuter);
                }
                g.setColour (juce::Colour (dk::prism::tickSkirt));
                g.strokePath (ticks, juce::PathStrokeType (dk::prism::tickWidth));
            }

            // 2. Glow Arc & Track
            juce::Path trackArc;
            trackArc.addCentredArc (centre.x, centre.y, prismArcRadius, prismArcRadius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
            g.setColour (juce::Colours::white.withAlpha (dk::prism::trackAlpha));
            g.strokePath (trackArc, juce::PathStrokeType (dk::prism::coreWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            if (sliderPosProportional > 0.001f)
            {
                const auto from = skinColour (theme.accent);
                const auto to = skinColour (theme.accentAlt);
                juce::ColourGradient arcGrad (from, centre.x + std::sin (rotaryStartAngle) * prismArcRadius,
                                              centre.y - std::cos (rotaryStartAngle) * prismArcRadius,
                                              to, centre.x + std::sin (rotaryEndAngle) * prismArcRadius,
                                              centre.y - std::cos (rotaryEndAngle) * prismArcRadius, true);
                juce::Path valueArc;
                valueArc.addCentredArc (centre.x, centre.y, prismArcRadius, prismArcRadius, 0.0f, rotaryStartAngle, angle, true);
                // soft bloom under the arc
                juce::ColourGradient bloomGrad (from.withAlpha (dk::prism::bloomAlpha), centre.x + std::sin (rotaryStartAngle) * prismArcRadius,
                                                centre.y - std::cos (rotaryStartAngle) * prismArcRadius,
                                                to.withAlpha (dk::prism::bloomAlpha), centre.x + std::sin (rotaryEndAngle) * prismArcRadius,
                                                centre.y - std::cos (rotaryEndAngle) * prismArcRadius, true);
                g.setGradientFill (bloomGrad);
                g.strokePath (valueArc, juce::PathStrokeType (dk::prism::bloomWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                // core sharp stroke
                g.setGradientFill (arcGrad);
                g.strokePath (valueArc, juce::PathStrokeType (dk::prism::coreWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            // 3. Machined Steel Bezel Ring
            // Insets are material constants, but the knob can be packed small
            // enough that they exceed the radius. Clamp so the bezel and cap
            // always describe a positive circle (a negative size made
            // fillEllipse assert in debug builds).
            const float bezelOuter = juce::jmax (1.0f, outerRadius - dk::prism::bezelOuterInset);
            const float bezelInner = juce::jmax (0.5f, juce::jmin (bezelOuter - 0.5f,
                                                                  outerRadius - dk::prism::bezelInnerInset));
            juce::Path bezel;
            bezel.addEllipse (centre.x - bezelOuter, centre.y - bezelOuter, bezelOuter * 2.0f, bezelOuter * 2.0f);
            bezel.setUsingNonZeroWinding (false);
            bezel.addEllipse (centre.x - bezelInner, centre.y - bezelInner, bezelInner * 2.0f, bezelInner * 2.0f);

            // Conic-like steel gradient across diagonal
            juce::ColourGradient steelGrad (juce::Colour (dk::prism::steel0), centre.x - bezelOuter, centre.y - bezelOuter,
                                            juce::Colour (dk::prism::steel1), centre.x + bezelOuter, centre.y + bezelOuter, false);
            steelGrad.addColour (0.24f, juce::Colour (dk::prism::steel2));
            steelGrad.addColour (0.40f, juce::Colour (dk::prism::steel3));
            steelGrad.addColour (0.56f, juce::Colour (dk::prism::steel4));
            steelGrad.addColour (0.72f, juce::Colour (dk::prism::steel5));
            steelGrad.addColour (0.86f, juce::Colour (dk::prism::steel6));
            g.setGradientFill (steelGrad);
            g.fillPath (bezel);

            // Bezel drop shadow & top rim highlight
            g.setColour (juce::Colours::black.withAlpha (dk::prism::bezelShadowAlpha));
            g.drawEllipse (centre.x - bezelOuter, centre.y - bezelOuter, bezelOuter * 2.0f, bezelOuter * 2.0f, dk::prism::tickWidth);
            juce::Path bezelHiArc;
            const float bezelRimRadius = juce::jmax (0.5f, bezelOuter - dk::prism::bezelRimOffset);
            bezelHiArc.addCentredArc (centre.x, centre.y, bezelRimRadius,
                                      bezelRimRadius,
                                      0.0f, juce::degreesToRadians (dk::prism::bezelRimStartDeg),
                                      juce::degreesToRadians (dk::prism::bezelRimEndDeg), true);
            g.setColour (juce::Colours::white.withAlpha (dk::prism::rimAlpha));
            g.strokePath (bezelHiArc, juce::PathStrokeType (dk::prism::tickWidth));

            // 4. Inner Dark Cap
            const float capRadius = bezelInner;
            juce::ColourGradient capGrad (juce::Colour (dk::prism::cap0), centre.x - capRadius * 0.36f, centre.y - capRadius * 0.48f,
                                          juce::Colour (dk::prism::cap1), centre.x + capRadius * 0.5f, centre.y + capRadius * 0.6f, true);
            capGrad.addColour (0.45f, juce::Colour (dk::prism::cap2));
            capGrad.addColour (0.78f, juce::Colour (dk::prism::cap3));
            g.setGradientFill (capGrad);
            g.fillEllipse (centre.x - capRadius, centre.y - capRadius, capRadius * 2.0f, capRadius * 2.0f);

            // Inner fine border ring
            const float innerRingRadius = capRadius - dk::prism::innerRingInset;
            if (innerRingRadius > dk::prism::innerRingMinRadius)
            {
                g.setColour (juce::Colour (dk::prism::innerRing));
                g.drawEllipse (centre.x - innerRingRadius, centre.y - innerRingRadius, innerRingRadius * 2.0f, innerRingRadius * 2.0f, dk::prism::tickWidth);
            }

            // Specular glass glare overlay
            juce::ColourGradient specGrad (juce::Colours::white.withAlpha (dk::prism::specularAlpha), centre.x - capRadius, centre.y - capRadius,
                                           juce::Colours::transparentWhite, centre.x + capRadius * 0.3f, centre.y + capRadius * 0.3f, false);
            g.setGradientFill (specGrad);
            g.fillEllipse (centre.x - capRadius, centre.y - capRadius, capRadius * 2.0f, capRadius * 2.0f);
            break;
        }
        default: // classic arc
        {
            juce::Path trackArc;
            trackArc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
            g.setColour (outline.withAlpha (dk::knob::arcTrackAlpha));
            g.strokePath (trackArc, juce::PathStrokeType (dk::knob::trackStroke));
            juce::Path valueArc;
            valueArc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, rotaryStartAngle, angle, true);
            g.setColour (accent);
            g.strokePath (valueArc, juce::PathStrokeType (dk::knob::valueStroke));
            break;
        }
    }

    if (theme.knobStyle == dk::prism::knobStyle)
    {
        // slim glowing pointer with white jewel tip (ONYX PRISM)
        const auto outerRadius = juce::jmax (1.0f, knob.getWidth() * 0.5f);
        const auto capRadius = juce::jmax (0.5f, outerRadius - dk::prism::bezelInnerInset);
        juce::Path pointerBar;
        pointerBar.addRoundedRectangle (-dk::prism::pointerWidth * 0.5f, -capRadius + 2.0f,
                                        dk::prism::pointerWidth, capRadius * dk::prism::pointerLengthRatio,
                                        dk::prism::pointerCorner);
        g.saveState();
        // The bar is built around the origin, so rotate about the origin and
        // then move it to the dial centre. Rotating about the centre first and
        // translating again displaced the needle by (centre - R * centre): it
        // only landed on the dial at the 12 o'clock position and otherwise
        // floated off the knob or was clipped away.
        g.addTransform (juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));
        const auto from = skinColour (theme.accent);
        // Needle glow
        g.setColour (from.withAlpha (dk::prism::pointerGlowAlpha));
        g.fillRoundedRectangle (-dk::prism::pointerGlowWidth * 0.5f, -capRadius + dk::prism::pointerGlowInset,
                                dk::prism::pointerGlowWidth, capRadius * dk::prism::pointerLengthRatio + 2.0f, 2.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (dk::prism::pointerTip), 0.0f, -capRadius + 2.0f,
                                                 from, 0.0f, -capRadius + 2.0f + capRadius * dk::prism::pointerLengthRatio, false));
        g.fillPath (pointerBar);
       g.restoreState();
        const auto jewel = centre + juce::Point<float> (std::sin (angle), -std::cos (angle)) * (capRadius - 3.5f);
        g.setColour (from.withAlpha (dk::prism::jewelGlowAlpha));
        g.fillEllipse (jewel.x - dk::prism::jewelRadius, jewel.y - dk::prism::jewelRadius,
                       dk::prism::jewelRadius * 2.0f, dk::prism::jewelRadius * 2.0f);
        g.setColour (juce::Colours::white);
        g.fillEllipse (jewel.x - dk::prism::jewelCoreRadius, jewel.y - dk::prism::jewelCoreRadius,
                       dk::prism::jewelCoreRadius * 2.0f, dk::prism::jewelCoreRadius * 2.0f);
    }
    else
    {
        juce::Line<float> pointer (centre, centre + juce::Point<float> (std::sin (angle), -std::cos (angle)) * (knob.getWidth() * dk::knob::pointerRatio));
        g.setColour (skinColour (theme.text).withAlpha (dk::knob::pointerTextAlpha));
        g.drawLine (pointer, dk::knob::pointerWidth);
        g.setColour (accent);
        g.fillEllipse (centre.x - 2.5f, centre.y - 2.5f, 5.0f, 5.0f);
    }

    // Values stay out of the way until the performer is actively changing a
    // control, unless the VALUES toggle pins them on permanently.
    if (slider.isMouseButtonDown() || alwaysShowValues || theme.knobStyle == dk::prism::knobStyle)
    {
        if (slider.isMouseButtonDown())
        {
            g.setColour (skinColour (theme.backgroundBottom).withAlpha (dk::knob::valueBackdropAlpha));
            g.fillRoundedRectangle (valueBounds, dk::knob::valueCorner);
            g.setColour (accent.withAlpha (dk::knob::valueStrokeAlpha));
            g.drawRoundedRectangle (valueBounds, dk::knob::valueCorner, dk::stroke::hairline);
        }
        g.setFont (tokenFont (theme.knobStyle == dk::prism::knobStyle ? dk::type::valueTight : dk::type::value));
        g.setColour (theme.knobStyle == dk::prism::knobStyle ? accent.withAlpha (dk::knob::valueStrokeAlpha) : skinColour (theme.text));
        g.drawFittedText (slider.getTextFromValue (slider.getValue()), valueBounds.toNearestInt(), juce::Justification::centred, 1);
    }
}

void CyberpunkLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&, bool highlighted, bool down)
{
    namespace dk = seoului::design;

    auto r = button.getLocalBounds().toFloat().reduced (dk::button::inset);
    // A toggled button (page tab, Values, Arp) keeps the pressed fill and the
    // accent outline, so its on state is visible without hovering.
    const bool on = button.getToggleState();
    auto fill = (down || on) ? c (theme.buttonPressed) : c (theme.buttonFill);
    if (highlighted) fill = fill.brighter (dk::button::hoverBrighten);

    // Drop shadow
    g.setColour (c (theme.dropShadow).withAlpha (dk::button::shadowAlpha));
    g.fillRoundedRectangle (r.translated (0.0f, dk::button::shadowOffsetY), dk::button::corner);

    g.setColour (fill);
    g.fillRoundedRectangle (r, dk::button::corner);

    // 1px top highlight
    juce::Path topHighlight;
    topHighlight.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), dk::button::highlightHeight, dk::button::highlightCorner);
    g.setColour (c (theme.glassHighlight).withAlpha (dk::alpha::soft));
    g.fillPath (topHighlight);

    g.setColour ((highlighted || on) ? c (theme.accent) : c (theme.hairline));
    g.drawRoundedRectangle (r, dk::button::corner, down ? dk::button::strokeWidthDown : dk::button::strokeWidth);
}

void CyberpunkLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool highlighted, bool down)
{
    namespace dk = seoului::design;

    g.setColour (! down && (highlighted || button.getToggleState()) ? c (theme.accent) : skinColour (theme.text));
    g.setFont (tokenFont (dk::type::button));
    g.drawFittedText (button.getButtonText().toUpperCase(),
                      button.getLocalBounds().reduced (dk::button::textInsetX, 0),
                      juce::Justification::centred, 1);
}

void CyberpunkLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    namespace dk = seoului::design;

    auto r = juce::Rectangle<float> (dk::combo::inset, dk::combo::inset,
                                     (float) width - dk::combo::inset * 2.0f,
                                     (float) height - dk::combo::inset * 2.0f);
    // Dark inset background with shadow
    g.setColour (c (theme.dropShadow));
    g.fillRoundedRectangle (r, dk::combo::corner);

    g.setColour (box.isMouseOver() ? c (theme.accent) : c (theme.hairline));
    g.drawRoundedRectangle (r, dk::combo::corner, dk::stroke::hairline);

    juce::Path arrow;
    arrow.addTriangle ((float) width - dk::combo::arrowRight - dk::combo::arrowHalf * 2.0f, height * dk::combo::arrowTop,
                       (float) width - dk::combo::arrowRight, height * dk::combo::arrowTop,
                       (float) width - dk::combo::arrowRight - dk::combo::arrowHalf, height * dk::combo::arrowBottom);
    g.setColour (c (theme.accentAlt).withAlpha (dk::combo::arrowAlpha));
    g.fillPath (arrow);
}

void CyberpunkLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    namespace dk = seoului::design;

    label.setBounds (dk::combo::labelOffsetX, dk::combo::labelOffsetY,
                     box.getWidth() - dk::combo::labelWidthInset, box.getHeight() - dk::combo::labelOffsetY * 2);    label.setJustificationType (juce::Justification::centredLeft);
    label.setBorderSize (juce::BorderSize<int> (0, dk::combo::textLeft, 0, dk::combo::textRight));
    const auto textHeight = box.getWidth() < dk::combo::narrowWidth ? dk::type::monoTight.height : dk::type::mono.height;
    label.setFont (juce::Font (juce::FontOptions {}.withName (dk::type::mono.family)
                                   .withStyle (dk::type::mono.style).withHeight (textHeight)
                                   .withKerningFactor (dk::type::mono.kerning)));
    // ComboBox owns a child Label, so explicitly propagate the skin's text
    // colour here; otherwise the default black Label text disappears on the
    // near-black panel in headless snapshots and some hosts.
    label.setColour (juce::Label::textColourId, c (theme.accent));
    label.setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
}

void WavetableEditorComponent::paint (juce::Graphics& g)
{
    jassert (skin != nullptr);
    namespace dk = seoului::design;

    const auto& s = *skin;
    auto area = getLocalBounds().toFloat().reduced (dk::wave::inset);

    // Panel Glass Fill with subtle drop shadow
    g.setColour (skinColour (theme.dropShadow));
    g.fillRoundedRectangle (area.translated (0.0f, dk::wave::shadowOffsetY), dk::wave::corner);

    g.setColour (skinColour (theme.glassFill));
    g.fillRoundedRectangle (area, dk::wave::corner);

    // 1px top highlight
    juce::Path topHighlight;
    topHighlight.addRoundedRectangle (area.getX(), area.getY(), area.getWidth(), dk::button::highlightHeight, dk::button::highlightCorner);
    g.setColour (skinColour (theme.glassHighlight));
    g.fillPath (topHighlight);

    g.setColour (skinColour (theme.hairline));
    g.drawRoundedRectangle (area, dk::wave::corner, dk::stroke::hairline);

    // Vertical Korean Calligraphy "서울" Neon Glow on right side
    const auto accent = skinColour (theme.accent);
    const auto accentAlt = skinColour (theme.accentAlt);

    g.saveState();
    g.setFont (tokenFont (dk::type::calligraphy));
    const float seoulX = area.getRight() - dk::wave::calligraphyInset;
    // Neon Bloom "서울"
    g.setColour (accent.withAlpha (dk::alpha::veil));
    g.drawText (juce::String::fromUTF8 ("서"), (int) seoulX - dk::wave::calligraphyBloomOffset,
                (int) area.getY() + dk::wave::calligraphyTop,
                dk::wave::calligraphyBloomWidth, dk::wave::calligraphySize, juce::Justification::centred);
    g.drawText (juce::String::fromUTF8 ("울"), (int) seoulX - dk::wave::calligraphyBloomOffset,
                (int) area.getY() + dk::wave::calligraphySecondTop,
                dk::wave::calligraphyBloomWidth, dk::wave::calligraphySize, juce::Justification::centred);
    g.setColour (accent.withAlpha (dk::alpha::vivid));
    g.drawText (juce::String::fromUTF8 ("서"), (int) seoulX,
                (int) area.getY() + dk::wave::calligraphyTop,
                dk::wave::calligraphySize, dk::wave::calligraphySize, juce::Justification::centred);
    g.drawText (juce::String::fromUTF8 ("울"), (int) seoulX,
                (int) area.getY() + dk::wave::calligraphySecondTop,
                dk::wave::calligraphySize, dk::wave::calligraphySize, juce::Justification::centred);
    g.restoreState();

    auto wave = area.reduced (dk::wave::padX, dk::wave::padY).withTrimmedBottom (dk::wave::trimBottom).withTrimmedRight (dk::wave::trimRight);
    g.setColour (juce::Colours::white.withAlpha (dk::alpha::whisper));
    for (int x = (int) wave.getX(); x < wave.getRight(); x += dk::wave::gridStepX)
        g.drawVerticalLine (x, wave.getY(), wave.getBottom());
    for (int y = (int) wave.getY(); y < wave.getBottom(); y += dk::wave::gridStepY)
        g.drawHorizontalLine (y, wave.getX(), wave.getRight());
    g.setColour (accent.withAlpha (0.18f));
    g.drawHorizontalLine ((int) wave.getCentreY(), wave.getX(), wave.getRight());
    juce::Path p;
    const auto& frame = processor.wavetable.frames[0];
    for (int x = 0; x < wave.getWidth(); ++x)
    {
        const int i = (x * WavetableData::tableSize) / juce::jmax (1, (int) wave.getWidth());
        const float y = juce::jmap (frame[(size_t) i], -1.0f, 1.0f, wave.getBottom(), wave.getY());
        if (x == 0) p.startNewSubPath (wave.getX() + x, y); else p.lineTo (wave.getX() + x, y);
    }
    // Multi-pass neon glow for the active waveform
    for (const auto& pass : dk::wave::neonPasses)
    {
        g.setColour (accent.withAlpha (pass.second));
        g.strokePath (p, juce::PathStrokeType (pass.first));
    }
    for (int h = 1; h <= (int) dk::wave::harmonicBars; ++h)
    {
        float re = 0.0f, im = 0.0f;
        for (int i = 0; i < WavetableData::tableSize; ++i)
        {
            const float ph = juce::MathConstants<float>::twoPi * h * i / (float) WavetableData::tableSize;
            re += frame[(size_t) i] * std::cos (ph);
            im += frame[(size_t) i] * std::sin (ph);
        }
        const float mag = juce::jlimit (0.0f, 1.0f, std::sqrt (re * re + im * im) / (float) WavetableData::tableSize * 2.0f);
        const float x = wave.getX() + (h - 1) * wave.getWidth() / dk::wave::harmonicBars;
        g.setColour (accentAlt.withAlpha (dk::wave::harmonicBaseAlpha));
        g.fillRect (x, wave.getBottom() - mag * dk::wave::harmonicHeight,
                    wave.getWidth() / dk::wave::harmonicWidthDivisor, mag * dk::wave::harmonicHeight);
        g.setColour (accentAlt.withAlpha (dk::wave::harmonicTipAlpha));
        g.fillRect (x, wave.getBottom() - mag * dk::wave::harmonicHeight,
                    wave.getWidth() / dk::wave::harmonicWidthDivisor, 2.0f);
    }

    // Section header
    g.setColour (skinColour (theme.textMuted));
    g.setFont (tokenFont (dk::type::sectionTight));
    g.drawText ("WAVETABLE", (int) dk::wave::sectionX, (int) dk::wave::sectionY,
                (int) dk::wave::sectionWidth, (int) dk::wave::sectionHeight, juce::Justification::left);

    // Bottom status chips
    const char* chips[] = { "3 OSC", "16 VOICE", "POS 0.35", "UNI 8" };
    int chipX = (int) area.getX() + (int) dk::chip::leftInset;
    const int chipY = (int) area.getBottom() - (int) dk::chip::bottomGap;
    for (auto* text : chips)
    {
        juce::Rectangle<float> chipBounds ((float) chipX, (float) chipY, dk::chip::width, dk::chip::height);
        g.setColour (skinColour (theme.dropShadow));
        g.fillRoundedRectangle (chipBounds, dk::chip::corner);
        g.setColour (skinColour (theme.hairline));
        g.drawRoundedRectangle (chipBounds, dk::chip::corner, dk::stroke::hairline);
        g.setColour (accent);
        g.setFont (tokenFont (dk::type::chip));
        g.drawFittedText (text, chipBounds.toNearestInt(), juce::Justification::centred, 1);
        chipX += (int) dk::chip::gap;
    }
}

void WavetableEditorComponent::pushUndoSnapshot()
{
    undoStack.push_back (processor.wavetable.frames[0]);
    if (undoStack.size() > 32)
        undoStack.pop_front();
    redoStack.clear();
}

void WavetableEditorComponent::restoreFrame (const std::array<float, WavetableData::tableSize>& frame)
{
    processor.wavetable.frames[0] = frame;
    processor.wavetable.regenerateMipsForFrame (0);
    processor.publishWavetable();
    repaint();
}

void WavetableEditorComponent::undo()
{
    if (undoStack.empty())
        return;
    redoStack.push_back (processor.wavetable.frames[0]);
    restoreFrame (undoStack.back());
    undoStack.pop_back();
}

void WavetableEditorComponent::redo()
{
    if (redoStack.empty())
        return;
    undoStack.push_back (processor.wavetable.frames[0]);
    restoreFrame (redoStack.back());
    redoStack.pop_back();
}

void WavetableEditorComponent::mouseDown (const juce::MouseEvent& e)
{
    auto wave = getLocalBounds().toFloat().reduced (18.0f, 34.0f);
    // A click in the padding or header must not touch the wavetable: the old
    // path snapshotted undo state and then let mouseDrag clamp the position
    // onto the first or last sample, silently rewriting frame 0.
    if (! wave.contains (e.position))
        return;
    // Snapshot once per gesture so a whole stroke undoes as one step.
    pushUndoSnapshot();
    mouseDrag (e);
}
void WavetableEditorComponent::mouseDrag (const juce::MouseEvent& e)
{
    auto wave = getLocalBounds().toFloat().reduced (18.0f, 34.0f);
    // Ignore drags that stray outside the graph; the jlimit below would
    // otherwise clamp them onto an endpoint sample and keep editing.
    if (! wave.contains (e.position))
        return;
    const int i = juce::jlimit (0, WavetableData::tableSize - 1, (int) ((e.position.x - wave.getX()) / wave.getWidth() * WavetableData::tableSize));
    if (e.mods.isShiftDown())
    {
        const int harmonic = juce::jlimit (1, 16, 1 + (int) (e.position.x / (float) getWidth() * 16.0f));
        const float amount = juce::jmap (e.position.y, wave.getBottom(), wave.getY(), -1.0f, 1.0f);
        for (int n = 0; n < WavetableData::tableSize; ++n)
            processor.wavetable.frames[0][(size_t) n] += amount * 0.003f * std::sin (juce::MathConstants<float>::twoPi * harmonic * n / (float) WavetableData::tableSize);
    }
    else if (i >= 0 && i < WavetableData::tableSize)
    {
        processor.wavetable.frames[0][(size_t) i] = juce::jmap (e.position.y, wave.getBottom(), wave.getY(), -1.0f, 1.0f);
    }
    // Rebuild only frame 0's band-limited mips (the frame this editor
    // touches) so high notes stay alias-free after a live edit, without
    // paying for all 16 frames' FFTs on every mouse-drag callback.
    processor.wavetable.regenerateMipsForFrame (0);
    processor.publishWavetable();
    repaint();
}

HybridWavetableAudioProcessorEditor::HybridWavetableAudioProcessorEditor (HybridWavetableAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), wavetableEditor (p)
    , outputMeter (p)
    {
    setSize (1120, 760);
    setResizable (true, true);
    // 1120 keeps the densest knob/envelope rows inside bounds; 1140 admits
    // the 150% preset exactly.
    setResizeLimits (1120, 760, 1800, 1140);
    setWantsKeyboardFocus (true);
    setLookAndFeel (&lookAndFeel);

    title.setText ("SEOUL DSP", juce::dontSendNotification);
    title.setFont (tokenFont (seoului::design::type::display));
    addAndMakeVisible (title);
    signatureLabel.setText ("aoi yume", juce::dontSendNotification);
    signatureLabel.setFont (tokenFont (seoului::design::type::signature));
    addAndMakeVisible (signatureLabel);
    addAndMakeVisible (outputMeter);

    auto setupSection = [this] (juce::Label& label, const std::string& text)
    {
        label.setText (juce::String (text), juce::dontSendNotification);
        label.setFont (tokenFont (seoului::design::type::section));
        addAndMakeVisible (label);
    };
    setupSection (oscillatorSection, "OSCILLATORS // TRIPLE WAVETABLE");
    setupSection (filterSection, "FILTER // NON-LINEAR");
    setupSection (envelopeSection, "ENVELOPES // AMP + FILTER");

    osc1.setRange (0.0, 1.0, 0.001); osc2.setRange (0.0, 1.0, 0.001); osc3.setRange (0.0, 1.0, 0.001);
    osc1Detune.setRange (0.0, 50.0, 0.01); osc2Detune.setRange (0.0, 50.0, 0.01); osc3Detune.setRange (0.0, 50.0, 0.01);
    unisonKeyTrack.setRange (-1.0, 1.0, 0.001);
    cutoff.setRange (20.0, 20000.0, 1.0); cutoff.setSkewFactorFromMidPoint (1000.0);
    resonance.setRange (0.1, 1.0, 0.001); drive.setRange (-12.0, 24.0, 0.1);
    saturation.setRange (0.0, 1.0, 0.001); filterEnvAmount.setRange (-1.0, 1.0, 0.001); output.setRange (-60.0, 6.0, 0.1);
    // Sixteen knobs share the row, so the labels are short enough to read at
    // the 56 px cell width the minimum editor size gives them.
    osc1.setName ("Pos 1"); osc2.setName ("Pos 2"); osc3.setName ("Pos 3");
    osc1Detune.setName ("Detune 1"); osc2Detune.setName ("Detune 2"); osc3Detune.setName ("Detune 3");
    unisonKeyTrack.setName ("Key Track"); cutoff.setName ("Cutoff"); resonance.setName ("Resonance");
    drive.setName ("Filter Drive"); saturation.setName ("Saturation"); filterEnvAmount.setName ("Filter Env"); output.setName ("Output");
    velocitySense.setRange (0.0, 1.0, 0.001); glideTime.setRange (0.0, 2.0, 0.001);
    glideTime.setSkewFactorFromMidPoint (0.2); analog.setRange (0.0, 1.0, 0.001);
    velocitySense.setName ("Velocity"); glideTime.setName ("Glide"); analog.setName ("Analog");
    for (auto* s : { &osc1, &osc2, &osc3, &osc1Detune, &osc2Detune, &osc3Detune, &unisonKeyTrack, &cutoff, &resonance, &drive, &saturation, &filterEnvAmount, &output, &velocitySense, &glideTime, &analog })
    {
        s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s->setNumDecimalPlacesToDisplay (2);
        s->setTooltip (s->getName());
        addAndMakeVisible (s);
    }
    velocitySense.setTooltip ("Velocity sensitivity (0 = fixed level, 1 = fully velocity scaled)");
    glideTime.setTooltip ("Legato glide time: new notes slide in from the held pitch");
    analog.setTooltip ("Per-voice pitch variance and aperiodic drift");
    osc1.setTooltip ("Osc 1 wavetable position"); osc2.setTooltip ("Osc 2 wavetable position"); osc3.setTooltip ("Osc 3 wavetable position");
    // Double-click returns each knob to its parameter default.
    const std::pair<const char*, juce::Slider*> knobParameters[] = {
        { "osc1Pos", &osc1 }, { "osc2Pos", &osc2 }, { "osc3Pos", &osc3 },
        { "osc1Detune", &osc1Detune }, { "osc2Detune", &osc2Detune }, { "osc3Detune", &osc3Detune },
        { "unisonKeyTrack", &unisonKeyTrack }, { "cutoff", &cutoff }, { "resonance", &resonance },
        { "filterDrive", &drive }, { "saturation", &saturation },
        { "filterEnvAmount", &filterEnvAmount }, { "output", &output },
        { "velocitySense", &velocitySense }, { "glideTime", &glideTime }, { "analog", &analog } };
    for (const auto& entry : knobParameters)
        if (auto* p = processor.parameters.getParameter (entry.first))
            entry.second->setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    addAndMakeVisible (filterType);
    filterType.addItemList ({ "Low-pass", "High-pass", "Band-pass" }, 1);
    filterType.setTooltip ("Filter type");
    addAndMakeVisible (slope);
    // Same four labels as the parameter: the combo and the DSP now agree.
    slope.addItemList ({ "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct" }, 1);
    slope.setTooltip ("Filter slope");
    // Item text is display-only; the attachment maps indices, so the "L1/L2"
    // prefix keeps the two shape combos distinguishable in the combo column.
    lfo1Shape.addItemList ({ "L1 Sine", "L1 Tri", "L1 Saw", "L1 Sqr", "L1 S&H" }, 1);
    lfo1Shape.setTooltip ("LFO 1 shape");
    lfo2Shape.addItemList ({ "L2 Sine", "L2 Tri", "L2 Saw", "L2 Sqr", "L2 S&H" }, 1);
    lfo2Shape.setTooltip ("LFO 2 shape");
    addAndMakeVisible (lfo1Shape);
    addAndMakeVisible (lfo2Shape);
    addAndMakeVisible (wavetableEditor);

    midiLearnParameter.addItemList (processor.getMidiLearnTargets(), 1);
    midiLearnParameter.setSelectedItemIndex (0, juce::dontSendNotification);
    midiLearnParameter.setTooltip ("Choose a parameter for MIDI CC learn");
    addAndMakeVisible (midiLearnParameter);
    addAndMakeVisible (midiLearnButton);
    midiLearnButton.setTooltip ("Listen for the next MIDI CC");
    midiLearnButton.onClick = [this] { processor.beginMidiLearn (midiLearnParameter.getSelectedItemIndex()); };

    factoryPresetLabel.setText ("FACTORY // RANDOM BANK", juce::dontSendNotification);
    factoryPresetLabel.setFont (tokenFont (seoului::design::type::caption));
    addAndMakeVisible (factoryPresetLabel);
    factoryPresetMenu.addItemList (processor.getFactoryPresetNames(), 1);
    factoryPresetMenu.setTextWhenNothingSelected ("SELECT FACTORY PRESET");
    factoryPresetMenu.setTooltip ("Apply one of the 11 built-in presets");
    factoryPresetMenu.onChange = [this] { processor.applyFactoryPreset (factoryPresetMenu.getSelectedItemIndex()); };
    addAndMakeVisible (factoryPresetMenu);
    presetPrevButton.setTooltip ("Previous factory preset");
    presetPrevButton.onClick = [this] { applyFactoryPresetStep (-1); };
    presetNextButton.setTooltip ("Next factory preset");
    presetNextButton.onClick = [this] { applyFactoryPresetStep (1); };
    addAndMakeVisible (presetPrevButton);
    addAndMakeVisible (presetNextButton);
    abButton.setTooltip ("A/B compare: toggles between two parameter snapshots (not saved)");
    abButton.onClick = [this] { toggleAB(); };
    addAndMakeVisible (abButton);

    // Two-step selector: bank (A skins / B layouts / C curated), then one of
    // its 30 types. uiType stays a single persisted 0..89 value.
    uiTypeLabel.setText ("UI TYPE", juce::dontSendNotification);
    uiTypeLabel.setFont (tokenFont (seoului::design::type::caption));
    addAndMakeVisible (uiTypeLabel);
    uiBankMenu.setName ("uiTypeBank");
    uiBankMenu.addItemList ({ "A // Skins", "B // Layouts", "C // Curated" }, 1);
    uiBankMenu.setTooltip ("UI type bank: 30 skins, 30 layouts, or 30 curated pairings");
    uiBankMenu.onChange = [this] { applyUiType (uiBankMenu.getSelectedItemIndex() * 30 + uiType % 30); };
    addAndMakeVisible (uiBankMenu);
    uiTypeMenu.setName ("uiTypeItem");
    uiTypeMenu.setTooltip ("Select one of the 30 types in the chosen bank (saved with the session)");
    uiTypeMenu.onChange = [this]
    {
        applyUiType (juce::jmax (0, uiBankMenu.getSelectedItemIndex()) * 30 + uiTypeMenu.getSelectedItemIndex());
    };
    addAndMakeVisible (uiTypeMenu);

    const char* envelopeNames[] = { "Amp Attack", "Amp Decay", "Amp Sustain", "Amp Release", "Filter Attack", "Filter Decay", "Filter Sustain", "Filter Release" };
    const char* envelopeIDs[] = { "ampAttack", "ampDecay", "ampSustain", "ampRelease", "filterAttack", "filterDecay", "filterSustain", "filterRelease" };
    for (size_t i = 0; i < envelopeSliders.size(); ++i)
    {
        auto& s = envelopeSliders[i];
        s.setName (envelopeNames[i]);
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        const bool sustain = (i == 2 || i == 6);
        s.setRange (sustain ? 0.0 : 0.001, sustain ? 1.0 : 10.0, 0.001);
        if (! sustain) s.setSkewFactorFromMidPoint (0.25);
        s.setNumDecimalPlacesToDisplay (2);
        s.setTooltip (envelopeNames[i]);
        if (auto* p = processor.parameters.getParameter (envelopeIDs[i]))
            s.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        addAndMakeVisible (s);
        envelopeAttachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, envelopeIDs[i], s);
    }

    valuesButton.setTooltip ("Pin knob values on screen instead of only while dragging");
    valuesButton.setClickingTogglesState (true);
    valuesButton.onClick = [this]
    {
        lookAndFeel.setAlwaysShowValues (valuesButton.getToggleState());
        sendLookAndFeelChange();
        repaint();
    };
    addAndMakeVisible (valuesButton);
    undoButton.setTooltip ("Undo the last wavetable edit stroke");
    undoButton.onClick = [this] { wavetableEditor.undo(); };
    addAndMakeVisible (undoButton);
    redoButton.setTooltip ("Redo the last undone wavetable edit");
    redoButton.onClick = [this] { wavetableEditor.redo(); };
    addAndMakeVisible (redoButton);
    scaleMenu.addItemList ({ "100%", "125%", "150%" }, 1);
    scaleMenu.setSelectedItemIndex (0, juce::dontSendNotification);
    scaleMenu.setTooltip ("Editor size preset (free resize is also enabled)");
    scaleMenu.onChange = [this]
    {
        const float scale = scaleMenu.getSelectedItemIndex() == 1 ? 1.25f
                          : scaleMenu.getSelectedItemIndex() == 2 ? 1.5f : 1.0f;
        setSize ((int) (1120.0f * scale), (int) (760.0f * scale));
    };
    addAndMakeVisible (scaleMenu);

    addAndMakeVisible (loadButton);
    loadButton.setTooltip ("Import WAV, AIFF, M4A, CAF, MP3, FLAC or OGG");
    loadButton.onClick = [safeThis = juce::Component::SafePointer<HybridWavetableAudioProcessorEditor> (this)]
    {
        auto chooser = std::make_shared<juce::FileChooser> ("Load audio", juce::File(), "*");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis, chooser] (const juce::FileChooser& c)
                              {
                                  if (safeThis == nullptr)
                                      return;
                                  if (c.getResult().existsAsFile())
                                      safeThis->processor.loadAudioFile (c.getResult());
                              });
    };
    addAndMakeVisible (presetButton);
    presetButton.onClick = [safeThis = juce::Component::SafePointer<HybridWavetableAudioProcessorEditor> (this)]
    {
        auto chooser = std::make_shared<juce::FileChooser> ("Save preset", juce::File(), "*.preset");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis, chooser] (const juce::FileChooser& c)
                              {
                                  if (safeThis == nullptr)
                                      return;
                                  if (c.getResult() != juce::File())
                                  {
                                      juce::MemoryBlock d;
                                      safeThis->processor.getStateInformation (d);
                                      c.getResult().replaceWithData (d.getData(), d.getSize());
                                  }
                              });
    };
    addAndMakeVisible (loadPresetButton);
    // The editor can be destroyed while a modal file browser is still open,
    // so the async callbacks reach the editor through a SafePointer instead
    // of a raw `this` capture.
    loadPresetButton.onClick = [safeThis = juce::Component::SafePointer<HybridWavetableAudioProcessorEditor> (this)]
    {
        auto chooser = std::make_shared<juce::FileChooser> ("Load preset", juce::File(), "*.preset");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis, chooser] (const juce::FileChooser& c)
                              {
                                  if (safeThis == nullptr)
                                      return;
                                  if (c.getResult().existsAsFile())
                                  {
                                      juce::MemoryBlock d;
                                      c.getResult().loadFileAsData (d);
                                      safeThis->processor.setStateInformation (d.getData(), (int) d.getSize());
                                  }
                              });
    };

    a1 = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "osc1Pos", osc1);
    a2 = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "osc2Pos", osc2);
    a3 = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "osc3Pos", osc3);
    ad1 = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "osc1Detune", osc1Detune);
    ad2 = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "osc2Detune", osc2Detune);
    ad3 = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "osc3Detune", osc3Detune);
    akt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "unisonKeyTrack", unisonKeyTrack);
    ac = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "cutoff", cutoff);
    ar = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "resonance", resonance);
    ad = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "filterDrive", drive);
    as = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "saturation", saturation);
    afe = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "filterEnvAmount", filterEnvAmount);
    ao = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "output", output);
    at = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.parameters, "filterType", filterType);
    asl = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.parameters, "filterSlope", slope);
    avs = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "velocitySense", velocitySense);
    agl = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "glideTime", glideTime);
    aan = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "analog", analog);
    alfo1 = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.parameters, "lfo1Shape", lfo1Shape);
    alfo2 = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.parameters, "lfo2Shape", lfo2Shape);

    // Component IDs name the parameter each control drives, which lets the
    // smoke test prove that every parameter has a control in the editor.
    const std::pair<juce::Component*, const char*> controlIDs[] = {
        { &osc1, "osc1Pos" }, { &osc2, "osc2Pos" }, { &osc3, "osc3Pos" },
        { &osc1Detune, "osc1Detune" }, { &osc2Detune, "osc2Detune" }, { &osc3Detune, "osc3Detune" },
        { &unisonKeyTrack, "unisonKeyTrack" }, { &cutoff, "cutoff" }, { &resonance, "resonance" },
        { &drive, "filterDrive" }, { &saturation, "saturation" }, { &filterEnvAmount, "filterEnvAmount" },
        { &output, "output" }, { &velocitySense, "velocitySense" }, { &glideTime, "glideTime" }, { &analog, "analog" },
        { &filterType, "filterType" }, { &slope, "filterSlope" }, { &lfo1Shape, "lfo1Shape" }, { &lfo2Shape, "lfo2Shape" } };
    for (const auto& entry : controlIDs)
        entry.first->setComponentID (entry.second);
    for (size_t i = 0; i < envelopeSliders.size(); ++i)
    {
        envelopeSliders[i].setComponentID (envelopeIDs[i]);
        envelopeSliders[i].getProperties().set ("seoulPage", 0);
    }
    lfo1Shape.getProperties().set ("seoulPage", 2);
    lfo2Shape.getProperties().set ("seoulPage", 2);

    // Saturation oversampling joins the filter combo column.
    bindPageCombo (saturationQuality, -1, "saturationQuality", { "Sat Eco", "Sat Normal", "Sat High*" },
                   "Saturation oversampling quality (*the deprecated High setting renders as Normal)");

    // OSC page: per-oscillator level, pitch, unison count and stereo spread.
    const char* const oscSuffix[] = { "Level", "Tune", "Unison", "Spread" };
    const char* const oscTips[] = { "level", "pitch in semitones (drag snaps to semitones; hold Shift for fine)",
                                    "unison voice count", "stereo spread of the unison voices" };
    for (int osc = 0; osc < 3; ++osc)
        for (int k = 0; k < 4; ++k)
        {
            const auto number = juce::String (osc + 1);
            auto& knob = oscPageKnobs[(size_t) (osc * 4 + k)];
            bindPageSlider (knob, 1, "osc" + number + oscSuffix[k], juce::String (oscSuffix[k]) + " " + number,
                            "Osc " + number + " " + oscTips[k]);
            if (k == 1 || k == 2)
                knob.setDragSnap (1.0); // whole semitones / whole voices
        }

    // MOD page: LFO rate and depth (shape and destination combos in the strip),
    // slow pitch drift and random start phase.
    bindPageSlider (modPageKnobs[0], 2, "lfo1Rate", "L1 Rate", "LFO 1 rate");
    bindPageSlider (modPageKnobs[1], 2, "lfo1Depth", "L1 Depth", "LFO 1 depth (0 = off)");
    bindPageSlider (modPageKnobs[2], 2, "lfo2Rate", "L2 Rate", "LFO 2 rate");
    bindPageSlider (modPageKnobs[3], 2, "lfo2Depth", "L2 Depth", "LFO 2 depth (0 = off)");
    bindPageSlider (modPageKnobs[4], 2, "driftRate", "Drift Rate", "Slow pitch drift rate");
    bindPageSlider (modPageKnobs[5], 2, "driftDepth", "Drift", "Slow pitch drift depth (0 = off)");
    bindPageSlider (modPageKnobs[6], 2, "randomPhase", "Rnd Phase", "Random oscillator start phase per note");
    bindPageCombo (lfo1Destination, 2, "lfo1Destination", { "L1 > Pitch", "L1 > Cutoff", "L1 > Wavetable" }, "LFO 1 destination");
    bindPageCombo (lfo2Destination, 2, "lfo2Destination", { "L2 > Pitch", "L2 > Cutoff", "L2 > Wavetable" }, "LFO 2 destination");

    // FX page.
    bindPageSlider (fxPageKnobs[0], 3, "delayTime", "Delay", "Delay time");
    bindPageSlider (fxPageKnobs[1], 3, "delayFeedback", "Feedback", "Delay feedback");
    bindPageSlider (fxPageKnobs[2], 3, "delayMix", "Dly Mix", "Delay wet mix (0 = off)");
    bindPageSlider (fxPageKnobs[3], 3, "reverbSize", "Size", "Reverb size");
    bindPageSlider (fxPageKnobs[4], 3, "reverbDamping", "Damping", "Reverb high-frequency damping");
    bindPageSlider (fxPageKnobs[5], 3, "reverbMix", "Rev Mix", "Reverb wet mix (0 = off)");
    bindPageSlider (fxPageKnobs[6], 3, "masterWidth", "Width", "Master stereo width (100% = unchanged)");

    // ARP page.
    arpEnabledButton.setClickingTogglesState (true);
    arpEnabledButton.setComponentID ("arpEnabled");
    arpEnabledButton.setTooltip ("Arpeggiator on/off");
    arpEnabledButton.getProperties().set ("seoulPage", 4);
    addChildComponent (arpEnabledButton);
    arpEnabledButton.onStateChange = [this]
    {
        const juce::String text = arpEnabledButton.getToggleState() ? "Arp On" : "Arp Off";
        if (arpEnabledButton.getButtonText() != text)
            arpEnabledButton.setButtonText (text);
    };
    arpEnabledAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.parameters, "arpEnabled", arpEnabledButton);
    arpEnabledButton.onStateChange();
    bindPageCombo (arpPattern, 4, "arpPattern", { "Pattern: Up", "Pattern: Down", "Pattern: Up/Down", "Pattern: Random" },
                   "Arpeggiator note order");
    bindPageSlider (arpPageKnobs[0], 4, "arpRate", "Rate", "Arpeggiator steps per second");
    bindPageSlider (arpPageKnobs[1], 4, "arpGate", "Gate", "Arpeggiator note length as a share of each step");

    const char* const pageNames[pageCount] = { "Env", "Osc", "Mod", "FX", "Arp" };
    const char* const pageTips[pageCount] = { "Amp and filter envelopes", "Per-oscillator level, tune, unison and spread",
                                              "LFOs, drift and random phase", "Delay, reverb and stereo width", "Arpeggiator" };
    for (int i = 0; i < pageCount; ++i)
    {
        auto& tab = pageTabs[(size_t) i];
        tab.setButtonText (pageNames[i]);
        tab.setTooltip (pageTips[i]);
        tab.setClickingTogglesState (true);
        tab.setRadioGroupId (0x5e0a);
        tab.setComponentID ("pageTab" + juce::String (i));
        tab.getProperties().set ("seoulPageTab", i);
        tab.onClick = [this, i] { setActivePage (i); };
        addAndMakeVisible (tab);
    }
    setActivePage (0);

    applyUiType (processor.getUiType());
}

HybridWavetableAudioProcessorEditor::~HybridWavetableAudioProcessorEditor() { setLookAndFeel (nullptr); }

void HybridWavetableAudioProcessorEditor::populateUiTypeItems (int bank)
{
    uiTypeMenu.clear (juce::dontSendNotification);
    for (int i = 0; i < 30; ++i)
    {
        const juce::String name = bank == 0 ? juce::String (seoului::skins()[(size_t) i].name)
                                : bank == 1 ? juce::String (seoului::layouts()[(size_t) i].name)
                                            : juce::String (seoului::combined()[(size_t) i].name);
        uiTypeMenu.addItem (name, i + 1);
    }
    uiTypeBank = bank;
}

void HybridWavetableAudioProcessorEditor::applyFactoryPresetStep (int step)
{
    const int count = processor.getFactoryPresetNames().size();
    const int current = factoryPresetMenu.getSelectedItemIndex();
    // Wrap through the bank; nothing selected starts at the first preset.
    const int next = current < 0 ? 0 : (current + step + count) % count;
    factoryPresetMenu.setSelectedItemIndex (next, juce::sendNotification);
}

void HybridWavetableAudioProcessorEditor::toggleAB()
{
    auto& leaving = showingB ? presetB : presetA;
    auto& arriving = showingB ? presetA : presetB;
    leaving = processor.parameters.copyState();
    if (! arriving.isValid())
        arriving = leaving.createCopy(); // first toggle: B starts as a copy of A
    processor.parameters.replaceState (arriving.createCopy());
    showingB = ! showingB;
    abButton.setButtonText (showingB ? "B" : "A");
}

void HybridWavetableAudioProcessorEditor::applyUiType (int type)
{
    uiType = seoului::clampType (type);
    const int bank = uiType / 30;
    uiBankMenu.setSelectedItemIndex (bank, juce::dontSendNotification);
    if (uiTypeBank != bank)
        populateUiTypeItems (bank);
    // Keep the selector text in sync even when the change arrives from state
    // restoration or offline snapshot tooling rather than the combo itself.
    uiTypeMenu.setSelectedItemIndex (uiType - bank * 30, juce::dontSendNotification);
    // Persist through the processor so the selection survives session save.
    processor.setUiType (uiType);
    activeSkin = &seoului::skins()[(size_t) seoului::skinIndexForType (uiType)];
    activeTheme = seoului::design::themeFor (*activeSkin);
    activeLayout = seoului::layouts()[(size_t) seoului::layoutIndexForType (uiType)];
    lookAndFeel.setSkin (*activeSkin);
    // setLookAndFeel with the same instance does not broadcast, so nudge
    // children (combo-box labels in particular) to re-read the new colours.
    sendLookAndFeelChange();
    wavetableEditor.setSkin (*activeSkin);
    outputMeter.setTheme (activeTheme);
    // The wordmark face is a skin token: each skin declares the family and
    // size its title is set in.
    title.setFont (tokenFont (seoului::design::displaySpec (activeTheme)));
    title.setColour (juce::Label::textColourId, skinColour (activeTheme.text));
    // Section headers take the skin's own interface family, so a skin that
    // declares a monospace or geometric face carries it through the panel
    // typography. The brand wordmark above keeps its own face.
    const auto sectionFont = tokenFont (seoului::design::type::FontSpec (
        activeTheme.uiFamily != nullptr ? activeTheme.uiFamily : nullptr,
        seoului::design::type::section.style,
        seoului::design::type::section.height,
        seoului::design::type::section.kerning));
    oscillatorSection.setFont (sectionFont);
    filterSection.setFont (sectionFont);
    envelopeSection.setFont (sectionFont);
    signatureLabel.setColour (juce::Label::textColourId, skinColour (activeTheme.accentAlt));
    oscillatorSection.setColour (juce::Label::textColourId, skinColour (activeTheme.accent));
    filterSection.setColour (juce::Label::textColourId, skinColour (activeTheme.accentAlt));
    envelopeSection.setColour (juce::Label::textColourId, skinColour (activeTheme.accentAlt));
    factoryPresetLabel.setColour (juce::Label::textColourId, skinColour (activeTheme.accent));
    uiTypeLabel.setColour (juce::Label::textColourId, skinColour (activeTheme.accentAlt));
    resized();
    repaint();
}

void HybridWavetableAudioProcessorEditor::paint (juce::Graphics& g)
{
    namespace dk = seoului::design;

    const int w = getWidth();
    const int h = getHeight();
    const auto& s = *activeSkin;
    const auto bgTop = skinColour (activeTheme.backgroundTop);
    const auto bgBottom = skinColour (activeTheme.backgroundBottom);
    const auto accent = skinColour (activeTheme.accent);
    const auto accentAlt = skinColour (activeTheme.accentAlt);
    const auto panelColour = skinColour (activeTheme.panel);
    const auto lineColour = skinColour (activeTheme.panelLine);

    juce::ColourGradient sky (bgTop, 0.0f, 0.0f, bgBottom, 0.0f, (float) h, false);
    g.setGradientFill (sky);
    g.fillRect (getLocalBounds());

    switch (activeTheme.decoration)
    {
        case 0: // Seoul skyline with window lights, river line and N Tower mast
        {
            const float horizon = (float) h - 18.0f;
            const int buildingHeights[] = { 48, 84, 58, 112, 72, 96, 42, 76, 126, 64, 88, 54, 104, 68 };
            const int buildingWidths[] = { 44, 56, 38, 62, 48, 52, 34, 58, 68, 42, 50, 36, 60, 46 };
            int buildingX = -18;
            for (int i = 0; i < 14; ++i)
            {
                const int buildingY = (int) horizon - buildingHeights[i];
                g.setColour (lineColour.withAlpha (0.55f));
                g.fillRect (buildingX, buildingY, buildingWidths[i], buildingHeights[i]);
                for (int wy = buildingY + 12; wy < (int) horizon - 8; wy += 14)
                    for (int wx = buildingX + 8; wx < buildingX + buildingWidths[i] - 5; wx += 14)
                        if (((i * 5 + wy + wx) % 7) < 3)
                        {
                            const auto light = ((i + wy / 14) % 4 == 0) ? accentAlt : accent;
                            g.setColour (light.withAlpha (0.42f));
                            g.fillRect (wx, wy, 5, 2);
                        }
                buildingX += buildingWidths[i] - 2;
            }
            const float towerX = w * 0.79f;
            g.setColour (accent.withAlpha (0.5f));
            g.drawLine (towerX, horizon - 126.0f, towerX, horizon - 20.0f, 1.4f);
            g.fillEllipse (towerX - 15.0f, horizon - 91.0f, 30.0f, 10.0f);
            g.drawLine (towerX, horizon - 126.0f, towerX, horizon - 141.0f, 1.0f);
            g.setColour (accentAlt.withAlpha (0.4f));
            g.drawHorizontalLine ((int) horizon - 12, 0.0f, (float) w);
            break;
        }
        case 1: // drafting grid
        {
            g.setColour (lineColour.withAlpha (0.2f));
            for (int x = 0; x < w; x += 24) g.drawVerticalLine (x, 0.0f, (float) h);
            for (int y = 0; y < h; y += 24) g.drawHorizontalLine (y, 0.0f, (float) w);
            break;
        }
        case 2: // CRT scanlines
        {
            g.setColour (lineColour.withAlpha (0.16f));
            for (int y = 0; y < h; y += 4) g.drawHorizontalLine (y, 0.0f, (float) w);
            break;
        }
        case 3: // aurora bands
        {
            for (int band = 0; band < 3; ++band)
            {
                juce::Path bandPath;
                const float baseY = h * (0.18f + 0.16f * (float) band);
                const float amplitude = 26.0f + 12.0f * (float) band;
                bandPath.startNewSubPath (0.0f, baseY);
                for (int x = 0; x <= w; x += 40)
                    bandPath.lineTo ((float) x, baseY + amplitude * std::sin ((float) x * 0.011f + (float) band * 1.7f));
                bandPath.lineTo ((float) w, 0.0f);
                bandPath.lineTo (0.0f, 0.0f);
                bandPath.closeSubPath();
                g.setColour ((band % 2 == 0 ? accent : accentAlt).withAlpha (dk::alpha::whisper));
                g.fillPath (bandPath);
            }
            break;
        }
        default: // minimal: soft vignette only
        {
            g.setColour (bgBottom.withAlpha (dk::alpha::muted));
            g.drawEllipse ((float) w * 0.5f - 260.0f, (float) h * 0.5f - 260.0f, 520.0f, 520.0f, 60.0f);
            break;
        }
    }

    auto panelBox = [&g, panelColour, lineColour] (juce::Rectangle<float> r, juce::Colour accentColour)
    {
        g.setColour (panelColour.withAlpha (dk::panel::fillAlpha));
        g.fillRoundedRectangle (r, dk::panel::corner);
        g.setColour (lineColour);
        g.drawRoundedRectangle (r, dk::panel::corner, dk::stroke::hairline);
        g.setColour (accentColour.withAlpha (dk::panel::accentBarAlpha));
        g.fillRect (r.getX(), r.getY(), dk::panel::accentBarWidth, r.getHeight());
        g.setColour (accentColour.withAlpha (dk::panel::ruleAlpha));
        g.fillRect (r.getX() + dk::panel::ruleInsetX, r.getY(),
                    juce::jmin (dk::panel::ruleMaxWidth, r.getWidth() - dk::panel::ruleRightInset),
                    dk::panel::ruleHeight);
    };
    // Panels frame the geometry resized() produced, so every skeleton (not
    // only the stack layout these used to be hard-coded for) gets backgrounds
    // behind its own wave, knob and page areas.
    const juce::Colour panelAccents[] = { accent, accentAlt, accentAlt };
    for (size_t i = 0; i < panelRects.size(); ++i)
        if (! panelRects[i].isEmpty())
            panelBox (panelRects[i], panelAccents[i]);
    g.setColour (accent.withAlpha (dk::panel::dividerAlpha));
    g.fillRect (dk::grid::dividerInsetX, (float) dk::grid::dividerY, (float) w - dk::grid::dividerInsetX * 2.0f, 1.0f);
}

void HybridWavetableAudioProcessorEditor::resized()
{
    const int w = getWidth();
    const int h = getHeight();
    const auto& layout = activeLayout;
    const int skeleton = layout.skeleton;
    const int density = layout.density;
    // Title block: the display wordmark on top, the signature line directly
    // under it. They used to overlap by 6 px and the signature sat on the
    // bottom of the wordmark's bounds; the utility strip starts at y = 70, so
    // the pair has 10..66 to share.
    // Title block: the wordmark owns y 6..40, the signature line y 44..66, and
    // the edit-utility strip starts at y 70, so each row keeps a 4 px gutter
    // instead of the 6 px overlap the old (28,12,250,42) / (154,48,...) pair had.
    title.setBounds (28, 6, 250, 34);
    signatureLabel.setBounds (28, 44, 150, 22);

    const bool compact = w < 1120;
    // Dense layouts used to squeeze controls to 3 px apart, which reads as a
    // single broken widget. Four pixels is the floor for every gutter.
    const int gap = juce::jmax (4, 6 - density);
    const int rowHeight = juce::jmax (26, 30 - density * 2);
    // Fixed corner placement, independent of the skeleton/density layout.
    outputMeter.setBounds (292, 30, 132, rowHeight);
    // Edit-utility strip in the free band under the signature label.
    valuesButton.setBounds (20, 70, 56, 18);
    undoButton.setBounds (82, 70, 50, 18);
    redoButton.setBounds (136, 70, 50, 18);
    abButton.setBounds (192, 70, 34, 18);
    scaleMenu.setBounds (232, 70, 84, 18);
    // File/preset actions live on the utility strip: at the minimum width the
    // top row ended past the right edge and these three were unreachable.
    loadButton.setBounds (322, 70, 86, 20);
    presetButton.setBounds (412, 70, 92, 20);
    loadPresetButton.setBounds (508, 70, 92, 20);

    // Top tool row: preset / midi learn / audio / UI type selector.
    int topX = compact ? 420 : 430;
    const int factoryWidth = compact ? 160 : 180;
    const int midiWidth = 120;
    const int learnWidth = compact ? 70 : 80;
    const int typeWidth = juce::jmax (150, (compact ? 210 : 250) - density * 8);
    int x = topX;
    // The stepper buttons flank the preset menu with a 4 px gutter; they used
    // to butt straight against it, which read as one broken control.
    presetPrevButton.setBounds (x, 28, 26, rowHeight);
    factoryPresetMenu.setBounds (x + 30, 28, factoryWidth - 58, rowHeight);
    presetNextButton.setBounds (x + factoryWidth - 24, 28, 24, rowHeight);
    x += factoryWidth + gap;
    const int bankWidth = juce::jmin (92, typeWidth / 2);
    uiBankMenu.setBounds (x, 28, bankWidth, rowHeight);
    uiTypeMenu.setBounds (x + bankWidth + 4, 28, typeWidth - bankWidth - 4, rowHeight);
    x += typeWidth + gap;
    midiLearnParameter.setBounds (x, 28, midiWidth, rowHeight);
    x += midiWidth + gap;
    midiLearnButton.setBounds (x, 28, learnWidth, rowHeight);
    factoryPresetLabel.setBounds (topX, 7, factoryWidth, 16);
    uiTypeLabel.setBounds (topX + factoryWidth + gap, 7, typeWidth, 16);

    // Content geometry scales with density; skeletons rearrange the panels
    // while keeping the same controls visible and usable everywhere.
    const int contentTop = 92;
    const int contentBottom = h - 16;
    const int contentHeight = contentBottom - contentTop;
    const bool sideLayout = (skeleton == 1 || skeleton == 4); // sidecar / rail
    const int waveHeight = sideLayout ? contentHeight : juce::jmax (170, 232 - density * 10);
    const int waveWidth = sideLayout ? juce::jmax (300, (int) (w * (skeleton == 4 ? 0.26f : 0.34f)) - 40) : w - 40;
    const int controlsWidth = sideLayout ? w - waveWidth - 20 : w;

    wavetableEditor.setBounds (20, contentTop, waveWidth, waveHeight);

    // Every skeleton leaves this gap between the bottom of the knob band and the
    // page area, so the page header row never sits on the knob value row (the
    // old envelope title overlapped it in the stack, twin and stage layouts).
    constexpr int pageHeaderGap = 40;

    if (sideLayout)
    {
        // Wave editor lives on the left rail; knobs and the page area flow right.
        const int rightX = 20 + waveWidth + 10;
        // Both headers share the strip above the knob rows: the oscillator
        // header keeps the left half so it cannot run under the filter header.
        const int headerWidth = juce::jmax (120, (controlsWidth - 20) / 2);
        oscillatorSection.setBounds (rightX + 10, contentTop, headerWidth, 20);
        filterSection.setBounds (rightX + 10 + headerWidth, contentTop,
                                 juce::jmax (120, controlsWidth - 20 - headerWidth), 20);
        const int knobY = contentTop + 24;
        // Sixteen knobs in two rows of eight; the combo column sits beside the
        // first row so every control stays inside the rail.
        const int knobWidth = juce::jmax (56, (controlsWidth - 210) / 8);
        auto placeKnobRow = [knobWidth, rightX, knobY] (juce::Slider& s, int index)
        { s.setBounds (rightX + 20 + (index % 8) * knobWidth, knobY + (index / 8) * 140, knobWidth - 5, 132); };
        placeKnobRow (osc1, 0); placeKnobRow (osc2, 1); placeKnobRow (osc3, 2);
        placeKnobRow (osc1Detune, 3); placeKnobRow (osc2Detune, 4); placeKnobRow (osc3Detune, 5);
        placeKnobRow (unisonKeyTrack, 6); placeKnobRow (cutoff, 7); placeKnobRow (resonance, 8);
        placeKnobRow (drive, 9); placeKnobRow (saturation, 10); placeKnobRow (filterEnvAmount, 11); placeKnobRow (output, 12);
        placeKnobRow (velocitySense, 13); placeKnobRow (glideTime, 14); placeKnobRow (analog, 15);
        const int comboX = rightX + 20 + 8 * knobWidth + 6;
        filterType.setBounds (comboX, knobY + 6, 150, 26);
        slope.setBounds (comboX, knobY + 36, 150, 26);
        saturationQuality.setBounds (comboX, knobY + 66, 150, 26);
        const int envY = knobY + 140 + 132 + pageHeaderGap;
        const int envCell = juce::jmax (86, (controlsWidth - 60) / 8);
        pageArea = { rightX + 20, envY, 8 * envCell - 5, contentBottom - envY - 6 };
    }
    else if (skeleton == 2) // twin: wave and knobs share vertical halves
    {
        const int halfHeight = (contentHeight - 16) / 2;
        wavetableEditor.setBounds (20, contentTop, w - 40, halfHeight);
        const int lowerTop = contentTop + halfHeight + 16;
        const int knobY = lowerTop + 20;
        const int knobWidth = juce::jmax (56, (w - 220) / 16);
        const int knobHeight = juce::jmin (120, halfHeight - 30);
        auto placeKnobRow = [knobY, knobWidth, knobHeight] (juce::Slider& s, int index) { s.setBounds (30 + index * knobWidth, knobY, knobWidth - 5, knobHeight); };
        placeKnobRow (osc1, 0); placeKnobRow (osc2, 1); placeKnobRow (osc3, 2);
        placeKnobRow (osc1Detune, 3); placeKnobRow (osc2Detune, 4); placeKnobRow (osc3Detune, 5);
        placeKnobRow (unisonKeyTrack, 6); placeKnobRow (cutoff, 7); placeKnobRow (resonance, 8);
        placeKnobRow (drive, 9); placeKnobRow (saturation, 10); placeKnobRow (filterEnvAmount, 11); placeKnobRow (output, 12);
        placeKnobRow (velocitySense, 13); placeKnobRow (glideTime, 14); placeKnobRow (analog, 15);
        const int filterX = 30 + 16 * knobWidth + 6;
        const bool filterFits = filterX + 150 < w - 20;
        filterType.setBounds (filterFits ? filterX : w - 170, knobY + 8, 150, 26);
        slope.setBounds (filterFits ? filterX : w - 170, knobY + 38, 150, 26);
        saturationQuality.setBounds (filterFits ? filterX : w - 170, knobY + 68, 150, 26);
        oscillatorSection.setBounds (30, lowerTop, 340, 20);
        // The filter header starts over its first knob (cutoff).
        filterSection.setBounds (30 + 7 * knobWidth, lowerTop, w - 60 - 7 * knobWidth, 20);
        const int envY = knobY + knobHeight + pageHeaderGap;
        const int envCell = juce::jmax (86, (w - 60) / 8);
        pageArea = { 30, envY, 8 * envCell - 5, contentBottom - envY - 4 };
    }
    else if (skeleton == 3) // stage: large wave, knobs underneath in one band
    {
        // The page area gets a real share of the height; it used to be left
        // with about 44 px, too small for the envelope knobs.
        const int pageHeight = juce::jmax (150, contentHeight / 4);
        const int knobHeight = 128;
        const int knobY = contentBottom - 2 - pageHeight - pageHeaderGap - knobHeight;
        wavetableEditor.setBounds (20, contentTop, w - 40, knobY - 24 - contentTop - gap);
        const int knobWidth = juce::jmax (54, (w - 210) / 16);
        auto placeKnobRow = [knobY, knobWidth] (juce::Slider& s, int index) { s.setBounds (34 + index * knobWidth, knobY, knobWidth - 5, knobHeight); };
        placeKnobRow (osc1, 0); placeKnobRow (osc2, 1); placeKnobRow (osc3, 2);
        placeKnobRow (osc1Detune, 3); placeKnobRow (osc2Detune, 4); placeKnobRow (osc3Detune, 5);
        placeKnobRow (unisonKeyTrack, 6); placeKnobRow (cutoff, 7); placeKnobRow (resonance, 8);
        placeKnobRow (drive, 9); placeKnobRow (saturation, 10); placeKnobRow (filterEnvAmount, 11); placeKnobRow (output, 12);
        placeKnobRow (velocitySense, 13); placeKnobRow (glideTime, 14); placeKnobRow (analog, 15);
        const int filterX = 34 + 16 * knobWidth + 4;
        const bool filterFits = filterX + 150 <= w - 20;
        filterType.setBounds (filterFits ? filterX : w - 170, knobY + 6, 150, 26);
        slope.setBounds (filterFits ? filterX : w - 170, knobY + 36, 150, 26);
        saturationQuality.setBounds (filterFits ? filterX : w - 170, knobY + 66, 150, 26);
        oscillatorSection.setBounds (34, knobY - 24, 340, 20);
        filterSection.setBounds (34 + 7 * knobWidth, knobY - 24, w - 68 - 7 * knobWidth, 20);
        const int envY = knobY + knobHeight + pageHeaderGap;
        const int envCell = juce::jmax (82, (w - 60) / 8);
        pageArea = { 34, envY, 8 * envCell - 5, contentBottom - envY - 2 };
    }
    else if (skeleton == 5) // grid: knob grid column on the right, page area left
    {
        wavetableEditor.setBounds (20, contentTop, w - 320 - gap, juce::jmax (170, contentHeight * 2 / 5));
        const int gridX = w - 300;
        // Narrower than the column so it does not run under the filter header.
        oscillatorSection.setBounds (gridX, contentTop, 196, 20);
        const int cellW = 96;
        // Six knob rows plus the combo row share the column height. A fixed
        // cell kept the dial at a dot on tall windows and wasted the space, so
        // size the row from what is available and cap it at a normal knob.
        const int cellH = juce::jlimit (88, 150, (contentHeight - 24 - 30) / 7);
        const std::array<juce::Slider*, 16> knobs { &osc1, &osc2, &osc3, &osc1Detune, &osc2Detune, &osc3Detune, &unisonKeyTrack, &cutoff, &resonance, &drive, &saturation, &filterEnvAmount, &output, &velocitySense, &glideTime, &analog };
        for (size_t i = 0; i < knobs.size(); ++i)
            knobs[i]->setBounds (gridX + (int) (i % 3) * cellW, contentTop + 24 + (int) (i / 3) * cellH, cellW - 8, cellH - 6);
        filterType.setBounds (gridX + cellW + 4, contentTop + 24 + 5 * cellH + 2, cellW - 8, 26);
        slope.setBounds (gridX + 2 * cellW + 4, contentTop + 24 + 5 * cellH + 2, cellW - 8, 26);
        saturationQuality.setBounds (gridX + 4, contentTop + 24 + 6 * cellH + 2, cellW - 8, 26);
        // Ends inside the knob column (gridX + 288) with the 4 px gutter from
        // the oscillator header, instead of running flush to the editor edge.
        filterSection.setBounds (gridX + 200, contentTop, 88, 20);
        const int envTop = contentTop + juce::jmax (180, contentHeight * 2 / 5) + 12;
        const int envCell = juce::jmax (82, (w - 350) / 8);
        pageArea = { 24, envTop + 24, 8 * envCell - 5, contentBottom - envTop - 30 };
    }
    else // stack: the classic vertical band arrangement
    {
        const int waveHeightUsed = juce::jmax (170, 232 - density * 10);
        wavetableEditor.setBounds (20, contentTop, w - 40, waveHeightUsed);
        const int knobBandTop = contentTop + waveHeightUsed + 14;
        const int knobY = knobBandTop + 24;
        const int knobWidth = juce::jmax (56, (w - 220) / 16);
        const int knobHeight = 140 - density * 6;
        oscillatorSection.setBounds (30, knobBandTop, 340, 20);
        // The filter header starts over its first knob (cutoff) instead of
        // floating above the detune knobs.
        filterSection.setBounds (30 + 7 * knobWidth, knobBandTop, w - 60 - 7 * knobWidth, 20);
        auto placeKnobRow = [knobY, knobWidth, knobHeight] (juce::Slider& s, int index) { s.setBounds (30 + index * knobWidth, knobY, knobWidth - 6, knobHeight); };
        placeKnobRow (osc1, 0); placeKnobRow (osc2, 1); placeKnobRow (osc3, 2);
        placeKnobRow (osc1Detune, 3); placeKnobRow (osc2Detune, 4); placeKnobRow (osc3Detune, 5);
        placeKnobRow (unisonKeyTrack, 6); placeKnobRow (cutoff, 7); placeKnobRow (resonance, 8);
        placeKnobRow (drive, 9); placeKnobRow (saturation, 10); placeKnobRow (filterEnvAmount, 11); placeKnobRow (output, 12);
        placeKnobRow (velocitySense, 13); placeKnobRow (glideTime, 14); placeKnobRow (analog, 15);
        const int filterX = 30 + 16 * knobWidth + 6;
        const bool filterFits = filterX + 150 < w - 20;
        filterType.setBounds (filterFits ? filterX : w - 170, knobY + 6, 150, 26);
        slope.setBounds (filterFits ? filterX : w - 170, knobY + 36, 150, 26);
        saturationQuality.setBounds (filterFits ? filterX : w - 170, knobY + 66, 150, 26);
        const int envY = knobY + knobHeight + pageHeaderGap;
        const int envCell = juce::jmax (86, (w - 60) / 8);
        pageArea = { 30, envY, 8 * envCell - 5, contentBottom - envY - 4 };
    }

    // Page header: the active page title on the left, the five tabs right.
    const int headerY = pageArea.getY() - 26;
    constexpr int tabWidth = 58;
    envelopeSection.setBounds (pageArea.getX(), headerY,
                               juce::jmax (120, pageArea.getWidth() - pageCount * (tabWidth + 4) - 8), 22);
    for (int i = 0; i < pageCount; ++i)
        pageTabs[(size_t) i].setBounds (pageArea.getRight() - (pageCount - i) * (tabWidth + 4) + 4, headerY, tabWidth, 22);
    layoutPageArea (pageArea);

    // Panels frame the geometry above, so each skeleton gets backgrounds that
    // sit behind its own wave, knob and page areas.
    const auto content = getLocalBounds().toFloat().reduced (seoului::design::grid::outerInset);
    const auto frame = [&content] (juce::Rectangle<int> r, float dx, float dy)
    { return r.toFloat().expanded (dx, dy).getIntersection (content); };
    auto knobBand = oscillatorSection.getBounds();
    for (auto* c : std::initializer_list<juce::Component*> { &filterSection, &osc1, &osc2, &osc3, &osc1Detune, &osc2Detune, &osc3Detune,
                                                             &unisonKeyTrack, &cutoff, &resonance, &drive, &saturation, &filterEnvAmount,
                                                             &output, &velocitySense, &glideTime, &analog, &filterType, &slope, &saturationQuality })
        knobBand = knobBand.getUnion (c->getBounds());
    panelRects[0] = frame (wavetableEditor.getBounds(), 10.0f, 0.0f);
    panelRects[1] = frame (knobBand, 12.0f, 4.0f);
    panelRects[2] = frame (pageArea.withTop (headerY), 12.0f, 4.0f);
}

void HybridWavetableAudioProcessorEditor::layoutPageArea (juce::Rectangle<int> area)
{
    // Every page is laid out into the same area (hidden ones too), so switching
    // tabs only flips visibility. A grouped page keeps a group (one oscillator,
    // one effect) on one row when it has to wrap, and cells stay between
    // minCell and maxCell wide so a two-knob page does not fill half the window.
    constexpr int minCell = 76, maxCell = 220, maxCellH = 140, stripHeight = 26, spacing = 6;
    const int groupSizes[pageCount] = { 4, 4, 2, 3, 2 };
    for (int page = 0; page < pageCount; ++page)
    {
        auto r = area;
        const auto strip = pageStrip (page);
        if (! strip.empty())
        {
            auto row = r.removeFromTop (stripHeight);
            r.removeFromTop (spacing);
            const int count = (int) strip.size();
            const int itemWidth = juce::jmin (170, (row.getWidth() - (count - 1) * spacing) / count);
            for (auto* control : strip)
            {
                control->setBounds (row.removeFromLeft (itemWidth));
                row.removeFromLeft (spacing);
            }
        }
        const auto knobs = pageKnobs (page);
        const int count = (int) knobs.size();
        if (count == 0)
            continue;
        const int group = groupSizes[page];
        int columns = juce::jlimit (1, count, r.getWidth() / minCell);
        if (columns < count && columns >= group)
            columns -= columns % group;
        const int rows = (count + columns - 1) / columns;
        const int cellW = juce::jmin (maxCell, r.getWidth() / columns);
        // Match the knob band above the page area: a taller cell spreads the
        // label, dial and value apart, and centring a short grid leaves a gap
        // under the page header.
        const int cellH = juce::jmin (maxCellH, r.getHeight() / rows);
        const int gridTop = r.getY();
        for (int i = 0; i < count; ++i)
            knobs[(size_t) i]->setBounds (r.getX() + (i % columns) * cellW, gridTop + (i / columns) * cellH, cellW - 5, cellH - 4);
    }
}

std::vector<juce::Component*> HybridWavetableAudioProcessorEditor::pageKnobs (int page)
{
    std::vector<juce::Component*> knobs;
    const auto addAll = [&knobs] (auto& sliders) { for (auto& s : sliders) knobs.push_back (&s); };
    switch (page)
    {
        case 0: addAll (envelopeSliders); break;
        case 1: addAll (oscPageKnobs); break;
        case 2: addAll (modPageKnobs); break;
        case 3: addAll (fxPageKnobs); break;
        case 4: addAll (arpPageKnobs); break;
        default: break;
    }
    return knobs;
}

std::vector<juce::Component*> HybridWavetableAudioProcessorEditor::pageStrip (int page)
{
    switch (page)
    {
        case 2: return { &lfo1Shape, &lfo1Destination, &lfo2Shape, &lfo2Destination };
        case 4: return { &arpEnabledButton, &arpPattern };
        default: return {};
    }
}

void HybridWavetableAudioProcessorEditor::setActivePage (int page)
{
    static const char* const titles[pageCount] = {
        "ENVELOPES // AMP + FILTER", "OSCILLATORS // LEVEL + PITCH + UNISON", "MODULATION // LFO + DRIFT",
        "EFFECTS // DELAY + REVERB + WIDTH", "ARPEGGIATOR // PATTERN + RATE" };
    activePage = juce::jlimit (0, pageCount - 1, page);
    for (int i = 0; i < pageCount; ++i)
    {
        pageTabs[(size_t) i].setToggleState (i == activePage, juce::dontSendNotification);
        for (auto* control : pageKnobs (i))
            control->setVisible (i == activePage);
        for (auto* control : pageStrip (i))
            control->setVisible (i == activePage);
    }
    envelopeSection.setText (titles[activePage], juce::dontSendNotification);
    repaint();
}

void HybridWavetableAudioProcessorEditor::bindPageSlider (FineSlider& slider, int page, const juce::String& parameterID,
                                                         const juce::String& shortName, const juce::String& tooltip)
{
    slider.setName (shortName);
    slider.setComponentID (parameterID);
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setTooltip (tooltip);
    slider.getProperties().set ("seoulPage", page);
    addChildComponent (slider);
    pageSliderAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, parameterID, slider));
    if (auto* parameter = processor.parameters.getParameter (parameterID))
        slider.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
}

void HybridWavetableAudioProcessorEditor::bindPageCombo (juce::ComboBox& box, int page, const juce::String& parameterID,
                                                        const juce::StringArray& items, const juce::String& tooltip)
{
    box.addItemList (items, 1);
    box.setComponentID (parameterID);
    box.setTooltip (tooltip);
    if (page >= 0)
    {
        box.getProperties().set ("seoulPage", page);
        addChildComponent (box);
    }
    else
    {
        addAndMakeVisible (box);
    }
    pageComboAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.parameters, parameterID, box));
}
