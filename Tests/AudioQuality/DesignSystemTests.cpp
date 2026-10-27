// Standalone check that the JUCE-free colour maths in DesignTokens.h is
// bit-exact with juce::Colour. If these ever diverge, every rendered pixel
// in the editor is suspect, so the check runs as a CTest.
//
// Usage: DesignSystemTests
//
// It also asserts the token layer's own invariants: scale monotonicity,
// role completeness for all 30 skins, and WCAG contrast for every semantic
// pair the editor actually renders.

#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include <juce_graphics/juce_graphics.h>

#include "../../Source/DesignTokens.h"

namespace
{
bool ok = true;

void check (bool condition, const std::string& what)
{
    if (! condition)
    {
        std::cerr << "FAIL: " << what << "\n";
        ok = false;
    }
}

std::string hex (std::uint32_t argb)
{
    char buffer[16];
    std::snprintf (buffer, sizeof buffer, "#%08x", argb);
    return buffer;
}

// Normalises a JUCE display string ("0D101B2B") and a token hex ("#0d101b2b")
// to the same comparable form.
std::string normalise (const std::string& value)
{
    std::string result;
    for (char c : value)
        if (c != '#')
            result += (char) std::toupper ((unsigned char) c);
    return result;
}

// --- 1. Colour maths equivalence with JUCE ---------------------------------

void testColourMathEquivalence()
{
    const auto& skins = seoului::skins();

    // A spread of alphas including the .5 tie boundaries where JUCE's
    // round-to-even behaviour differs from a naive round().
    const std::vector<float> alphas { 0.0f, 0.05f, 0.055f, 0.08f, 0.09f, 0.14f,
                                       0.2f, 0.22f, 0.25f, 0.35f, 0.45f, 0.5f,
                                       0.55f, 0.6f, 0.8f, 0.85f, 0.9f, 0.92f,
                                       0.94f, 1.0f, 0.5f / 255.0f, 1.5f / 255.0f,
                                       2.5f / 255.0f, 127.5f / 255.0f };
    const std::vector<float> amounts { 0.0f, 0.05f, 0.08f, 0.1f, 0.16f, 0.25f, 0.5f, 1.0f };

    int withAlphaChecks = 0;
    int brighterChecks = 0;

    for (const auto& skin : skins)
    {
        const std::uint32_t primitives[] { skin.backgroundTop, skin.backgroundBottom,
                                           skin.panel, skin.panelLine, skin.accent,
                                           skin.accentAlt, skin.text, skin.textDim };

        for (auto primitive : primitives)
        {
            const juce::Colour juceColour (primitive);

            for (float alpha : alphas)
            {
                const auto expected = std::string (juceColour.withAlpha (alpha).toDisplayString (true).toStdString());
                const auto actual = hex (seoului::design::withAlpha (primitive, alpha));
                // juce::toDisplayString(true) prints AARRGGBB.
                check (normalise (expected) == normalise (actual),
                       "withAlpha mismatch for " + hex (primitive) + " @ " + std::to_string (alpha)
                           + ": juce " + expected + " vs tokens " + actual);
                ++withAlphaChecks;
            }

            for (float amount : amounts)
            {
                const auto expected = std::string (juceColour.brighter (amount).toDisplayString (true).toStdString());
                const auto actual = hex (seoului::design::brighter (primitive, amount));
                check (normalise (expected) == normalise (actual),
                       "brighter mismatch for " + hex (primitive) + " @ " + std::to_string (amount)
                           + ": juce " + expected + " vs tokens " + actual);
                ++brighterChecks;
            }
        }
    }

    std::cout << "colour maths: " << withAlphaChecks << " withAlpha and "
              << brighterChecks << " brighter comparisons\n";
}

// --- 2. Token scale invariants ----------------------------------------------

void testScaleInvariants()
{
    using namespace seoului::design;

    check (space::xs > space::xxs, "spacing scale is monotonic");
    check (space::sm > space::xs, "spacing scale is monotonic");
    check (space::md > space::sm, "spacing scale is monotonic");
    check (space::lg > space::md, "spacing scale is monotonic");
    check (space::xl > space::lg, "spacing scale is monotonic");
    check (space::xxl > space::xl, "spacing scale is monotonic");
    check (space::xxxl > space::xxl, "spacing scale is monotonic");

    check (radius::xs > radius::none, "radius scale is monotonic");
    check (radius::sm > radius::xs, "radius scale is monotonic");
    check (radius::md > radius::sm, "radius scale is monotonic");
    check (radius::lg > radius::md, "radius scale is monotonic");
    check (radius::xl > radius::lg, "radius scale is monotonic");
    check (radius::xxl > radius::xl, "radius scale is monotonic");

    check (alpha::none < alpha::whisper && alpha::whisper < alpha::glass
               && alpha::glass < alpha::faint && alpha::faint < alpha::track
               && alpha::track < alpha::hairline && alpha::hairline < alpha::soft
               && alpha::soft < alpha::sheen && alpha::sheen < alpha::veil
               && alpha::veil < alpha::muted && alpha::muted < alpha::dim
               && alpha::dim < alpha::half && alpha::half < alpha::bright
               && alpha::bright < alpha::vivid && alpha::vivid < alpha::full,
           "alpha ramp is monotonic");

    check (type::display.height > type::section.height, "display type is larger than section type");
    check (type::section.height > type::label.height, "section type is larger than label type");
    check (type::label.height > type::valueTight.height, "label type is larger than the tight value type");
    check (type::value.height >= type::valueTight.height, "value type is not smaller than the tight value type");
    check (knob::dialScale > 0.0f && knob::dialScale <= 1.0f, "knob dial scale is a fraction");
    check (knob::pointerRatio > 0.0f && knob::pointerRatio < 1.0f, "knob pointer ratio is a fraction");
    check (chip::gap > chip::width, "chips do not overlap");
    check (button::corner == radius::lg && combo::corner == radius::lg,
           "buttons and combos share one corner radius");
    check (panel::corner == radius::xl, "panels use the xl radius");
    check (wave::corner == radius::xxl, "the wave panel uses the xxl radius");
}

// --- 3. Every skin resolves a complete theme -------------------------------

void testThemeCompleteness()
{
    using namespace seoului::design;

    const auto& skins = seoului::skins();
    check ((int) skins.size() == 30, "there are 30 skins");

    for (size_t i = 0; i < skins.size(); ++i)
    {
        const auto& skin = skins[i];
        const auto theme = themeFor (skin);
        const std::string prefix = "skin " + std::string (skin.name) + ": ";

        // Opaque structural roles must actually be opaque.
        check ((theme.backgroundTop >> 24) == 0xff, prefix + "backgroundTop is opaque");
        check ((theme.backgroundBottom >> 24) == 0xff, prefix + "backgroundBottom is opaque");
        check ((theme.panel >> 24) == 0xff, prefix + "panel is opaque");
        check ((theme.text >> 24) == 0xff, prefix + "text is opaque");
        check ((theme.accent >> 24) == 0xff, prefix + "accent is opaque");
        check ((theme.accentAlt >> 24) == 0xff, prefix + "accentAlt is opaque");

        // Translucent roles must actually be translucent.
        check ((theme.glassFill >> 24) < 0xff, prefix + "glassFill is translucent");
        check ((theme.hairline >> 24) < 0xff, prefix + "hairline is translucent");
        check ((theme.dropShadow >> 24) < 0xff, prefix + "dropShadow is translucent");

        // Appearance identifiers survive the resolution.
        check (theme.knobStyle == skin.knobStyle, prefix + "knobStyle survives");
        check (theme.decoration == skin.decoration, prefix + "decoration survives");
        check (theme.glow == skin.glow, prefix + "glow survives");
        check (theme.uiFamily == skin.fontFamily, prefix + "interface family survives");
        check (theme.uiTitleSize == skin.titleSize, prefix + "interface title size survives");

        // The wordmark must resolve to a usable face.
        const auto display = displaySpec (theme);
        check (display.family != nullptr && display.family[0] != '\0', prefix + "display family is set");
        check (display.height > 0.0f, prefix + "display height is positive");

        // The brand wordmark stays identical across every skin.
        check (std::string (display.family) == std::string (type::display.family),
               prefix + "the brand wordmark keeps one family");
        check (display.height == type::display.height, prefix + "the brand wordmark keeps one size");
    }
}

// --- 4. Contrast for the pairs the editor actually renders ------------------

void testContrast()
{
    using namespace seoului::design;

    // WCAG 2.1 thresholds: 4.5 for body text, 3.0 for large text and for
    // non-text UI components (WCAG 1.4.11).
    constexpr float aaText = 4.5f;
    constexpr float aaLarge = 3.0f;

    for (const auto& skin : seoului::skins())
    {
        const auto theme = themeFor (skin);
        const std::string prefix = std::string (skin.name) + ": ";

        // Primary text on every surface it can land on.
        check (contrastRatio (theme.text, theme.panel) >= aaText, prefix + "text on panel meets AA");
        check (contrastRatio (theme.text, theme.backgroundBottom) >= aaText, prefix + "text on background meets AA");
        check (contrastRatio (theme.text, theme.backgroundTop) >= aaText, prefix + "text on background top meets AA");

        // Muted labels are large-ish bold text.
        check (contrastRatio (theme.textMuted, theme.backgroundTop) >= aaLarge,
               prefix + "muted label on background meets AA large text");

        // Accents carry meaning (the active value arc, the neon waveform),
        // so they must be distinguishable from the surface behind them.
        check (contrastRatio (theme.accent, theme.backgroundBottom) >= aaLarge,
               prefix + "accent on background meets AA non-text");
        check (contrastRatio (theme.accentAlt, theme.backgroundBottom) >= aaLarge,
               prefix + "accentAlt on background meets AA non-text");

        // Combo text sits on the sunken background.
        check (contrastRatio (theme.accent, theme.backgroundBottom) >= aaLarge,
               prefix + "combo text meets AA non-text");

        // The meter label sits on the meter track.
        check (contrastRatio (theme.meterLabel, theme.meterTrack) >= aaLarge,
               prefix + "meter label on track meets AA non-text");

        // Button caption: text over the button fill over the background.
        const auto buttonBackdrop = over (theme.buttonFill, theme.backgroundTop);
        check (contrastRatio (theme.text, buttonBackdrop) >= aaText,
               prefix + "button caption on button fill meets AA");

        // The pressed button swaps in the accent fill, so the caption must
        // stay readable on that too.
        const auto pressedBackdrop = over (theme.buttonPressed, theme.backgroundTop);
        check (contrastRatio (theme.text, pressedBackdrop) >= aaText,
               prefix + "button caption on pressed fill meets AA");

        // The wave panel is a glass panel over the background; its header and
        // chips are drawn on top of that composite.
        const auto waveBackdrop = over (theme.glassFill, theme.backgroundTop);
        check (contrastRatio (theme.textMuted, waveBackdrop) >= aaLarge,
               prefix + "wave header on glass panel meets AA large text");
        check (contrastRatio (theme.accent, waveBackdrop) >= aaLarge,
               prefix + "wave chip on glass panel meets AA non-text");

        // Signal semantics must remain legible on the meter track.
        check (contrastRatio (theme.meterSafe, theme.meterTrack) >= aaLarge,
               prefix + "safe level on meter track meets AA non-text");
        check (contrastRatio (theme.meterClip, theme.meterTrack) >= aaLarge,
               prefix + "clip level on meter track meets AA non-text");
    }
}

// --- 5. Signal colours are constant across skins ----------------------------

void testSignalSemantics()
{
    using namespace seoului::design;

    const auto reference = themeFor (seoului::skins()[0]);
    for (const auto& skin : seoului::skins())
    {
        const auto theme = themeFor (skin);
        check (theme.meterSafe == reference.meterSafe, "the safe level colour is constant across skins");
        check (theme.meterClip == reference.meterClip, "the clip colour is constant across skins");
    }
}

// --- 6. Skins are visually distinct ----------------------------------------

void testSkinDistinctness()
{
    const auto& skins = seoului::skins();
    for (size_t i = 0; i < skins.size(); ++i)
        for (size_t j = i + 1; j < skins.size(); ++j)
        {
            const bool samePalette = skins[i].backgroundTop == skins[j].backgroundTop
                                   && skins[i].backgroundBottom == skins[j].backgroundBottom
                                   && skins[i].panel == skins[j].panel
                                   && skins[i].panelLine == skins[j].panelLine
                                   && skins[i].accent == skins[j].accent
                                   && skins[i].accentAlt == skins[j].accentAlt
                                   && skins[i].text == skins[j].text
                                   && skins[i].textDim == skins[j].textDim;
            check (! samePalette,
                   std::string (skins[i].name) + " and " + skins[j].name + " share a palette");
        }
}

// --- 7. over() matches JUCE's compositor -----------------------------------

void testOverEquivalence()
{
    const auto& skins = seoului::skins();
    const std::vector<float> alphas { 0.0f, 0.05f, 0.2f, 0.5f, 0.8f, 1.0f };

    for (const auto& skin : skins)
    {
        const std::uint32_t backgrounds[] { skin.backgroundTop, skin.backgroundBottom, skin.panel };
        const std::uint32_t primaries[] { skin.accent, skin.accentAlt, 0xffffffffu, 0xff000000u };

        for (auto bg : backgrounds)
            for (auto primary : primaries)
                for (float alpha : alphas)
                {
                    const auto fg = seoului::design::withAlpha (primary, alpha);
                    // over() composites the foreground onto the background, which
                    // matches calling overlaidWith on the background in JUCE.
                    const auto expected = juce::Colour (bg).overlaidWith (juce::Colour (fg)).getARGB();
                    const auto actual = seoului::design::over (fg, bg);
                    check (expected == actual,
                           "over() mismatch for " + hex (fg) + " over " + hex (bg)
                               + ": juce " + hex (expected) + " vs tokens " + hex (actual));
                }
    }
}

} // namespace

int main()
{
    testColourMathEquivalence();
    testOverEquivalence();
    testScaleInvariants();
    testThemeCompleteness();
    testContrast();
    testSignalSemantics();
    testSkinDistinctness();

    std::cout << (ok ? "Design system tests passed\n" : "Design system tests failed\n");
    return ok ? 0 : 1;
}
