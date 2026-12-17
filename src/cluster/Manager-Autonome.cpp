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
#include "cluster/Manager.hpp"
#include "cluster/Tools.hpp"
#include <filesystem>
#include <functional>
#include <algorithm>
#include <chrono>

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
        total += s.metrics.total.total();
    return total;
}

_cold std::int64_t retry_delay_(const int done)
{
    return std::min(AUTONOME_RETRY_MAX, AUTONOME_RETRY_FIRST << std::min(done, 10));
}

} // namespace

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
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_autonome.value("on", false)) {
            cluster::Json same = this->_autonome;
            same["message"] = "the autonomous mode is already on";
            return same;
        }
        this->_autonome = {{"on", true}, {"by", by.empty() ? std::string("user") : by}, {"since", now}, {"until", until}, {"over", false}, {"finished", false},
            {"options", chosen}, {"counts", {{"allowed", 0}, {"denied", 0}, {"answered", 0}, {"global", 0}, {"waiting", 0}, {"retried", 0}, {"models", 0}}},
            {"tokens_at", spent_(all)}, {"hypotheses", cluster::Json::array()}, {"log", cluster::Json::array()}, {"modes", cluster::Json::object()}};
    }
    this->_autoSeen.clear();
    this->_autoRetry.clear();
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
    if (counts.value("waiting", 0) > 0) recap += "\nThe questions left for you still wait in their popups.";
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        state["on"] = false;
        state["ended"] = cluster::now();
        state["recap"] = recap;
        this->_autonome = {{"on", false}, {"ended", cluster::now()}, {"last", state}};
    }
    this->_autoSeen.clear();
    this->_autoRetry.clear();
    this->_userAt = cluster::now();
    this->autonomeSave_();
    this->notice_("", "autonomous mode off");
    return {{"message", "autonomous mode off"}, {"recap", recap}, {"hypotheses", hypotheses}, {"log", state.value("log", cluster::Json::array())}};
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
        (void)this->notify({"autonome", "Autonomous mode: window over", "nothing more is decided for you; the screens stay locked until you quit it", cluster::Face::Attentive, false,
            "message-new-instant"}, "question");
        return;
    }
    const cluster::Json options = state.value("options", cluster::Json::object());
    const std::string permissions = options.value("permissions", std::string("global"));
    const std::string questionsRule = options.value("questions", std::string("later"));
    const std::vector<cluster::Snapshot> all = this->list(true);
    const bool global = std::any_of(all.begin(), all.end(), [](const cluster::Snapshot& s) {return s.spec.id == GLOBAL_ID && s.state != cluster::State::Stopped;});
    cluster::Json counts = state.value("counts", cluster::Json::object());
    cluster::Json hypotheses = state.value("hypotheses", cluster::Json::array());
    bool changed = false;
    const std::function<void(const char*)> tally = [&counts, &changed](const char* key) {
        counts[key] = counts.value(key, 0) + 1;
        changed = true;
    };
    for (const cluster::Snapshot& snap: all) {
        const std::string id = snap.spec.id;
        for (const cluster::Permission& p: snap.permissions) {
            if (!this->_autoSeen.insert(id + "/" + p.requestId).second) continue;
            bool coreAsk = false;
            bool told = false;
            {
                std::lock_guard<std::mutex> lock(this->_mutex);
                coreAsk = this->_coreAsks.contains(p.requestId);
                told = this->_permToGlobal.contains(id + "/" + p.requestId);
            }
            try {
                if (p.tool == "AskUserQuestion") {
                    const cluster::Json questions = p.input.is_object() ? p.input.value("questions", cluster::Json::array()) : cluster::Json::array();
                    if (coreAsk) { // a question of the core: a costly model / effort decided, the others left for the user
                        const bool costly = questions.is_array() && !questions.empty() && questions[0].is_object() && questions[0].value("header", std::string()) == "Costly";
                        if (!costly) continue;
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
                            (void)this->notify({GLOBAL_ID, "Autonomous mode: the global session asks", cluster::one_line(p.description, 200) + " (it waits for you, the rest goes on)",
                                cluster::Face::Attentive, true, "message-new-instant"}, "question");
                        }
                        continue;
                    }
                    if ((questionsRule == "global" || questionsRule == "mixed") && global) {
                        if (questionsRule == "global") {
                            this->askGlobal(id, p.requestId, questions);
                        } else {
                            this->send(GLOBAL_ID, "[autonomous mode: questions from " + snap.spec.name + " (" + id + ")] " + questions.dump(-1, ' ', false, cluster::JSON_LENIENT)
                                + "\nThe user is away. Answer them with session_allow {session: \"" + id + "\", request_id: \"" + p.requestId + "\", answers: {<question>: <label>}}: "
                                "what you can decide from the project; a product choice or one that cannot be undone: its recommended (first) option, and say in one "
                                "line it is a hypothesis to check at the return. Never ask the user now.", false, {}, "mcp");
                        }
                        tally("global");
                        this->autonomeLog_(id, p.description, "given to the global session", "questions " + questionsRule);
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
                    if (!told)
                        this->send(GLOBAL_ID, "[autonomous mode: permission request from " + snap.spec.name + " (" + id + ")] " + std::string(p.safety ? "stopped by the safety check of "
                            "Claude Code: " : "") + p.tool + ": " + cluster::one_line(p.description, 400) + (p.reason.empty() ? "" : " (why it asks: " + cluster::one_line(p.reason, 300) + ")")
                            + " - request_id \"" + p.requestId + "\"\nThe user is away. Decide it with session_allow {session: \"" + id + "\", request_id, behavior: allow | deny}: "
                            "refuse what is really dangerous or implies too much (destroying data, spending tokens or money, rewriting the rules of a whole project), "
                            "allow ordinary work. Never ask the user now.", false, {}, "mcp");
                    tally("global");
                    this->autonomeLog_(id, p.tool + ": " + p.description, "given to the global session to judge", "permissions " + permissions);
                }
            } catch (const std::exception& e) {
                this->autonomeLog_(id, p.description, std::string("failed: ") + e.what(), "-");
            }
        }
        // a stopped session (an API error, a cut, a usage limit): started again after growing delays
        if (snap.state == cluster::State::Stopped) continue;
        if (!snap.stopped || (snap.state != cluster::State::Idle && snap.state != cluster::State::Error)) {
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
                "complete"}, "question");
    }
    if (!changed) return;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_autonome["counts"] = counts;
        this->_autonome["hypotheses"] = hypotheses;
    }
    this->autonomeSave_();
}
