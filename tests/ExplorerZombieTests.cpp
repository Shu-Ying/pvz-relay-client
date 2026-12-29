#include "Lawn/System/Explorer.h"
#include "Lawn/System/PlantElements.h"
#include "Lawn/System/UmbrellaWear.h"
#include <cassert>
#include <map>

int ActiveGameConfig::Int(std::string_view, int fallback, int, int) { return fallback; }
double ActiveGameConfig::Number(std::string_view, double fallback, double, double) { return fallback; }

namespace
{
struct Attacker { bool mMindControlled = false; };
struct Target
{
	int mPlantHealth = 300, mArmorHealth = 0;
	bool mDead = false;
	int mEatenFlashCountdown = 0;
	SeedType mSeedType = SEED_UMBRELLA;
	bool enemyLethalHit = false;
	void ApplyDamageToLayer(int damage, Attacker* enemy)
	{
		(mArmorHealth ? mArmorHealth : mPlantHealth) -= damage;
		enemyLethalHit = enemy && !enemy->mMindControlled && mPlantHealth <= 0;
	}
	void TakeDamage(int damage, std::nullptr_t, bool, bool onTarget)
	{
		assert(onTarget);
		ApplyDamageToLayer(damage, nullptr);
	}
	void Die() { mDead = true; }
	int ashStarts = 0;
	void StartBurnToAsh() { ++ashStarts; Die(); }
	void DoSpecial() {}
	bool NotOnGround() const { return false; }
	void RecordDamageTakenStat(int) {}
};

struct Cell
{
	Target* mPumpkinPlant;
	Target* mNormalPlant;
	Target* mUnderPlant;
};
struct Lawn
{
	Target target, umbrella;
	bool covered = false, frozen = false;
	std::map<Target*, PlantElements> states;
	bool IsSnowPlantFrozen(Target*) { return frozen; }
	Target* FindUmbrellaPlant(int, int) { return covered && !frozen ? &umbrella : nullptr; }
	bool HandleUmbrellaTorchIntercept(Target* p) { return UmbrellaWear::InterceptTorch(*this, p); }
	Target* ExplorerTarget(int, int) { return &target; }
	void ResolvePlantFireHit(Target* p, int damage, int bp, bool force)
	{
		PlantElements::FireHit(states, p, *p, damage, bp, force);
	}
	void Impact() { ExplorerState::ResolveImpact(*this, 1, 2, 50, 10000); }
};
}

int main()
{
	static_assert(ZOMBIE_EXPLORER == 33 && ZOMBIE_PUPPETEER == 34 && ZOMBIE_PUPPET == 35 &&
		ZOMBIE_TOMB_RAISER == 36 && NUM_ZOMBIE_TYPES == 37 && NUM_CACHED_ZOMBIE_TYPES == 39);
	ExplorerState e;
	assert(e.Speed() == 1.35f && e.Extinguish() && !e.Extinguish());
	assert(!e.lit && e.Speed() == 1.35f && e.BiteFirePercent(true) == 0);
	assert(ExplorerState::Body(false) == REANIM_ZOMBIE && ExplorerState::Body(true) == REANIM_EXPLORER);
	for (int i = 0; i < 8; ++i)
	{
		e.distance = 120;
		e.Decode(i);
		assert(e.Encode() == i && e.distance == 0 && e.lit == !(i & 1) && e.throwsUsed == i / 2);
	}
	e = {};
	e.distance = 119;
	assert(!e.CanThrow(false, true, 80));
	e.distance = 120;
	assert(!e.CanThrow(false, false, 80) && !e.CanThrow(true, true, 80));
	assert(e.BiteFirePercent(true) == 20 && e.BiteFirePercent(false) == 0);
	Target pumpkin{4000}, plant, pot;
	Attacker enemy;
	Cell cell{&pumpkin, &plant, &pot};
	assert(ExplorerState::Top(cell) == &pumpkin && e.Burn(pumpkin, enemy) && pumpkin.mDead);
	assert(ExplorerState::Top(cell) == &plant && e.burnCooldown == 30);
	assert(pumpkin.ashStarts == 1 && !e.Burn(pumpkin, enemy));
	for (int i = 0; i < 29; ++i) e.Tick();
	assert(!e.Burn(plant, enemy));
	e.Tick();
	plant.mSeedType = SEED_PRIMAL_SUNFLOWER;
	assert(e.Burn(plant, enemy) && plant.mDead && plant.enemyLethalHit);
	assert(plant.ashStarts == 1 && pumpkin.ashStarts == 1);
	assert(ExplorerState::Top(cell) == &pot);
	for (auto seed : {SEED_SPIKEWEED, SEED_SPIKEROCK, SEED_ICESHROOM,
		SEED_JALAPENO, SEED_CHERRYBOMB, SEED_DOOMSHROOM})
		assert(ExplorerState::ProtectedSeed(seed, false));
    assert(!ExplorerState::ProtectedSeed(SEED_HYPNOSHROOM, false));
    assert(!ExplorerState::ProtectedSeed(SEED_HYPNOSHROOM, true));
    {
        ExplorerState explorer;
        Target hypno;
        hypno.mSeedType = SEED_HYPNOSHROOM;
        assert(!ExplorerState::ProtectedSeed(hypno.mSeedType, false));
        assert(explorer.Burn(hypno, enemy));
        assert(hypno.mDead && hypno.mPlantHealth == 0);
        assert(hypno.ashStarts == 1 && hypno.enemyLethalHit);
        assert(!explorer.Burn(hypno, enemy));
    }
    {
        ExplorerState explorer;
        Target hypno;
        hypno.mSeedType = SEED_HYPNOSHROOM;
        assert(explorer.Extinguish());
        assert(!explorer.Burn(hypno, enemy));
        assert(!hypno.mDead && hypno.mPlantHealth == 300);
        assert(hypno.ashStarts == 0);
    }
    {
        ExplorerState explorer;
        Target hypno;
        hypno.mSeedType = SEED_HYPNOSHROOM;
        Attacker charmed{true};
        assert(!explorer.Burn(hypno, charmed));
        assert(!hypno.mDead && hypno.mPlantHealth == 300);
    }
	for (int i = 0; i < 3; ++i)
	{
		assert(e.CanThrow(false, true, 80));
		e.Thrown();
		for (int n = 0; n < 35; ++n) e.Tick();
		assert(e.stopTicks == 0 && e.throwCooldown == 600);
		for (int n = 0; n < 600; ++n) e.Tick();
	}
	assert(!e.CanThrow(false, true, 80));
	Lawn normal;
	normal.Impact();
	assert(normal.target.mPlantHealth == 250 && normal.states[&normal.target].burnTotal == 63);
	Lawn ice;
	ice.covered = ice.frozen = true;
	ice.states[&ice.target].Add(ElementType::Ice, 10000);
	ice.Impact();
	assert(ice.target.mPlantHealth == 175 && ice.states[&ice.target].iceFatigue == 500);
	assert(!ice.states[&ice.target].slot.gaugeBp && ice.umbrella.mPlantHealth == 300);
	Lawn shield;
	shield.covered = true;
	shield.states[&shield.umbrella].fireFatigue = 500;
	shield.Impact();
	assert(shield.target.mPlantHealth == 300 && shield.umbrella.mPlantHealth == 290);
	assert(shield.states[&shield.umbrella].slot.IsActive(ElementType::Fire));
}
