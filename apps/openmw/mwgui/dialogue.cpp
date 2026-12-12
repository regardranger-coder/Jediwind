#include "dialogue.hpp"

#include <cstdlib>

#include <MyGUI_Button.h>
#include <MyGUI_Gui.h>
#include <MyGUI_ImageBox.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_ScrollView.h>
#include <MyGUI_TextBox.h>
#include <MyGUI_LanguageManager.h>
#include <MyGUI_ProgressBar.h>
#include <MyGUI_ScrollBar.h>
#include <MyGUI_UString.h>
#include <MyGUI_Window.h>

#include <components/debug/debuglog.hpp>
#include <components/esm3/loadcrea.hpp>
#include <components/settings/values.hpp>
#include <components/translation/translation.hpp>
#include <components/widgets/box.hpp>
#include <components/widgets/list.hpp>

#include "../mwbase/dialoguemanager.hpp"
#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/windowmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwdialogue/keywordsearch.hpp"

#include "../mwworld/class.hpp"
#include "../mwworld/containerstore.hpp"
#include "../mwworld/esmstore.hpp"
#include "../mwworld/player.hpp"

#include "../mwmechanics/actorutil.hpp"
#include "../mwmechanics/creaturestats.hpp"
#include "../mwmechanics/npcstats.hpp"

#include "bookpage.hpp"
#include "textcolours.hpp"

namespace MWGui
{
    void ResponseCallback::addResponse(std::string_view title, std::string_view text)
    {
        mWindow->addResponse(title, text, mNeedMargin);
    }

    void ResponseCallback::updateTopics() const
    {
        mWindow->updateTopics();
    }

    PersuasionDialog::PersuasionDialog(std::unique_ptr<ResponseCallback> callback)
        : WindowModal("openmw_persuasion_dialog.layout")
        , mCallback(std::move(callback))
        , mInitialGoldLabelWidth(0)
        , mInitialMainWidgetWidth(0)
    {
        getWidget(mCancelButton, "CancelButton");
        getWidget(mAdmireButton, "AdmireButton");
        getWidget(mIntimidateButton, "IntimidateButton");
        getWidget(mTauntButton, "TauntButton");
        getWidget(mBribe10Button, "Bribe10Button");
        getWidget(mBribe100Button, "Bribe100Button");
        getWidget(mBribe1000Button, "Bribe1000Button");
        getWidget(mGoldLabel, "GoldLabel");
        getWidget(mActionsBox, "ActionsBox");

        int totalHeight = 3;
        adjustAction(mAdmireButton, totalHeight);
        adjustAction(mIntimidateButton, totalHeight);
        adjustAction(mTauntButton, totalHeight);
        adjustAction(mBribe10Button, totalHeight);
        adjustAction(mBribe100Button, totalHeight);
        adjustAction(mBribe1000Button, totalHeight);
        totalHeight += 3;

        int diff = totalHeight - mActionsBox->getSize().height;
        if (diff > 0)
        {
            auto mainWidgetSize = mMainWidget->getSize();
            mMainWidget->setSize(mainWidgetSize.width, mainWidgetSize.height + diff);
        }

        mInitialGoldLabelWidth = mActionsBox->getSize().width - mCancelButton->getSize().width - 8;
        mInitialMainWidgetWidth = mMainWidget->getSize().width;

        mCancelButton->eventMouseButtonClick += MyGUI::newDelegate(this, &PersuasionDialog::onCancel);
        mAdmireButton->eventMouseButtonClick += MyGUI::newDelegate(this, &PersuasionDialog::onPersuade);
        mIntimidateButton->eventMouseButtonClick += MyGUI::newDelegate(this, &PersuasionDialog::onPersuade);
        mTauntButton->eventMouseButtonClick += MyGUI::newDelegate(this, &PersuasionDialog::onPersuade);
        mBribe10Button->eventMouseButtonClick += MyGUI::newDelegate(this, &PersuasionDialog::onPersuade);
        mBribe100Button->eventMouseButtonClick += MyGUI::newDelegate(this, &PersuasionDialog::onPersuade);
        mBribe1000Button->eventMouseButtonClick += MyGUI::newDelegate(this, &PersuasionDialog::onPersuade);

        mDisableGamepadCursor = Settings::gui().mControllerMenus;
        mControllerButtons.mA = "#{Interface:Select}";
        mControllerButtons.mB = "#{Interface:Cancel}";
    }

    void PersuasionDialog::adjustAction(MyGUI::Widget* action, int& totalHeight)
    {
        const int lineHeight = Settings::gui().mFontSize + 2;
        auto currentCoords = action->getCoord();
        action->setCoord(currentCoords.left, totalHeight, currentCoords.width, lineHeight);
        totalHeight += lineHeight;
    }

    void PersuasionDialog::onCancel(MyGUI::Widget* /*sender*/)
    {
        setVisible(false);
    }

    void PersuasionDialog::onPersuade(MyGUI::Widget* sender)
    {
        MWBase::MechanicsManager::PersuasionType type;
        if (sender == mAdmireButton)
            type = MWBase::MechanicsManager::PT_Admire;
        else if (sender == mIntimidateButton)
            type = MWBase::MechanicsManager::PT_Intimidate;
        else if (sender == mTauntButton)
            type = MWBase::MechanicsManager::PT_Taunt;
        else if (sender == mBribe10Button)
            type = MWBase::MechanicsManager::PT_Bribe10;
        else if (sender == mBribe100Button)
            type = MWBase::MechanicsManager::PT_Bribe100;
        else /*if (sender == mBribe1000Button)*/
            type = MWBase::MechanicsManager::PT_Bribe1000;

        MWBase::Environment::get().getDialogueManager()->persuade(type, mCallback.get());
        mCallback->updateTopics();

        setVisible(false);
    }

    void PersuasionDialog::onOpen()
    {
        center();

        MWWorld::Ptr player = MWMechanics::getPlayer();
        int playerGold = player.getClass().getContainerStore(player).count(MWWorld::ContainerStore::sGoldId);

        mBribe10Button->setEnabled(playerGold >= 10);
        mBribe100Button->setEnabled(playerGold >= 100);
        mBribe1000Button->setEnabled(playerGold >= 1000);

        mGoldLabel->setCaptionWithReplacing("#{sGold}: " + MyGUI::utility::toString(playerGold));

        int diff = mGoldLabel->getRequestedSize().width - mInitialGoldLabelWidth;
        if (diff > 0)
            mMainWidget->setSize(mInitialMainWidgetWidth + diff, mMainWidget->getSize().height);
        else
            mMainWidget->setSize(mInitialMainWidgetWidth, mMainWidget->getSize().height);

        if (Settings::gui().mControllerMenus)
        {
            mControllerFocus = 0;
            mButtons.clear();
            mButtons.push_back(mAdmireButton);
            mButtons.push_back(mIntimidateButton);
            mButtons.push_back(mTauntButton);
            if (mBribe10Button->getEnabled())
                mButtons.push_back(mBribe10Button);
            if (mBribe100Button->getEnabled())
                mButtons.push_back(mBribe100Button);
            if (mBribe1000Button->getEnabled())
                mButtons.push_back(mBribe1000Button);

            for (size_t i = 0; i < mButtons.size(); i++)
                mButtons[i]->setStateSelected(i == 0);
        }

        WindowModal::onOpen();
    }

    MyGUI::Widget* PersuasionDialog::getDefaultKeyFocus()
    {
        return mAdmireButton;
    }

    bool PersuasionDialog::onControllerButtonEvent(const SDL_ControllerButtonEvent& arg)
    {
        if (arg.button == SDL_CONTROLLER_BUTTON_A)
        {
            onPersuade(mButtons[mControllerFocus]);
            MWBase::Environment::get().getWindowManager()->playSound(ESM::RefId::stringRefId("Menu Click"));
        }
        else if (arg.button == SDL_CONTROLLER_BUTTON_B)
            onCancel(mCancelButton);
        else if (arg.button == SDL_CONTROLLER_BUTTON_DPAD_UP)
        {
            setControllerFocus(mButtons, mControllerFocus, false);
            mControllerFocus = wrap(mControllerFocus, mButtons.size(), -1);
            setControllerFocus(mButtons, mControllerFocus, true);
        }
        else if (arg.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN)
        {
            setControllerFocus(mButtons, mControllerFocus, false);
            mControllerFocus = wrap(mControllerFocus, mButtons.size(), 1);
            setControllerFocus(mButtons, mControllerFocus, true);
        }

        return true;
    }

    // --------------------------------------------------------------------------------------------------

    Response::Response(std::string_view text, std::string_view title, bool needMargin)
        : mTitle(title)
        , mNeedMargin(needMargin)
    {
        mText = text;
    }

    void Response::write(std::shared_ptr<BookTypesetter> typesetter, const MWDialogue::KeywordSearch& keywordSearch,
        std::unordered_map<std::string, std::unique_ptr<Link>>& topicLinks) const
    {
        using namespace MWDialogue;

        MWBase::WindowManager& windowManager = *MWBase::Environment::get().getWindowManager();
        const Translation::Storage& translationStorage = windowManager.getTranslationDataStorage();
        const TextColours& colors = windowManager.getTextColours();

        typesetter->sectionBreak(mNeedMargin ? 9 : 0);

        if (!mTitle.empty())
        {
            BookTypesetter::Style* title = typesetter->createStyle({}, colors.header, false);
            typesetter->write(title, mTitle);
            typesetter->sectionBreak();
        }

        struct Token
        {
            size_t mStart;
            size_t mEnd;
            Link* mTopic;
        };

        std::vector<KeywordSearch::Match> matches = keywordSearch.parseHyperText(mText, translationStorage);
        std::vector<Token> tokens;
        tokens.reserve(matches.size());
        std::string text;
        text.reserve(mText.size());

        // Generate the displayed text and a more convenient token list.
        // The matches we got provide positions in the original text and must be recalculated.
        KeywordSearch::Point pos = mText.begin();
        for (const KeywordSearch::Match& token : matches)
        {
            const std::string_view displayName(token.getDisplayName());
            text.append(pos, token.mBeg);
            text.append(displayName);
            pos = token.mEnd;

            auto value = topicLinks.find(token.mTopicId);
            if (value != topicLinks.end())
                tokens.emplace_back(text.size() - displayName.size(), text.size(), value->second.get());
        }
        text.append(pos, mText.end());

        typesetter->addContent(text);

        BookTypesetter::Style* textStyle = typesetter->createStyle({}, colors.normal, false);

        size_t i = 0;
        for (const Token& token : tokens)
        {
            if (i < token.mStart)
                typesetter->write(textStyle, i, token.mStart);

            auto id = reinterpret_cast<TypesetBook::InteractiveId>(token.mTopic);
            BookTypesetter::Style* linkStyle
                = typesetter->createHotStyle(textStyle, colors.link, colors.linkOver, colors.linkPressed, id);
            typesetter->write(linkStyle, token.mStart, token.mEnd);
            i = token.mEnd;
        }

        if (i < text.size())
            typesetter->write(textStyle, i, text.size());
    }

    Message::Message(std::string_view text)
    {
        mText = text;
    }

    void Message::write(std::shared_ptr<BookTypesetter> typesetter, const MWDialogue::KeywordSearch&,
        std::unordered_map<std::string, std::unique_ptr<Link>>&) const
    {
        const MyGUI::Colour& textColour = MWBase::Environment::get().getWindowManager()->getTextColours().notify;
        BookTypesetter::Style* title = typesetter->createStyle({}, textColour, false);
        typesetter->sectionBreak(9);
        typesetter->write(title, mText);
    }

    // --------------------------------------------------------------------------------------------------

    void Choice::activated()
    {
        MWBase::Environment::get().getWindowManager()->playSound(ESM::RefId::stringRefId("Menu Click"));
        eventChoiceActivated(mChoiceId);
    }

    void Topic::activated()
    {
        MWBase::Environment::get().getWindowManager()->playSound(ESM::RefId::stringRefId("Menu Click"));
        eventTopicActivated(mTopicId);
    }

    void Goodbye::activated()
    {
        MWBase::Environment::get().getWindowManager()->playSound(ESM::RefId::stringRefId("Menu Click"));
        eventActivated();
    }

    // --------------------------------------------------------------------------------------------------

    // Morrowind uses 3 px invisible borders for padding topics
    static constexpr int sVerticalPadding = 3;

    // Jediwind: the bars of the conversation screen
    static constexpr float sBarAlpha = 1.f;
    static constexpr int sFadeBands = 12;
    static constexpr int sFadeHeight = 30;

    DialogueWindow::DialogueWindow()
        : WindowBase("openmw_dialogue_window.layout")
        , mIsCompanion(false)
        , mGoodbye(false)
        , mPersuasionDialog(std::make_unique<ResponseCallback>(this))
        , mCallback(std::make_unique<ResponseCallback>(this))
        , mGreetingCallback(std::make_unique<ResponseCallback>(this, false))
    {
        mPersuasionDialog.setVisible(false);

        // History view
        getWidget(mHistory, "History");
        getWidget(mHistoryView, "HistoryView");

        // Topics list: not shown, but it keeps the services and topics in Morrowind's order
        getWidget(mTopicsList, "TopicsList");
        getWidget(mGoodbyeButton, "ByeButton");

        getWidget(mDispositionBar, "Disposition");
        getWidget(mDispositionText, "DispositionText");
        getWidget(mScrollBar, "VScroll");

        // Jediwind: the bars and the replies
        getWidget(mTopBar, "TopBar");
        getWidget(mBottomBar, "BottomBar");
        getWidget(mTopFade, "TopFade");
        getWidget(mBottomFade, "BottomFade");
        getWidget(mTopLine, "TopLine");
        getWidget(mBottomLine, "BottomLine");
        getWidget(mSpeakerName, "SpeakerName");
        getWidget(mRepliesView, "Replies");
        mTopBar->setAlpha(sBarAlpha);
        mBottomBar->setAlpha(sBarAlpha);
        const auto addBands = [](MyGUI::Widget* parent, std::vector<MyGUI::Widget*>& bands) {
            for (int i = 0; i < sFadeBands; ++i)
            {
                auto* band = parent->createWidget<MyGUI::ImageBox>(
                    "ImageBox", MyGUI::IntCoord(0, 0, 1, 1), MyGUI::Align::Default);
                band->setImageTexture("white");
                band->setColour(MyGUI::Colour::Black);
                band->setNeedMouseFocus(false);
                // Band 0 lies against the bar.
                const float k = 1.f - (i + 0.5f) / sFadeBands;
                band->setAlpha(sBarAlpha * k * k);
                bands.push_back(band);
            }
        };
        addBands(mTopFade, mTopFadeBands);
        addBands(mBottomFade, mBottomFadeBands);
        mRepliesView->setVisibleHScroll(false);
        mRepliesView->eventMouseWheel += MyGUI::newDelegate(this, &DialogueWindow::onReplyWheel);
        mMainWidget->eventKeyButtonPressed += MyGUI::newDelegate(this, &DialogueWindow::onKeyPressed);

        mScrollBar->eventScrollChangePosition += MyGUI::newDelegate(this, &DialogueWindow::onScrollbarMoved);
        mHistory->eventMouseWheel += MyGUI::newDelegate(this, &DialogueWindow::onMouseWheel);
        mHistoryView->eventMouseWheel += MyGUI::newDelegate(this, &DialogueWindow::onMouseWheel);

        BookPage::ClickCallback callback = [this](TypesetBook::InteractiveId link) { notifyLinkClicked(link); };
        mHistory->adviseLinkClicked(std::move(callback));

        mControllerScrollWidget = mHistoryView;
        mControllerButtons.mA = "#{Interface:Ask}";
        mControllerButtons.mB = "#{Interface:Goodbye}";
        mControllerButtons.mRStick = "#{Interface:ScrollUp}";

        layoutBars();
    }

    void DialogueWindow::onTradeComplete()
    {
        MyGUI::UString message = MyGUI::LanguageManager::getInstance().replaceTags("#{sBarterDialog5}");
        addResponse({}, message);
    }

    bool DialogueWindow::exit()
    {
        if ((MWBase::Environment::get().getDialogueManager()->isInChoice()))
        {
            return false;
        }
        else
        {
            resetReference();
            MWBase::Environment::get().getDialogueManager()->goodbyeSelected();
            mTopicsList->scrollToTop();
            return true;
        }
    }

    void DialogueWindow::onMouseWheel(MyGUI::Widget* /*sender*/, int rel)
    {
        if (!mScrollBar->getVisible() || mScrollBar->getScrollRange() == 0)
            return;
        const int step = static_cast<int>(0.3f * rel);
        const int newPos = static_cast<int>(mScrollBar->getScrollPosition()) - step;
        const int maxPos = static_cast<int>(mScrollBar->getScrollRange()) - 1;
        mScrollBar->setScrollPosition(static_cast<size_t>(std::clamp(newPos, 0, maxPos)));
        onScrollbarMoved(mScrollBar, mScrollBar->getScrollPosition());
    }

    void DialogueWindow::onByeClicked(MyGUI::Widget* /*sender*/)
    {
        if (exit())
        {
            MWBase::Environment::get().getWindowManager()->removeGuiMode(GM_Dialogue);
        }
    }

    void DialogueWindow::onSelectListItem(const std::string& topic, int /*id*/)
    {
        MWBase::DialogueManager* dialogueManager = MWBase::Environment::get().getDialogueManager();

        if (mGoodbye || dialogueManager->isInChoice())
            return;

        const MWWorld::Store<ESM::GameSetting>& gmst
            = MWBase::Environment::get().getESMStore()->get<ESM::GameSetting>();

        const std::string& sPersuasion = gmst.find("sPersuasion")->mValue.getString();
        const std::string& sCompanionShare = gmst.find("sCompanionShare")->mValue.getString();
        const std::string& sBarter = gmst.find("sBarter")->mValue.getString();
        const std::string& sSpells = gmst.find("sSpells")->mValue.getString();
        const std::string& sTravel = gmst.find("sTravel")->mValue.getString();
        const std::string& sSpellMakingMenuTitle = gmst.find("sSpellMakingMenuTitle")->mValue.getString();
        const std::string& sEnchanting = gmst.find("sEnchanting")->mValue.getString();
        const std::string& sServiceTrainingTitle = gmst.find("sServiceTrainingTitle")->mValue.getString();
        const std::string& sRepair = gmst.find("sRepair")->mValue.getString();

        if (topic != sPersuasion && topic != sCompanionShare && topic != sBarter && topic != sSpells && topic != sTravel
            && topic != sSpellMakingMenuTitle && topic != sEnchanting && topic != sServiceTrainingTitle
            && topic != sRepair)
        {
            onTopicActivated(topic);
            if (mGoodbyeButton->getEnabled())
                MWBase::Environment::get().getWindowManager()->setKeyFocusWidget(mMainWidget);
        }
        else if (topic == sPersuasion)
            mPersuasionDialog.setVisible(true);
        else if (topic == sCompanionShare)
            MWBase::Environment::get().getWindowManager()->pushGuiMode(GM_Companion, mPtr);
        else if (!dialogueManager->checkServiceRefused(mCallback.get()))
        {
            if (topic == sBarter
                && !dialogueManager->checkServiceRefused(mCallback.get(), MWBase::DialogueManager::Barter))
                MWBase::Environment::get().getWindowManager()->pushGuiMode(GM_Barter, mPtr);
            else if (topic == sSpells
                && !dialogueManager->checkServiceRefused(mCallback.get(), MWBase::DialogueManager::Spells))
                MWBase::Environment::get().getWindowManager()->pushGuiMode(GM_SpellBuying, mPtr);
            else if (topic == sTravel
                && !dialogueManager->checkServiceRefused(mCallback.get(), MWBase::DialogueManager::Travel))
                MWBase::Environment::get().getWindowManager()->pushGuiMode(GM_Travel, mPtr);
            else if (topic == sSpellMakingMenuTitle
                && !dialogueManager->checkServiceRefused(mCallback.get(), MWBase::DialogueManager::Spellmaking))
                MWBase::Environment::get().getWindowManager()->pushGuiMode(GM_SpellCreation, mPtr);
            else if (topic == sEnchanting
                && !dialogueManager->checkServiceRefused(mCallback.get(), MWBase::DialogueManager::Enchanting))
                MWBase::Environment::get().getWindowManager()->pushGuiMode(GM_Enchanting, mPtr);
            else if (topic == sServiceTrainingTitle
                && !dialogueManager->checkServiceRefused(mCallback.get(), MWBase::DialogueManager::Training))
                MWBase::Environment::get().getWindowManager()->pushGuiMode(GM_Training, mPtr);
            else if (topic == sRepair
                && !dialogueManager->checkServiceRefused(mCallback.get(), MWBase::DialogueManager::Repair))
                MWBase::Environment::get().getWindowManager()->pushGuiMode(GM_MerchantRepair, mPtr);
        }
        else
            updateTopics();
    }

    void DialogueWindow::setPtr(const MWWorld::Ptr& actor)
    {
        if (actor.isEmpty() || !actor.getClass().isActor())
        {
            Log(Debug::Warning) << "Warning: can not talk with non-actor object.";
            return;
        }

        bool sameActor = (mPtr == actor);
        if (!sameActor)
        {
            // The history is not reset here
            mKeywords.clear();
            mTopicsList->clear();
            for (auto& link : mLinks)
                mDeleteLater.push_back(
                    std::move(link)); // Links are not deleted right away to prevent issues with event handlers
            mLinks.clear();
        }

        mPtr = actor;
        mGoodbye = false;
        mTopicsList->setEnabled(true);

        if (!MWBase::Environment::get().getDialogueManager()->startDialogue(actor, mGreetingCallback.get()))
        {
            // No greetings found. The dialogue window should not be shown.
            // If this is a companion, we must show the companion window directly (used by BM_bear_be_unique).
            MWBase::Environment::get().getWindowManager()->removeGuiMode(MWGui::GM_Dialogue);
            mPtr = MWWorld::Ptr();
            if (isCompanion(actor))
                MWBase::Environment::get().getWindowManager()->pushGuiMode(MWGui::GM_Companion, actor);
            return;
        }

        MWBase::Environment::get().getWindowManager()->setKeyFocusWidget(mMainWidget);

        mSpeakerName->setCaption(MyGUI::UString(mPtr.getClass().getName(mPtr)));
        mLastPlayerHealth = -1.f;
        mLastActorHealth = -1.f;
        mPendingReply.reset();
        // Test harness: JEDIWIND_DEBUG_UI containing "dialogue=N" picks reply N a second after the talk opens.
        mDebugPick = 0;
        mDebugPickIn = 1.f;
        if (const char* debugUi = std::getenv("JEDIWIND_DEBUG_UI"))
        {
            const std::string_view value(debugUi);
            const size_t at = value.find("dialogue=");
            if (at != std::string_view::npos)
                mDebugPick = std::atoi(debugUi + at + 9);
        }

        updateTopics();
        updateTopicsPane(); // force update for new services

        if (Settings::gui().mControllerMenus && !sameActor)
        {
            setControllerFocus(mControllerFocus, false);
            // Reset focus to very top. Maybe change this to mTopicsList->getItemCount() - mKeywords.size()?
            mControllerFocus = 0;
            setControllerFocus(mControllerFocus, true);
        }

        updateDisposition();
        restock();
    }

    void DialogueWindow::restock()
    {
        MWMechanics::CreatureStats& sellerStats = mPtr.getClass().getCreatureStats(mPtr);
        float delay = MWBase::Environment::get()
                          .getESMStore()
                          ->get<ESM::GameSetting>()
                          .find("fBarterGoldResetDelay")
                          ->mValue.getFloat();

        // Gold is restocked every 24h
        if (MWBase::Environment::get().getWorld()->getTimeStamp() >= sellerStats.getLastRestockTime() + delay)
        {
            sellerStats.setGoldPool(mPtr.getClass().getBaseGold(mPtr));

            sellerStats.setLastRestockTime(MWBase::Environment::get().getWorld()->getTimeStamp());
        }
    }

    void DialogueWindow::deleteLater()
    {
        mDeleteLater.clear();
    }

    void DialogueWindow::onClose()
    {
        if (MWBase::Environment::get().getWindowManager()->containsMode(GM_Dialogue))
            return;
        // Reset history
        mHistoryContents.clear();
    }

    bool DialogueWindow::setKeywords(const std::list<std::string>& keyWords)
    {
        if (mKeywords == keyWords && isCompanion() == mIsCompanion)
            return false;
        mIsCompanion = isCompanion();
        mKeywords = keyWords;
        updateTopicsPane();
        return true;
    }

    void DialogueWindow::redrawTopicsList()
    {
        mTopicsList->adjustSize();

        // The topics list has been regenerated so topic formatting needs to be updated
        updateTopicFormat();
    }

    void DialogueWindow::updateTopicsPane()
    {
        mTopicsList->clear();
        for (auto& linkPair : mTopicLinks)
            mDeleteLater.push_back(std::move(linkPair.second));
        mTopicLinks.clear();
        mKeywordSearch.clear();

        int services = mPtr.getClass().getServices(mPtr);

        bool travel = (mPtr.getType() == ESM::NPC::sRecordId && !mPtr.get<ESM::NPC>()->mBase->getTransport().empty())
            || (mPtr.getType() == ESM::Creature::sRecordId
                && !mPtr.get<ESM::Creature>()->mBase->getTransport().empty());

        const MWWorld::Store<ESM::GameSetting>& gmst
            = MWBase::Environment::get().getESMStore()->get<ESM::GameSetting>();

        if (mPtr.getType() == ESM::NPC::sRecordId)
            mTopicsList->addItem(gmst.find("sPersuasion")->mValue.getString());

        if (services & ESM::NPC::AllItems)
            mTopicsList->addItem(gmst.find("sBarter")->mValue.getString());

        if (services & ESM::NPC::Spells)
            mTopicsList->addItem(gmst.find("sSpells")->mValue.getString());

        if (travel)
            mTopicsList->addItem(gmst.find("sTravel")->mValue.getString());

        if (services & ESM::NPC::Spellmaking)
            mTopicsList->addItem(gmst.find("sSpellmakingMenuTitle")->mValue.getString());

        if (services & ESM::NPC::Enchanting)
            mTopicsList->addItem(gmst.find("sEnchanting")->mValue.getString());

        if (services & ESM::NPC::Training)
            mTopicsList->addItem(gmst.find("sServiceTrainingTitle")->mValue.getString());

        if (services & ESM::NPC::Repair)
            mTopicsList->addItem(gmst.find("sRepair")->mValue.getString());

        if (isCompanion())
            mTopicsList->addItem(gmst.find("sCompanionShare")->mValue.getString());

        if (mTopicsList->getItemCount() > 0)
            mTopicsList->addSeparator();

        MWBase::WindowManager& windowManager = *MWBase::Environment::get().getWindowManager();
        const Translation::Storage& translationStorage = windowManager.getTranslationDataStorage();

        for (const auto& keyword : mKeywords)
        {
            std::string topicId = Misc::StringUtils::lowerCase(keyword);
            mTopicsList->addItem(keyword, sVerticalPadding);

            auto t = std::make_unique<Topic>(keyword);
            mKeywordSearch.seed(translationStorage.topicKeyword(keyword), topicId);
            t->eventTopicActivated += MyGUI::newDelegate(this, &DialogueWindow::onTopicActivated);
            mTopicLinks[topicId] = std::move(t);
        }

        redrawTopicsList();
        updateHistory();
    }

    void DialogueWindow::notifyLinkClicked(TypesetBook::InteractiveId link)
    {
        reinterpret_cast<Link*>(link)->activated();
    }

    void DialogueWindow::onTopicActivated(const std::string& topicId)
    {
        if (mGoodbye)
            return;

        MWBase::Environment::get().getDialogueManager()->keywordSelected(topicId, mCallback.get());
        updateTopics();
    }

    void DialogueWindow::onChoiceActivated(int id)
    {
        if (mGoodbye)
        {
            onGoodbyeActivated();
            return;
        }
        MWBase::Environment::get().getDialogueManager()->questionAnswered(id, mCallback.get());
        updateTopics();
    }

    void DialogueWindow::onGoodbyeActivated()
    {
        MWBase::Environment::get().getDialogueManager()->goodbyeSelected();
        MWBase::Environment::get().getWindowManager()->removeGuiMode(MWGui::GM_Dialogue);
        resetReference();
    }

    void DialogueWindow::onScrollbarMoved(MyGUI::ScrollBar* sender, size_t pos)
    {
        mHistory->setPosition(0, static_cast<int>(pos) * -1);
    }

    void DialogueWindow::addResponse(std::string_view title, std::string_view text, bool needMargin)
    {
        mHistoryContents.push_back(std::make_unique<Response>(text, title, needMargin));
        updateHistory();
    }

    void DialogueWindow::addMessageBox(std::string_view text)
    {
        mHistoryContents.push_back(std::make_unique<Message>(text));
        updateHistory();
    }

    void DialogueWindow::onReferenceUnavailable()
    {
        MWBase::Environment::get().getWindowManager()->removeGuiMode(GM_Dialogue);
    }

    void DialogueWindow::updateTopicFormat()
    {
        if (!Settings::gui().mColorTopicEnable)
            return;

        for (const std::string& keyword : mKeywords)
        {
            int flag = MWBase::Environment::get().getDialogueManager()->getTopicFlag(ESM::RefId::stringRefId(keyword));
            MyGUI::Button* button = mTopicsList->getItemWidget(keyword);
            const auto oldCaption = button->getCaption();
            const MyGUI::IntSize oldSize = button->getSize();

            bool changed = false;
            if (flag & MWBase::DialogueManager::TopicType::Specific)
            {
                button->changeWidgetSkin("MW_ListLine_Specific");
                changed = true;
            }
            else if (flag & MWBase::DialogueManager::TopicType::Exhausted)
            {
                button->changeWidgetSkin("MW_ListLine_Exhausted");
                changed = true;
            }

            if (changed)
            {
                button->setCaption(oldCaption);
                button->setTextAlign(MyGUI::Align::Left);
                MyGUI::ISubWidgetText* text = button->getSubWidgetText();
                if (text != nullptr)
                    text->setWordWrap(true);
                button->setSize(oldSize);
            }
        }
    }

    void DialogueWindow::updateTopics()
    {
        // Topic formatting needs to be updated regardless of whether the topic list has changed
        if (!setKeywords(MWBase::Environment::get().getDialogueManager()->getAvailableTopics()))
            updateTopicFormat();
    }

    bool DialogueWindow::isCompanion()
    {
        return isCompanion(mPtr);
    }

    bool DialogueWindow::isCompanion(const MWWorld::Ptr& actor)
    {
        if (actor.isEmpty())
            return false;

        return !actor.getClass().getScript(actor).empty()
            && actor.getRefData().getLocals().getIntVar(actor.getClass().getScript(actor), "companion");
    }


    // --------------------------------------------------------------------------------------------------
    // Jediwind: the conversation screen

    void DialogueWindow::onOpen()
    {
        layoutBars();
        MWBase::Environment::get().getWindowManager()->setKeyFocusWidget(mMainWidget);
    }

    void DialogueWindow::onResChange(int /*width*/, int /*height*/)
    {
        layoutBars();
    }

    void DialogueWindow::layoutBars()
    {
        const MyGUI::IntSize view = MyGUI::RenderManager::getInstance().getViewSize();
        mMainWidget->setCoord(0, 0, view.width, view.height);

        const int topHeight = std::clamp(view.height * 24 / 100, 120, 300);
        const int bottomHeight = std::clamp(view.height * 27 / 100, 130, 330);
        const int bottomTop = view.height - bottomHeight;
        // The text keeps to a column in the middle of the screen.
        const int column = std::clamp(view.width * 72 / 100, std::min(view.width - 24, 360), 1500);
        const int left = (view.width - column) / 2;

        mTopBar->setCoord(0, 0, view.width, topHeight);
        mBottomBar->setCoord(0, bottomTop, view.width, bottomHeight);
        mTopFade->setCoord(0, topHeight, view.width, sFadeHeight);
        mBottomFade->setCoord(0, bottomTop - sFadeHeight, view.width, sFadeHeight);
        for (int i = 0; i < sFadeBands; ++i)
        {
            const int y0 = sFadeHeight * i / sFadeBands;
            const int y1 = sFadeHeight * (i + 1) / sFadeBands;
            mTopFadeBands[i]->setCoord(0, y0, view.width, y1 - y0);
            mBottomFadeBands[i]->setCoord(0, sFadeHeight - y1, view.width, y1 - y0);
        }
        mTopLine->setCoord(0, topHeight - 1, view.width, 1);
        mBottomLine->setCoord(0, bottomTop, view.width, 1);

        constexpr int margin = 10;
        constexpr int nameHeight = 22;
        constexpr int scrollWidth = 14;
        mSpeakerName->setCoord(left, margin - 2, std::max(column - 180, 60), nameHeight);
        mDispositionBar->setCoord(left + column - 166, margin + 1, 166, 16);
        const int historyTop = margin + nameHeight + 4;
        const int historyHeight = std::max(topHeight - historyTop - margin, 20);
        mHistoryView->setCoord(left, historyTop, column - scrollWidth - 4, historyHeight);
        mScrollBar->setCoord(left + column - scrollWidth, historyTop, scrollWidth, historyHeight);
        mRepliesView->setCoord(left, bottomTop + margin, column, std::max(bottomHeight - 2 * margin, 20));

        if (mLaidOutFor != view)
        {
            mLaidOutFor = view;
            mHistory->setCoord(0, 0, mHistoryView->getWidth(), historyHeight);
            if (!mPtr.isEmpty())
                updateHistory();
        }
    }

    void DialogueWindow::updateHistory(bool scrollbar)
    {
        mScrollBar->setVisible(scrollbar);

        const TextColours& textColours = MWBase::Environment::get().getWindowManager()->getTextColours();
        MyGUI::Colour accent = textColours.header;
        mTopLine->setColour(accent);
        mBottomLine->setColour(accent);
        mTopLine->setAlpha(0.55f);
        mBottomLine->setAlpha(0.55f);

        const int width = mHistoryView->getWidth();
        // Where the last thing said begins: the view opens there, not at the end of a long answer.
        size_t lastBegins = 0;
        if (mHistoryContents.size() > 1)
        {
            std::shared_ptr<BookTypesetter> before = BookTypesetter::create(width, std::numeric_limits<int>::max());
            for (size_t i = 0; i + 1 < mHistoryContents.size(); ++i)
                mHistoryContents[i]->write(before, mKeywordSearch, mTopicLinks);
            lastBegins = before->complete()->getSize().second;
        }

        std::shared_ptr<BookTypesetter> typesetter = BookTypesetter::create(width, std::numeric_limits<int>::max());
        for (const auto& text : mHistoryContents)
            text->write(typesetter, mKeywordSearch, mTopicLinks);

        // The choices and the goodbye are replies in the bottom bar (rebuildReplies).
        mChoices = MWBase::Environment::get().getDialogueManager()->getChoices();
        mGoodbye = MWBase::Environment::get().getDialogueManager()->isGoodbye();

        std::shared_ptr<TypesetBook> book = typesetter->complete();
        mHistory->showPage(book, 0);
        const size_t viewHeight = mHistoryView->getHeight();
        const size_t bookHeight = book->getSize().second;
        if (bookHeight > viewHeight)
        {
            mScrollBar->setVisible(true);
            mHistory->setSize(MyGUI::IntSize(width, static_cast<int>(bookHeight)));
            // Scroll range should be >= 2 to enable scrolling and prevent a crash
            const size_t range = std::max(bookHeight - viewHeight, size_t(2));
            const size_t position = std::min(lastBegins, range - 1);
            mScrollBar->setScrollRange(range);
            mScrollBar->setScrollPosition(position);
            mScrollBar->setTrackSize(
                static_cast<int>(viewHeight / static_cast<float>(bookHeight) * mScrollBar->getLineSize()));
            onScrollbarMoved(mScrollBar, position);
        }
        else
        {
            mScrollBar->setVisible(false);
            mHistory->setSize(MyGUI::IntSize(width, static_cast<int>(viewHeight)));
            onScrollbarMoved(mScrollBar, 0);
        }

        const bool goodbyeEnabled = !MWBase::Environment::get().getDialogueManager()->isInChoice() || mGoodbye;
        mGoodbyeButton->setEnabled(goodbyeEnabled);
        const bool topicsEnabled = !MWBase::Environment::get().getDialogueManager()->isInChoice() && !mGoodbye;
        mTopicsList->setEnabled(topicsEnabled);

        rebuildReplies();
    }

    void DialogueWindow::rebuildReplies()
    {
        for (Reply& reply : mReplies)
            MyGUI::Gui::getInstance().destroyWidget(reply.mButton);
        mReplies.clear();
        if (mPtr.isEmpty())
            return;

        MWBase::DialogueManager* dialogueManager = MWBase::Environment::get().getDialogueManager();
        const std::string& goodbye
            = MWBase::Environment::get().getESMStore()->get<ESM::GameSetting>().find("sGoodbye")->mValue.getString();
        std::vector<std::string_view> skins;
        const auto add = [&](Reply::Kind kind, const std::string& name, int choice, std::string_view skin) {
            Reply reply;
            reply.mKind = kind;
            reply.mName = name;
            reply.mChoice = choice;
            mReplies.push_back(std::move(reply));
            skins.push_back(skin);
        };
        if (mGoodbye)
            add(Reply::Bye, goodbye, 0, "MW_ListLine");
        else if (!mChoices.empty())
        {
            for (const std::pair<std::string, int>& choice : mChoices)
                add(Reply::Choice, choice.first, choice.second, "MW_ListLine");
        }
        else
        {
            const bool colour = Settings::gui().mColorTopicEnable;
            bool topics = false; // the services come first, then a separator, then the topics
            for (size_t i = 0; i < mTopicsList->getItemCount(); ++i)
            {
                const std::string& name = mTopicsList->getItemNameAt(i);
                if (name.empty())
                {
                    topics = true;
                    continue;
                }
                std::string_view skin = "MW_ListLine";
                if (topics && colour)
                {
                    const int flag = dialogueManager->getTopicFlag(ESM::RefId::stringRefId(name));
                    if (flag & MWBase::DialogueManager::TopicType::Specific)
                        skin = "MW_ListLine_Specific";
                    else if (flag & MWBase::DialogueManager::TopicType::Exhausted)
                        skin = "MW_ListLine_Exhausted";
                }
                add(Reply::Item, name, 0, skin);
            }
            add(Reply::Bye, goodbye, 0, "MW_ListLine");
        }

        // Numbered, in columns: down the first column, then the next. More than fit scroll.
        const int lineHeight = Settings::gui().mFontSize + 6;
        const int available = std::max(mRepliesView->getWidth() - 20, 100);
        const int visibleRows = std::max(mRepliesView->getHeight() / lineHeight, 1);
        int widest = 0;
        for (size_t i = 0; i < mReplies.size(); ++i)
        {
            Reply& reply = mReplies[i];
            reply.mButton = mRepliesView->createWidget<MyGUI::Button>(
                skins[i], MyGUI::IntCoord(0, 0, available, lineHeight), MyGUI::Align::Left | MyGUI::Align::Top);
            reply.mButton->setCaption(MyGUI::UString(MyGUI::utility::toString(i + 1) + ". " + reply.mName));
            reply.mButton->setTextAlign(MyGUI::Align::Left | MyGUI::Align::VCenter);
            reply.mButton->setNeedKeyFocus(false);
            reply.mButton->eventMouseButtonClick += MyGUI::newDelegate(this, &DialogueWindow::onReplyClicked);
            reply.mButton->eventMouseWheel += MyGUI::newDelegate(this, &DialogueWindow::onReplyWheel);
            widest = std::max(widest, reply.mButton->getTextSize().width);
        }
        const int count = static_cast<int>(mReplies.size());
        const int columnWidth = std::min(widest + 28, available);
        const int columns = std::max(available / columnWidth, 1);
        const int rows = count <= visibleRows * columns ? std::min(visibleRows, count) : (count + columns - 1) / columns;
        for (int i = 0; i < count; ++i)
            mReplies[i].mButton->setCoord((i / rows) * columnWidth, (i % rows) * lineHeight, columnWidth - 8, lineHeight);
        mRepliesView->setVisibleVScroll(rows > visibleRows);
        mRepliesView->setCanvasSize(available, std::max(rows * lineHeight, 1));
        mRepliesView->setViewOffset(MyGUI::IntPoint(0, 0));

        if (Settings::gui().mControllerMenus)
        {
            mControllerFocus = std::min(mControllerFocus, mReplies.size() - 1);
            setControllerFocus(mControllerFocus, true);
        }
    }

    void DialogueWindow::onReplyClicked(MyGUI::Widget* sender)
    {
        for (const Reply& reply : mReplies)
        {
            if (reply.mButton == sender)
            {
                MWBase::Environment::get().getWindowManager()->playSound(ESM::RefId::stringRefId("Menu Click"));
                mPendingReply = reply;
                return;
            }
        }
    }

    void DialogueWindow::onReplyWheel(MyGUI::Widget* /*sender*/, int rel)
    {
        const int range = mRepliesView->getCanvasSize().height - mRepliesView->getViewCoord().height;
        if (range <= 0)
            return;
        const int offset = std::clamp(mRepliesView->getViewOffset().top + static_cast<int>(rel * 0.3f), -range, 0);
        mRepliesView->setViewOffset(MyGUI::IntPoint(0, offset));
    }

    void DialogueWindow::onKeyPressed(MyGUI::Widget* /*sender*/, MyGUI::KeyCode key, MyGUI::Char /*character*/)
    {
        // 1 to 9 pick a reply, as their numbers say.
        const int index = static_cast<int>(key.getValue()) - static_cast<int>(MyGUI::KeyCode::One);
        if (index < 0 || index > 8 || index >= static_cast<int>(mReplies.size()))
            return;
        MWBase::Environment::get().getWindowManager()->playSound(ESM::RefId::stringRefId("Menu Click"));
        mPendingReply = mReplies[index];
    }

    void DialogueWindow::activateReply(const Reply& reply)
    {
        switch (reply.mKind)
        {
            case Reply::Choice:
                onChoiceActivated(reply.mChoice);
                break;
            case Reply::Item:
                onSelectListItem(reply.mName, 0);
                break;
            case Reply::Bye:
                if (mGoodbye)
                    onGoodbyeActivated();
                else
                    onByeClicked(nullptr);
                break;
        }
    }

    void DialogueWindow::updateDisposition()
    {
        bool dispositionVisible = false;
        if (!mPtr.isEmpty() && mPtr.getClass().isNpc())
        {
            // If actor was a witness to a crime which was payed off,
            // restore original disposition immediately.
            MWMechanics::NpcStats& npcStats = mPtr.getClass().getNpcStats(mPtr);
            if (npcStats.getCrimeId() != -1 && npcStats.getCrimeDispositionModifier() != 0)
            {
                if (npcStats.getCrimeId() <= MWBase::Environment::get().getWorld()->getPlayer().getCrimeId())
                    npcStats.setCrimeDispositionModifier(0);
            }

            dispositionVisible = true;
            const int disposition = MWBase::Environment::get().getMechanicsManager()->getDerivedDisposition(mPtr);
            mDispositionBar->setProgressRange(100);
            mDispositionBar->setProgressPosition(disposition);
            mDispositionText->setCaption(MyGUI::utility::toString(disposition) + std::string("/100"));
        }
        mDispositionBar->setVisible(dispositionVisible);
    }

    bool DialogueWindow::hurtSinceLastFrame()
    {
        // The world goes on while they talk: a blow that hurts either of them is noticed here.
        // (More than a point at once, so slow drains do not count.)
        const MWWorld::Ptr player = MWMechanics::getPlayer();
        const float playerHealth = player.getClass().getCreatureStats(player).getHealth().getCurrent();
        const float actorHealth = mPtr.getClass().getCreatureStats(mPtr).getHealth().getCurrent();
        const bool hurt = mLastPlayerHealth >= 0.f
            && (playerHealth < mLastPlayerHealth - 1.f || actorHealth < mLastActorHealth - 1.f);
        mLastPlayerHealth = playerHealth;
        mLastActorHealth = actorHealth;
        return hurt;
    }

    void DialogueWindow::onFrame(float dt)
    {
        checkReferenceAvailable();
        if (mPtr.isEmpty())
            return;

        MWBase::WindowManager* windowManager = MWBase::Environment::get().getWindowManager();
        if (mDebugPick > 0 && (mDebugPickIn -= dt) <= 0.f)
        {
            if (mDebugPick <= static_cast<int>(mReplies.size()))
                mPendingReply = mReplies[mDebugPick - 1];
            mDebugPick = 0;
        }
        if (mPendingReply)
        {
            const Reply reply = *mPendingReply;
            mPendingReply.reset();
            if (windowManager->getMode() == GM_Dialogue)
                activateReply(reply);
            if (mPtr.isEmpty())
                return;
        }

        // A blow ends the talk (not in the middle of a choice, which must be answered).
        if (hurtSinceLastFrame() && windowManager->getMode() == GM_Dialogue
            && !MWBase::Environment::get().getDialogueManager()->isInChoice())
        {
            if (exit())
                windowManager->removeGuiMode(GM_Dialogue);
            return;
        }

        updateDisposition();
        deleteLater();

        if (mChoices != MWBase::Environment::get().getDialogueManager()->getChoices()
            || mGoodbye != MWBase::Environment::get().getDialogueManager()->isGoodbye())
            updateHistory();
    }

    void DialogueWindow::setControllerFocus(size_t index, bool focused)
    {
        if (index >= mReplies.size())
            return;
        mReplies[index].mButton->setStateSelected(focused);
        if (!focused)
            return;
        // Scroll the replies to keep the one in focus in view.
        const MyGUI::IntCoord coord = mReplies[index].mButton->getCoord();
        const int viewHeight = mRepliesView->getViewCoord().height;
        int offset = mRepliesView->getViewOffset().top;
        if (coord.top + offset < 0)
            offset = -coord.top;
        else if (coord.bottom() + offset > viewHeight)
            offset = viewHeight - coord.bottom();
        mRepliesView->setViewOffset(MyGUI::IntPoint(0, offset));
    }

    bool DialogueWindow::onControllerButtonEvent(const SDL_ControllerButtonEvent& arg)
    {
        const size_t count = mReplies.size();
        if (arg.button == SDL_CONTROLLER_BUTTON_A)
        {
            if (mControllerFocus < count)
            {
                mPendingReply = mReplies[mControllerFocus];
                MWBase::Environment::get().getWindowManager()->playSound(ESM::RefId::stringRefId("Menu Click"));
            }
        }
        else if (arg.button == SDL_CONTROLLER_BUTTON_B && mChoices.empty())
        {
            onGoodbyeActivated();
        }
        else if (count > 0
            && (arg.button == SDL_CONTROLLER_BUTTON_DPAD_UP || arg.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN
                || arg.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER
                || arg.button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER))
        {
            setControllerFocus(mControllerFocus, false);
            if (arg.button == SDL_CONTROLLER_BUTTON_DPAD_UP)
                mControllerFocus = mControllerFocus == 0 ? count - 1 : mControllerFocus - 1;
            else if (arg.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN)
                mControllerFocus = mControllerFocus + 1 >= count ? 0 : mControllerFocus + 1;
            else if (arg.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER)
                mControllerFocus = mControllerFocus > 5 ? mControllerFocus - 5 : 0;
            else
                mControllerFocus = std::min(mControllerFocus + 5, count - 1);
            setControllerFocus(mControllerFocus, true);
        }

        return true;
    }
}
