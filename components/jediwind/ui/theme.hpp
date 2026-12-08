#ifndef OPENMW_COMPONENTS_JEDIWIND_UI_THEME_H
#define OPENMW_COMPONENTS_JEDIWIND_UI_THEME_H

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

/// Jediwind's own interface look: dark gunmetal panels, cyan light lines, amber
/// accents and cut (chamfered) corners, drawn in code in place of Morrowind's
/// interface textures. Nothing here comes from another game's art.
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
    };

    /// Classifies a normalized VFS path (lower case, '/' separators), e.g.
    /// "textures/menu_thick_border_top.dds" or "splash/splash_bonelord.tga".
    /// Kind None: the theme leaves the texture alone.
    ThemeTexture classifyThemeTexture(std::string_view path);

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
