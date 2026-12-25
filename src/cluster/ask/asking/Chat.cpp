/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file Chat.cpp

File Description:
##  A question asked: the chat about a question, notes, rewrites
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ask/asking/AskingShared.hpp"
#include "cluster/voice/Vocabulary.hpp"
#include "cluster/voice/VoiceLogic.hpp"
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

_cold std::string cluster::Asking::chat(const std::string& text)
{
    if (this->_manager.replica()) {
        this->flush_();
        try {
            const cluster::Json r = this->_manager.call({{"cmd", "ask"}, {"action", "chat"}, {"text", text}});
            return r.is_object() ? r.value("done", std::string()) : std::string();
        } catch (const utils::exception::IException& e) {
            return e.info();
        }
    }

    // a side chat about the questions with a small model ([sessions] chat_model): its answer comes back here, the agent sees none of it.
    // A /command of its own (/clear, /model, /help) done here: this chat only, never sent to its model nor to the session
    const std::string message = cluster::trim(text);
    if (message.empty()) return "nothing to send";
    static const std::regex command("^/([A-Za-z][A-Za-z0-9_-]*)(\\s+[\\s\\S]*)?$");
    if (std::smatch found; std::regex_match(message, found, command)) return this->chatCommand_(found[1].str(), cluster::trim(found[2].str()));
    cluster::Ask ask;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_ask) return "no question";
        if (!this->_ask->can("chat")) return "not for this question";
        if (this->_ask->chatting) return "its answer is still coming";
        this->_ask->chat.emplace_back("user", message);
        this->_ask->chatting = true;
        this->_ask->chatSince = cluster::now_ms();
        this->_ask->chatTokens = 0;
        this->_ask->chatAbort = std::make_shared<cluster::Abort>();
        ++this->_ask->chatTurn;
        ++this->_version;
        ask = *this->_ask;
    }
    try {
        this->_manager.chatAbout(ask);
    } catch (const utils::exception::IException& e) {
        this->chatAnswer(ask.requestId, ask.chatTurn, std::string("(no answer: ") + e.info() + ")");
    }
    return "";
}

_cold std::string cluster::Asking::chatCommand_(const std::string& name, const std::string& argument)
{
    // a command of the chat: its effect on this chat only (the questions, the answers, the session and the settings untouched), told in it by a
    // line of xcluster (role "xcluster": shown, never given to its model)
    std::string lowered = name;
    std::transform(lowered.begin(), lowered.end(), lowered.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
    const std::string setting = this->_manager.config().chatModel;
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask) return "no question";
    cluster::Ask& a = *this->_ask;
    const std::string current = !a.chatModel.empty() ? a.chatModel + " (this chat)"
        : setting.empty() ? std::string("a small model: haiku for Anthropic, else the model of the session ([sessions] chat_model empty)")
        : setting + " ([sessions] chat_model)";
    std::string said;
    if (lowered == "clear") {
        a.chat.clear(); // its answer coming, if any: its model stopped, dropped when it comes
        if (a.chatting && a.chatAbort) a.chatAbort->stop();
        a.chatting = false;
        a.chatTokens = 0;
        a.fillPending = nullptr;
        a.fillSaid.clear();
        ++a.chatTurn;
    } else if (lowered == "model" && argument.empty()) {
        said = "/model: this chat answers with " + current;
    } else if (lowered == "model") {
        const bool reset = argument == "default" || argument == "reset" || argument == "-";
        a.chatModel = reset ? std::string() : argument;
        said = "/model " + argument + ": this chat answers with " + (reset ? (setting.empty() ? std::string("the small model ([sessions] chat_model)") : setting + " ([sessions] chat_model)")
            : argument + " now (this chat only: [sessions] chat_model and the session unchanged)");
    } else {
        said = lowered == "help" ? std::string("the commands of this chat (never sent to its model nor to the session):") : "/" + name + " is not a command of this chat: "
            "nothing sent (its model nor the session); its commands:";
        for (const auto &[command, what]: cluster::CHAT_COMMANDS)
            said += "\n/" + command + ": " + what;
        said += "\nits model now: " + current;
    }
    if (!said.empty()) a.chat.emplace_back("xcluster", said);
    ++this->_version;
    return "";
}

_cold void cluster::Asking::note(const int question, const int option, const std::string& text)
{
    // a note on an option, sent with its answer ("Red (note: ...)"): any option, chosen or not yet; "" removes it
    const std::function<void(cluster::Ask&)> apply = [question, option, text](cluster::Ask& a) {
        const std::size_t at = question < 0 ? a.index : static_cast<std::size_t>(question);
        if (at >= a.questions.size() || option < 0 || option >= static_cast<int>(cluster::json_field(a.questions[at], "options", cluster::Json::array()).size())) return;
        const std::string said = cluster::trim(text);
        if (said.empty()) {
            a.notes[at].erase(option);
            if (a.notes[at].empty()) a.notes.erase(at);
        } else {
            a.notes[at][option] = said;
        }
    };
    if (this->_manager.replica()) {
        this->local_(apply);
        this->post_({{"action", "note"}, {"question", question}, {"option", option}, {"text", text}});
        return;
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask || !this->_ask->can("notes")) return;
    apply(*this->_ask);
    ++this->_version;
}

_cold std::string cluster::Asking::tell(const std::string& text)
{
    if (this->_manager.replica()) {
        this->flush_();
        try {
            return this->_manager.call({{"cmd", "ask"}, {"action", "tell"}, {"text", text}}).value("done", std::string());
        } catch (const utils::exception::IException& e) {
            return e.info();
        }
    }
    // the session asking told something in its own conversation (no fork): its call of ask returns it, the popup stays open; it rewrites the questions in place
    const std::string message = cluster::trim(text);
    if (message.empty()) return "nothing to tell";
    // /clear: the chat shown in the popup emptied, as in the chat about the question; nothing told: the session, its turn, a rewrite under way and the
    // answer of the small model coming are left as they are
    static const std::regex clear("^/clear(\\s+[\\s\\S]*)?$", std::regex::icase);
    if (std::regex_match(message, clear)) {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_ask) return "no question";
        this->_ask->chat.clear();
        ++this->_version;
        return "";
    }
    std::string requestId;
    cluster::Json answers;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_ask && !this->_ask->can("tell")) return "not for this question";
        if (!this->_ask) return "no question";
        if (!this->_ask->requestId.starts_with("core-ask-")) return "only the questions of the tool ask of xcluster ([agent] questions = xcluster): use the chat";
        if (this->_ask->telling) return "the session is still on what you told it";
        this->_ask->chat.emplace_back("told", message);
        this->_ask->telling = true;
        requestId = this->_ask->requestId;
        answers = cluster::answers_noted(*this->_ask, this->_ask->answers);
        ++this->_version;
    }
    const std::string why = this->_manager.askToolTell(requestId, message, answers);
    if (why.empty()) return "";
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_ask && this->_ask->requestId == requestId) {
        this->_ask->telling = false;
        this->_ask->chat.emplace_back("session", "(not told: " + why + ")");
        ++this->_version;
    }
    return why;
}

_cold void cluster::Asking::rewrite(const std::string& requestId, const cluster::Json& questions, const cluster::Json& carry, const std::string& reply)
{
    // the questions rewritten by the session: each answer given carried to its question (the same text, or the one it says it replaces): kept as it
    // is when nothing of it changed, adapted (a yellow ⚠: the options it chose mapped by label) when its question or options did, dropped when the
    // session says so (a question of another meaning) or when nothing of it is left; the popup stays where the user was
    std::string asker;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_ask) asker = this->_ask->session;
    }
    const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(asker); // before the lock: the folder its relative paths start at
    const std::string cwd = snap ? snap->spec.cwd : std::string("~");
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask || this->_ask->requestId != requestId) return; // not open: it opens with the new questions
    cluster::Ask& a = *this->_ask;
    const cluster::Json before = a.questions;
    const std::function<std::string(std::string)> lower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
        return cluster::trim(s);
    };
    const std::function<std::vector<std::string>(const cluster::Json&)> labels = [](const cluster::Json& q) {
        std::vector<std::string> out;
        for (const cluster::Json& o: cluster::json_field(q, "options", cluster::Json::array()))
            out.push_back(o.value("label", std::string()));
        return out;
    };
    cluster::Json now = cluster::Json::array();
    for (const cluster::Json& q: questions)
        now.push_back(cluster::asking_detail::question_shaped_(q));
    if (this->_manager.config().pathPreviews)
        for (cluster::Json& q: now) // an image it names: shown in the preview pane
            cluster::path_previews(q, cwd);
    cluster::Json answers = cluster::Json::object();
    std::map<std::size_t, cluster::Ask::Given> given;
    std::map<std::size_t, std::string> typed;
    std::set<std::size_t> adapted;
    std::map<std::size_t, std::map<int, std::string>> notes; // each note on the option of the same label
    std::map<std::size_t, std::size_t> moved; // old index -> new one
    for (std::size_t i = 0; i < now.size(); ++i) {
        const cluster::Json& q = now[i];
        const cluster::Json how = carry.is_array() && i < carry.size() && carry[i].is_object() ? carry[i] : cluster::Json::object();
        const std::string mode = lower(how.value("answer", std::string()));
        std::size_t from = before.size();
        if (how.contains("was") && how["was"].is_number_integer() && how["was"].get<int>() >= 1 && static_cast<std::size_t>(how["was"].get<int>()) <= before.size())
            from = static_cast<std::size_t>(how["was"].get<int>() - 1);
        for (std::size_t j = 0; j < before.size() && from == before.size(); ++j)
            if (lower(before[j].value("question", std::string())) == lower(q.value("question", std::string()))) from = j;
        if (from == before.size()) continue; // a new question
        if (!moved.contains(from)) moved[from] = i;
        if (mode == "reset") continue; // another meaning: asked anew
        const cluster::Json& old = before[from];
        if (const auto noted = a.notes.find(from); noted != a.notes.end())
            for (const auto &[k, text]: noted->second)
                for (std::size_t n = 0; k < static_cast<int>(cluster::json_field(old, "options", cluster::Json::array()).size()) && n < cluster::json_field(q, "options", cluster::Json::array()).size(); ++n)
                    if (lower(q["options"][n].value("label", std::string())) == lower(old["options"][static_cast<std::size_t>(k)].value("label", std::string())))
                        notes[i][static_cast<int>(n)] = text;
        const std::string oldValue = a.answers.value(old.value("question", std::string()), std::string());
        const auto typedOld = a.typed.find(from);
        if (typedOld != a.typed.end()) typed[i] = typedOld->second;
        const auto kept = a.given.find(from);
        if (oldValue.empty() && kept == a.given.end()) continue; // nothing answered on it
        const std::vector<std::string> oldLabels = labels(old);
        const std::vector<std::string> newLabels = labels(q);
        const int oldCount = static_cast<int>(oldLabels.size());
        const int newCount = static_cast<int>(newLabels.size());
        const std::function<int(int)> map = [&](const int k) {
            if (k >= oldCount) return newCount; // Other
            for (int n = 0; n < newCount; ++n)
                if (lower(newLabels[static_cast<std::size_t>(n)]) == lower(oldLabels[static_cast<std::size_t>(k)])) return n;
            return -1;
        };
        cluster::Ask::Given g;
        if (kept != a.given.end()) {
            g.other = kept->second.other;
            for (const int k: kept->second.picked)
                if (const int n = map(k); n >= 0) g.picked.insert(n);
            g.cursor = map(kept->second.cursor);
            if (g.cursor < 0) g.cursor = g.picked.empty() ? -1 : *g.picked.begin();
        } else { // answered by another way (the voice, the page): from its text
            g.cursor = -1;
            for (int n = 0; n < newCount; ++n)
                if (oldValue == newLabels[static_cast<std::size_t>(n)] || oldValue.find(newLabels[static_cast<std::size_t>(n)] + ", ") != std::string::npos
                    || oldValue.ends_with(", " + newLabels[static_cast<std::size_t>(n)])) {
                    if (g.cursor < 0) g.cursor = n;
                    g.picked.insert(n);
                }
            if (g.cursor < 0) {
                g.cursor = newCount;
                g.other = oldValue;
            }
        }
        if (!q.value("multiSelect", false)) g.picked.clear();
        if (g.cursor < 0) continue; // the option it chose is gone: nothing left of it
        const std::string value = oldValue == "(none)" && q.value("multiSelect", false) ? oldValue : cluster::asking_detail::answer_of_(q, g.cursor, g.picked, g.other);
        if (value.empty()) continue;
        if (!oldValue.empty()) answers[q.value("question", std::string())] = value;
        if (kept != a.given.end()) given[i] = g;
        const bool same = old.value("question", std::string()) == q.value("question", std::string()) && oldLabels == newLabels
            && old.value("multiSelect", false) == q.value("multiSelect", false) && value == oldValue;
        if (mode == "adapt" || (!same && mode != "keep") || value != oldValue) adapted.insert(i);
        else if (a.adapted.contains(from)) adapted.insert(i); // not checked yet since its last rewrite
    }
    a.questions = now;
    a.answers = answers;
    a.given = given;
    a.typed = typed;
    a.adapted = adapted;
    a.notes = notes;
    a.fix = false;
    const std::size_t was = a.index;
    a.index = moved.contains(was) ? moved[was] : std::min(was, now.size() - 1);
    const std::vector<cluster::AskCategory> categories = cluster::ask_categories(now);
    const int row = a.cursor; // the menu: its row kept (within the new categories)
    if (categories.empty()) {
        a.menu = false;
        a.whole = false;
        a.confirm = false;
    } else if (a.menu) {
        a.confirm = false; // what it confirmed changed: asked again
    } else if (a.review && a.whole) {
        a.index = now.size() - 1;
    } else if (a.review) { // the review of its category, the new questions of it flagged there
        a.index = categories[cluster::ask_category(categories, a.index)].to - 1;
    }
    if (categories.empty() && a.review && now.size() < 2) a.review = false;
    if (categories.empty() && a.review) a.index = now.size() - 1;
    for (std::size_t i = 0; categories.empty() && a.review && i < now.size(); ++i)
        if (!answers.contains(now[i].value("question", std::string()))) { // a new question or one asked anew: shown, not the review
            a.review = false;
            a.index = i;
        }
    cluster::asking_detail::restore_(a);
    if (a.menu) a.cursor = std::clamp(row, 0, static_cast<int>(categories.size()) + 1);
    a.telling = false;
    a.fillPending = nullptr;
    a.fillSaid.clear();
    a.chat.emplace_back("session", reply.empty() ? std::string("(the questions rewritten)") : reply);
    ++this->_version;
}

_cold void cluster::Asking::turnOver(const std::string& session)
{
    this->readDone_(session);
    if (session == GLOBAL_ID) {
        // the global session ended a turn with the questions given still waiting (not answered, not in its queue any more): back to the user
        std::optional<cluster::Ask> given;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (this->_ask && this->_ask->global) given = this->_ask;
        }
        if (!given) return;
        const std::optional<cluster::Snapshot> global = this->_manager.snapshot(GLOBAL_ID);
        if (global && std::any_of(global->queue.begin(), global->queue.end(), [&given](const std::string& q) {return q.find(given->requestId) != std::string::npos;}))
            return; // its turn was on something else: they come next
        const std::optional<cluster::Snapshot> asking = this->_manager.snapshot(given->session);
        if (!asking || std::none_of(asking->permissions.begin(), asking->permissions.end(), [&given](const cluster::Permission& p) {return p.requestId == given->requestId;}))
            return; // answered: the popup closes by itself
        std::string said;
        if (global)
            for (auto it = global->entries.rbegin(); it != global->entries.rend() && said.empty(); ++it)
                if (it->kind == cluster::EntryKind::Assistant) said = cluster::one_line(it->text, 200); // its last words: why, maybe
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_ask || this->_ask->requestId != given->requestId || !this->_ask->global) return;
        this->_ask->global = false;
        this->_ask->chat.emplace_back("xcluster", "the global session ended its turn without answering them" + (said.empty() ? std::string() : ": " + said)
            + " - answer them here, or give them again");
        ++this->_version;
        return;
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask || this->_ask->session != session || !this->_ask->telling) return;
    this->_ask->telling = false;
    this->_ask->chat.emplace_back("session", "(it answered in its conversation, the questions as they were)");
    ++this->_version;
}

_cold cluster::Json cluster::Asking::keep(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->_ask ? cluster::Asking::state_(*this->_ask) : cluster::Json();
}

_cold cluster::Json cluster::Asking::kept(const std::string& requestId) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    const auto it = this->_kept.find(requestId);
    return it == this->_kept.end() ? cluster::Json() : it->second;
}

_cold cluster::Json cluster::Asking::later(const std::string& requestId, const std::string& newId)
{
    const std::string id = newId.empty() ? requestId : newId;
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_ask && this->_ask->requestId == requestId) {
        this->_kept[requestId] = cluster::Asking::state_(*this->_ask);
        this->_ask.reset();
        ++this->_version;
    }
    if (this->_wanted == requestId) this->_wanted.clear();
    cluster::Json answers = cluster::Json::object();
    if (auto it = this->_kept.find(requestId); it != this->_kept.end()) {
        cluster::Json state = it->second;
        answers = cluster::json_field(state, "answers", cluster::Json::object());
        state["request_id"] = id;
        this->_kept.erase(it);
        this->_kept[id] = std::move(state);
    }
    this->_offered.insert(id);
    return answers;
}

_cold void cluster::Asking::open(const std::string& requestId)
{
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_ask) {
            if (this->_ask->requestId == requestId) return;
            this->_kept[this->_ask->requestId] = cluster::Asking::state_(*this->_ask);
            this->_offered.erase(this->_ask->requestId);
            this->_ask.reset();
        }
        this->_wanted = requestId;
        ++this->_version;
    }
    (void)this->check();
}

_cold void cluster::Asking::offer(const std::string& requestId)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_offered.erase(requestId);
}

_cold cluster::Json cluster::Asking::state_(const cluster::Ask& a)
{
    cluster::Json chat = cluster::Json::array();
    for (const auto &[role, text]: a.chat)
        chat.push_back({{"role", role}, {"text", text}});
    cluster::Json given = cluster::Json::array();
    for (const auto &[index, g]: a.given)
        given.push_back({{"index", index}, {"cursor", g.cursor}, {"picked", g.picked}, {"other", g.other}});
    cluster::Json typed = cluster::Json::array();
    for (const auto &[index, text]: a.typed)
        typed.push_back({{"index", index}, {"text", text}});
    return {{"request_id", a.requestId}, {"session", a.session}, {"index", a.index}, {"cursor", a.cursor}, {"picked", a.picked}, {"other", a.other},
        {"answers", a.answers}, {"review", a.review}, {"fill_allowed", a.fillAllowed}, {"chat", chat}, {"chat_model", a.chatModel}, {"given", given}, {"typed", typed},
        {"adapted", a.adapted}, {"notes", cluster::asking_detail::notes_json_(a)}, {"menu", a.menu}, {"whole", a.whole}, {"confirm", a.confirm}};
}

_cold void cluster::Asking::restore(const cluster::Json& state)
{
    if (!state.is_object() || state.value("request_id", std::string()).empty()) return;
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_kept[state.value("request_id", std::string())] = state;
}

_cold std::string cluster::chat_thinking(const cluster::Ask& ask)
{
    const std::int64_t seconds = std::max<std::int64_t>(0, (cluster::now_ms() - ask.chatSince) / 1000);
    return "thinking… " + std::to_string(seconds) + "s" + (ask.chatTokens > 0 ? " · ↓ " + cluster::human_tokens(ask.chatTokens) + " tokens" : std::string());
}

_cold std::vector<std::string> cluster::ask_work(const cluster::Ask& ask)
{
    // the session at the questions, live: who and what (given since), its step and time, the turn's time and tokens, the tools running
    std::vector<std::string> lines;
    if (!ask.telling && !ask.global) return lines;
    const cluster::Json& w = ask.work.is_object() ? ask.work : cluster::Json::object();
    const std::int64_t given = w.value("given_ms", std::int64_t{0});
    lines.push_back(ask.global ? "the global session answers them" + (given >= 1000 ? " (given " + cluster::took(given) + " ago)" : std::string()) + " - you may still answer here"
        : ask.name + " reads what you told it and rewrites the questions (your answers kept)");
    if (!w.value("working", false)) {
        lines.push_back(w.value("queued", false) ? "queued: it ends what it does first" : "starting its turn…");
        return lines;
    }
    const std::string tokens = w.value("tokens", std::string());
    lines.push_back(w.value("verb", std::string("Working")) + "… " + cluster::took(w.value("step_ms", std::int64_t{0})) + "  (turn " + cluster::took(w.value("turn_ms", std::int64_t{0}))
        + (tokens.empty() ? "" : " · ↓ " + tokens) + ")" + (w.value("queued", false) ? " · yours queued after it" : ""));
    const cluster::Json tools = cluster::json_field(w, "tools", cluster::Json::array());
    for (std::size_t k = 0; k < tools.size() && k < 3; ++k) {
        const std::string name = tools[k].value("name", std::string());
        lines.push_back("⎿ " + (name.starts_with("mcp__") ? name.substr(name.rfind("__") + 2) : name) + " " + cluster::one_line(tools[k].value("summary", std::string()), 70)
            + "  " + cluster::took(tools[k].value("ms", std::int64_t{0})));
    }
    if (tools.empty() && !w.value("detail", std::string()).empty()) lines.push_back("⎿ " + cluster::one_line(w.value("detail", std::string()), 90));
    return lines;
}

_cold void cluster::Asking::chatProgress(const std::string& requestId, const std::uint64_t turn, const std::int64_t tokens)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask || this->_ask->requestId != requestId || this->_ask->chatTurn != turn || !this->_ask->chatting || this->_ask->chatTokens == tokens) return;
    this->_ask->chatTokens = tokens;
    ++this->_version;
}

_cold void cluster::Asking::chatAnswer(const std::string& requestId, const std::uint64_t turn, const std::string& text)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask || this->_ask->requestId != requestId) return; // answered meanwhile: its chat goes with it
    if (this->_ask->chatTurn != turn) return; // the chat cleared meanwhile (/clear): an answer to nothing
    cluster::Ask& a = *this->_ask;
    std::string said = text;
    const std::size_t open = said.find("<fill>");
    const std::size_t close = open == std::string::npos ? std::string::npos : said.find("</fill>", open);
    if (open != std::string::npos) { // the answers it fills when asked to: taken out of its text, never sent
        const cluster::Json fill = cluster::json_parse(said.substr(open + 6, close == std::string::npos ? std::string::npos : close - open - 6), nullptr, false);
        said = cluster::trim(said.substr(0, open) + (close == std::string::npos ? std::string() : said.substr(close + 7)));
        const std::string what = fill.is_discarded() ? std::string() : cluster::asking_detail::fill_(a, fill, false);
        if (!what.empty() && a.fillAllowed) {
            said += "\n(filled: " + cluster::asking_detail::fill_(a, fill, true) + ")";
        } else if (!what.empty()) {
            a.fillPending = fill;
            a.fillSaid = what;
        }
    }
    a.chat.emplace_back("assistant", said.empty() ? std::string("(filled)") : said);
    a.chatting = false;
    ++this->_version;
}

_cold std::string cluster::Asking::spoken(const std::string& sentence)
{
    if (this->_manager.replica()) {
        this->flush_();
        try {
            const cluster::Json r = this->_manager.call({{"cmd", "ask"}, {"action", "say"}, {"text", sentence}});
            return r.is_object() ? r.value("done", std::string()) : std::string();
        } catch (const utils::exception::IException& e) {
            return e.info();
        }
    }

    // a sentence while a question is shown: a word of [send] / [next] (validated), [back], [cancel], [other] <its text>,
    // a number or the label of an option (chosen); anything else: not for it
    const std::optional<cluster::Ask> ask = this->current();
    if (!ask) return "";
    const cluster::VoiceConf& conf = this->_manager.config().voice;
    cluster::VoiceWords words = cluster::voice_words(cluster::voice_words_path(conf.words));
    words.cancel.insert(words.cancel.end(), conf.cancelWords.begin(), conf.cancelWords.end());
    words.send.insert(words.send.end(), conf.sendWords.begin(), conf.sendWords.end());
    const std::string key = cluster::vocabulary_key(sentence);
    if (key.empty()) return "";
    // the command words of an action, taken as said: decline, validate, back
    const std::function<std::string(const std::string&)> act = [&](const std::string& action) -> std::string {
        if (action == "cancel") {
            this->decline();
            return "question declined";
        }
        if (action == "back") {
            this->back();
            return "previous question";
        }
        const cluster::Json& shown = cluster::asking_detail::question_at_(ask->questions, ask->index);
        if (!ask->review && !ask->menu && !shown.value("multiSelect", false) && !ask->touched && !ask->answers.contains(shown.value("question", std::string())))
            return "choose an option first (a number, or its name)"; // the cursor alone is not an answer
        const std::string why = this->next();
        return why.empty() ? (this->current() ? "next question" : "answered") : why;
    };
    std::vector<std::string> validate = words.send;
    validate.insert(validate.end(), words.next.begin(), words.next.end());
    const std::vector<std::pair<std::string, std::vector<std::string>>> actions = {{"cancel", words.cancel}, {"send", validate}, {"back", words.back}};
    if (const cluster::VoiceMatch match = cluster::voice_match(sentence, actions, false); !match.action.empty()) return act(match.action);
    if (cluster::asking_detail::is_(key, words.global)) return this->toGlobal();
    // "<other word> <the answer>"
    const std::string text = cluster::trim(sentence);
    const std::size_t space = text.find(' ');
    if (space != std::string::npos && cluster::asking_detail::is_(cluster::vocabulary_key(text.substr(0, space)), words.other)) {
        std::string answer = cluster::trim(text.substr(space + 1));
        while (!answer.empty() && (answer.back() == '.' || answer.back() == '!')) answer.pop_back();
        this->setOther(answer);
        return "other: " + answer;
    }
    const cluster::Json options = cluster::json_field(cluster::asking_detail::question_at_(ask->questions, ask->index), "options", cluster::Json::array());
    if (const int n = cluster::asking_detail::number_(key); n > 0 && n <= static_cast<int>(options.size()) + 1) {
        this->choose(n - 1);
        return "option " + std::to_string(n);
    }
    for (std::size_t i = 0; i < options.size(); ++i) {
        const std::string label = cluster::vocabulary_key(options[i].value("label", std::string()));
        if (label.size() >= 3 && (key.find(label) != std::string::npos || (key.size() >= 4 && label.find(key) != std::string::npos))) {
            this->choose(static_cast<int>(i));
            return "option " + std::to_string(i + 1) + ": " + options[i].value("label", std::string());
        }
    }
    // neither a number nor a label: a command word heard a little wrong
    if (const cluster::VoiceMatch match = cluster::voice_match(sentence, actions, true); !match.action.empty())
        return "taken as \"" + match.word + "\": " + act(match.action);
    return "";
}
