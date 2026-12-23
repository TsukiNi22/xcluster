/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Burn.hpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#ifndef BURN_H
    #define BURN_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    #define _Attribute
    #include <utils/utils.hpp>           // _cold, _nodiscard
    #include "../base/Types.hpp"         // cluster::Json
    #include <cstdint>                   // std::int64_t
    #include <utility>                   // std::pair
    #include <string>                    // std::string
    #include <vector>                    // std::vector
    #include <map>                       // std::map

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

// One value of a window as the account told it: when, its used part (0..1), the reset of its period (unix s, 0 unknown), the
// counted tokens of the period then (-1: not told)
struct Reading {std::int64_t at = 0; double used = -1.0; std::int64_t reset = 0; double counted = -1.0;};

//----------------------------------------------------------------//
/* TYPEDEF */

using Readings = std::map<std::string, std::vector<cluster::Reading>>; // window name -> the readings of its period, oldest first

//----------------------------------------------------------------//
/* FUNCTION */

// a reading kept: a new period (another reset) drops the ones before, an older one is ignored, the history is bounded
_cold void reading_add(std::vector<cluster::Reading>& history, const cluster::Reading& seen);
// What one point of the window cost lately: the counted tokens between the newest reading told with them and one 3 points under
// it (0: not told, or too little move). It scales what fills the time since the last reading
_cold _nodiscard double recent_scale(const std::vector<cluster::Reading>& history);
// The burn rate (A.d): how fast the account's readings of the 5h and 7d windows move, never the token counts. Json: {minutes, usd_h,
// usd_day, windows: [{name, used, reset, measuring, per_h, low, high, out, out_late, holds}]} (per_h in % of the window per hour,
// low / high its range; out / out_late: the earliest / latest run-out, 0: none; holds: it lasts until the reset)
_cold _nodiscard cluster::Json burn_compute(const double usd, const int minutes, const cluster::Readings& readings, const std::int64_t now);
// "5h 7.5-10%/h, out 20:46-21:58 (reset 22:00) · 7d measuring…" | "~$0.80/h, ~$19/day"
_cold _nodiscard std::string burn_text(const cluster::Json& burn, const bool api, const std::int64_t now = 0);
// the same as short label / value rows, for a narrow panel: {"burn 7d", "~2.2%/h"}, {"  out", "~Thu 17:50"}, {"  reset", "Tue 15:00"}
_cold _nodiscard std::vector<std::pair<std::string, std::string>> burn_rows(const cluster::Json& burn, const bool api, const std::int64_t now = 0);

} // namespace end
#endif /* BURN_H */
