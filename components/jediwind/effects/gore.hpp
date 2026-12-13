#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_GORE_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_GORE_H

#include <components/jediwind/effects/limp.hpp>

#include <osg/Group>
#include <osg/MatrixTransform>
#include <osg/Quat>
#include <osg/Vec3f>
#include <osg/observer_ptr>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <string_view>
#include <vector>

namespace osg
{
    class Geometry;
}

namespace Jediwind::Effects
{
    /// Saber gore, Jediwind's own: what a lit blade does to the body it kills. The
    /// limb nearest the cut can come off whole, burned shut at both ends; burned
    /// chunks fly from the cut, tumble, bounce and lie smoking; embers and smoke
    /// rise off everything still hot. All of it is drawn in code (no game assets).

    /// A piece that can come off, at the joint it comes off at.
    enum class GoreLimb
    {
        None,
        Head,
        RightArm, ///< at the shoulder
        RightForearm, ///< at the elbow
        LeftArm,
        LeftForearm,
        RightLeg, ///< at the hip
        RightShin, ///< at the knee
        LeftLeg,
        LeftShin,
        Count
    };

    struct GoreLimbInfo
    {
        GoreLimb mLimb = GoreLimb::None;
        std::string_view mName; ///< for the log
        /// The body-part bone at the joint it comes off at (the part list's
        /// attach bones: "Right Forearm" is at the elbow).
        std::string_view mRootBone;
        /// A bone further along the limb, toward its end: the root bone to it
        /// runs along the piece. Empty for the head.
        std::string_view mFarBone;
        /// The bone the other side of the joint, toward the body: used for the
        /// direction when there is no far bone.
        std::string_view mNearBone;
        /// ESM::PartReferenceType bits (1 << type) of the parts the piece takes:
        /// skin, clothes, armour and what the hand holds.
        unsigned mParts = 0;
        float mStumpRadius = 4.f; ///< how wide the burned ends are
        /// Where the cut is, from the near bone (0) to the root bone (1). Below 1
        /// the body's end is carried by the near bone: a head's mesh holds the top
        /// of the neck, so the cut is low on the neck, by the collar, and not at
        /// the head bone, which is in the air once the head is gone.
        float mCutAlong = 1.f;
    };

    const GoreLimbInfo& goreLimbInfo(GoreLimb limb);
    /// The bit of a limb in a set of severed limbs.
    constexpr unsigned goreLimbBit(GoreLimb limb)
    {
        return 1u << static_cast<unsigned>(limb);
    }
    /// The parts (ESM::PartReferenceType bits) a set of severed limbs leaves off the body.
    unsigned goreSeveredParts(unsigned limbs);

    /// A limb that may come off and where it lies now: its root joint to its far
    /// end (for the head, the neck joint out past the head).
    struct GoreLimbSegment
    {
        GoreLimb mLimb = GoreLimb::None;
        osg::Vec3f mFrom;
        osg::Vec3f mTo;
    };
    /// The limb whose segment is nearest `contact`, if within `reach`; None
    /// otherwise (a cut to the chest or belly takes nothing off).
    GoreLimb nearestGoreLimb(const osg::Vec3f& contact, const std::vector<GoreLimbSegment>& limbs, float reach);

    /// A tumbling piece: a centre that falls and bounces, and a turn.
    struct GoreBody
    {
        osg::Vec3f mPosition;
        osg::Vec3f mVelocity;
        osg::Quat mRotation;
        osg::Vec3f mSpin; ///< axis times radians per second, world frame
        float mRadius = 1.f; ///< how far its surface is from its centre, for contacts
        /// The piece's long axis in its own frame (a limb lies down along it once
        /// it stops); zero for a round piece.
        osg::Vec3f mLongAxis;
        bool mResting = false;
    };

    struct GorePhysics
    {
        float mGravity = 627.f; ///< units per second squared (OpenMW's)
        float mBounce = 0.3f; ///< the share of speed into a surface kept after a bounce
        float mFriction = 0.45f; ///< the share of speed along a surface lost at a bounce
        float mRestSpeed = 30.f; ///< slower than this off a floor, it stops
        float mDrag = 0.15f; ///< the share of speed lost per second in the air
        float mLieDownRate = 3.f; ///< radians per second a stopped limb turns to lie flat
    };

    /// Whether the segment `from`-`to` meets the world; if so, where and facing which way.
    using GoreSweep
        = std::function<bool(const osg::Vec3f& from, const osg::Vec3f& to, osg::Vec3f& hit, osg::Vec3f& normal)>;

    /// Moves a piece on by `dt` seconds: gravity and drag, a bounce off what the
    /// sweep finds (off a floor, slow enough, it stops), its turn, and once
    /// stopped a long piece turning to lie flat. No sweep: nothing is met.
    void stepGoreBody(GoreBody& body, float dt, const GorePhysics& physics, const GoreSweep& sweep);

    /// How a piece leaves a cut when it is not thrown (True Balance): it slides along the cut,
    /// slowly and then faster, and only then falls.
    struct GoreSlide
    {
        osg::Vec3f mDirection; ///< unit length
        float mSeconds = 0.9f;
    };
    /// Which way a piece slides along a cut that faces `out` (from the cut into the piece):
    /// downhill, the more so the steeper the cut is, else the way the blade went; and a little
    /// off the cut, which opens as it goes.
    osg::Vec3f slideDirection(const osg::Vec3f& out, const osg::Vec3f& swing);
    /// How fast it slides `age` seconds on, units per second.
    float slideSpeed(float age);

    /// How hot a burned surface `age` seconds old glows, 1 to 0 over `cool` seconds.
    float goreGlow(float age, float cool);

    /// How one chunk leaves a cut.
    struct GoreLaunch
    {
        osg::Vec3f mVelocity;
        osg::Vec3f mSpin;
        float mSize = 4.f; ///< across, in units (a person is about 128 tall)
        bool mFlesh = false; ///< raw inside showing through the char
    };
    /// `count` chunks thrown from a cut: out of the body (`out`), along the
    /// blade's sweep (`swing`, may be zero) and upward, each a little different.
    std::vector<GoreLaunch> goreBurst(const osg::Vec3f& out, const osg::Vec3f& swing, int count, float sizeScale,
        unsigned seed);

    /// A burned chunk's mesh (faceted, irregular, `size` across, round its
    /// origin) and its glowing cracks (some of its faces drawn hot over it).
    struct GoreChunkMesh
    {
        osg::ref_ptr<osg::Geometry> mChar;
        osg::ref_ptr<osg::Geometry> mGlow;
    };
    GoreChunkMesh makeGoreChunkMesh(float size, bool flesh, unsigned seed);

    /// A burned-shut end, `radius` across, in its local XY plane facing +Z: a
    /// charred disc with a glowing rim and middle that cool over `cool` seconds
    /// (its own clock, from its first update; `startCold` skips the glow).
    osg::ref_ptr<osg::Group> makeGoreCap(float radius, float cool, bool startCold, unsigned seed);

    /// The burned face of a cut of any outline (see fillCut, slice.hpp), in the
    /// frame its points are in, facing `normal`: black char at the rim, burned
    /// meat inside, and a glow, hottest at the rim, that cools over `cool`
    /// seconds (`startCold` skips it). Null for no triangles.
    osg::ref_ptr<osg::Group> makeGoreCutFace(const std::vector<osg::Vec3f>& points,
        const std::vector<unsigned>& triangles, const osg::Vec3f& normal, float cool, bool startCold, unsigned seed);

    /// The frame of a cap at `joint` facing `normal`.
    osg::Matrixf goreCapFrame(const osg::Vec3f& joint, const osg::Vec3f& normal);

    /// Smoke and embers: soft puffs that rise, spread and thin out, and hot
    /// sparks that fall and fade. Drawn as sprites facing the camera, all in one node.
    class GoreParticles
    {
    public:
        GoreParticles();
        osg::Group* getNode() const { return mNode.get(); }

        void puff(const osg::Vec3f& where, const osg::Vec3f& velocity, float size, float life, float darkness);
        void ember(const osg::Vec3f& where, const osg::Vec3f& velocity, float life);
        void update(float dt);
        void clear();
        std::size_t getCount() const { return mSmoke.size() + mEmbers.size(); }

        static constexpr std::size_t sMaxSmoke = 900;
        static constexpr std::size_t sMaxEmbers = 400;

        ~GoreParticles();
        GoreParticles(const GoreParticles&) = delete;
        GoreParticles& operator=(const GoreParticles&) = delete;

    private:
        struct Particle
        {
            osg::Vec3f mPosition;
            osg::Vec3f mVelocity;
            float mAge = 0.f;
            float mLife = 1.f;
            float mSize = 1.f;
            float mShade = 0.5f;
            float mTurn = 0.f;
        };
        void rebuild();

        class View; ///< which way the scene's camera looks, noted as it draws

        osg::ref_ptr<View> mView;
        osg::ref_ptr<osg::Group> mNode;
        osg::ref_ptr<osg::Geometry> mSmokeGeometry;
        osg::ref_ptr<osg::Geometry> mEmberGeometry;
        std::vector<Particle> mSmoke;
        std::vector<Particle> mEmbers;
    };

    /// Everything gore puts in the world: thrown chunks and limbs, smoke and
    /// embers, and smoke off burned ends still on bodies. Its nodes go under
    /// `parent`; `prepare` is called on each new node built in code (the
    /// renderer's shader pass and node mask).
    class GoreSystem
    {
    public:
        GoreSystem(osg::Group* parent, std::function<void(osg::Node&)> prepare);
        ~GoreSystem();
        GoreSystem(const GoreSystem&) = delete;
        GoreSystem& operator=(const GoreSystem&) = delete;

        void setSweep(GoreSweep sweep) { mSweep = std::move(sweep); }

        /// Burned chunks from a cut at `where`.
        void addChunks(const osg::Vec3f& where, const osg::Vec3f& out, const osg::Vec3f& swing, int count,
            float sizeScale);
        /// A sizzle: a puff of smoke and a few embers off a cut.
        void addSizzle(const osg::Vec3f& where, const osg::Vec3f& out, float strength);
        /// A limb thrown off: `piece` is drawn where it was cut from (world frame,
        /// its geometry frozen as it was), `joint` and `normal` the cut end (the
        /// normal out of the piece, toward where the body was), `along` its long
        /// axis. It is given a burned cap at the cut and thrown with `velocity`.
        void addLimb(osg::ref_ptr<osg::Node> piece, const osg::Vec3f& joint, const osg::Vec3f& normal,
            const osg::Vec3f& along, float capRadius, const osg::Vec3f& velocity, const osg::Vec3f& spin);
        /// A piece sliced off a body (see slice.hpp), thrown: `piece` is drawn where
        /// it was (world frame, still, its burned faces already on it and ready to
        /// draw); it smokes from `cut`, lies down along `along`, and meets the
        /// world as a ball of `radius` round its middle.
        void addPiece(osg::ref_ptr<osg::Node> piece, const osg::Vec3f& cut, const osg::Vec3f& along, float radius,
            const osg::Vec3f& velocity, const osg::Vec3f& spin, const std::optional<GoreSlide>& slide = std::nullopt);
        /// Smoke off `cap` (a burned end on a body) for a few seconds, wherever it moves.
        void addSmokingCap(osg::Node* cap);
        /// Smoke and spitting embers off a wound at `anchor` (its Z out of the body),
        /// thinning out over `seconds`, wherever it moves.
        void addSmokingWound(osg::Node* anchor, float seconds);

        /// A piece sliced off a body that falls limp: `nodes` are its stiff parts, each drawn
        /// where it was (world frame, still, ready to draw), `parts` the points each holds,
        /// `points` and `radii` those points (see LimpBody). It smokes from its middle.
        void addLimpPiece(const std::vector<osg::ref_ptr<osg::Node>>& nodes, std::vector<LimpPart> parts,
            std::vector<osg::Vec3f> points, std::vector<float> radii, const osg::Vec3f& velocity,
            const osg::Vec3f& spin, const std::optional<GoreSlide>& slide = std::nullopt);
        /// The body of a piece that fell limp (its parts in the order of the piece's
        /// "Severed Part" nodes); null for a stiff one.
        const LimpBody* getPieceLimp(const osg::Node* piece) const;
        /// The pieces of bodies that lie in the world (see addPiece and addLimb) and
        /// have done so for `leastAge` seconds: each node places a still scene.
        std::vector<osg::ref_ptr<osg::MatrixTransform>> getPieces(float leastAge) const;
        /// Takes one of them out of the world; how fast it was going, if it was there.
        std::optional<osg::Vec3f> removePiece(const osg::Node* piece);
        /// What is built in code and put under a piece goes through this first.
        void prepare(osg::Node& node) const
        {
            if (mPrepare)
                mPrepare(node);
        }

        /// While held nothing smokes, sizzles or spits embers: it all waits, and starts at once
        /// when let go (True Balance: until time goes on).
        void setHeld(bool held);

        /// `bladeDt`: the time for the blades that cut the pieces, if theirs runs differently
        /// (how soon a new piece can be cut again); 0 or less: the same.
        void update(float dt, float bladeDt = 0.f);
        void clear();

        std::size_t getSmokeCount() const { return mParticles.getCount(); }
        std::size_t getChunkCount() const;
        std::size_t getLimbCount() const;

        static constexpr std::size_t sMaxChunks = 80;
        static constexpr std::size_t sMaxLimbs = 48; ///< a whole group, cut up in True Balance
        static constexpr std::size_t sMaxSmoking = 40;
        static constexpr float sChunkLife = 40.f; ///< seconds a chunk lies before it sinks away
        static constexpr float sLimbLife = 240.f;

    private:
        struct Debris
        {
            GoreBody mBody;
            osg::ref_ptr<osg::MatrixTransform> mNode;
            osg::ref_ptr<osg::Geometry> mGlow; ///< null for a limb (its cap glows on its own)
            osg::Vec3f mSmokeAt; ///< where its smoke comes from, in its own frame
            float mAge = 0.f;
            float mLife = 0.f;
            float mCool = 3.f; ///< seconds its glow lasts
            float mSmokeTime = 2.5f; ///< seconds it smokes
            float mSmokeAge = 0.f; ///< for how long it has
            float mBladeAge = 0.f; ///< its age for the blades that may cut it again
            std::optional<GoreSlide> mSlide; ///< still sliding off the cut
            float mSlideAge = 0.f;
            osg::Vec3f mSlideSpin; ///< the turn it falls with after that
            float mSmokeWait = 0.f;
            std::optional<osg::Vec3f> mLastSmoke; ///< where it last smoked, to fill in the path since
            float mSink = 0.f; ///< how far below its rest it has sunk at the end
            bool mLimb = false;
            std::shared_ptr<LimpBody> mLimp; ///< a piece that falls limp: its parts are placed by this
            std::vector<osg::ref_ptr<osg::MatrixTransform>> mLimpParts;
        };
        struct SmokingCap
        {
            osg::observer_ptr<osg::Node> mCap;
            float mAge = 0.f;
            float mWait = 0.f;
            float mLife = 8.f; ///< seconds it smokes
            bool mWound = false;
        };

        struct Sizzle
        {
            osg::Vec3f mWhere;
            osg::Vec3f mOut;
            float mStrength;
        };

        void add(Debris debris);
        /// Moves a piece along its cut; false once it has none (left).
        bool slide(Debris& debris, float dt);
        void emitSmoke(Debris& debris, float dt);
        float random(float low, float high);

        osg::ref_ptr<osg::Group> mParent;
        osg::ref_ptr<osg::Group> mRoot;
        std::function<void(osg::Node&)> mPrepare;
        GoreSweep mSweep;
        GorePhysics mPhysics;
        LimpPhysics mLimpPhysics;
        GoreParticles mParticles;
        std::vector<Debris> mDebris;
        std::vector<SmokingCap> mCaps;
        std::vector<Sizzle> mWaiting; ///< while held
        bool mHeld = false;
        std::mt19937 mRandom{ 0x9e3779b9u };
        unsigned mSeed = 0;
    };
}

#endif
