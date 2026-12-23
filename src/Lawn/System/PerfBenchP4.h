#pragma once

#include "misc/PerfProbe.h"

#include <string_view>

class LawnApp;
class Board;
namespace Sexy { class Graphics; }

namespace PerfBenchP4
{
#if PVZ_PERF_PROBE
bool HandleCmdLineParam(std::string_view param, std::string_view value);
void SetHdPackLoaded(bool loaded);
bool IsRequested();
void OnAppUpdate(LawnApp& app);
void OnBoardUpdateBegin(LawnApp& app, Board& board);
void OnBoardUpdateEnd(LawnApp& app, Board& board);
void CaptureBoardSnapshot(Board& board);
bool DrawReplicaBenchOverlay(LawnApp& app, Sexy::Graphics* g);
#else
inline bool HandleCmdLineParam(std::string_view, std::string_view) { return false; }
inline void SetHdPackLoaded(bool) {}
inline bool IsRequested() { return false; }
inline void OnAppUpdate(LawnApp&) {}
inline void OnBoardUpdateBegin(LawnApp&, Board&) {}
inline void OnBoardUpdateEnd(LawnApp&, Board&) {}
inline void CaptureBoardSnapshot(Board&) {}
inline bool DrawReplicaBenchOverlay(LawnApp&, Sexy::Graphics*) { return false; }
#endif
} // namespace PerfBenchP4
