#include <components/jediwind/effects/limp.hpp>

#include <gtest/gtest.h>

#include <cmath>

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
