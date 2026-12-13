#include "jediwindsaberfx.hpp"

#include "jediwindbalance.hpp"

#include <components/debug/debuglog.hpp>
#include <components/jediwind/combat/bladeclash.hpp>
#include <components/jediwind/effects/bodymarks.hpp>
#include <components/jediwind/effects/clashflare.hpp>
#include <components/jediwind/effects/effectfile.hpp>
#include <components/jediwind/effects/effectinstance.hpp>
#include <components/jediwind/effects/effectloader.hpp>
#include <components/esm3/loadweap.hpp>
#include <components/jediwind/combat/saberstyle.hpp>
#include <components/jediwind/combat/swingmotion.hpp>
#include <components/jediwind/effects/gore.hpp>
#include <components/jediwind/saber/saberloader.hpp>
#include <components/misc/rng.hpp>
#include <components/resource/resourcesystem.hpp>
#include <components/settings/values.hpp>
#include <components/vfs/pathutil.hpp>

#include <map>

#include "../mwbase/environment.hpp"
#include "../mwbase/soundmanager.hpp"
#include "../mwbase/world.hpp"
#include "../mwphysics/collisiontype.hpp"
#include "../mwphysics/raycasting.hpp"
#include "../mwrender/animation.hpp"
#include "../mwrender/camera.hpp"
#include "../mwworld/cellref.hpp"
#include "../mwworld/class.hpp"
#include "../mwworld/datetimemanager.hpp"
#include "../mwworld/inventorystore.hpp"

#include "actorutil.hpp"
#include "creaturestats.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace MWMechanics
{
    namespace
    {
        // Jedi Academy's effects for a blade meeting a blade or a shield, and the world. (A cut
        // has Jediwind's own, see burnBody: an .efx stays behind in the air as the body moves.)
        constexpr std::string_view sBlockEffect = "effects/saber/saber_block.efx";
        constexpr std::string_view sWallEffect = "effects/sparks/spark_nosnd.efx";

        /// Burn marks: how wide (about a lit blade's glow across) and how
        /// far apart along the path of a blade dragged over a surface.
        constexpr float sMarkSize = 16.f;
        constexpr float sMarkSpacing = 3.f;
        /// A blade that left its last mark further away than this jumped
        /// (a new swing): the marks between are not filled in.
        constexpr float sMarkJoin = 60.f;
        constexpr int sMaxMarksPerFrame = 20;
        /// How far either side of a surface a filled-in mark looks for it.
        constexpr float sProbe = 4.f;
        /// Seconds between spark bursts, and between wall-hit sounds, while a blade stays in a wall.
        constexpr float sSparkInterval = 0.08f;
        constexpr float sSoundInterval = 0.4f;

        const osg::Vec3f sUp(0.f, 0.f, 1.f);

        void spawn(std::string_view path, const osg::Vec3f& where, const osg::Vec3f& axis)
        {
            if (const Jediwind::Effects::EffectFile* effect = findJediwindEffect(path))
                MWBase::Environment::get().getWorld()->spawnJediwindEffect(*effect, where, axis);
        }

        /// Jedi Academy's sound of flesh burning, for a saber's cuts.
        constexpr std::string_view sSizzleSound = "sound/player/fry.wav";
        /// A kill this long after the last cut is still that cut's (the damage is
        /// applied by Lua after the hit, at the end of the frame).
        constexpr double sKillAfterCut = 0.75;

        /// The player's time: the world's, but for True Balance, when blades are quick and bodies slow.
        double simulationTime()
        {
            return MWBase::Environment::get().getWorld()->getTimeManager()->getJediwindPlayerTime();
        }

        void playSizzle(const MWWorld::Ptr& actor, float volume, float pitch = 1.f)
        {
            const std::string sound = Jediwind::Effects::findEffectSound(
                *MWBase::Environment::get().getResourceSystem()->getVFS(), sSizzleSound);
            if (!sound.empty())
                MWBase::Environment::get().getSoundManager()->playSound3D(
                    actor, VFS::Path::Normalized(sound), volume, pitch);
        }

        /// Where a cut at `where` meets the body itself: a blade's hit is found on the
        /// actor's collision cylinder, wider than the body, so it is brought in toward
        /// the body's middle, at the same height, to about the body's own width.
        osg::Vec3f onBody(const MWWorld::Ptr& victim, const osg::Vec3f& where)
        {
            const osg::Vec3f base = victim.getRefData().getPosition().asVec3();
            osg::Vec3f flat(where.x() - base.x(), where.y() - base.y(), 0.f);
            const float reach = victim.getClass().isNpc()
                ? 9.f
                : std::max(6.f, MWBase::Environment::get().getWorld()->getHalfExtents(victim).x() * 0.6f);
            const float distance = flat.length();
            if (distance > reach)
                flat *= reach / distance;
            return osg::Vec3f(base.x() + flat.x(), base.y() + flat.y(), where.z());
        }

        float roll(float low, float high)
        {
            auto& prng = MWBase::Environment::get().getWorld()->getPrng();
            return low + (high - low) * Misc::Rng::rollClosedProbability(prng);
        }

        /// The colour of the actor's blade; a warm white for a Morrowind weapon.
        osg::Vec3f bladeColour(const MWWorld::Ptr& actor)
        {
            if (const MWRender::Animation* animation = MWBase::Environment::get().getWorld()->getAnimation(actor))
            {
                const std::vector<Jediwind::Saber::LitBlade> lit = animation->getJediwindLitBlades();
                if (!lit.empty())
                    return osg::Vec3f(lit.front().mColor.r(), lit.front().mColor.g(), lit.front().mColor.b());
            }
            return osg::Vec3f(1.f, 0.9f, 0.7f);
        }

        /// Where the two fighters' blades are closest, if that is near `where`; otherwise `where`.
        osg::Vec3f betweenBlades(const MWWorld::Ptr& first, const MWWorld::Ptr& second, const osg::Vec3f& where)
        {
            constexpr float near = 60.f;
            const MWBase::World* world = MWBase::Environment::get().getWorld();
            const MWRender::Animation* a = world->getAnimation(first);
            const MWRender::Animation* b = world->getAnimation(second);
            if (a == nullptr || b == nullptr)
                return where;
            osg::Vec3f best = where;
            float closest = near;
            for (const Jediwind::Saber::LitBlade& one : a->getJediwindLitBlades())
                for (const Jediwind::Saber::LitBlade& other : b->getJediwindLitBlades())
                {
                    osg::Vec3f onOne;
                    osg::Vec3f onOther;
                    const float apart = Jediwind::Combat::segmentDistance(
                        { one.mBase, one.mTip }, { other.mBase, other.mTip }, &onOne, &onOther);
                    const osg::Vec3f middle = (onOne + onOther) * 0.5f;
                    if (apart < closest && (middle - where).length() < near)
                    {
                        closest = apart;
                        best = middle;
                    }
                }
            return best;
        }

        /// The flare over a clash, unless the world hides it from the camera or it is too far off.
        void spawnFlare(const osg::Vec3f& where, const osg::Vec3f& colour, float strength, float life,
            Jediwind::Effects::FlareKind kind)
        {
            MWBase::World* world = MWBase::Environment::get().getWorld();
            strength *= Settings::jediwind().mClashFlareStrength;
            const osg::Vec3f eye(world->getCamera()->getPosition());
            strength *= Jediwind::Effects::flareDistanceFade((where - eye).length());
            if (strength <= 0.01f)
                return;
            constexpr int mask = MWPhysics::CollisionType_World | MWPhysics::CollisionType_HeightMap
                | MWPhysics::CollisionType_Door;
            if (world->getRayCasting()->castRay(eye, where, mask).mHit)
                return;
            world->spawnJediwindFlare(where, colour, strength, life, kind);
        }

        const Jediwind::Effects::EffectFile& clashEffect()
        {
            // Jedi Academy's saber_clash.efx from the mounted archives (a mod archive's copy wins),
            // or the built-in flash and sparks when none is found.
            static const Jediwind::Effects::EffectFile effect = [] {
                const Jediwind::Effects::EffectFile* loaded = findJediwindEffect(Jediwind::Effects::sSaberClashEffect);
                return loaded != nullptr ? *loaded : Jediwind::Effects::builtinClashEffect();
            }();
            return effect;
        }

        /// Across a blade pointing along `axis`, round a body it meets facing `out`.
        osg::Vec3f sweepOf(const osg::Vec3f& axis, const osg::Vec3f& out)
        {
            osg::Vec3f along = axis ^ out;
            if (along.normalize() < 1e-3f)
                along = axis;
            return along;
        }

        /// What a lit blade does to the body it burns into: plasma bursts out of the
        /// cut where it meets the body as drawn, lighting what is around it, and a wound
        /// is left there that glows, sizzles and smokes. Returns the place on the body.
        osg::Vec3f burnBody(const MWWorld::Ptr& victim, const osg::Vec3f& where, const osg::Vec3f& out,
            const osg::Vec3f& along, const osg::Vec3f& colour)
        {
            using namespace Jediwind::Effects;
            MWBase::World* world = MWBase::Environment::get().getWorld();
            const bool wounds = Settings::jediwind().mSaberBodyMarks;
            MWRender::Animation* body = world->getAnimation(victim);
            std::optional<MWRender::Animation::JediwindCut> cut;
            if (body != nullptr)
                cut = body->cutJediwindBody(where, along, wounds);
            const osg::Vec3f at = cut ? cut->mPoint : onBody(victim, where);
            const osg::Vec3f normal = cut ? cut->mNormal : out;
            const CutSurface surface = cut ? cut->mSurface : CutSurface::Flesh;
            const bool armor = surface == CutSurface::Armor;
            Log(Debug::Verbose) << "Jediwind: " << victim.getCellRef().getRefId().toDebugString() << " is burned at "
                                << at.x() << " " << at.y() << " " << at.z() << " on "
                                << (armor                              ? "armour"
                                           : surface == CutSurface::Cloth ? "cloth"
                                                                          : "flesh")
                                << (!cut ? ", no surface found" : cut->mWound != nullptr ? ", wounded" : "") << ", "
                                << (at - where).length() << " from the contact";

            world->spawnJediwindEffect(saberCutPlasmaEffect(surface, colour), at + normal * 1.5f, normal);
            world->spawnJediwindEffect(saberCutSparksEffect(surface), at + normal * 2.f, sUp);
            const osg::Vec3f heat = armor ? osg::Vec3f(1.f, 0.86f, 0.66f) : osg::Vec3f(1.f, 0.6f, 0.28f);
            const osg::Vec3f light = heat * 0.75f + colour * 0.25f;
            world->spawnJediwindFlash(
                at + normal * 8.f, osg::Vec4f(light * (armor ? 2.6f : 2.f), 1.f), armor ? 240.f : 190.f, 0.2f);
            // The player's own eyes are spared: a flare on their own body would fill the view.
            if (body != nullptr && !body->isJediwindFirstPerson())
                spawnFlare(at + normal * 2.f, light, armor ? 0.8f : 0.62f, armor ? 0.24f : 0.2f, FlareKind::Burst);

            if (cut && cut->mWound != nullptr)
                world->getJediwindGore().addSmokingWound(
                    cut->mWound.get(), bodyMarkTiming(surface).mGlow * (armor ? 0.7f : 1.2f));
            if (wounds)
            {
                // The hiss of the cut, and a low, slow one under it as the wound cools.
                playSizzle(victim, 0.7f, 1.f);
                playSizzle(victim, 0.45f, 0.55f);
            }
            return at;
        }
    }

    const Jediwind::Effects::EffectFile* findJediwindEffect(std::string_view path)
    {
        static std::map<std::string, std::optional<Jediwind::Effects::EffectFile>, std::less<>> cache;
        auto it = cache.find(path);
        if (it == cache.end())
        {
            std::optional<Jediwind::Effects::EffectFile> loaded = Jediwind::Effects::loadEffectFile(
                *MWBase::Environment::get().getResourceSystem()->getVFS(), path);
            if (!loaded)
                Log(Debug::Info) << "Jediwind: no " << path << ", its effect is left out";
            it = cache.emplace(std::string(path), std::move(loaded)).first;
        }
        return it->second ? &*it->second : nullptr;
    }

    void playJediwindSaberSound(const MWWorld::Ptr& actor, std::string_view stem, int count)
    {
        auto& prng = MWBase::Environment::get().getWorld()->getPrng();
        const std::string name = "sound/weapons/saber/" + std::string(stem)
            + std::to_string(1 + Misc::Rng::rollDice(std::max(count, 1), prng)) + ".wav";
        const std::string sound
            = Jediwind::Effects::findEffectSound(*MWBase::Environment::get().getResourceSystem()->getVFS(), name);
        if (!sound.empty())
            MWBase::Environment::get().getSoundManager()->playSound3D(actor, VFS::Path::Normalized(sound), 1.f, 1.f);
    }

    bool hasJediwindLitBlade(const MWWorld::Ptr& actor)
    {
        const MWRender::Animation* animation = MWBase::Environment::get().getWorld()->getAnimation(actor);
        return animation != nullptr && !animation->getJediwindLitBlades().empty();
    }

    namespace
    {
        bool isSingleBladedSaber(const MWWorld::ConstPtr& item)
        {
            if (item.getType() != ESM::Weapon::sRecordId)
                return false;
            const ESM::Weapon* weapon = item.get<ESM::Weapon>()->mBase;
            return Jediwind::Combat::isSingleBladeStyle(Jediwind::Combat::styleForWeaponType(weapon->mData.mType))
                && Jediwind::Saber::isSaberModel(weapon->mModel);
        }
    }

    MWWorld::Ptr jediwindOffhandSaber(const MWWorld::Ptr& actor)
    {
        if (actor.isEmpty() || !actor.getClass().isNpc() || !actor.getClass().hasInventoryStore(actor))
            return {};
        const ESM::RefId& chosen = actor.getClass().getCreatureStats(actor).getJediwindCombat().mOffhandSaber;
        if (chosen.empty())
            return {};
        MWWorld::InventoryStore& inv = actor.getClass().getInventoryStore(actor);
        const MWWorld::ContainerStoreIterator held = inv.getSlot(MWWorld::InventoryStore::Slot_CarriedRight);
        if (held == inv.end() || !isSingleBladedSaber(*held))
            return {};
        if (inv.getSlot(MWWorld::InventoryStore::Slot_CarriedLeft) != inv.end())
            return {};
        MWWorld::Ptr other;
        for (MWWorld::ContainerStoreIterator it = inv.begin(MWWorld::ContainerStore::Type_Weapon); it != inv.end(); ++it)
        {
            if (it->getCellRef().getCount() <= 0 || !isSingleBladedSaber(*it))
                continue;
            // The saber in the weapon hand is not also in the other, unless the stack holds a second.
            if (it == held && it->getCellRef().getCount() < 2)
                continue;
            if (it->getCellRef().getRefId() == chosen)
                return *it;
            if (other.isEmpty())
                other = *it;
        }
        // The chosen saber has gone to the weapon hand (the two were swapped): the other one takes its place.
        return other;
    }

    void jediwindBladeImpact(const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim, const osg::Vec3f& where,
        JediwindBladeImpact impact)
    {
        if (!hasJediwindLitBlade(attacker))
            return;
        // The effect points out of the body, from its middle to the hit.
        MWBase::World* world = MWBase::Environment::get().getWorld();
        osg::Vec3f middle = victim.getRefData().getPosition().asVec3();
        middle.z() += world->getHalfExtents(victim).z();
        osg::Vec3f out = where - middle;
        if (out.normalize() == 0.f)
            out = sUp;
        switch (impact)
        {
            case JediwindBladeImpact::Cut:
            {
                // Across the blade, round the body: the way the cut runs.
                const std::vector<Jediwind::Saber::LitBlade> blades
                    = world->getAnimation(attacker)->getJediwindLitBlades();
                const osg::Vec3f swing = sweepOf(blades.front().mTip - blades.front().mBase, out);
                const osg::Vec3f burned = burnBody(victim, where, out, swing, bladeColour(attacker));
                playJediwindSaberSound(victim, "saberhit", 3);

                // Kept for saber gore, should this cut kill.
                JediwindCombatState& combat = victim.getClass().getCreatureStats(victim).getJediwindCombat();
                const osg::Vec3f flesh = onBody(victim, where);
                for (int i = 0; i < 3; ++i)
                {
                    combat.mLastCutAt[i] = flesh[i];
                    combat.mLastCutOut[i] = out[i];
                    combat.mLastCutSwing[i] = swing[i];
                }
                combat.mLastCutTime = simulationTime();

                const JediwindGoreOptions& gore = jediwindGoreOptions();
                if (gore.mEnabled)
                {
                    // Every cut burns: a sizzle, and now and then a scrap thrown off.
                    world->getJediwindGore().addSizzle(burned, out, 1.f);
                    if (gore.mChunks > 0.f && roll(0.f, 1.f) < 0.5f * std::min(gore.mChunks, 2.f))
                        world->getJediwindGore().addChunks(burned, out, swing, 1, 0.6f);
                    if (!Settings::jediwind().mSaberBodyMarks) // otherwise the wound sizzles
                        playSizzle(victim, 0.6f);
                }
                break;
            }
            case JediwindBladeImpact::Blocked:
                spawn(sBlockEffect, where, out);
                playJediwindSaberSound(victim, "saberblock", 9);
                break;
            case JediwindBladeImpact::Parried:
                // The parry plays its own block sound.
                if (hasJediwindLitBlade(victim))
                    spawnJediwindClash(betweenBlades(attacker, victim, where), attacker, victim, 0.8f);
                else
                    spawn(sBlockEffect, where, out);
                break;
        }
    }

    void jediwindThrownSaberImpact(const MWWorld::Ptr& victim, const osg::Vec3f& where, const osg::Vec3f& path)
    {
        osg::Vec3f out = where - victim.getRefData().getPosition().asVec3();
        out.z() = 0.f;
        if (out.normalize() == 0.f)
            out = -path;
        // It spins flat, so the cut runs level round the body.
        burnBody(victim, where, out, sweepOf(sUp, out), osg::Vec3f(1.f, 0.9f, 0.7f));
        playJediwindSaberSound(victim, "saberhit", 3);
    }

    void jediwindBodyCut(
        const MWWorld::Ptr& attacker, const MWWorld::Ptr& body, const osg::Vec3f& where, const osg::Vec3f& middle)
    {
        if (!hasJediwindLitBlade(attacker))
            return;
        osg::Vec3f out = where - middle;
        if (out.normalize() == 0.f)
            out = sUp;
        const std::vector<Jediwind::Saber::LitBlade> blades
            = MWBase::Environment::get().getWorld()->getAnimation(attacker)->getJediwindLitBlades();
        burnBody(body, where, out, sweepOf(blades.front().mTip - blades.front().mBase, out), bladeColour(attacker));
        playJediwindSaberSound(body, "saberhit", 3);
    }

    void debugJediwindCut(const MWWorld::Ptr& victim)
    {
        MWBase::World* world = MWBase::Environment::get().getWorld();
        const osg::Vec3f base = victim.getRefData().getPosition().asVec3();
        osg::Vec3f out = osg::Vec3f(world->getCamera()->getPosition()) - base;
        out.z() = 0.f;
        if (out.normalize() == 0.f)
            return;
        const osg::Vec3f across = out ^ sUp;
        out = out + across * roll(-0.9f, 0.9f);
        out.normalize();
        const osg::Vec3f half = world->getHalfExtents(victim);
        const osg::Vec3f where = base + out * half.x() + sUp * (half.z() * 2.f * roll(0.15f, 0.92f));
        const osg::Vec3f blade = sUp * roll(-1.f, 1.f) + across * roll(-1.f, 1.f);
        burnBody(victim, where, out, sweepOf(blade, out), osg::Vec3f(0.2f, 1.f, 0.3f));
    }

    void spawnJediwindClash(
        const osg::Vec3f& where, const MWWorld::Ptr& first, const MWWorld::Ptr& second, float strength)
    {
        MWBase::World* world = MWBase::Environment::get().getWorld();
        const osg::Vec3f colourA = bladeColour(first);
        const osg::Vec3f colourB = bladeColour(second);
        world->spawnJediwindEffect(clashEffect(), where, sUp);
        world->spawnJediwindEffect(Jediwind::Effects::cinematicClashEffect(colourA, colourB, strength), where, sUp);
        const osg::Vec3f mix = (colourA + colourB) * 0.5f * 0.6f + osg::Vec3f(1.f, 0.95f, 0.85f) * 0.4f;
        world->spawnJediwindFlash(where, osg::Vec4f(mix * (2.5f * strength), 1.f), 260.f * strength, 0.22f);
        spawnFlare(where, mix, strength, 0.18f, Jediwind::Effects::FlareKind::Burst);
    }

    void spawnJediwindLockGlow(
        const osg::Vec3f& where, const MWWorld::Ptr& first, const MWWorld::Ptr& second, float interval)
    {
        MWBase::World* world = MWBase::Environment::get().getWorld();
        const osg::Vec3f mix
            = (bladeColour(first) + bladeColour(second)) * 0.5f * 0.6f + osg::Vec3f(1.f, 0.95f, 0.85f) * 0.4f;
        world->spawnJediwindEffect(Jediwind::Effects::lockSparksEffect(mix), where, sUp);
        world->spawnJediwindFlash(where, osg::Vec4f(mix * 1.6f, 1.f), 240.f, interval * 3.f);
        spawnFlare(where, mix, roll(0.75f, 0.9f), interval * 2.f, Jediwind::Effects::FlareKind::Glow);
    }

    void playJediwindClashSound(const MWWorld::Ptr& actor)
    {
        auto& prng = MWBase::Environment::get().getWorld()->getPrng();
        std::string name = Jediwind::Effects::pickSound(clashEffect(), Misc::Rng::rollProbability(prng));
        if (name.empty())
            name = "sound/weapons/saber/saberbounce" + std::to_string(1 + Misc::Rng::rollDice(3, prng)) + ".wav";
        const std::string sound
            = Jediwind::Effects::findEffectSound(*MWBase::Environment::get().getResourceSystem()->getVFS(), name);
        if (!sound.empty())
            MWBase::Environment::get().getSoundManager()->playSound3D(actor, VFS::Path::Normalized(sound), 1.f, 1.f);
    }

    JediwindGoreOptions& jediwindGoreOptions()
    {
        static JediwindGoreOptions options;
        return options;
    }

    void jediwindSaberKill(const MWWorld::Ptr& victim, const MWWorld::Ptr& attacker)
    {
        const JediwindGoreOptions& options = jediwindGoreOptions();
        if (!options.mEnabled || victim.isEmpty())
            return;
        JediwindCombatState& combat = victim.getClass().getCreatureStats(victim).getJediwindCombat();
        const double cutTime = combat.mLastCutTime;
        combat.mLastCutTime = -1.0;
        if (cutTime < 0.0 || simulationTime() - cutTime > sKillAfterCut)
        {
            Log(Debug::Verbose) << "Jediwind: " << victim.getCellRef().getRefId() << " dies, not of a saber cut ("
                                << (cutTime < 0.0 ? -1.0 : simulationTime() - cutTime) << " s after one)";
            return;
        }
        const osg::Vec3f where(combat.mLastCutAt[0], combat.mLastCutAt[1], combat.mLastCutAt[2]);
        const osg::Vec3f out(combat.mLastCutOut[0], combat.mLastCutOut[1], combat.mLastCutOut[2]);
        const osg::Vec3f swing(combat.mLastCutSwing[0], combat.mLastCutSwing[1], combat.mLastCutSwing[2]);

        MWBase::World* world = MWBase::Environment::get().getWorld();
        Jediwind::Effects::GoreSystem& gore = world->getJediwindGore();
        const int chunks = static_cast<int>(std::lround(roll(6.f, 10.f) * std::max(options.mChunks, 0.f)));
        if (chunks > 0)
            gore.addChunks(where, out, swing, chunks, 1.f);
        gore.addSizzle(where, out, 2.5f);
        playSizzle(victim, 1.f);

        Log(Debug::Verbose) << "Jediwind: " << victim.getCellRef().getRefId() << " dies of a saber cut at " << where.x() << " " << where.y() << " " << where.z()
                            << ", " << chunks << " chunks";
        // By chance, the body is cut where the blade's swing goes through it.
        // JEDIWIND_DISMEMBER_CHANCE overrides the setting for testing.
        static const char* const chanceOverride = std::getenv("JEDIWIND_DISMEMBER_CHANCE");
        const float chance = chanceOverride != nullptr ? std::strtof(chanceOverride, nullptr)
            : jediwindBalanceOf(attacker)              ? 1.1f // True Balance always cuts apart
                                                       : options.mDismemberChance;
        if (attacker.isEmpty() || roll(0.f, 1.f) >= chance)
            return;
        jediwindRequestSlice(victim, attacker, cutTime);
    }

    namespace
    {
        /// How long after a blade went into a body its swing is taken to be through it (simulation
        /// seconds), how long before the strike the swing may have begun, and how near the body's
        /// middle the blade must pass for its plane there to count.
        constexpr double sSwingThrough = 0.1;
        /// A swing is followed no longer than this after the blade went in.
        constexpr double sSwingLongest = 0.5;
        /// A blade this near one of the body's bones is at the body.
        constexpr float sAtBody = 14.f;
        /// A blade's path is sampled no closer together than this (seconds).
        constexpr double sPathStep = 0.008;
        constexpr double sSwingBefore = 0.3;
        constexpr float sBodyReach = 75.f;
        /// A blade's path is kept this long.
        constexpr double sPathKept = 1.0;
        /// A body keeps at most this many cuts.
        constexpr std::size_t sMostBodyCuts = 6;

        struct PendingSlice
        {
            MWWorld::SafePtr mVictim;
            const void* mAttacker = nullptr;
            double mStruck = 0.0;
            double mDue = 0.0;
            MWRender::JediwindBodyCutter::Pose mPose;
            osg::Vec3f mMiddle;
            /// Where its bones were when struck.
            std::vector<osg::Vec3f> mBones;
            /// Up to when each of the attacker's blades' paths has been tried.
            std::map<std::size_t, double> mTried;
            std::string mWhy;
        };
        std::vector<PendingSlice>& pendingSlices()
        {
            static std::vector<PendingSlice> pending;
            return pending;
        }

        /// The cut a swing that only reached the edge of a body would have made had it gone on through: the
        /// blade as it was when it struck, the way it was going, across the body's middle or a little above or below.
        std::optional<Jediwind::Effects::SweptCut> carriedThrough(
            const std::deque<Jediwind::Effects::BladeSample>& path, const PendingSlice& slice)
        {
            if (path.size() < 2)
                return std::nullopt;
            auto struck = std::min_element(std::next(path.begin()), path.end(),
                [&](const auto& a, const auto& b) {
                    return std::abs(a.mTime - slice.mStruck) < std::abs(b.mTime - slice.mStruck);
                });
            const auto before = std::prev(struck);
            osg::Vec3f along = struck->mTip - struck->mBase;
            if (along.normalize() < 1e-3f)
                return std::nullopt;
            osg::Vec3f across = struck->mTip - before->mTip;
            across -= along * (across * along);
            if (across.normalize() < 1e-3f)
                return std::nullopt;
            const osg::Vec3f through = slice.mMiddle + sUp * roll(-10.f, 14.f);
            std::vector<Jediwind::Effects::BladeSample> swing;
            constexpr int steps = 8;
            for (int i = -steps; i <= steps; ++i)
            {
                const osg::Vec3f at = through + across * (sBodyReach * static_cast<float>(i) / steps);
                swing.push_back({ at - along * sBodyReach, at + along * sBodyReach,
                    struck->mTime + static_cast<double>(i) * sPathStep });
            }
            return Jediwind::Effects::fitSweptCut(swing, slice.mMiddle, sBodyReach);
        }

        /// A piece goes into the world: limp if it has parts, as one stiff thing otherwise.
        void throwPiece(Jediwind::Effects::GoreSystem& gore, const MWRender::JediwindSlicedPiece& piece,
            const osg::Vec3f& centre, float size, const osg::Vec3f& velocity, const osg::Vec3f& spin,
            const std::optional<Jediwind::Effects::GoreSlide>& slide)
        {
            MWRender::JediwindLimpPiece limp = MWRender::makeJediwindLimpPiece(piece);
            if (!limp.mNodes.empty())
                gore.addLimpPiece(limp.mNodes, std::move(limp.mParts), std::move(limp.mPoints), std::move(limp.mRadii),
                    velocity, spin, slide);
            else
                gore.addPiece(piece.mNode, piece.mCut, centre - piece.mCut, std::clamp(size * 0.3f, 3.f, 14.f), velocity,
                    spin, slide);
        }

        /// True Balance: a piece is not thrown, it slides off along the cut. World seconds that takes.
        constexpr float sSlideLeast = 0.75f;
        constexpr float sSlideMost = 1.1f;
        std::optional<Jediwind::Effects::GoreSlide> slideOff(
            const MWRender::JediwindSlicedPiece& piece, const Jediwind::Effects::SweptCut& cut)
        {
            if (!jediwindBalanceActive())
                return std::nullopt;
            return Jediwind::Effects::GoreSlide{ Jediwind::Effects::slideDirection(piece.mOut, cut.mDirection),
                roll(sSlideLeast, sSlideMost) };
        }

        /// The pieces fly: the way the blade went, away from the cut and up; large ones barely.
        void throwPieces(const MWWorld::Ptr& victim, MWRender::JediwindSlicedBody& sliced,
            const Jediwind::Effects::SweptCut& cut)
        {
            MWBase::World* world = MWBase::Environment::get().getWorld();
            Jediwind::Effects::GoreSystem& gore = world->getJediwindGore();
            for (MWRender::JediwindSlicedPiece& piece : sliced.mPieces)
            {
                const osg::BoundingSphere bound = piece.mNode->getBound();
                if (!bound.valid())
                    continue;
                const osg::Vec3f centre(bound.center());
                if (piece.mCutRadius <= 0.f)
                {
                    piece.mCut = centre;
                    piece.mOut = sUp;
                }
                const float size = bound.radius();
                const float large = std::clamp((size - 15.f) / 35.f, 0.f, 1.f);
                const float lively = 1.f - 0.65f * large;
                const osg::Vec3f velocity = cut.mDirection * (roll(70.f, 150.f) * lively)
                    + piece.mOut * roll(15.f, 45.f) + sUp * (roll(60.f, 150.f) * lively);
                const osg::Vec3f spin = osg::Vec3f(roll(-1.f, 1.f), roll(-1.f, 1.f), roll(-1.f, 1.f))
                    * (roll(2.f, 7.f) * (1.f - 0.8f * large));
                throwPiece(gore, piece, centre, size, velocity, spin, slideOff(piece, cut));
                gore.addSizzle(piece.mCut, -piece.mOut, 1.5f);
            }
            for (const osg::ref_ptr<osg::Node>& end : sliced.mEnds)
                gore.addSmokingCap(end.get());
            gore.addSizzle(sliced.mAt, cut.mDirection, 2.5f);
            playSizzle(victim, 1.f);
            playSizzle(victim, 0.6f, 0.6f);
        }
    }

    void jediwindRequestSlice(const MWWorld::Ptr& victim, const MWWorld::Ptr& attacker, double struck)
    {
        if (!jediwindGoreOptions().mEnabled || victim.isEmpty() || attacker.isEmpty() || victim == getPlayer()
            || !victim.getClass().isActor())
            return;
        JediwindCombatState& combat = victim.getClass().getCreatureStats(victim).getJediwindCombat();
        if (combat.mSlicePending || combat.mBodyCuts.size() >= sMostBodyCuts)
            return;
        MWRender::Animation* body = MWBase::Environment::get().getWorld()->getAnimation(victim);
        if (body == nullptr)
            return;
        PendingSlice pending;
        pending.mPose = body->getJediwindBonePose();
        if (pending.mPose.empty())
            return;
        for (const auto& [name, bone] : pending.mPose)
        {
            pending.mBones.push_back(osg::Vec3f(bone.getTrans()));
            pending.mMiddle += pending.mBones.back();
        }
        pending.mMiddle /= static_cast<float>(pending.mPose.size());
        pending.mVictim = MWWorld::SafePtr(victim);
        pending.mAttacker = attacker.mRef;
        pending.mStruck = struck;
        pending.mDue = std::max(struck + sSwingThrough, simulationTime() + 0.05);
        combat.mSlicePending = true;
        pendingSlices().push_back(std::move(pending));
    }

    void JediwindSaberContact::slicePieces()
    {
        // What has been cut off a body can be cut again: a lit blade that passes clean through a
        // piece lying in the world leaves two.
        constexpr float sLeastAge = 0.35f; // a new piece is not cut again by the swing that made it
        constexpr float sLeastSize = 4.f;
        constexpr double sLooksBack = 0.35;
        if (!jediwindGoreOptions().mEnabled || mBlades.empty())
            return;
        MWBase::World* world = MWBase::Environment::get().getWorld();
        Jediwind::Effects::GoreSystem& gore = world->getJediwindGore();
        const std::vector<osg::ref_ptr<osg::MatrixTransform>> pieces = gore.getPieces(sLeastAge);
        // Up to when each piece's blades have been tried, so a stretch is tried once.
        static std::map<std::pair<const osg::Node*, std::pair<const void*, std::size_t>>, double> tried;
        if (pieces.empty())
        {
            tried.clear();
            return;
        }
        std::erase_if(tried, [&](const auto& entry) {
            return std::none_of(pieces.begin(), pieces.end(),
                [&](const osg::ref_ptr<osg::MatrixTransform>& piece) { return piece.get() == entry.first.first; });
        });
        const double now = simulationTime();
        static unsigned seed = 7000;
        for (const osg::ref_ptr<osg::MatrixTransform>& piece : pieces)
        {
            const osg::BoundingSphere bound = piece->getBound();
            if (!bound.valid() || bound.radius() < sLeastSize)
                continue;
            const osg::Vec3f centre(bound.center());
            const float near = std::max(bound.radius() * 0.6f, 4.f);
            bool cutThrough = false;
            for (const auto& [key, blade] : mBlades)
            {
                if (cutThrough)
                    break;
                std::vector<Jediwind::Effects::BladeSample> path;
                for (const Jediwind::Effects::BladeSample& sample : blade.mPath)
                    if (sample.mTime >= now - sLooksBack)
                        path.push_back(sample);
                if (path.size() < 3)
                    continue;
                // Still in it: the stretch is not over.
                if (Jediwind::Effects::bladeDistance(path.back(), centre) < bound.radius())
                    continue;
                double& upTo = tried[{ piece.get(), key }];
                for (const Jediwind::Effects::SweptStretch& stretch : Jediwind::Effects::sweptStretches(path))
                {
                    if (path[stretch.mLast].mTime <= upTo)
                        continue;
                    upTo = path[stretch.mLast].mTime;
                    const std::vector<Jediwind::Effects::BladeSample> part(
                        path.begin() + static_cast<std::ptrdiff_t>(stretch.mFirst),
                        path.begin() + static_cast<std::ptrdiff_t>(stretch.mLast) + 1);
                    if (std::none_of(part.begin(), part.end(), [&](const Jediwind::Effects::BladeSample& sample) {
                            return Jediwind::Effects::bladeDistance(sample, centre) < near;
                        }))
                        continue;
                    const std::optional<Jediwind::Effects::SweptCut> cut
                        = Jediwind::Effects::fitSweptCut(part, centre, bound.radius() + 10.f);
                    if (!cut || std::abs(cut->distance(centre)) > bound.radius() * 0.85f)
                        continue;
                    std::vector<MWRender::JediwindSlicedPiece> halves = MWRender::sliceJediwindPiece(
                        *piece, *cut, gore.getPieceLimp(piece.get()), [&](osg::Node& node) { gore.prepare(node); }, seed += 64);
                    if (halves.empty())
                        continue;
                    const osg::Vec3f was = gore.removePiece(piece.get()).value_or(osg::Vec3f());
                    for (MWRender::JediwindSlicedPiece& half : halves)
                    {
                        const osg::BoundingSphere halfBound = half.mNode->getBound();
                        if (!halfBound.valid())
                            continue;
                        const osg::Vec3f middle(halfBound.center());
                        if (half.mCutRadius <= 0.f)
                            half.mCut = middle;
                        const osg::Vec3f velocity = was + half.mOut * roll(20.f, 45.f)
                            + cut->mDirection * roll(25.f, 60.f) + sUp * roll(30.f, 70.f);
                        const osg::Vec3f spin
                            = osg::Vec3f(roll(-1.f, 1.f), roll(-1.f, 1.f), roll(-1.f, 1.f)) * roll(1.f, 4.f);
                        throwPiece(gore, half, middle, halfBound.radius(), velocity, spin, slideOff(half, *cut));
                        gore.addSizzle(half.mCut, -half.mOut, 1.2f);
                    }
                    const std::string sound = Jediwind::Effects::findEffectSound(
                        *MWBase::Environment::get().getResourceSystem()->getVFS(), sSizzleSound);
                    if (!sound.empty())
                        MWBase::Environment::get().getSoundManager()->playSound3D(
                            centre, VFS::Path::Normalized(sound), 0.8f, 1.f);
                    Log(Debug::Verbose) << "Jediwind: a severed piece is cut in two, plane " << cut->mNormal.x() << " "
                                        << cut->mNormal.y() << " " << cut->mNormal.z();
                    cutThrough = true;
                    break;
                }
            }
        }
    }

    void JediwindSaberContact::sliceBodies()
    {
        std::vector<PendingSlice>& pending = pendingSlices();
        if (pending.empty())
            return;
        const double now = simulationTime();
        MWBase::World* world = MWBase::Environment::get().getWorld();
        for (auto it = pending.begin(); it != pending.end();)
        {
            // A game loaded since leaves times ahead of now.
            if (now < it->mDue && it->mDue - now < 5.0)
            {
                ++it;
                continue;
            }
            const MWWorld::Ptr victim = it->mVictim.ptrOrEmpty();
            MWRender::Animation* body
                = victim.isEmpty() || !victim.getClass().isActor() ? nullptr : world->getAnimation(victim);
            if (body == nullptr || now < it->mDue)
            {
                if (!victim.isEmpty() && victim.getClass().isActor())
                    victim.getClass().getCreatureStats(victim).getJediwindCombat().mSlicePending = false;
                it = pending.erase(it);
                continue;
            }
            JediwindCombatState& combat = victim.getClass().getCreatureStats(victim).getJediwindCombat();
            PendingSlice& slice = *it;

            // The blade is followed from before it went in until it has gone on long enough. Its path
            // bends (out of the wind-up, through the body, back): each stretch it kept to one plane is
            // tried once it is over, and the first that goes clean through something is the cut.
            const bool timeUp = now >= slice.mStruck + sSwingLongest;
            const auto atBody = [&](const Jediwind::Effects::BladeSample& sample) {
                return std::any_of(slice.mBones.begin(), slice.mBones.end(), [&](const osg::Vec3f& bone) {
                    return Jediwind::Effects::bladeDistance(sample, bone) < sAtBody;
                });
            };
            const auto make = [&](const Jediwind::Effects::SweptCut& cut) {
                std::string whyNot;
                // In True Balance a blade that got part of the way through goes all the way.
                Jediwind::Effects::SliceRules rules;
                if (jediwindBalanceActive())
                    rules.mCoverShare = 0.2f;
                std::optional<MWRender::JediwindSlicedBody> sliced
                    = body->sliceJediwindBody(cut, slice.mPose, &whyNot, rules);
                if (!sliced)
                {
                    slice.mWhy = whyNot;
                    return false;
                }
                combat.mBodyCuts.push_back(sliced->mCut);
                Log(Debug::Verbose) << "Jediwind: " << victim.getCellRef().getRefId() << " is cut " << sliced->mWhat
                                    << " into " << sliced->mPieces.size() + 1 << ", plane " << cut.mNormal.x() << " "
                                    << cut.mNormal.y() << " " << cut.mNormal.z() << ", " << now - slice.mStruck
                                    << " s after the blade went in";
                // A hand that is gone holds no lit blade.
                if (std::any_of(sliced->mPieces.begin(), sliced->mPieces.end(),
                        [](const MWRender::JediwindSlicedPiece& piece) { return piece.mTookGear; }))
                    body->setJediwindSaberLit(false);
                throwPieces(victim, *sliced, cut);
                if (jediwindBalanceActive())
                    combat.mBalanceHold = sSlideMost;
                return true;
            };
            bool followed = false;
            bool cutThrough = false;
            for (const auto& [key, blade] : mBlades)
            {
                if (key.first != slice.mAttacker || cutThrough)
                    continue;
                std::vector<Jediwind::Effects::BladeSample> path;
                for (const Jediwind::Effects::BladeSample& sample : blade.mPath)
                    if (sample.mTime >= slice.mStruck - sSwingBefore)
                        path.push_back(sample);
                if (path.size() < 2)
                    continue;
                followed = true;
                double& tried = slice.mTried[key.second];
                const std::vector<Jediwind::Effects::SweptStretch> stretches = Jediwind::Effects::sweptStretches(path);
                for (std::size_t k = 0; k < stretches.size() && !cutThrough; ++k)
                {
                    const Jediwind::Effects::SweptStretch& stretch = stretches[k];
                    if (path[stretch.mLast].mTime <= tried)
                        continue;
                    // The last stretch may still be going through the body.
                    if (k + 1 == stretches.size() && !timeUp && atBody(path.back()))
                        break;
                    tried = path[stretch.mLast].mTime;
                    // Over before the blade went in: it was not in the body then.
                    if (tried < slice.mStruck - 0.02)
                        continue;
                    const std::vector<Jediwind::Effects::BladeSample> part(
                        path.begin() + static_cast<std::ptrdiff_t>(stretch.mFirst),
                        path.begin() + static_cast<std::ptrdiff_t>(stretch.mLast) + 1);
                    if (std::none_of(part.begin(), part.end(), atBody))
                        continue;
                    const std::optional<Jediwind::Effects::SweptCut> cut
                        = Jediwind::Effects::fitSweptCut(part, slice.mMiddle, sBodyReach);
                    static const bool debug = std::getenv("JEDIWIND_DEBUG_SLICE") != nullptr;
                    if (debug)
                    {
                        Log(Debug::Info) << "Jediwind slice: stretch " << k << " of " << stretches.size() << ", "
                                         << part.size() << " samples from " << part.front().mTime - slice.mStruck
                                         << " to " << part.back().mTime - slice.mStruck << " s, "
                                         << (cut ? "a plane" : "no plane") << ", now " << now - slice.mStruck << " s";
                        for (std::size_t i = 0; i < part.size(); i += std::max<std::size_t>(1, part.size() / 8))
                            Log(Debug::Info) << "Jediwind slice:   " << part[i].mTime - slice.mStruck << " base "
                                             << part[i].mBase.x() << " " << part[i].mBase.y() << " " << part[i].mBase.z()
                                             << " tip " << part[i].mTip.x() << " " << part[i].mTip.y() << " "
                                             << part[i].mTip.z();
                    }
                    if (!cut)
                    {
                        if (slice.mWhy.empty())
                            slice.mWhy = "the blade swept no plane through it";
                        continue;
                    }
                    cutThrough = make(*cut);
                }
            }
            if (!cutThrough && followed && !timeUp)
            {
                ++it;
                continue;
            }
            if (!cutThrough && jediwindBalanceActive())
                for (const auto& [key, blade] : mBlades)
                    if (key.first == slice.mAttacker && !cutThrough)
                        if (const auto cut = carriedThrough(blade.mPath, slice))
                            cutThrough = make(*cut);
            if (!cutThrough)
                Log(Debug::Verbose) << "Jediwind: " << victim.getCellRef().getRefId() << " is not cut apart: "
                                    << (!followed ? "its killer's blade was not followed"
                                            : slice.mWhy.empty() ? "the blade did not go through it" : slice.mWhy);
            combat.mSlicePending = false;
            it = pending.erase(it);
        }
    }

    std::optional<JediwindSaberContact::WallKnock> JediwindSaberContact::update(
        const MWWorld::Ptr& actor, const std::vector<Jediwind::Saber::LitBlade>& blades, float duration)
    {
        MWBase::World* world = MWBase::Environment::get().getWorld();
        const bool trails = Settings::jediwind().mSaberTrails;
        const bool marks = Settings::jediwind().mSaberWallMarks;
        const bool knocks = Settings::jediwind().mBladeContact > 0.f;
        std::optional<WallKnock> hardest;
        for (std::size_t i = 0; i < blades.size(); ++i)
        {
            const Jediwind::Saber::LitBlade& lit = blades[i];
            if (trails)
                world->sampleJediwindSaberTrail(actor.mRef, i, lit);

            Blade& blade = mBlades[{ actor.mRef, i }];
            blade.mSeen = true;
            // Where it has been: a body it kills is cut along its path.
            const double now = simulationTime();
            if (blade.mPath.empty() || now - blade.mPath.back().mTime >= sPathStep || now < blade.mPath.back().mTime)
                blade.mPath.push_back(Jediwind::Effects::BladeSample{ lit.mBase, lit.mTip, now });
            while (blade.mPath.front().mTime < now - sPathKept || blade.mPath.front().mTime > now)
                blade.mPath.pop_front();
            blade.mSparkWait = std::max(0.f, blade.mSparkWait - duration);
            blade.mSoundWait = std::max(0.f, blade.mSoundWait - duration);
            const Jediwind::Combat::BladeSegment current{ lit.mBase, lit.mTip };
            const Jediwind::Combat::BladeSegment previous = std::exchange(blade.mPrevious, current).value_or(current);
            if (!marks && !knocks)
                continue;

            constexpr int mask = MWPhysics::CollisionType_World | MWPhysics::CollisionType_HeightMap
                | MWPhysics::CollisionType_Door;
            const MWPhysics::RayCastingResult hit
                = world->getRayCasting()->castRay(lit.mBase, lit.mTip, { actor }, {}, mask);
            if (!hit.mHit)
            {
                blade.mTouching = false;
                blade.mInWall = false;
                blade.mLastMark.reset();
                continue;
            }

            if (knocks && duration > 0.f)
            {
                using namespace Jediwind::Combat;
                const osg::Vec3f speed = bladePointVelocity(previous, current, hit.mHitPos, duration);
                // Only a blade going in: one on its way out is let go.
                const float into = -(speed * hit.mHitNormal);
                constexpr float slowest = 60.f;
                if (into > slowest)
                {
                    osg::Vec3f knock
                        = contactKnock(speed, 1.f, osg::Vec3f(), 0.f, hit.mHitNormal, sWallRestitution).mFirst;
                    // It burns its way on: after the first touch the wall only drags on it.
                    constexpr float dragSeconds = 0.12f;
                    if (blade.mInWall)
                        knock *= 1.f - std::exp(-duration / dragSeconds);
                    blade.mInWall = true;
                    if (!hardest || knock.length2() > hardest->mKnock.length2())
                        hardest = WallKnock{ hit.mHitPos, knock };
                }
            }
            if (!marks)
                continue;

            // Burn marks along the path the blade has burned since the last
            // one, each streak along that path so they join into a line. The
            // path is filled in only while the blade stays in one surface
            // (touching last frame too, facing the same way), and each mark
            // only where a short probe finds that surface under it, so no
            // mark hangs in the air between two things the blade touched.
            // A first mark lies along the blade.
            const bool sameSurface = blade.mTouching && blade.mLastMark && blade.mLastNormal * hit.mHitNormal > 0.9f
                && (*blade.mLastMark - hit.mHitPos).length() <= sMarkJoin;
            if (!sameSurface)
            {
                world->addJediwindSaberMark(hit.mHitPos, hit.mHitNormal, lit.mTip - lit.mBase, sMarkSize);
                blade.mLastMark = hit.mHitPos;
            }
            else
            {
                const osg::Vec3f path = hit.mHitPos - *blade.mLastMark;
                const int steps = std::min(sMaxMarksPerFrame, static_cast<int>(path.length() / sMarkSpacing));
                for (int step = 1; step <= steps; ++step)
                {
                    const osg::Vec3f where = *blade.mLastMark + path * (static_cast<float>(step) / steps);
                    const MWPhysics::RayCastingResult under = world->getRayCasting()->castRay(
                        where + hit.mHitNormal * sProbe, where - hit.mHitNormal * sProbe, { actor }, {}, mask);
                    if (under.mHit)
                        world->addJediwindSaberMark(under.mHitPos, under.mHitNormal, path, sMarkSize);
                }
                if (steps > 0)
                    blade.mLastMark = hit.mHitPos;
            }
            blade.mLastNormal = hit.mHitNormal;

            if (blade.mSparkWait <= 0.f)
            {
                spawn(sWallEffect, hit.mHitPos, hit.mHitNormal);
                blade.mSparkWait = sSparkInterval;
            }
            if (!blade.mTouching || blade.mSoundWait <= 0.f)
            {
                playJediwindSaberSound(actor, "saberhitwall", 3);
                blade.mSoundWait = sSoundInterval;
            }
            if (!blade.mTouching)
                Log(Debug::Verbose) << "Jediwind: blade of " << actor.getCellRef().getRefId().toDebugString()
                                    << " touches "
                                    << (hit.mHitObject.isEmpty() ? std::string("the ground")
                                                                 : hit.mHitObject.getCellRef().getRefId().toDebugString())
                                    << " at " << hit.mHitPos.x() << " " << hit.mHitPos.y() << " " << hit.mHitPos.z();
            blade.mTouching = true;
        }
        return hardest;
    }

    void JediwindSaberContact::endFrame()
    {
        sliceBodies();
        slicePieces();
        for (auto it = mBlades.begin(); it != mBlades.end();)
        {
            if (it->second.mSeen)
            {
                it->second.mSeen = false;
                ++it;
            }
            else
                it = mBlades.erase(it);
        }
    }
}
