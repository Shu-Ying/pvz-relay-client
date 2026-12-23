#pragma once

#include "RelayClient.h"
#include "RelaySyncReplicaV2.h"

namespace RelayCoop
{
// Legacy frame ownership stays in the returned stream. Replica views last until the next ingest.
template<class LegacyReader>
RelayClient::CoopStream SelectStream(const RelaySyncV2::ReplicaWorld& rep, uint64_t match, uint64_t now, LegacyReader legacy)
{
	RelayClient::CoopStream stream;
	// A stale anchor still owns the display. Only setup/session reset releases it.
	if (rep.HasValidState())
	{
		stream.v2 = true;
		stream.freshBattle = rep.HasFreshFrame(now);
		stream.frameSeq = rep.LastSeq();
		stream.hotspots = rep.CoopExt().hotspots;
		stream.background = rep.SceneBackground();
		if (const auto& tracks = rep.CoopExt().tracks)
		{
			auto& visuals = stream.tracks.emplace();
			for (size_t i = 0; i < visuals.size(); ++i)
				visuals[i] = {(*tracks)[2 * i], (*tracks)[2 * i + 1]};
		}
	}
	else if (legacy(stream) && stream.curr)
	{
		const auto& frame = *stream.curr;
		if (frame.boardEpoch != match) return {};
		stream.freshBattle = !frame.intro && now >= frame.receivedAtMs && now - frame.receivedAtMs <= 1000;
		stream.frameSeq = frame.frameSeq;
		stream.hotspots = frame.hotspots;
		stream.tracks = frame.waterwayTracks;
		stream.background = frame.background;
	}
	return stream;
}

inline bool StampPlant(std::string& payload, const RelayClient::CoopStream& stream)
{
	if (!stream.freshBattle || !stream.frameSeq) return false;
	AppendLE(payload, stream.frameSeq);
	payload.push_back(1);
	return true;
}
}
