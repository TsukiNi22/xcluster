/**************************************************************\
Edition:
##  @date 17/10/2026 by @author Tsukini

File Name:
##  @file Usage.hpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#ifndef USAGE_H
    #define USAGE_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    #define _Attribute
    #include <utils/utils.hpp>           // _cold, _nodiscard
    #include "../config/Config.hpp"      // cluster::Config
    #include "../base/Types.hpp"         // cluster::Usage, cluster::UsageSum, cluster::Json
    #include "Burn.hpp"                  // cluster::burn_compute, cluster::burn_text, cluster::burn_rows
    #include <filesystem>                // std::filesystem::path
    #include <optional>                  // std::optional
    #include <utility>                   // std::pair
    #include <functional>                // std::function
    #include <atomic>                    // std::atomic
    #include <string>                    // std::string
    #include <vector>                    // std::vector
    #include <mutex>                     // std::mutex
    #include <map>                       // std::map

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

// The price of a model, $ per million tokens: the input, the output, the cache written (5 min / 1 h), the cache read
struct Price {
    double input = 0.0;
    double output = 0.0;
    double cacheWrite5m = 0.0;
    double cacheWrite1h = 0.0;
    double cacheRead = 0.0;
    std::string source;             // config | learned | table
};

//----------------------------------------------------------------//
/* FUNCTION */

// What the rollout of a Codex thread tells: the context, its window, the windows of the ChatGPT plan (-1 / 0: not told)
struct CodexReport {
    std::int64_t contextUsed = 0;
    std::int64_t window = 0;
    double limit5h = -1.0;          // 0..1
    double limit7d = -1.0;
    std::int64_t reset5h = 0;       // unix seconds
    std::int64_t reset7d = 0;
    std::optional<cluster::Usage> total{};  // of the thread since its start, as Codex counts it (the cached tokens in the input)
};

// the rollout of a thread under the home of Codex (the newest one; "": none)
_cold _nodiscard std::filesystem::path codex_rollout(const std::filesystem::path& home, const std::string& thread);
// its last lines (the end of the file): the last token_count told, nullopt: none
_cold _nodiscard std::optional<cluster::CodexReport> codex_report(const std::string& lines);

// The price of a model: the config ([usage.prices]), else the public list of the known models (the cache read priced by
// model), else the one learned from the cost Claude Code tells for its turns (prices.json); none: unknown (its cost is not shown)
_cold _nodiscard std::optional<cluster::Price> price_of(const cluster::Config& config, const std::string& model);
// A cost by part (input, output, cache write, cache read; USD, the parts at 0 left out), unknown price: none
_cold _nodiscard std::vector<std::pair<std::string, double>> cost_parts(const cluster::Config& config, const std::string& model, const cluster::Usage& usage);
// The running turn priced request by request: a change of model mid-turn never reprices what ran before (`model`: the one in use)
_cold _nodiscard std::optional<double> turn_cost(const cluster::Config& config, const cluster::Metrics& metrics, const std::string& model);
_cold _nodiscard std::vector<std::pair<std::string, double>> turn_parts(const cluster::Config& config, const cluster::Metrics& metrics, const std::string& model);
_nodiscard cluster::Usage live_total(const cluster::Metrics& metrics);    // finished turns + the running one
_nodiscard inline int live_turns(const cluster::Metrics& metrics) {return metrics.turns + (metrics.current.total() > 0 ? 1 : 0);};
// session cost now: finished turns + running one priced by request model (claude; other drivers add per step)
_nodiscard std::optional<double> running_cost(const cluster::Config& config, const cluster::Snapshot& snap);
_nodiscard inline double live_cost(const cluster::Config& config, const cluster::Snapshot& snap) {return snap.metrics.cost + cluster::running_cost(config, snap).value_or(0.0);};
_cold _nodiscard std::optional<double> cost_of(const cluster::Config& config, const std::string& model, const cluster::Usage& usage);
// a turn with its cost told by Claude Code (total_cost_usd): the input price of its model kept (the output 5x, the cache
// 1.25x / 2x / 0.1x as Anthropic prices them)
_cold void price_learn(const std::string& model, const cluster::Usage& usage, const double cost);
// The part of the first total_cost_usd of a resumed process that was spent before it (claude may bring back the cost of the
// conversation it resumes): kept = the last total told for this conversation (0: unknown), estimate = the price of the turn
// (< 0: model without a price), 0: nothing to take off
_cold _nodiscard double resumed_baseline(const double told, const double kept, const double estimate);
// a session total holding what its ledger read as too high (excess): brought back once, never under the sum of the ledger
_cold _nodiscard double repaired_cost(const double total, const double ledger, const double excess);
_cold _nodiscard std::string vendor_of_model(const std::string& model);   // anthropic (claude-*), other (another model run by Claude Code), empty: nothing (<synthetic>)
_cold _nodiscard std::string usage_detail(const cluster::Usage& usage);    // "in 2 · cache w 15.1k (1h) · cache r 29.9k · out 529 · think 245"
_cold _nodiscard std::pair<std::string, std::string> usage_detail2(const cluster::Usage& usage);   // the same on two lines (a narrow panel)
_cold _nodiscard std::string day_of(const std::int64_t time);              // local YYYY-MM-DD
// the weight of one token of each kind of a model: its public API price over the input price of the reference model ($4 / M). An
// estimate: the real weights of the limits of a plan are not published. A model not listed: output x5, cache read x0.1
_cold _nodiscard cluster::Price weights_of(const std::string& model);
// the weighted tokens of a usage / of a sum of one model: the one measure of the shares of the windows and of the counts shown
_cold _nodiscard double weighted_tokens(const cluster::Usage& usage, const std::string& model = "");
_cold _nodiscard double counted_tokens(const cluster::UsageSum& sum, const std::string& model);
_cold void add_usage(cluster::UsageSum& to, const cluster::UsageSum& from);      // every count added, the cost apart
// every token count of a session on a subscription (A.k): "144k (52k / 3%)" = raw (weighted / its share of a 5 h window); scale = weighted
// tokens per 1 % of the 5 h window (Manager::percentScale), <= 0: not a subscription or not known yet -> "144k"; narrow: "144k (3%)"
// format ([ui] tokens_format, task 10): both (raw + weighted), raw, weighted - the % always beside it when known
// spent: the weighted tokens of it inside the window the % is of (< 0: the whole usage); window: its name, told beside the % (empty:
// the window of the setting); split false: its kinds unknown (a total restored from an older state), no weighted count
_cold _nodiscard std::string tokens_label(const cluster::Usage& usage, const double scale, const bool narrow = false, const std::string& format = "both",
    const double spent = -1.0, const std::string& window = "", const bool split = true, const std::string& model = "");
// the details of a count (its tooltip): exact raw and weighted, its share of the 5 h and of the 7 d window when known (spent5h /
// spent7d >= 0: what was spent inside that window, else the whole count against it)
_cold _nodiscard std::string tokens_tooltip(const cluster::Usage& usage, const double scale5h, const double scale7d, const double spent5h = -1.0,
    const double spent7d = -1.0, const std::string& model = "");
_cold _nodiscard std::string percent_label(const double percent);  // 3%, 0.4%, <0.1%, 0% ("?": not a number)
// A limit of a plan (measured by the provider), one rule on every surface: up to 0.01, only the decimals told (70.1%, 46.62%, 70%), under 100
// never written 100%, some never written 0% (<0.01%); limit_value: the same as a number (the JSON)
_cold _nodiscard double limit_value(const double percent);
_cold _nodiscard std::string limit_label(const double percent);
_cold _nodiscard double saved_percent(const std::int64_t saved, const std::int64_t used);  // saved of what it would have been: 0..100
// A window the % of the token counts are of: its used part (0..1, -1 unknown), its reset (unix s), its scale (weighted tokens per 1 %,
// <= 0 unknown); fill: the scale of what is spent since its last reading (0: scale)
struct BurnWindow {std::string name; double used = -1.0; std::int64_t reset = 0; double scale = 0.0; double fill = 0.0; std::int64_t from = 0;};

// The windows of a vendor, one value each, whoever read it (the account, a turn of a session): the newest read wins
_cold void window_seen(std::vector<cluster::UsageWindow>& windows, const cluster::UsageWindow& seen);
// the account's answer (read at `at`): its windows, a newer value of a turn kept, a live window of a turn it does not report too
_cold _nodiscard std::vector<cluster::UsageWindow> windows_merge(std::vector<cluster::UsageWindow> account, const std::int64_t at,
    const std::vector<cluster::UsageWindow>& before, const std::int64_t now);
_cold void windows_expire(std::vector<cluster::UsageWindow>& windows, const std::int64_t now);  // past its reset: 0 used, no reset (never live)
_cold _nodiscard std::int64_t window_length(const std::string& name);     // seconds: 5h, 7d, 7d <model>; else 0
_cold _nodiscard std::int64_t iso_time(const std::string& text);    // "2026-10-11T21:02:04.502Z" -> unix seconds (0: not a date)
_cold _nodiscard bool window_counts(const std::string& window, const std::string& model);  // "7d opus": the opus models only
// the window the % are of: the wanted one when it is live and has a scale, else 5h, 7d, 7d opus, 7d sonnet; -1: none
_cold _nodiscard int window_pick(const std::vector<cluster::BurnWindow>& windows, const std::string& wanted, const std::int64_t now);
// what the settings row of [ui] tokens_window says when the window asked for is not the one used ("": it is)
_cold void percent_note_set(const std::string& note);
_cold _nodiscard std::string percent_note(void);
// now: what "today" is (0: the clock); a time of another day told with its day ("Thu 17:50", 6 days and more away: "24 Dec 17:50")
_cold _nodiscard std::string day_clock(const std::int64_t at, const std::int64_t now);
// the windows of the Claude account logged in here (the token of Claude Code, never shown): the OAuth usage endpoint
// (a test: XCLUSTER_ACCOUNT_URL in the environment of the core, a local http://127.0.0.1 one only - never the config)
_cold _nodiscard std::optional<cluster::Json> account_usage(void);
// the Claude account logged in here (~/.claude.json): its id and its name (both empty: not logged in, not told)
_cold _nodiscard std::pair<std::string, std::string> account_active(void);
// its id and its organization: what a change of login changes (two accounts may have one name); "": not logged in
_cold _nodiscard std::string account_key(void);
// h: how Claude Code is logged in here: {logged_in, auth: "subscription" | "api key" | "none", account, name}
_cold _nodiscard cluster::Json account_login(void);
// the same shared by every core of this user (~/.cache/xcluster/account-usage.json): read from that copy while younger than
// maxAge seconds, else fetched by one core only (a lock; the others read the copy); *at: when the answer was read from the account;
// a copy of another account (a switch of login) is never given: fetched again; the answer holds xcluster_account(_id)
_cold _nodiscard std::optional<cluster::Json> account_usage_shared(const int maxAge, std::int64_t* at);

//----------------------------------------------------------------//
/* CLASS */

// The transcripts of Claude Code on this computer (~/.claude/projects/*/*.jsonl: every session, in xcluster or
// not): the usage of each answer (the API's own numbers), read as they grow, summed by day and model
class Transcripts {
    private:
        struct File {
            std::uintmax_t size = 0;
            std::uintmax_t offset = 0;      // read up to here
            std::map<std::string, std::map<std::string, cluster::UsageSum>> days;   // day -> model -> its sums
            std::map<std::int64_t, std::map<std::string, cluster::UsageSum>> hours; // the last 8 days: each minute (unix s) -> model -> its sums (the windows)
        };
        std::vector<std::filesystem::path> _roots;
        std::filesystem::path _cache;
        std::map<std::string, File> _files;             // by path
        std::map<std::string, std::string> _recent;     // message id | request id -> day (a message written several times: once)
        mutable std::mutex _mutex;
        bool _loaded = false;
        std::int64_t _scanned = 0;

        // ---------- Pre-Function -------- //
        _cold void load_(void);
        _cold void save_(void) const;
        _cold static void read_(const std::filesystem::path& path, File& file, std::map<std::string, std::string>& recent);

    public:
        // the usage of the files of one class: today, over 7 days, ever, and since each start asked (model -> sums)
        struct Part {
            std::map<std::string, cluster::UsageSum> today;
            std::map<std::string, cluster::UsageSum> week;
            std::map<std::string, cluster::UsageSum> total;
            std::vector<std::map<std::string, cluster::UsageSum>> since;
            std::map<std::int64_t, std::map<std::string, double>> minutes; // minute -> model -> counted tokens (from `from` on)
        };

        // ---------- Constructor -------- //
        _cold Transcripts(const std::vector<std::string>& roots, const std::filesystem::path& cache);

        // ---------- Pre-Function -------- //
        _cold void scan(const std::atomic<bool>& stop); // what grew since the last time (seconds the first time, then nothing); stop: ended early
        _cold _nodiscard std::map<std::string, std::map<std::string, cluster::UsageSum>> days(void) const;  // day -> model -> sums
        _cold _nodiscard std::map<std::string, cluster::UsageSum> since(const std::int64_t from) const;     // model -> sums from then on (to the minute, 8 days at most)
        // the same apart by a class of each file (classOf: its path -> 0..classes - 1); today, week: the first day of each
        _cold _nodiscard std::vector<Part> apart(const std::function<std::size_t(const std::string&)>& classOf, const std::size_t classes,
            const std::string& today, const std::string& week, const std::vector<std::int64_t>& starts) const;
        _cold _nodiscard bool any(void) const;

        // ---------- Function -------- //
        _nodiscard inline std::int64_t scannedAt(void) const {return this->_scanned;};
};

} // namespace end
#endif /* USAGE_H */
