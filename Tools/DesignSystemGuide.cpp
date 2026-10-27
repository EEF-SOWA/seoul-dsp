// Generates the design system guide from the token layer.
//
// The guide is a live artefact: every colour, size and font in the page is
// read from Source/DesignTokens.h, so the documentation cannot drift away
// from what the plug-in actually renders. Regenerate with:
//
//   Build/DesignSystemGuide <output.html>
//
// This tool is a measurement/inspection tool (Tools/), so it stays out of
// the plug-in build and only depends on the header-only token layer.

#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "../Source/DesignTokens.h"

namespace
{

std::string hex (std::uint32_t argb)
{
    char buffer[16];
    std::snprintf (buffer, sizeof buffer, "#%02x%02x%02x",
                   (argb >> 16) & 0xff, (argb >> 8) & 0xff, argb & 0xff);
    return buffer;
}

std::string hexWithAlpha (std::uint32_t argb)
{
    char buffer[16];
    // CSS expects #RRGGBBAA, while JUCE stores colours as #AARRGGBB. The old
    // code emitted the alpha first, so every swatch rendered with the wrong
    // colour (and #ff101b2b became RGB ff101b instead of opaque 101b2b).
    std::snprintf (buffer, sizeof buffer, "#%02x%02x%02x%02x",
                   (argb >> 16) & 0xff, (argb >> 8) & 0xff, argb & 0xff,
                   (argb >> 24) & 0xff);
    return buffer;
}

std::string escape (const std::string& text)
{
    static const std::string amp  = "&amp;";
    static const std::string lt   = "&lt;";
    static const std::string gt   = "&gt;";
    static const std::string quot = "&quot;";
    static const std::string apos = "&#39;";
    std::string result;
    for (char c : text)
    {
        switch (c)
        {
            case '&':  result += amp;  break;
            case '<':  result += lt;   break;
            case '>':  result += gt;   break;
            case '"':  result += quot; break;
            case '\'':  result += apos;  break;
            default:   result += c;
        }
    }
    return result;
}

std::string format (float value)
{
    char buffer[32];
    std::snprintf (buffer, sizeof buffer, "%g", value);
    return buffer;
}

// A swatch shows one role: its resolved colour, its name and the primitive
// it came from.
std::string swatch (const std::string& role, std::uint32_t colour,
                     const std::string& source, const std::string& note = {})
{
    std::ostringstream out;
    out << "<div class=\"swatch\">"
        << "<div class=\"chip\" style=\"background:" << hexWithAlpha (colour) << "\"></div>"
        << "<div class=\"meta\">"
        << "<code>" << escape (role) << "</code>"
        << "<span class=\"hex\">" << hex (colour) << "</span>"
        << "<span class=\"src\">" << escape (source) << "</span>";
    if (! note.empty())
        out << "<span class=\"note\">" << escape (note) << "</span>";
    out << "</div></div>";
    return out.str();
}

std::string contrastBadge (float ratio, float threshold)
{
    const bool passes = ratio >= threshold;
    char buffer[128];
    std::snprintf (buffer, sizeof buffer,
                   "<span class=\"ratio %s\">%.2f:1 %s</span>",
                   passes ? "pass" : "fail", ratio, passes ? "AA" : "FAIL");
    return buffer;
}

} // namespace

int main (int argc, char** argv)
{
    const std::string outputPath = argc > 1 ? argv[1] : "design-system.html";
    namespace dk = seoului::design;

    std::ostringstream css;
    std::ostringstream body;

    // ---------------------------------------------------------------------
    // Foundations: the scales
    // ---------------------------------------------------------------------
    css << ":root{"
        << "--space-xxs:" << dk::space::xxs << "px;--space-xs:" << dk::space::xs << "px;"
        << "--space-sm:" << dk::space::sm << "px;--space-md:" << dk::space::md << "px;"
        << "--space-lg:" << dk::space::lg << "px;--space-xl:" << dk::space::xl << "px;"
        << "--space-xxl:" << dk::space::xxl << "px;--space-xxxl:" << dk::space::xxxl << "px;"
        << "--radius-xs:" << dk::radius::xs << "px;--radius-sm:" << dk::radius::sm << "px;"
        << "--radius-md:" << dk::radius::md << "px;--radius-lg:" << dk::radius::lg << "px;"
        << "--radius-xl:" << dk::radius::xl << "px;--radius-xxl:" << dk::radius::xxl << "px;";
    css << "}";

    body << "<section id=\"scales\"><h2>2. Scales</h2>";

    body << "<h3>Spacing</h3><p>4 px base grid with a 2 px half-step for "
             "hairline offsets. Every margin and padding in the editor maps "
             "to one of these.</p><div class=\"scale-row\">";
    const struct { const char* name; float value; } spaces[] = {
        { "none", dk::space::none }, { "xxs", dk::space::xxs }, { "xs", dk::space::xs },
        { "sm", dk::space::sm }, { "md", dk::space::md }, { "lg", dk::space::lg },
        { "xl", dk::space::xl }, { "xxl", dk::space::xxl }, { "xxxl", dk::space::xxxl }
    };
    for (const auto& s : spaces)
        body << "<div class=\"scale-item\"><div class=\"bar\" style=\"width:"
             << (s.value * 3.0f) << "px\"></div><code>" << s.name << "</code><span>"
             << format (s.value) << "px</span></div>";
    body << "</div>";

    body << "<h3>Corner radius</h3><div class=\"scale-row\">";
    const struct { const char* name; float value; } radii[] = {
        { "none", dk::radius::none }, { "xs", dk::radius::xs }, { "sm", dk::radius::sm },
        { "md", dk::radius::md }, { "lg", dk::radius::lg }, { "xl", dk::radius::xl },
        { "xxl", dk::radius::xxl }
    };
    for (const auto& r : radii)
        body << "<div class=\"scale-item\"><div class=\"box\" style=\"border-radius:"
             << r.value << "px\"></div><code>" << r.name << "</code><span>"
             << format (r.value) << "px</span></div>";
    body << "</div>";

    body << "<h3>Opacity ramp</h3><p>Every translucent structural fill uses one "
             "of these steps, so the glass surfaces read as one material.</p>"
             "<div class=\"scale-row\">";
    const struct { const char* name; float value; } alphas[] = {
        { "whisper", dk::alpha::whisper }, { "glass", dk::alpha::glass },
        { "faint", dk::alpha::faint }, { "track", dk::alpha::track },
        { "hairline", dk::alpha::hairline }, { "soft", dk::alpha::soft },
        { "sheen", dk::alpha::sheen }, { "veil", dk::alpha::veil },
        { "muted", dk::alpha::muted }, { "dim", dk::alpha::dim },
        { "half", dk::alpha::half }, { "bright", dk::alpha::bright },
        { "vivid", dk::alpha::vivid }
    };
    for (const auto& a : alphas)
        body << "<div class=\"scale-item\"><div class=\"box alpha\" style=\"background:rgba(255,255,255,"
             << a.value << ")\"></div><code>" << a.name << "</code><span>"
             << format (a.value) << "</span></div>";
    body << "</div>";

    body << "<h3>Stroke width</h3><div class=\"scale-row\">";
    const struct { const char* name; float value; } strokes[] = {
        { "hairline", dk::stroke::hairline }, { "thin", dk::stroke::thin },
        { "regular", dk::stroke::regular }, { "medium", dk::stroke::medium },
        { "heavy", dk::stroke::heavy }, { "arc", dk::stroke::arc }
    };
    for (const auto& s : strokes)
        body << "<div class=\"scale-item\"><div class=\"box stroke\" style=\"border-width:"
             << s.value << "px\"></div><code>" << s.name << "</code><span>"
             << format (s.value) << "px</span></div>";
    body << "</div></section>";

    // ---------------------------------------------------------------------
    // Typography
    // ---------------------------------------------------------------------
    body << "<section id=\"type\"><h2>3. Typography</h2>"
            "<p>Every family is a macOS system face, so no font embedding is "
            "needed. The brand wordmark keeps one face across all 30 skins; a "
            "skin&rsquo;s own family applies to its interface type.</p>"
            "<div class=\"type-list\">";
    const struct { const char* role; const dk::type::FontSpec* spec; } fonts[] = {
        { "display", &dk::type::display },
        { "signature", &dk::type::signature },
        { "section", &dk::type::section },
        { "label", &dk::type::label },
        { "sectionTight", &dk::type::sectionTight },
        { "value", &dk::type::value },
        { "valueTight", &dk::type::valueTight },
        { "button", &dk::type::button },
        { "mono", &dk::type::mono },
        { "monoTight", &dk::type::monoTight },
        { "chip", &dk::type::chip },
        { "caption", &dk::type::caption },
        { "calligraphy", &dk::type::calligraphy }
    };
    const char* samples[] = { "SEOUL DSP", "aoi yume", "OSCILLATORS", "OSC 1",
                               "WAVETABLE", "0.42", "0.42", "LOAD AUDIO",
                               "24 dB/oct", "24 dB/oct", "3 OSC", "UI TYPE", "\xEC\x84\x9C\xEC\x9A\xB8" };
    for (size_t i = 0; i < sizeof (fonts) / sizeof (fonts[0]); ++i)
    {
        const auto& spec = *fonts[i].spec;
        body << "<div class=\"type-row\"><code>" << fonts[i].role << "</code>"
             << "<span class=\"sample\" style=\"font-family:'" << (spec.family != nullptr ? spec.family : "-apple-system")
             << "';font-weight:" << (std::string (spec.style) == "Bold" ? "700" : "400")
             << ";font-size:" << format (spec.height) << "px;letter-spacing:" << format (spec.kerning) << "em"
             << ";transform:scaleX(" << format (spec.horizontalScale) << ")\">"
             << samples[i] << "</span>"
             << "<span class=\"spec\">"
             << (spec.family != nullptr ? spec.family : "system") << " / " << spec.style
             << " / " << format (spec.height) << "px / kerning " << format (spec.kerning)
             << "</span></div>";
    }
    body << "</div></section>";

    // ---------------------------------------------------------------------
    // Semantic roles, resolved for the reference skin
    // ---------------------------------------------------------------------
    const auto reference = dk::themeFor (seoului::skins()[0]);

    body << "<section id=\"roles\"><h2>4. Semantic colour roles</h2>"
            "<p>A component asks for a role, never for a hex value. The table "
            "below resolves every role for the reference skin.</p>"
            "<div class=\"role-grid\">";
    body << swatch ("surface.backgroundTop", reference.backgroundTop, "skin.backgroundTop");
    body << swatch ("surface.backgroundBottom", reference.backgroundBottom, "skin.backgroundBottom");
    body << swatch ("surface.panel", reference.panel, "skin.panel");
    body << swatch ("surface.panelLine", reference.panelLine, "skin.panelLine");
    body << swatch ("content.text", reference.text, "skin.text");
    body << swatch ("content.textMuted", reference.textMuted, "skin.textDim");
    body << swatch ("accent.primary", reference.accent, "skin.accent");
    body << swatch ("accent.secondary", reference.accentAlt, "skin.accentAlt");
    body << swatch ("structural.glassFill", reference.glassFill, "white @ glass");
    body << swatch ("structural.glassHighlight", reference.glassHighlight, "white @ sheen");
    body << swatch ("structural.hairline", reference.hairline, "white @ hairline");
    body << swatch ("structural.dropShadow", reference.dropShadow, "black @ dim");
    body << swatch ("structural.buttonFill", reference.buttonFill, "white @ faint");
    body << swatch ("structural.buttonPressed", reference.buttonPressed, "accent @ veil");
    body << swatch ("component.knobBody", reference.knobBody, "panel brighter 0.1");
    body << swatch ("signal.safe", reference.meterSafe, "constant across skins");
    body << swatch ("signal.clip", reference.meterClip, "constant across skins");
    body << "</div>";

    body << "<h3>Contrast</h3><p>WCAG 2.1: 4.5 for body text, 3.0 for large "
             "text and for non-text components. Every pair below is asserted "
             "for all 30 skins by the <code>DesignSystem</code> test.</p>"
             "<table class=\"contrast\"><thead><tr><th>Pair</th><th>Threshold</th>"
             "<th>Reference skin</th></tr></thead><tbody>";
    const struct { const char* label; std::uint32_t a; std::uint32_t b; float threshold; } pairs[] = {
        { "text on panel", reference.text, reference.panel, 4.5f },
        { "text on background", reference.text, reference.backgroundBottom, 4.5f },
        { "muted label on background", reference.textMuted, reference.backgroundTop, 3.0f },
        { "accent on background", reference.accent, reference.backgroundBottom, 3.0f },
        { "secondary accent on background", reference.accentAlt, reference.backgroundBottom, 3.0f },
        { "meter label on track", reference.meterLabel, reference.meterTrack, 3.0f },
        { "safe level on track", reference.meterSafe, reference.meterTrack, 3.0f },
        { "clip level on track", reference.meterClip, reference.meterTrack, 3.0f }
    };
    for (const auto& p : pairs)
    {
        body << "<tr><td>" << p.label << "</td><td>" << format (p.threshold) << ":1</td><td>"
             << contrastBadge (dk::contrastRatio (p.a, p.b), p.threshold) << "</td></tr>";
    }
    body << "</tbody></table></section>";

    // ---------------------------------------------------------------------
    // All 30 skins
    // ---------------------------------------------------------------------
    body << "<section id=\"skins\"><h2>5. The 30 skins</h2>"
            "<p>Each skin resolves the same roles to its own palette. The "
            "swatch strip under each name is the resolved theme, so a skin "
            "can be checked without opening the plug-in.</p>"
            "<div class=\"skin-grid\">";
    for (const auto& skin : seoului::skins())
    {
        const auto theme = dk::themeFor (skin);
        const float bodyContrast = dk::contrastRatio (theme.text, theme.backgroundBottom);
        const float mutedContrast = dk::contrastRatio (theme.textMuted, theme.backgroundTop);
        const float accentContrast = dk::contrastRatio (theme.accent, theme.backgroundBottom);
        body << "<div class=\"skin-card\" style=\"background:"
             << hex (theme.backgroundTop) << ";border-color:" << hex (theme.panelLine) << "\">"
             << "<div class=\"skin-name\">" << escape (skin.name) << "</div>"
             << "<div class=\"skin-strip\">"
             << "<span style=\"background:" << hex (theme.backgroundBottom) << "\"></span>"
             << "<span style=\"background:" << hex (theme.panel) << "\"></span>"
             << "<span style=\"background:" << hex (theme.panelLine) << "\"></span>"
             << "<span style=\"background:" << hex (theme.text) << "\"></span>"
             << "<span style=\"background:" << hex (theme.textMuted) << "\"></span>"
             << "<span style=\"background:" << hex (theme.accent) << "\"></span>"
             << "<span style=\"background:" << hex (theme.accentAlt) << "\"></span>"
             << "</div>"
             << "<div class=\"skin-meta\">"
             << "<code>" << escape (skin.fontFamily) << "</code>"
             << "<span>" << format (skin.titleSize) << "px</span>"
             << "<span>knob " << skin.knobStyle << "</span>"
             << "<span>deco " << skin.decoration << "</span>"
             << "<span>" << (skin.glow ? "glow" : "no glow") << "</span>"
             << "</div>"
             << "<div class=\"skin-contrast\">"
             << contrastBadge (bodyContrast, 4.5f)
             << contrastBadge (mutedContrast, 3.0f)
             << contrastBadge (accentContrast, 3.0f)
             << "</div>"
             << "</div>";
    }
    body << "</div></section>";

    // ---------------------------------------------------------------------
    // Component metrics
    // ---------------------------------------------------------------------
    body << "<section id=\"components\"><h2>6. Component metrics</h2>"
            "<p>The geometry each component is built from. These are the "
            "values the editor actually uses.</p><div class=\"metric-grid\">";
    const struct { const char* group; const char* name; float value; const char* unit; } metrics[] = {
        { "knob", "labelInset", dk::knob::labelInset, "px" },
        { "knob", "labelHeight", dk::knob::labelHeight, "px" },
        { "knob", "valueBottomGap", dk::knob::valueBottomGap, "px" },
        { "knob", "valueHeight", dk::knob::valueHeight, "px" },
        { "knob", "dialTrimTop", dk::knob::dialTrimTop, "px" },
        { "knob", "dialTrimBottom", dk::knob::dialTrimBottom, "px" },
        { "knob", "dialInset", dk::knob::dialInset, "px" },
        { "knob", "dialScale", dk::knob::dialScale, "" },
        { "knob", "pointerRatio", dk::knob::pointerRatio, "" },
        { "knob", "arcInset", dk::knob::arcInset, "px" },
        { "knob", "glowSpread", dk::knob::glowSpread, "px" },
        { "knob", "dotCount", (float) dk::knob::dotCount, "" },
        { "button", "inset", dk::button::inset, "px" },
        { "button", "corner", dk::button::corner, "px" },
        { "button", "shadowOffsetY", dk::button::shadowOffsetY, "px" },
        { "button", "highlightHeight", dk::button::highlightHeight, "px" },
        { "button", "textInsetX", dk::button::textInsetX, "px" },
        { "combo", "textLeft", dk::combo::textLeft, "px" },
        { "combo", "textRight", dk::combo::textRight, "px" },
        { "combo", "labelWidthInset", dk::combo::labelWidthInset, "px" },
        { "combo", "arrowRight", dk::combo::arrowRight, "px" },
        { "combo", "narrowWidth", (float) dk::combo::narrowWidth, "px" },
        { "chip", "width", dk::chip::width, "px" },
        { "chip", "height", dk::chip::height, "px" },
        { "chip", "gap", dk::chip::gap, "px" },
        { "meter", "labelWidth", dk::meter::labelWidth, "px" },
        { "meter", "ledWidth", dk::meter::ledWidth, "px" },
        { "meter", "floorDb", dk::meter::floorDb, "dB" },
        { "meter", "refreshHz", (float) dk::meter::refreshHz, "Hz" },
        { "wave", "corner", dk::wave::corner, "px" },
        { "wave", "padX", dk::wave::padX, "px" },
        { "wave", "padY", dk::wave::padY, "px" },
        { "wave", "gridStepX", (float) dk::wave::gridStepX, "px" },
        { "wave", "gridStepY", (float) dk::wave::gridStepY, "px" },
        { "wave", "harmonicBars", dk::wave::harmonicBars, "" },
        { "panel", "corner", dk::panel::corner, "px" },
        { "panel", "accentBarWidth", dk::panel::accentBarWidth, "px" },
        { "panel", "ruleMaxWidth", dk::panel::ruleMaxWidth, "px" },
        { "grid", "contentTop", (float) dk::grid::contentTop, "px" },
        { "grid", "contentBottom", (float) dk::grid::contentBottom, "px" }
    };
    for (const auto& m : metrics)
        body << "<div class=\"metric\"><span class=\"group\">" << m.group << "</span>"
             << "<code>" << m.name << "</code><span class=\"value\">"
             << format (m.value) << (std::string (m.unit).empty() ? "" : std::string (" ") + m.unit)
             << "</span></div>";
    body << "</div></section>";

    // ---------------------------------------------------------------------
    // Assemble the page
    // ---------------------------------------------------------------------
    std::ostringstream page;
    page << "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n"
         << "<meta charset=\"UTF-8\">\n"
         << "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
         << "<title>SEOUL DSP Design System</title>\n<style>\n"
         << "*{box-sizing:border-box;margin:0;padding:0}\n"
         << "body{font-family:-apple-system,'Helvetica Neue',sans-serif;background:#f6f7f9;color:#14181d;"
         << "line-height:1.55;-webkit-font-smoothing:antialiased}\n"
         << "header{background:#0d1117;color:#e8eef5;padding:44px 40px 36px}\n"
         << "header h1{font-size:28px;font-weight:700;letter-spacing:.02em}\n"
         << "header p{color:#8fa3b8;margin-top:8px;max-width:70ch;font-size:14px}\n"
         << "nav{background:#141a22;border-bottom:1px solid #232c38;padding:0 40px;position:sticky;top:0;z-index:10}\n"
         << "nav a{color:#9db0c4;text-decoration:none;font-size:13px;padding:12px 16px;display:inline-block;"
         << "border-bottom:2px solid transparent}\n"
         << "nav a:hover{color:#39d0d8;border-bottom-color:#39d0d8}\n"
         << "main{max-width:1180px;margin:0 auto;padding:0 40px 80px}\n"
         << "section{padding:40px 0;border-bottom:1px solid #e3e7ec}\n"
         << "h2{font-size:20px;font-weight:650;margin-bottom:8px;color:#10151b}\n"
         << "h3{font-size:14px;font-weight:650;margin:26px 0 10px;color:#2c3540;text-transform:uppercase;"
         << "letter-spacing:.06em}\n"
         << "p{color:#55606c;font-size:14px;max-width:78ch;margin-bottom:12px}\n"
         << "code{font-family:Menlo,monospace;font-size:12px;background:#eceff3;padding:1px 5px;border-radius:3px}\n"
         << ".scale-row{display:flex;flex-wrap:wrap;gap:14px;margin:12px 0}\n"
         << ".scale-item{display:flex;flex-direction:column;gap:4px;align-items:flex-start;min-width:88px}\n"
         << ".scale-item .bar{height:10px;background:#39d0d8;border-radius:2px}\n"
         << ".scale-item .box{width:44px;height:44px;border:1px solid #c3cbd4;background:#fff}\n"
         << ".scale-item .box.alpha{background:#39424e}\n"
         << ".scale-item .box.stroke{background:#fff}\n"
         << ".scale-item span{font-size:11px;color:#6b7682;font-family:Menlo,monospace}\n"
         << ".type-list{display:flex;flex-direction:column;gap:2px;margin-top:12px}\n"
         << ".type-row{display:grid;grid-template-columns:120px 1fr 300px;align-items:baseline;gap:16px;"
         << "padding:8px 0;border-bottom:1px solid #eef1f4}\n"
         << ".type-row .sample{color:#10151b;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}\n"
         << ".type-row .spec{font-family:Menlo,monospace;font-size:11px;color:#6b7682;text-align:right}\n"
         << ".role-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(250px,1fr));gap:8px;margin-top:12px}\n"
         << ".swatch{display:flex;gap:10px;align-items:center;background:#fff;border:1px solid #e3e7ec;"
         << "border-radius:6px;padding:8px}\n"
         << ".swatch .chip{width:38px;height:38px;border-radius:5px;border:1px solid rgba(0,0,0,.12);flex:none}\n"
         << ".swatch .meta{display:flex;flex-direction:column;gap:1px;min-width:0}\n"
         << ".swatch .hex{font-family:Menlo,monospace;font-size:11px;color:#2c3540}\n"
         << ".swatch .src{font-size:10px;color:#8a95a1}\n"
         << ".swatch .note{font-size:10px;color:#8a95a1}\n"
         << "table.contrast{border-collapse:collapse;margin-top:12px;font-size:13px;width:100%;max-width:640px}\n"
         << "table.contrast th{text-align:left;font-size:11px;text-transform:uppercase;letter-spacing:.05em;"
         << "color:#6b7682;border-bottom:1px solid #d8dee5;padding:6px 10px}\n"
         << "table.contrast td{padding:6px 10px;border-bottom:1px solid #eef1f4}\n"
         << ".ratio{font-family:Menlo,monospace;font-size:11px;padding:2px 7px;border-radius:3px}\n"
         << ".ratio.pass{background:#e3f6ec;color:#1c7a4d}\n"
         << ".ratio.fail{background:#fdeaea;color:#b3261e}\n"
         << ".skin-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(250px,1fr));gap:10px;margin-top:14px}\n"
         << ".skin-card{border:1px solid;border-radius:8px;padding:12px;color:#d8e4f0}\n"
         << ".skin-name{font-size:13px;font-weight:650;margin-bottom:8px}\n"
         << ".skin-strip{display:flex;height:22px;border-radius:4px;overflow:hidden;margin-bottom:8px}\n"
         << ".skin-strip span{flex:1}\n"
         << ".skin-meta{display:flex;flex-wrap:wrap;gap:6px;font-size:10px;opacity:.72;margin-bottom:6px}\n"
         << ".skin-meta code{background:rgba(255,255,255,.12);color:inherit;font-size:10px}\n"
         << ".skin-contrast{display:flex;flex-wrap:wrap;gap:4px}\n"
         << ".skin-contrast .ratio{background:rgba(255,255,255,.12);color:inherit}\n"
         << ".metric-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(190px,1fr));gap:6px;margin-top:12px}\n"
         << ".metric{display:flex;align-items:baseline;gap:8px;background:#fff;border:1px solid #e3e7ec;"
         << "border-radius:5px;padding:6px 10px;font-size:12px}\n"
         << ".metric .group{font-size:10px;text-transform:uppercase;letter-spacing:.05em;color:#8a95a1;min-width:44px}\n"
         << ".metric .value{margin-left:auto;font-family:Menlo,monospace;font-size:11px;color:#2c3540}\n"
         << "</style>\n</head>\n<body>\n"
         << "<header><h1>SEOUL DSP &mdash; Design System</h1>"
         << "<p>The token layer that drives the plug-in editor. Generated from "
         << "<code>Source/DesignTokens.h</code>, so this page and the shipping "
         << "binary cannot disagree.</p></header>\n"
         << "<nav><a href=\"#layers\">1. Layers</a><a href=\"#scales\">2. Scales</a>"
         << "<a href=\"#type\">3. Typography</a><a href=\"#roles\">4. Colour roles</a>"
         << "<a href=\"#skins\">5. Skins</a><a href=\"#components\">6. Components</a></nav>\n"
         << "<main>\n"
         << "<section id=\"layers\"><h2>1. Layers</h2>"
         << "<p>Tokens are declared in three layers and resolve in that order. A "
         << "component only ever asks for a semantic role or a component "
         << "metric; it never names a hex value and never branches on a skin.</p>"
         << "<div class=\"role-grid\">"
         << "<div class=\"swatch\"><div class=\"meta\"><code>1. Primitive</code>"
         << "<span class=\"src\">The raw palette in <code>EditorTypes.h</code>. Eight colours, one font family and a title size per skin.</span></div></div>"
         << "<div class=\"swatch\"><div class=\"meta\"><code>2. Semantic</code>"
         << "<span class=\"src\">Role names: surface, content, accent, structural, signal. Resolved from the primitives by <code>themeFor()</code>.</span></div></div>"
         << "<div class=\"swatch\"><div class=\"meta\"><code>3. Component</code>"
         << "<span class=\"src\">Geometry and materials for the knob, button, combo, chip, meter, wave editor and panel.</span></div></div>"
         << "</div></section>\n"
         << body.str()
         << "</main>\n</body>\n</html>\n";

    std::ofstream out (outputPath);
    if (! out)
    {
        std::fprintf (stderr, "cannot write %s\n", outputPath.c_str());
        return 1;
    }
    out << page.str();
    std::cout << "wrote " << outputPath << "\n";
    return 0;
}
