#include "Lawn/System/RelayCloudSaveJson.h"
#include "Lawn/System/RelayCloudSaveLayout.h"
#include "Lawn/System/PlantStarSave.h"
#include "Lawn/System/CustomMinigameSave.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

int main()
{
	using namespace RelayCloudSave;
	using namespace RelayCloudSaveLayout;

	// 1. Settings JSON parsing
	{
		Settings s;
		assert(ParseSettings(R"({"client_uid":"11111111-2222-4333-8444-555555555555","cloud_save_key":"secret-k"})", s));
		assert(s.clientUid == "11111111-2222-4333-8444-555555555555");
		assert(s.cloudSaveKey == "secret-k");

		Settings sNull;
		assert(ParseSettings(R"({"client_uid":"11111111-2222-4333-8444-555555555555","cloud_save_key":null})", sNull));
		assert(sNull.cloudSaveKey.empty());
	}

	// 2. NormalizeSaveCode & TrimText
	{
		assert(NormalizeSaveCode("  ab12cd34 \r\n") == "AB12-CD34");
		assert(NormalizeSaveCode("ab12-cd34") == "AB12-CD34");
		assert(TrimText("  \tkey-123\r\n ") == "key-123");
	}

	// 3. RESTORE_BUILD payload parsing
	{
		RestoreBuild rb;
		rb.seatId = 2;
		rb.runId = "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee";
		rb.stageIndex = 5;
		const char* payload = R"({
			"owned_seeds":[0,1,4,48,53,75],
			"held_augments":[{"tier":1,"id":"damage","from_transmutation":false},{"tier":3,"id":"bottomless_pocket","from_transmutation":true},{"tier":2,"id":"reserve","from_transmutation":false}],
			"transmutation_used":true,
			"base_seed_slots":10,
			"bonus_slot_index":10,
			"skip_stage_rewards":true
		})";
		assert(ParseRestoreBuild(payload, rb));
		assert(rb.seatId == 2);
		assert(rb.ownedSeeds.size() == 6 && rb.ownedSeeds[4] == 53 && rb.ownedSeeds[5] == 75);
		assert(rb.heldAugments.size() == 3);
		assert(rb.heldAugments[1].fromTransmutation && rb.heldAugments[1].tier == 3 && rb.heldAugments[1].id == "bottomless_pocket");
		assert(rb.transmutationUsed);
		assert(rb.baseSeedSlots == 10);
		assert(rb.bonusSlotIndex == 10);
		assert(rb.skipStageRewards);
	}

	// 4. ROOM_STATE payload parsing (including missing_extensions and Unicode nickname)
	{
		RoomState rs;
		const char* payload = R"({
			"is_resumed_room":true,
			"resume_save_code":"ABCD-EFGH",
			"resume_stage_index":6,
			"resume_total_stages":9,
			"resume_mowers_remaining":4,
			"resume_mowers_total":5,
			"recommended_coop_seat":1,
			"save_seat_preview":[
				{"seat_id":1,"last_nickname":"\u5f20\u4e09","coop_partner_nickname":"\u674e\u56db","level":5,"card_slot_limit":11,"unlocked_plant_count":14,"core_hexes":[{"tier":3,"id":"bottomless_pocket","from_transmutation":true}]}
			],
			"missing_extensions":[
				{"seat_id":2,"player_name":"Bob","is_coop_partner":false,"missing_slots":[0,2,3,6]}
			]
		})";
		assert(ParseRoomState(payload, rs));
		assert(rs.isResumedRoom);
		assert(rs.resumeSaveCode == "ABCD-EFGH");
		assert(rs.resumeStageIndex == 6 && rs.resumeTotalStages == 9);
		assert(rs.resumeMowersRemaining == 4 && rs.resumeMowersTotal == 5);
		assert(rs.recommendedCoopSeat == 1);
		assert(rs.seatPreviews.size() == 1);
		assert(rs.seatPreviews[0].lastNickname == "张三");
		assert(rs.seatPreviews[0].coopPartnerNickname == "李四");
		assert(rs.seatPreviews[0].cardSlotLimit == 11);
		assert(rs.missingExtensions.size() == 1);
		assert((rs.missingExtensions[0].missingSlots == std::vector<int>{0, 2, 3, 6}));
	}

	// 5. AuthResult parsing
	{
		AuthResult auth;
		const char* payload = R"({
			"valid":true,
			"error":null,
			"max_slots":3,
			"slots":[
				{"slot_index":1,"save_code":"1234-5678","updated_at":1760000000,"snapshot_seq":4,"summary":{
					"difficulty":2,"difficulty_name":"Hard","stage_index":6,"total_stages":9,
					"seat_count":2,"lawn_rows":5,"used_mower_rows":1,"mowers_remaining":4,"mowers_total":5,
					"active_mutator_id":null,"enemy_hexes":[],"seats":[]
				}}
			]
		})";
		assert(ParseAuthResult(payload, auth));
		assert(auth.valid && auth.maxSlots == 3 && auth.slots.size() == 1);
		assert(auth.slots[0].saveCode == "1234-5678");
		assert(auth.slots[0].summary.stageIndex == 6 && auth.slots[0].summary.totalStages == 9);
	}

	// 6. Layout bounds & non-overlap checks (4:3 800x600 & 16:9 panoramic logical space)
	{
		const Box screen{0, 0, 800, 600};

		// Lobby top pills: LAN hides cloudPill; Public shows both without overlap
		const auto lanPills = ComputeLobbyTopPills(360, 80, 660, false);
		assert(lanPills.cloudPill.Empty());
		assert(lanPills.serverPill.Inside(screen));

		const auto pubPills = ComputeLobbyTopPills(360, 80, 660, true);
		assert(!pubPills.cloudPill.Empty());
		assert(!pubPills.serverPill.Overlaps(pubPills.cloudPill));
		assert(pubPills.serverPill.Inside(screen) && pubPills.cloudPill.Inside(screen));

		// Resumed waiting room banner & missing-extensions box
		const Box lobbyPanel{120, 120, 560, 315};
		const auto wr = ComputeWaitingRoomCloudBar(lobbyPanel, true);
		assert(wr.banner.Inside(lobbyPanel));
		assert(wr.copyCodePill.Inside(wr.banner));
		assert(wr.missingBox.Inside(lobbyPanel));
		assert(!wr.banner.Overlaps(wr.missingBox));

		// In-game Cloud HUD (800x600 logical coordinate system used in both 4:3 and 16:9)
		const Box seedBank{0, 0, 530, 87};
		const Box menuButton{640, 0, 160, 46};
		const auto hud = ComputeInGameCloudHud(800, 600, true, true);
		assert(hud.toast.Inside(screen) && hud.button.Inside(screen));
		assert(!hud.toast.Overlaps(seedBank));
		assert(!hud.toast.Overlaps(menuButton));
		assert(!hud.button.Overlaps(seedBank));
		assert(!hud.button.Overlaps(menuButton));
		assert(!hud.toast.Overlaps(hud.button));

		// Main menu tilted 3/4 dual-slot Online / Cloud small gravestone layout (800x600 grounded foreground dirt)
		{
			const Box zenCan{
				71 + static_cast<int>(MainMenuRelayGraveLayout::ZenGardenTrackOffsetX),
				41 + static_cast<int>(MainMenuRelayGraveLayout::ZenGardenTrackOffsetY), 130, 130};
			const Box almanac{
				71 + static_cast<int>(MainMenuRelayGraveLayout::AlmanacTrackOffsetX),
				41 + static_cast<int>(MainMenuRelayGraveLayout::AlmanacTrackOffsetY), 99, 99};
			const Box store{
				71 + static_cast<int>(MainMenuRelayGraveLayout::StoreTrackOffsetX),
				41 + static_cast<int>(MainMenuRelayGraveLayout::StoreTrackOffsetY), 130, 89};
			const Box options{565, 490, 81, 31};
			const Box waterBubble{zenCan.x + MainMenuRelayGraveLayout::WaterBubbleOffsetX,
				zenCan.y + MainMenuRelayGraveLayout::WaterBubbleOffsetY, 50, 50};
			const auto gl = ComputeMainMenuRelayGraveLayout(
				71 + static_cast<int>(MainMenuRelayGraveLayout::TrackOffsetX),
				41 + static_cast<int>(MainMenuRelayGraveLayout::TrackOffsetY));
			assert(gl.graveRect.Inside(screen));
			assert(gl.graveRect.Bottom() >= 520 && gl.graveRect.Bottom() <= 530);
			assert(gl.onlineSlab.Inside(gl.graveRect));
			assert(gl.cloudSlab.Inside(gl.graveRect));
			const auto uc = gl.onlineQuad.Center();
			const auto lc = gl.cloudQuad.Center();
			assert(gl.onlineQuad.Contains(uc.x, uc.y) && !gl.cloudQuad.Contains(uc.x, uc.y));
			assert(gl.cloudQuad.Contains(lc.x, lc.y) && !gl.onlineQuad.Contains(lc.x, lc.y));
			// Left 3D shaded stone wall (~u=0.12) must NOT trigger either tilted slab quad
			const float sideWallX = gl.graveRect.x + gl.graveRect.w * 0.12f;
			assert(!gl.onlineQuad.Contains(sideWallX, uc.y));
			assert(!gl.cloudQuad.Contains(sideWallX, lc.y));
			// Zero hitbox overlap with watering can, almanac, store, options, or waterdrop bubble
			assert(!gl.onlineSlab.Overlaps(zenCan) && !gl.cloudSlab.Overlaps(zenCan));
			assert(!gl.onlineSlab.Overlaps(almanac) && !gl.cloudSlab.Overlaps(almanac));
			assert(!gl.onlineSlab.Overlaps(store) && !gl.cloudSlab.Overlaps(store));
			assert(!store.Overlaps(options));
			assert(!gl.graveRect.Overlaps(waterBubble));
		}

		// Unified Cloud Save Center dialog (bound & unbound states)
		const Box dlgContent{118, 116, 564, 376};
		const auto rdl = ComputeResumeDialogLayout(dlgContent.x, dlgContent.y, dlgContent.w, true, true);
		assert(rdl.statusBar.Inside(screen) && rdl.keyActionButton.Inside(rdl.statusBar));
		assert(!rdl.statusPill.Overlaps(rdl.keyActionButton));
		assert(rdl.syncSection.Inside(screen) && rdl.syncNowButton.Inside(rdl.syncSection));
		assert(!rdl.syncTextArea.Overlaps(rdl.syncNowButton));
		assert(!rdl.statusBar.Overlaps(rdl.syncSection));
		assert(!rdl.syncSection.Overlaps(rdl.topSection));
		assert(rdl.topSection.Inside(screen) && rdl.bottomSection.Inside(screen));
		assert(!rdl.topSection.Overlaps(rdl.bottomSection));
		assert(rdl.totalHeight <= 376);
		for (int i = 0; i < 3; ++i)
		{
			assert(rdl.slotCards[i].Inside(rdl.topSection));
			assert(rdl.slotResumeButtons[i].Inside(rdl.slotCards[i]));
			if (i > 0)
				assert(!rdl.slotCards[i].Overlaps(rdl.slotCards[i - 1]));
		}
		for (const auto& control : {rdl.codeField, rdl.pasteCodeButton, rdl.loadCreateButton})
		{
			assert(control.Inside(rdl.bottomSection));
			assert(!control.Overlaps(rdl.saveProgressToggle));
		}
		assert(!rdl.codeField.Overlaps(rdl.pasteCodeButton));
		assert(!rdl.pasteCodeButton.Overlaps(rdl.loadCreateButton));
		const auto rdlUnbound = ComputeResumeDialogLayout(dlgContent.x, dlgContent.y, dlgContent.w, false, false);
		assert(rdlUnbound.totalHeight < rdl.totalHeight);
		assert(rdlUnbound.bindKeyButton.Inside(rdlUnbound.topSection));

		// Extended RelayCloudKeyDialog layout (with profile sync section)
		const Box keyDlg{165, 110, 470, 320};
		const auto kdl = ComputeKeyDialogLayout(keyDlg.x, keyDlg.y, keyDlg.w, 40, true);
		assert(kdl.keyField.Inside(screen) && kdl.pasteButton.Inside(screen));
		assert(kdl.verifyButton.Inside(screen) && kdl.unbindButton.Inside(screen));
		assert(kdl.syncSection.Inside(screen) && kdl.syncButton.Inside(kdl.syncSection));
		assert(kdl.syncStatusRow.Inside(kdl.syncSection));
		assert(!kdl.keyField.Overlaps(kdl.pasteButton));
		assert(!kdl.verifyButton.Overlaps(kdl.unbindButton));
		assert(!kdl.verifyButton.Overlaps(kdl.syncSection));
		assert(!kdl.syncStatusRow.Overlaps(kdl.syncButton));
		assert(!kdl.syncSection.Overlaps(kdl.statusRow));
		assert(!kdl.statusRow.Overlaps(kdl.hintRow));
		assert(kdl.hintRow.Inside(screen));
	}

	// 7. CustomMinigameSave 6th-slot ("waterway_tracks") persistence, MergeRecords, and mWritable protection
	{
		namespace fs = std::filesystem;
		const fs::path dir = fs::temp_directory_path() / "pvz_cloud_save_test_mini";
		fs::remove_all(dir);
		fs::create_directories(dir);
		const fs::path file = dir / "custom-minigames-1.json";

		CustomMinigameSave save;
		save.Load(file);
		assert(save.IsWritable());
		assert(save.ChangeSeq() == 0);
		save.IncrementRecord(GameMode::GAMEMODE_CHALLENGE_WATERWAY_TRACKS);
		save.IncrementRecord(GameMode::GAMEMODE_CHALLENGE_WATERWAY_TRACKS);
		assert(save.ChangeSeq() == 2);
		save.Save();

		CustomMinigameSave reloaded;
		reloaded.Load(file);
		assert(reloaded.GetRecord(GameMode::GAMEMODE_CHALLENGE_WATERWAY_TRACKS) == 2);

		const uint64_t seqBeforeMerge = reloaded.ChangeSeq();
		CustomMinigameSave::Records remote{
			{"waterway_tracks", 1}, // smaller: must not overwrite
			{"new_column", 5},      // larger: must merge
			{"future_mode_v99", 99} // unknown: must ignore
		};
		assert(reloaded.MergeRecords(remote));
		assert(reloaded.GetRecord(GameMode::GAMEMODE_CHALLENGE_WATERWAY_TRACKS) == 2);
		assert(reloaded.GetRecord(GameMode::GAMEMODE_CHALLENGE_NEW_COLUMN) == 5);
		assert(reloaded.ChangeSeq() == seqBeforeMerge); // merge must not dirty local ChangeSeq

		// Higher schema_version -> mWritable == false -> MergeRecords must refuse to overwrite
		const fs::path futureFile = dir / "custom-minigames-future.json";
		{
			std::ofstream ofs(futureFile, std::ios::binary);
			ofs << R"({"schema_version":99,"records":{"new_column":1}})";
		}
		CustomMinigameSave blocked;
		blocked.Load(futureFile);
		assert(!blocked.IsWritable());
		assert(!blocked.MergeRecords({{"new_column", 10}}));

		fs::remove_all(dir);
	}

	// 8. PlantStarSave ExportCounters / MergeCounters (64-bit >2e9, metadata preserved, mWritable guard, in-flight seq)
	{
		namespace fs = std::filesystem;
		const fs::path dir = fs::temp_directory_path() / "pvz_cloud_save_test_stars";
		fs::remove_all(dir);
		fs::create_directories(dir);
		const fs::path file = dir / "relay-stars-1.json";

		PlantStarSave stars;
		stars.Load(file);
		assert(stars.IsWritable());
		assert(stars.ToggleMaxStars());
		assert(stars.MaxStarsEnabled());
		assert(stars.ApplyCoopBatch("room-abc", 3, {{"sunflower", {{"sunProduced", 500}}}}));
		const uint64_t seqAfterCoop = stars.ChangeSeq();
		assert(seqAfterCoop > 0);

		const int64_t hugeDamage = 5'000'000'000LL;
		PlantStarSave::Counters remote{
			{"peashooter", {{"damageDealt", hugeDamage}, {"unknownFutureStat", 999}}},
			{"sunflower", {{"sunProduced", 100}}}, // smaller than local 500
			{"future_plant_x", {{"zombiesKilled", 42}}}
		};
		assert(stars.MergeCounters(remote));
		assert(stars.GetStat("peashooter", "damageDealt") == hugeDamage);
		assert(stars.GetStat("sunflower", "sunProduced") == 500);
		assert(stars.MaxStarsEnabled()); // metadata untouched

		// In-flight dirty protection: local increment bumps ChangeSeq past capturedSeq
		const uint64_t capturedSeq = stars.ChangeSeq();
		stars.RecordStat("peashooter", "zombiesKilled", 1);
		assert(stars.ChangeSeq() > capturedSeq);

		// Reload from disk verifies 64-bit value + max_stars_enabled + coop_receipts persisted atomically
		PlantStarSave reloaded;
		reloaded.Load(file);
		assert(reloaded.GetStat("peashooter", "damageDealt") == hugeDamage);
		assert(reloaded.MaxStarsEnabled());
		assert(reloaded.ApplyCoopBatch("room-abc", 3, {{"sunflower", {{"sunProduced", 999}}}})); // duplicate batch ignored
		assert(reloaded.GetStat("sunflower", "sunProduced") == 500);

		// Higher schema_version -> mWritable == false -> MergeCounters must refuse
		const fs::path futureFile = dir / "relay-stars-future.json";
		{
			std::ofstream ofs(futureFile, std::ios::binary);
			ofs << R"({"schema_version":99,"counters":{}})";
		}
		PlantStarSave blocked;
		blocked.Load(futureFile);
		assert(!blocked.IsWritable());
		assert(!blocked.MergeCounters({{"peashooter", {{"damageDealt", 100}}}}));

		fs::remove_all(dir);
	}

	// 9. ProfileSyncResponse parsing & PollQueryDynamic -2 buffer doubling
	{
		const std::string bigJson = std::string(R"({"revision":12,"changed":true,"updated_at":1760000123,"device_count":2,"max_devices":5,"profile":{"plant_stars":{"peashooter":{"damageDealt":5000000000}},"custom_minigames":{"waterway_tracks":3},"pad":")")
			+ std::string(24 * 1024, 'x') + R"("}})";
		const std::string wire = "OK " + bigJson + "\n";

		std::string buf(16 * 1024, '\0');
		std::string out;
		int calls = 0;
		const int status = PollQueryDynamic(
			[&](unsigned char* dst, std::size_t cap) -> std::ptrdiff_t {
				++calls;
				if (cap < wire.size())
					return -2;
				std::copy(wire.begin(), wire.end(), reinterpret_cast<char*>(dst));
				return static_cast<std::ptrdiff_t>(wire.size());
			},
			buf, out, 128 * 1024);
		assert(status == 1 && calls == 2 && buf.size() == 32 * 1024);
		assert(out == wire);

		ProfileSyncResult parsed;
		assert(ParseProfileSyncResponse(bigJson, parsed));
		assert(parsed.ok && parsed.revision == 12 && parsed.changed);
		assert(parsed.deviceCount == 2 && parsed.maxDevices == 5);
		assert(parsed.profile.plantStars["peashooter"]["damageDealt"] == 5'000'000'000LL);
		assert(parsed.profile.customMinigames["waterway_tracks"] == 3);
	}

	// 10. Primal Sunflower star migration: legacy round counters are cleared once.
	{
		namespace fs = std::filesystem;
		const fs::path dir = fs::temp_directory_path() / "pvz_cloud_save_test_primal_migration";
		fs::remove_all(dir);
		fs::create_directories(dir);
		const fs::path file = dir / "relay-stars-legacy.json";
		{
			std::ofstream ofs(file, std::ios::binary);
			ofs << R"({"schema_version":4,"max_stars_enabled":true,"counters":{"primal_sunflower":{"sunProductionRounds":777,"damageTaken":5},"sunflower":{"sunProduced":12345},"peashooter":{"zombiesKilled":500}},"coop_receipts":{"room-1":2}})";
		}
		auto readAll = [](const fs::path& p) {
			std::ifstream in(p, std::ios::binary);
			return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
		};

		PlantStarSave migrated;
		migrated.Load(file);
		assert(migrated.IsWritable());
		assert(migrated.GetStat("primal_sunflower", "sunProductionRounds") == 0);
		assert(migrated.GetStat("primal_sunflower", "sunProduced") == 0);
		assert(migrated.GetStat("primal_sunflower", "damageTaken") == 5);
		assert(migrated.GetStat("sunflower", "sunProduced") == 12345);
		assert(migrated.GetStat("peashooter", "zombiesKilled") == 500);
		assert(migrated.MaxStarsEnabled());
		// Load persisted the stripped save atomically without waiting for another write.
		std::string persisted = readAll(file);
		assert(persisted.find("sunProductionRounds") == std::string::npos);
		assert(persisted.find("primal_sunflower") != std::string::npos); // retains the unrelated damageTaken stat
		assert(persisted.find("\"sunProduced\":12345") != std::string::npos);
		assert(persisted.find("\"room-1\":2") != std::string::npos);

		PlantStarSave progressed;
		progressed.Load(file);
		assert(progressed.GetStat("primal_sunflower", "sunProduced") == 0);
		progressed.RecordStat("primal_sunflower", "sunProduced", 300000);
		progressed.RecordStat("primal_sunflower", "sunProductionRounds", 50);
		progressed.Save();

		// Reloading new progress must not clear it again or revive the retired key.
		PlantStarSave reloaded;
		reloaded.Load(file);
		assert(reloaded.GetStat("primal_sunflower", "sunProduced") == 300000);
		assert(reloaded.GetStat("primal_sunflower", "sunProductionRounds") == 0);
		assert(readAll(file).find("sunProductionRounds") == std::string::npos);

		// Cloud/coop data carrying the retired key must not re-import or re-persist it.
		const PlantStarSave::Counters remote{
			{"primal_sunflower", {{"sunProductionRounds", 999999}, {"sunProduced", 400000}}}
		};
		assert(reloaded.MergeCounters(remote));
		assert(reloaded.GetStat("primal_sunflower", "sunProduced") == 400000);
		assert(reloaded.GetStat("primal_sunflower", "sunProductionRounds") == 0);
		assert(reloaded.ApplyCoopBatch("room-legacy", 1, {{"primal_sunflower", {{"sunProductionRounds", 888}}}}));
		assert(reloaded.GetStat("primal_sunflower", "sunProductionRounds") == 0);
		const auto exported = reloaded.ExportCounters();
		assert(exported.at("primal_sunflower").find("sunProductionRounds") == exported.at("primal_sunflower").end());
		assert(exported.at("primal_sunflower").at("sunProduced") == 400000);
		assert(readAll(file).find("sunProductionRounds") == std::string::npos);

		// A legacy-only save is cleared to an empty primal_sunflower entry.
		const fs::path legacyOnlyFile = dir / "relay-stars-legacy-only.json";
		{
			std::ofstream ofs(legacyOnlyFile, std::ios::binary);
			ofs << R"({"schema_version":3,"counters":{"primal_sunflower":{"sunProductionRounds":123},"sunflower":{"sunProduced":42}}})";
		}
		PlantStarSave legacyOnly;
		legacyOnly.Load(legacyOnlyFile);
		assert(legacyOnly.GetStat("primal_sunflower", "sunProductionRounds") == 0);
		assert(legacyOnly.GetStat("primal_sunflower", "sunProduced") == 0);
		assert(legacyOnly.GetStat("sunflower", "sunProduced") == 42);
		const std::string legacyOnlyText = readAll(legacyOnlyFile);
		assert(legacyOnlyText.find("sunProductionRounds") == std::string::npos);
		assert(legacyOnlyText.find("primal_sunflower") == std::string::npos);

		fs::remove_all(dir);
	}

	// 11. ProfilePayload quick_chat serialization & response parsing (plus legacy omission fallback)
	{
		ProfilePayload payload;
		payload.quickChat = QuickChatData{1760000500000LL, {"缺阳光！", "小心\"这路\"\\撤退"}};
		const std::string body = SerializeProfilePayload(payload);
		const std::string resp = R"({"revision":15,"changed":true,"updated_at":1760000500,"device_count":2,"max_devices":5,"profile":)" + body + "}";
		ProfileSyncResult parsed;
		assert(ParseProfileSyncResponse(resp, parsed));
		assert(parsed.ok && parsed.profile.quickChat.has_value());
		assert(parsed.profile.quickChat->updatedAt == 1760000500000LL);
		assert(parsed.profile.quickChat->items.size() == 2);
		assert(parsed.profile.quickChat->items[0] == "缺阳光！");
		assert(parsed.profile.quickChat->items[1] == "小心\"这路\"\\撤退");

		ProfileSyncResult legacy;
		assert(ParseProfileSyncResponse(
			R"({"revision":16,"changed":false,"updated_at":1760000501,"device_count":2,"max_devices":5,"profile":{"plant_stars":{},"custom_minigames":{}}})",
			legacy));
		assert(legacy.ok && !legacy.profile.quickChat.has_value());
	}

	return 0;
}
