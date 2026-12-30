#include "MeteorShowerSideTable.h"

#include "ActiveGameConfig.h"
#include "AttributeResolution.h"
#include "PlantStars.h"
#include "RelayClient.h"
#include "RelayPerks.h"
#include "ZombieElementComponent.h"
#include "../Board.h"
#include "../Plant.h"
#include "../Projectile.h"
#include "../Zombie.h"
#include "../../GameConstants.h"
#include "../../LawnApp.h"
#include "Common.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace MeteorShowerSideTable
{
namespace
{
ProjectileType LobberProjectileTypeFor(SeedType seed, PlantWeapon weapon)
{
	switch (seed)
	{
	case SEED_CABBAGEPULT: return PROJECTILE_CABBAGE;
	case SEED_KERNELPULT: return weapon == PlantWeapon::WEAPON_SECONDARY ? PROJECTILE_BUTTER : PROJECTILE_KERNEL;
	case SEED_MELONPULT: return PROJECTILE_MELON;
	case SEED_WINTERMELON: return PROJECTILE_WINTERMELON;
	default: return PROJECTILE_CABBAGE;
	}
}

int ReadIntRule(const char* key, int fallback, int minimum, int maximum)
{
	const int aliasFallback = ActiveGameConfig::Int(std::string("meteorShower.") + key, fallback, minimum, maximum);
	return ActiveGameConfig::Int(std::string("perks.family-lobber-meteor-rain.") + key, aliasFallback, minimum, maximum);
}

double ReadNumberRule(const char* key, double fallback, double minimum, double maximum)
{
	const double aliasFallback = ActiveGameConfig::Number(std::string("meteorShower.") + key, fallback, minimum, maximum);
	return ActiveGameConfig::Number(std::string("perks.family-lobber-meteor-rain.") + key, aliasFallback, minimum, maximum);
}

bool ReadBoolRule(const char* key, bool fallback)
{
	const bool aliasFallback = ActiveGameConfig::Flag(std::string("meteorShower.") + key, fallback);
	return ActiveGameConfig::Flag(std::string("perks.family-lobber-meteor-rain.") + key, aliasFallback);
}
} // namespace

MeteorShowerRules GetMeteorShowerRules()
{
	MeteorShowerRules r{};
	if (!ActiveGameConfig::HasOverrides())
		return r;

	r.enabled = ReadBoolRule("enabled", r.enabled);
	r.weight = ReadIntRule("weight", r.weight, 0, 10000);
	r.attackSpeedBonusPercent = ReadIntRule("attackSpeedBonusPercent", r.attackSpeedBonusPercent, 0, 1000);
	r.barrageEveryNAttacks = ReadIntRule("barrageEveryNAttacks", r.barrageEveryNAttacks, 1, 100);
	r.extraLobPerAttackSpeedPercent = ReadIntRule("extraLobPerAttackSpeedPercent", r.extraLobPerAttackSpeedPercent, 1, 1000);
	r.barrageDamagePercent = ReadIntRule("barrageDamagePercent", r.barrageDamagePercent, 1, 500);
	r.barrageControlAndElementPercent = ReadIntRule("barrageControlAndElementPercent", r.barrageControlAndElementPercent, 0, 100);
	r.barrageStaggerTicks = ReadIntRule("barrageStaggerTicks", r.barrageStaggerTicks, 1, 100);
	r.barrageMinStaggerTicks = std::min(r.barrageStaggerTicks,
		ReadIntRule("barrageMinStaggerTicks", r.barrageMinStaggerTicks, 1, 100));
	r.meteorBaseChancePercent = ReadIntRule("meteorBaseChancePercent", r.meteorBaseChancePercent, 0, 100);
	r.meteorBaseChanceStepPer50SpeedPercent = ReadIntRule("meteorBaseChanceStepPer50SpeedPercent", r.meteorBaseChanceStepPer50SpeedPercent, 0, 100);
	r.meteorMissBonusPercent = ReadIntRule("meteorMissBonusPercent", r.meteorMissBonusPercent, 0, 100);
	r.meteorDropCount = ReadIntRule("meteorDropCount", r.meteorDropCount, 0, 10);
	const int legacyDamageFallback = ActiveGameConfig::Int(
		"perks.family-lobber-meteor-rain.damagePercent",
		ActiveGameConfig::Int("meteorShower.meteorDamagePercent", r.meteorDamagePercent, 1, 500),
		1, 500);
	r.meteorDamagePercent = ActiveGameConfig::Int(
		"perks.family-lobber-meteor-rain.meteorDamagePercent",
		legacyDamageFallback,
		1, 500);
	r.meteorControlAndElementPercent = ReadIntRule("meteorControlAndElementPercent", r.meteorControlAndElementPercent, 0, 100);
	r.highLoadMergePoolRatio = ReadNumberRule("highLoadMergePoolRatio", r.highLoadMergePoolRatio, 0.05, 1.0);
	r.highLoadDirectSettlePoolRatio = std::max(r.highLoadMergePoolRatio,
		ReadNumberRule("highLoadDirectSettlePoolRatio", r.highLoadDirectSettlePoolRatio, 0.05, 1.0));
	r.highLoadMergeMaxProjectiles = ReadIntRule("highLoadMergeMaxProjectiles", r.highLoadMergeMaxProjectiles, 1, 4096);
	r.highLoadDirectSettleMaxProjectiles = std::max(r.highLoadMergeMaxProjectiles,
		ReadIntRule("highLoadDirectSettleMaxProjectiles", r.highLoadDirectSettleMaxProjectiles, 1, 4096));
	return r;
}

double BarrageDamageScale(const Board* board, const Projectile* projectile)
{
	if (!board || !projectile || !HasProjectilesForBoard(board))
		return 1.0;
	const auto id = static_cast<uint32_t>(const_cast<Board*>(board)->mProjectiles.DataArrayGetID(const_cast<Projectile*>(projectile)));
	const auto* meta = TryGetProjectile(board, id);
	if (!meta || meta->kind != ProjectileKind::BarrageExtra)
		return 1.0;
	return meta->damageScale;
}

double ControlAndElementScale(const Board* board, const Projectile* projectile)
{
	if (!board || !projectile || !HasProjectilesForBoard(board))
		return 1.0;
	const auto id = static_cast<uint32_t>(const_cast<Board*>(board)->mProjectiles.DataArrayGetID(const_cast<Projectile*>(projectile)));
	const auto* meta = TryGetProjectile(board, id);
	return meta ? meta->controlAndElementScale : 1.0;
}

bool ShouldSkipShadowAndLight(const Board* board, const Projectile* projectile, bool lowFxMode)
{
	if (!board || !projectile)
		return false;
	const ProjectileMeta* meta = nullptr;
	if (HasProjectilesForBoard(board))
	{
		const auto id = static_cast<uint32_t>(const_cast<Board*>(board)->mProjectiles.DataArrayGetID(const_cast<Projectile*>(projectile)));
		meta = TryGetProjectile(board, id);
	}
	const bool isFamilyMeteor = projectile->IsFamilyMeteor();
	if (!meta && !isFamilyMeteor)
		return false;
	const auto rules = GetMeteorShowerRules();
	const bool poolAtOrAboveL1 = board->mProjectiles.mMaxSize <= 0 ||
		static_cast<int>(board->mProjectiles.mSize) >=
			ComputeEffectiveL1Threshold(static_cast<int>(board->mProjectiles.mMaxSize), rules);
	return ShouldSkipShadowAndLightForMeta(isFamilyMeteor, meta, lowFxMode, poolAtOrAboveL1);
}

bool CanDirectSettleTarget(Board& board, Zombie& target, unsigned int rangeFlags)
{
	if (target.mDead)
		return false;
	if (!target.IsVaseDropTarget() && target.IsDeadOrDying())
		return false;
	if (target.mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_POPPING)
		return false;
	if (board.mApp && board.mApp->mRelay &&
		board.mApp->mRelay->IsTransferring(board.ZombieGetID(&target)))
		return false;
	return target.EffectedByDamage(rangeFlags) || target.CanHitVaseDrop(rangeFlags);
}

void DirectSettleHit(Board& board, Plant& plant, Zombie& primaryTarget, ProjectileType projType,
	double damageScale, double controlAndElementScale, bool allowCrit, bool isMeteorLocalSplash)
{
	if (damageScale <= 0.0 || !board.mApp)
		return;
	const PlantWeapon rangeWeapon = (plant.mSeedType == SEED_KERNELPULT && projType == PROJECTILE_BUTTER)
		? PlantWeapon::WEAPON_SECONDARY : PlantWeapon::WEAPON_PRIMARY;
	const unsigned int rangeFlags = static_cast<unsigned int>(plant.GetDamageRangeFlags(rangeWeapon));
	if (!CanDirectSettleTarget(board, primaryTarget, rangeFlags))
		return;

	LawnApp& app = *board.mApp;
	const auto& perks = app.GetRelayPerks();
	const ProjectileDefinition& def = gProjectileDefinition[static_cast<int>(projType)];
	const PlantStarTier star = plant.ActiveStarEffects();
	const FamilyElementHit elem = perks.FamilyElement(plant.mSeedType);
	const int sourcePlantId = static_cast<int>(board.mPlants.DataArrayGetID(&plant));
	const int ownerSeat = app.mPlantCombatOwner > 0 ? app.mPlantCombatOwner : board.LocalPlantOwnerId();

	const Rect primaryBounds = primaryTarget.GetZombieRect();
	const int centerX = primaryBounds.mX + primaryBounds.mWidth / 2;
	const int centerRow = primaryTarget.mRow;

	unsigned int directFlags = (1U << DamageFlags::DAMAGE_PLANT_ATTACK) |
		(1U << DamageFlags::DAMAGE_BYPASSES_SHIELD);
	if (allowCrit)
		SetBit(directFlags, static_cast<int>(DamageFlags::DAMAGE_CAN_PLANT_CRIT), true);
	if (def.mColdDamage)
		SetBit(directFlags, static_cast<int>(DamageFlags::DAMAGE_FREEZE), true);
	directFlags = elem.DamageFlags(directFlags);

	const DamageTag directTag = elem.type == ElementType::None ? def.mDirectDamageTag : elem.Tag();
	const int directFreezePct = elem.type != ElementType::None
		? (elem.type == ElementType::Ice ? elem.buildupPercent : 0)
		: def.mFreezeBuildupPercent + (projType == PROJECTILE_WINTERMELON && plant.mSeedType == SEED_WINTERMELON ? star.directFreezeBonusPercent : 0);
	const int directElemPct = elem.type != ElementType::None ? elem.buildupPercent : def.mDirectElementBuildupPercent;

	const int64_t baseSourceBonus = perks.DamageBonusPercent(plant.mSeedType) +
		plant.ChosenBonus() +
		(board.IsLocalPlantOwner(ownerSeat) ? perks.SlowTempoDamagePercent() : 0) +
		plant.LocalDamageBonusPercent();
	const double trophyMult = board.SunflowerTrophyDamageMultiplier();

	// Direct hit extra percent matching Board::RelayProjectileDamage.
	int64_t directExtra = board.PlantTargetDamageBonusPercent(&primaryTarget, directFlags) + star.damagePercent;
	if (plant.mSeedType == SEED_CABBAGEPULT && star.cabbageHealthyDamagePercent > 0)
	{
		const int64_t curHp = static_cast<int64_t>(std::max(0, primaryTarget.mBodyHealth)) +
			std::max(0, primaryTarget.mHelmHealth) + primaryTarget.mExtraHelmHealth + std::max(0, primaryTarget.mShieldHealth);
		const int64_t maxHp = static_cast<int64_t>(primaryTarget.mBodyMaxHealth) +
			primaryTarget.mHelmMaxHealth + Zombie::LayeredHelmHealth(primaryTarget.mExtraHelmType) + primaryTarget.mShieldMaxHealth;
		if (curHp * 100 >= maxHp * CabbagePultStars::HealthyTargetPercent)
			directExtra += star.cabbageHealthyDamagePercent;
	}
	if (plant.mSeedType == SEED_KERNELPULT && projType == PROJECTILE_BUTTER)
		directExtra += star.kernelButterDamagePercent;
	if (star.chilledDamagePercent > 0)
	{
		const bool slowedOrFrozen = primaryTarget.mChilledCounter > 0 || (plant.mSeedType == SEED_WINTERMELON &&
			(primaryTarget.mIceTrapCounter > 0 || primaryTarget.kelpSlowTimer > 0 || primaryTarget.spikeSlowTimer > 0));
		if (slowedOrFrozen)
			directExtra += star.chilledDamagePercent;
	}

	const bool kernelBurst = allowCrit && KernelPultStars::CanBurst(plant.mSeedType, projType,
		isMeteorLocalSplash, star.kernelBurstDamage, primaryTarget.mButteredCounter);
	const int burstDamage = kernelBurst ? star.kernelBurstDamage : 0;
	const auto burstTargets = burstDamage > 0 ? board.SnapshotZombieIds() : std::vector<ZombieID>{};

	double directIndep = damageScale;
	if (kernelBurst)
		directIndep *= KernelPultStars::BurstDirectMultiplier;

	const int directDamage = AttributeResolution::ResolveAdditiveValue(
		def.mDamage,
		0.0,
		static_cast<double>(baseSourceBonus + directExtra) / 100.0,
		directIndep * trophyMult);

	primaryTarget.TakeDamage(
		directDamage,
		directFlags,
		plant.mSeedType,
		directTag,
		ownerSeat,
		0,
		directFreezePct,
		plant.mStarLevelOverride,
		directElemPct,
		false,
		sourcePlantId,
		0,
		false,
		nullptr,
		nullptr,
		ZombieID::ZOMBIEID_NULL,
		0,
		controlAndElementScale,
		nullptr,
		controlAndElementScale);

	if (burstDamage > 0)
	{
		constexpr unsigned int burstFlags = (1U << DamageFlags::DAMAGE_PLANT_ATTACK) |
			(1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) |
			(1U << DamageFlags::DAMAGE_AREA_OR_PIERCING);
		for (const ZombieID zid : burstTargets)
		{
			Zombie* other = board.ZombieTryToGet(zid);
			if (!other || other == &primaryTarget || other->mRow != centerRow || other->mDead || other->mBlowingAway ||
				other->IsTangleKelpTarget() || !CanDirectSettleTarget(board, *other, rangeFlags))
				continue;
			const Rect otherBounds = other->GetZombieRect();
			if (std::abs(otherBounds.mX + otherBounds.mWidth / 2 - centerX) > KernelPultStars::BurstRangePx)
				continue;
			const int64_t burstExtra = board.PlantTargetDamageBonusPercent(other, burstFlags) + star.damagePercent;
			const int resolvedBurst = AttributeResolution::ResolveAdditiveValue(
				burstDamage,
				0.0,
				static_cast<double>(baseSourceBonus + burstExtra) / 100.0,
				damageScale * trophyMult);
			other->TakeDamage(
				resolvedBurst,
				burstFlags,
				plant.mSeedType,
				DamageTag::Normal,
				ownerSeat,
				0,
				0,
				plant.mStarLevelOverride,
				0,
				false,
				sourcePlantId,
				0,
				false,
				nullptr,
				nullptr,
				ZombieID::ZOMBIEID_NULL,
				0,
				controlAndElementScale,
				nullptr,
				controlAndElementScale);
		}
	}

	if (projType == PROJECTILE_BUTTER && controlAndElementScale > 0.0 &&
		!primaryTarget.mDead && !primaryTarget.IsDeadOrDying())
	{
		const int butterTicks = ComputeScaledControlTicks(KernelPultStars::ButterDuration, controlAndElementScale);
		if (butterTicks > 0 && primaryTarget.ApplyButter(butterTicks) &&
			plant.mSeedType == SEED_KERNELPULT && !app.IsIZombieLevel())
		{
			app.RecordPlantStat(plant.mSeedType, PlantStarStat::ButterApplications, 1);
		}
	}

	const bool isMelon = projType == PROJECTILE_MELON || projType == PROJECTILE_WINTERMELON;
	if (!isMelon)
		return;

	int baseSplash = def.mSplashDamage;
	if (projType == PROJECTILE_MELON && star.melonSplashPercent > 0)
		baseSplash = AttributeResolution::ApplyIndependentMultiplier(def.mDamage, star.melonSplashPercent / 100.0);
	if (baseSplash <= 0)
		return;

	unsigned int splashFlags = (1U << DamageFlags::DAMAGE_PLANT_ATTACK) |
		(1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) |
		(1U << DamageFlags::DAMAGE_AREA_OR_PIERCING);
	if (allowCrit)
		SetBit(splashFlags, static_cast<int>(DamageFlags::DAMAGE_CAN_PLANT_CRIT), true);
	if (def.mColdDamage)
		SetBit(splashFlags, static_cast<int>(DamageFlags::DAMAGE_FREEZE), true);
	splashFlags = elem.DamageFlags(splashFlags);

	const bool familySplash = elem.type != ElementType::None;
	const DamageTag splashTag = familySplash ? directTag : DamageTag::Normal;
	const int splashFreezePct = familySplash
		? (elem.type == ElementType::Ice ? elem.splashPercent : 0)
		: def.mFreezeBuildupPercent;
	const int splashElemPct = familySplash ? elem.splashPercent : 0;

	const int maxDx = isMeteorLocalSplash ? (LAWN_TILE_WIDTH / 2) : (3 * LAWN_TILE_WIDTH / 2);
	const int maxRowDev = isMeteorLocalSplash ? 0 : 1;

	for (const ZombieID zid : board.SnapshotZombieIds())
	{
		Zombie* z = board.ZombieTryToGet(zid);
		if (!z || z == &primaryTarget || !CanDirectSettleTarget(board, *z, rangeFlags))
			continue;
		int rowDev = z->mRow - centerRow;
		if (!isMeteorLocalSplash && z->mZombieType == ZombieType::ZOMBIE_BOSS)
			rowDev = 0;
		if (std::abs(rowDev) > maxRowDev)
			continue;
		const Rect zRect = z->GetZombieRect();
		const int zCenterX = zRect.mX + zRect.mWidth / 2;
		if (std::abs(zCenterX - centerX) > maxDx)
			continue;

		const int64_t splashExtra = board.PlantTargetDamageBonusPercent(z, splashFlags);
		const int splashDamage = AttributeResolution::ResolveAdditiveValue(
			baseSplash,
			0.0,
			static_cast<double>(baseSourceBonus + splashExtra) / 100.0,
			damageScale * trophyMult);

		z->TakeDamage(
			splashDamage,
			splashFlags,
			plant.mSeedType,
			splashTag,
			ownerSeat,
			0,
			splashFreezePct,
			plant.mStarLevelOverride,
			splashElemPct,
			false,
			sourcePlantId,
			0,
			false,
			nullptr,
			nullptr,
			ZombieID::ZOMBIEID_NULL,
			0,
			controlAndElementScale,
			nullptr,
			controlAndElementScale);
	}
}

void SpawnOrSettleMeteorRain(Board& board, Plant& plant, Zombie& target, ProjectileType shotType,
	PlantWeapon weapon, const MeteorShowerRules& rules)
{
	if (rules.meteorDropCount <= 0 || !board.mApp)
		return;

	const auto tier = EvaluateHighLoadTier(board.mProjectiles.mSize, board.mProjectiles.mMaxSize, 0, rules);
	const double dmgScale = static_cast<double>(rules.meteorDamagePercent) / 100.0;
	const double ctrlScale = static_cast<double>(rules.meteorControlAndElementPercent) / 100.0;
	const auto resolveDropShot = [&]() -> std::pair<PlantWeapon, ProjectileType> {
		if (plant.mSeedType == SEED_KERNELPULT)
		{
			const PlantWeapon dropWeapon = RollBarrageKernelButter(Sexy::Rand(100))
				? PlantWeapon::WEAPON_SECONDARY : PlantWeapon::WEAPON_PRIMARY;
			return {dropWeapon, LobberProjectileTypeFor(plant.mSeedType, dropWeapon)};
		}
		return {weapon, shotType};
	};

	if (tier == HighLoadTier::L2DirectSettle)
	{
		for (int i = 0; i < rules.meteorDropCount; ++i)
		{
			const auto [dropWeapon, dropType] = resolveDropShot();
			const unsigned int rangeFlags = static_cast<unsigned int>(plant.GetDamageRangeFlags(dropWeapon));
			Zombie* t = CanDirectSettleTarget(board, target, rangeFlags)
				? &target
				: plant.FindTargetZombie(plant.mRow, dropWeapon);
			if (!t || !CanDirectSettleTarget(board, *t, rangeFlags))
				break;
			DirectSettleHit(board, plant, *t, dropType, dmgScale, ctrlScale, false, true);
		}
		return;
	}

	const Rect bounds = target.GetZombieRect();
	const int centerX = bounds.mX + bounds.mWidth / 2;
	const int centerY = bounds.mY + bounds.mHeight / 2;
	const auto offsets = ComputeMeteorOffsetsPx(rules.meteorDropCount);
	const auto famElem = board.mApp->GetRelayPerks().FamilyElement(plant.mSeedType);
	const PlantStarTier star = plant.ActiveStarEffects();
	const int sourcePlantId = static_cast<int>(board.mPlants.DataArrayGetID(&plant));

	for (int offset : offsets)
	{
		const auto [dropWeapon, dropType] = resolveDropShot();
		const int x = std::clamp(centerX + offset - 18, 25, WIDE_BOARD_WIDTH - 40);
		Projectile* shot = board.AddProjectile(
			x, centerY - 18,
			Board::MakeRenderOrder(RENDER_LAYER_PROJECTILE, target.mRow, 0),
			target.mRow, dropType, plant.mSeedType);
		if (!shot)
		{
			const unsigned int rangeFlags = static_cast<unsigned int>(plant.GetDamageRangeFlags(dropWeapon));
			Zombie* t = CanDirectSettleTarget(board, target, rangeFlags)
				? &target
				: plant.FindTargetZombie(plant.mRow, dropWeapon);
			if (t && CanDirectSettleTarget(board, *t, rangeFlags))
				DirectSettleHit(board, plant, *t, dropType, dmgScale, ctrlScale, false, true);
			continue;
		}
		shot->mProjectileType = dropType;
		shot->mMotionType = ProjectileMotion::MOTION_LOBBED;
		shot->mPosZ = -224.0f;
		shot->mVelZ = 8.0f;
		shot->mY = static_cast<int>(shot->mPosY + shot->mPosZ);
		shot->mFamilyDamagePercent = rules.meteorDamagePercent;
		shot->SetFamilyElement(famElem);
		shot->mSourcePlantId = sourcePlantId;
		shot->mDamageRangeFlags = plant.GetDamageRangeFlags(dropWeapon);
		shot->mSupportingFlowerPot = plant.mSupportingFlowerPot;
		shot->mSlotMachinePercent = plant.mSlotMachinePercent;
		shot->mStarLevelOverride = plant.mStarLevelOverride;
		shot->mCabbageHealthyDamagePercent = star.cabbageHealthyDamagePercent;
		shot->mCoopOperator = plant.mCoopOperator;
		shot->mFromBoostedImitater = plant.mIsImitaterBoosted;
		shot->CaptureSourceStats();
		shot->mDamageCrit = {};

		const auto projId = static_cast<uint32_t>(board.mProjectiles.DataArrayGetID(shot));
		SetProjectile(&board, projId, {
			ProjectileKind::MeteorDrop,
			dmgScale,
			ctrlScale,
			tier == HighLoadTier::L1Merge
		});
	}
}

void FlushResidualBarrage(Board& board, Plant& plant, Zombie* fallbackTarget)
{
	const auto plantId = static_cast<PlantID>(board.mPlants.DataArrayGetID(&plant));
	PlantState* st = TryGetPlant(&board, plantId);
	if (!st || st->pendingBarrageCount <= 0)
		return;

	const int pending = st->pendingBarrageCount;
	const int roundX = st->roundExtraLobCount;
	st->pendingBarrageCount = 0;
	st->nextBarrageTick = 0;

	const unsigned int primaryRangeFlags = static_cast<unsigned int>(plant.GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY));
	Zombie* target = plant.FindTargetZombie(plant.mRow, PlantWeapon::WEAPON_PRIMARY);
	if (!target && fallbackTarget && CanDirectSettleTarget(board, *fallbackTarget, primaryRangeFlags))
		target = fallbackTarget;
	if (!target)
		return;

	const auto rules = GetMeteorShowerRules();
	const auto tier = EvaluateHighLoadTier(board.mProjectiles.mSize, board.mProjectiles.mMaxSize, roundX, rules);
	const auto step = PlanResidualFlush(pending, tier, rules);
	if (step.consumedUnits <= 0)
		return;

	if (step.directSettle)
	{
		if (plant.mSeedType == SEED_KERNELPULT)
		{
			int butterUnits = 0;
			int kernelUnits = 0;
			for (int i = 0; i < step.consumedUnits; ++i)
			{
				if (RollBarrageKernelButter(Sexy::Rand(100)))
					++butterUnits;
				else
					++kernelUnits;
			}
			const double unitDmg = static_cast<double>(rules.barrageDamagePercent) / 100.0;
			if (kernelUnits > 0)
			{
				DirectSettleHit(board, plant, *target, PROJECTILE_KERNEL,
					unitDmg * kernelUnits, butterUnits > 0 ? 0.0 : step.controlAndElementScale, true, false);
			}
			const unsigned int butterRangeFlags = static_cast<unsigned int>(plant.GetDamageRangeFlags(PlantWeapon::WEAPON_SECONDARY));
			if (butterUnits > 0)
			{
				Zombie* bt = CanDirectSettleTarget(board, *target, butterRangeFlags)
					? target
					: plant.FindTargetZombie(plant.mRow, PlantWeapon::WEAPON_SECONDARY);
				if (bt && CanDirectSettleTarget(board, *bt, butterRangeFlags))
				{
					DirectSettleHit(board, plant, *bt, PROJECTILE_BUTTER,
						unitDmg * butterUnits, step.controlAndElementScale, true, false);
				}
			}
		}
		else
		{
			const auto projType = LobberProjectileTypeFor(plant.mSeedType, PlantWeapon::WEAPON_PRIMARY);
			DirectSettleHit(board, plant, *target, projType, step.damageScale, step.controlAndElementScale, true, false);
		}
		return;
	}

	const PlantWeapon weapon = (plant.mSeedType == SEED_KERNELPULT && RollBarrageKernelButter(Sexy::Rand(100)))
		? PlantWeapon::WEAPON_SECONDARY : PlantWeapon::WEAPON_PRIMARY;
	if (!plant.FireMeteorBarrageLob(target, plant.mRow, weapon, step.damageScale, step.controlAndElementScale, true))
	{
		const auto projType = LobberProjectileTypeFor(plant.mSeedType, weapon);
		DirectSettleHit(board, plant, *target, projType, step.damageScale, step.controlAndElementScale, true, false);
	}
}

void OnRegularLobberAttack(Board& board, Plant& plant, Zombie* targetZombie, PlantWeapon weapon)
{
	if (!board.mApp || !board.mApp->UsesRelayCombatRules() || !IsEligibleLobber(plant.mSeedType))
		return;
	if (!board.mApp->GetRelayPerks().HasEffect(RelayPerkEffect::LobberMeteorShower, plant.mSeedType))
		return;

	FlushResidualBarrage(board, plant, targetZombie);

	if (!targetZombie || targetZombie->mDead || targetZombie->IsDeadOrDying())
		return;

	const auto rules = GetMeteorShowerRules();
	const auto plantId = static_cast<PlantID>(board.mPlants.DataArrayGetID(&plant));
	auto& st = GetOrCreatePlant(&board, plantId);

	if (++st.attackCount < rules.barrageEveryNAttacks)
		return;
	st.attackCount = 0;

	const int totalExtraSpeedPct = plant.TotalAttackSpeedBonusPercent();
	const int extraLobs = ComputeExtraLobCount(totalExtraSpeedPct, rules.extraLobPerAttackSpeedPercent);
	if (extraLobs <= 0)
		return;

	const int intervalTicks = std::max(AttributeResolution::MIN_FIRE_INTERVAL,
		plant.PlantInterval(plant.mLaunchRate, plant.RateAuraPercent()));
	const int stepTicks = ComputeBarrageStepTicks(intervalTicks, extraLobs,
		rules.barrageStaggerTicks, rules.barrageMinStaggerTicks);

	st.pendingBarrageCount = extraLobs;
	st.roundExtraLobCount = extraLobs;
	st.barrageStepTicks = stepTicks;
	st.nextBarrageTick = stepTicks;
	st.lastTargetId = board.ZombieGetID(targetZombie);

	if (ResolveMeteorTriggerRoll(totalExtraSpeedPct, st.meteorMissCount, Sexy::Rand(100), rules))
	{
		const auto shotType = LobberProjectileTypeFor(plant.mSeedType, weapon);
		SpawnOrSettleMeteorRain(board, plant, *targetZombie, shotType, weapon, rules);
	}
}

void TickPlantBarrage(Board& board, Plant& plant)
{
	if (!IsEligibleLobber(plant.mSeedType))
		return;
	const auto plantId = static_cast<PlantID>(board.mPlants.DataArrayGetID(&plant));
	PlantState* st = TryGetPlant(&board, plantId);
	if (!st || st->pendingBarrageCount <= 0)
		return;

	if (!board.mApp || !board.mApp->UsesRelayCombatRules() ||
		!board.mApp->GetRelayPerks().HasEffect(RelayPerkEffect::LobberMeteorShower, plant.mSeedType))
	{
		st->pendingBarrageCount = 0;
		st->nextBarrageTick = 0;
		return;
	}

	if (--st->nextBarrageTick > 0)
		return;

	Zombie* target = plant.FindTargetZombie(plant.mRow, PlantWeapon::WEAPON_PRIMARY);
	if (!target)
	{
		st->pendingBarrageCount = 0;
		st->nextBarrageTick = 0;
		return;
	}

	const auto rules = GetMeteorShowerRules();
	const auto tier = EvaluateHighLoadTier(board.mProjectiles.mSize, board.mProjectiles.mMaxSize, st->roundExtraLobCount, rules);
	const auto step = PlanBarrageLaunch(st->pendingBarrageCount, tier, rules);
	st->pendingBarrageCount -= step.consumedUnits;
	st->nextBarrageTick = st->pendingBarrageCount > 0 ? st->barrageStepTicks : 0;
	st->lastTargetId = board.ZombieGetID(target);

	const PlantWeapon weapon = (plant.mSeedType == SEED_KERNELPULT && RollBarrageKernelButter(Sexy::Rand(100)))
		? PlantWeapon::WEAPON_SECONDARY : PlantWeapon::WEAPON_PRIMARY;
	const auto projType = LobberProjectileTypeFor(plant.mSeedType, weapon);

	if (step.directSettle)
	{
		DirectSettleHit(board, plant, *target, projType, step.damageScale, step.controlAndElementScale, true, false);
		return;
	}

	if (!plant.FireMeteorBarrageLob(target, plant.mRow, weapon, step.damageScale, step.controlAndElementScale, step.isMergedHighLoad))
	{
		DirectSettleHit(board, plant, *target, projType, step.damageScale, step.controlAndElementScale, true, false);
	}
}
}
