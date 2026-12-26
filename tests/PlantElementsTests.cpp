#include "../src/Lawn/System/PlantElements.h"
#include "../src/Lawn/ReflectedProjectileStatus.h"
#include "../src/Lawn/System/UmbrellaWear.h"
#include <cassert>
#include <unordered_map>

int ActiveGameConfig::Int(std::string_view, int fallback, int, int) { return fallback; }

double ActiveGameConfig::Number(std::string_view, double fallback, double, double) { return fallback; }

namespace
{
using Kind = ReflectedProjectileKind;
struct Target
{
	int mPlantHealth;
	int mArmorHealth = 0;
	Target* pumpkin = nullptr;
	bool mDead = false;
	ReflectedProjectileStatus mReflectedStatus{};
	SeedType mSeedType = SEED_UMBRELLA;
	int mEatenFlashCountdown = 0, opens = 0, recorded = 0;
	bool airborne = false;
	bool NotOnGround() const { return airborne; }
	void DoSpecial() { ++opens; }
	void RecordDamageTakenStat(int loss) { recorded += loss; }

	int ApplyDamageToLayer(int damage, std::nullptr_t)
	{
		int& hp = mArmorHealth ? mArmorHealth : mPlantHealth;
		const int taken = std::min(hp, damage);
		hp -= taken;
		return taken;
	}
	void TakeDamage(int damage, std::nullptr_t, bool = false, bool onTarget = false)
	{
		(onTarget || !pumpkin ? this : pumpkin)->ApplyDamageToLayer(damage, nullptr);
	}
	void Die() { mDead = true; }
};

struct Lawn
{
	std::unordered_map<int, PlantElements> elements;
	void ResolvePlantFireHit(Target* plant, int damage, int bp)
	{
		PlantElements::FireHit(elements, 1, *plant, damage, bp, false);
	}
};

void Burn(Target& target)
{
	PlantElements e;
	e.AddFire(10000, target.mPlantHealth);
	for (int i = 0; i < 300; ++i)
	{
		assert(e.slot.IsActive(ElementType::Fire));
		if (int damage = e.Advance())
			PlantElements::ApplyBurn(target, damage);
	}
	assert(e.fireFatigue == 500 && !e.slot.gaugeBp);
}

void Snapshot()
{
	for (int hp : {300, 4000, 8000})
	{
		Target target{hp};
		Burn(target);
		assert(target.mPlantHealth == hp - hp / 4);
	}
}

void Armor()
{
	Target pumpkin{4000}, inner{350, 500, &pumpkin};
	Burn(inner);
	assert(inner.mArmorHealth == 412 && inner.mPlantHealth == 350);
	Target overflow{4000, 1, &pumpkin};
	Burn(overflow);
	assert(!overflow.mArmorHealth && overflow.mPlantHealth == 3001 && pumpkin.mPlantHealth == 4000);
	Target fragile{1};
	Burn(fragile);
	assert(fragile.mDead);
}

void Melt()
{
	Lawn lawn;
	Target plant{300};
	auto& e = lawn.elements[1];
	e.Add(ElementType::Ice, 5000);
	e.AddFire(500, 300);
	assert(e.SnowState().gaugeBp == 4500);
	e.AddFire(5000, 300);
	assert(e.slot.type == ElementType::Fire && e.slot.gaugeBp == 500);
	e.Add(ElementType::Ice, 2000);
	assert(e.SnowState().gaugeBp == 1500);
	e.Add(ElementType::Ice, 8500);
	ResolveReflectedPlantHit(lawn, plant, Kind::Fire, ReflectedDamage(Kind::Fire));
	assert(plant.mPlantHealth == 200 && !e.slot.gaugeBp && e.iceFatigue == 500);
	assert(e.SnowState().state == ElementState::Fatigue);
}

void Fatigue()
{
	PlantElements e;
	for (int i = 0; i < 5; ++i) e.Add(ElementType::Ice, 2000);
	for (int i = 0; i < 200; ++i) e.Advance();
	e.AddFire(500, 300);
	assert(e.iceFatigue == 500 && e.slot.gaugeBp == 500);
	e.AddFire(9500, 300);
	e.Add(ElementType::Ice, 2000);
	assert(e.slot.IsActive(ElementType::Fire) && e.SnowState().ticks == 500);
	for (int i = 0; i < 300; ++i) e.Advance();
	assert(e.iceFatigue == 200 && e.fireFatigue == 500);
	for (int i = 0; i < 200; ++i) e.Advance();
	e.Add(ElementType::Ice, 2000);
	e.AddFire(2500, 300);
	assert(!e.slot.gaugeBp && e.fireFatigue == 300);
	e.AddFire(0, 300, true);
	e.Advance();
	e.AddFire(0, 200, true);
	assert(e.slot.ticks == 300 && e.burnTotal == 50);
}

struct RainLawn
{
	bool raining = true, mPaused = false, frozen = false;
	struct Plants { unsigned DataArrayGetID(Target* p) { return p == first ? 1 : 2; } Target* first; } mPlants{};
	std::unordered_map<PlantID, PlantElements> mPlantElements;
	bool IsAcidRainFalling() const { return raining; }
	bool IsSnowPlantFrozen(Target*) const { return frozen; }
	void ResolvePlantFireHit(Target* p, int damage, int bp, bool force)
	{
		PlantElements::FireHit(mPlantElements, static_cast<PlantID>(mPlants.DataArrayGetID(p)), *p, damage, bp, force);
	}
	void Rain(Target& target, int ticks)
	{
		for (int i = 0; i < ticks; ++i)
			UmbrellaWear::RainTick(*this, &target, UmbrellaWear::RainRate());
	}
};

struct Ball
{
	ProjectileType mProjectileType = PROJECTILE_BASKETBALL;
	bool mDead = false;
	void Die() { mDead = true; }
};

struct Enemy
{
	bool mHitUmbrella = false, vase = false, bounced = false;
	bool IsVaseDropTarget() const { return vase; }
	bool TryBounceThrownZombie(int)
	{
		if (bounced) return false;
		bounced = true;
		return true;
	}
};

void RainWear()
{
	RainLawn board;
	Target first{300}, second{300};
	board.mPlants.first = &first;
	board.Rain(first, 49);
	board.Rain(second, 49);
	assert(first.mPlantHealth == 300 && second.mPlantHealth == 300);
	board.Rain(first, 1);
	assert(first.mPlantHealth == 299);
	board.Rain(first, 50);
	assert(first.mPlantHealth == 298);
	board.Rain(first, 150);
	assert(first.mPlantHealth == 295);
	board.raining = false;
	board.Rain(first, 100);
	assert(first.mPlantHealth == 295);
	board.raining = true;
	board.mPaused = true;
	board.Rain(second, 100);
	assert(second.mPlantHealth == 300);
	board.mPaused = false;
	board.Rain(second, 1);
	assert(second.mPlantHealth == 299);
}

void Interceptions()
{
	RainLawn board;
	Target pumpkin{4000}, plant{300, 500, &pumpkin};
	board.Rain(plant, 100);
	Ball ball, pea{PROJECTILE_ZOMBIE_PEA};
	for (int frame = 0; frame < 10; ++frame)
	{
		if (frame < 5) { assert(plant.mPlantHealth == 298); continue; }
		UmbrellaWear::FinishReflection(ball, &plant);
	}
	UmbrellaWear::FinishReflection(pea, &plant);
	assert(ball.mDead && pea.mDead && plant.mPlantHealth == 293);
	Enemy bungee, imp, ally, vase{false, true};
	assert(!UmbrellaWear::BeginBungee(vase, &plant) && !plant.opens);
	for (int i = 0; i < 10; ++i)
	{
		assert(UmbrellaWear::BeginBungee(bungee, &plant) == (i == 0));
		assert(UmbrellaWear::Bounce(&plant, imp, 1) == (i == 0));
		assert(UmbrellaWear::Bounce(&plant, ally, 1) == (i == 0));
	}
	ally.bounced = false;
	assert(UmbrellaWear::Bounce(&plant, ally, 1));
	assert(plant.mPlantHealth == 233 && plant.recorded == 67);
	assert(plant.mArmorHealth == 500 && pumpkin.mPlantHealth == 4000);
	Target last{10}, lastThrow{10};
	Enemy drop, thrown;
	assert(UmbrellaWear::BeginBungee(drop, &last) && last.mDead && last.opens == 1);
	assert(UmbrellaWear::Bounce(&lastThrow, thrown, 1) && lastThrow.mDead && thrown.bounced);
}

void FrozenUmbrella()
{
	RainLawn board;
	Target plant{300};
	board.frozen = true;
	assert(!UmbrellaWear::Available(board, &plant));
	assert(!UmbrellaWear::InterceptTorch(board, &plant));
	board.Rain(plant, 100);
	assert(plant.mPlantHealth == 300 && board.mPlantElements.empty());
	board.frozen = false;
	plant.airborne = true;
	assert(!UmbrellaWear::Available(board, &plant));
}

void Torch()
{
	RainLawn board;
	Target pumpkin{4000}, plant{300, 0, &pumpkin};
	board.mPlants.first = &plant;
	auto& e = board.mPlantElements[static_cast<PlantID>(1)];
	e.fireFatigue = 400;
	assert(UmbrellaWear::InterceptTorch(board, &plant));
	assert(plant.mPlantHealth == 290 && plant.opens == 1);
	assert(e.slot.IsActive(ElementType::Fire) && e.slot.ticks == 300 && e.burnTotal == 73);
	for (int i = 0; i < 300; ++i)
		if (int damage = e.Advance()) PlantElements::ApplyBurn(plant, damage);
	assert(plant.mPlantHealth == 217 && pumpkin.mPlantHealth == 4000);
	assert(UmbrellaWear::InterceptTorch(board, &plant));
	e.Advance();
	assert(UmbrellaWear::InterceptTorch(board, &plant));
	assert(e.slot.ticks == 300 && e.burnTotal == 49);
}

void Reflection()
{
	Lawn lawn;
	Target plant{4000};
	auto hit = [&](Kind kind) { ResolveReflectedPlantHit(lawn, plant, kind, ReflectedDamage(kind)); };
	hit(Kind::Fire);
	static_assert(ZombieElementComponent::FirePeaPercent == 5);
	assert(plant.mPlantHealth == 3960 && lawn.elements[1].slot.gaugeBp == 2500);
	for (int i = 0; i < 3; ++i) hit(Kind::Fire);
	assert(lawn.elements[1].slot.IsActive(ElementType::Fire));
	assert(lawn.elements[1].slot.ticks == 300 && lawn.elements[1].burnTotal == 960);
	auto& status = plant.mReflectedStatus;
	assert(!status.burn.ticks && !status.IsActive());
	hit(Kind::Cold);
	hit(Kind::Poison);
	hit(Kind::Shock);
	hit(Kind::Normal);
	assert(status.slowTicks == 300 && status.poison[0].ticks == 400 && status.paralysisTicks == 80);
	assert(plant.mPlantHealth == 3685 && !status.burn.ticks);
	int damage = 0;
	for (int i = 0; i < 400; ++i) damage += status.AdvanceDamage();
	assert(damage == 32);
}

void FirePlantSnowImmunity()
{
	// Single source of truth: Torchwood, Jalapeno, Snapdragon are immune to snow-skating freezing.
	static_assert(IsFireElementPlant(SEED_TORCHWOOD));
	static_assert(IsFireElementPlant(SEED_JALAPENO));
	static_assert(IsFireElementPlant(SEED_SNAPDRAGON));
	// Non-fire plants (and unmorphed Imitater) are not fire-element plants; morphed Imitater uses resulting mSeedType.
	static_assert(!IsFireElementPlant(SEED_PEASHOOTER));
	static_assert(!IsFireElementPlant(SEED_SUNFLOWER));
	static_assert(!IsFireElementPlant(SEED_IMITATER));
	static_assert(!IsFireElementPlant(SEED_LIGHTNING_REED));
	static_assert(!IsFireElementPlant(SEED_SNOWPEA));

	// ClearSnowIce clears residual snow ice gauge, active freeze, and ice fatigue.
	PlantElements iceState;
	iceState.Add(ElementType::Ice, 10000);
	assert(iceState.slot.IsActive(ElementType::Ice));
	assert(iceState.ClearSnowIce());
	assert(iceState.Empty() && !iceState.slot.IsActive(ElementType::Ice));

	PlantElements fatigueState;
	fatigueState.iceFatigue = 350;
	assert(fatigueState.ClearSnowIce());
	assert(fatigueState.Empty() && fatigueState.iceFatigue == 0);

	// ClearSnowIce preserves Explorer fire burn state on a fire-element plant.
	PlantElements burnState;
	burnState.AddFire(10000, 300);
	burnState.iceFatigue = 120;
	assert(burnState.ClearSnowIce());
	assert(burnState.slot.IsActive(ElementType::Fire) && burnState.iceFatigue == 0);
	assert(!burnState.ClearSnowIce());
}
}

int main()
{
	Snapshot();
	Armor();
	Melt();
	Fatigue();
	RainWear();
	Interceptions();
	FrozenUmbrella();
	Torch();
	Reflection();
	FirePlantSnowImmunity();
}
