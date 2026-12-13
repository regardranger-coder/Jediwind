#include <components/jediwind/combat/truebalance.hpp>
#include <components/jediwind/effects/gore.hpp>

#include <gtest/gtest.h>

#include <osg/Geometry>
#include <osg/Group>

namespace
{
    using namespace Jediwind::Combat;
    using namespace Jediwind::Effects;

    TEST(JediwindTrueBalance, takesAFullPool)
    {
        EXPECT_TRUE(canStartTrueBalance(100.f, 100.f));
        EXPECT_FALSE(canStartTrueBalance(90.f, 100.f));
        EXPECT_FALSE(canStartTrueBalance(0.f, 0.f));
    }

    TEST(JediwindTrueBalance, slowsTheWorldForTenSecondsThenLetsItGo)
    {
        TrueBalance balance;
        EXPECT_FLOAT_EQ(balance.getWorldRate(), 1.f);
        balance.start({});
        EXPECT_FLOAT_EQ(balance.getWorldRate(), 1.f);
        constexpr float dt = 1.f / 60.f;
        float held = 0.f;
        float before = 1.f;
        bool resumed = false;
        for (int i = 0; i < 60 * 20 && balance.isActive(); ++i)
        {
            const float rate = balance.getWorldRate();
            EXPECT_LT(std::abs(rate - before), 0.2f) << i; // no jolt
            before = rate;
            if (rate == 0.05f)
                held += dt;
            if (!balance.isHeld())
            {
                resumed = true;
                EXPECT_FLOAT_EQ(balance.getTimeLeft(), 0.f);
            }
            else
                EXPECT_FALSE(resumed);
            balance.update(dt);
        }
        EXPECT_NEAR(held, 10.f, 0.1f);
        EXPECT_TRUE(resumed);
        EXPECT_FALSE(balance.isActive());
        EXPECT_FLOAT_EQ(balance.getWorldRate(), 1.f);
    }

    TEST(JediwindTrueBalance, keepsItsRulesInRange)
    {
        TrueBalance balance;
        balance.start({ .mDuration = 1000.f, .mWorldRate = 0.f });
        EXPECT_FLOAT_EQ(balance.getRules().mDuration, TrueBalanceRules::sLongest);
        balance.update(1.f);
        EXPECT_GT(balance.getWorldRate(), 0.f); // the clocks divide by it
    }

    TEST(JediwindTrueBalance, piecesSlideDownTheCut)
    {
        // A cut that falls to the right: the piece above it goes right and down.
        osg::Vec3f out(1.f, 0.f, 1.f);
        out.normalize();
        const osg::Vec3f down = slideDirection(out, osg::Vec3f(0.f, 1.f, 0.f));
        EXPECT_NEAR(down.length(), 1.f, 1e-4f);
        EXPECT_GT(down.x(), 0.3f);
        EXPECT_LT(down.z(), -0.3f);
        EXPECT_GT(down * out, 0.05f); // and off it
        // A level one: the way the blade went.
        const osg::Vec3f level = slideDirection(osg::Vec3f(0.f, 0.f, 1.f), osg::Vec3f(0.f, 1.f, 0.f));
        EXPECT_GT(level.y(), 0.9f);
        // Nothing to go by is still a direction.
        EXPECT_NEAR(slideDirection(osg::Vec3f(0, 0, 1), osg::Vec3f()).length(), 1.f, 1e-4f);
        EXPECT_GT(slideSpeed(1.f), slideSpeed(0.f));
    }

    osg::ref_ptr<osg::Node> makePiece()
    {
        osg::ref_ptr<osg::Geometry> geometry = osg::createTexturedQuadGeometry(
            osg::Vec3f(-10.f, 0.f, 100.f), osg::Vec3f(20.f, 0.f, 0.f), osg::Vec3f(0.f, 0.f, 20.f));
        osg::ref_ptr<osg::Group> group = new osg::Group;
        group->addChild(geometry);
        return group;
    }

    TEST(JediwindTrueBalance, aPieceSlidesThenFalls)
    {
        osg::ref_ptr<osg::Group> root = new osg::Group;
        GoreSystem gore(root, {});
        gore.addPiece(makePiece(), osg::Vec3f(0, 0, 100), osg::Vec3f(0, 0, 10), 5.f, osg::Vec3f(0, 0, 500),
            osg::Vec3f(), GoreSlide{ osg::Vec3f(1.f, 0.f, 0.f), 0.5f });
        const osg::ref_ptr<osg::MatrixTransform> piece = gore.getPieces(0.f).at(0);
        const osg::Vec3f start = osg::Vec3f(piece->getMatrix().getTrans());
        for (int i = 0; i < 24; ++i)
            gore.update(1.f / 60.f);
        const osg::Vec3f slid = osg::Vec3f(piece->getMatrix().getTrans()) - start;
        EXPECT_GT(slid.x(), 4.f);
        EXPECT_LT(slid.x(), 15.f);
        EXPECT_NEAR(slid.z(), 0.f, 1e-3f); // not thrown, not falling yet
        for (int i = 0; i < 30; ++i)
            gore.update(1.f / 60.f);
        EXPECT_LT(piece->getMatrix().getTrans().z(), start.z() - 5.f);
    }

    TEST(JediwindTrueBalance, nothingSmokesUntilTimeGoesOn)
    {
        osg::ref_ptr<osg::Group> root = new osg::Group;
        GoreSystem gore(root, {});
        gore.setHeld(true);
        gore.addSizzle(osg::Vec3f(), osg::Vec3f(0, 0, 1), 2.f);
        gore.addPiece(
            makePiece(), osg::Vec3f(0, 0, 100), osg::Vec3f(0, 0, 10), 5.f, osg::Vec3f(), osg::Vec3f(), std::nullopt);
        for (int i = 0; i < 60; ++i)
            gore.update(0.05f / 60.f, 1.f / 60.f);
        EXPECT_EQ(gore.getSmokeCount(), 0u);
        // A blade may cut it again after a third of a second of its own time.
        EXPECT_EQ(gore.getPieces(0.35f).size(), 1u);
        gore.setHeld(false);
        EXPECT_GT(gore.getSmokeCount(), 0u);
        const std::size_t sizzle = gore.getSmokeCount();
        for (int i = 0; i < 20; ++i)
            gore.update(1.f / 60.f);
        EXPECT_GT(gore.getSmokeCount(), sizzle);
    }
}
