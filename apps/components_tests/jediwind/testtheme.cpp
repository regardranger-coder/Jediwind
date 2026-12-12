#include <components/jediwind/ui/theme.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

namespace
{
    using namespace Jediwind::Ui;

    int brightness(const std::array<std::uint8_t, 4>& p)
    {
        return p[0] + p[1] + p[2];
    }

    TEST(JediwindThemeTest, classifiesInterfaceTextures)
    {
        EXPECT_EQ(classifyThemeTexture("textures/menu_thin_border_top.dds").mKind, ThemeKind::ThinBorder);
        EXPECT_EQ(classifyThemeTexture("textures/menu_thin_border_top.dds").mPart, ThemePart::Top);
        const ThemeTexture corner = classifyThemeTexture("textures/menu_thick_border_bottom_right_corner.dds");
        EXPECT_EQ(corner.mKind, ThemeKind::ThickBorder);
        EXPECT_EQ(corner.mPart, ThemePart::BottomRight);
        EXPECT_EQ(classifyThemeTexture("textures/menu_head_block_middle.dds").mPart, ThemePart::Middle);
        EXPECT_EQ(classifyThemeTexture("textures/menu_rightbuttondown_top_left.dds").mPart, ThemePart::TopLeft);
        EXPECT_EQ(classifyThemeTexture("textures/menu_rightbuttonup_center.dds").mKind, ThemeKind::ButtonUp);
        EXPECT_EQ(classifyThemeTexture("textures/menu_button_frame_left.dds").mKind, ThemeKind::ButtonFrame);
        EXPECT_EQ(classifyThemeTexture("textures/menu_bar_gray.dds").mKind, ThemeKind::Bar);
        EXPECT_EQ(classifyThemeTexture("textures/omw_menu_scroll_down.dds").mPart, ThemePart::Bottom);
        EXPECT_EQ(classifyThemeTexture("textures/omw_menu_scroll_center_h.dds").mKind, ThemeKind::ScrollThumb);
        EXPECT_EQ(classifyThemeTexture("textures/target.dds").mKind, ThemeKind::Crosshair);
        EXPECT_EQ(classifyThemeTexture("textures/menu_newgame_over.dds").mKind, ThemeKind::MenuPlate);
        EXPECT_EQ(classifyThemeTexture("textures/menu_newgame_over.dds").mPart, ThemePart::Over);
        EXPECT_EQ(classifyThemeTexture("textures/menu_exitgame_pressed.dds").mPart, ThemePart::Pressed);
        EXPECT_EQ(classifyThemeTexture("textures/menu_options.dds").mPart, ThemePart::Whole);

        const ThemeTexture menu = classifyThemeTexture("textures/menu_morrowind.dds");
        EXPECT_EQ(menu.mKind, ThemeKind::Backdrop);
        EXPECT_TRUE(menu.mTitle);
        const ThemeTexture splash1 = classifyThemeTexture("splash/splash_bonelord.tga");
        const ThemeTexture splash2 = classifyThemeTexture("splash/splash_guar.tga");
        EXPECT_EQ(splash1.mKind, ThemeKind::Backdrop);
        EXPECT_FALSE(splash1.mTitle);
        EXPECT_NE(splash1.mSeed, splash2.mSeed);
    }

    TEST(JediwindThemeTest, leavesOtherTexturesAlone)
    {
        // The journal and books stay paper; icons, the compass and unknown parts are untouched.
        for (const char* path : { "textures/tx_menubook.dds", "textures/scroll.dds", "textures/compass.dds",
                 "textures/menu_icon_magic.dds", "textures/menu_thin_border_sideways.dds", "icons/k/tx_sword.dds",
                 "textures/menu_unknownbutton.dds", "meshes/menu_bar_gray.dds" })
        {
            EXPECT_EQ(classifyThemeTexture(path).mKind, ThemeKind::None) << path;
            EXPECT_FALSE(drawThemeTexture(classifyThemeTexture(path), 16, 16)) << path;
        }
        EXPECT_FALSE(drawThemeTexture(classifyThemeTexture("textures/menu_bar_gray.dds"), 0, 16));
    }

    TEST(JediwindThemeTest, drawsAtTheOriginalSize)
    {
        const auto image = drawThemeTexture(classifyThemeTexture("textures/menu_thick_border_left.dds"), 6, 128);
        ASSERT_TRUE(image);
        EXPECT_EQ(image->mWidth, 6);
        EXPECT_EQ(image->mHeight, 128);
        EXPECT_EQ(image->mPixels.size(), 6u * 128u * 4u);
    }

    TEST(JediwindThemeTest, bordersHaveALightLineDownTheirMiddle)
    {
        const auto top = drawThemeTexture(classifyThemeTexture("textures/menu_thin_border_top.dds"), 32, 5);
        ASSERT_TRUE(top);
        EXPECT_GT(brightness(top->pixel(10, 2)), brightness(top->pixel(10, 0)));
        EXPECT_GT(top->pixel(10, 2)[2], top->pixel(10, 2)[0]); // the light side's display blue: more blue than red
        EXPECT_GT(top->pixel(10, 0)[3], 200); // the band is nearly opaque
    }

    TEST(JediwindThemeTest, cornersAreCutAt45Degrees)
    {
        const auto corner
            = drawThemeTexture(classifyThemeTexture("textures/menu_thick_border_top_left_corner.dds"), 8, 8);
        ASSERT_TRUE(corner);
        EXPECT_EQ(corner->pixel(0, 0)[3], 0); // outer corner cut away
        EXPECT_GT(corner->pixel(7, 7)[3], 200); // inner corner filled
        // The cut carries the accent, the display's brightest line.
        const auto onCut = corner->pixel(3, 4);
        EXPECT_GT(onCut[3], 200);
        EXPECT_GT(brightness(onCut), 600);

        const auto other
            = drawThemeTexture(classifyThemeTexture("textures/menu_thin_border_bottom_right_corner.dds"), 4, 4);
        ASSERT_TRUE(other);
        EXPECT_EQ(other->pixel(3, 3)[3], 0);
        EXPECT_GT(other->pixel(0, 0)[3], 200);
    }

    TEST(JediwindThemeTest, barsAreGreyScanLinesForTheSkinToTint)
    {
        const auto bar = drawThemeTexture(classifyThemeTexture("textures/menu_bar_gray.dds"), 16, 16);
        ASSERT_TRUE(bar);
        for (int y = 0; y < 16; ++y)
        {
            const auto p = bar->pixel(5, y);
            EXPECT_EQ(p[0], p[1]);
            EXPECT_EQ(p[1], p[2]);
            EXPECT_EQ(p[3], 255);
        }
        EXPECT_GT(bar->pixel(5, 2)[0], bar->pixel(5, 3)[0]); // every other row is dimmer
        EXPECT_EQ(bar->pixel(5, 2)[0], bar->pixel(5, 4)[0]);
    }

    TEST(JediwindThemeTest, crosshairIsOpenInTheMiddleOfItsTicks)
    {
        const auto cross = drawThemeTexture(classifyThemeTexture("textures/target.dds"), 32, 32);
        ASSERT_TRUE(cross);
        EXPECT_GT(cross->pixel(16, 16)[3], 128); // centre dot
        EXPECT_EQ(cross->pixel(16, 12)[3], 0); // gap between dot and tick
        EXPECT_GT(cross->pixel(16, 4)[3], 128); // upper tick
        EXPECT_EQ(cross->pixel(2, 2)[3], 0); // corners empty
    }

    TEST(JediwindThemeTest, menuPlatesLightUpUnderTheMouse)
    {
        const auto normal = drawThemeTexture(classifyThemeTexture("textures/menu_newgame.dds"), 256, 64);
        const auto over = drawThemeTexture(classifyThemeTexture("textures/menu_newgame_over.dds"), 256, 64);
        const auto pressed = drawThemeTexture(classifyThemeTexture("textures/menu_newgame_pressed.dds"), 256, 64);
        ASSERT_TRUE(normal && over && pressed);
        const int y = 24;
        EXPECT_GT(brightness(over->pixel(128, y)), brightness(normal->pixel(128, y)));
        EXPECT_GT(brightness(pressed->pixel(128, y)), brightness(over->pixel(128, y)));
        EXPECT_EQ(normal->pixel(0, 0)[3], 0);
        EXPECT_EQ(normal->pixel(128, 60)[3], 0); // the bottom quarter, which the menu trims, stays empty
    }

    TEST(JediwindThemeTest, backdropsAreOpaqueAndDiffer)
    {
        const auto a = drawThemeTexture(classifyThemeTexture("splash/splash_bonelord.tga"), 128, 96);
        const auto b = drawThemeTexture(classifyThemeTexture("splash/splash_guar.tga"), 128, 96);
        const auto title = drawThemeTexture(classifyThemeTexture("textures/menu_morrowind.dds"), 128, 96);
        ASSERT_TRUE(a && b && title);
        for (int y = 0; y < 96; y += 7)
            for (int x = 0; x < 128; x += 7)
                EXPECT_EQ(a->pixel(x, y)[3], 255);
        EXPECT_NE(a->mPixels, b->mPixels);
        // The wordmark sits a quarter of the way down the main menu's backdrop.
        int lit = 0;
        for (int x = 0; x < 128; ++x)
            lit += brightness(title->pixel(x, 25)) > 450 ? 1 : 0;
        EXPECT_GT(lit, 5);
    }

    TEST(JediwindThemeTest, fontColoursAreValidAndLeaveTheJournalAlone)
    {
        bool background = false;
        for (const auto& [name, value] : themeFontColours())
        {
            EXPECT_TRUE(name.starts_with("FontColor_color_")) << name;
            EXPECT_EQ(name.find("journal"), std::string_view::npos) << name;
            background = background || name == "FontColor_color_background";
            std::istringstream stream{ std::string(value) };
            int r = -1, g = -1, b = -1;
            char c1 = 0, c2 = 0;
            stream >> r >> c1 >> g >> c2 >> b;
            EXPECT_TRUE(stream && c1 == ',' && c2 == ',') << value;
            for (const int channel : { r, g, b })
            {
                EXPECT_GE(channel, 0);
                EXPECT_LE(channel, 255);
            }
        }
        EXPECT_TRUE(background);
    }

    TEST(JediwindThemeTest, everyMenuButtonHasACaption)
    {
        for (const char* id : { "return", "newgame", "savegame", "loadgame", "options", "credits", "exitgame" })
            EXPECT_FALSE(menuCaptionKey(id).empty()) << id;
        EXPECT_TRUE(menuCaptionKey("unknown").empty());
    }

    TEST(JediwindThemeTest, classifiesTheHudsOwnArt)
    {
        const ThemeTexture light = classifyThemeTexture("textures/jediwind/hud_frame_light.dds");
        EXPECT_EQ(light.mKind, ThemeKind::HudFrame);
        EXPECT_FALSE(light.mDark);
        EXPECT_TRUE(classifyThemeTexture("textures/jediwind/hud_frame_dark.dds").mDark);
        EXPECT_EQ(classifyThemeTexture("textures/jediwind/emblem_dark.dds").mKind, ThemeKind::HudEmblem);
        EXPECT_EQ(classifyThemeTexture("textures/jediwind/hud_bar.dds").mKind, ThemeKind::HudBar);
        EXPECT_EQ(classifyThemeTexture("textures/jediwind/glyph_unknown.dds").mKind, ThemeKind::None);
        EXPECT_FALSE(isHudTexture(classifyThemeTexture("textures/menu_bar_gray.dds")));
        for (std::size_t i = 0; i < hudGlyphNames().size(); ++i)
        {
            const ThemeTexture glyph
                = classifyThemeTexture("textures/jediwind/glyph_" + std::string(hudGlyphNames()[i]) + ".dds");
            EXPECT_EQ(glyph.mKind, ThemeKind::HudGlyph);
            EXPECT_EQ(glyph.mGlyph, static_cast<int>(i));
        }
        EXPECT_EQ(hudGlyphNames().size(), 14u);
    }

    TEST(JediwindThemeTest, drawsTheHudsArtAtItsOwnSize)
    {
        auto coverage = [](const ThemeImage& image) {
            int opaque = 0;
            for (int y = 0; y < image.mHeight; ++y)
                for (int x = 0; x < image.mWidth; ++x)
                    opaque += image.pixel(x, y)[3] > 128 ? 1 : 0;
            return static_cast<float>(opaque) / static_cast<float>(image.mWidth * image.mHeight);
        };
        std::vector<std::string> paths = { "hud_frame_light", "hud_frame_dark", "emblem_light", "emblem_dark", "hud_bar" };
        for (std::string_view name : hudGlyphNames())
            paths.push_back("glyph_" + std::string(name));
        for (const std::string& stem : paths)
        {
            const ThemeTexture texture = classifyThemeTexture("textures/jediwind/" + stem + ".dds");
            const auto [width, height] = hudTextureSize(texture);
            ASSERT_GT(width, 0) << stem;
            const std::optional<ThemeImage> image = drawThemeTexture(texture, width, height);
            ASSERT_TRUE(image) << stem;
            EXPECT_EQ(image->mWidth, width) << stem;
            const float covered = coverage(*image);
            EXPECT_GT(covered, 0.02f) << stem; // something is drawn
            if (stem.starts_with("glyph_") || stem.starts_with("emblem_"))
                EXPECT_LT(covered, 0.6f) << stem; // a symbol, not a block
        }
        // Frames are a thin light line round a dark, see-through screen, cut at the corner.
        const ThemeImage frame = *drawThemeTexture(classifyThemeTexture("textures/jediwind/hud_frame_light.dds"), 48, 48);
        EXPECT_EQ(frame.pixel(0, 0)[3], 0);
        EXPECT_GT(frame.pixel(24, 1)[3], 200);
        EXPECT_GT(brightness(frame.pixel(24, 1)), brightness(frame.pixel(24, 24)) + 200);
        EXPECT_LT(frame.pixel(24, 24)[3], 230);
        // A meter segment ends in a gap, so the tiled fill reads as segments.
        const ThemeImage bar = *drawThemeTexture(classifyThemeTexture("textures/jediwind/hud_bar.dds"), 8, 16);
        EXPECT_EQ(bar.pixel(0, 4)[3], 255);
        EXPECT_EQ(bar.pixel(7, 4)[3], 0);
    }

    TEST(JediwindThemeTest, theDisplayMovesWithTheClock)
    {
        const ThemeTexture windowLines = classifyThemeTexture("textures/jediwind/scanlines_window.dds");
        const ThemeTexture hudLines = classifyThemeTexture("textures/jediwind/scanlines_hud.dds");
        EXPECT_EQ(windowLines.mKind, ThemeKind::Scanlines);
        EXPECT_TRUE(windowLines.mWindowOnly);
        EXPECT_FALSE(hudLines.mWindowOnly);
        EXPECT_TRUE(isHudTexture(hudLines));
        EXPECT_TRUE(dependsOnSide(hudLines));

        EXPECT_TRUE(dependsOnTime(windowLines));
        EXPECT_TRUE(dependsOnTime(classifyThemeTexture("textures/menu_thick_border_top.dds")));
        EXPECT_TRUE(dependsOnTime(classifyThemeTexture("textures/menu_head_block_middle.dds")));
        EXPECT_TRUE(dependsOnTime(classifyThemeTexture("textures/jediwind/hud_frame_dark.dds")));
        EXPECT_FALSE(dependsOnTime(classifyThemeTexture("textures/menu_thick_border_top_left_corner.dds")));
        EXPECT_FALSE(dependsOnTime(classifyThemeTexture("textures/menu_thin_border_top.dds")));
        EXPECT_FALSE(dependsOnTime(classifyThemeTexture("splash/splash_guar.tga")));
        EXPECT_FALSE(dependsOnTime(classifyThemeTexture("textures/jediwind/glyph_push.dds")));

        const auto [width, height] = hudTextureSize(windowLines);
        ASSERT_GT(height, width); // a tall tile: the band of light has room to roll
        const ThemeTexture border = classifyThemeTexture("textures/menu_thick_border_top.dds");
        setThemeTime(0.f);
        const auto linesThen = drawThemeTexture(windowLines, width, height);
        const auto borderThen = drawThemeTexture(border, 32, 4);
        setThemeTime(1.3f);
        const auto linesNow = drawThemeTexture(windowLines, width, height);
        const auto borderNow = drawThemeTexture(border, 32, 4);
        setThemeTime(0.f);
        ASSERT_TRUE(linesThen && linesNow && borderThen && borderNow);
        EXPECT_NE(linesThen->mPixels, linesNow->mPixels);
        EXPECT_NE(borderThen->mPixels, borderNow->mPixels);
        // Scan lines only darken and tint: most of the tile stays see-through.
        int strong = 0;
        for (std::size_t i = 3; i < linesNow->mPixels.size(); i += 4)
            strong += linesNow->mPixels[i] > 96 ? 1 : 0;
        EXPECT_EQ(strong, 0);
    }

    TEST(JediwindThemeTest, windowArtTakesTheSidesColours)
    {
        const ThemeTexture border = classifyThemeTexture("textures/menu_thin_border_top.dds");
        EXPECT_TRUE(dependsOnSide(border));
        EXPECT_FALSE(dependsOnSide(classifyThemeTexture("textures/jediwind/hud_frame_dark.dds")));
        EXPECT_FALSE(themeSideDark());

        const auto light = drawThemeTexture(border, 32, 5);
        setThemeSide(true);
        const auto dark = drawThemeTexture(border, 32, 5);
        setThemeSide(false);
        ASSERT_TRUE(light && dark);
        // The light side's blue line has much more green than the dark side's red.
        const auto gold = light->pixel(10, 2);
        const auto ember = dark->pixel(10, 2);
        EXPECT_GT(gold[1] * 2, gold[0]);
        EXPECT_LT(ember[1] * 2, ember[0]);
    }

    TEST(JediwindThemeTest, windowEmblemsFollowTheSide)
    {
        const ThemeTexture title = classifyThemeTexture("textures/jediwind/emblem_window.dds");
        const ThemeTexture watermark = classifyThemeTexture("textures/jediwind/emblem_watermark.dds");
        EXPECT_EQ(title.mKind, ThemeKind::HudEmblem);
        EXPECT_EQ(title.mSideEmblem, 1);
        EXPECT_EQ(watermark.mSideEmblem, 2);
        EXPECT_TRUE(dependsOnSide(title));
        EXPECT_TRUE(dependsOnSide(watermark));
        EXPECT_FALSE(dependsOnSide(classifyThemeTexture("textures/jediwind/emblem_light.dds")));

        const auto [width, height] = hudTextureSize(title);
        const auto titleImage = drawThemeTexture(title, width, height);
        const auto watermarkImage = drawThemeTexture(watermark, width, height);
        ASSERT_TRUE(titleImage && watermarkImage);
        int titleAlpha = 0;
        int watermarkAlpha = 0;
        for (std::size_t i = 3; i < titleImage->mPixels.size(); i += 4)
        {
            titleAlpha = std::max<int>(titleAlpha, titleImage->mPixels[i]);
            watermarkAlpha = std::max<int>(watermarkAlpha, watermarkImage->mPixels[i]);
        }
        EXPECT_GT(titleAlpha, 200); // the title's emblem is solid
        EXPECT_GT(watermarkAlpha, 0); // the watermark is there but faint
        EXPECT_LT(watermarkAlpha, 40);
    }

    // Not a check: with JEDIWIND_THEME_DUMP set to a folder, writes the theme's art there as
    // PPM pictures (over black; alpha is dropped) to look at without starting the game.
    TEST(JediwindThemeTest, dumpsItsArtWhenAsked)
    {
        const char* folder = std::getenv("JEDIWIND_THEME_DUMP");
        if (folder == nullptr || *folder == '\0')
            return;
        struct Item
        {
            const char* mPath;
            int mWidth;
            int mHeight;
        };
        const Item items[] = {
            { "splash/splash_bonelord.tga", 1024, 512 },
            { "splash/splash_guar.tga", 1024, 512 },
            { "textures/menu_morrowind.dds", 1024, 512 },
            { "textures/menu_thick_border_top.dds", 64, 4 },
            { "textures/menu_head_block_middle.dds", 32, 20 },
            { "textures/jediwind/hud_frame_light.dds", 48, 48 },
            { "textures/jediwind/hud_frame_dark.dds", 48, 48 },
            { "textures/jediwind/scanlines_hud.dds", 8, 128 },
        };
        for (const bool dark : { false, true })
        {
            setThemeSide(dark);
            for (const Item& item : items)
            {
                const auto image = drawThemeTexture(classifyThemeTexture(item.mPath), item.mWidth, item.mHeight);
                ASSERT_TRUE(image) << item.mPath;
                std::string name(item.mPath);
                name = name.substr(name.find_last_of('/') + 1);
                name = name.substr(0, name.find_last_of('.'));
                std::ofstream out(std::string(folder) + "/" + name + (dark ? "-dark.ppm" : "-light.ppm"), std::ios::binary);
                out << "P6\n" << image->mWidth << " " << image->mHeight << "\n255\n";
                for (std::size_t i = 0; i + 3 < image->mPixels.size(); i += 4)
                    for (int c = 0; c < 3; ++c)
                        out.put(static_cast<char>(image->mPixels[i + c] * image->mPixels[i + 3] / 255));
            }
        }
        setThemeSide(false);
    }
}