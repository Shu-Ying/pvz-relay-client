#include "ZombieCcImmunitySideTable.h"

#include "ActiveGameConfig.h"
#include "EnemyHex.h"
#include "PuppeteerSideTable.h"
#include "RelaySyncEncoderV2.h"
#include "../Board.h"
#include "../Zombie.h"
#include "../Widget/RelaySlateUi.h"
#include "../../LawnApp.h"
#include "SexyAppFramework/SexyAppBase.h"
#include "SexyAppFramework/graphics/Color.h"
#include "SexyAppFramework/graphics/Font.h"
#include "SexyAppFramework/graphics/GLInterface.h"
#include "SexyAppFramework/graphics/Graphics.h"
#include "SexyAppFramework/graphics/MemoryImage.h"
#include "SexyAppFramework/graphics/TriVertex.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace ZombieCcImmunitySideTable
{
namespace
{
constexpr float kPi = 3.14159265358979323846f;
constexpr double kTickSec = 0.01;
constexpr double kHeavyTenacityRemainingRatio = 0.55; // Matches Zombie::EnemyHexControlDuration (55 / 100)
constexpr double kEps = 1e-6;
constexpr size_t kMaxPopupsPerBoard = 48;

struct Key
{
	const Board* board = nullptr;
	uint32_t zombieId = 0;

	bool operator==(const Key&) const = default;
};

struct KeyHash
{
	size_t operator()(const Key& k) const noexcept
	{
		const auto a = reinterpret_cast<uintptr_t>(k.board);
		const auto b = static_cast<size_t>(k.zombieId);
		return (a >> 4) ^ (b * 2654435761u) ^ (a << 7);
	}
};

std::unordered_map<Key, State, KeyHash>& StateTable()
{
	static std::unordered_map<Key, State, KeyHash> table;
	return table;
}

std::unordered_map<const Board*, std::vector<Popup>>& PopupTable()
{
	static std::unordered_map<const Board*, std::vector<Popup>> table;
	return table;
}

ZombieID ResolveZombieId(const Zombie& z)
{
	if (!z.mBoard)
		return ZOMBIEID_NULL;
	return static_cast<ZombieID>(z.mBoard->mZombies.DataArrayTryGetID(&z));
}

bool IsStateValidFor(const State& st, const Zombie& z)
{
	return st.zombiePtr == &z && st.zombieType == z.mZombieType && z.mZombieAge >= st.lastSeenAge;
}

void StampState(State& st, const Zombie& z)
{
	st.zombiePtr = &z;
	st.zombieType = z.mZombieType;
	st.lastSeenAge = z.mZombieAge;
}

void SpawnPopup(Zombie& z, bool isTrigger)
{
	if (!z.mBoard)
		return;
	auto& list = PopupTable()[z.mBoard];
	if (list.size() >= kMaxPopupsPerBoard)
		list.erase(list.begin());

	const Sexy::Rect bounds = z.GetZombieRect();
	const float baseX = static_cast<float>(bounds.mX) + static_cast<float>(bounds.mWidth) * 0.5f;
	const float baseY = static_cast<float>(z.GetHealthBarY(bounds.mY - 6)) - (isTrigger ? 12.0f : 8.0f);
	// Slight horizontal spread when multiple popups spawn close together.
	const float jitter = static_cast<float>((static_cast<int>(list.size()) % 3) - 1) * 6.0f;

	Popup p{};
	p.x = baseX + (isTrigger ? 0.0f : jitter);
	p.y = baseY;
	p.bodyX = z.mPosX + z.GetKnockbackDrawOffset() + 44.0f;
	p.bodyY = z.mPosY + z.mBoard->SnowSlideOffset(&z) + 55.0f;
	p.row = z.mRow;
	p.zombieId = static_cast<uint32_t>(ResolveZombieId(z));
	p.ageTicks = 0;
	p.maxTicks = isTrigger ? 76 : 62;
	p.isTrigger = isTrigger;
	list.push_back(p);
	RelaySyncV2::TapCcImmunityPopup(*z.mBoard, p.zombieId, p.x, p.y, isTrigger);
}

void BreakFreeHardCc(Zombie& z)
{
	const bool hadIce = z.mIceTrapCounter > 0;
	const bool hadButter = z.mButteredCounter > 0;
	z.mButteredCounter = 0;
	z.mPlantStunTimer = 0;
	z.mElementReactions.mShockParalyzeTimer = 0;

	if (hadIce)
	{
		if (z.mApp && z.mApp->mEffectSystem)
			z.AddAttachedParticle(75, 106, ParticleEffect::PARTICLE_ICE_TRAP_RELEASE);
		if (z.mZombieType != ZombieType::ZOMBIE_BALLOON || z.mBodyReanimID != ReanimationID::REANIMATIONID_NULL)
		{
			z.FinishFreeze(true);
		}
		else
		{
			const bool anAftershock = z.mHasIceShroomAftershock;
			z.mHasIceShroomAftershock = false;
			if (z.mElement.IsActive(ElementType::Ice))
				z.EndEnemyHexElement();
			z.mIceTrapCounter = 0;
			if (anAftershock && z.mBoard && z.mApp)
			{
				LawnApp::CoopOperatorScope coopScope(*z.mApp, z.mIceShroomCoopOperator);
				z.mBoard->ApplyIceShroomAftershock(z, z.mIceShroomOwnerPlayerId, z.mIceShroomDamageBonusPercent, z.mIceShroomRelaySequence);
			}
		}
		if (z.IsDeadOrDying())
			return;
	}
	if (hadButter)
	{
		if (z.mZombieType != ZombieType::ZOMBIE_BALLOON || z.mBodyReanimID != ReanimationID::REANIMATIONID_NULL)
			z.RemoveButter();
	}
	z.UpdateAnimSpeed();
}

inline uint32_t PackArgb(uint8_t a, uint8_t r, uint8_t g, uint8_t b) noexcept
{
	return (static_cast<uint32_t>(a) << 24) |
		(static_cast<uint32_t>(r) << 16) |
		(static_cast<uint32_t>(g) << 8) |
		static_cast<uint32_t>(b);
}

inline void EmitQuad(Sexy::TriVertex tris[][3], int& triCount,
	const Sexy::TriVertex& tl, const Sexy::TriVertex& bl,
	const Sexy::TriVertex& tr, const Sexy::TriVertex& br) noexcept
{
	// Exact IsQuadTrianglePairs order: (TL, BL, TR) + (TR, BL, BR) -> IndexedQuads fast path.
	tris[triCount][0] = tl;
	tris[triCount][1] = bl;
	tris[triCount][2] = tr;
	++triCount;
	tris[triCount][0] = tr;
	tris[triCount][1] = bl;
	tris[triCount][2] = br;
	++triCount;
}

inline float Smoothstep(float edge0, float edge1, float x) noexcept
{
	const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

// Signed distance to a classic heater-shield silhouette in normalized [-1, 1]^2 space.
float ShieldSdf(float u, float v) noexcept
{
	const float ax = std::abs(u);
	// Subtle arched top crest at v ~ -0.78, straight upper flanks, tapered curved lower point to v ~ +0.84.
	const float topCurve = -0.78f + 0.08f * (ax * ax);
	if (v < topCurve)
	{
		const float dx = std::max(0.0f, ax - 0.68f);
		const float dy = topCurve - v;
		return std::sqrt(dx * dx + dy * dy);
	}
	float halfW = 0.68f;
	if (v > -0.10f)
	{
		const float t = std::clamp((v + 0.10f) / 0.94f, 0.0f, 1.0f);
		halfW = 0.68f * std::pow(std::max(0.0f, 1.0f - t * t), 0.68f);
	}
	const float dSide = ax - halfW;
	const float dTop = topCurve - v;
	const float dBot = v - 0.84f;
	return std::max({dSide, dTop, dBot});
}

struct CcVfxTexCache
{
	std::unique_ptr<Sexy::MemoryImage> shieldTex;
	std::unique_ptr<Sexy::MemoryImage> ringBandTex;
	Sexy::SexyAppBase* owner = nullptr;

	void Release()
	{
		shieldTex.reset();
		ringBandTex.reset();
		owner = nullptr;
	}

	Sexy::MemoryImage* EnsureShieldTexture()
	{
		auto* app = Sexy::gSexyAppBase;
		if (!app || !app->mGLInterface)
			return nullptr;
		if (owner && owner != app)
			Release();
		owner = app;
		if (shieldTex && shieldTex->mBits != nullptr)
			return shieldTex.get();

		constexpr int kSize = 64;
		std::array<uint32_t, kSize * kSize> pixels{};
		for (int y = 0; y < kSize; ++y)
		{
			const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(kSize) * 2.0f - 1.0f;
			for (int x = 0; x < kSize; ++x)
			{
				const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(kSize) * 2.0f - 1.0f;
				const float d = ShieldSdf(u, v);
				// Outer anti-aliased silhouette with dark bronze border for contrast over bright grass.
				const float outerAlpha = 1.0f - Smoothstep(0.06f, 0.13f, d);
				if (outerAlpha <= 0.002f)
				{
					pixels[static_cast<size_t>(y * kSize + x)] = 0;
					continue;
				}
				const float innerMask = 1.0f - Smoothstep(-0.04f, 0.02f, d);
				// Warm amber-gold vertical gradient (#FFE885 -> #FFD24C -> #C98916) + bright center specular.
				const float gy = std::clamp((v + 0.78f) / 1.62f, 0.0f, 1.0f);
				float r = 255.0f * (1.0f - 0.18f * gy);
				float gCol = 234.0f - 88.0f * gy;
				float b = 138.0f - 110.0f * gy;

				// Subtle bevel highlight on left half + warm-white inner rim.
				if (u < 0.0f)
				{
					r = std::min(255.0f, r + 14.0f);
					gCol = std::min(255.0f, gCol + 12.0f);
					b = std::min(255.0f, b + 16.0f);
				}
				const float rim = Smoothstep(-0.14f, -0.06f, d) * innerMask;
				// Center bright chevron spark (#FFF5CC).
				const float chevDist = std::abs((v - 0.05f) + 0.55f * std::abs(u));
				const float chev = (1.0f - Smoothstep(0.06f, 0.13f, chevDist)) *
					(1.0f - Smoothstep(0.28f, 0.38f, std::abs(u))) * innerMask;
				const float hi = std::clamp(rim * 0.65f + chev * 0.85f, 0.0f, 1.0f);
				r = r + (255.0f - r) * hi;
				gCol = gCol + (245.0f - gCol) * hi;
				b = b + (204.0f - b) * hi;

				// Blend with dark warm-bronze outer border (#3B2608).
				const float brR = 59.0f, brG = 38.0f, brB = 8.0f;
				const float fr = brR + (r - brR) * innerMask;
				const float fg = brG + (gCol - brG) * innerMask;
				const float fb = brB + (b - brB) * innerMask;

				const uint8_t a8 = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(outerAlpha * 255.0f)), 0, 255));
				const uint8_t r8 = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(fr)), 0, 255));
				const uint8_t g8 = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(fg)), 0, 255));
				const uint8_t b8 = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(fb)), 0, 255));
				pixels[static_cast<size_t>(y * kSize + x)] = PackArgb(a8, r8, g8, b8);
			}
		}

		auto img = std::make_unique<Sexy::MemoryImage>(app);
		img->mPurgeBits = false;
		img->mRenderFlags = Sexy::RenderImageFlag_UseA8R8G8B8;
		img->SetImageMode(true, true);
		img->SetBits(pixels.data(), kSize, kSize, true);
		shieldTex = std::move(img);
		return shieldTex.get();
	}

	Sexy::MemoryImage* EnsureRingBandTexture()
	{
		auto* app = Sexy::gSexyAppBase;
		if (!app || !app->mGLInterface)
			return nullptr;
		if (owner && owner != app)
			Release();
		owner = app;
		if (ringBandTex && ringBandTex->mBits != nullptr)
			return ringBandTex.get();

		constexpr int kSize = 16;
		std::array<uint32_t, kSize * kSize> pixels{};
		for (int y = 0; y < kSize; ++y)
		{
			// v = 0 at outer edge, 0.5 at core, 1 at inner edge -> smooth anti-aliased band.
			const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(kSize);
			const float dist = std::abs(v - 0.5f) * 2.0f; // 0 at center, 1 at edges
			const float alphaF = 1.0f - Smoothstep(0.35f, 1.0f, dist);
			const uint32_t px = (static_cast<uint32_t>(std::lround(alphaF * 255.0f)) << 24) | 0x00FFFFFFu;
			for (int x = 0; x < kSize; ++x)
				pixels[static_cast<size_t>(y * kSize + x)] = px;
		}

		auto img = std::make_unique<Sexy::MemoryImage>(app);
		img->mPurgeBits = false;
		img->mRenderFlags = Sexy::RenderImageFlag_UseA8R8G8B8;
		img->SetImageMode(true, true);
		img->SetBits(pixels.data(), kSize, kSize, true);
		ringBandTex = std::move(img);
		return ringBandTex.get();
	}
};

CcVfxTexCache& SharedCache()
{
	static CcVfxTexCache cache;
	return cache;
}

void DrawRadialArc(Sexy::Graphics* g, Sexy::MemoryImage* bandTex,
	float cx, float cy, float outerR, float innerR, float fillRatio,
	const Sexy::Color& color, int drawMode)
{
	if (!g || !bandTex || fillRatio <= 0.005f || color.mAlpha <= 1)
		return;
	constexpr int kMaxSegs = 20;
	const float clamped = std::clamp(fillRatio, 0.0f, 1.0f);
	const int segs = std::clamp(static_cast<int>(std::ceil(clamped * kMaxSegs)), 1, kMaxSegs);
	const float sweep = clamped * 2.0f * kPi;
	const float startAngle = -0.5f * kPi; // 12 o'clock

	Sexy::TriVertex tris[kMaxSegs * 2][3]{};
	int triCount = 0;
	const uint32_t col = PackArgb(
		static_cast<uint8_t>(std::clamp(color.mAlpha, 0, 255)),
		static_cast<uint8_t>(std::clamp(color.mRed, 0, 255)),
		static_cast<uint8_t>(std::clamp(color.mGreen, 0, 255)),
		static_cast<uint8_t>(std::clamp(color.mBlue, 0, 255)));

	for (int i = 0; i < segs; ++i)
	{
		const float a0 = startAngle + sweep * (static_cast<float>(i) / static_cast<float>(segs));
		const float a1 = startAngle + sweep * (static_cast<float>(i + 1) / static_cast<float>(segs));
		const float c0 = std::cos(a0), s0 = std::sin(a0);
		const float c1 = std::cos(a1), s1 = std::sin(a1);
		EmitQuad(tris, triCount,
			Sexy::TriVertex(cx + c0 * outerR, cy + s0 * outerR, 0.25f, 0.0f, col),
			Sexy::TriVertex(cx + c0 * innerR, cy + s0 * innerR, 0.25f, 1.0f, col),
			Sexy::TriVertex(cx + c1 * outerR, cy + s1 * outerR, 0.75f, 0.0f, col),
			Sexy::TriVertex(cx + c1 * innerR, cy + s1 * innerR, 0.75f, 1.0f, col));
	}

	const int prevMode = g->GetDrawMode();
	const bool prevLinear = g->GetLinearBlend();
	const bool prevColorize = g->GetColorizeImages();
	g->SetDrawMode(drawMode);
	g->SetLinearBlend(true);
	g->SetColorizeImages(false);
	g->DrawTrianglesTex(bandTex, tris, triCount);
	g->SetColorizeImages(prevColorize);
	g->SetLinearBlend(prevLinear);
	g->SetDrawMode(prevMode);
}
} // namespace

bool IsSystemEnabled(const Board* board)
{
	return board && board->mApp && board->mApp->UsesRelayCombatRules() &&
		ActiveGameConfig::ZombieCcImmunityEnabled();
}

bool IsExempt(const Zombie& z)
{
	if (!IsSystemEnabled(z.mBoard))
		return true;
	if (z.mDead || const_cast<Zombie&>(z).IsDeadOrDying() || !z.mHasHead || !z.IsOnBoard())
		return true;
	if (z.mMindControlled)
		return true;
	if (z.HasEnemyHex(EnemyHex::UnyieldingMarch))
		return true;
	if (z.mZombieType == ZombieType::ZOMBIE_BOSS ||
		PuppeteerSideTable::IsUnit(z.mZombieType) ||
		z.mZombieType == ZombieType::ZOMBIE_ZAMBONI ||
		z.mZombieType == ZombieType::ZOMBIE_CATAPULT)
		return true;
	if (z.mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_POPPING)
		return true;
	if (z.mIsBlindBox || z.IsVaseDropTarget())
		return true;
	auto& mutableZ = const_cast<Zombie&>(z);
	if (mutableZ.IsFlying() || mutableZ.IsBobsledTeamWithSled() || z.IsSandstormFlying())
		return true;
	if (z.mZombieType == ZombieType::ZOMBIE_BUNGEE &&
		z.mZombiePhase != ZombiePhase::PHASE_BUNGEE_AT_BOTTOM)
		return true;
	switch (z.mZombiePhase)
	{
	case ZombiePhase::PHASE_DIGGER_TUNNELING:
	case ZombiePhase::PHASE_DIGGER_RISING:
	case ZombiePhase::PHASE_DIGGER_TUNNELING_PAUSE_WITHOUT_AXE:
	case ZombiePhase::PHASE_DIGGER_RISE_WITHOUT_AXE:
	case ZombiePhase::PHASE_RISING_FROM_GRAVE:
	case ZombiePhase::PHASE_DANCER_RISING:
	case ZombiePhase::PHASE_IMP_GETTING_THROWN:
	case ZombiePhase::PHASE_IMP_LANDING:
		return true;
	default:
		break;
	}
	return false;
}

void TickZombie(Zombie& z)
{
	if (IsExempt(z))
	{
		Erase(z);
		return;
	}

	const ZombieID id = ResolveZombieId(z);
	if (id == ZOMBIEID_NULL)
		return;

	auto& table = StateTable();
	const Key key{z.mBoard, static_cast<uint32_t>(id)};
	const bool immobilized = z.IsImmobilizied();
	auto it = table.find(key);
	if (it == table.end() && !immobilized)
		return;

	if (it == table.end())
	{
		it = table.emplace(key, State{}).first;
		StampState(it->second, z);
	}
	else if (!IsStateValidFor(it->second, z))
	{
		it->second = State{};
		StampState(it->second, z);
	}
	else
	{
		it->second.lastSeenAge = z.mZombieAge;
	}

	State& st = it->second;
	const auto cfg = ActiveGameConfig::ZombieCcImmunity();
	st.scaledPlantStunTicks = std::min(st.scaledPlantStunTicks, std::max(0, z.mPlantStunTimer));

	if (st.popupCooldownTicks > 0)
		--st.popupCooldownTicks;
	if (st.triggerBurstTicks > 0)
		--st.triggerBurstTicks;

	if (st.immuneTicks > 0)
	{
		st.accumSec = 0.0;
		st.quietSec = 0.0;
		st.scaledPlantStunTicks = 0;
		--st.immuneTicks;
		if (st.immuneTicks == 0 && st.triggerBurstTicks == 0 && st.popupCooldownTicks == 0)
			table.erase(it);
		return;
	}

	if (immobilized)
	{
		st.quietSec = 0.0;
		const bool hasScaledHardCc =
			z.mIceTrapCounter > 0 ||
			z.mButteredCounter > 0 ||
			z.mElementReactions.mShockParalyzeTimer > 0 ||
			(z.mPlantStunTimer > 0 && st.scaledPlantStunTicks > 0);
		double stepSec = kTickSec;
		if (hasScaledHardCc && z.HasEnemyHex(EnemyHex::HeavyTenacity))
			stepSec /= kHeavyTenacityRemainingRatio;
		if (st.scaledPlantStunTicks > 0)
			--st.scaledPlantStunTicks;
		st.accumSec += stepSec;

		const bool elite = z.IsEliteOrGiant();
		const double triggerSec = elite ? cfg.eliteTriggerSec : cfg.normalTriggerSec;
		if (st.accumSec + kEps >= triggerSec)
		{
			const double durSec = elite ? cfg.eliteDurationSec : cfg.normalDurationSec;
			st.immuneDurationTicks = std::max(1, static_cast<int32_t>(std::lround(durSec * 100.0)));
			st.immuneTicks = st.immuneDurationTicks;
			st.accumSec = 0.0;
			st.quietSec = 0.0;
			st.scaledPlantStunTicks = 0;
			st.popupCooldownTicks = std::max(30, static_cast<int32_t>(std::lround(cfg.immunePopupCooldownSec * 100.0)));
			st.triggerBurstTicks = State::TriggerBurstMaxTicks;
			BreakFreeHardCc(z);
			if (!z.IsDeadOrDying())
				SpawnPopup(z, true);
		}
		return;
	}

	if (st.accumSec > 0.0)
	{
		if (st.quietSec + kEps >= cfg.decayDelaySec)
		{
			st.accumSec = std::max(0.0, st.accumSec - cfg.decayRatePerSec * kTickSec);
			if (st.accumSec <= kEps)
			{
				st.accumSec = 0.0;
				st.quietSec = 0.0;
			}
		}
		else
		{
			st.quietSec += kTickSec;
		}
	}

	if (st.accumSec <= 0.0 && st.immuneTicks == 0 && st.triggerBurstTicks == 0 && st.popupCooldownTicks == 0)
		table.erase(it);
}

bool TryBlockHardCc(Zombie& z)
{
	if (IsExempt(z))
		return false;

	const ZombieID id = ResolveZombieId(z);
	if (id == ZOMBIEID_NULL)
		return false;

	auto& table = StateTable();
	const auto it = table.find(Key{z.mBoard, static_cast<uint32_t>(id)});
	if (it == table.end() || !IsStateValidFor(it->second, z))
		return false;

	State& st = it->second;
	if (st.immuneTicks <= 0)
		return false;

	if (st.popupCooldownTicks <= 0)
	{
		const auto cfg = ActiveGameConfig::ZombieCcImmunity();
		st.popupCooldownTicks = std::max(0, static_cast<int32_t>(std::lround(cfg.immunePopupCooldownSec * 100.0)));
		SpawnPopup(z, false);
	}
	return true;
}

void OnPlantStunApplied(Zombie& z, int32_t appliedTicks, bool scaledByHeavyTenacity)
{
	if (!scaledByHeavyTenacity || appliedTicks <= 0 || IsExempt(z))
		return;

	const ZombieID id = ResolveZombieId(z);
	if (id == ZOMBIEID_NULL)
		return;

	auto& table = StateTable();
	const Key key{z.mBoard, static_cast<uint32_t>(id)};
	auto it = table.find(key);
	if (it == table.end())
	{
		it = table.emplace(key, State{}).first;
		StampState(it->second, z);
	}
	else if (!IsStateValidFor(it->second, z))
	{
		it->second = State{};
		StampState(it->second, z);
	}
	else
	{
		it->second.lastSeenAge = z.mZombieAge;
	}

	if (it->second.immuneTicks > 0)
		return;
	it->second.scaledPlantStunTicks = std::max(it->second.scaledPlantStunTicks, appliedTicks);
}

bool IsImmune(const Zombie& z)
{
	if (IsExempt(z))
		return false;
	const State* st = TryGet(z);
	return st != nullptr && st->immuneTicks > 0;
}

void TickBoardPopups(const Board& board)
{
	auto& popups = PopupTable();
	const auto it = popups.find(&board);
	if (it == popups.end())
		return;
	auto& list = it->second;
	for (auto& p : list)
		++p.ageTicks;
	std::erase_if(list, [](const Popup& p) { return p.ageTicks >= p.maxTicks; });
	if (list.empty())
		popups.erase(it);
}

void Erase(const Board* board, ZombieID id)
{
	if (!board || id == ZOMBIEID_NULL)
		return;
	StateTable().erase(Key{board, static_cast<uint32_t>(id)});
}

void Erase(const Zombie& z)
{
	if (!z.mBoard)
		return;
	const ZombieID id = ResolveZombieId(z);
	if (id != ZOMBIEID_NULL)
		StateTable().erase(Key{z.mBoard, static_cast<uint32_t>(id)});
}

void ClearBoard(const Board* board)
{
	if (!board)
		return;
	std::erase_if(StateTable(), [board](const auto& entry) { return entry.first.board == board; });
	PopupTable().erase(board);
}

const State* TryGet(const Zombie& z)
{
	if (!z.mBoard)
		return nullptr;
	const ZombieID id = ResolveZombieId(z);
	if (id == ZOMBIEID_NULL)
		return nullptr;
	const auto& table = StateTable();
	const auto it = table.find(Key{z.mBoard, static_cast<uint32_t>(id)});
	if (it == table.end() || !IsStateValidFor(it->second, z))
		return nullptr;
	return &it->second;
}

size_t BoardEntryCount(const Board* board)
{
	if (!board)
		return 0;
	size_t count = 0;
	for (const auto& entry : StateTable())
		if (entry.first.board == board)
			++count;
	return count;
}

size_t BoardPopupCount(const Board* board)
{
	if (!board)
		return 0;
	const auto& popups = PopupTable();
	const auto it = popups.find(board);
	return it == popups.end() ? 0 : it->second.size();
}

size_t TotalEntryCount()
{
	return StateTable().size();
}

bool HasBoardVisuals(const Board* board)
{
	if (!board)
		return false;
	if (BoardPopupCount(board) > 0)
		return true;
	for (const auto& entry : StateTable())
		if (entry.first.board == board)
			return true;
	return false;
}

Sexy::Color ComputeImmuneBodyGlow(uint32_t boardTick, int fadeAlpha) noexcept
{
	const float wave = 0.5f + 0.5f * std::sin(static_cast<float>(boardTick % 36000u) * 0.06f);
	const int r = static_cast<int>(std::lround(72.0f + 56.0f * wave));
	const int g = static_cast<int>(std::lround(56.0f + 46.0f * wave));
	const int b = static_cast<int>(std::lround(16.0f + 32.0f * wave));
	return Sexy::Color(r, g, b, std::clamp(fadeAlpha, 0, 255));
}

void DrawOverlayVisual(Sexy::Graphics* g, const VisualState& state,
	int shieldCenterX, int shieldCenterY,
	float burstCenterX, float burstCenterY,
	uint32_t boardTick, bool reducedEffects)
{
	if (!g)
		return;

	auto& cache = SharedCache();
	Sexy::MemoryImage* bandTex = cache.EnsureRingBandTexture();
	Sexy::MemoryImage* shieldTex = cache.EnsureShieldTexture();

	// 1. Trigger expanding golden ripple wave at zombie body center (suppressed under low_fx_mode).
	if (!reducedEffects && state.triggerBurstTicks > 0.0f && bandTex)
	{
		const float p = std::clamp(
			1.0f - state.triggerBurstTicks / static_cast<float>(State::TriggerBurstMaxTicks),
			0.0f, 1.0f);
		const float easeOut = 1.0f - (1.0f - p) * (1.0f - p);
		const float radius = 18.0f + 38.0f * easeOut;
		const float thickness = 4.5f * (1.0f - 0.50f * p);
		const int alpha = static_cast<int>(std::lround(215.0f * (1.0f - p) * (1.0f - p)));
		if (alpha > 2)
		{
			DrawRadialArc(g, bandTex, burstCenterX, burstCenterY,
				radius + thickness * 0.5f, std::max(2.0f, radius - thickness * 0.5f),
				1.0f, Sexy::Color(255, 224, 118, alpha), Sexy::Graphics::DRAWMODE_ADDITIVE);
		}
	}

	// 2. Active CC immunity: gold shield + clockwise countdown ring (always shown, including low_fx_mode).
	if (state.activeImmune && state.immuneTicks > 0.0f)
	{
		const float remainRatio = std::clamp(
			state.immuneTicks / std::max(1.0f, state.immuneDurationTicks),
			0.0f, 1.0f);
		if (bandTex)
		{
			DrawRadialArc(g, bandTex, static_cast<float>(shieldCenterX), static_cast<float>(shieldCenterY),
				9.5f, 7.0f, 1.0f, Sexy::Color(28, 20, 8, 165), Sexy::Graphics::DRAWMODE_NORMAL);
			DrawRadialArc(g, bandTex, static_cast<float>(shieldCenterX), static_cast<float>(shieldCenterY),
				9.5f, 7.0f, remainRatio, Sexy::Color(255, 210, 76, 240), Sexy::Graphics::DRAWMODE_NORMAL);
		}
		if (shieldTex && shieldTex->mWidth > 0 && shieldTex->mHeight > 0)
		{
			const int prevMode = g->GetDrawMode();
			const bool prevLinear = g->GetLinearBlend();
			const bool prevFast = g->GetFastStretch();
			const bool prevColorize = g->GetColorizeImages();
			g->SetDrawMode(Sexy::Graphics::DRAWMODE_NORMAL);
			g->SetLinearBlend(true);
			g->SetFastStretch(false);
			g->SetColorizeImages(false);
			constexpr int kDrawW = 13;
			constexpr int kDrawH = 14;
			g->DrawImage(shieldTex,
				Sexy::Rect(shieldCenterX - kDrawW / 2, shieldCenterY - kDrawH / 2, kDrawW, kDrawH),
				Sexy::Rect(0, 0, shieldTex->mWidth, shieldTex->mHeight));
			g->SetColorizeImages(prevColorize);
			g->SetFastStretch(prevFast);
			g->SetLinearBlend(prevLinear);
			g->SetDrawMode(prevMode);
		}
		return;
	}

	// 3. Warning charge ring at 70%-100% accumulation (suppressed under low_fx_mode).
	if (!reducedEffects && state.warning && state.warningRatio > 0.0f && bandTex)
	{
		const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(boardTick % 36000u) * 0.14f);
		const int alpha = static_cast<int>(std::lround(95.0f + 65.0f * pulse));
		DrawRadialArc(g, bandTex, static_cast<float>(shieldCenterX), static_cast<float>(shieldCenterY),
			8.5f, 6.2f, std::clamp(state.warningRatio, 0.0f, 1.0f),
			Sexy::Color(255, 210, 76, alpha), Sexy::Graphics::DRAWMODE_NORMAL);
	}
}

void DrawZombieOverlay(Sexy::Graphics* g, const Zombie& z,
	int shieldCenterX, int shieldCenterY,
	float burstCenterX, float burstCenterY,
	uint32_t boardTick, bool reducedEffects)
{
	if (!g || IsExempt(z))
		return;
	const State* st = TryGet(z);
	if (!st)
		return;

	VisualState vis{};
	vis.triggerBurstTicks = static_cast<float>(std::max(0, st->triggerBurstTicks));
	if (st->immuneTicks > 0)
	{
		vis.activeImmune = true;
		vis.immuneTicks = static_cast<float>(st->immuneTicks);
		vis.immuneDurationTicks = static_cast<float>(std::max(1, st->immuneDurationTicks));
	}
	else if (st->accumSec > 0.0)
	{
		const auto cfg = ActiveGameConfig::ZombieCcImmunity();
		const double triggerSec = z.IsEliteOrGiant() ? cfg.eliteTriggerSec : cfg.normalTriggerSec;
		const float ratio = static_cast<float>(st->accumSec / std::max(0.1, triggerSec));
		if (ratio >= static_cast<float>(cfg.warningThresholdRatio))
		{
			vis.warning = true;
			vis.warningRatio = std::clamp(ratio, 0.0f, 1.0f);
		}
	}
	DrawOverlayVisual(g, vis, shieldCenterX, shieldCenterY, burstCenterX, burstCenterY, boardTick, reducedEffects);
}

void DrawPopupVisual(Sexy::Graphics* g, LawnApp& app, const PopupVisual& pop)
{
	if (!g)
		return;
	Sexy::_Font* font = RelaySlateUi::HudFont(pop.isTrigger ? 15 : 13);
	if (!font)
		return;
	const std::string label = pop.isTrigger
		? app.GetString("ZOMBIE_CC_IMMUNITY", "Unstoppable")
		: app.GetString("ZOMBIE_CC_IMMUNITY_BLOCKED", "Immune");
	if (label.empty())
		return;

	const float p = std::clamp(pop.ageTicks / std::max(1.0f, pop.maxTicks), 0.0f, 1.0f);
	const float rise = 22.0f * (1.0f - (1.0f - p) * (1.0f - p));
	const float fade = p < 0.65f ? 1.0f : (1.0f - p) / 0.35f;
	const int alpha = std::clamp(static_cast<int>(std::lround(255.0f * fade)), 0, 255);
	if (alpha <= 2)
		return;

	const int textW = font->StringWidth(label);
	const int drawX = static_cast<int>(std::lround(pop.x)) - textW / 2;
	const int drawY = static_cast<int>(std::lround(pop.y - rise));
	const Sexy::Color outlineCol = pop.isTrigger
		? Sexy::Color(32, 20, 6, alpha)
		: Sexy::Color(18, 22, 30, alpha);
	const Sexy::Color fillCol = pop.isTrigger
		? Sexy::Color(245, 215, 110, alpha)
		: Sexy::Color(230, 236, 245, alpha);

	Sexy::Graphics textG(*g);
	textG.SetFont(font);
	textG.SetColor(outlineCol);
	textG.DrawString(label, drawX - 1, drawY);
	textG.DrawString(label, drawX + 1, drawY);
	textG.DrawString(label, drawX, drawY - 1);
	textG.DrawString(label, drawX, drawY + 1);
	textG.SetColor(fillCol);
	textG.DrawString(label, drawX, drawY);
}

bool IsPopupOccluded(const Popup& pop, Board& board, int darkAlpha,
	std::span<const LawnEnvironment::LightSource> lights)
{
	float bx = pop.bodyX;
	float by = pop.bodyY;
	int row = pop.row;
	float posX = bx - 44.0f;
	if (pop.zombieId != 0)
	{
		if (Zombie* z = board.ZombieTryToGet(static_cast<ZombieID>(pop.zombieId)); z && !z->mDead)
		{
			if (z->GetWidescreenSpawnFadeAlpha() < 180)
				return true;
			row = z->mRow;
			posX = z->mPosX;
			bx = z->mPosX + z->GetKnockbackDrawOffset() + 44.0f;
			by = z->mPosY + board.SnowSlideOffset(z) + 55.0f;
		}
	}
	if (row >= 0 && board.IsWidescreenBushActiveForRow(row) && posX > WidescreenBush::kHudSuppressX)
		return true;
	if (board.IsPointInFog(bx, by))
		return true;
	if (LawnEnvironment::IsPointInLightningDarkness(bx, by, darkAlpha, lights))
		return true;
	return false;
}

void DrawBoardPopups(Sexy::Graphics* g, Board& board, int darkAlpha,
	std::span<const LawnEnvironment::LightSource> lights)
{
	if (!g || !board.mApp)
		return;
	const auto& popups = PopupTable();
	const auto it = popups.find(&board);
	if (it == popups.end() || it->second.empty())
		return;

	for (const Popup& pop : it->second)
	{
		if (IsPopupOccluded(pop, board, darkAlpha, lights))
			continue;
		DrawPopupVisual(g, *board.mApp, PopupVisual{
			pop.x, pop.y, static_cast<float>(pop.ageTicks), static_cast<float>(pop.maxTicks), pop.isTrigger
		});
	}
}

void ReleaseSharedResources()
{
	SharedCache().Release();
}
} // namespace ZombieCcImmunitySideTable
