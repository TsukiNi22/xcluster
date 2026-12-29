/**************************************************************\
Edition:
##  @date 17/12/2026 by @author Tsukini

File Name:
##  @file Manager-Autonome.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/manager/Manager.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/base/Tools.hpp"
#include <filesystem>
#include <functional>
#include <algorithm>
#include <cstdlib>
#include <chrono>
#include <regex>
#include <map>

// ====================================================================================================
// The autonomous mode (the user away): what the sessions ask decided by its options, a stopped session started again, the
// window over at its end (still locked), the whole cluster covered (the global, the sub-globals, the sub-sessions, the annex ones)
// ====================================================================================================

namespace {

constexpr std::size_t AUTONOME_LOG = 500;           // the decisions kept (the state of the interfaces: the last 50)
constexpr std::size_t AUTONOME_SHOWN = 50;
constexpr std::int64_t AUTONOME_RETRY_FIRST = 30;   // seconds before the first retry of a stopped session, doubled each time
constexpr std::int64_t AUTONOME_RETRY_MAX = 1800;
constexpr const char* AUTONOME_DENY = "The user is away (autonomous mode of xcluster): this was not allowed. Do something else, or keep it for the end "
    "and say so in your final answer.";

_cold std::filesystem::path file_(void) {return cluster::data_dir() / "autonome.json";}

_cold std::string end_(const std::int64_t until)
{
    // when the mode ends, as known
    if (until <= 0) return "It lasts until the user quits it.";
    return "It ends at " + cluster::clock_time(until) + " (in " + cluster::took(std::max<std::int64_t>(0, until - cluster::now()) * 1000) + "), or when the user quits it.";
}

_cold cluster::Json recommended_(const cluster::Json& questions)
{
    // the recommended option of each question: the first one (the agents put it first), a free answer when it has none
    cluster::Json answers = cluster::Json::object();
    for (const cluster::Json& q: questions) {
        if (!q.is_object() || !q.contains("question") || !q["question"].is_string()) continue;
        const cluster::Json options = q.value("options", cluster::Json::array());
        std::string label = "(no option: go on as you think best, the user is away)";
        if (options.is_array() && !options.empty() && options[0].is_object() && options[0].contains("label") && options[0]["label"].is_string())
            label = options[0]["label"].get<std::string>();
        answers[q["question"].get<std::string>()] = label;
    }
    return answers;
}

_cold std::int64_t spent_(const std::vector<cluster::Snapshot>& all)
{
    std::int64_t total = 0;
    for (const cluster::Snapshot& s: all)
        total += cluster::live_total(s.metrics).total();
    return total;
}

_cold std::int64_t retry_delay_(const int done)
{
    return std::min(AUTONOME_RETRY_MAX, AUTONOME_RETRY_FIRST << std::min(done, 10));
}

} // namespace

_cold static bool silent_(const cluster::Snapshot& snap, const int minutes)
{
    // at work, waiting on nobody, nothing read from its agent for so long (6x while a tool runs: a long command tells nothing)
    std::int64_t limit = static_cast<std::int64_t>(minutes) * 60000;
    if (const char* test = std::getenv("XCLUSTER_TEST_SILENT_MS"); test != nullptr) limit = std::atoll(test);
    if (limit <= 0 || snap.state != cluster::State::Working || snap.asked() > 0 || snap.turnSince <= 0) return false;
    if (std::any_of(snap.tools.begin(), snap.tools.end(), [&snap](const cluster::ToolRun& run) {return !run.done && run.time * 1000 >= snap.turnSince - 2000;})) limit *= 6;
    return cluster::now_ms() - std::max(snap.heard, snap.turnSince) >= limit;
}

_cold cluster::Json cluster::Manager::autonome(void) const
{
    // its state as the interfaces draw it (an interface: the core's)
    if (this->_replica) {
        const cluster::Json state = this->replicaState("autonome");
        return state.is_object() ? state : cluster::Json{{"on", false}};
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    cluster::Json out = this->_autonome.is_object() && this->_autonome.contains("on") ? this->_autonome : cluster::Json{{"on", false}};
    if (out.contains("log") && out["log"].is_array() && out["log"].size() > AUTONOME_SHOWN) {
        cluster::Json last = cluster::Json::array();
        for (std::size_t i = out["log"].size() - AUTONOME_SHOWN; i < out["log"].size(); ++i)
            last.push_back(out["log"][i]);
        out["log"] = std::move(last);
    }
    return out;
}

_cold void cluster::Manager::autonomeSave_(void)
{
    cluster::Json copy;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        copy = this->_autonome;
    }
    try {
        cluster::write_json(file_(), copy);
    } catch (const std::exception& e) {
        cluster::debug("autonome", std::string("not saved: ") + e.what());
    }
    ++this->_version;
}

_cold void cluster::Manager::autonomeBrief_(const std::int64_t until, const std::string& by)
{
    // the global session told once per change (start, new window), hidden: with what it receives next, not repeated at each request
    try {
        this->get_(GLOBAL_ID)->tellPlace("<xcluster-autonomous>The autonomous mode of xcluster is on (by " + by + "): the user is away. " + end_(until)
            + " Until then manage alone. Be critical with every request, question and report: accept nothing without checking its proof (result, test, file), "
            "refuse or send back what is weak or unclear. Take the safe, reversible choice and keep a list of your decisions for the user. What is destructive "
            "or outside the user's rules still waits for them: never do or allow it (a request: autonome {action: \"aside\"}).</xcluster-autonomous>",
            "[autonomous mode] on", this->config().changeNotes);
    } catch (const utils::exception::IException&) {} // no global session
}

_cold void cluster::Manager::autonomeEnd_(const std::string& reason)
{
    // one message at its end: why, and what still waits for the user. A prompt when the global session worked meanwhile, else with its next one
    const std::vector<cluster::Snapshot> all = this->listLight(true);
    std::vector<std::string> waiting;
    std::int64_t before = 0;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        before = this->_autonome.value("global_turns", static_cast<std::int64_t>(0));
        for (const cluster::Json& a: this->_autonome.value("aside", cluster::Json::array()))
            waiting.push_back(a.value("name", std::string()) + ": " + a.value("what", std::string()));
    }
    for (const cluster::Snapshot& s: all)
        for (const cluster::Permission& p: s.permissions) {
            const std::string one = s.spec.name + ": " + cluster::one_line(p.description, 120);
            if (std::none_of(waiting.begin(), waiting.end(), [&one](const std::string& w) {return w.starts_with(one.substr(0, 60));})) waiting.push_back(one);
        }
    std::string text = "[autonomous mode over: " + reason + "] ";
    if (waiting.empty()) text += "Nothing waits for the user.";
    else {
        text += "Still waiting for the user:";
        for (std::size_t i = 0; i < waiting.size() && i < 10; ++i)
            text += "\n- " + waiting[i];
        if (waiting.size() > 10) text += "\n- and " + std::to_string(waiting.size() - 10) + " more";
    }
    text += "\nGive them the list of your decisions when they are there.";
    for (const cluster::Snapshot& s: all) // what was put on later: asked again, the user is back
        for (const cluster::Permission& p: s.permissions) {
            if (!p.hidden) continue;
            try {
                this->get_(s.spec.id)->showLater(p.requestId);
                this->asking().offer(p.requestId);
            } catch (const utils::exception::IException&) {} // closed meanwhile
        }
    for (const cluster::Snapshot& s: all) {
        if (s.spec.id != GLOBAL_ID) continue;
        try {
            if (s.state != cluster::State::Stopped && (s.state == cluster::State::Working || s.metrics.turns > before)) this->send(GLOBAL_ID, text, false, {}, "mcp");
            else this->get_(GLOBAL_ID)->tellPlace("<xcluster-autonomous>" + text + "</xcluster-autonomous>", "[autonomous mode] over", this->config().changeNotes);
        } catch (const std::exception& e) {
            cluster::debug("autonome", std::string("its end not told: ") + e.what());
        }
    }
}

_cold void cluster::Manager::autonomeLog_(const std::string& session, const std::string& what, const std::string& decision, const std::string& rule)
{
    // every automatic decision: who, what, the decision, the rule that took it
    std::string name = session;
    if (!session.empty())
        if (const std::optional<cluster::Snapshot> snap = this->snapshot(session)) name = snap->spec.name;
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_autonome.contains("log") || !this->_autonome["log"].is_array()) this->_autonome["log"] = cluster::Json::array();
    cluster::Json& log = this->_autonome["log"];
    log.push_back({{"at", cluster::now()}, {"session", session}, {"name", name}, {"what", cluster::one_line(what, 300)}, {"decision", decision}, {"rule", rule}});
    if (log.size() > AUTONOME_LOG) log.erase(log.begin(), log.begin() + static_cast<std::ptrdiff_t>(log.size() - AUTONOME_LOG));
}

_cold cluster::Json cluster::Manager::autonomeStart(const cluster::Json& options, const std::string& by)
{
    // on: the options chosen in its popup over the settings [autonome]; minutes / until: the end of its window (then still locked)
    if (this->_replica) return this->call({{"cmd", "autonome"}, {"action", "start"}, {"options", options}, {"by", by}});
    {
        // still on, its window over, a scheduled one now (every night): decisions again until the end of this one
        const std::int64_t minutes = options.is_object() ? options.value("minutes", static_cast<std::int64_t>(0)) : 0;
        const std::int64_t until = minutes > 0 ? cluster::now() + minutes * 60 : options.is_object() ? options.value("until", static_cast<std::int64_t>(0)) : 0;
        bool renewed = false;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (by.starts_with("schedule ") && this->_autonome.value("on", false) && this->_autonome.value("over", false) && until > cluster::now()) {
                this->_autonome["over"] = false;
                this->_autonome["until"] = until;
                renewed = true;
            }
        }
        if (renewed) {
            this->_autoSeen.clear();
            this->_autoRetry.clear();
            this->_autoHung.clear();
            this->_autoGiven.clear();
            this->autonomeLog_("", "a new window, until " + cluster::clock_time(until), "on", "by " + by);
            this->autonomeSave_();
            this->autonomeBrief_(until, by);
            return this->autonome();
        }
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_autonome.value("on", false)) { // already on: said first, its options left as they are (a wrong one too)
            cluster::Json same = this->_autonome;
            same["message"] = "the autonomous mode is already on";
            return same;
        }
    }
    const cluster::Config& config = this->config();
    cluster::Json chosen = {{"permissions", config.autonomePermissions}, {"models", config.autonomeModels}, {"questions", config.autonomeQuestions},
        {"global_questions", config.autonomeGlobalQuestions}, {"retries", config.autonomeRetries}};
    static const std::map<std::string, std::vector<std::string>> allowed = {{"permissions", {"allow", "deny", "global", "auto"}}, {"models", {"allow", "deny", "global"}},
        {"questions", {"later", "recommended", "global", "mixed"}}, {"global_questions", {"wait", "answer"}}};
    for (const auto &[key, values]: allowed)
        if (options.is_object() && options.contains(key) && options[key].is_string()) {
            const std::string value = options[key].get<std::string>();
            if (std::find(values.begin(), values.end(), value) == values.end())
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, key + ": " + value + " (one of the choices of [autonome] " + key + ")");
            chosen[key] = value;
        }
    if (options.is_object() && options.contains("retries") && options["retries"].is_number_integer()) chosen["retries"] = std::clamp(options["retries"].get<int>(), 0, 1000);
    const std::int64_t now = cluster::now();
    std::int64_t until = options.is_object() ? options.value("until", static_cast<std::int64_t>(0)) : 0;
    const std::int64_t minutes = options.is_object() ? options.value("minutes", static_cast<std::int64_t>(0)) : 0;
    if (minutes > 0) until = now + minutes * 60;
    const std::vector<cluster::Snapshot> all = this->listLight(true);
    std::int64_t globalTurns = 0;
    for (const cluster::Snapshot& s: all)
        if (s.spec.id == GLOBAL_ID) globalTurns = s.metrics.turns;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_autonome.value("on", false)) {
            cluster::Json same = this->_autonome;
            same["message"] = "the autonomous mode is already on";
            return same;
        }
        this->_autonome = {{"on", true}, {"by", by.empty() ? std::string("user") : by}, {"since", now}, {"until", until}, {"over", false}, {"finished", false},
            {"options", chosen}, {"counts", {{"allowed", 0}, {"denied", 0}, {"answered", 0}, {"global", 0}, {"waiting", 0}, {"retried", 0}, {"models", 0}}},
            {"tokens_at", spent_(all)}, {"global_turns", globalTurns}, {"hypotheses", cluster::Json::array()}, {"log", cluster::Json::array()}, {"modes", cluster::Json::object()}};
    }
    this->_autoSeen.clear();
    this->_autoRetry.clear();
    this->_autoHung.clear();
    this->_autoGiven.clear();
    if (chosen["permissions"] == "auto") {
        // the auto mode of Claude Code (its classifier) on every session that asks: its own mode back at the return
        cluster::Json modes = cluster::Json::object();
        for (const cluster::Snapshot& s: all) {
            if (s.state == cluster::State::Stopped || s.spec.mode == "auto" || s.spec.mode == "bypassPermissions" || s.spec.mode == "dontAsk") continue;
            try {
                this->setMode(s.spec.id, "auto");
                modes[s.spec.id] = s.spec.mode;
            } catch (const utils::exception::IException&) {}
        }
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_autonome["modes"] = modes;
    }
    std::string summary;
    for (const auto &[key, value]: chosen.items())
        summary += (summary.empty() ? "" : ", ") + key + " " + (value.is_string() ? value.get<std::string>() : value.dump());
    this->autonomeLog_("", "started (" + summary + (until > 0 ? ", until " + cluster::clock_time(until) : std::string()) + ")", "on", "by " + (by.empty() ? std::string("user") : by));
    this->autonomeSave_();
    this->notice_("", "autonomous mode on (" + summary + ")");
    this->autonomeBrief_(until, by.empty() ? std::string("user") : by);
    return this->autonome();
}

_cold cluster::Json cluster::Manager::autonomeStop(const bool confirmed)
{
    // quit: the user's second confirmation only (never by itself, never a tool): the recap of what was decided meanwhile
    if (this->_replica) return this->call({{"cmd", "autonome"}, {"action", "stop"}, {"confirm", confirmed ? "quit" : ""}});
    if (!confirmed) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "quitting the autonomous mode needs its second confirmation");
    cluster::Json state;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_autonome.value("on", false)) return {{"message", "the autonomous mode is not on"}, {"recap", ""}};
        state = this->_autonome;
    }
    const cluster::Json modes = state.value("modes", cluster::Json::object()); // kept: items() of a temporary would dangle
    for (const auto &[id, mode]: modes.items())
        try {
            this->setMode(id, mode.get<std::string>());
        } catch (const std::exception&) {}
    const cluster::Json counts = state.value("counts", cluster::Json::object());
    const std::int64_t took = cluster::now() - state.value("since", cluster::now());
    const std::int64_t spent = std::max<std::int64_t>(0, spent_(this->listLight(true)) - state.value("tokens_at", static_cast<std::int64_t>(0)));
    std::string recap = "Autonomous mode over after " + std::to_string(took / 3600) + " h " + std::to_string(took / 60 % 60) + " min (on by " + state.value("by", std::string("user"))
        + "): " + std::to_string(counts.value("allowed", 0)) + " permission(s) allowed, " + std::to_string(counts.value("denied", 0)) + " denied, "
        + std::to_string(counts.value("answered", 0)) + " question(s) answered, " + std::to_string(counts.value("global", 0)) + " given to the global session, "
        + std::to_string(counts.value("models", 0)) + " costly model request(s) decided, " + std::to_string(counts.value("retried", 0)) + " retry(ies), "
        + std::to_string(counts.value("waiting", 0)) + " question(s) left for you, ~" + cluster::human_tokens(spent) + " tokens spent.";
    const cluster::Json hypotheses = state.value("hypotheses", cluster::Json::array());
    if (!hypotheses.empty()) {
        recap += "\nHypotheses taken (the recommended option, to check):";
        for (const cluster::Json& h: hypotheses) {
            const cluster::Json answers = h.value("answers", cluster::Json::object()); // kept: items() of a temporary would dangle
            for (const auto &[question, answer]: answers.items())
                recap += "\n- " + h.value("name", std::string()) + ": " + cluster::one_line(question, 120) + " -> " + (answer.is_string() ? answer.get<std::string>() : answer.dump());
        }
    }
    if (const cluster::Json aside = state.value("aside", cluster::Json::array()); !aside.empty()) {
        recap += "\nSet aside for you:";
        for (const cluster::Json& a: aside)
            recap += "\n- " + a.value("name", std::string()) + ": " + a.value("what", std::string()) + (a.value("why", std::string()).empty() ? "" : " (" + a.value("why", std::string()) + ")");
    }
    if (counts.value("waiting", 0) > 0) recap += "\nThe questions left for you still wait in their popups.";
    if (!state.value("over", false)) this->autonomeEnd_("the user quit it");
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        state["on"] = false;
        state["ended"] = cluster::now();
        state["recap"] = recap;
        this->_autonome = {{"on", false}, {"ended", cluster::now()}, {"last", state}};
    }
    this->_autoSeen.clear();
    this->_autoRetry.clear();
    this->_autoHung.clear();
    this->_autoGiven.clear();
    this->_userAt = cluster::now();
    this->autonomeSave_();
    this->notice_("", "autonomous mode off");
    return {{"message", "autonomous mode off"}, {"recap", recap}, {"hypotheses", hypotheses}, {"log", state.value("log", cluster::Json::array())}};
}

_cold std::string cluster::Manager::autonomeAsk(const std::string& session)
{
    // the activation popup (every interface draws it): each question its setting first, a label is its value
    if (this->_replica) return this->call({{"cmd", "autonome"}, {"action", "ask"}, {"session", session}}).value("message", std::string());
    if (this->autonome().value("on", false)) return "the autonomous mode is already on";
    std::string target = this->snapshot(session) ? session : std::string();
    if (target.empty())
        for (const cluster::Snapshot& s: this->listLight(true))
            if (target.empty() || s.spec.id == GLOBAL_ID) target = s.spec.id;
    if (target.empty()) return this->autonomeStart(cluster::Json::object(), "user").value("message", std::string("autonomous mode on"));
    // each option of a setting marked as the default one by the popup itself (live: "setting"); "other": how a free text is taken
    using Choices = std::vector<std::pair<std::string, std::string>>;
    const std::function<cluster::Json(const std::string&, const std::string&, const std::string&, const Choices&)> asked =
        [](const std::string& header, const std::string& question, const std::string& setting, const Choices& choices) {
        cluster::Json options = cluster::Json::array();
        for (const auto &[label, description]: choices)
            options.push_back({{"label", label}, {"description", description}});
        cluster::Json out = {{"header", header}, {"question", question}, {"multiSelect", false}, {"options", options}, {"other", "interpret"}};
        if (!setting.empty()) out["setting"] = "autonome." + setting;
        return out;
    };
    cluster::Json window = asked("Window", "Autonomous mode: how long?", "", {{"until I quit", "no end: it decides until you quit it"}, {"2h", "decides for 2 hours, then stays locked"},
        {"8h", "decides for 8 hours, then stays locked"}, {"every night 23:00-08:00", "a schedule: each night from 23:00 to 08:00 (Other: 22:00-07:00, 7h30, 90m, until 07:30, 5 nights 23:00-08:00)"}});
    window["options"][0]["default"] = true;
    window["other"] = true;
    window["check"] = "window";
    cluster::Json retries = asked("Retries", "A stopped session (error, cut, limit) started again?", "retries", {{"no limit", "started again until it works"}, {"3", "three tries"}, {"10", "ten tries"}});
    retries["options"][0]["value"] = "0";
    retries["other"] = true;
    retries["check"] = "number";
    const cluster::Json questions = cluster::Json::array({
        window,
        asked("Permissions", "The permissions the sessions ask (tools, commands)?", "permissions", {{"global", "the global session judges: refuses what is dangerous or implies too much"},
            {"deny", "all refused: they do something else or keep it for the end"}, {"allow", "all allowed: NO guardrail at all"}, {"auto", "the auto mode of Claude Code (its classifier)"}}),
        asked("Models", "A costlier model or effort asked?", "models", {{"deny", "refused"}, {"allow", "allowed"}, {"global", "the global session judges"}}),
        asked("Questions", "The questions of the sub-sessions?", "questions", {{"later", "the recommended option as a hypothesis, listed at your return"},
            {"recommended", "the recommended option, 0 token"}, {"global", "the global session answers everything"}, {"mixed", "the global answers what it can, product / irreversible choices set aside for you"}}),
        asked("Global asks", "The questions of the global session itself?", "global_questions", {{"wait", "left for you, it goes on with the rest"}, {"answer", "its recommended option taken"}}),
        retries});
    this->askForm(target, "autonomous mode: choose its options", questions, [this](const cluster::Json& answers) {
        if (!answers.is_object() || answers.empty()) return this->notice_("", "autonomous mode not started");
        try {
            this->autonomeAnswered_(answers);
        } catch (const std::exception& e) {
            this->notice_("", std::string("autonomous mode not started: ") + e.what());
        }
    });
    return ""; // its popup follows: no notice over it
}

_cold std::optional<cluster::AutonomeWindow> cluster::autonome_window(const std::string& text)
{
    static const std::regex nightly("^(?:every night|(\\d+) nights?)? *(\\d{1,2}:\\d{2}) *- *(\\d{1,2}:\\d{2})$");
    static const std::regex span("^(?:for *)?(?:(\\d{1,4}) *h)? *(?:(\\d{1,5}) *m?)?$");
    const std::string window = cluster::trim(text);
    cluster::AutonomeWindow out;
    std::smatch found;
    if (window.empty() || window == "until I quit") return out;
    if (std::regex_match(window, found, nightly)) {
        out.from = found[2].str();
        out.to = found[3].str();
        out.nights = found[1].matched ? std::atoi(found[1].str().c_str()) : 0;
        if (cluster::next_clock(out.from) == 0 || cluster::next_clock(out.to) == 0 || out.from == out.to) return std::nullopt;
        return out;
    }
    if (window.starts_with("until ")) {
        out.until = cluster::next_clock(cluster::trim(window.substr(6)));
        return out.until == 0 ? std::nullopt : std::optional<cluster::AutonomeWindow>(out);
    }
    if (!std::regex_match(window, found, span) || (!found[1].matched && !found[2].matched)) return std::nullopt;
    out.minutes = std::atoll(found[1].str().c_str()) * 60 + std::atoll(found[2].str().c_str());
    return out;
}

_cold void cluster::Manager::autonomeAnswered_(const cluster::Json& answers)
{
    // the answers of its popup: by their question, in its words
    static const std::map<std::string, std::string> keys = {{"The permissions", "permissions"}, {"A costlier", "models"}, {"The questions of the sub", "questions"},
        {"The questions of the global", "global_questions"}, {"A stopped session", "retries"}, {"Autonomous mode:", "window"}};
    cluster::Json options = cluster::Json::object();
    std::string window;
    for (const auto &[question, answer]: answers.items()) {
        const std::string value = answer.is_string() ? cluster::trim(answer.get<std::string>()) : std::string();
        for (const auto &[start, key]: keys) {
            if (!question.starts_with(start)) continue;
            if (key == "window") window = value;
            else if (key == "retries") options[key] = value == "no limit" ? 0 : std::atoi(value.c_str());
            else options[key] = value;
        }
    }
    const std::optional<cluster::AutonomeWindow> asked = cluster::autonome_window(window);
    if (!asked) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, window + ": not a window (8h, 90m, until 07:30, 23:00-08:00)");
    if (!asked->from.empty()) {
        this->autonomeNightly(asked->from, asked->to, asked->nights, options, "user");
        return;
    }
    if (asked->until > 0) options["until"] = asked->until;
    if (asked->minutes > 0) options["minutes"] = asked->minutes;
    (void)this->autonomeStart(options, "user");
}

_cold std::string cluster::Manager::autonomeNightly(const std::string& from, const std::string& to, const int nights, const cluster::Json& options, const std::string& by)
{
    // every night (or the next N ones): a schedule of action autonome, edited and cancelled like the others
    const std::int64_t start = cluster::next_clock(from);
    const std::int64_t end = cluster::next_clock(to);
    if (start == 0 || end == 0 || from == to) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, from + "-" + to + ": HH:MM-HH:MM");
    const std::size_t colon = from.find(':');
    cluster::Json schedule = options.is_object() ? options : cluster::Json::object();
    schedule["action"] = "autonome";
    schedule["cron"] = std::to_string(std::atoi(from.substr(colon + 1).c_str())) + " " + std::to_string(std::atoi(from.substr(0, colon).c_str())) + " * * *";
    schedule["end"] = to;
    schedule["text"] = "autonomous mode " + from + "-" + to;
    if (nights > 0) schedule["max_runs"] = nights;
    const cluster::Json made = this->addScheduleJson(schedule, by);
    const std::string said = "autonomous mode each night " + from + "-" + to + (nights > 0 ? " (" + std::to_string(nights) + " nights)" : "") + ": schedule "
        + made.value("id", std::string("?")) + " (Schedules to change or cancel it)";
    this->notice_("", said);
    return said;
}

_cold std::string cluster::Manager::autonomeAside(const std::string& session, const std::string& requestId, const std::string& why)
{
    // mixed: a question the global session leaves to the user: it waits in its popup, listed at the return
    const std::optional<cluster::Snapshot> snap = this->snapshot(this->resolve(session));
    if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session '" + session + "'");
    const auto it = std::find_if(snap->permissions.begin(), snap->permissions.end(), [&requestId](const cluster::Permission& p) {return p.requestId == requestId;});
    if (it == snap->permissions.end()) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no question '" + requestId + "' waiting there");
    const std::string what = cluster::one_line(it->description, 200);
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_autonome.value("on", false)) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the autonomous mode is not on");
        this->_autonome["aside"].push_back({{"session", snap->spec.id}, {"name", snap->spec.name}, {"what", what}, {"why", cluster::one_line(why, 200)}});
        this->_autonome["counts"]["waiting"] = this->_autonome["counts"].value("waiting", 0) + 1;
    }
    this->autonomeLog_(snap->spec.id, what, "set aside for you" + (why.empty() ? std::string() : ": " + cluster::one_line(why, 200)), "questions mixed");
    this->autonomeSave_();
    (void)this->askLater(snap->spec.id, requestId); // in the pending list: the session goes on with what does not need it
    (void)this->notify({"autonome", "Autonomous mode: " + snap->spec.name + " waits for you", what, cluster::Face::Attentive, true, "message-new-instant"}, "autonome");
    return "set aside: it waits for the user";
}

_cold bool cluster::Manager::autonomeDeciding_(void)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->_autonome.value("on", false) && !this->_autonome.value("over", false);
}

_cold void cluster::Manager::autonomeTick_(void)
{
    static bool loaded = false;
    if (!loaded) { // on again after a restart of the core (never left by itself)
        loaded = true;
        if (const std::optional<cluster::Json> saved = cluster::read_json(file_()); saved && saved->is_object()) {
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_autonome = *saved;
        }
    }
    const cluster::Config& config = this->config();
    const std::int64_t now = cluster::now();
    cluster::Json state;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        state = this->_autonome;
    }
    if (!state.value("on", false)) {
        // on by itself: so long without a prompt of the user while work still runs
        static std::int64_t checked = 0;
        if (config.autonomeIdleMinutes <= 0 || now - checked < 30) return;
        checked = now;
        std::int64_t last = std::max({this->_userAt.load(), this->_startedAt, state.value("ended", static_cast<std::int64_t>(0))});
        std::error_code error;
        const std::filesystem::file_time_type typed = std::filesystem::last_write_time(cluster::data_dir() / "history.jsonl", error);
        if (!error)
            last = std::max<std::int64_t>(last, std::chrono::duration_cast<std::chrono::seconds>(std::chrono::clock_cast<std::chrono::system_clock>(typed).time_since_epoch()).count());
        if (now - last < static_cast<std::int64_t>(config.autonomeIdleMinutes) * 60) return;
        const std::vector<cluster::Snapshot> all = this->listLight(true);
        if (std::none_of(all.begin(), all.end(), [](const cluster::Snapshot& s) {return s.state == cluster::State::Working || s.state == cluster::State::Waiting;})) return;
        try {
            (void)this->autonomeStart(cluster::Json::object(), "idle " + std::to_string(config.autonomeIdleMinutes) + " min");
        } catch (const std::exception& e) {
            cluster::debug("autonome", std::string("not started: ") + e.what());
        }
        return;
    }
    if (state.value("over", false)) return; // its window over: nothing decided any more, still locked
    const std::int64_t until = state.value("until", static_cast<std::int64_t>(0));
    if (until > 0 && now >= until) {
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_autonome["over"] = true;
        }
        this->autonomeLog_("", "its window is over", "decisions stopped", "until " + cluster::clock_time(until));
        this->autonomeSave_();
        this->autonomeEnd_("its time window is over (" + cluster::clock_time(until) + ")");
        (void)this->notify({"autonome", "Autonomous mode: window over", "nothing more is decided for you; the screens stay locked until you quit it", cluster::Face::Attentive, false,
            "message-new-instant"}, "autonome");
        return;
    }
    const cluster::Json options = state.value("options", cluster::Json::object());
    const std::string permissions = options.value("permissions", std::string("global"));
    const std::string questionsRule = options.value("questions", std::string("later"));
    const std::vector<cluster::Snapshot> all = this->listLight(true);
    const bool absent = std::none_of(all.begin(), all.end(), [](const cluster::Snapshot& s) {return s.spec.id == GLOBAL_ID;});
    const bool global = (absent && config.globalEnabled) // it is on its way
        || std::any_of(all.begin(), all.end(), [](const cluster::Snapshot& s) {return s.spec.id == GLOBAL_ID && s.state != cluster::State::Stopped;});
    cluster::Json counts = state.value("counts", cluster::Json::object());
    cluster::Json hypotheses = state.value("hypotheses", cluster::Json::array());
    bool changed = false;
    const std::function<void(const char*)> tally = [&counts, &changed](const char* key) {
        counts[key] = counts.value(key, 0) + 1;
        changed = true;
    };
    // no call waits without a limit: what was left to the global session (or to the user) goes to the pending list past it
    const std::int64_t wait = static_cast<std::int64_t>(config.stallMinutes > 0 ? config.stallMinutes : 10) * 60000;
    const char* test = std::getenv("XCLUSTER_TEST_STALL_MS");
    const std::int64_t limit = test != nullptr ? std::atoll(test) : wait;
    for (const cluster::Snapshot& snap: all) {
        const std::string id = snap.spec.id;
        for (const cluster::Permission& p: snap.permissions) {
            const auto given = this->_autoGiven.find(id + "/" + p.requestId);
            if (given != this->_autoGiven.end() && !p.later && !p.safety && cluster::now_ms() - given->second >= limit) {
                this->_autoGiven.erase(given);
                try {
                    (void)this->autonomeAside(id, p.requestId, "no decision after " + cluster::took(limit));
                    tally("waiting");
                } catch (const utils::exception::IException& e) {
                    cluster::debug("autonome", std::string("not set aside: ") + e.what());
                }
                continue;
            }
            if (p.later || !this->_autoSeen.insert(id + "/" + p.requestId).second) continue; // in the pending list: the user decides
            bool coreAsk = false;
            bool told = false;
            {
                std::lock_guard<std::mutex> lock(this->_mutex);
                coreAsk = this->_coreAsks.contains(p.requestId) || this->_coreForms.contains(p.requestId);
                told = this->_permToGlobal.contains(id + "/" + p.requestId);
            }
            try {
                if (p.tool == "AskUserQuestion") {
                    const cluster::Json questions = p.input.is_object() ? p.input.value("questions", cluster::Json::array()) : cluster::Json::array();
                    if (coreAsk) { // a question of the core: a costly model / effort decided, the others left for the user
                        const bool costly = questions.is_array() && !questions.empty() && questions[0].is_object() && questions[0].value("header", std::string()) == "Costly";
                        if (!costly) { // left for the user: not without a limit
                            this->_autoGiven[id + "/" + p.requestId] = cluster::now_ms();
                            continue;
                        }
                        const std::string rule = options.value("models", std::string("deny"));
                        const std::string label = rule == "deny" ? "Deny" : "Allow";
                        this->answerQuestions(id, p.requestId, {{questions[0].value("question", std::string()), label}});
                        tally("models");
                        this->autonomeLog_(id, p.description, label, "models " + rule);
                        continue;
                    }
                    if (id == GLOBAL_ID) {
                        if (options.value("global_questions", std::string("wait")) == "answer") {
                            const cluster::Json answers = recommended_(questions);
                            this->answerQuestions(id, p.requestId, answers);
                            tally("answered");
                            hypotheses.push_back({{"session", id}, {"name", snap.spec.name}, {"answers", answers}});
                            this->autonomeLog_(id, p.description, "recommended option", "global_questions answer");
                        } else {
                            tally("waiting");
                            this->autonomeLog_(id, p.description, "left for the user", "global_questions wait");
                            (void)this->askLater(id, p.requestId); // its call returns: it goes on with the rest
                            (void)this->notify({GLOBAL_ID, "Autonomous mode: the global session asks", cluster::one_line(p.description, 200) + " (it waits for you, the rest goes on)",
                                cluster::Face::Attentive, true, "message-new-instant"}, "autonome");
                        }
                        continue;
                    }
                    const std::string to = (questionsRule == "global" || questionsRule == "mixed") && global ? this->decider_(snap) : std::string();
                    if (!to.empty()) {
                        if (questionsRule == "global" && to == GLOBAL_ID) {
                            this->askGlobal(id, p.requestId, questions);
                        } else {
                            {
                                std::lock_guard<std::mutex> lock(this->_mutex);
                                this->giveAnswer_(to, id, p.requestId);
                            }
                            this->send(to, "[autonomous mode: questions from " + snap.spec.name + " (" + id + ")] " + questions.dump(-1, ' ', false, cluster::JSON_LENIENT)
                                + "\nThe user is away. Answer them with session_allow {session: \"" + id + "\", request_id: \"" + p.requestId + "\", answers: {<question>: <label>}}: "
                                "what you can decide from the project. A set with a product choice or one that cannot be undone: don't answer it, "
                                + (to == GLOBAL_ID ? "set it aside for the user with autonome {action: \"aside\", session: \"" + id + "\", request_id: \"" + p.requestId + "\", why: <one line>}."
                                    : std::string("it goes aside for the user by itself.")) + " Never ask the user now.", false, {}, "mcp");
                        }
                        this->_autoGiven[id + "/" + p.requestId] = cluster::now_ms();
                        tally("global");
                        this->autonomeLog_(id, p.description, to == GLOBAL_ID ? "given to the global session" : "given to its parent", "questions " + questionsRule);
                        continue;
                    }
                    const cluster::Json answers = recommended_(questions);
                    this->answerQuestions(id, p.requestId, answers);
                    tally("answered");
                    if (questionsRule != "recommended") hypotheses.push_back({{"session", id}, {"name", snap.spec.name}, {"answers", answers}});
                    this->autonomeLog_(id, p.description, "recommended option (a hypothesis)", "questions " + questionsRule + (global ? "" : ", no global session"));
                    continue;
                }
                if (coreAsk) continue;
                if (permissions == "allow") {
                    this->answer(id, p.requestId, "allow");
                    tally("allowed");
                    this->autonomeLog_(id, p.tool + ": " + p.description, "allowed", "permissions allow");
                } else if (permissions == "deny" || id == GLOBAL_ID || !global) {
                    this->get_(id)->answer(p.requestId, "deny", AUTONOME_DENY);
                    tally("denied");
                    this->autonomeLog_(id, p.tool + ": " + p.description, "denied (user away)", "permissions " + permissions + (permissions == "deny" ? "" : id == GLOBAL_ID
                        ? ", the global's own request" : ", no global session"));
                } else {
                    const std::string to = this->decider_(snap);
                    if (to.empty()) { // no session may decide it: the user's, on their return
                        (void)this->autonomeAside(id, p.requestId, "no session may decide it");
                        tally("waiting");
                        continue;
                    }
                    if (!told) {
                        {
                            std::lock_guard<std::mutex> lock(this->_mutex);
                            this->giveAnswer_(to, id, p.requestId);
                        }
                        this->send(to, "[autonomous mode: permission request from " + snap.spec.name + " (" + id + ")] " + std::string(p.safety ? "stopped by the safety check of "
                            "Claude Code: " : "") + p.tool + ": " + cluster::one_line(p.description, 400) + (p.reason.empty() ? "" : " (why it asks: " + cluster::one_line(p.reason, 300) + ")")
                            + " - request_id \"" + p.requestId + "\"\nThe user is away. Decide it with session_allow {session: \"" + id + "\", request_id, behavior: allow | deny}: "
                            "refuse what is weak, dangerous or implies too much (destroying data, spending tokens or money, rewriting the rules of a whole project), "
                            "allow ordinary work; or leave it for the user" + (to == GLOBAL_ID ? " with autonome {action: \"aside\", session, request_id, why}" : "")
                            + ". Never ask the user now.", false, {}, "mcp");
                    }
                    this->_autoGiven[id + "/" + p.requestId] = cluster::now_ms();
                    tally("global");
                    this->autonomeLog_(id, p.tool + ": " + p.description, to == GLOBAL_ID ? "given to the global session to judge" : "given to its parent to judge",
                        "permissions " + permissions);
                }
            } catch (const std::exception& e) {
                this->autonomeLog_(id, p.description, std::string("failed: ") + e.what(), "-");
            }
        }
        // an agent that sends nothing for long: hung, stopped by force and started again, the retries limit kept
        if (snap.state == cluster::State::Idle && !snap.stopped) this->_autoHung.erase(id);
        if (silent_(snap, config.autonomeSilentMinutes)) {
            int& hung = this->_autoHung[id];
            const int tries = options.value("retries", 0);
            if (tries > 0 && hung >= tries) continue;
            try {
                (void)this->killSession(id, false);
                (void)this->resume(id);
                ++hung;
                tally("retried");
                this->autonomeLog_(id, "silent for " + cluster::took(cluster::now_ms() - std::max(snap.heard, snap.turnSince)), "stopped by force, started again (try "
                    + std::to_string(hung) + ")", "silent_minutes " + std::to_string(config.autonomeSilentMinutes));
            } catch (const std::exception& e) {
                this->autonomeLog_(id, "silent agent", std::string("failed: ") + e.what(), "-");
            }
            continue;
        }
        // a stopped session (an API error, a cut, a usage limit): started again after growing delays
        if (snap.state == cluster::State::Stopped) continue;
        if (!snap.stopped || snap.spec.halted || (snap.state != cluster::State::Idle && snap.state != cluster::State::Error)) {
            if (!snap.stopped) this->_autoRetry.erase(id);
            continue;
        }
        std::pair<int, std::int64_t>& retry = this->_autoRetry[id];
        const int most = options.value("retries", 0);
        if (retry.second == 0) retry.second = now + retry_delay_(retry.first);
        if (now < retry.second || (most > 0 && retry.first >= most)) continue;
        try {
            const std::string done = this->resume(id);
            ++retry.first;
            retry.second = now + retry_delay_(retry.first);
            tally("retried");
            this->autonomeLog_(id, "stopped: " + cluster::one_line(snap.lastError, 160), done + " (try " + std::to_string(retry.first) + ")", "retries "
                + (most > 0 ? std::to_string(most) : std::string("no limit")));
        } catch (const std::exception& e) {
            retry.second = now + retry_delay_(++retry.first);
        }
    }
    // all the work done: said once (still locked)
    const bool busy = std::any_of(all.begin(), all.end(), [](const cluster::Snapshot& s) {
        return s.state == cluster::State::Working || s.state == cluster::State::Waiting || s.state == cluster::State::Starting || s.queued > 0;
    });
    const bool retrying = std::any_of(this->_autoRetry.begin(), this->_autoRetry.end(), [&options](const std::pair<const std::string, std::pair<int, std::int64_t>>& r) {
        return options.value("retries", 0) == 0 || r.second.first < options.value("retries", 0);
    });
    const bool finished = !busy && !retrying;
    if (finished != state.value("finished", false)) {
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_autonome["finished"] = finished;
        }
        changed = true;
        if (finished)
            (void)this->notify({"autonome", "Autonomous mode: all the work is done", "every session is idle; the screens stay locked until you quit the mode", cluster::Face::Happy, false,
                "complete"}, "autonome");
    }
    if (!changed) return;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_autonome["counts"] = counts;
        this->_autonome["hypotheses"] = hypotheses;
    }
    this->autonomeSave_();
}
