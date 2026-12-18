"""Check Winter Melon base/splash damage and Primal Sunflower star tuning.

Run from an x64 MSVC developer prompt: python tests/BalanceStarTests.py
"""
from pathlib import Path
import json
import re
import subprocess
import tempfile

client = Path(__file__).resolve().parents[1]
repo = client.parent

# --- Projectile damage defaults ---
projectile_source = (client / "src/Lawn/Projectile.cpp").read_text(encoding="utf-8")
definition_block = projectile_source.split(
    "constinit const ProjectileDefinition gProjectileDefinition[] = {", 1)[1].split("\n};", 1)[0]


def definition_line(name: str) -> str:
    matches = [line for line in definition_block.splitlines() if name in line]
    assert len(matches) == 1, f"expected one {name} entry, got {len(matches)}"
    return matches[0]


def field_value(line: str, field: str):
    match = re.search(rf"\.{field}\s*=\s*([A-Za-z0-9_]+)", line)
    return match.group(1) if match else None


wintermelon = definition_line("PROJECTILE_WINTERMELON")
assert field_value(wintermelon, "mDamage") == "100", wintermelon
assert field_value(wintermelon, "mSplashDamage") == "32", wintermelon
assert field_value(wintermelon, "mFreezeBuildupPercent") == "5", wintermelon
assert field_value(wintermelon, "mColdDamage") == "true", wintermelon

melon = definition_line("PROJECTILE_MELON")
assert field_value(melon, "mDamage") == "80", melon
assert field_value(melon, "mSplashDamage") == "26", melon
assert field_value(melon, "mFreezeBuildupPercent") is None, melon
assert field_value(melon, "mColdDamage") is None, melon

# Splash and meteor damage derive from the projectile definition instead of
# hardcoded legacy values.
assert "int aOriginalDamage = aProjectileDef.mDamage;" in projectile_source
assert "int aSplashDamage = aMelon ? aProjectileDef.mSplashDamage : aOriginalDamage / 3;" in projectile_source
assert "int aMaxSplashDamageAmount = aOriginalDamage * 7;" in projectile_source
assert "anIndependentMultiplier *= theProjectile->FamilyDamageMultiplier();" in (
    client / "src/Lawn/Board.cpp").read_text(encoding="utf-8")

# --- Server config: primal sunflower thresholds + document sync ---
config_path = repo / "server/game_config.json"
example_path = repo / "server/game_config.example.json"
config_bytes = config_path.read_bytes()
example_bytes = example_path.read_bytes()
assert config_bytes == example_bytes, "server game_config.json and example must stay identical"

config = json.loads(config_bytes.decode("utf-8"))
expected_thresholds = {
    "1": 300000,
    "2": 2000000,
    "3": 30000000,
}
for tier, threshold in expected_thresholds.items():
    entry = config["plant_stars"]["primal_sunflower"][tier]
    assert entry["threshold"] == threshold, (tier, entry)
assert config["plant_stars"]["primal_sunflower"]["1"]["ratePercent"] == 12
assert config["plant_stars"]["primal_sunflower"]["2"]["healthPercent"] == 50
assert config["plant_stars"]["primal_sunflower"]["2"]["cooldownReducePercent"] == 15
assert config["plant_stars"]["primal_sunflower"]["3"]["giantSunChancePercent"] == 25
assert config["plant_stars"]["primal_sunflower"]["3"]["lossRefundTicks"] == 1000
assert config["plant_stars"]["primal_sunflower"]["3"]["lossRefundCap"] == 50

# Localization: Primal Sunflower reuses the Sun-produced progress wording and
# keeps its star effect strings.
zh = json.loads((repo / "config/relay-zh-CN.json").read_text(encoding="utf-8"))
for key in ("ALMANAC_STAR_SUN_COUNT", "ALMANAC_STAR_SUN_MAX",
            "ALMANAC_STAR_PRIMAL_SUNFLOWER_ONE", "ALMANAC_STAR_PRIMAL_SUNFLOWER_TWO",
            "ALMANAC_STAR_PRIMAL_SUNFLOWER_THREE"):
    assert key in zh, key
for key in ("ALMANAC_STAR_PRIMAL_SUNFLOWER_ONE", "ALMANAC_STAR_PRIMAL_SUNFLOWER_TWO",
            "ALMANAC_STAR_PRIMAL_SUNFLOWER_THREE", "ALMANAC_STAR_SUN_COUNT", "ALMANAC_STAR_SUN_MAX"):
    assert "轮次" not in zh[key], (key, zh[key])

# --- Real PlantStars.cpp line behavior ---
program = r"""
#include "Lawn/System/ActiveGameConfig.h"
#include <string_view>

namespace ActiveGameConfig {
bool HasOverrides() { return false; }
std::uint64_t Revision() { return 0; }
std::int64_t Counter(std::string_view, std::int64_t fallback) { return fallback; }
int Int(std::string_view, int fallback, int, int) { return fallback; }
bool Flag(std::string_view, bool fallback) { return fallback; }
}

#include "Lawn/System/PlantStars.cpp"
#include <cassert>
#include <string_view>

int main() {
    assert(PlantStarPlantKey(SEED_PRIMAL_SUNFLOWER) == "primal_sunflower");
    assert(PlantStarStatKey(PlantStarStat::SunProduced) == "sunProduced");
    const auto* line = FindPlantStarLine(SEED_PRIMAL_SUNFLOWER);
    assert(line != nullptr);
    assert(line->stat == PlantStarStat::SunProduced);
    assert(line->tiers[0].threshold == 300000);
    assert(line->tiers[1].threshold == 2000000);
    assert(line->tiers[2].threshold == 30000000);
    assert(line->tiers[0].ratePercent == 12);
    assert(line->tiers[1].healthPercent == 50 && line->tiers[1].cooldownReducePercent == 15);
    assert(line->tiers[2].ratePercent == 12 && line->tiers[2].healthPercent == 50 &&
        line->tiers[2].cooldownReducePercent == 15 && line->tiers[2].giantSunChancePercent == 25 &&
        line->tiers[2].lossRefundTicks == 1000 && line->tiers[2].lossRefundCap == 50);

    assert(PlantStarLevel(*line, 0) == 0);
    assert(PlantStarLevel(*line, 299999) == 0);
    assert(PlantStarLevel(*line, 300000) == 1);
    assert(PlantStarLevel(*line, 1999999) == 1);
    assert(PlantStarLevel(*line, 2000000) == 2);
    assert(PlantStarLevel(*line, 29999999) == 2);
    assert(PlantStarLevel(*line, 30000000) == 3);
    assert(PlantStarLevel(*line, 300000000) == 3);

    // The regular Sunflower line remains unchanged.
    const auto* sunflower = FindPlantStarLine(SEED_SUNFLOWER);
    assert(sunflower != nullptr && sunflower->stat == PlantStarStat::SunProduced);
    assert(sunflower->tiers[0].threshold == 250000);
    assert(sunflower->tiers[1].threshold == 1500000);
    assert(sunflower->tiers[2].threshold == 10000000);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    Path(tmp, "stars.cpp").write_text(program, encoding="utf-8")
    includes = ["src", "src/SexyAppFramework", "src/SexyAppFramework/platform/default", "../build/windows"]
    subprocess.run(["cl", "/nologo", "/std:c++20", "/EHsc", "/utf-8", "/DNOMINMAX", "/DWINDOWS",
                    *("/I" + str(client / p) for p in includes), "stars.cpp"], cwd=tmp, check=True)
    subprocess.run([str(Path(tmp, "stars.exe"))], cwd=tmp, check=True)
print("BALANCE_STAR_TEST_PASS")
