// Standalone C++20 test. Link with RelayUpdate.cpp and define PVZ_RELAY_ONLINE.
// The clock and FFI below deliberately replace SDL and the network library.
#include "Lawn/System/RelayCoop.h"
#include "Lawn/System/RelayUpdate.h"
#include "Lawn/Widget/CoopHudLayout.h"
#include <SDL3/SDL.h>
#include <cassert>
#include <cstring>

std::span<const RelayPerkDefinition> GetRelayPerkDefinitions() { return {}; }

static void CheckHud()
{
	using namespace RelayCoop;
	for (int margin : {0, 133})
		for (int count = 1; count <= 11; ++count)
			for (bool glove : {false, true})
			{
				const auto l = CoopHudLayout::ForViewport(count, -margin, 800 + margin, glove);
				assert(l.coopGap >= 16 && l.cardPitch > 0);
				assert(l.BankX(1) == l.ToolX(0) + (glove ? 2 : 1) * CoopHudLayout::ToolWidth + l.coopGap);
				assert(l.End() <= l.RightAnchor(798) - CoopHudLayout::MenuWidth - 12);
				assert(l.p1Count + l.p2Count == count);
			}

	DualHudState hud;
	hud.superGloveReady = true;
	const auto legacy = EncodeHud(hud);
	assert(legacy.size() == 33 && legacy.back() == 32 && !DecodeHud(legacy)->superGloveOwned);
	hud.superGloveOwned = true;
	hud.heldAugments.emplace();
	hud.giftWaitSeconds = 10;
	for (int ticks : {0, 1, 500, 10000, 10001})
	{
		hud.superGloveCooldown = static_cast<uint16_t>(ticks);
		hud.superGloveReady = ticks == 0;
		const auto bytes = EncodeHud(hud);
		const auto decoded = DecodeHud(bytes);
		assert(!DecodeHud(bytes.substr(0, 34)));
		assert(!DecodeHud(bytes.substr(0, bytes.size() - 1)));
		if (ticks > 10000)
			assert(!decoded);
		else
		{
			assert(decoded && decoded->superGloveOwned && decoded->superGloveCooldown == ticks);
			assert(decoded->superGloveReady == (ticks == 0) && decoded->giftWaitSeconds == 10);
		}
	}
}

static Uint64 clockMs = 1;
static int requests = 0;
static std::string response, validator;
struct PvzOnlineUpdateCheck {};
struct PvzOnlineUpdateDownload;
extern "C" {
	Uint64 SDLCALL SDL_GetTicks() { return clockMs; }
	Sint32 SDLCALL SDL_rand(Sint32 n) { assert(n == 120001); return n / 2; }
	PvzOnlineUpdateCheck* pvz_online_update_check_open(const char* tag)
	{
		++requests;
		validator = tag ? tag : "";
		return new PvzOnlineUpdateCheck;
	}
	void pvz_online_update_check_free(PvzOnlineUpdateCheck* check) { delete check; }
	void pvz_online_update_download_free(PvzOnlineUpdateDownload*) {}
	std::ptrdiff_t pvz_online_update_check_poll(PvzOnlineUpdateCheck*, unsigned char* out, size_t capacity)
	{
		assert(response.size() <= capacity);
		std::memcpy(out, response.data(), response.size());
		const auto size = response.size();
		response.clear();
		return size;
	}
}

int main()
{
	CheckHud();
	RelayUpdate::Manager manager;
	manager.StartCheck("1");
	manager.CheckNow();
	assert(requests == 1 && validator.empty());
	response = "NOT_MODIFIED\n-\n";
	manager.Poll(false);
	assert(requests == 2 && validator.empty());
	response = "NOT_MODIFIED\n-\n";
	manager.Poll(false);
	assert(requests == 2 && manager.GetStatus() == RelayUpdate::Status::CheckFailed);
	for (int delay : {60000, 180000, 600000, 600000})
	{
		const int previous = requests;
		clockMs += delay - 1;
		manager.Poll(false);
		assert(requests == previous);
		++clockMs;
		manager.Poll(false);
		assert(requests == previous + 1);
		response = "ERR TIMEOUT\n";
		manager.Poll(false);
	}
	manager.CheckNow();
	response = "OK\n32 34 61 aa 62 bb - 227622\n";
	manager.Poll(false);
	assert(manager.HasUpdate() && manager.PendingPopup());
	manager.Dismiss();
	clockMs += 179999;
	manager.CheckOnSceneChange();
	assert(!manager.PendingPopup() && manager.GetStatus() == RelayUpdate::Status::OptionalAvailable);
	++clockMs;
	manager.CheckOnSceneChange();
	assert(validator == "\"v\"");
	response = "NOT_MODIFIED\n-\n";
	manager.Poll(false);
	assert(manager.HasUpdate() && !manager.PendingPopup());
	clockMs += 599999;
	manager.Poll(false);
	assert(manager.GetStatus() == RelayUpdate::Status::OptionalAvailable);
	++clockMs;
	manager.Poll(false);
	assert(manager.GetStatus() == RelayUpdate::Status::Checking && validator == "\"v\"");
	response = "OK\n33 34 61 aa 62 bb - -\n";
	manager.Poll(true);
	assert(manager.GetManifest().latestVersion == "2");
	manager.Poll(false);
	assert(manager.PendingPopup() && manager.GetManifest().latestVersion == "3");
	manager.CheckNow();
	assert(validator.empty());
}
