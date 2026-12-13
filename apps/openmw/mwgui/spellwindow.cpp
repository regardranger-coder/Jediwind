#include "spellwindow.hpp"

#include <cstdlib>
#include <string_view>

#include <MyGUI_Button.h>
#include <MyGUI_EditBox.h>
#include <MyGUI_Gui.h>
#include <MyGUI_ImageBox.h>
#include <MyGUI_ScrollView.h>
#include <MyGUI_InputManager.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_Window.h>

#include <components/esm3/loadbsgn.hpp>
#include <components/jediwind/combat/force.hpp>
#include <components/jediwind/ui/theme.hpp>
#include <components/esm3/loadrace.hpp>
#include <components/esm3/loadskil.hpp>
#include <components/l10n/manager.hpp>
#include <components/misc/strings/format.hpp>
#include <components/settings/values.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/luamanager.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/windowmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwworld/class.hpp"
#include "../mwworld/datetimemanager.hpp"
#include "../mwworld/esmstore.hpp"
#include "../mwworld/inventorystore.hpp"
#include "../mwworld/player.hpp"

#include "../mwmechanics/actorutil.hpp"
#include "../mwmechanics/creaturestats.hpp"
#include "../mwmechanics/spells.hpp"
#include "../mwmechanics/spellutil.hpp"

#include "confirmationdialog.hpp"
#include "spellicons.hpp"
#include "spellview.hpp"
#include "statswindow.hpp"

namespace MWGui
{

    SpellWindow::SpellWindow(DragAndDrop* drag)
        : WindowPinnableBase("openmw_spell_window.layout")
        , NoDrop(drag, mMainWidget)
        , mSpellView(nullptr)
        , mUpdateTimer(0.0f)
    {
        mSpellIcons = std::make_unique<SpellIcons>();

        MyGUI::Widget* deleteButton;
        getWidget(deleteButton, "DeleteSpellButton");

        getWidget(mSpellView, "SpellView");
        getWidget(mEffectBox, "EffectsBox");
        getWidget(mFilterEdit, "FilterEdit");

        mSpellView->eventSpellClicked += MyGUI::newDelegate(this, &SpellWindow::onModelIndexSelected);
        mFilterEdit->eventEditTextChange += MyGUI::newDelegate(this, &SpellWindow::onFilterChanged);
        deleteButton->eventMouseButtonClick += MyGUI::newDelegate(this, &SpellWindow::onDeleteClicked);
        mDeleteButton = deleteButton;

        getWidget(mSpellsTab, "SpellsTab");
        getWidget(mForceTab, "ForceTab");
        getWidget(mForceBox, "ForceBox");
        getWidget(mForceView, "ForceView");
        mSpellsTab->eventMouseButtonClick += MyGUI::newDelegate(this, &SpellWindow::onTabClicked);
        mForceTab->eventMouseButtonClick += MyGUI::newDelegate(this, &SpellWindow::onTabClicked);
        // Test harness: JEDIWIND_DEBUG_UI containing "force" opens on the Force Powers tab.
        const char* debugUi = std::getenv("JEDIWIND_DEBUG_UI");
        showForceTab(debugUi != nullptr && std::string_view(debugUi).find("force") != std::string_view::npos);

        setCoord(498, 300, 302, 300);

        // Adjust the spell filtering widget size because of MyGUI limitations.
        int filterWidth = mSpellView->getSize().width - deleteButton->getSize().width - 3;
        mFilterEdit->setSize(filterWidth, mFilterEdit->getSize().height);

        if (Settings::gui().mControllerMenus)
        {
            setPinButtonVisible(false);
            mControllerButtons.mA = "#{Interface:Select}";
            mControllerButtons.mB = "#{Interface:Back}";
            mControllerButtons.mR3 = "#{Interface:Info}";
        }
    }

    void SpellWindow::onPinToggled()
    {
        Settings::windows().mSpellsPin.set(mPinned);

        MWBase::Environment::get().getWindowManager()->setSpellVisibility(!mPinned);
    }

    void SpellWindow::onTitleDoubleClicked()
    {
        if (Settings::gui().mControllerMenus)
            return;
        else if (MyGUI::InputManager::getInstance().isShiftPressed())
            MWBase::Environment::get().getWindowManager()->toggleMaximized(this);
        else if (!mPinned)
            MWBase::Environment::get().getWindowManager()->toggleVisible(GW_Magic);
    }

    void SpellWindow::onOpen()
    {
        // Reset the filter focus when opening the window
        MyGUI::Widget* focus = MyGUI::InputManager::getInstance().getKeyFocusWidget();
        if (focus == mFilterEdit)
            MWBase::Environment::get().getWindowManager()->setKeyFocusWidget(nullptr);

        updateSpells();
    }

    void SpellWindow::onFrame(float dt)
    {
        NoDrop::onFrame(dt);
        mUpdateTimer += dt;
        if (0.5f < mUpdateTimer)
        {
            mUpdateTimer = 0;
            mSpellView->incrementalUpdate();
            if (mShowForce)
                updateForcePowers(false); // also after the window is resized
        }

        // Update effects if the time is unpaused for any reason (e.g. the window is pinned)
        if (!MWBase::Environment::get().getWorld()->getTimeManager()->isPaused())
            mSpellIcons->updateWidgets(mEffectBox, false);
    }

    void SpellWindow::showForceTab(bool force)
    {
        mShowForce = force;
        mSpellsTab->setStateSelected(!force);
        mForceTab->setStateSelected(force);
        mSpellView->setVisible(!force);
        mFilterEdit->setVisible(!force);
        mDeleteButton->setVisible(!force);
        mForceBox->setVisible(force);
        if (force)
            updateForcePowers(true);
    }

    void SpellWindow::onTabClicked(MyGUI::Widget* sender)
    {
        showForceTab(sender == mForceTab);
    }

    void SpellWindow::updateForcePowers(bool rebuild)
    {
        namespace Combat = Jediwind::Combat;
        const MWWorld::Ptr player = MWMechanics::getPlayer();
        const float mysticism = player.getClass().getSkill(player, ESM::Skill::Mysticism);
        // Level and cost of each power (the player's alignment shapes both), two entries a power.
        const MWMechanics::JediwindCombatState& combat
            = player.getClass().getCreatureStats(player).getJediwindCombat();
        std::vector<int> levels;
        for (Combat::ForcePower power : Combat::allForcePowers())
        {
            levels.push_back(combat.forcePowerLevel(power, mysticism));
            const float cost = Combat::isChannelledForcePower(power) ? combat.forceChannelCost(power)
                                                                     : combat.forceCost(power);
            levels.push_back(static_cast<int>(cost + 0.5f));
        }
        const bool dark = Jediwind::Ui::themeSideDark();
        const int viewWidth = mForceView->getWidth();
        if (!rebuild && levels == mForceLevelsShown && dark == mForceSideShown && viewWidth == mForceWidthShown)
            return;
        mForceLevelsShown = levels;
        mForceSideShown = dark;
        mForceWidthShown = viewWidth;

        while (mForceView->getChildCount() > 0)
            MyGUI::Gui::getInstance().destroyWidget(mForceView->getChildAt(0));
        // Size the canvas first: widgets placed on it then stay where they are put.
        const int rowCount = static_cast<int>(Combat::allForcePowers().size());
        mForceView->setVisibleVScroll(false);
        mForceView->setCanvasSize(viewWidth, std::max(rowCount * 34, mForceView->getHeight()));
        mForceView->setVisibleVScroll(true);

        // One row a power: its glyph in the side's colour, its name (click to
        // select it for the "use selected" key), its level and its cost.
        constexpr int rowHeight = 34;
        const int width = viewWidth - 18;
        const MyGUI::Colour glyphColour = dark ? MyGUI::Colour(1.f, 0.32f, 0.25f) : MyGUI::Colour(0.55f, 0.80f, 1.f);
        int y = 0;
        std::size_t index = 0;
        for (Combat::ForcePower power : Combat::allForcePowers())
        {
            const int level = levels[index++];
            const int cost = levels[index++];
            const std::string name(Combat::forcePowerName(power));
            const std::string glyph = "textures/jediwind/glyph_" + name + ".dds";

            MyGUI::ImageBox* icon = mForceView->createWidget<MyGUI::ImageBox>(
                "ImageBox", MyGUI::IntCoord(2, y + 3, 28, 28), MyGUI::Align::Left | MyGUI::Align::Top);
            icon->setImageTexture(glyph);
            icon->setColour(level > 0 ? glyphColour : MyGUI::Colour(0.30f, 0.38f, 0.52f));
            icon->setAlpha(level > 0 ? 1.f : 0.5f);
            icon->setNeedMouseFocus(false);

            MyGUI::Button* label = mForceView->createWidget<MyGUI::Button>("SandTextButton",
                MyGUI::IntCoord(38, y + 6, width - 150, 22), MyGUI::Align::Left | MyGUI::Align::Top);
            label->setCaptionWithReplacing("#{Jediwind:power_" + name + "}");
            label->setTextAlign(MyGUI::Align::Left | MyGUI::Align::VCenter);
            label->setEnabled(level > 0);
            label->setUserString("JediwindPower", name);
            label->setUserString("ToolTipType", "Layout");
            label->setUserString("ToolTipLayout", "HealthToolTip");
            label->setUserString("ImageTexture_HealthImage", glyph);
            // A skill is called what the game loaded calls it.
            const std::string& mysticism
                = MWBase::Environment::get().getESMStore()->get<ESM::Skill>().find(ESM::Skill::Mysticism)->mName;
            label->setUserString("Caption_HealthDescription",
                MWBase::Environment::get().getL10nManager()->getContext("Jediwind")->formatMessage(
                    "powerDesc_" + name, { "mysticism" }, { icu::UnicodeString::fromUTF8(mysticism) }));
            label->eventMouseButtonClick += MyGUI::newDelegate(this, &SpellWindow::onForcePowerClicked);

            std::string detail = "#{Jediwind:level_" + std::to_string(level) + "}";
            if (level > 0)
            {
                const bool channelled = Combat::isChannelledForcePower(power);
                detail += "   " + std::to_string(cost) + " "
                    + (channelled ? "#{Jediwind:forceCostPerSecond}" : "#{Jediwind:forceCost}");
            }
            MyGUI::TextBox* text = mForceView->createWidget<MyGUI::TextBox>("SandTextRight",
                MyGUI::IntCoord(width - 110, y + 6, 110, 22), MyGUI::Align::Left | MyGUI::Align::Top);
            text->setCaptionWithReplacing(detail);
            text->setNeedMouseFocus(false);

            y += rowHeight;
        }
    }

    void SpellWindow::onForcePowerClicked(MyGUI::Widget* sender)
    {
        MWBase::Environment::get().getLuaManager()->jediwindSelectForcePower(sender->getUserString("JediwindPower"));
    }

    void SpellWindow::updateSpells()
    {
        mSpellIcons->updateWidgets(mEffectBox, false);

        mSpellView->setModel(new SpellModel(MWMechanics::getPlayer(), mFilterEdit->getCaption()));
    }

    void SpellWindow::onEnchantedItemSelected(MWWorld::Ptr item, bool alreadyEquipped)
    {
        MWWorld::Ptr player = MWMechanics::getPlayer();
        MWWorld::InventoryStore& store = player.getClass().getInventoryStore(player);

        // retrieve ContainerStoreIterator to the item
        MWWorld::ContainerStoreIterator it = store.begin();
        for (; it != store.end(); ++it)
        {
            if (*it == item)
            {
                break;
            }
        }
        if (it == store.end())
            throw std::runtime_error("can't find selected item");

        // equip, if it can be equipped and is not already equipped
        if (!alreadyEquipped && !item.getClass().getEquipmentSlots(item).first.empty())
        {
            MWBase::Environment::get().getWindowManager()->useItem(item);
            // make sure that item was successfully equipped
            if (!store.isEquipped(item))
                return;
        }

        store.setSelectedEnchantItem(it);
        // to reset WindowManager::mSelectedSpell immediately
        MWBase::Environment::get().getWindowManager()->setSelectedEnchantItem(*it);

        updateSpells();
    }

    void SpellWindow::askDeleteSpell(const ESM::RefId& spellId)
    {
        // delete spell, if allowed
        const ESM::Spell* spell = MWBase::Environment::get().getESMStore()->get<ESM::Spell>().find(spellId);

        MWWorld::Ptr player = MWMechanics::getPlayer();
        const ESM::RefId& raceId = player.get<ESM::NPC>()->mBase->mRace;
        const ESM::Race* race = MWBase::Environment::get().getESMStore()->get<ESM::Race>().find(raceId);
        // can't delete racial spells, birthsign spells or powers
        bool isInherent = race->mPowers.exists(spell->mId) || spell->mData.mType == ESM::Spell::ST_Power;
        const ESM::RefId& signId = MWBase::Environment::get().getWorld()->getPlayer().getBirthSign();
        if (!isInherent && !signId.empty())
        {
            const ESM::BirthSign* sign = MWBase::Environment::get().getESMStore()->get<ESM::BirthSign>().find(signId);
            isInherent = sign->mPowers.exists(spell->mId);
        }

        const auto windowManager = MWBase::Environment::get().getWindowManager();
        if (isInherent)
        {
            windowManager->messageBox("#{sDeleteSpellError}");
        }
        else
        {
            // ask for confirmation
            mSpellToDelete = spellId;
            ConfirmationDialog* dialog = windowManager->getConfirmationDialog();
            std::string question{ windowManager->getGameSettingString("sQuestionDeleteSpell", "Delete %s?") };
            question = Misc::StringUtils::format(question, spell->mName);
            dialog->askForConfirmation(question);
            dialog->eventOkClicked.clear();
            dialog->eventOkClicked += MyGUI::newDelegate(this, &SpellWindow::onDeleteSpellAccept);
            dialog->eventCancelClicked.clear();
        }
    }

    void SpellWindow::onModelIndexSelected(SpellModel::ModelIndex index)
    {
        const Spell& spell = mSpellView->getModel()->getItem(index);
        if (spell.mType == Spell::Type_EnchantedItem)
        {
            onEnchantedItemSelected(spell.mItem, spell.mActive);
        }
        else
        {
            if (MyGUI::InputManager::getInstance().isShiftPressed())
                askDeleteSpell(spell.mId);
            else
                onSpellSelected(spell.mId);
        }
    }

    void SpellWindow::onFilterChanged(MyGUI::EditBox* sender)
    {
        mSpellView->setModel(new SpellModel(MWMechanics::getPlayer(), sender->getCaption()));
    }

    void SpellWindow::onDeleteClicked(MyGUI::Widget* widget)
    {
        SpellModel::ModelIndex selected = mSpellView->getModel()->getSelectedIndex();
        if (selected < 0)
            return;

        const Spell& spell = mSpellView->getModel()->getItem(selected);
        if (spell.mType != Spell::Type_EnchantedItem)
            askDeleteSpell(spell.mId);
    }

    void SpellWindow::onSpellSelected(const ESM::RefId& spellId)
    {
        MWWorld::Ptr player = MWMechanics::getPlayer();
        MWWorld::InventoryStore& store = player.getClass().getInventoryStore(player);
        store.setSelectedEnchantItem(store.end());
        MWBase::Environment::get().getWindowManager()->setSelectedSpell(
            spellId, int(MWMechanics::getSpellSuccessChance(spellId, player)));

        updateSpells();
    }

    void SpellWindow::onDeleteSpellAccept()
    {
        MWWorld::Ptr player = MWMechanics::getPlayer();
        MWMechanics::CreatureStats& stats = player.getClass().getCreatureStats(player);
        MWMechanics::Spells& spells = stats.getSpells();

        if (MWBase::Environment::get().getWindowManager()->getSelectedSpell() == mSpellToDelete)
            MWBase::Environment::get().getWindowManager()->unsetSelectedSpell();

        spells.remove(mSpellToDelete);

        updateSpells();
    }

    void SpellWindow::cycle(bool next)
    {
        MWWorld::Ptr player = MWMechanics::getPlayer();

        if (MWBase::Environment::get().getMechanicsManager()->isAttackingOrSpell(player))
            return;

        const MWMechanics::CreatureStats& stats = player.getClass().getCreatureStats(player);
        if (stats.isParalyzed() || stats.getKnockedDown() || stats.isDead() || stats.getHitRecovery())
            return;

        mSpellView->setModel(new SpellModel(MWMechanics::getPlayer()));
        int itemCount = static_cast<int>(mSpellView->getModel()->getItemCount());
        if (itemCount == 0)
            return;

        SpellModel::ModelIndex nextIndex;
        SpellModel::ModelIndex currentIndex = mSpellView->getModel()->getSelectedIndex();

        // If we have a selected index, search for a valid selection in the target direction
        if (currentIndex >= 0)
        {
            MWWorld::ContainerStore store;
            const Spell& currentSpell = mSpellView->getModel()->getItem(currentIndex);

            nextIndex = currentIndex;
            for (int i = 0; i < itemCount; i++)
            {
                nextIndex += next ? 1 : -1;
                nextIndex = (nextIndex + itemCount) % itemCount;

                // We can keep this selection if:
                //   * we're not switching off of an enchanted item
                //   * we're not switching to an enchanted item
                //   * the next item wouldn't stack with the current item
                if (currentSpell.mType != Spell::Type_EnchantedItem)
                    break;

                const Spell& nextSpell = mSpellView->getModel()->getItem(nextIndex);
                if (nextSpell.mType != Spell::Type_EnchantedItem || !store.stacks(currentSpell.mItem, nextSpell.mItem))
                    break;
            }
        }
        // Otherwise, the first selection is always index 0
        else
            nextIndex = 0;

        // Only trigger the selection event if the selection is actually changing.
        // The itemCount check earlier ensures we have at least one spell to select.
        if (nextIndex != currentIndex)
        {
            const Spell& selectedSpell = mSpellView->getModel()->getItem(nextIndex);
            if (selectedSpell.mType == Spell::Type_EnchantedItem)
                onEnchantedItemSelected(selectedSpell.mItem, selectedSpell.mActive);
            else
                onSpellSelected(selectedSpell.mId);
        }
    }

    bool SpellWindow::onControllerButtonEvent(const SDL_ControllerButtonEvent& arg)
    {
        if (arg.button == SDL_CONTROLLER_BUTTON_B)
            MWBase::Environment::get().getWindowManager()->exitCurrentGuiMode();
        else
            mSpellView->onControllerButton(arg.button);

        return true;
    }

    void SpellWindow::setActiveControllerWindow(bool active)
    {
        MWBase::WindowManager* winMgr = MWBase::Environment::get().getWindowManager();
        if (winMgr->getMode() == MWGui::GM_Inventory)
        {
            // Fill the screen, or limit to a certain size on large screens. Size chosen to
            // match the size of the stats window.
            MyGUI::IntSize viewSize = MyGUI::RenderManager::getInstance().getViewSize();
            int width = std::min(viewSize.width, StatsWindow::getIdealWidth());
            int height = std::min(winMgr->getControllerMenuHeight(), StatsWindow::getIdealHeight());
            int x = (viewSize.width - width) / 2;
            int y = (viewSize.height - height) / 2;

            MyGUI::Window* window = mMainWidget->castType<MyGUI::Window>();
            window->setCoord(x, active ? y : viewSize.height + 1, width, height);

            MWBase::Environment::get().getWindowManager()->setControllerTooltipVisible(
                active && Settings::gui().mControllerTooltips);
        }

        mSpellView->setActiveControllerWindow(active);

        WindowBase::setActiveControllerWindow(active);
    }
}
