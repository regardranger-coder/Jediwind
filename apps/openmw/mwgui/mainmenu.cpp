#include "mainmenu.hpp"

#include <cstdlib>

#include <algorithm>
#include <cmath>

#include <MyGUI_Gui.h>
#include <MyGUI_InputManager.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_TextBox.h>

#include <osg/Group>
#include <osg/Texture2D>

#include <components/debug/debuglog.hpp>
#include <components/esm3/esmreader.hpp>
#include <components/esm3/loadnpc.hpp>
#include <components/esm3/player.hpp>
#include <components/esm3/savedgame.hpp>
#include <components/jediwind/ui/theme.hpp>
#include <components/myguiplatform/myguitexture.hpp>
#include <components/settings/values.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pathutil.hpp>
#include <components/widgets/imagebutton.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/statemanager.hpp"
#include "../mwbase/windowmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwrender/characterpreview.hpp"

#include "../mwstate/character.hpp"

#include "../mwworld/esmstore.hpp"
#include "../mwworld/globals.hpp"
#include "../mwworld/inventorystore.hpp"

#include "backgroundimage.hpp"
#include "confirmationdialog.hpp"
#include "savegamedialog.hpp"
#include "settingswindow.hpp"
#include "videowidget.hpp"

namespace MWGui
{
    namespace
    {
        constexpr VFS::Path::NormalizedView artworkBackdrop("textures/jediwind/menu_backdrop.png");
        constexpr VFS::Path::NormalizedView stockVideo("video/menu_background.bik");
        // The artwork is laid out on 1920x1080 (jediwind/tools/make-menu-art.ps1); these are its measurements.
        constexpr int artworkWidth = 1920;
        constexpr int artworkHeight = 1080;
        const MyGUI::IntCoord artworkCharacter{ 355, 65, 430, 860 };
        const MyGUI::IntCoord artworkFog{ 40, 600, 1100, 480 };
        constexpr size_t loadButtonIndex = 1;
        constexpr std::array<std::string_view, 5> artworkActions{ "newgame", "loadgame", "movies", "options", "exitgame" };

        // The five plates, top to bottom.
        constexpr int plateLeft = 850;
        constexpr int plateTop = 502;
        constexpr int plateWidth = 630;
        constexpr int plateHeight = 48;
        constexpr int plateStep = 55;

        MyGUI::IntCoord artworkFrame(int width, int height)
        {
            const double scale = std::min(static_cast<double>(width) / artworkWidth,
                static_cast<double>(height) / artworkHeight);
            const int fittedWidth = static_cast<int>(std::lround(artworkWidth * scale));
            const int fittedHeight = static_cast<int>(std::lround(artworkHeight * scale));
            return { (width - fittedWidth) / 2, (height - fittedHeight) / 2, fittedWidth, fittedHeight };
        }

        MyGUI::IntCoord scaled(const MyGUI::IntCoord& coord, const MyGUI::IntCoord& frame)
        {
            const int left = coord.left * frame.width / artworkWidth;
            const int top = coord.top * frame.height / artworkHeight;
            const int right = coord.right() * frame.width / artworkWidth;
            const int bottom = coord.bottom() * frame.height / artworkHeight;
            return { left, top, right - left, bottom - top };
        }

        struct MenuCharacter
        {
            ESM::NPC mNpc;
            std::vector<std::pair<ESM::RefId, int>> mEquipment;
        };

        // Who the player last played: the character record and what it wears, read from the newest save
        // without loading it. Things held in the hands are left out (the arms are crossed).
        std::optional<MenuCharacter> readSavedCharacter(const std::filesystem::path& path)
        {
            ESM::ESMReader reader;
            reader.open(path);
            if (reader.getFormatVersion() > ESM::CurrentSaveGameFormatVersion
                || reader.getFormatVersion() < ESM::MinSupportedSaveGameFormatVersion)
                return std::nullopt;

            const ESM::RefId playerId = ESM::RefId::stringRefId("Player");
            MenuCharacter result;
            bool hasNpc = false;
            bool hasState = false;
            while (reader.hasMoreRecs() && !(hasNpc && hasState))
            {
                const ESM::NAME name = reader.getRecName();
                reader.getRecHeader();
                if (name.toInt() == ESM::REC_NPC_ && !hasNpc)
                {
                    ESM::NPC npc;
                    bool deleted = false;
                    npc.load(reader, deleted);
                    if (npc.mId == playerId && !deleted)
                    {
                        result.mNpc = std::move(npc);
                        hasNpc = true;
                    }
                }
                else if (name.toInt() == ESM::REC_PLAY && !hasState)
                {
                    ESM::Player player;
                    player.load(reader);
                    const ESM::InventoryState& inventory = player.mObject.mInventory;
                    for (const auto& [index, slot] : inventory.mEquipmentSlots)
                    {
                        if (index >= inventory.mItems.size() || slot == MWWorld::InventoryStore::Slot_CarriedRight
                            || slot == MWWorld::InventoryStore::Slot_CarriedLeft
                            || slot == MWWorld::InventoryStore::Slot_Ammunition)
                            continue;
                        result.mEquipment.emplace_back(inventory.mItems[index].mRef.mRefID, slot);
                    }
                    hasState = true;
                }
                else
                    reader.skipRecord();
            }
            if (!hasNpc)
                return std::nullopt;
            return result;
        }

        MenuCharacter findMenuCharacter()
        {
            auto& stateManager = *MWBase::Environment::get().getStateManager();
            const MWState::Slot* newest = nullptr;
            for (auto character = stateManager.characterBegin(); character != stateManager.characterEnd(); ++character)
                for (const MWState::Slot& slot : *character)
                    if (!newest || newest->mTimeStamp < slot.mTimeStamp)
                        newest = &slot;
            if (newest)
            {
                try
                {
                    if (auto saved = readSavedCharacter(newest->mPath))
                        return std::move(*saved);
                }
                catch (const std::exception& e)
                {
                    Log(Debug::Warning) << "Jediwind: main menu character not read from " << newest->mPath << ": "
                                        << e.what();
                }
            }
            // Nobody yet: the game's stock player, in a plain robe.
            MenuCharacter stock;
            stock.mNpc = *MWBase::Environment::get().getESMStore()->get<ESM::NPC>().find(ESM::RefId::stringRefId("Player"));
            stock.mEquipment = { { ESM::RefId::stringRefId("common_robe_01"), MWWorld::InventoryStore::Slot_Robe },
                { ESM::RefId::stringRefId("common_shoes_01"), MWWorld::InventoryStore::Slot_Boots } };
            return stock;
        }
    }

    MenuVideo::MenuVideo(const VFS::Manager* vfs, std::string_view path)
        : mPath(path)
    {
        // Use black background to correct aspect ratio
        mVideoBackground = MyGUI::Gui::getInstance().createWidgetReal<MyGUI::ImageBox>(
            "ImageBox", 0, 0, 1, 1, MyGUI::Align::Default, "MainMenuBackground");
        mVideoBackground->setImageTexture("black");

        mVideo = mVideoBackground->createWidget<VideoWidget>(
            "ImageBox", 0, 0, 1, 1, MyGUI::Align::Stretch, "MainMenuBackground");
        mVideo->setVFS(vfs);
        mVideo->setNeedKeyFocus(false);

        mVideo->playVideo(mPath);
    }

    void MenuVideo::resize(int screenWidth, int screenHeight)
    {
        mVideoBackground->setSize(screenWidth, screenHeight);
        mVideo->autoResize(Settings::gui().mStretchMenuBackground);
        mVideo->setVisible(true);
    }

    void MenuVideo::update()
    {
        if (!MWBase::Environment::get().getWindowManager()->isWindowVisible())
        {
            if (!mVideo->isPaused())
                mVideo->pause();
            return;
        }
        if (mVideo->isPaused())
            mVideo->resume();
        if (mVideo->getVideoHeight() > 0 && !mVideo->update())
            mVideo->playVideo(mPath);
    }

    MenuVideo::~MenuVideo()
    {
        try
        {
            MyGUI::Gui::getInstance().destroyWidget(mVideoBackground);
        }
        catch (const MyGUI::Exception& e)
        {
            Log(Debug::Error) << "Error in the destructor: " << e.what();
        }
    }

    MainMenu::MainMenu(int w, int h, const VFS::Manager* vfs, const std::string& versionDescription,
        osg::Group* scene, Resource::ResourceSystem* resourceSystem)
        : WindowBase("openmw_mainmenu.layout")
        , mWidth(w)
        , mHeight(h)
        , mHasArtworkMenu(Settings::jediwind().mInterfaceTheme && vfs->exists(artworkBackdrop))
        , mHasAnimatedMenu(!Settings::jediwind().mInterfaceTheme && vfs->exists(stockVideo))
        , mVFS(vfs)
        , mScene(scene)
        , mResourceSystem(resourceSystem)
        , mButtonBox(nullptr)
        , mBackground(nullptr)
    {
        getWidget(mVersionText, "VersionText");
        mVersionText->setCaption(versionDescription);

        mDisableGamepadCursor = Settings::gui().mControllerMenus;

        updateMenu();
    }

    MainMenu::~MainMenu()
    {
        hideCharacter();
    }

    void MainMenu::onResChange(int w, int h)
    {
        mWidth = w;
        mHeight = h;

        updateMenu();
        if (mVideo)
            mVideo->resize(w, h);
        if (mBackdrop)
        {
            mBackdrop->setSize(w, h);
            mBackdropArt->setCoord(artworkFrame(w, h));
        }
    }

    void MainMenu::onFrame(float duration)
    {
        if (mVideo)
            mVideo->update();
        if (mCharacter)
            mCharacter->update(duration);

        // Test harness: JEDIWIND_DEBUG_UI containing "settings=<page>" goes on to that page of the script settings.
        static bool sSettingsShown = false;
        if (const char* debugUi = std::getenv("JEDIWIND_DEBUG_UI"); debugUi != nullptr && !sSettingsShown
            && std::string_view(debugUi).find("settings=") != std::string_view::npos
            && MWBase::Environment::get().getStateManager()->getState() == MWBase::StateManager::State_Running
            && MWBase::Environment::get().getWindowManager()->containsMode(MWGui::GM_MainMenu))
        {
            sSettingsShown = true;
            MWBase::Environment::get().getWindowManager()->toggleSettingsWindow();
        }

        if (mChoosingMovie)
        {
            auto& windowManager = *MWBase::Environment::get().getWindowManager();
            const int choice = windowManager.readPressedButton();
            if (choice < 0)
                return;
            mChoosingMovie = false;
            if (choice == 0)
                windowManager.playVideo("mw_intro.bik", true);
            else if (choice == 1)
                windowManager.playVideo("mw_credits.bik", true);
        }
    }

    void MainMenu::setVisible(bool visible)
    {
        if (visible)
            updateMenu();

        bool isMainMenu = MWBase::Environment::get().getWindowManager()->containsMode(MWGui::GM_MainMenu)
            && MWBase::Environment::get().getStateManager()->getState() == MWBase::StateManager::State_NoGame;

        showBackground(isMainMenu);

        if (visible)
        {
            if (isMainMenu)
            {
                if (mHasArtworkMenu)
                {
                    auto* load = mArtworkButtons[loadButtonIndex];
                    MWBase::Environment::get().getWindowManager()->setKeyFocusWidget(
                        load->getEnabled() ? load : mArtworkButtons.front());
                }
                else if (mButtons["loadgame"]->getVisible())
                    MWBase::Environment::get().getWindowManager()->setKeyFocusWidget(mButtons["loadgame"]);
                else
                    MWBase::Environment::get().getWindowManager()->setKeyFocusWidget(mButtons["newgame"]);
            }
            else
                MWBase::Environment::get().getWindowManager()->setKeyFocusWidget(mButtons["return"]);
        }

        Layout::setVisible(visible);
    }

    void MainMenu::onNewGameConfirmed()
    {
        MWBase::Environment::get().getWindowManager()->removeGuiMode(MWGui::GM_MainMenu);
        MWBase::Environment::get().getStateManager()->newGame();
    }

    void MainMenu::onExitConfirmed()
    {
        MWBase::Environment::get().getStateManager()->requestQuit();
    }

    void MainMenu::onButtonClicked(MyGUI::Widget* sender)
    {
        MWBase::WindowManager* winMgr = MWBase::Environment::get().getWindowManager();

        const std::string& name = *sender->getUserData<std::string>();
        winMgr->playSound(ESM::RefId::stringRefId("Menu Click"));
        if (name == "return")
            winMgr->removeGuiMode(GM_MainMenu);
        else if (name == "credits")
            winMgr->playVideo("mw_credits.bik", true);
        else if (name == "movies")
        {
            winMgr->interactiveMessageBox("#{Jediwind:MenuMovies}",
                { "#{Jediwind:MenuIntro}", "#{Jediwind:MenuCredits}", "#{sCancel}" }, false, 2);
            mChoosingMovie = true;
        }
        else if (name == "exitgame")
        {
            if (MWBase::Environment::get().getStateManager()->getState() == MWBase::StateManager::State_NoGame)
                onExitConfirmed();
            else
            {
                ConfirmationDialog* dialog = winMgr->getConfirmationDialog();
                dialog->askForConfirmation("#{OMWEngine:QuitGameConfirmation}");
                dialog->eventOkClicked.clear();
                dialog->eventOkClicked += MyGUI::newDelegate(this, &MainMenu::onExitConfirmed);
                dialog->eventCancelClicked.clear();
            }
        }
        else if (name == "newgame")
        {
            if (MWBase::Environment::get().getStateManager()->getState() == MWBase::StateManager::State_NoGame)
                onNewGameConfirmed();
            else
            {
                ConfirmationDialog* dialog = winMgr->getConfirmationDialog();
                dialog->askForConfirmation("#{OMWEngine:NewGameConfirmation}");
                dialog->eventOkClicked.clear();
                dialog->eventOkClicked += MyGUI::newDelegate(this, &MainMenu::onNewGameConfirmed);
                dialog->eventCancelClicked.clear();
            }
        }
        else if (name == "loadgame" || name == "savegame")
        {
            if (!mSaveGameDialog)
                mSaveGameDialog = std::make_unique<SaveGameDialog>();
            mSaveGameDialog->setLoadOrSave(name == "loadgame");
            mSaveGameDialog->setVisible(true);
        }

        if (winMgr->isSettingsWindowVisible() || name == "options")
        {
            winMgr->toggleSettingsWindow();
        }
    }

    bool MainMenu::onControllerButtonEvent(const SDL_ControllerButtonEvent& arg)
    {
        if (arg.button == SDL_CONTROLLER_BUTTON_A)
        {
            MWBase::Environment::get().getWindowManager()->injectKeyPress(MyGUI::KeyCode::Space, 0, false);
        }
        else if (arg.button == SDL_CONTROLLER_BUTTON_B || arg.button == SDL_CONTROLLER_BUTTON_START)
        {
            if (const auto it = mButtons.find("return"); it != mButtons.end() && it->second->getInheritedVisible())
                onButtonClicked(it->second);
            else
                MWBase::Environment::get().getWindowManager()->injectKeyPress(MyGUI::KeyCode::Escape, 0, false);
        }
        else if (arg.button == SDL_CONTROLLER_BUTTON_DPAD_UP)
        {
            MyGUI::InputManager::getInstance().injectKeyPress(MyGUI::KeyCode::LeftShift);
            MWBase::Environment::get().getWindowManager()->injectKeyPress(MyGUI::KeyCode::Tab, 0, false);
            MyGUI::InputManager::getInstance().injectKeyRelease(MyGUI::KeyCode::LeftShift);
        }
        else if (arg.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN)
        {
            MWBase::Environment::get().getWindowManager()->injectKeyPress(MyGUI::KeyCode::Tab, 0, false);
        }
        return true;
    }

    void MainMenu::showBackground(bool show)
    {
        if (mVideo && !show)
        {
            mVideo.reset();
        }
        if (mBackground && !show)
        {
            MyGUI::Gui::getInstance().destroyWidget(mBackground);
            mBackground = nullptr;
        }

        if (mBackdrop && !show)
        {
            MyGUI::Gui::getInstance().destroyWidget(mBackdrop);
            mBackdrop = nullptr;
            mBackdropArt = nullptr;
        }

        if (!show)
        {
            hideCharacter();
            return;
        }

        const bool stretch = Settings::gui().mStretchMenuBackground;

        if (mHasArtworkMenu)
        {
            if (!mBackdrop)
            {
                // Black around the artwork where the screen is not 16:9.
                mBackdrop = MyGUI::Gui::getInstance().createWidgetReal<MyGUI::ImageBox>(
                    "ImageBox", 0, 0, 1, 1, MyGUI::Align::Default, "MainMenuBackground");
                mBackdrop->setImageTexture("black");
                mBackdropArt
                    = mBackdrop->createWidget<MyGUI::ImageBox>("ImageBox", MyGUI::IntCoord(), MyGUI::Align::Default);
                mBackdropArt->setImageTexture(std::string(artworkBackdrop.value()));
                mBackdropArt->setNeedMouseFocus(false);
            }
            mBackdrop->setSize(mWidth, mHeight);
            mBackdropArt->setCoord(artworkFrame(mWidth, mHeight));
            mBackdrop->setVisible(true);
            showCharacter();
        }
        else if (mHasAnimatedMenu)
        {
            if (!mVideo)
                mVideo.emplace(mVFS, stockVideo.value());

            mVideo->resize(mWidth, mHeight);
        }
        else
        {
            if (!mBackground)
            {
                mBackground = MyGUI::Gui::getInstance().createWidgetReal<BackgroundImage>(
                    "ImageBox", 0, 0, 1, 1, MyGUI::Align::Stretch, "MainMenuBackground");
                mBackground->setBackgroundImage("textures\\menu_morrowind.dds", true, stretch);
            }
            mBackground->setVisible(true);
        }
    }

    bool MainMenu::exit()
    {
        if (MWBase::Environment::get().getWindowManager()->isSettingsWindowVisible())
        {
            MWBase::Environment::get().getWindowManager()->toggleSettingsWindow();
            return false;
        }

        return MWBase::Environment::get().getStateManager()->getState() == MWBase::StateManager::State_Running;
    }

    void MainMenu::updateMenu()
    {
        setCoord(0, 0, mWidth, mHeight);

        auto& stateManager = *MWBase::Environment::get().getStateManager();
        const auto state = stateManager.getState();
        const bool canLoad = stateManager.characterBegin() != stateManager.characterEnd();
        const bool showArtwork = mHasArtworkMenu && state == MWBase::StateManager::State_NoGame;
        mVersionText->setVisible(state == MWBase::StateManager::State_NoGame);
        if (mArtworkBox)
            mArtworkBox->setVisible(showArtwork);
        if (mButtonBox)
            mButtonBox->setVisible(!showArtwork);
        if (showArtwork)
        {
            updateArtworkMenu(canLoad);
            return;
        }

        if (!mButtonBox)
            mButtonBox
                = mMainWidget->createWidget<MyGUI::Widget>({}, MyGUI::IntCoord(0, 0, 0, 0), MyGUI::Align::Default);

        int curH = 0;

        std::vector<std::string> buttons;

        if (state == MWBase::StateManager::State_Running)
            buttons.emplace_back("return");

        buttons.emplace_back("newgame");

        if (state == MWBase::StateManager::State_Running
            && MWBase::Environment::get().getWorld()->getGlobalInt(MWWorld::Globals::sCharGenState) == -1
            && MWBase::Environment::get().getWindowManager()->isSavingAllowed())
            buttons.emplace_back("savegame");

        if (canLoad)
            buttons.emplace_back("loadgame");

        buttons.emplace_back("options");

        if (state == MWBase::StateManager::State_NoGame)
            buttons.emplace_back("credits");

        buttons.emplace_back("exitgame");

        // Create new buttons if needed
        for (std::string_view id : { "return", "newgame", "savegame", "loadgame", "options", "credits", "exitgame" })
        {
            if (mButtons.find(id) == mButtons.end())
            {
                Gui::ImageButton* button = mButtonBox->createWidget<Gui::ImageButton>(
                    "ImageBox", MyGUI::IntCoord(0, curH, 0, 0), MyGUI::Align::Default);
                const std::string& buttonId = mButtons.emplace(id, button).first->first;
                button->setProperty("ImageHighlighted", "textures\\menu_" + buttonId + "_over.dds");
                button->setProperty("ImageNormal", "textures\\menu_" + buttonId + ".dds");
                button->setProperty("ImagePushed", "textures\\menu_" + buttonId + "_pressed.dds");
                button->eventMouseButtonClick += MyGUI::newDelegate(this, &MainMenu::onButtonClicked);
                button->setUserData(buttonId);
                if (Settings::jediwind().mInterfaceTheme)
                {
                    // The theme's plates carry no lettering: the caption is text over them.
                    MyGUI::TextBox* caption = button->createWidget<MyGUI::TextBox>(
                        "SandText", MyGUI::IntCoord(0, 0, 0, 0), MyGUI::Align::Stretch);
                    caption->setTextAlign(MyGUI::Align::Center);
                    caption->setNeedMouseFocus(false);
                    caption->setCaptionWithReplacing(
                        "#{Jediwind:" + std::string(Jediwind::Ui::menuCaptionKey(buttonId)) + "}");
                }
            }
        }

        // Start by hiding all buttons
        int maxwidth = 0;
        for (const auto& buttonPair : mButtons)
        {
            buttonPair.second->setVisible(false);
            MyGUI::IntSize requested = buttonPair.second->getRequestedSize();
            if (requested.width > maxwidth)
                maxwidth = requested.width;
        }

        // Now show and position the ones we want
        for (const std::string& buttonId : buttons)
        {
            auto it = mButtons.find(buttonId);
            assert(it != mButtons.end());
            Gui::ImageButton* button = it->second;
            button->setVisible(true);

            // By default, assume that all menu buttons textures should have 64 height.
            // If they have a different resolution, scale them.
            MyGUI::IntSize requested = button->getRequestedSize();
            float scale = requested.height / 64.f;

            button->setImageCoord(MyGUI::IntCoord(0, 0, requested.width, requested.height));
            // Trim off some of the excessive padding
            // TODO: perhaps do this within ImageButton?
            int height = requested.height;
            button->setImageTile(MyGUI::IntSize(requested.width, static_cast<int>(requested.height - 16 * scale)));
            button->setCoord(static_cast<int>((maxwidth - requested.width / scale) / 2), curH,
                static_cast<int>(requested.width / scale), static_cast<int>(height / scale - 16));
            curH += static_cast<int>(height / scale - 16);
        }

        if (state == MWBase::StateManager::State_NoGame)
        {
            // Align with the background image
            int bottomPadding = 24;
            mButtonBox->setCoord(mWidth / 2 - maxwidth / 2, mHeight - curH - bottomPadding, maxwidth, curH);
        }
        else
            mButtonBox->setCoord(mWidth / 2 - maxwidth / 2, mHeight / 2 - curH / 2, maxwidth, curH);
    }

    void MainMenu::updateArtworkMenu(bool canLoad)
    {
        if (!mArtworkBox)
        {
            mArtworkBox = mMainWidget->createWidget<MyGUI::Widget>({}, MyGUI::IntCoord(), MyGUI::Align::Default);
            // The smoke over the character's legs is made in showFog, once the character is drawn.
            mCharacterImage
                = mArtworkBox->createWidget<MyGUI::ImageBox>("ImageBox", MyGUI::IntCoord(), MyGUI::Align::Default);
            mCharacterImage->setNeedMouseFocus(false);
            mCharacterImage->setVisible(false);
            for (size_t i = 0; i < mArtworkButtons.size(); ++i)
            {
                auto* button = mArtworkBox->createWidget<Gui::ImageButton>(
                    "ImageBox", MyGUI::IntCoord(), MyGUI::Align::Default);
                button->setProperty("ImageNormal", "textures/jediwind/menu_clear.png");
                button->setProperty("ImageHighlighted", "textures/jediwind/menu_focus.png");
                button->setProperty("ImagePushed", "textures/jediwind/menu_focus.png");
                button->setUserData(std::string(artworkActions[i]));
                button->eventMouseButtonClick += MyGUI::newDelegate(this, &MainMenu::onButtonClicked);
                mArtworkButtons[i] = button;
            }
            mUnavailableLoad = mArtworkButtons[loadButtonIndex]->createWidget<MyGUI::ImageBox>(
                "ImageBox", MyGUI::IntCoord(), MyGUI::Align::Stretch);
            mUnavailableLoad->setImageTexture("black");
            mUnavailableLoad->setAlpha(0.55f);
            mUnavailableLoad->setNeedMouseFocus(false);
        }

        const auto frame = artworkFrame(mWidth, mHeight);
        mArtworkBox->setCoord(frame);
        mCharacterImage->setCoord(scaled(artworkCharacter, frame));
        if (mFog)
            mFog->setCoord(scaled(artworkFog, frame));
        for (size_t i = 0; i < mArtworkButtons.size(); ++i)
            mArtworkButtons[i]->setCoord(scaled(
                { plateLeft, plateTop + static_cast<int>(i) * plateStep, plateWidth, plateHeight }, frame));
        mArtworkButtons[loadButtonIndex]->setEnabled(canLoad);
        mUnavailableLoad->setVisible(!canLoad);
    }

    void MainMenu::showCharacter()
    {
        if (mCharacter || mCharacterFailed || !mCharacterImage)
        {
            showFog();
            return;
        }
        try
        {
            const MenuCharacter who = findMenuCharacter();
            mCharacter = std::make_unique<MWRender::MenuCharacterPreview>(mScene, mResourceSystem, who.mNpc, who.mEquipment);
            mCharacterTexture = std::make_unique<MyGUIPlatform::OSGTexture>(
                mCharacter->getTexture(), mCharacter->getTextureStateSet());
            mCharacterImage->setRenderItemTexture(mCharacterTexture.get());
            // The widget is Y-down, the RTT image is Y-up, so this UV is inverted
            mCharacterImage->getSubWidgetMain()->_setUVSet(MyGUI::FloatRect(0.f, 1.f, 1.f, 0.f));
            mCharacterImage->setVisible(true);
            Log(Debug::Info) << "Jediwind: main menu character " << who.mNpc.mName << " ("
                             << who.mNpc.mRace.toDebugString() << "), " << who.mEquipment.size() << " items worn, "
                             << (mCharacter->hasArmsCrossed() ? "arms crossed" : "Morrowind idle");
        }
        catch (const std::exception& e)
        {
            // The menu works without its character (a save of a race this setup does not have, say).
            Log(Debug::Warning) << "Jediwind: no main menu character: " << e.what();
            hideCharacter();
            mCharacterFailed = true;
        }
        showFog();
    }

    void MainMenu::showFog()
    {
        // MyGUI draws a widget's images in the order they were first given a texture, so the smoke is made
        // after the character has its texture; made earlier, it would be drawn behind the character.
        if (mFog || !mArtworkBox)
            return;
        mFog = mArtworkBox->createWidget<MyGUI::ImageBox>(
            "ImageBox", scaled(artworkFog, artworkFrame(mWidth, mHeight)), MyGUI::Align::Default);
        mFog->setImageTexture("textures/jediwind/menu_fog.png");
        mFog->setNeedMouseFocus(false);
    }

    void MainMenu::hideCharacter()
    {
        if (mFog)
        {
            MyGUI::Gui::getInstance().destroyWidget(mFog);
            mFog = nullptr;
        }
        if (mCharacterImage)
        {
            mCharacterImage->setRenderItemTexture(nullptr);
            mCharacterImage->setVisible(false);
        }
        mCharacterTexture.reset();
        mCharacter.reset();
        mCharacterFailed = false;
    }
}
