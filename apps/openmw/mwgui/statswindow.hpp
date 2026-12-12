#ifndef MWGUI_STATS_WINDOW_H
#define MWGUI_STATS_WINDOW_H

#include "statswatcher.hpp"
#include "windowpinnablebase.hpp"
#include <components/esm/attr.hpp>
#include <components/esm/refid.hpp>

#include <memory>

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
    class InventoryPreview;
}

namespace MyGUIPlatform
{
    class OSGTexture;
}

namespace MWGui
{
    class StatsWindow : public WindowPinnableBase, public NoDrop, public StatsListener
    {
    public:
        typedef std::map<ESM::RefId, int> FactionList;

        /// It would be nice to measure these, but for now they're hardcoded.
        static int getIdealHeight() { return 750; }
        static int getIdealWidth() { return 600; }

        StatsWindow(DragAndDrop* drag, osg::Group* previewParent, Resource::ResourceSystem* resourceSystem);
        ~StatsWindow() override;

        /// Jediwind: light and dark side points (alignment.lua sends them).
        void setJediwindAlignment(int light, int dark);

        /// automatically updates all the data in the stats window, but only if it has changed.
        void onFrame(float dt) override;

        void setBar(const std::string& name, const std::string& tname, int val, int max);
        void setPlayerName(const std::string& playerName);

        /// Set value for the given ID.
        void setAttribute(ESM::RefId id, const MWMechanics::AttributeValue& value) override;
        void setValue(std::string_view id, const MWMechanics::DynamicStat<float>& value) override;
        void setValue(std::string_view id, const std::string& value) override;
        void setValue(std::string_view id, int value) override;
        void setValue(ESM::RefId id, const MWMechanics::SkillValue& value) override;
        void configureSkills(const std::vector<ESM::RefId>& major, const std::vector<ESM::RefId>& minor) override;

        void setReputation(int reputation)
        {
            if (reputation != mReputation)
                mChanged = true;
            this->mReputation = reputation;
        }
        void setBounty(int bounty)
        {
            if (bounty != mBounty)
                mChanged = true;
            this->mBounty = bounty;
        }
        void updateSkillArea();

        void onOpen() override { onWindowResize(mMainWidget->castType<MyGUI::Window>()); }

        std::string_view getWindowIdForLua() const override { return "Stats"; }

    protected:
        bool onControllerButtonEvent(const SDL_ControllerButtonEvent& arg) override;
        void setActiveControllerWindow(bool active) override;

    private:
        void addSkills(const std::vector<ESM::RefId>& skills, const std::string& titleId,
            const std::string& titleDefault, MyGUI::IntCoord& coord1, MyGUI::IntCoord& coord2);
        void addSeparator(MyGUI::IntCoord& coord1, MyGUI::IntCoord& coord2);
        void addGroup(std::string_view label, MyGUI::IntCoord& coord1, MyGUI::IntCoord& coord2);
        std::pair<MyGUI::TextBox*, MyGUI::TextBox*> addValueItem(std::string_view text, const std::string& value,
            const std::string& state, MyGUI::IntCoord& coord1, MyGUI::IntCoord& coord2);
        MyGUI::Widget* addItem(const std::string& text, MyGUI::IntCoord& coord1, MyGUI::IntCoord& coord2);

        void setFactions(const FactionList& factions);
        void setExpelled(const std::set<ESM::RefId>& expelled);
        void setBirthSign(const ESM::RefId& signId);

        void onWindowResize(MyGUI::Window* window);
        void onMouseWheel(MyGUI::Widget* sender, int rel);

        MyGUI::Widget* mLeftPane;
        MyGUI::Widget* mRightPane;

        MyGUI::ScrollView* mSkillView;

        std::vector<ESM::RefId> mMajorSkills, mMinorSkills, mMiscSkills;
        std::map<ESM::RefId, MWMechanics::SkillValue> mSkillValues;
        std::map<ESM::RefId, MyGUI::TextBox*> mAttributeWidgets;
        std::map<ESM::RefId, std::pair<MyGUI::TextBox*, MyGUI::TextBox*>> mSkillWidgetMap;
        std::map<std::string, MyGUI::Widget*> mFactionWidgetMap;
        FactionList mFactions; ///< Stores a list of factions and the current rank
        ESM::RefId mBirthSignId;
        int mReputation, mBounty;
        int mForceShown = -1, mForceMaxShown = -1; ///< Jediwind: last Force shown

        // Jediwind: the Alignment tab
        MyGUI::Button* mCharacterTab = nullptr;
        MyGUI::Button* mAlignmentTab = nullptr;
        MyGUI::Widget* mAlignmentPage = nullptr;
        MyGUI::Widget* mAlignmentPortrait = nullptr;
        MyGUI::Widget* mAlignmentInfo = nullptr;
        MyGUI::Widget* mAlignmentAbout = nullptr;
        MyGUI::Widget* mAlignmentGlow = nullptr; ///< behind the player
        MyGUI::Widget* mAlignmentMeter = nullptr; ///< before the player
        MyGUI::Widget* mAlignmentMarker = nullptr;
        std::vector<MyGUI::Widget*> mAlignmentSegments; ///< the meter, light (top) to dark
        std::vector<MyGUI::Widget*> mAlignmentMirror; ///< its dim twin on the right
        std::vector<MyGUI::ImageBox*> mAlignmentGlowBands; ///< top to bottom
        MyGUI::TextBox* mAlignmentLightLabel = nullptr;
        MyGUI::TextBox* mAlignmentDarkLabel = nullptr;
        float mAlignmentLean = 0.f; ///< +1 light .. -1 dark, for the marker
        MyGUI::ImageBox* mAlignmentTint = nullptr;
        MyGUI::ImageBox* mAlignmentLightEmblem = nullptr;
        MyGUI::ImageBox* mAlignmentDarkEmblem = nullptr;
        MyGUI::ImageBox* mAlignmentAvatar = nullptr;
        osg::Group* mPreviewParent = nullptr;
        Resource::ResourceSystem* mResourceSystem = nullptr;
        std::unique_ptr<MWRender::InventoryPreview> mAlignmentPreview;
        std::unique_ptr<MyGUIPlatform::OSGTexture> mAlignmentPreviewTexture;
        bool mShowAlignment = false;
        int mAlignmentLight = 0;
        int mAlignmentDark = 0;

        void showAlignmentTab(bool alignment);
        void onStatsTabClicked(MyGUI::Widget* sender);
        void updateAlignment();
        void updateAlignmentPreviewSize();
        void layoutAlignmentPage();
        std::vector<MyGUI::Widget*> mSkillWidgets; //< Skills and other information
        std::set<ESM::RefId> mExpelled;

        bool mChanged;
        const int mMinFullWidth;

    protected:
        void onPinToggled() override;
        void onTitleDoubleClicked() override;
    };
}
#endif
