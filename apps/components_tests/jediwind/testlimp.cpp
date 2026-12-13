#include <components/jediwind/effects/limp.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <random>

namespace
{
    using namespace Jediwind::Effects;

    /// A floor at z = 0.
    bool floorSweep(const osg::Vec3f& from, const osg::Vec3f& to, osg::Vec3f& hit, osg::Vec3f& normal)
    {
        if (from.z() < 0.f || to.z() >= 0.f)
        {
            if (from.z() >= 0.f)
                return false;
            // Already under it: it is pushed back up.
            hit = osg::Vec3f(from.x(), from.y(), 0.f);
            normal = osg::Vec3f(0.f, 0.f, 1.f);
            return true;
        }
        const float t = from.z() / (from.z() - to.z());
        hit = from + (to - from) * t;
        normal = osg::Vec3f(0.f, 0.f, 1.f);
        return true;
    }

    void run(LimpBody& body, float seconds)
    {
        for (float t = 0.f; t < seconds; t += 1.f / 60.f)
            body.step(1.f / 60.f, LimpPhysics(), floorSweep);
    }

    /// An arm: shoulder, elbow, wrist, and the middles of the two bones a little off their lines.
    LimpBody arm()
    {
        const std::vector<osg::Vec3f> points = { { 0.f, 0.f, 60.f }, { 20.f, 0.f, 60.f }, { 40.f, 0.f, 60.f },
            { 10.f, 0.f, 64.f }, { 30.f, 0.f, 64.f } };
        return LimpBody(points, std::vector<float>(5, 2.f), { LimpPart{ { 0, 1, 3 } }, LimpPart{ { 1, 2, 4 } } });
    }

    TEST(JediwindLimp, aPieceFallsAndComesToRestOnTheFloor)
    {
        LimpBody body = arm();
        run(body, 6.f);
        EXPECT_TRUE(body.isAsleep());
        for (const osg::Vec3f& point : body.getPoints())
        {
            EXPECT_GT(point.z(), 0.5f);
            EXPECT_LT(point.z(), 12.f);
        }
    }

    /// An upper body: trunk, head, and two arms of three parts each, its balls of different sizes.
    LimpBody upperBody(std::mt19937& random)
    {
        std::vector<osg::Vec3f> points = { { 0, 0, 100 }, { 0, 0, 122 }, { -8, 0, 120 }, { 8, 0, 120 }, { 1, 2, 110 },
            { 0, 1, 130 }, { -20, 0, 119 }, { -32, 2, 118 }, { -14, 1, 121 }, { -26, 2, 119 }, { -36, 2, 118 },
            { 20, 0, 119 }, { 32, -2, 118 }, { 14, 1, 121 }, { 26, -2, 119 }, { 36, -2, 118 } };
        const std::vector<float> radii = { 6, 5, 4, 4, 6, 5, 3, 2, 3, 2.5f, 1.5f, 3, 2, 3, 2.5f, 1.5f };
        std::uniform_real_distribution<float> any(-1.f, 1.f);
        const osg::Quat turn(any(random) * 3.f, osg::Vec3f(any(random), any(random), 0.2f));
        for (osg::Vec3f& point : points)
            point = turn * (point - osg::Vec3f(0, 0, 110)) + osg::Vec3f(0, 0, 70);
        LimpBody body(points, radii,
            { LimpPart{ { 0, 1, 2, 3, 4 } }, LimpPart{ { 1, 5 } }, LimpPart{ { 2, 6, 8 } }, LimpPart{ { 6, 7, 9 } },
                LimpPart{ { 7, 10 } }, LimpPart{ { 3, 11, 13 } }, LimpPart{ { 11, 12, 14 } }, LimpPart{ { 12, 15 } } });
        body.give(osg::Vec3f(any(random) * 120.f, any(random) * 120.f, 60.f),
            osg::Vec3f(any(random), any(random), any(random)) * 4.f);
        return body;
    }

    TEST(JediwindLimp, aLandedPieceNeitherCreepsNorQuivers)
    {
        // A floor, and a hillside of 25 degrees.
        for (const float slope : { 0.f, 0.436f })
        {
            const osg::Vec3f up(std::sin(slope), 0.f, std::cos(slope));
            const auto ground = [&](const osg::Vec3f& from, const osg::Vec3f& to, osg::Vec3f& hit, osg::Vec3f& normal) {
                const float a = from * up;
                const float b = to * up;
                if (a < 0.f || b >= 0.f)
                    return false;
                hit = from + (to - from) * (a / (a - b));
                normal = up;
                return true;
            };
            std::mt19937 random(3);
            float furthest = 0.f;
            float longest = 0.f;
            float quiver = 0.f;
            for (int n = 0; n < 40; ++n)
            {
                LimpBody body = upperBody(random);
                float time = 0.f;
                for (; time < 3.f; time += 1.f / 60.f)
                    body.step(1.f / 60.f, LimpPhysics(), ground);
                const std::vector<osg::Vec3f> landed = body.getPoints();
                std::vector<osg::Vec3f> before = landed;
                for (; time < 14.f && !body.isAsleep(); time += 1.f / 60.f)
                {
                    body.step(1.f / 60.f, LimpPhysics(), ground);
                    float moved = 0.f;
                    for (std::size_t i = 0; i < before.size(); ++i)
                        moved = std::max(moved, (body.getPoints()[i] - before[i]).length());
                    quiver = std::max(quiver, moved);
                    before = body.getPoints();
                }
                longest = std::max(longest, time);
                for (std::size_t i = 0; i < landed.size(); ++i)
                {
                    furthest = std::max(furthest, (body.getPoints()[i] - landed[i]).length());
                    EXPECT_GT(body.getPoints()[i] * up, 0.f);
                }
            }
            EXPECT_LT(furthest, 3.f) << slope;
            EXPECT_LT(longest, 5.f) << slope;
            EXPECT_LT(quiver, 0.4f) << slope;
        }
    }

    TEST(JediwindLimp, itSlidesOffWhatIsTooSteep)
    {
        const osg::Vec3f up(std::sin(1.2f), 0.f, std::cos(1.2f));
        const auto cliff = [&](const osg::Vec3f& from, const osg::Vec3f& to, osg::Vec3f& hit, osg::Vec3f& normal) {
            const float a = from * up;
            const float b = to * up;
            if (a < 0.f || b >= 0.f)
                return false;
            hit = from + (to - from) * (a / (a - b));
            normal = up;
            return true;
        };
        std::mt19937 random(4);
        LimpBody body = upperBody(random);
        for (float time = 0.f; time < 3.f; time += 1.f / 60.f)
            body.step(1.f / 60.f, LimpPhysics(), cliff);
        EXPECT_LT(body.getMiddle().z(), -200.f);
    }

    TEST(JediwindLimp, itsPartsKeepTheirSizeAndStayJoined)
    {
        LimpBody body = arm();
        body.give(osg::Vec3f(80.f, 30.f, 120.f), osg::Vec3f(1.f, 3.f, 2.f));
        const std::vector<osg::Vec3f> start = body.getPoints();
        run(body, 1.5f);
        const std::vector<osg::Vec3f>& now = body.getPoints();
        for (const LimpPart& part : body.getParts())
            for (std::size_t i = 0; i < part.mPoints.size(); ++i)
                for (std::size_t k = i + 1; k < part.mPoints.size(); ++k)
                {
                    const float was = (start[part.mPoints[i]] - start[part.mPoints[k]]).length();
                    const float is = (now[part.mPoints[i]] - now[part.mPoints[k]]).length();
                    EXPECT_NEAR(is, was, was * 0.06f + 0.2f);
                }
    }

    TEST(JediwindLimp, aPartsMatrixTakesItsPointsToWhereTheyAre)
    {
        LimpBody body = arm();
        body.give(osg::Vec3f(50.f, -20.f, 90.f), osg::Vec3f(2.f, 1.f, 4.f));
        const std::vector<osg::Vec3f> start = body.getPoints();
        run(body, 0.8f);
        for (std::size_t part = 0; part < body.getParts().size(); ++part)
        {
            const osg::Matrixf matrix = body.getPartMatrix(part);
            for (const int point : body.getParts()[part].mPoints)
                EXPECT_LT((start[point] * matrix - body.getPoints()[point]).length(), 1.5f) << part << " " << point;
        }
    }

    TEST(JediwindLimp, aPartOfTwoPointsTurnsWithThem)
    {
        LimpBody body({ { 0.f, 0.f, 80.f }, { 0.f, 0.f, 100.f } }, { 2.f, 2.f }, { LimpPart{ { 0, 1 } } });
        body.give(osg::Vec3f(40.f, 0.f, 0.f), osg::Vec3f(0.f, 5.f, 0.f));
        const std::vector<osg::Vec3f> start = body.getPoints();
        run(body, 0.4f);
        const osg::Matrixf matrix = body.getPartMatrix(0);
        for (int point = 0; point < 2; ++point)
            EXPECT_LT((start[point] * matrix - body.getPoints()[point]).length(), 0.5f) << point;
    }

    TEST(JediwindLimp, anArmFoldsAtTheElbow)
    {
        // Two bones standing as a tent on the floor: nothing holds the elbow up.
        LimpBody bent({ { 0.f, 0.f, 10.f }, { 20.f, 0.f, 30.f }, { 40.f, 0.f, 10.f } }, { 2.f, 2.f, 2.f },
            { LimpPart{ { 0, 1 } }, LimpPart{ { 1, 2 } } });
        run(bent, 5.f);
        // The raised elbow has come down: the two bones no longer make the angle they did.
        EXPECT_LT(bent.getPoints()[1].z(), 8.f);
        EXPECT_NEAR((bent.getPoints()[1] - bent.getPoints()[0]).length(), std::sqrt(800.f), 2.f);
    }
}
