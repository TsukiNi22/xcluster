/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file Asking.cpp

File Description:
##  A question asked: made, checked, posted to the sessions
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ask/asking/AskingShared.hpp"
#include "cluster/voice/Vocabulary.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/ask/Asking.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Paths.hpp"
#include "cluster/base/Field.hpp"
#include <functional>
#include <algorithm>
#include <chrono>
#include <thread>
#include <regex>
#include <map>

/* constructor */
_cold cluster::Asking::Asking(cluster::Manager& manager)
    : _manager(manager)
{
}

_cold cluster::Asking::~Asking()
{
    this->flush_(); // the worker is done with this
}

/* the question */
_cold bool cluster::Asking::check(void)
{
    if (this->_manager.replica()) {
        // a replica: the question of its core (true: a new one)
        const cluster::Json json = this->_manager.replicaState("asking");
        const std::string id = json.is_object() ? json.value("request_id", std::string()) : "";
        std::lock_guard<std::mutex> lock(this->_mutex);
        const bool fresh = !id.empty() && !this->_offered.contains(id);
        if (!id.empty()) this->_offered.insert(id);
        return fresh;
    }

    // the one open answered elsewhere (MCP, the web page, its agent cancelled it): closed; none: the next one waiting
    this->read_();
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_ask) {
        this->settle_();
        const std::vector<cluster::Snapshot> held = this->_manager.askers();
        const bool pending = std::any_of(held.begin(), held.end(), [this](const cluster::Snapshot& snap) {
            return snap.spec.id == this->_ask->session && std::any_of(snap.permissions.begin(), snap.permissions.end(),
                [this](const cluster::Permission& p) {return p.requestId == this->_ask->requestId;});
        });
        if (!pending) {
            this->_ask.reset();
            ++this->_version;
        }
        return false;
    }
    const std::vector<cluster::Snapshot> all = this->_manager.askers(); // looked at many times a second: never a transcript copied
    if (!this->_wanted.empty() && std::none_of(all.begin(), all.end(), [this](const cluster::Snapshot& snap) {
        return std::any_of(snap.permissions.begin(), snap.permissions.end(), [this](const cluster::Permission& p) {return p.requestId == this->_wanted;});
    })) this->_wanted.clear(); // gone meanwhile
    for (const cluster::Snapshot& snap: all)
        for (const cluster::Permission& p: snap.permissions) {
            // the one asked from the pending list, else the next one never opened and not in that list
            if (this->_wanted.empty() ? p.hidden || this->_offered.contains(p.requestId) : p.requestId != this->_wanted) continue;
            if (p.tool != "AskUserQuestion" || !p.input.contains("questions") || !p.input["questions"].is_array() || p.input["questions"].empty()) continue;
            this->_wanted.clear();
            this->_offered.insert(p.requestId);
            cluster::Ask ask;
            ask.session = snap.spec.id;
            ask.name = snap.spec.global ? "global" : snap.spec.name;
            ask.requestId = p.requestId;
            ask.questions = cluster::Json::array();
            for (const cluster::Json& question: p.input["questions"])
                ask.questions.push_back(cluster::asking_detail::question_shaped_(question));
            if (this->_manager.config().pathPreviews)
                for (cluster::Json& question: ask.questions) // an image it names: shown in the preview pane
                    cluster::path_previews(question, snap.spec.cwd);
            if (p.input.contains("supports") && p.input["supports"].is_array()) { // a popup of xcluster: what it declares, nothing else
                for (const cluster::Json& control: p.input["supports"])
                    if (control.is_string()) ask.supports.insert(control.get<std::string>());
            } else {
                ask.supports = cluster::ASK_CONTROLS;
                if (!p.requestId.starts_with("core-ask-")) ask.supports.erase("tell"); // told through the tool ask only
            }
            ask.byGlobal = this->_manager.config().interpretBy == "global";
            if (const auto kept = this->_kept.find(p.requestId); kept != this->_kept.end()) { // a popup of the last run: as it was
                const cluster::Json& k = kept->second;
                const std::size_t last = ask.questions.size() - 1;
                try {
                    ask.index = std::min(k.value("index", std::size_t{0}), last);
                    ask.answers = cluster::json_field(k, "answers", cluster::Json::object());
                    ask.review = k.value("review", false) && ask.questions.size() > 1;
                    ask.fillAllowed = k.value("fill_allowed", false);
                    ask.chatModel = k.value("chat_model", std::string());
                    for (const std::size_t i: k.value("adapted", std::set<std::size_t>()))
                        if (i <= last) ask.adapted.insert(i);
                    cluster::asking_detail::notes_read_(ask, cluster::json_field(k, "notes", cluster::Json::array()));
                    for (const cluster::Json& m: cluster::json_field(k, "chat", cluster::Json::array()))
                        if (m.is_object()) ask.chat.emplace_back(m.value("role", std::string()), m.value("text", std::string()));
                    for (const cluster::Json& g: cluster::json_field(k, "given", cluster::Json::array()))
                        if (g.is_object() && g.value("index", last + 1) <= last)
                            ask.given[g.value("index", std::size_t{0})] = {g.value("cursor", 0), g.value("picked", std::set<int>()), g.value("other", std::string())};
                    for (const cluster::Json& t: cluster::json_field(k, "typed", cluster::Json::array()))
                        if (t.is_object() && t.value("index", last + 1) <= last) ask.typed[t.value("index", std::size_t{0})] = t.value("text", std::string());
                } catch (const cluster::Json::exception&) {} // another shape (by hand): what was read kept
                cluster::asking_detail::restore_(ask);
                if (k.value("index", last + 1) <= last && !ask.given.contains(ask.index)) { // on its question: the cursor, the ticks as they were
                    ask.cursor = k.value("cursor", ask.cursor);
                    ask.picked = k.value("picked", ask.picked);
                    if (!k.value("other", std::string()).empty()) ask.other = k.value("other", std::string());
                }
                if (const std::vector<cluster::AskCategory> categories = cluster::ask_categories(ask.questions); !categories.empty()) { // its menu, its reviews
                    if (k.value("menu", false) || k.value("confirm", false)) cluster::asking_detail::menu_(ask, std::clamp(k.value("cursor", 0), 0, static_cast<int>(categories.size()) + 1));
                    ask.confirm = k.value("confirm", false);
                    if (ask.confirm) ask.cursor = std::clamp(k.value("cursor", 0), 0, 1);
                    ask.whole = ask.review && k.value("whole", false);
                }
                this->_kept.erase(kept);
            } else if (const std::vector<cluster::AskCategory> categories = cluster::ask_categories(ask.questions); !categories.empty()) {
                cluster::asking_detail::menu_(ask, static_cast<int>(categories.size())); // its questions sorted in categories: their menu first, the cursor on Next
            } else {
                cluster::asking_detail::restore_(ask); // on its default
            }
            this->_ask = ask;
            ++this->_version;
            this->settle_();
            return true;
        }
    return false;
}

_cold std::optional<cluster::Ask> cluster::Asking::current(void) const
{
    if (this->_manager.replica()) { // an interface of the core: the question of its core (its popup shown here too)
        const cluster::Json j = this->_manager.replicaState("asking");
        if (!j.is_object() || j.value("request_id", std::string()).empty() || !j.contains("questions") || !j["questions"].is_array() || j["questions"].empty())
            return std::nullopt;
        cluster::Ask ask;
        ask.session = j.value("session", std::string());
        ask.name = j.value("name", std::string());
        ask.requestId = j.value("request_id", std::string());
        ask.questions = cluster::json_clean(cluster::json_field(j, "questions", cluster::Json::array())); // never a null among them
        ask.index = std::min(j.value("index", std::size_t{0}), ask.questions.size() - 1);
        ask.cursor = j.value("cursor", 0);
        ask.picked = j.value("picked", std::set<int>());
        ask.other = j.value("other", std::string());
        ask.answers = cluster::json_field(j, "answers", cluster::Json::object());
        ask.chatting = j.value("chatting", false);
        ask.chatTokens = j.value("chat_tokens", std::int64_t{0});
        ask.fillSaid = j.value("fill_pending", std::string());
        ask.fillAllowed = j.value("fill_allowed", false);
        ask.telling = j.value("telling", false);
        ask.global = j.value("global", false);
        ask.work = cluster::json_field(j, "work", cluster::Json());
        ask.adapted = j.value("adapted", std::set<std::size_t>());
        cluster::asking_detail::notes_read_(ask, cluster::json_field(j, "notes", cluster::Json::array()));
        ask.chatSince = ask.chatting ? cluster::now_ms() - j.value("chat_seconds", std::int64_t{0}) * 1000 : 0;
        ask.review = j.value("review", false);
        ask.menu = j.value("menu", false);
        ask.whole = j.value("whole", false);
        ask.confirm = j.value("confirm", false);
        ask.supports = j.value("supports", cluster::ASK_CONTROLS);
        ask.byGlobal = j.value("by_global", false);
        ask.reading = j.value("reading", std::string());
        for (const cluster::Json& m: cluster::json_field(j, "chat", cluster::Json::array()))
            if (m.is_object()) ask.chat.emplace_back(m.value("role", std::string()), m.value("text", std::string()));
        std::lock_guard<std::mutex> lock(this->_localMutex);
        if (this->_local && this->_local->requestId == ask.requestId && this->_local->index == ask.index && cluster::now_ms() - this->_local->at < 2000) {
            ask.cursor = this->_local->cursor; // what was just done here, before the core says it
            ask.picked = this->_local->picked;
            ask.other = this->_local->other;
        }
        return ask;
    }
    std::optional<cluster::Ask> ask;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        ask = this->_ask;
    }
    if (ask && (ask->telling || ask->global)) ask->work = this->work_(*ask); // the session at it: its turn now
    return ask;
}

_cold cluster::Json cluster::Asking::work_(const cluster::Ask& ask) const
{
    // the turn of the session at the questions (the one asking rewriting them, or the global session answering them), like its own line: its
    // step and its time, the turn's time and tokens, the tools running; queued: what it does first
    const std::string who = ask.global ? GLOBAL_ID : ask.session;
    cluster::Json work = {{"who", ask.global ? std::string("the global session") : ask.name}, {"global", ask.global},
        {"given_ms", ask.global && ask.globalSince > 0 ? cluster::now_ms() - ask.globalSince : 0}, {"working", false}};
    const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(who);
    if (!snap) return work;
    bool waiting = false; // the questions still in its queue: its turn is on something else
    for (const std::string& queued: snap->queue)
        if (ask.global && queued.find(ask.requestId) != std::string::npos) waiting = true;
    work["queued"] = waiting;
    if (snap->state != cluster::State::Working) return work;
    const cluster::Json turn = cluster::turn_state(*snap);
    cluster::Json tools = cluster::Json::array();
    for (const cluster::Json& tool: cluster::json_field(turn, "tools", cluster::Json::array()))
        tools.push_back({{"name", tool.value("name", std::string())}, {"summary", tool.value("summary", std::string())}, {"ms", tool.value("ms", std::int64_t{0})}});
    work["working"] = true;
    work["verb"] = turn.value("verb", std::string());
    work["step_ms"] = turn.value("step_ms", std::int64_t{0});
    work["turn_ms"] = turn.value("turn_ms", std::int64_t{0});
    work["tokens"] = turn.value("tokens", std::string());
    work["detail"] = turn.value("detail", std::string());
    work["tools"] = std::move(tools);
    return work;
}

_cold void cluster::Asking::flush_(void)
{
    // the core has what was done here (in order) before a command that depends on it; the local view no longer needed
    for (int waited = 0; waited < 3000; ++waited) {
        {
            std::lock_guard<std::mutex> lock(this->_postMutex);
            if (this->_posts.empty() && !this->_posting) break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::lock_guard<std::mutex> lock(this->_localMutex);
    this->_local.reset();
}

_cold void cluster::Asking::post_(cluster::Json request)
{
    request["cmd"] = "ask";
    {
        std::lock_guard<std::mutex> lock(this->_postMutex);
        this->_posts.push_back(std::move(request));
        if (this->_posting) return;
        this->_posting = true;
    }
    cluster::guarded([this]() {
        while (true) {
            cluster::Json next;
            {
                std::lock_guard<std::mutex> lock(this->_postMutex);
                if (this->_posts.empty()) {
                    this->_posting = false;
                    return;
                }
                next = std::move(this->_posts.front());
                this->_posts.pop_front();
            }
            try {
                (void)this->_manager.call(next);
            } catch (const utils::exception::IException&) {}
        }
    }).detach();
}

_cold void cluster::Asking::local_(const std::function<void(cluster::Ask&)>& change)
{
    std::optional<cluster::Ask> ask = this->current();
    if (!ask) return;
    change(*ask);
    std::lock_guard<std::mutex> lock(this->_localMutex);
    this->_local = Local{ask->requestId, ask->index, ask->cursor, ask->picked, ask->other, cluster::now_ms()};
}
