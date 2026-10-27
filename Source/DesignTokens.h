#pragma once
#include <bit>
#include <cstdint>
#include <cmath>
#include <array>
#include <utility>
#include "EditorTypes.h"

// ---------------------------------------------------------------------------
// SEOUL DSP design tokens.
//
// This header is the single source of truth for the editor's presentation.
// It is deliberately JUCE-free and header-only, like EditorTypes.h, so the
// token layer can be unit tested and reused outside the plug-in.
//
// Three layers, in dependency order:
//
//   1. Primitives  - the raw palette in seoului::Skin (per skin).
//   2. Semantics   - role names (surface, text, accent, hairline, ...).
//                    A component asks for a role, never for a hex value.
//   3. Components  - geometry, metrics and materials for knob / button /
//                    combo / chip / meter / wave editor / panel.
//
// The colour maths below is bit-exact with juce::Colour so a theme resolved
// here renders identically to the same colour produced inside JUCE. The
// DesignSystem test asserts that equivalence for every skin.
// ---------------------------------------------------------------------------
namespace seoului::design
{

// ===========================================================================
// Colour maths (JUCE-free, bit-exact with juce::Colour)
// ===========================================================================

// juce::roundToInt uses the "add 2^52 + 2^51" trick, which rounds to nearest
// with ties going to the even value. Reproduced here so alpha rounding at the
// .5 boundary matches JUCE exactly.
inline int roundToInt (double value) noexcept
{
    // JUCE's round-to-nearest with ties-to-even, reproduced without
    // implementation-defined union type punning or a hard-coded little-endian
    // assumption (reading n.asInt[0] is wrong on big-endian hosts).
    const double biased = value + 6755399441055744.0; // 2^52 + 2^51
    const std::uint64_t bits = std::bit_cast<std::uint64_t> (biased);
    if constexpr (std::endian::native == std::endian::little)
        return (int) (bits & 0xffffffffull);
    else
        return (int) (bits >> 32);
}

// juce::ColourHelpers::floatToUInt8
inline std::uint8_t floatToUInt8 (float n) noexcept
{
    return n <= 0.0f ? 0 : (n >= 1.0f ? 255 : (std::uint8_t) roundToInt ((double) (n * 255.0f)));
}

// juce::Colour::withAlpha (float) - keeps RGB, replaces the alpha channel.
inline std::uint32_t withAlpha (std::uint32_t argb, float alpha) noexcept
{
    return (std::uint32_t) ((argb & 0x00ffffffu) | ((std::uint32_t) floatToUInt8 (alpha) << 24));
}

// juce::Colour::brighter - amount is inverted first, so brighter(0) is a
// no-op and brighter(1) lands halfway to white.
inline std::uint32_t brighter (std::uint32_t argb, float amount) noexcept
{
    const float a = 1.0f / (1.0f + amount);
    const auto channel = [a] (std::uint8_t c) -> std::uint8_t
    {
        return (std::uint8_t) (255 - (a * (255 - (float) c)));
    };
    const auto r = channel ((std::uint8_t) ((argb >> 16) & 0xff));
    const auto g = channel ((std::uint8_t) ((argb >> 8) & 0xff));
    const auto b = channel ((std::uint8_t) (argb & 0xff));
    return (argb & 0xff000000u) | ((std::uint32_t) r << 16) | ((std::uint32_t) g << 8) | (std::uint32_t) b;
}

// Source-over composite of `foreground` onto an opaque `background`.
// Mirrors how JUCE blends a translucent fill over the editor background,
// so contrast can be measured against the colour a label actually sits on.
// Source-over composite of `foreground` onto `background`, bit-exact with
// juce::Colour (background).overlaidWith (juce::Colour (foreground)). This is
// the same integer algorithm JUCE uses; the previous float version returned a
// byte-wide channel and then masked it as if it were already shifted, so every
// translucent composite collapsed to opaque black (0xff000000).
inline std::uint32_t over (std::uint32_t foreground, std::uint32_t background) noexcept
{
    const int srcA  = (int) ((foreground >> 24) & 0xff);
    const int destA = (int) ((background >> 24) & 0xff);

    if (destA <= 0)
        return foreground;

    const int invA = 0xff - srcA;
    const int resA = 0xff - (((0xff - destA) * invA) >> 8);

    if (resA <= 0)
        return background;

    const int da = (invA * destA) / resA;
    const auto blend = [da] (std::uint32_t fg, std::uint32_t bg, int shift)
    {
        const int f = (int) ((fg >> shift) & 0xff);
        const int b = (int) ((bg >> shift) & 0xff);
        return (std::uint32_t) (std::uint8_t) (f + (((b - f) * da) >> 8));
    };

    return ((std::uint32_t) resA << 24)
         | (blend (foreground, background, 16) << 16)
         | (blend (foreground, background, 8) << 8)
         |  blend (foreground, background, 0);
}

// WCAG 2.1 relative luminance.
inline float relativeLuminance (std::uint32_t argb) noexcept
{
    const auto channel = [] (std::uint8_t v) -> double
    {
        const double c = (double) v / 255.0;
        return c <= 0.04045 ? c / 12.92 : std::pow ((c + 0.055) / 1.055, 2.4);
    };
    return (float) (0.2126 * channel ((std::uint8_t) ((argb >> 16) & 0xff))
                  + 0.7152 * channel ((std::uint8_t) ((argb >> 8) & 0xff))
                  + 0.0722 * channel ((std::uint8_t) (argb & 0xff)));
}

// WCAG 2.1 contrast ratio, 1.0 .. 21.0.
inline float contrastRatio (std::uint32_t a, std::uint32_t b) noexcept
{
    const float la = relativeLuminance (a);
    const float lb = relativeLuminance (b);
    const float lo = la < lb ? la : lb;
    const float hi = la < lb ? lb : la;
    return (hi + 0.05f) / (lo + 0.05f);
}

// ===========================================================================
// Scales - theme invariant
// ===========================================================================

// Spacing: 4 px base grid with a 2 px half-step for hairline offsets.
namespace space
{
    inline constexpr float none  = 0.0f;
    inline constexpr float xxs   = 2.0f;
    inline constexpr float xs    = 4.0f;
    inline constexpr float sm    = 6.0f;
    inline constexpr float md    = 8.0f;
    inline constexpr float lg    = 12.0f;
    inline constexpr float xl    = 16.0f;
    inline constexpr float xxl   = 24.0f;
    inline constexpr float xxxl  = 32.0f;
}

// Corner radii.
namespace radius
{
    inline constexpr float none = 0.0f;
    inline constexpr float xs   = 2.0f;
    inline constexpr float sm   = 3.0f;
    inline constexpr float md   = 4.0f;
    inline constexpr float lg   = 5.0f;
    inline constexpr float xl   = 7.0f;
    inline constexpr float xxl  = 10.0f;
    inline constexpr float pill = 999.0f;
}

// Opacity ramp. Every translucent structural fill uses one of these steps so
// the glass surfaces read as one material instead of ad-hoc values.
namespace alpha
{
    inline constexpr float none     = 0.00f;
    inline constexpr float whisper  = 0.05f; // grid lines, aurora bands
    inline constexpr float glass    = 0.055f;// panel glass fill
    inline constexpr float faint    = 0.08f; // button fill, knob glow
    inline constexpr float track    = 0.09f; // prism value track
    inline constexpr float hairline = 0.14f; // 1 px borders
    inline constexpr float soft     = 0.20f; // button top highlight
    inline constexpr float sheen    = 0.22f; // panel top highlight
    inline constexpr float veil     = 0.25f; // pressed fill, neon bloom
    inline constexpr float muted    = 0.35f; // vignette
    inline constexpr float dim      = 0.45f; // drop shadow
    inline constexpr float half     = 0.50f; // mid glow pass
    inline constexpr float bright   = 0.80f; // divider, harmonic tip
    inline constexpr float vivid    = 0.90f; // section accent, neon core
    inline constexpr float full     = 1.00f;
}

// Stroke widths.
namespace stroke
{
    inline constexpr float hairline = 1.0f;
    inline constexpr float thin     = 1.2f;
    inline constexpr float regular  = 1.5f;
    inline constexpr float medium   = 2.0f;
    inline constexpr float heavy    = 3.0f;
    inline constexpr float arc      = 4.0f;
}

// Typography. Every family used is a macOS system face; the plug-in targets
// macOS 12+, so no font embedding is required.
namespace type
{
    struct FontSpec
    {
        const char* family;
        const char* style;
        float height;
        float kerning;
        float horizontalScale;

        constexpr FontSpec (const char* f, const char* s, float h, float k = 0.0f, float hs = 1.0f) noexcept
            : family (f), style (s), height (h), kerning (k), horizontalScale (hs) {}
    };

    // Product wordmark. A skin may override family and height.
    inline constexpr FontSpec display    { "Baskerville", "Regular", 30.0f, 0.035f };
    // Maker mark, always cursive.
    inline constexpr FontSpec signature  { "Snell Roundhand", "Regular", 18.0f, 0.0f, 0.94f };
    // Section headers.
    inline constexpr FontSpec section    { nullptr, "Bold", 11.0f };
    // Small labels above controls.
    inline constexpr FontSpec label      { nullptr, "Bold", 9.0f, 0.05f };
    // Panel section headers: same size as a label but with wide tracking.
    inline constexpr FontSpec sectionTight { nullptr, "Bold", 9.0f, 0.15f };
    // Knob value readout.
    inline constexpr FontSpec value      { nullptr, "Bold", 10.0f };
    // Compact readout used by the prism knob.
    inline constexpr FontSpec valueTight { nullptr, "Bold", 8.5f };
    // Button captions.
    inline constexpr FontSpec button     { nullptr, "Bold", 10.0f, 0.08f };
    // Numeric / technical text.
    inline constexpr FontSpec mono       { "Menlo", "Regular", 10.5f, 0.05f };
    inline constexpr FontSpec monoTight  { "Menlo", "Regular", 9.5f, 0.05f };
    inline constexpr FontSpec chip       { "Menlo", "Regular", 9.5f, 0.05f };
    // Small header captions (factory preset, ui type).
    inline constexpr FontSpec caption    { nullptr, "Bold", 10.0f };
    // Vertical calligraphy on the wave panel.
    inline constexpr FontSpec calligraphy { "Apple SD Gothic Neo", "Bold", 26.0f, 0.2f };
}

// ===========================================================================
// Component metrics
// ===========================================================================

namespace knob
{
    inline constexpr float labelInset     = 2.0f;
    inline constexpr float labelHeight    = 17.0f;
    inline constexpr float labelMaxWidth  = 0.72f; // drawFittedText width fraction
    inline constexpr float valueInset     = 4.0f;
    inline constexpr float valueBottomGap = 23.0f;
    inline constexpr float valueHeight    = 18.0f;
    inline constexpr float valueCorner    = radius::sm;
    inline constexpr float dialTrimTop    = 18.0f;
    inline constexpr float dialTrimBottom = 25.0f;
    inline constexpr float dialInset      = 10.0f;
    inline constexpr float dialScale      = 0.72f;
    inline constexpr float pointerRatio   = 0.29f;
    inline constexpr float pointerWidth   = stroke::medium;
    inline constexpr float arcInset       = 4.0f;
    inline constexpr float trackStroke    = stroke::heavy;
    inline constexpr float valueStroke    = stroke::arc;
    inline constexpr float glowSpread     = 7.0f;
    inline constexpr float dotSize        = 3.6f;
    inline constexpr float barHeight      = 3.5f;
    inline constexpr float barCorner      = 1.6f;
    inline constexpr float barGap         = 6.0f;
    inline constexpr float needleWidth    = 1.6f;
    inline constexpr float splitWidth     = stroke::arc;
    inline constexpr float splitBaseWidth = stroke::thin;
    inline constexpr int   dotCount       = 24;

    // Role alphas.
    inline constexpr float glowAlpha    = alpha::faint;
    inline constexpr float dotIdleAlpha = 0.50f;
    inline constexpr float barTrackAlpha = 0.60f;
    inline constexpr float needleTrackAlpha = 0.50f;
    inline constexpr float splitBaseAlpha  = 0.45f;
    inline constexpr float arcTrackAlpha   = 0.55f;
    inline constexpr float pointerTextAlpha = 0.92f;
    inline constexpr float valueBackdropAlpha = 0.94f;
    inline constexpr float valueStrokeAlpha   = 0.90f;
}

// The ONYX PRISM knob is a physical material, not a themed one: machined
// steel, a dark cap and a cut jewel read the same in every skin.
namespace prism
{
    // The knob style id that selects the prism rendering.
    inline constexpr int   knobStyle       = 5;
    inline constexpr int   tickCount        = 64;
    inline constexpr float tickWidth        = stroke::hairline;
    inline constexpr float skirtOuterOffset = 2.5f;
    inline constexpr float skirtWidth       = 3.5f;
    inline constexpr float arcInset         = 2.5f;
    inline constexpr float bezelOuterInset  = 4.5f;
    inline constexpr float bezelInnerInset  = 7.5f;
    inline constexpr float bezelRimOffset   = 0.5f;
    inline constexpr float bezelRimStartDeg = 210.0f;
    inline constexpr float bezelRimEndDeg   = 330.0f;
    inline constexpr float innerRingInset   = 5.0f;
    inline constexpr float innerRingMinRadius = 2.0f;
    inline constexpr float bloomWidth       = 6.5f;
    inline constexpr float coreWidth        = 2.4f;
    inline constexpr float pointerLengthRatio = 0.55f;
    inline constexpr float pointerWidth     = 3.0f;
    inline constexpr float pointerCorner    = 1.5f;
    inline constexpr float pointerGlowWidth = 5.0f;
    inline constexpr float pointerGlowInset = 1.0f;
    inline constexpr float jewelRadius      = 4.5f;
    inline constexpr float jewelCoreRadius = 2.5f;

    // Materials.
    inline constexpr std::uint32_t tickSkirt  = 0x55a5cde3;
    inline constexpr std::uint32_t innerRing  = 0x2b96c8f0;
    inline constexpr std::uint32_t pointerTip = 0xffeaffff;

    // Steel bezel gradient stops.
    inline constexpr std::uint32_t steel0 = 0xff22303e;
    inline constexpr std::uint32_t steel1 = 0xff51708c;
    inline constexpr std::uint32_t steel2 = 0xff182634;
    inline constexpr std::uint32_t steel3 = 0xff5c7a96;
    inline constexpr std::uint32_t steel4 = 0xff1c2a38;
    inline constexpr std::uint32_t steel5 = 0xff56748e;
    inline constexpr std::uint32_t steel6 = 0xff14202c;

    // Dark cap gradient stops.
    inline constexpr std::uint32_t cap0 = 0xff33506a;
    inline constexpr std::uint32_t cap1 = 0xff0a1520;
    inline constexpr std::uint32_t cap2 = 0xff1b3348;
    inline constexpr std::uint32_t cap3 = 0xff0e1d2b;

    // Role alphas.
    inline constexpr float trackAlpha     = alpha::track;
    inline constexpr float bloomAlpha     = 0.45f;
    inline constexpr float bezelShadowAlpha = 0.60f;
    inline constexpr float rimAlpha       = 0.45f;
    inline constexpr float specularAlpha  = 0.16f;
    inline constexpr float pointerGlowAlpha = 0.40f;
    inline constexpr float jewelGlowAlpha = 0.55f;
}

namespace button
{
    inline constexpr float inset           = 1.0f;
    inline constexpr float corner          = radius::lg;
    inline constexpr float shadowOffsetY   = 2.0f;
    inline constexpr float highlightHeight = 2.0f;
    inline constexpr float highlightCorner = 1.0f;
    inline constexpr float textInsetX      = 6.0f;
    inline constexpr float strokeWidth     = stroke::hairline;
    inline constexpr float strokeWidthDown = 1.5f;
    inline constexpr float hoverBrighten   = 0.16f;
    inline constexpr float shadowAlpha     = 0.50f;
}

namespace combo
{
    inline constexpr float inset        = 1.0f;
    inline constexpr float corner       = radius::lg;
    inline constexpr float textLeft     = 8.0f;
    inline constexpr float textRight    = 16.0f;
    // The label is inset far enough on the right to clear the arrow.
    inline constexpr float labelWidthInset = 24.0f;
    inline constexpr float labelOffsetX = 2.0f;
    inline constexpr float labelOffsetY = 1.0f;
    inline constexpr float arrowRight   = 8.0f;
    inline constexpr float arrowHalf    = 4.0f;
    inline constexpr float arrowTop     = 0.44f;
    inline constexpr float arrowBottom  = 0.62f;
    inline constexpr float arrowAlpha   = 0.85f;
    inline constexpr int   narrowWidth  = 120; // below this the text is set smaller
}

namespace chip
{
    inline constexpr float width     = 64.0f;
    inline constexpr float height    = 18.0f;
    inline constexpr float corner    = radius::md;
    inline constexpr float gap       = 70.0f;
    inline constexpr float leftInset = 16.0f;
    inline constexpr float bottomGap = 24.0f;
}

namespace meter
{
    inline constexpr float corner          = radius::md;
    inline constexpr float barCorner       = radius::xs;
    inline constexpr float ledCorner       = radius::sm;
    inline constexpr float labelWidth      = 28.0f;
    inline constexpr float ledWidth        = 38.0f;
    inline constexpr float ledInset        = 3.0f;
    inline constexpr float barInsetX       = 4.0f;
    inline constexpr float barInsetY       = 6.0f;
    inline constexpr float floorDb         = -60.0f;
    inline constexpr float releasePerFrame = 1.5f;
    inline constexpr int   refreshHz       = 30;
}

namespace wave
{
    inline constexpr float corner         = radius::xxl;
    inline constexpr float inset          = 1.0f;
    inline constexpr float shadowOffsetY  = 4.0f;
    inline constexpr float padX           = 18.0f;
    inline constexpr float padY           = 32.0f;
    inline constexpr float trimBottom     = 26.0f;
    inline constexpr float trimRight      = 44.0f;
    inline constexpr int   gridStepX      = 36;
    inline constexpr int   gridStepY      = 22;
    inline constexpr float harmonicBars   = 16.0f;
    inline constexpr float harmonicHeight = 30.0f;
    inline constexpr float harmonicWidthDivisor = 28.0f;
    inline constexpr float harmonicBaseAlpha = 0.15f;
    inline constexpr float harmonicTipAlpha  = 0.80f;
    inline constexpr float sectionX       = 16.0f;
    inline constexpr float sectionY       = 10.0f;
    inline constexpr float sectionWidth   = 160.0f;
    inline constexpr float sectionHeight  = 14.0f;
    inline constexpr float calligraphyInset = 44.0f;
    // The bloom pass is drawn 4 px wider than the crisp pass.
    inline constexpr float calligraphySize  = 32.0f;
    inline constexpr float calligraphyBloomWidth = 36.0f;
    inline constexpr float calligraphyBloomOffset = 2.0f;
    inline constexpr float calligraphyTop   = 10.0f;
    inline constexpr float calligraphySecondTop = 44.0f;
    // Three-pass neon stroke: width, alpha.
    inline constexpr std::array<std::pair<float, float>, 3> neonPasses {{
        { 8.0f, alpha::veil }, { 4.5f, alpha::half }, { 2.4f, alpha::full }
    }};
}

namespace panel
{
    inline constexpr float corner         = radius::xl;
    inline constexpr float fillAlpha      = 0.84f;
    inline constexpr float accentBarWidth = 4.0f;
    inline constexpr float accentBarAlpha = alpha::vivid;
    inline constexpr float ruleAlpha      = 0.45f;
    inline constexpr float ruleInsetX     = 18.0f;
    inline constexpr float ruleRightInset = 24.0f;
    inline constexpr float ruleMaxWidth   = 120.0f;
    inline constexpr float ruleHeight     = 2.0f;
    inline constexpr float dividerAlpha   = alpha::bright;
}

namespace grid
{
    inline constexpr float outerInset    = 10.0f;
    inline constexpr int   contentTop    = 92;
    inline constexpr int   contentBottom = 16;
    inline constexpr int   dividerY      = 82;
    inline constexpr float dividerInsetX = 20.0f;
}

// ===========================================================================
// Semantic theme - the resolved token set for one appearance
// ===========================================================================

// A theme maps roles to concrete colours for a given skin. Components read
// roles; they never branch on a skin name or hard-code a hex value.
struct Theme
{
    // -- surfaces -----------------------------------------------------------
    std::uint32_t backgroundTop    = 0xff000000;
    std::uint32_t backgroundBottom = 0xff000000;
    std::uint32_t panel            = 0xff000000;
    std::uint32_t panelLine        = 0xff000000;

    // -- content ------------------------------------------------------------
    std::uint32_t text             = 0xff000000;
    std::uint32_t textMuted        = 0xff000000;

    // -- accents ------------------------------------------------------------
    std::uint32_t accent           = 0xff000000;
    std::uint32_t accentAlt        = 0xff000000;

    // -- structural surfaces (theme invariant glass and hairlines) -----------
    std::uint32_t glassFill        = 0xff000000;
    std::uint32_t glassHighlight   = 0xff000000;
    std::uint32_t hairline         = 0xff000000;
    std::uint32_t dropShadow       = 0xff000000;
    std::uint32_t buttonFill       = 0xff000000;
    std::uint32_t buttonPressed    = 0xff000000;
    std::uint32_t knobBody         = 0xff000000;

    // -- meter --------------------------------------------------------------
    std::uint32_t meterTrack       = 0xff000000;
    std::uint32_t meterLabel       = 0xff000000;
    std::uint32_t meterLedOff      = 0xff000000;
    std::uint32_t meterLedText     = 0xff000000;
    // Signal semantics: safe level and clip stay constant across every skin
    // so a performer reads the same meaning in all 30 appearances.
    std::uint32_t meterSafe        = 0xff39b27b;
    std::uint32_t meterClip        = 0xffff5a4a;

    // -- appearance identifiers carried over from the skin ------------------
    int   knobStyle  = 0;
    int   decoration = 0;
    bool  glow       = false;
    // The skin's declared interface family and title size. These describe the
    // skin's typographic character; the brand wordmark does not use them.
    const char* uiFamily = nullptr;
    float uiTitleSize = 0.0f;

    // The colour a muted label actually sits on, for contrast checks.
    std::uint32_t mutedBackdrop() const noexcept { return backgroundTop; }
};

// Resolve a skin into a complete token set.
inline Theme themeFor (const seoului::Skin& skin) noexcept
{
    Theme t;
    t.backgroundTop    = skin.backgroundTop;
    t.backgroundBottom = skin.backgroundBottom;
    t.panel            = skin.panel;
    t.panelLine        = skin.panelLine;
    t.text             = skin.text;
    t.textMuted        = skin.textDim;
    t.accent           = skin.accent;
    t.accentAlt        = skin.accentAlt;

    t.glassFill      = withAlpha (0xffffffffu, alpha::glass);
    t.glassHighlight = withAlpha (0xffffffffu, alpha::sheen);
    t.hairline       = withAlpha (0xffffffffu, alpha::hairline);
    t.dropShadow     = withAlpha (0xff000000u, alpha::dim);
    t.buttonFill     = withAlpha (0xffffffffu, alpha::faint);
    t.buttonPressed  = withAlpha (skin.accent, alpha::veil);
    t.knobBody       = brighter (skin.panel, 0.1f);

    t.meterTrack   = skin.panel;
    t.meterLabel   = skin.textDim;
    t.meterLedOff  = skin.panelLine;
    t.meterLedText = skin.backgroundBottom;

    t.knobStyle     = skin.knobStyle;
    t.decoration    = skin.decoration;
    t.glow          = skin.glow;
    t.uiFamily      = skin.fontFamily;
    t.uiTitleSize   = skin.titleSize;
    return t;
}

inline Theme themeFor (int skinIndex) noexcept
{
    const auto& list = seoului::skins();
    const auto index = skinIndex < 0 ? 0 : (skinIndex >= (int) list.size() ? (int) list.size() - 1 : skinIndex);
    return themeFor (list[(size_t) index]);
}

// The wordmark face a theme uses.
//
// The product wordmark "SEOUL DSP" is a brand identifier, so it keeps one
// face across all 30 skins: a per-skin wordmark would make the product look
// like a different instrument in each appearance. A skin's declared family
// and title size are exposed separately (theme.uiFamily / theme.uiTitleSize)
// for skins that want to vary their interface type, but the brand mark
// itself does not move.
inline type::FontSpec displaySpec (const Theme& t) noexcept
{
    return type::FontSpec (type::display.family,
                           type::display.style,
                           type::display.height,
                           type::display.kerning,
                           type::display.horizontalScale);
}

} // namespace seoului::design
