// Which items a Morrowind script looks for: components/jediwind/combat/questitems.hpp.
// The lines are of the kind found in Morrowind, Tribunal and Bloodmoon.

#include <components/jediwind/combat/questitems.hpp>

#include <gtest/gtest.h>

namespace
{
    using Jediwind::Combat::scriptLineUsesItem;
    using Jediwind::Combat::scriptUsesItem;

    TEST(JediwindQuestItems, countingRemovingAndTestingAnItemUseIt)
    {
        EXPECT_TRUE(scriptLineUsesItem("if ( Player->GetItemCount \"BM_Arrow_riekling_uni\" > 0 )", "bm_arrow_riekling_uni"));
        EXPECT_TRUE(scriptLineUsesItem("\tif (  player->HasItemEquipped \"steel longbow_carnius\" == 1 )", "steel longbow_carnius"));
        EXPECT_TRUE(scriptLineUsesItem("player->removeitem \"longbow_shadows_unique\" 1", "longbow_shadows_unique"));
        EXPECT_TRUE(scriptLineUsesItem("Player->RemoveItem ebony_bow_auriel 1", "ebony_bow_auriel"));
        EXPECT_TRUE(scriptLineUsesItem("removeitem \"daedric long bow\" 10", "daedric long bow"));
        EXPECT_TRUE(scriptLineUsesItem("\"steel longbow_carnius\"->Disable", "steel longbow_carnius"));
        EXPECT_TRUE(scriptLineUsesItem("if player->(GetItemCount \"ebony_bow_auriel\") == 1", "ebony_bow_auriel"));
    }

    TEST(JediwindQuestItems, handingOutACopyDoesNot)
    {
        EXPECT_FALSE(scriptLineUsesItem("\"Baslod\"->additem \"bonemold long bow\" 1", "bonemold long bow"));
        EXPECT_FALSE(scriptLineUsesItem("player->additem \"steel crossbow\" 1", "steel crossbow"));
        EXPECT_FALSE(scriptLineUsesItem("AddItem ebony_bow_auriel 1", "ebony_bow_auriel"));
    }

    TEST(JediwindQuestItems, aNameInsideAnotherNameIsNotAMention)
    {
        EXPECT_FALSE(scriptLineUsesItem("removeitem \"daedric long bow\" 1", "long bow"));
        EXPECT_FALSE(scriptLineUsesItem("player->removeitem \"ebony_bow_auriel_x\" 1", "ebony_bow_auriel"));
        EXPECT_FALSE(scriptLineUsesItem("Player->RemoveItem ebony_bow_auriel_x 1", "ebony_bow_auriel"));
        EXPECT_FALSE(scriptLineUsesItem("short bow", "short bow")); // a name with a space needs quotes
        EXPECT_FALSE(scriptLineUsesItem("if ( GetItemCount \"steel crossbow\" > 0 )", ""));
    }

    TEST(JediwindQuestItems, commentsAreNotRead)
    {
        EXPECT_FALSE(scriptLineUsesItem(";\"silver arrow_thirsk_5\"->Disable", "silver arrow_thirsk_5"));
        EXPECT_FALSE(scriptLineUsesItem("set x to 1 ; then removeitem \"long bow\" 1", "long bow"));
        EXPECT_TRUE(scriptLineUsesItem("removeitem \"long bow\" 1 ; take it back", "long bow"));
    }

    TEST(JediwindQuestItems, aScriptIsReadLineByLine)
    {
        const std::string script = "Begin SadriFight\r\n"
                                   "short done\r\n"
                                   "additem \"daedric long bow\" 1\r\n"
                                   "if ( done == 1 )\r\n"
                                   "\tremoveitem \"daedric long bow\" 1\r\n"
                                   "endif\r\n"
                                   "End\r\n";
        EXPECT_TRUE(scriptUsesItem(script, "daedric long bow"));
        EXPECT_FALSE(scriptUsesItem(script, "long bow"));
        EXPECT_FALSE(scriptUsesItem(script, "steel crossbow"));
        EXPECT_FALSE(scriptUsesItem("Begin x\nadditem \"daedric long bow\" 1\nEnd", "daedric long bow"));
        EXPECT_FALSE(scriptUsesItem("", "daedric long bow"));
    }
}
