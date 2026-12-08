#ifndef MWGUI_SPELLWINDOW_H
#define MWGUI_SPELLWINDOW_H

#include <memory>
#include <vector>

#include "spellicons.hpp"
#include "spellmodel.hpp"
#include "windowpinnablebase.hpp"

namespace MWGui
{
    class SpellView;

    class SpellWindow : public WindowPinnableBase, public NoDrop
    {
    public:
        SpellWindow(DragAndDrop* drag);

        void updateSpells();

        void onFrame(float dt) override;

        /// Cycle to next/previous spell
        void cycle(bool next);

        std::string_view getWindowIdForLua() const override { return "Magic"; }

    protected:
        MyGUI::Widget* mEffectBox;

        ESM::RefId mSpellToDelete;

        void onEnchantedItemSelected(MWWorld::Ptr item, bool alreadyEquipped);
        void onSpellSelected(const ESM::RefId& spellId);
        void onModelIndexSelected(SpellModel::ModelIndex index);
        void onFilterChanged(MyGUI::EditBox* sender);
        void onDeleteClicked(MyGUI::Widget* widget);
        void onDeleteSpellAccept();
        void askDeleteSpell(const ESM::RefId& spellId);

        void onPinToggled() override;
        void onTitleDoubleClicked() override;
        void onOpen() override;
        bool onControllerButtonEvent(const SDL_ControllerButtonEvent& arg) override;
        void setActiveControllerWindow(bool active) override;

        SpellView* mSpellView;
        std::unique_ptr<SpellIcons> mSpellIcons;
        MyGUI::EditBox* mFilterEdit;

    private:
        float mUpdateTimer;

        // Jediwind: the Force Powers tab
        MyGUI::Button* mSpellsTab = nullptr;
        MyGUI::Button* mForceTab = nullptr;
        MyGUI::Widget* mForceBox = nullptr;
        MyGUI::ScrollView* mForceView = nullptr;
        MyGUI::Widget* mDeleteButton = nullptr;
        bool mShowForce = false;
        std::vector<int> mForceLevelsShown; ///< levels the list was built for
        bool mForceSideShown = false;
        int mForceWidthShown = 0;

        void showForceTab(bool force);
        void onTabClicked(MyGUI::Widget* sender);
        void updateForcePowers(bool rebuild);
        void onForcePowerClicked(MyGUI::Widget* sender);
    };
}

#endif
