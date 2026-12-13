#include "statswindow.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string_view>

#include <MyGUI_Button.h>
#include <MyGUI_Gui.h>
#include <MyGUI_ImageBox.h>
#include <MyGUI_InputManager.h>
#include <MyGUI_LanguageManager.h>
#include <MyGUI_ProgressBar.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_ScrollView.h>
#include <MyGUI_TextIterator.h>
#include <MyGUI_Window.h>

#include <components/debug/debuglog.hpp>

#include <components/esm3/loadbsgn.hpp>
#include <components/esm3/loadclas.hpp>
#include <components/esm3/loadfact.hpp>
#include <components/esm3/loadgmst.hpp>
#include <components/esm3/loadrace.hpp>

#include <components/l10n/manager.hpp>
#include <components/jediwind/rpg/starwind.hpp>
#include <components/settings/values.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/windowmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"
#include "../mwworld/player.hpp"

#include "../mwmechanics/actorutil.hpp"
#include "../mwmechanics/npcstats.hpp"

#include "tooltips.hpp"

#include "../mwrender/characterpreview.hpp"

#include <osg/Texture2D>

#include <components/myguiplatform/myguitexture.hpp>

namespace
{
    constexpr int sAlignmentMarkerWidth = 22;
    constexpr int sAlignmentMarkerHeight = 21;

    /// Jediwind: the Alignment page's colour for a lean of +1 (light, blue) through 0 (violet) to
    /// -1 (dark, red).
    MyGUI::Colour alignmentColour(float lean)
    {
        const MyGUI::Colour blue(0.22f, 0.55f, 1.f);
        const MyGUI::Colour violet(0.46f, 0.26f, 0.80f);
        const MyGUI::Colour red(0.95f, 0.12f, 0.10f);
        const MyGUI::Colour& to = lean >= 0.f ? blue : red;
        const float u = std::min(std::abs(lean), 1.f);
        return MyGUI::Colour(violet.red + (to.red - violet.red) * u, violet.green + (to.green - violet.green) * u,
            violet.blue + (to.blue - violet.blue) * u);
    }
}

namespace MWGui
{
    StatsWindow::StatsWindow(DragAndDrop* drag, osg::Group* previewParent, Resource::ResourceSystem* resourceSystem)
        : WindowPinnableBase("openmw_stats_window.layout")
        , NoDrop(drag, mMainWidget)
        , mSkillView(nullptr)
        , mReputation(0)
        , mBounty(0)
        , mChanged(true)
        , mMinFullWidth(mMainWidget->getSize().width)
        , mPreviewParent(previewParent)
        , mResourceSystem(resourceSystem)
    {
        getWidget(mCharacterTab, "CharacterTab");
        getWidget(mAlignmentTab, "AlignmentTab");
        getWidget(mAlignmentPage, "AlignmentPage");
        getWidget(mAlignmentGlow, "AlignmentGlow");
        getWidget(mAlignmentMeter, "AlignmentMeter");
        getWidget(mAlignmentLightLabel, "AlignmentLightLabel");
        getWidget(mAlignmentDarkLabel, "AlignmentDarkLabel");
        getWidget(mAlignmentTint, "AlignmentTint");
        getWidget(mAlignmentLightEmblem, "AlignmentLightEmblem");
        getWidget(mAlignmentDarkEmblem, "AlignmentDarkEmblem");
        getWidget(mAlignmentAvatar, "AlignmentAvatar");
        mCharacterTab->eventMouseButtonClick += MyGUI::newDelegate(this, &StatsWindow::onStatsTabClicked);
        mAlignmentTab->eventMouseButtonClick += MyGUI::newDelegate(this, &StatsWindow::onStatsTabClicked);
        getWidget(mAlignmentPortrait, "AlignmentPortrait");
        getWidget(mAlignmentInfo, "AlignmentInfo");
        getWidget(mAlignmentAbout, "AlignmentAbout");
        const auto addPlain = [](MyGUI::Widget* parent, const MyGUI::Colour& colour) {
            auto* box = parent->createWidget<MyGUI::ImageBox>(
                "ImageBox", MyGUI::IntCoord(0, 0, 1, 1), MyGUI::Align::Default);
            box->setImageTexture("white");
            box->setColour(colour);
            box->setNeedMouseFocus(false);
            return box;
        };
        // The meter: an upright bow of thin slices, the light side's blue at the top through violet to
        // the dark side's red at the bottom, with a dim twin on the far side and an arrowhead at the
        // rating (all placed by layoutAlignmentPage).
        constexpr int slices = 64;
        for (int i = 0; i < slices; ++i)
        {
            mAlignmentSegments.push_back(addPlain(mAlignmentMeter, alignmentColour(1.f - 2.f * (i + 0.5f) / slices)));
            auto* twin = addPlain(mAlignmentMeter, MyGUI::Colour(0.35f, 0.45f, 0.6f));
            twin->setAlpha(0.3f);
            mAlignmentMirror.push_back(twin);
        }
        // The arrowhead points left at the meter: a white one with a blue one inside it.
        mAlignmentMarker = mAlignmentMeter->createWidget<MyGUI::Widget>(
            "", MyGUI::IntCoord(0, 0, sAlignmentMarkerWidth, sAlignmentMarkerHeight), MyGUI::Align::Default);
        mAlignmentMarker->setNeedMouseFocus(false);
        const int middleRow = sAlignmentMarkerHeight / 2;
        for (int row = 0; row < sAlignmentMarkerHeight; ++row)
        {
            const int left = std::abs(row - middleRow) * 2;
            addPlain(mAlignmentMarker, MyGUI::Colour(1.f, 1.f, 1.f))
                ->setCoord(left, row, sAlignmentMarkerWidth - left, 1);
        }
        for (int row = 4; row < sAlignmentMarkerHeight - 4; ++row)
        {
            const int left = std::abs(row - middleRow) * 2 + 7;
            addPlain(mAlignmentMarker, MyGUI::Colour(0.2f, 0.45f, 1.f))
                ->setCoord(left, row, sAlignmentMarkerWidth - 3 - left, 1);
        }
        // The glow behind the player: bands that thicken towards the floor.
        constexpr int bands = 32;
        for (int i = 0; i < bands; ++i)
            mAlignmentGlowBands.push_back(addPlain(mAlignmentGlow, MyGUI::Colour(1.f, 1.f, 1.f)));
        mAlignmentLightEmblem->setColour(MyGUI::Colour(0.80f, 0.88f, 1.f));
        mAlignmentDarkEmblem->setColour(MyGUI::Colour(1.f, 0.25f, 0.18f));
        mAlignmentLightLabel->setTextColour(alignmentColour(1.f));
        mAlignmentDarkLabel->setTextColour(alignmentColour(-1.f));

        const MWWorld::ESMStore& store = *MWBase::Environment::get().getESMStore();
        MyGUI::Widget* attributeView = getWidget("AttributeView");
        MyGUI::IntCoord coord{ 0, 0, 204, 18 };
        const MyGUI::Align alignment = MyGUI::Align::Left | MyGUI::Align::Top | MyGUI::Align::HStretch;
        for (const ESM::Attribute& attribute : store.get<ESM::Attribute>())
        {
            auto* box = attributeView->createWidget<MyGUI::Button>({}, coord, alignment);
            box->setUserString("ToolTipType", "Layout");
            box->setUserString("ToolTipLayout", "AttributeToolTip");
            box->setUserString("Caption_AttributeName", attribute.mName);
            box->setUserString("Caption_AttributeDescription", attribute.mDescription);
            box->setUserString("ImageTexture_AttributeImage", attribute.mIcon);
            coord.top += coord.height;
            auto* name = box->createWidget<MyGUI::TextBox>("SandText", { 0, 0, 160, 18 }, alignment);
            name->setNeedMouseFocus(false);
            name->setCaption(attribute.mName);
            auto* value = box->createWidget<MyGUI::TextBox>(
                "SandTextRight", { 160, 0, 44, 18 }, MyGUI::Align::Right | MyGUI::Align::Top);
            value->setNeedMouseFocus(false);
            mAttributeWidgets.emplace(attribute.mId, value);
        }

        getWidget(mSkillView, "SkillView");
        getWidget(mLeftPane, "LeftPane");
        getWidget(mRightPane, "RightPane");

        for (const ESM::Skill& skill : store.get<ESM::Skill>())
        {
            mSkillValues.emplace(skill.mId, MWMechanics::SkillValue());
            mSkillWidgetMap.emplace(skill.mId, std::make_pair<MyGUI::TextBox*, MyGUI::TextBox*>(nullptr, nullptr));
        }

        MyGUI::Window* t = mMainWidget->castType<MyGUI::Window>();
        t->eventWindowChangeCoord += MyGUI::newDelegate(this, &StatsWindow::onWindowResize);

        if (Settings::gui().mControllerMenus)
        {
            setPinButtonVisible(false);
            mControllerButtons.mLStick = "#{Interface:Mouse}";
            mControllerButtons.mRStick = "#{Interface:ScrollDown}";
            mControllerButtons.mB = "#{Interface:Back}";
        }

        onWindowResize(t);

        // Jediwind: Starwind's Magicka is the Force, so its bar goes and the other three share the room.
        if (Jediwind::Rpg::starwindLoaded())
        {
            MyGUI::Widget* bar = nullptr;
            getWidget(bar, "Magicka");
            bar->setVisible(false);
            int top = 8;
            for (const char* name : { "Health", "Force", "Fatigue" })
            {
                getWidget(bar, name);
                bar->setPosition(bar->getLeft(), top);
                top += 22;
            }
        }

        // Jediwind: start on the Character tab (needs the panes above). Test harness: JEDIWIND_DEBUG_UI
        // containing "alignment" opens on the Alignment tab.
        const char* debugUi = std::getenv("JEDIWIND_DEBUG_UI");
        showAlignmentTab(debugUi != nullptr && std::string_view(debugUi).find("alignment") != std::string_view::npos);
        updateAlignment();
    }

    void StatsWindow::onMouseWheel(MyGUI::Widget* /*sender*/, int rel)
    {
        if (mSkillView->getViewOffset().top + rel * 0.3 > 0)
            mSkillView->setViewOffset(MyGUI::IntPoint(0, 0));
        else
            mSkillView->setViewOffset(
                MyGUI::IntPoint(0, static_cast<int>(mSkillView->getViewOffset().top + rel * 0.3)));
    }

    StatsWindow::~StatsWindow() = default;

    void StatsWindow::onStatsTabClicked(MyGUI::Widget* sender)
    {
        showAlignmentTab(sender == mAlignmentTab);
    }

    void StatsWindow::showAlignmentTab(bool alignment)
    {
        mShowAlignment = alignment;
        mCharacterTab->setStateSelected(!alignment);
        mAlignmentTab->setStateSelected(alignment);
        mAlignmentPage->setVisible(alignment);
        mLeftPane->setVisible(!alignment);
        if (alignment)
        {
            mRightPane->setVisible(false);
            // The player as the inventory shows them, rendered for this page.
            mAlignmentPreview = std::make_unique<MWRender::InventoryPreview>(
                mPreviewParent, mResourceSystem, MWMechanics::getPlayer());
            mAlignmentPreviewTexture = std::make_unique<MyGUIPlatform::OSGTexture>(
                mAlignmentPreview->getTexture(), mAlignmentPreview->getTextureStateSet());
            mAlignmentPreview->rebuild();
            mAlignmentAvatar->setRenderItemTexture(mAlignmentPreviewTexture.get());
            layoutAlignmentPage();
            mAlignmentPreview->update();
            updateAlignment();
        }
        else
        {
            mAlignmentAvatar->setRenderItemTexture(nullptr);
            mAlignmentPreviewTexture.reset();
            mAlignmentPreview.reset();
            onWindowResize(mMainWidget->castType<MyGUI::Window>());
        }
    }

    void StatsWindow::updateAlignmentPreviewSize()
    {
        if (!mAlignmentPreview)
            return;
        const MyGUI::IntSize size = mAlignmentAvatar->getSize();
        const float scale = MWBase::Environment::get().getWindowManager()->getScalingFactor();
        const int width = std::min(mAlignmentPreview->getTextureWidth(), static_cast<int>(size.width * scale));
        const int height = std::min(mAlignmentPreview->getTextureHeight(), static_cast<int>(size.height * scale));
        mAlignmentPreview->setViewport(std::max(width, 1), std::max(height, 1));
        const float top = height / static_cast<float>(mAlignmentPreview->getTextureHeight());
        const float right = width / static_cast<float>(mAlignmentPreview->getTextureWidth());
        // The widget is Y-down, the render is Y-up.
        mAlignmentAvatar->getSubWidgetMain()->_setUVSet(MyGUI::FloatRect(0.f, top, right, 0.f));
    }

    void StatsWindow::setJediwindAlignment(int light, int dark)
    {
        mAlignmentLight = light;
        mAlignmentDark = dark;
        updateAlignment();
    }

    void StatsWindow::updateAlignment()
    {
        // Matches alignment.lua: Light Side from a rating of +75, Dark Side from -75.
        constexpr int threshold = 75;
        constexpr float gaugeRange = 150.f;
        const int rating = mAlignmentLight - mAlignmentDark;
        setText("AlignmentLight", MyGUI::utility::toString(mAlignmentLight));
        setText("AlignmentDark", MyGUI::utility::toString(mAlignmentDark));
        setText("AlignmentRating", (rating > 0 ? "+" : "") + MyGUI::utility::toString(rating));
        MyGUI::TextBox* name;
        getWidget(name, "AlignmentName");
        const float lean = std::clamp(rating / gaugeRange, -1.f, 1.f); // +1 light .. -1 dark
        if (rating >= threshold)
            name->setCaptionWithReplacing("#{Jediwind:alignmentLight}");
        else if (rating <= -threshold)
            name->setCaptionWithReplacing("#{Jediwind:alignmentDark}");
        else
            name->setCaptionWithReplacing("#{Jediwind:alignmentNeutral}");
        mAlignmentLean = lean;
        layoutAlignmentPage(); // the marker
        // The backdrop takes the meter's colour at the marker: a faint wash, and a glow that rises
        // from the floor, stronger the further the lean. The emblem leaned away from fades.
        const MyGUI::Colour colour = alignmentColour(lean);
        const float strength = 0.45f + 0.55f * std::abs(lean);
        mAlignmentTint->setColour(colour);
        mAlignmentTint->setAlpha(0.06f + 0.08f * std::abs(lean));
        const int bands = static_cast<int>(mAlignmentGlowBands.size());
        for (int i = 0; i < bands; ++i)
        {
            const float depth = (i + 1) / static_cast<float>(bands); // 0 top .. 1 floor
            mAlignmentGlowBands[i]->setColour(colour);
            mAlignmentGlowBands[i]->setAlpha(0.6f * strength * depth * depth);
        }
        mAlignmentLightEmblem->setAlpha(0.3f + 0.7f * std::max(0.f, lean));
        mAlignmentDarkEmblem->setAlpha(0.3f + 0.7f * std::max(0.f, -lean));
    }

    void StatsWindow::layoutAlignmentPage()
    {
        // The player's portrait with the meter on the left; on the right the points above the description.
        const MyGUI::IntSize page = mAlignmentPage->getSize();
        constexpr int margin = 8;
        constexpr int gap = 6;
        constexpr int infoHeight = 126;
        const int height = std::max(page.height - 6, 60);
        const int room = page.width - 2 * margin - gap;
        const int portrait = std::clamp(height * 4 / 5, 150, std::max(room - 200, 150));
        const int right = std::max(room - portrait, 60);
        const int rightX = margin + portrait + gap;
        mAlignmentPortrait->setCoord(margin, 0, portrait, height);
        mAlignmentInfo->setCoord(rightX, 0, right, std::min(infoHeight, height));
        mAlignmentAbout->setVisible(height >= infoHeight + gap + 60);
        mAlignmentAbout->setCoord(rightX, infoHeight + gap, right, std::max(height - infoHeight - gap, 1));

        // Inside the portrait: the wash and the glow fill it, the player stands in the centre.
        const int innerWidth = portrait - 4;
        const int innerHeight = height - 4;
        mAlignmentTint->setCoord(2, 2, innerWidth, innerHeight);
        mAlignmentGlow->setCoord(2, 2, innerWidth, innerHeight);
        mAlignmentMeter->setCoord(2, 2, innerWidth, innerHeight);
        const int bands = static_cast<int>(mAlignmentGlowBands.size());
        for (int i = 0; i < bands; ++i)
        {
            const int y0 = innerHeight * i / bands;
            const int y1 = innerHeight * (i + 1) / bands;
            mAlignmentGlowBands[i]->setCoord(0, y0, innerWidth, std::max(y1 - y0, 1));
        }
        const int avatarHeight = innerHeight - 4;
        const int avatarWidth = std::min(innerWidth - 4, avatarHeight * 3 / 4);
        mAlignmentAvatar->setCoord(2 + (innerWidth - avatarWidth) / 2, 4, avatarWidth, avatarHeight);

        // The meter: "Light" and its emblem at the top, "Dark" and its emblem at the bottom, and
        // between them the bow, widest and furthest left at its middle.
        constexpr int labelHeight = 22;
        constexpr int edge = 6;
        mAlignmentLightEmblem->setCoord(edge, 4, labelHeight, labelHeight);
        mAlignmentLightLabel->setCoord(edge + labelHeight + 4, 4, 90, labelHeight);
        mAlignmentDarkEmblem->setCoord(edge, innerHeight - 4 - labelHeight, labelHeight, labelHeight);
        mAlignmentDarkLabel->setCoord(edge + labelHeight + 4, innerHeight - 4 - labelHeight, 90, labelHeight);
        const int top = 4 + labelHeight + 6;
        const int barHeight = std::max(innerHeight - 2 * top, 16);
        const float bow = std::clamp(barHeight / 12.f, 3.f, 16.f);
        constexpr float thickness = 15.f;
        const auto sliceLeft = [&](float t) { // t: 0 at the top .. 1 at the bottom
            const float s = 2.f * t - 1.f;
            return edge + 4 + bow * s * s;
        };
        const auto sliceWidth = [&](float t) {
            const float s = 2.f * t - 1.f;
            return thickness * (0.45f + 0.55f * (1.f - s * s * s * s));
        };
        const int count = static_cast<int>(mAlignmentSegments.size());
        for (int i = 0; i < count; ++i)
        {
            const float t = (i + 0.5f) / count;
            const int y0 = top + barHeight * i / count;
            const int y1 = top + barHeight * (i + 1) / count;
            const int x = static_cast<int>(std::lround(sliceLeft(t)));
            const int width = std::max(static_cast<int>(std::lround(sliceWidth(t))), 2);
            mAlignmentSegments[i]->setCoord(x, y0, width, std::max(y1 - y0, 1));
            mAlignmentMirror[i]->setCoord(innerWidth - x - width, y0, width, std::max(y1 - y0, 1));
        }
        const float markerT = 0.5f - 0.5f * mAlignmentLean;
        mAlignmentMarker->setPosition(static_cast<int>(std::lround(sliceLeft(markerT) + sliceWidth(markerT))) + 3,
            top + static_cast<int>(std::lround(markerT * barHeight)) - sAlignmentMarkerHeight / 2);
        updateAlignmentPreviewSize();
    }

    void StatsWindow::onWindowResize(MyGUI::Window* window)
    {
        layoutAlignmentPage();
        if (mShowAlignment)
            return;
        // Below the Character and Alignment tabs.
        constexpr int tabsHeight = 30;
        int windowWidth = window->getSize().width;
        int windowHeight = window->getSize().height - tabsHeight;

        // initial values defined in openmw_stats_window.layout, if custom options are not present in .layout, a default
        // is loaded
        float leftPaneRatio = 0.44f;
        if (mLeftPane->isUserString("LeftPaneRatio"))
            leftPaneRatio = MyGUI::utility::parseFloat(mLeftPane->getUserString("LeftPaneRatio"));

        int leftOffsetWidth = 24;
        if (mLeftPane->isUserString("LeftOffsetWidth"))
            leftOffsetWidth = MyGUI::utility::parseInt(mLeftPane->getUserString("LeftOffsetWidth"));

        float rightPaneRatio = 1.f - leftPaneRatio;
        int minLeftWidth = static_cast<int>(mMinFullWidth * leftPaneRatio);
        int minLeftOffsetWidth = minLeftWidth + leftOffsetWidth;

        // if there's no space for right pane
        mRightPane->setVisible(windowWidth >= minLeftOffsetWidth);
        if (!mRightPane->getVisible())
        {
            mLeftPane->setCoord(MyGUI::IntCoord(0, tabsHeight, windowWidth - leftOffsetWidth, windowHeight));
        }
        // if there's some space for right pane
        else if (windowWidth < mMinFullWidth)
        {
            mLeftPane->setCoord(MyGUI::IntCoord(0, tabsHeight, minLeftWidth, windowHeight));
            mRightPane->setCoord(MyGUI::IntCoord(minLeftWidth, tabsHeight, windowWidth - minLeftWidth, windowHeight));
        }
        // if there's enough space for both panes
        else
        {
            mLeftPane->setCoord(
                MyGUI::IntCoord(0, tabsHeight, static_cast<int>(leftPaneRatio * windowWidth), windowHeight));
            mRightPane->setCoord(MyGUI::IntCoord(static_cast<int>(leftPaneRatio * windowWidth), tabsHeight,
                static_cast<int>(rightPaneRatio * windowWidth), windowHeight));
        }

        // Canvas size must be expressed with VScroll disabled, otherwise MyGUI would expand the scroll area when the
        // scrollbar is hidden
        mSkillView->setVisibleVScroll(false);
        mSkillView->setCanvasSize(mSkillView->getWidth(), mSkillView->getCanvasSize().height);
        mSkillView->setVisibleVScroll(true);
    }

    void StatsWindow::setBar(const std::string& name, const std::string& tname, int val, int max)
    {
        MyGUI::ProgressBar* pt;
        getWidget(pt, name);

        std::stringstream out;
        out << val << "/" << max;
        setText(tname, out.str());

        pt->setProgressRange(std::max(0, max));
        pt->setProgressPosition(std::max(0, val));
    }

    void StatsWindow::setPlayerName(const std::string& playerName)
    {
        mMainWidget->castType<MyGUI::Window>()->setCaption(playerName);
    }

    void StatsWindow::setAttribute(ESM::RefId id, const MWMechanics::AttributeValue& value)
    {
        auto it = mAttributeWidgets.find(id);
        if (it != mAttributeWidgets.end())
        {
            MyGUI::TextBox* box = it->second;
            box->setCaption(std::to_string(static_cast<int>(value.getModified())));
            if (value.getModified() > value.getBase())
                box->_setWidgetState("increased");
            else if (value.getModified() < value.getBase())
                box->_setWidgetState("decreased");
            else
                box->_setWidgetState("normal");
        }
    }

    void StatsWindow::setValue(std::string_view id, const MWMechanics::DynamicStat<float>& value)
    {
        int current = static_cast<int>(value.getCurrent());
        int modified = static_cast<int>(value.getModified(false));

        // Fatigue can be negative
        if (id != "FBar")
            current = std::max(0, current);

        setBar(std::string(id), std::string(id) + "T", current, modified);

        // health, magicka, fatigue tooltip
        MyGUI::Widget* w;
        std::string valStr = MyGUI::utility::toString(current) + " / " + MyGUI::utility::toString(modified);
        if (id == "HBar")
        {
            getWidget(w, "Health");
            w->setUserString("Caption_HealthDescription", "#{sHealthDesc}\n" + valStr);
        }
        else if (id == "MBar")
        {
            getWidget(w, "Magicka");
            w->setUserString("Caption_HealthDescription", "#{sMagDesc}\n" + valStr);
        }
        else if (id == "FBar")
        {
            getWidget(w, "Fatigue");
            w->setUserString("Caption_HealthDescription", "#{sFatDesc}\n" + valStr);
        }
    }

    void StatsWindow::setValue(std::string_view id, const std::string& value)
    {
        if (id == "name")
            setPlayerName(value);
        else if (id == "race")
            setText("RaceText", value);
        else if (id == "class")
            setText("ClassText", value);
    }

    void StatsWindow::setValue(std::string_view id, int value)
    {
        if (id == "level")
        {
            std::ostringstream text;
            text << value;
            setText("LevelText", text.str());
        }
    }

    void setSkillProgress(MyGUI::Widget* w, float progress, ESM::RefId skillId)
    {
        MWWorld::Ptr player = MWMechanics::getPlayer();
        const MWWorld::ESMStore& esmStore = *MWBase::Environment::get().getESMStore();

        float progressRequirement = player.getClass().getNpcStats(player).getSkillProgressRequirement(
            skillId, *esmStore.get<ESM::Class>().find(player.get<ESM::NPC>()->mBase->mClass));

        // This is how vanilla MW displays the progress bar (I think). Note it's slightly inaccurate,
        // due to the int casting in the skill levelup logic. Also the progress label could in rare cases
        // reach 100% without the skill levelling up.
        // Leaving the original display logic for now, for consistency with ess-imported savegames.
        int progressPercent = int(float(progress) / float(progressRequirement) * 100.f + 0.5f);

        w->setUserString("Caption_SkillProgressText", MyGUI::utility::toString(progressPercent) + "/100");
        w->setUserString("RangePosition_SkillProgress", MyGUI::utility::toString(progressPercent));
    }

    void StatsWindow::setValue(ESM::RefId id, const MWMechanics::SkillValue& value)
    {
        mSkillValues[id] = value;
        std::pair<MyGUI::TextBox*, MyGUI::TextBox*> widgets = mSkillWidgetMap[id];
        MyGUI::TextBox* valueWidget = widgets.second;
        MyGUI::TextBox* nameWidget = widgets.first;
        if (valueWidget && nameWidget)
        {
            float modified = value.getModified(), base = value.getBase();
            std::string text = MyGUI::utility::toString(static_cast<int>(modified));
            std::string state = "normal";
            if (modified > base)
                state = "increased";
            else if (modified < base)
                state = "decreased";

            int widthBefore = valueWidget->getTextSize().width;

            valueWidget->setCaption(text);
            valueWidget->_setWidgetState(state);

            int widthAfter = valueWidget->getTextSize().width;
            if (widthBefore != widthAfter)
            {
                valueWidget->setCoord(valueWidget->getLeft() - (widthAfter - widthBefore), valueWidget->getTop(),
                    valueWidget->getWidth() + (widthAfter - widthBefore), valueWidget->getHeight());
                nameWidget->setSize(nameWidget->getWidth() - (widthAfter - widthBefore), nameWidget->getHeight());
            }

            if (value.getBase() < 100)
            {
                nameWidget->setUserString("Visible_SkillMaxed", "false");
                nameWidget->setUserString("UserData^Hidden_SkillMaxed", "true");
                nameWidget->setUserString("Visible_SkillProgressVBox", "true");
                nameWidget->setUserString("UserData^Hidden_SkillProgressVBox", "false");

                valueWidget->setUserString("Visible_SkillMaxed", "false");
                valueWidget->setUserString("UserData^Hidden_SkillMaxed", "true");
                valueWidget->setUserString("Visible_SkillProgressVBox", "true");
                valueWidget->setUserString("UserData^Hidden_SkillProgressVBox", "false");

                setSkillProgress(nameWidget, value.getProgress(), id);
                setSkillProgress(valueWidget, value.getProgress(), id);
            }
            else
            {
                nameWidget->setUserString("Visible_SkillMaxed", "true");
                nameWidget->setUserString("UserData^Hidden_SkillMaxed", "false");
                nameWidget->setUserString("Visible_SkillProgressVBox", "false");
                nameWidget->setUserString("UserData^Hidden_SkillProgressVBox", "true");

                valueWidget->setUserString("Visible_SkillMaxed", "true");
                valueWidget->setUserString("UserData^Hidden_SkillMaxed", "false");
                valueWidget->setUserString("Visible_SkillProgressVBox", "false");
                valueWidget->setUserString("UserData^Hidden_SkillProgressVBox", "true");
            }
        }
    }

    void StatsWindow::configureSkills(const std::vector<ESM::RefId>& major, const std::vector<ESM::RefId>& minor)
    {
        mMajorSkills = major;
        mMinorSkills = minor;

        // Update misc skills with the remaining skills not in major or minor
        std::set<ESM::RefId> skillSet;
        std::copy(major.begin(), major.end(), std::inserter(skillSet, skillSet.begin()));
        std::copy(minor.begin(), minor.end(), std::inserter(skillSet, skillSet.begin()));
        mMiscSkills.clear();
        const auto& store = MWBase::Environment::get().getWorld()->getStore().get<ESM::Skill>();
        for (const auto& skill : store)
        {
            if (!skillSet.contains(skill.mId))
                mMiscSkills.push_back(skill.mId);
        }

        updateSkillArea();
    }

    void StatsWindow::onFrame(float dt)
    {
        NoDrop::onFrame(dt);

        MWWorld::Ptr player = MWMechanics::getPlayer();
        const MWMechanics::NpcStats& playerStats = player.getClass().getNpcStats(player);
        const auto& store = MWBase::Environment::get().getESMStore();

        std::stringstream detail;
        bool first = true;
        for (const auto& attribute : store->get<ESM::Attribute>())
        {
            int mult = playerStats.getLevelupAttributeMultiplier(attribute.mId);
            mult = std::min(mult, static_cast<int>(100 - playerStats.getAttribute(attribute.mId).getBase()));
            if (mult > 1)
            {
                if (!first)
                    detail << '\n';
                detail << attribute.mName << " x" << MyGUI::utility::toString(mult);
                first = false;
            }
        }
        std::string detailText = detail.str();

        // Jediwind: the Force, as the HUD shows it
        {
            const auto& combat = player.getClass().getCreatureStats(player).getJediwindCombat();
            const int force = static_cast<int>(std::max(0.f, combat.mForce));
            const int forceMax = static_cast<int>(combat.mForceMax);
            if (force != mForceShown || forceMax != mForceMaxShown)
            {
                mForceShown = force;
                mForceMaxShown = forceMax;
                setBar("JBar", "JBarT", force, forceMax);
                const MWWorld::ESMStore& store = *MWBase::Environment::get().getESMStore();
                MyGUI::Widget* w;
                getWidget(w, "Force");
                w->setUserString("Caption_HealthDescription",
                    MWBase::Environment::get().getL10nManager()->getContext("Jediwind")->formatMessage("forceDescription",
                        { "willpower", "mysticism" },
                        { icu::UnicodeString::fromUTF8(store.get<ESM::Attribute>().find(ESM::Attribute::Willpower)->mName),
                            icu::UnicodeString::fromUTF8(store.get<ESM::Skill>().find(ESM::Skill::Mysticism)->mName) })
                        + "\n" + std::to_string(force) + " / " + std::to_string(forceMax));
            }
        }

        // level progress
        MyGUI::Widget* levelWidget;
        for (int i = 0; i < 2; ++i)
        {
            int max = store->get<ESM::GameSetting>().find("iLevelUpTotal")->mValue.getInteger();
            getWidget(levelWidget, i == 0 ? "Level_str" : "LevelText");

            levelWidget->setUserString(
                "RangePosition_LevelProgress", MyGUI::utility::toString(playerStats.getLevelProgress()));
            levelWidget->setUserString("Range_LevelProgress", MyGUI::utility::toString(max));
            levelWidget->setUserString("Caption_LevelProgressText",
                MyGUI::utility::toString(playerStats.getLevelProgress()) + "/" + MyGUI::utility::toString(max));
            levelWidget->setUserString("Caption_LevelDetailText", detailText);
        }

        setFactions(playerStats.getFactionRanks());
        setExpelled(playerStats.getExpelled());

        const auto& signId = MWBase::Environment::get().getWorld()->getPlayer().getBirthSign();

        setBirthSign(signId);
        setReputation(playerStats.getReputation());
        setBounty(playerStats.getBounty());

        if (mChanged)
            updateSkillArea();
    }

    void StatsWindow::setFactions(const FactionList& factions)
    {
        if (mFactions != factions)
        {
            mFactions = factions;
            mChanged = true;
        }
    }

    void StatsWindow::setExpelled(const std::set<ESM::RefId>& expelled)
    {
        if (mExpelled != expelled)
        {
            mExpelled = expelled;
            mChanged = true;
        }
    }

    void StatsWindow::setBirthSign(const ESM::RefId& signId)
    {
        if (signId != mBirthSignId)
        {
            mBirthSignId = signId;
            mChanged = true;
        }
    }

    void StatsWindow::addSeparator(MyGUI::IntCoord& coord1, MyGUI::IntCoord& coord2)
    {
        MyGUI::ImageBox* separator = mSkillView->createWidget<MyGUI::ImageBox>("MW_HLine",
            MyGUI::IntCoord(10, coord1.top, coord1.width + coord2.width - 4, 18),
            MyGUI::Align::Left | MyGUI::Align::Top | MyGUI::Align::HStretch);
        separator->eventMouseWheel += MyGUI::newDelegate(this, &StatsWindow::onMouseWheel);
        mSkillWidgets.push_back(separator);

        coord1.top += separator->getHeight();
        coord2.top += separator->getHeight();
    }

    void StatsWindow::addGroup(std::string_view label, MyGUI::IntCoord& coord1, MyGUI::IntCoord& coord2)
    {
        MyGUI::TextBox* groupWidget = mSkillView->createWidget<MyGUI::TextBox>("SandBrightText",
            MyGUI::IntCoord(0, coord1.top, coord1.width + coord2.width, coord1.height),
            MyGUI::Align::Left | MyGUI::Align::Top | MyGUI::Align::HStretch);
        groupWidget->setCaption(MyGUI::UString(label));
        groupWidget->eventMouseWheel += MyGUI::newDelegate(this, &StatsWindow::onMouseWheel);
        mSkillWidgets.push_back(groupWidget);

        const int lineHeight = Settings::gui().mFontSize + 2;
        coord1.top += lineHeight;
        coord2.top += lineHeight;
    }

    std::pair<MyGUI::TextBox*, MyGUI::TextBox*> StatsWindow::addValueItem(std::string_view text,
        const std::string& value, const std::string& state, MyGUI::IntCoord& coord1, MyGUI::IntCoord& coord2)
    {
        MyGUI::TextBox *skillNameWidget, *skillValueWidget;

        skillNameWidget = mSkillView->createWidget<MyGUI::TextBox>(
            "SandText", coord1, MyGUI::Align::Left | MyGUI::Align::Top | MyGUI::Align::HStretch);
        skillNameWidget->setCaption(MyGUI::UString(text));
        skillNameWidget->eventMouseWheel += MyGUI::newDelegate(this, &StatsWindow::onMouseWheel);

        skillValueWidget = mSkillView->createWidget<MyGUI::TextBox>(
            "SandTextRight", coord2, MyGUI::Align::Right | MyGUI::Align::Top);
        skillValueWidget->setCaption(value);
        skillValueWidget->_setWidgetState(state);
        skillValueWidget->eventMouseWheel += MyGUI::newDelegate(this, &StatsWindow::onMouseWheel);

        // resize dynamically according to text size
        int textWidthPlusMargin = skillValueWidget->getTextSize().width + 12;
        skillValueWidget->setCoord(
            coord2.left + coord2.width - textWidthPlusMargin, coord2.top, textWidthPlusMargin, coord2.height);
        skillNameWidget->setSize(skillNameWidget->getSize() + MyGUI::IntSize(coord2.width - textWidthPlusMargin, 0));

        mSkillWidgets.push_back(skillNameWidget);
        mSkillWidgets.push_back(skillValueWidget);

        const int lineHeight = Settings::gui().mFontSize + 2;
        coord1.top += lineHeight;
        coord2.top += lineHeight;

        return std::make_pair(skillNameWidget, skillValueWidget);
    }

    MyGUI::Widget* StatsWindow::addItem(const std::string& text, MyGUI::IntCoord& coord1, MyGUI::IntCoord& coord2)
    {
        MyGUI::TextBox* skillNameWidget;

        skillNameWidget = mSkillView->createWidget<MyGUI::TextBox>("SandText", coord1, MyGUI::Align::Default);

        skillNameWidget->setCaption(text);
        skillNameWidget->eventMouseWheel += MyGUI::newDelegate(this, &StatsWindow::onMouseWheel);

        int textWidth = skillNameWidget->getTextSize().width;
        skillNameWidget->setSize(textWidth, skillNameWidget->getHeight());

        mSkillWidgets.push_back(skillNameWidget);

        const int lineHeight = Settings::gui().mFontSize + 2;
        coord1.top += lineHeight;
        coord2.top += lineHeight;

        return skillNameWidget;
    }

    void StatsWindow::addSkills(const std::vector<ESM::RefId>& skills, const std::string& titleId,
        const std::string& titleDefault, MyGUI::IntCoord& coord1, MyGUI::IntCoord& coord2)
    {
        // Add a line separator if there are items above
        if (!mSkillWidgets.empty())
        {
            addSeparator(coord1, coord2);
        }

        addGroup(
            MWBase::Environment::get().getWindowManager()->getGameSettingString(titleId, titleDefault), coord1, coord2);

        const MWWorld::ESMStore& esmStore = *MWBase::Environment::get().getESMStore();
        for (const ESM::RefId& skillId : skills)
        {
            const ESM::Skill* skill = esmStore.get<ESM::Skill>().search(skillId);
            if (!skill) // Skip unknown skills
                continue;

            auto skillValue = mSkillValues.find(skill->mId);
            if (skillValue == mSkillValues.end())
            {
                Log(Debug::Error) << "Failed to update stats window: can not find value for skill " << skill->mId;
                continue;
            }

            const ESM::Attribute* attr
                = esmStore.get<ESM::Attribute>().find(ESM::Attribute::indexToRefId(skill->mData.mAttribute));

            std::pair<MyGUI::TextBox*, MyGUI::TextBox*> widgets
                = addValueItem(skill->mName, {}, "normal", coord1, coord2);
            mSkillWidgetMap[skill->mId] = std::move(widgets);

            for (int i = 0; i < 2; ++i)
            {
                mSkillWidgets[mSkillWidgets.size() - 1 - i]->setUserString("ToolTipType", "Layout");
                mSkillWidgets[mSkillWidgets.size() - 1 - i]->setUserString("ToolTipLayout", "SkillToolTip");
                mSkillWidgets[mSkillWidgets.size() - 1 - i]->setUserString(
                    "Caption_SkillName", MyGUI::TextIterator::toTagsString(skill->mName));
                mSkillWidgets[mSkillWidgets.size() - 1 - i]->setUserString(
                    "Caption_SkillDescription", skill->mDescription);
                mSkillWidgets[mSkillWidgets.size() - 1 - i]->setUserString("Caption_SkillAttribute",
                    "#{sGoverningAttribute}: " + MyGUI::TextIterator::toTagsString(attr->mName));
                mSkillWidgets[mSkillWidgets.size() - 1 - i]->setUserString("ImageTexture_SkillImage", skill->mIcon);
                mSkillWidgets[mSkillWidgets.size() - 1 - i]->setUserString("Range_SkillProgress", "100");
            }

            setValue(skill->mId, skillValue->second);
        }
    }

    void StatsWindow::updateSkillArea()
    {
        mChanged = false;

        for (MyGUI::Widget* widget : mSkillWidgets)
        {
            MyGUI::Gui::getInstance().destroyWidget(widget);
        }
        mSkillWidgets.clear();

        const int valueSize = 40;
        MyGUI::IntCoord coord1(10, 0, mSkillView->getWidth() - (10 + valueSize) - 24, 18);
        MyGUI::IntCoord coord2(coord1.left + coord1.width, coord1.top, valueSize, coord1.height);

        if (!mMajorSkills.empty())
            addSkills(mMajorSkills, "sSkillClassMajor", "Major Skills", coord1, coord2);

        if (!mMinorSkills.empty())
            addSkills(mMinorSkills, "sSkillClassMinor", "Minor Skills", coord1, coord2);

        if (!mMiscSkills.empty())
            addSkills(mMiscSkills, "sSkillClassMisc", "Misc Skills", coord1, coord2);

        MWBase::World* world = MWBase::Environment::get().getWorld();
        const MWWorld::ESMStore& store = world->getStore();
        const ESM::NPC* player = world->getPlayerPtr().get<ESM::NPC>()->mBase;

        // race tooltip
        const ESM::Race* playerRace = store.get<ESM::Race>().find(player->mRace);

        MyGUI::Widget* raceWidget;
        getWidget(raceWidget, "RaceText");
        ToolTips::createRaceToolTip(raceWidget, playerRace);
        getWidget(raceWidget, "Race_str");
        ToolTips::createRaceToolTip(raceWidget, playerRace);

        // class tooltip
        MyGUI::Widget* classWidget;

        const ESM::Class* playerClass = store.get<ESM::Class>().find(player->mClass);

        getWidget(classWidget, "ClassText");
        ToolTips::createClassToolTip(classWidget, *playerClass);
        getWidget(classWidget, "Class_str");
        ToolTips::createClassToolTip(classWidget, *playerClass);

        if (!mFactions.empty())
        {
            MWWorld::Ptr playerPtr = MWMechanics::getPlayer();
            const MWMechanics::NpcStats& playerStats = playerPtr.getClass().getNpcStats(playerPtr);
            const std::set<ESM::RefId>& expelled = playerStats.getExpelled();

            bool firstFaction = true;
            for (const auto& [factionId, factionRank] : mFactions)
            {
                const ESM::Faction* faction = store.get<ESM::Faction>().find(factionId);
                if (faction->mData.mIsHidden == 1)
                    continue;

                if (firstFaction)
                {
                    // Add a line separator if there are items above
                    if (!mSkillWidgets.empty())
                        addSeparator(coord1, coord2);

                    addGroup(MWBase::Environment::get().getWindowManager()->getGameSettingString("sFaction", "Faction"),
                        coord1, coord2);

                    firstFaction = false;
                }

                MyGUI::Widget* w = addItem(faction->mName, coord1, coord2);

                std::string text;

                text += std::string("#{fontcolourhtml=header}") + faction->mName;

                if (expelled.find(factionId) != expelled.end())
                    text += "\n#{fontcolourhtml=normal}#{sExpelled}";
                else
                {
                    const auto rank = static_cast<size_t>(std::max(0, factionRank));
                    if (rank < faction->mRanks.size())
                        text += std::string("\n#{fontcolourhtml=normal}") + faction->mRanks[rank];
                    if (rank + 1 < faction->mRanks.size() && !faction->mRanks[rank + 1].empty())
                    {
                        // player doesn't have max rank yet
                        text += std::string("\n\n#{fontcolourhtml=header}#{sNextRank} ") + faction->mRanks[rank + 1];

                        const ESM::RankData& rankData = faction->mData.mRankData[rank + 1];
                        const ESM::Attribute* attr1 = store.get<ESM::Attribute>().find(
                            ESM::Attribute::indexToRefId(faction->mData.mAttribute[0]));
                        const ESM::Attribute* attr2 = store.get<ESM::Attribute>().find(
                            ESM::Attribute::indexToRefId(faction->mData.mAttribute[1]));

                        text += "\n#{fontcolourhtml=normal}" + MyGUI::TextIterator::toTagsString(attr1->mName) + ": "
                            + MyGUI::utility::toString(rankData.mAttribute1) + ", "
                            + MyGUI::TextIterator::toTagsString(attr2->mName) + ": "
                            + MyGUI::utility::toString(rankData.mAttribute2);

                        text += "\n\n#{fontcolourhtml=header}#{sFavoriteSkills}";
                        text += "\n#{fontcolourhtml=normal}";
                        bool firstSkill = true;
                        for (int id : faction->mData.mSkills)
                        {
                            const ESM::Skill* skill = store.get<ESM::Skill>().search(ESM::Skill::indexToRefId(id));
                            if (skill)
                            {
                                if (!firstSkill)
                                    text += ", ";

                                firstSkill = false;
                                text += MyGUI::TextIterator::toTagsString(skill->mName);
                            }
                        }

                        text += "\n";

                        if (rankData.mPrimarySkill > 0)
                            text += "\n#{sNeedOneSkill} " + MyGUI::utility::toString(rankData.mPrimarySkill);
                        if (rankData.mFavouredSkill > 0)
                            text += " #{sand} #{sNeedTwoSkills} " + MyGUI::utility::toString(rankData.mFavouredSkill);
                    }
                }

                w->setUserString("ToolTipType", "Layout");
                w->setUserString("ToolTipLayout", "FactionToolTip");
                w->setUserString("Caption_FactionText", text);
            }
        }

        if (!mBirthSignId.empty())
        {
            // Add a line separator if there are items above
            if (!mSkillWidgets.empty())
                addSeparator(coord1, coord2);

            addGroup(MWBase::Environment::get().getWindowManager()->getGameSettingString("sBirthSign", "Sign"), coord1,
                coord2);
            const ESM::BirthSign* sign = store.get<ESM::BirthSign>().find(mBirthSignId);
            MyGUI::Widget* w = addItem(sign->mName, coord1, coord2);

            ToolTips::createBirthsignToolTip(w, mBirthSignId);
        }

        // Add a line separator if there are items above
        if (!mSkillWidgets.empty())
            addSeparator(coord1, coord2);

        addValueItem(MWBase::Environment::get().getWindowManager()->getGameSettingString("sReputation", "Reputation"),
            MyGUI::utility::toString(static_cast<int>(mReputation)), "normal", coord1, coord2);

        for (int i = 0; i < 2; ++i)
        {
            mSkillWidgets[mSkillWidgets.size() - 1 - i]->setUserString("ToolTipType", "Layout");
            mSkillWidgets[mSkillWidgets.size() - 1 - i]->setUserString("ToolTipLayout", "TextToolTip");
            mSkillWidgets[mSkillWidgets.size() - 1 - i]->setUserString("Caption_Text", "#{sSkillsMenuReputationHelp}");
        }

        addValueItem(MWBase::Environment::get().getWindowManager()->getGameSettingString("sBounty", "Bounty"),
            MyGUI::utility::toString(static_cast<int>(mBounty)), "normal", coord1, coord2);

        for (int i = 0; i < 2; ++i)
        {
            mSkillWidgets[mSkillWidgets.size() - 1 - i]->setUserString("ToolTipType", "Layout");
            mSkillWidgets[mSkillWidgets.size() - 1 - i]->setUserString("ToolTipLayout", "TextToolTip");
            mSkillWidgets[mSkillWidgets.size() - 1 - i]->setUserString("Caption_Text", "#{sCrimeHelp}");
        }

        // Canvas size must be expressed with VScroll disabled, otherwise MyGUI would expand the scroll area when the
        // scrollbar is hidden
        mSkillView->setVisibleVScroll(false);
        mSkillView->setCanvasSize(mSkillView->getWidth(), std::max(mSkillView->getHeight(), coord1.top));
        mSkillView->setVisibleVScroll(true);
    }

    void StatsWindow::onPinToggled()
    {
        Settings::windows().mStatsPin.set(mPinned);

        MWBase::Environment::get().getWindowManager()->setHMSVisibility(!mPinned);
    }

    void StatsWindow::onTitleDoubleClicked()
    {
        if (Settings::gui().mControllerMenus)
            return;
        else if (MyGUI::InputManager::getInstance().isShiftPressed())
        {
            MWBase::Environment::get().getWindowManager()->toggleMaximized(this);
            MyGUI::Window* t = mMainWidget->castType<MyGUI::Window>();
            onWindowResize(t);
        }
        else if (!mPinned)
            MWBase::Environment::get().getWindowManager()->toggleVisible(GW_Stats);
    }

    bool StatsWindow::onControllerButtonEvent(const SDL_ControllerButtonEvent& arg)
    {
        if (arg.button == SDL_CONTROLLER_BUTTON_B)
            MWBase::Environment::get().getWindowManager()->exitCurrentGuiMode();

        return true;
    }

    void StatsWindow::setActiveControllerWindow(bool active)
    {
        MWBase::WindowManager* winMgr = MWBase::Environment::get().getWindowManager();
        if (winMgr->getMode() == MWGui::GM_Inventory)
        {
            // Fill the screen, or limit to a certain size on large screens. Size chosen to
            // show all stats.
            MyGUI::IntSize viewSize = MyGUI::RenderManager::getInstance().getViewSize();
            int width = std::min(viewSize.width, getIdealWidth());
            int height = std::min(winMgr->getControllerMenuHeight(), getIdealHeight());
            int x = (viewSize.width - width) / 2;
            int y = (viewSize.height - height) / 2;

            MyGUI::Window* window = mMainWidget->castType<MyGUI::Window>();
            window->setCoord(x, active ? y : viewSize.height + 1, width, height);

            if (active)
                onWindowResize(window);
        }

        WindowBase::setActiveControllerWindow(active);
    }
}
