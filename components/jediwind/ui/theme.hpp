#ifndef OPENMW_COMPONENTS_JEDIWIND_UI_THEME_H
#define OPENMW_COMPONENTS_JEDIWIND_UI_THEME_H

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

/// Jediwind's own interface look, a terminal's display: line art on a dark
/// screen, filled blocks, cut (chamfered) corners, scan lines and lights that
/// move, drawn in code in place of Morrowind's interface textures. Nothing here
/// comes from another game's or a film's art.
namespace Jediwind::Ui
{
    /// RGBA pixels, 8 bits a channel, not premultiplied, top row first (the
    /// orientation OpenMW gives every image it loads).
    struct ThemeImage
    {
        int mWidth = 0;
        int mHeight = 0;
        std::vector<std::uint8_t> mPixels;

        std::array<std::uint8_t, 4> pixel(int x, int y) const;
    };

    /// What the theme draws for one interface texture.
    enum class ThemeKind
    {
        None,
        ThinBorder, ///< thin window and box borders
        ThickBorder, ///< main window borders
        HeadBlock, ///< the block behind a window's title
        ButtonFrame, ///< text button borders
        ButtonUp, ///< raised list and tab buttons
        ButtonDown, ///< pressed list and tab buttons
        Bar, ///< health, magicka, fatigue and progress bars (tinted by the skin)
        ScrollArrow, ///< scroll bar arrows
        ScrollThumb, ///< scroll bar thumbs
        Crosshair,
        MenuPlate, ///< main menu buttons (their captions are drawn as text over them)
        Backdrop, ///< main menu background and loading screens
        // Jediwind's own HUD art (scripts/jediwind/hud.lua), under textures/jediwind/;
        // no such file exists: the theme draws it at its own size.
        HudFrame, ///< 48 x 48 frame atlas, sliced 16 / 16 / 16 by the HUD (light: blue lines; dark: red)
        HudEmblem, ///< 128 x 128 emblem, white to be tinted (light: a winged sun; dark: an angular sigil)
        HudGlyph, ///< 64 x 64 Force power glyph, white to be tinted
        HudBar, ///< 8 x 16 meter segment (six pixels and a gap), white to be tinted, tiled along a meter
        Scanlines, ///< 8 x 128 scan lines with a rolling band of light, tiled over a window or HUD panel
    };

    /// Which part of a frame a texture is, or the arrow's direction, or the plate's state.
    enum class ThemePart
    {
        Whole,
        Top,
        Bottom,
        Left,
        Right,
        TopLeft,
        TopRight,
        BottomLeft,
        BottomRight,
        Middle,
        Over, ///< menu plate under the mouse
        Pressed, ///< menu plate pressed
    };

    struct ThemeTexture
    {
        ThemeKind mKind = ThemeKind::None;
        ThemePart mPart = ThemePart::Whole;
        bool mTitle = false; ///< backdrop carries the Jediwind wordmark (main menu)
        unsigned mSeed = 0; ///< backdrop variation (each loading screen differs)
        bool mDark = false; ///< HUD frame and emblem: the dark side's
        /// Emblem in the current side's colours: 1 for window titles
        /// (emblem_window), 2 for faint watermarks (emblem_watermark); 0 white.
        int mSideEmblem = 0;
        int mGlyph = 0; ///< HUD glyph: index into hudGlyphNames()
        bool mWindowOnly = false; ///< scan lines for windows: blank without the interface theme
    };

    /// Classifies a normalized VFS path (lower case, '/' separators), e.g.
    /// "textures/menu_thick_border_top.dds" or "splash/splash_bonelord.tga".
    /// Kind None: the theme leaves the texture alone.
    ThemeTexture classifyThemeTexture(std::string_view path);

    /// Which side's look the window art is drawn in: light (blue lines, white
    /// highlights, red markers) or dark (red lines, amber markers). Set before textures
    /// load; when it changes, redraw what dependsOnSide().
    void setThemeSide(bool dark);
    bool themeSideDark();

    /// Whether a texture looks different on the other side (loading screen
    /// backdrops do too, but are left until the next start: they are slow to draw).
    bool dependsOnSide(const ThemeTexture& texture);

    /// The clock for what moves: the lights running along window borders, the
    /// line rolling down title strips, the scan lines' band, the HUD frames'
    /// pulse. After setting it, redraw what dependsOnTime().
    void setThemeTime(float seconds);
    bool dependsOnTime(const ThemeTexture& texture);

    /// The HUD's own textures: textures/jediwind/hud_frame_<light|dark>.dds,
    /// emblem_<light|dark>.dds, glyph_<power>.dds (a name from hudGlyphNames())
    /// hud_bar.dds and scanlines_<window|hud>.dds. Drawn whether or not the interface theme is on.
    bool isHudTexture(const ThemeTexture& texture);

    /// The size the HUD's own textures are drawn at; {0, 0} for any other kind.
    std::pair<int, int> hudTextureSize(const ThemeTexture& texture);

    /// Force power names with a HUD glyph, in glyph index order.
    const std::vector<std::string_view>& hudGlyphNames();

    /// Draws the theme's version of a texture at the size of the original, so skins
    /// that address it in pixels still line up. Empty for kind None or a zero size.
    std::optional<ThemeImage> drawThemeTexture(const ThemeTexture& texture, int width, int height);

    /// Font colour fallbacks (FontColor_color_<name> = "r,g,b") the theme replaces.
    /// The journal's colours are left alone: the journal is still a paper book.
    const std::vector<std::pair<std::string_view, std::string_view>>& themeFontColours();

    /// Main menu button ids (as in OpenMW's main menu) and their l10n keys in the
    /// Jediwind context, for the captions drawn over the theme's plates.
    std::string_view menuCaptionKey(std::string_view buttonId);
}

#endif
