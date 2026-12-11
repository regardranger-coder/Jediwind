#ifndef OPENMW_GAME_MWGUI_MAINMENU_H
#define OPENMW_GAME_MWGUI_MAINMENU_H

#include <array>
#include <memory>
#include <optional>

#include "savegamedialog.hpp"
#include "windowbase.hpp"

namespace Gui
{
    class ImageButton;
}

namespace VFS
{
    class Manager;
}

namespace osg
{
    class Group;
}

namespace Resource
{
    class ResourceSystem;
}

namespace MWRender
{
    class MenuCharacterPreview;
}

namespace MyGUIPlatform
{
    class OSGTexture;
}

namespace MWGui
{

    class BackgroundImage;
    class VideoWidget;
    class MenuVideo
    {
        MyGUI::ImageBox* mVideoBackground;
        VideoWidget* mVideo;
        std::string mPath;

    public:
        MenuVideo(const VFS::Manager* vfs, std::string_view path);
        void resize(int w, int h);
        void update();
        ~MenuVideo();
    };

    class MainMenu : public WindowBase
    {
        int mWidth;
        int mHeight;

        const bool mHasArtworkMenu;
        const bool mHasAnimatedMenu;

    public:
        MainMenu(int w, int h, const VFS::Manager* vfs, const std::string& versionDescription, osg::Group* scene,
            Resource::ResourceSystem* resourceSystem);
        ~MainMenu() override;

        void onResChange(int w, int h) override;
        void onFrame(float duration) override;
        bool onControllerButtonEvent(const SDL_ControllerButtonEvent& arg) override;

        void setVisible(bool visible) override;

        bool exit() override;

    private:
        const VFS::Manager* mVFS;
        osg::Group* mScene;
        Resource::ResourceSystem* mResourceSystem;

        MyGUI::Widget* mButtonBox;
        MyGUI::TextBox* mVersionText;
        MyGUI::Widget* mArtworkBox = nullptr;
        MyGUI::ImageBox* mUnavailableLoad = nullptr;
        std::array<Gui::ImageButton*, 5> mArtworkButtons{};
        bool mChoosingMovie = false;

        // The artwork menu: its backdrop, and in front of it the player's character and the smoke at its feet.
        MyGUI::ImageBox* mBackdrop = nullptr;
        MyGUI::ImageBox* mBackdropArt = nullptr;
        MyGUI::ImageBox* mCharacterImage = nullptr;
        MyGUI::ImageBox* mFog = nullptr;
        std::unique_ptr<MWRender::MenuCharacterPreview> mCharacter;
        std::unique_ptr<MyGUIPlatform::OSGTexture> mCharacterTexture;
        bool mCharacterFailed = false;

        BackgroundImage* mBackground;

        std::optional<MenuVideo> mVideo; // For animated main menus

        std::map<std::string, Gui::ImageButton*, std::less<>> mButtons;

        void onButtonClicked(MyGUI::Widget* sender);
        void onNewGameConfirmed();
        void onExitConfirmed();

        void showBackground(bool show);

        void updateMenu();
        void updateArtworkMenu(bool canLoad);
        void showCharacter();
        void showFog();
        void hideCharacter();

        std::unique_ptr<SaveGameDialog> mSaveGameDialog;
    };

}

#endif
