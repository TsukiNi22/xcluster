/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Shares.hpp

File Description:
##  Who spent what of a window of the account: by the rises of
##  its used part, each one shared between those who spent then
\**************************************************************/

#ifndef SHARES_H
    #define SHARES_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    #define _Attribute
    #include <utils/utils.hpp>           // _cold, _nodiscard
    #include "../base/Types.hpp"         // cluster::Json
    #include <filesystem>                // std::filesystem::path
    #include <functional>                // std::function
    #include <cstdint>                   // std::int64_t
    #include <vector>                    // std::vector
    #include <map>                       // std::map
    #include <set>                       // std::set

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

// One rise of the used part of a window: what was spent from `from` to `at` (unix s) is what made it go up to `used` (0..1,
// code: the part of Claude Code, -1 not told); estimated: the first one known of a window, nothing read before it
struct ShareStep {std::int64_t from = 0; std::int64_t at = 0; double used = 0.0; double code = -1.0; bool estimated = false;};
// The rises of the window now counted: its reset, the last time it was read
struct ShareWindow {std::int64_t reset = 0; std::int64_t seen = 0; std::vector<cluster::ShareStep> steps;};
// The used part shared (0..1): one per row asked, and what no row spent (chats, other computers)
// estimated: a rise from before any reading; mixed: the rows which spent within one same rise, its split by their tokens an estimate
struct ShareParts {std::vector<double> rows; std::vector<bool> estimated; double outside = 0.0; std::set<std::vector<std::size_t>> mixed = {};};

//----------------------------------------------------------------//
/* TYPEDEF */

using ShareSpent = std::map<std::int64_t, double>;  // minute (unix s, its start) -> the counted tokens spent in it

enum class ShareRead {None, Added, Restarted};

//----------------------------------------------------------------//
/* FUNCTION */

// A reading of the account into the window. start: what the window may count from (reset - length, a change of account).
// Restarted: another period, or its used part fell (reset early): every share back to 0
_cold cluster::ShareRead share_read(cluster::ShareWindow& window, const double used, const double code, const std::int64_t reset,
    const std::int64_t at, const std::int64_t start);
// counted from then (0: nothing read)
_cold _nodiscard inline std::int64_t share_start(const cluster::ShareWindow& window) {return window.steps.empty() ? 0 : window.steps.front().from;};
// each rise shared between the rows by what each spent in it: a row that spent nothing keeps its share, whatever the others do.
// The rows are every spender known (their sum is the whole of each rise)
_cold _nodiscard cluster::ShareParts share_split(const cluster::ShareWindow& window, const std::vector<cluster::ShareSpent>& rows);
// the share of the rows `together` (their sum) is an estimate: nothing read before, or a rise split with a row out of them
_cold _nodiscard bool share_estimated(const cluster::ShareParts& parts, const std::vector<std::size_t>& together);
// the parts rounded to `unit` so that they add up to their sum rounded; a part too small for the unit: left as it is
_cold _nodiscard std::vector<double> share_round(const std::vector<double>& parts, const double unit);

_cold _nodiscard cluster::ShareWindow share_window(const cluster::Json& json);
_cold _nodiscard cluster::Json share_json(const cluster::ShareWindow& window);
// The history every xcluster of this user shares: read, changed by `change` (true: written back), under its lock
_cold cluster::Json share_file(const std::filesystem::path& path, const std::function<bool(cluster::Json&)>& change);

} // namespace end
#endif /* SHARES_H */
