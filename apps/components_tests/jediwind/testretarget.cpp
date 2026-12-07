#include <components/jediwind/binaryview.hpp>
#include <components/jediwind/retarget/retargeter.hpp>

#include <gtest/gtest.h>

#include <cmath>

namespace
{
    using namespace Jediwind::Retarget;

    Matrix3x4 translation(float x, float y, float z)
    {
        Matrix3x4 m;
        m.at(0, 3) = x;
        m.at(1, 3) = y;
        m.at(2, 3) = z;
        return m;
    }

    Matrix3x4 rotation(const osg::Vec3f& from, const osg::Vec3f& to)
    {
        osg::Quat q;
        q.makeRotate(from, to);
        return Matrix3x4::fromRotationTranslation(q, {});
    }

    /// Jedi Academy-like source: faces -Y, right side on -X, arm angled 45 degrees down.
    Skeleton makeSource()
    {
        Skeleton s;
        s.mNames = { "root", "hip", "rarm", "rhand" };
        s.mParents = { -1, 0, 1, 2 };
        s.mBindLocal = { Matrix3x4{}, translation(0, 0, 10), translation(-2, 0, 10), translation(-4, 0, -4) };
        s.computeModelSpace();
        return s;
    }

    /// Morrowind-like target: faces +Y, right side on +X, arm hanging straight
    /// down, twice the size, plus a tail the source does not have.
    Skeleton makeTarget()
    {
        Skeleton t;
        t.mNames = { "Bip01", "Pelvis", "R Arm", "R Hand", "Tail" };
        t.mParents = { -1, 0, 1, 2, 1 };
        t.mBindLocal = { translation(0, 0, 20), Matrix3x4{}, translation(4, 0, 20), translation(0, 0, -10),
            translation(0, -3, 0) };
        t.computeModelSpace();
        return t;
    }

    constexpr std::string_view sProfile = "# test profile\n"
                                          "profile test\n"
                                          "basis-rotation-z 180\n"
                                          "root hip \"Bip01\" \"Pelvis\" vertical\n"
                                          "delta hip \"Pelvis\"\n"
                                          "aim rarm \"R Arm\" rhand \"R Hand\"\n";

    Pose bindPose(const Skeleton& s)
    {
        return Pose{ s.mBindLocal };
    }

    std::vector<Matrix3x4> modelOf(const Skeleton& s, const Pose& pose)
    {
        std::vector<Matrix3x4> model(s.mNames.size());
        for (int b : s.topologicalOrder())
            model[b] = s.mParents[b] < 0 ? pose.mLocal[b] : model[s.mParents[b]] * pose.mLocal[b];
        return model;
    }

    void expectNear(const osg::Vec3f& a, const osg::Vec3f& b, float tolerance = 1e-3f)
    {
        EXPECT_NEAR(a.x(), b.x(), tolerance);
        EXPECT_NEAR(a.y(), b.y(), tolerance);
        EXPECT_NEAR(a.z(), b.z(), tolerance);
    }

    osg::Vec3f armDirection(const std::vector<Matrix3x4>& model)
    {
        osg::Vec3f d = model[3].translation() - model[2].translation();
        d.normalize();
        return d;
    }

    TEST(JediwindRetarget, parsesProfile)
    {
        const Profile p = Profile::parse(sProfile);
        EXPECT_EQ(p.mName, "test");
        EXPECT_FLOAT_EQ(p.mBasisRotationZDegrees, 180.f);
        EXPECT_EQ(p.mTargetRoot, "Bip01");
        EXPECT_EQ(p.mRootTranslation, RootTranslation::Vertical);
        ASSERT_EQ(p.mBones.size(), 2u);
        EXPECT_EQ(p.mBones[1].mTarget, "R Arm");
        EXPECT_EQ(p.mBones[1].mMode, MappingMode::Aim);
        EXPECT_EQ(p.mBones[1].mTargetAim, "R Hand");

        EXPECT_THROW(Profile::parse("aim a b c d\n"), Jediwind::FormatError); // no profile name
        EXPECT_THROW(Profile::parse("profile x\nroot a b c sideways\n"), Jediwind::FormatError);
        EXPECT_THROW(Profile::parse("profile x\naim \"unterminated b c d\n"), Jediwind::FormatError);
        EXPECT_THROW(Profile::parse("profile x\nwiggle a b\n"), Jediwind::FormatError);
    }

    TEST(JediwindRetarget, sourceBindPoseReproducesSourceLimbDirections)
    {
        const Skeleton source = makeSource();
        const Skeleton target = makeTarget();
        const Retargeter retargeter(Profile::parse(sProfile), source, target);
        EXPECT_TRUE(retargeter.getUnresolved().empty());

        Pose pose = bindPose(target);
        retargeter.apply(source.mBindModel, pose);
        const auto model = modelOf(target, pose);

        // Source arm (-4,0,-4) rotated 180 degrees about Z is (4,0,-4): the right
        // arm swings outwards on the target's right (+X) side, as in the source.
        osg::Vec3f expected(4, 0, -4);
        expected.normalize();
        expectNear(armDirection(model), expected);
        // Limb-length compensation: the target keeps its own arm length.
        EXPECT_NEAR((model[3].translation() - model[2].translation()).length(), 10.f, 1e-3f);
        expectNear(model[2].translation(), { 4, 0, 40 });
    }

    TEST(JediwindRetarget, followsAnimatedSourceRotation)
    {
        const Skeleton source = makeSource();
        const Skeleton target = makeTarget();
        const Retargeter retargeter(Profile::parse(sProfile), source, target);

        // Raise the source arm to horizontal (pointing to its right, -X).
        std::vector<Matrix3x4> animated = source.mBindModel;
        const Matrix3x4 raise = rotation({ -1, 0, -1 }, { -1, 0, 0 });
        animated[2] = translation(-2, 0, 20) * raise;
        animated[3] = animated[2] * source.mBindLocal[3];

        Pose pose = bindPose(target);
        retargeter.apply(animated, pose);
        const auto model = modelOf(target, pose);
        expectNear(armDirection(model), { 1, 0, 0 });
        expectNear(model[3].translation(), { 14, 0, 40 });
    }

    // Regression for a retail finding: in _humanoid.gla a bone's rotation does
    // not carry its child joint (median 5.9 units drift at elbows/knees), so
    // directions must come from joint positions, not bone rotations.
    TEST(JediwindRetarget, aimFollowsSourceJointPositionsNotBoneRotation)
    {
        const Skeleton source = makeSource();
        const Skeleton target = makeTarget();
        const Retargeter retargeter(Profile::parse(sProfile), source, target);

        std::vector<Matrix3x4> animated = source.mBindModel; // arm bone rotation unchanged
        animated[3] = translation(-2 - 5.657f, 0, 20); // hand joint moved level with the shoulder

        Pose pose = bindPose(target);
        retargeter.apply(animated, pose);
        expectNear(armDirection(modelOf(target, pose)), { 1, 0, 0 });
    }

    TEST(JediwindRetarget, unmappedBonesKeepNativeAnimationAndWeightBlends)
    {
        const Skeleton source = makeSource();
        const Skeleton target = makeTarget();
        const Retargeter retargeter(Profile::parse(sProfile), source, target);

        Pose native = bindPose(target);
        native.mLocal[4] = translation(0, -3, 0) * rotation({ 0, 0, -1 }, { 0, -1, 0 }); // tail swish
        Pose pose = native;
        retargeter.apply(source.mBindModel, pose);
        for (std::size_t i = 0; i < 12; ++i)
            EXPECT_FLOAT_EQ(pose.mLocal[4].mValues[i], native.mLocal[4].mValues[i]);

        Pose untouched = native;
        retargeter.apply(source.mBindModel, untouched, 0.f);
        for (std::size_t b = 0; b < native.mLocal.size(); ++b)
            for (std::size_t i = 0; i < 12; ++i)
                EXPECT_NEAR(untouched.mLocal[b].mValues[i], native.mLocal[b].mValues[i], 1e-5f);

        Pose half = native;
        retargeter.apply(source.mBindModel, half, 0.5f);
        const osg::Vec3f d = armDirection(modelOf(target, half));
        EXPECT_GT(d.x(), 0.f); // between straight down (0,0,-1) and (0.707,0,-0.707)
        EXPECT_LT(d.x(), 0.7f);
    }

    TEST(JediwindRetarget, rootMotionIsScaledAndHorizontalMotionIsDropped)
    {
        const Skeleton source = makeSource();
        const Skeleton target = makeTarget();
        const Retargeter retargeter(Profile::parse(sProfile), source, target);

        std::vector<Matrix3x4> animated = source.mBindModel;
        for (int b = 1; b < 4; ++b)
            animated[b] = translation(3, 5, -2) * animated[b]; // crouch while drifting

        Pose pose = bindPose(target);
        retargeter.apply(animated, pose);
        // Hip height ratio 20 / 10 doubles the 2 unit crouch; drift is not applied.
        expectNear(pose.mLocal[0].translation(), { 0, 0, 16 });
    }

    TEST(JediwindRetarget, reportsMissingBonesAndRejectsDuplicateTargets)
    {
        const Skeleton source = makeSource();
        const Skeleton target = makeTarget();
        const Retargeter partial(
            Profile::parse("profile p\naim rarm \"R Arm\" rhand \"R Hand\"\ndelta lfoot \"L Foot\"\n"), source,
            target);
        EXPECT_EQ(partial.getUnresolved().size(), 1u);
        EXPECT_EQ(partial.drivenBones(), std::vector<int>{ 2 });

        EXPECT_THROW(Retargeter(Profile::parse("profile p\ndelta hip \"Pelvis\"\ndelta rarm \"Pelvis\"\n"), source,
                         target),
            std::runtime_error);
    }

    TEST(JediwindRetarget, independentActorsShareOneBinding)
    {
        const Skeleton source = makeSource();
        const Skeleton target = makeTarget();
        const Retargeter shared(Profile::parse(sProfile), source, target);

        std::vector<Matrix3x4> raised = source.mBindModel;
        raised[2] = translation(-2, 0, 20) * rotation({ -1, 0, -1 }, { -1, 0, 0 });
        raised[3] = raised[2] * source.mBindLocal[3];
        Pose a = bindPose(target);
        Pose b = bindPose(target);
        shared.apply(raised, a);
        shared.apply(source.mBindModel, b);
        EXPECT_NEAR(armDirection(modelOf(target, a)).z(), 0.f, 1e-3f);
        EXPECT_LT(armDirection(modelOf(target, b)).z(), -0.7f);
    }

    TEST(JediwindRetarget, parsesSideAndOrientMappings)
    {
        const Profile p = Profile::parse("profile x\naim a \"A\" b \"B\" side c d\norient e \"E\" f g h i\n");
        ASSERT_EQ(p.mBones.size(), 2u);
        EXPECT_EQ(p.mBones[0].mMode, MappingMode::Aim);
        EXPECT_EQ(p.mBones[0].mSideA, "c");
        EXPECT_EQ(p.mBones[0].mSideB, "d");
        EXPECT_EQ(p.mBones[1].mMode, MappingMode::Orient);
        EXPECT_EQ(p.mBones[1].mForwardFrom, "f");
        EXPECT_EQ(p.mBones[1].mSourceAim, "g");
        EXPECT_EQ(p.mBones[1].mSideA, "h");
        EXPECT_EQ(p.mBones[1].mSideB, "i");
        EXPECT_THROW(Profile::parse("profile x\naim a b c d twist e f\n"), Jediwind::FormatError);
        EXPECT_THROW(Profile::parse("profile x\norient a b c d e\n"), Jediwind::FormatError);
    }

    // Twist taken from a source joint line: when only that line rolls about
    // the bone axis, the target bone rolls by the same angle about its axis.
    TEST(JediwindRetarget, sideReferenceDrivesTwistFromJointPositions)
    {
        Skeleton source;
        source.mNames = { "root", "arm", "hand", "thumb", "pinky" };
        source.mParents = { -1, 0, 1, 1, 1 };
        // Arm along -X (source right side); knuckle line pinky -> thumb along -Y.
        source.mBindLocal = { Matrix3x4{}, translation(0, 0, 10), translation(-10, 0, 0), translation(-10, -1, 0),
            translation(-10, 1, 0) };
        source.computeModelSpace();

        Skeleton target;
        target.mNames = { "Root", "Arm", "Hand" };
        target.mParents = { -1, 0, 1 };
        target.mBindLocal = { Matrix3x4{}, translation(0, 0, 10), translation(10, 0, 0) };
        target.computeModelSpace();

        const Retargeter r(
            Profile::parse("profile p\nbasis-rotation-z 180\naim arm \"Arm\" hand \"Hand\" side pinky thumb\n"),
            source, target);
        ASSERT_TRUE(r.getUnresolved().empty());

        // Roll the knuckle line 90 degrees about the arm axis: -Y becomes +Z.
        // The bone rotations are left at bind, as in retail GLA data.
        std::vector<Matrix3x4> animated = source.mBindModel;
        animated[3] = translation(-10, 0, 11);
        animated[4] = translation(-10, 0, 9);
        Pose pose{ target.mBindLocal };
        r.apply(animated, pose);
        const auto model = modelOf(target, pose);
        osg::Vec3f armDir = model[2].translation() - model[1].translation();
        armDir.normalize();
        expectNear(armDir, { 1, 0, 0 }); // direction unchanged
        // After the 180 degree basis change the line went from +Y to +Z, so
        // the arm's local Y axis (bind: +Y) must now point along +Z.
        expectNear(rotationOnly(model[1]).transformPoint({ 0, 1, 0 }), { 0, 0, 1 });
    }

    // Orient keeps the target's own bind shape and applies only the rotation
    // change of the position-built source frame.
    TEST(JediwindRetarget, orientAppliesFrameChangeToTargetBindPose)
    {
        Skeleton source;
        source.mNames = { "root", "head", "brow", "reye", "leye" };
        source.mParents = { -1, 0, 1, 1, 1 };
        source.mBindLocal = { Matrix3x4{}, translation(0, 0, 60), translation(0, -3, 3), translation(-1, -3, 2),
            translation(1, -3, 2) };
        source.computeModelSpace();

        Skeleton target;
        target.mNames = { "Root", "Head" };
        target.mParents = { -1, 0 };
        // A target head with its own bind orientation (tilted 45 degrees about X).
        target.mBindLocal = { Matrix3x4{}, translation(0, 0, 120) * rotation({ 0, 1, 0 }, { 0, 1, 1 }) };
        target.computeModelSpace();

        const Retargeter r(
            Profile::parse("profile p\nbasis-rotation-z 180\norient head \"Head\" head brow reye leye\n"), source,
            target);
        ASSERT_TRUE(r.getUnresolved().empty());

        Pose same{ target.mBindLocal };
        r.apply(source.mBindModel, same);
        for (std::size_t i = 0; i < 12; ++i)
            EXPECT_NEAR(same.mLocal[1].mValues[i], target.mBindLocal[1].mValues[i], 1e-4f);

        // Turn the source head 90 degrees about +Z (joint positions only).
        const Matrix3x4 turn = rotation({ 1, 0, 0 }, { 0, 1, 0 });
        std::vector<Matrix3x4> animated = source.mBindModel;
        for (int b = 2; b < 5; ++b)
        {
            const osg::Vec3f offset = source.mBindModel[b].translation() - source.mBindModel[1].translation();
            const osg::Vec3f p = turn.transformPoint(offset) + source.mBindModel[1].translation();
            animated[b] = translation(p.x(), p.y(), p.z());
        }
        Pose turned{ target.mBindLocal };
        r.apply(animated, turned);
        const Matrix3x4 expected = turn * rotationOnly(target.mBindModel[1]);
        const Matrix3x4 actual = rotationOnly(modelOf(target, turned)[1]);
        for (std::size_t i = 0; i < 12; ++i)
            EXPECT_NEAR(actual.mValues[i], expected.mValues[i], 1e-4f);
    }

    TEST(JediwindRetarget, skeletonRejectsCycles)
    {
        Skeleton s;
        s.mNames = { "a", "b" };
        s.mParents = { 1, 0 };
        s.mBindLocal = { Matrix3x4{}, Matrix3x4{} };
        EXPECT_THROW(s.computeModelSpace(), std::runtime_error);
    }
}

namespace
{
    // "level" keeps a bone upright: only the heading of the side line is
    // transferred, its tilt is ignored (feet stay flat when the hips roll).
    TEST(JediwindRetarget, levelTransfersOnlyHeadingOfSideLine)
    {
        Skeleton source;
        source.mNames = { "root", "rhip", "lhip" };
        source.mParents = { -1, 0, 0 };
        source.mBindLocal = { Matrix3x4{}, translation(-1, 0, 0), translation(1, 0, 0) };
        source.computeModelSpace();

        Skeleton target;
        target.mNames = { "Root", "Foot" };
        target.mParents = { -1, 0 };
        target.mBindLocal = { Matrix3x4{}, translation(0, 0, 5) * rotation({ 0, 1, 0 }, { 0, 1, 1 }) };
        target.computeModelSpace();

        const Profile profile = Profile::parse("profile p\nbasis-rotation-z 180\nlevel root \"Foot\" rhip lhip\n");
        ASSERT_EQ(profile.mBones.size(), 1u);
        const Retargeter r(profile, source, target);
        ASSERT_TRUE(r.getUnresolved().empty());

        // Hip line rolled 30 degrees (left hip up) and turned 90 degrees.
        std::vector<Matrix3x4> animated = source.mBindModel;
        const float c = std::cos(osg::DegreesToRadians(30.f)), s = std::sin(osg::DegreesToRadians(30.f));
        animated[1] = translation(0, -c, -s);
        animated[2] = translation(0, c, s);
        Pose pose{ target.mBindLocal };
        r.apply(animated, pose);
        const Matrix3x4 change = rotationOnly(pose.mLocal[1]) * rotationOnly(target.mBindLocal[1]).inverse();
        // Pure rotation about Z by 90 degrees: up stays up.
        expectNear(change.transformPoint({ 0, 0, 1 }), { 0, 0, 1 });
        expectNear(change.transformPoint({ 1, 0, 0 }), { 0, 1, 0 });
    }

    // Upper arms take their twist from the hand's knuckle line and the shoulder
    // line together. A knuckle line that turns parallel to the arm must not
    // spin the bone; two well-conditioned lines share the twist equally.
    TEST(JediwindRetarget, secondSideReferenceTakesOverWhenFirstIsParallel)
    {
        Skeleton source;
        source.mNames = { "root", "a", "b", "k1", "k2", "s1", "s2" };
        source.mParents = { -1, 0, 0, 0, 0, 0, 0 };
        source.mBindLocal = { Matrix3x4{}, translation(0, 0, 0), translation(0, 0, -1), translation(0, 0, -1),
            translation(1, 0, -1), translation(0, -1, 0), translation(0, 1, 0) };
        source.computeModelSpace();

        Skeleton target;
        target.mNames = { "Root", "Arm", "Hand" };
        target.mParents = { -1, 0, 1 };
        target.mBindLocal = { Matrix3x4{}, Matrix3x4{}, translation(0, 0, -2) };
        target.computeModelSpace();

        const Profile profile = Profile::parse("profile p\naim a \"Arm\" b \"Hand\" side k1 k2 s1 s2\n");
        ASSERT_EQ(profile.mBones.size(), 1u);
        EXPECT_EQ(profile.mBones[0].mSideA2, "s1");
        EXPECT_EQ(profile.mBones[0].mSideB2, "s2");
        const Retargeter r(profile, source, target);
        ASSERT_TRUE(r.getUnresolved().empty());

        const auto armChange = [&](const std::vector<Matrix3x4>& animated) {
            Pose pose{ target.mBindLocal };
            r.apply(animated, pose);
            return rotationOnly(pose.mLocal[1]) * rotationOnly(target.mBindLocal[1]).inverse();
        };

        // Knuckle line parallel to the arm: the shoulder line alone decides, so no twist.
        std::vector<Matrix3x4> parallel = source.mBindModel;
        parallel[4] = translation(0, 0, -2);
        expectNear(armChange(parallel).transformPoint({ 1, 0, 0 }), { 1, 0, 0 });
        expectNear(armChange(parallel).transformPoint({ 0, 0, 1 }), { 0, 0, 1 });

        // Knuckle line turned 90 degrees about the arm, shoulder line still: half of it.
        std::vector<Matrix3x4> turned = source.mBindModel;
        turned[4] = translation(0, 1, -1);
        const float h = std::sqrt(0.5f);
        expectNear(armChange(turned).transformPoint({ 1, 0, 0 }), { h, h, 0 });
    }
}
