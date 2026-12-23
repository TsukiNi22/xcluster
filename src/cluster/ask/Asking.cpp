/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file Asking.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/voice/Vocabulary.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/ask/Asking.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Paths.hpp"
#include <algorithm>
#include <functional>
#include <chrono>
#include <thread>
#include <regex>
#include <map>

static constexpr std::size_t OTHER_MAX = 256 * 1024; // the answer typed on Other: a long paste kept whole (never megabytes)

/* tools */
// the question shown (its index past the last one: the review page, or a malformed ask): an empty object, never a null read
_cold static const cluster::Json& question_at_(const cluster::Json& questions, const int index)
{
    static const cluster::Json none = cluster::Json::object();
    if (!questions.is_array() || index < 0 || static_cast<std::size_t>(index) >= questions.size() || !questions[static_cast<std::size_t>(index)].is_object()) return none;
    return questions[static_cast<std::size_t>(index)];
}

_cold static std::string shown_text_(const cluster::Json& value)
{
    return value.is_string() ? value.get<std::string>() : value.is_null() ? std::string() : value.dump(-1, ' ', false, cluster::JSON_LENIENT);
}

_cold static cluster::Json question_shaped_(const cluster::Json& given)
{
    // a question as an agent wrote it: only a non-empty array is checked before it gets here. The shape every line here and every interface reads: its texts are strings,
    // multiSelect a boolean, each option an object (value() throws on anything else: a request refused, a question that cannot even be declined). A normal one stays as it is
    const std::function<bool(const cluster::Json&, const char*)> text = [](const cluster::Json& object, const char* key) {return !object.contains(key) || object[key].is_string();};
    bool normal = given.is_object() && text(given, "question") && text(given, "header") && (!given.contains("multiSelect") || given["multiSelect"].is_boolean())
        && (!given.contains("options") || given["options"].is_array());
    if (normal && given.contains("options"))
        for (const cluster::Json& option: given["options"])
            normal = normal && option.is_object() && text(option, "label") && text(option, "description");
    if (normal) return given;
    cluster::Json q = {{"options", cluster::Json::array()}, {"multiSelect", false}};
    if (!given.is_object()) {
        q["question"] = shown_text_(given);
        return q;
    }
    for (const char* key: {"question", "header"})
        if (given.contains(key)) q[key] = shown_text_(given[key]);
    for (const char* key: {"category", "category_about"}) // its category (the tool ask sorted them): kept as it is
        if (given.contains(key) && given[key].is_string()) q[key] = given[key];
    q["multiSelect"] = given.contains("multiSelect") && given["multiSelect"].is_boolean() && given["multiSelect"].get<bool>();
    if (!given.contains("options")) return q;
    for (const cluster::Json& option: given["options"]) {
        cluster::Json shown = {{"label", option.is_object() ? std::string() : shown_text_(option)}};
        if (option.is_object()) {
            for (const char* key: {"label", "description"})
                if (option.contains(key)) shown[key] = shown_text_(option[key]);
            if (option.contains("preview")) shown["preview"] = option["preview"];
        }
        q["options"].push_back(std::move(shown));
    }
    return q;
}

_cold static int number_(const std::string& key)
{
    // "deux", "option 3", "le premier", "2": its number (1..9), 0: not one
    static const std::map<std::string, int> numbers = {{"un", 1}, {"une", 1}, {"premier", 1}, {"premiere", 1}, {"one", 1}, {"first", 1},
        {"deux", 2}, {"second", 2}, {"seconde", 2}, {"deuxieme", 2}, {"two", 2}, {"trois", 3}, {"troisieme", 3}, {"three", 3}, {"third", 3},
        {"quatre", 4}, {"quatrieme", 4}, {"four", 4}, {"fourth", 4}, {"cinq", 5}, {"cinquieme", 5}, {"five", 5}, {"fifth", 5}, {"six", 6},
        {"sixieme", 6}, {"sixth", 6}, {"sept", 7}, {"seven", 7}, {"huit", 8}, {"eight", 8}, {"neuf", 9}, {"nine", 9}};
    std::string rest = key;
    for (const std::string prefix: {"option", "numero", "choix", "reponse", "choisis", "prends", "le", "la", "number", "choice", "the"})
        if (rest.starts_with(prefix) && rest.size() > prefix.size()) rest = rest.substr(prefix.size());
    if (rest.size() == 1 && rest[0] >= '1' && rest[0] <= '9') return rest[0] - '0';
    return numbers.contains(rest) ? numbers.at(rest) : 0;
}

_cold static bool is_(const std::string& key, const std::vector<std::string>& words)
{
    return std::any_of(words.begin(), words.end(), [&key](const std::string& word) {return cluster::vocabulary_key(word) == key;});
}

_cold static void restore_(cluster::Ask& a)
{
    // the question shown, as it was answered (the option marked, the ticks, the Other text), else the first option; the cursor
    // moved while browsing is never kept
    a.touched = false;
    a.cursor = 0;
    a.picked.clear();
    a.other.clear();
    // what was written on its Other and not validated stays, on any way back (Tab, an arrow, the review); the answer recorded does not change by it
    const auto typed = a.typed.find(a.index);
    const auto kept = a.given.find(a.index);
    if (kept != a.given.end()) {
        a.cursor = kept->second.cursor;
        a.picked = kept->second.picked;
        a.other = typed != a.typed.end() ? typed->second : kept->second.other;
        return;
    }
    const cluster::Json& q = question_at_(a.questions, a.index);
    const std::string previous = a.answers.value(q.value("question", std::string()), std::string());
    if (previous.empty()) {
        if (typed != a.typed.end()) { // nothing else on this question: back on what was being written
            a.other = typed->second;
            a.cursor = static_cast<int>(q.value("options", cluster::Json::array()).size());
        }
        return;
    }
    // answered by another way (the voice, the page): from its text
    const cluster::Json options = q.value("options", cluster::Json::array());
    const bool multi = q.value("multiSelect", false);
    bool found = false;
    for (std::size_t i = 0; i < options.size(); ++i) {
        const std::string label = options[i].value("label", std::string());
        if (multi ? previous == label || previous.find(label + ", ") != std::string::npos || previous.ends_with(", " + label) : previous == label) {
            if (!found) a.cursor = static_cast<int>(i);
            if (multi) a.picked.insert(static_cast<int>(i));
            found = true;
        }
    }
    if (!found) { // a typed answer: on Other
        a.cursor = static_cast<int>(options.size());
        a.other = previous;
    }
    if (typed != a.typed.end()) a.other = typed->second;
}

_cold static void enter_(cluster::Ask& a, const cluster::AskCategory& category)
{
    // a category shown from its menu: its first question not answered (all answered: its first one), as it was answered
    a.menu = false;
    a.whole = false;
    a.confirm = false;
    a.review = false;
    a.fix = false;
    a.index = category.from;
    for (std::size_t i = category.from; i < category.to; ++i)
        if (!a.answers.contains(question_at_(a.questions, static_cast<int>(i)).value("question", std::string()))) {
            a.index = i;
            break;
        }
    restore_(a);
}

_cold static void menu_(cluster::Ask& a, const int row)
{
    // the menu of the categories, the cursor on that row (a category, Next, Submit); what was ticked or typed on a question is kept in its answer / its Other
    a.menu = true;
    a.whole = false;
    a.confirm = false;
    a.review = false;
    a.fix = false;
    a.touched = false;
    a.picked.clear();
    a.other.clear();
    a.cursor = row;
}

_cold static bool next_category_(cluster::Ask& a, const std::vector<cluster::AskCategory>& categories)
{
    // Next of the menu: the first category not finished; all answered: the review of every answer (false: nothing to do)
    for (const cluster::AskCategory& category: categories)
        if (cluster::ask_answered(a, category) < category.to - category.from) {
            enter_(a, category);
            return true;
        }
    a.menu = false;
    a.confirm = false;
    a.review = true;
    a.whole = true;
    a.index = a.questions.size() - 1;
    return true;
}

_cold static std::string answer_of_(const cluster::Json& q, const int cursor, const std::set<int>& picked, const std::string& other)
{
    // the answer of a question as chosen (labels of the options, several joined by ", "; other: the text typed), "" none
    const cluster::Json options = q.value("options", cluster::Json::array());
    const int count = static_cast<int>(options.size());
    std::string value;
    const std::function<void(const std::string&)> add = [&value](const std::string& part) {
        if (!cluster::trim(part).empty()) value += (value.empty() ? "" : ", ") + cluster::trim(part);
    };
    if (q.value("multiSelect", false)) {
        for (const int i: picked)
            if (i < count) add(options[static_cast<std::size_t>(i)].value("label", std::string()));
        if (picked.contains(count) || (picked.empty() && cursor == count)) add(other);
        if (value.empty()) value = "(none)"; // nothing ticked: a valid answer (Enter validates, Space ticks)
    } else {
        add(cursor < count ? options[static_cast<std::size_t>(cursor)].value("label", std::string()) : other);
    }
    return value;
}

_cold static cluster::Json notes_json_(const cluster::Ask& a)
{
    cluster::Json out = cluster::Json::array();
    for (const auto &[question, options]: a.notes)
        for (const auto &[option, text]: options)
            out.push_back({{"question", question}, {"option", option}, {"text", text}});
    return out;
}

_cold static void notes_read_(cluster::Ask& a, const cluster::Json& notes)
{
    // the notes as json() / keep() give them: [{question, option, text}], the ones out of the questions left out
    if (!notes.is_array()) return;
    for (const cluster::Json& n: notes) {
        if (!n.is_object() || !n.value("text", cluster::Json()).is_string()) continue;
        const std::size_t question = n.value("question", a.questions.size());
        const int option = n.value("option", -1);
        if (question >= a.questions.size() || option < 0 || option >= static_cast<int>(a.questions[question].value("options", cluster::Json::array()).size())) continue;
        a.notes[question][option] = n["text"].get<std::string>();
    }
}

_cold static std::string fill_(cluster::Ask& a, const cluster::Json& fill, const bool apply)
{
    // what the chat fills: {"answers": [{"question": 1, "pick": [labels], "other": text}], "show": N | "review"}, questions from 1, the labels
    // matched whatever their case (one not found: written on Other); in words, and done when apply (never sent: the user sends it)
    std::string said;
    const std::function<void(const std::string&)> add = [&said](const std::string& part) {said += (said.empty() ? "" : " · ") + part;};
    const std::function<std::string(std::string)> lower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
        return cluster::trim(s);
    };
    cluster::Json answers = fill.is_object() ? fill.value("answers", cluster::Json::array()) : cluster::Json::array();
    if (!answers.is_array()) answers = cluster::Json::array();
    for (const cluster::Json& one: answers) {
        if (!one.is_object() || !one.contains("question") || !one["question"].is_number_integer()) continue;
        const int number = one["question"].get<int>();
        if (number < 1 || static_cast<std::size_t>(number) > a.questions.size()) continue;
        const std::size_t index = static_cast<std::size_t>(number - 1);
        const cluster::Json& q = a.questions[index];
        const cluster::Json options = q.value("options", cluster::Json::array());
        const int count = static_cast<int>(options.size());
        const bool multi = q.value("multiSelect", false);
        cluster::Ask::Given given;
        std::string other = one.contains("other") && one["other"].is_string() ? cluster::trim(one["other"].get<std::string>()) : std::string();
        std::vector<std::string> picks;
        if (one.contains("pick") && one["pick"].is_string()) picks.push_back(one["pick"].get<std::string>());
        else if (one.contains("pick") && one["pick"].is_array())
            for (const cluster::Json& p: one["pick"])
                if (p.is_string()) picks.push_back(p.get<std::string>());
        for (const std::string& pick: picks) {
            int found = -1;
            for (int i = 0; i < count && found < 0; ++i)
                if (lower(options[static_cast<std::size_t>(i)].value("label", std::string())) == lower(pick)) found = i;
            if (found < 0) other += (other.empty() ? "" : ", ") + cluster::trim(pick); // not one of its options: its own answer
            else if (multi) given.picked.insert(found);
            else if (given.picked.empty()) given.picked.insert(found);
        }
        if (multi) {
            if (!other.empty()) given.picked.insert(count);
            given.cursor = given.picked.empty() ? 0 : *given.picked.begin();
        } else {
            given.cursor = !given.picked.empty() && other.empty() ? *given.picked.begin() : count;
            given.picked.clear();
        }
        given.other = other;
        const std::string value = answer_of_(q, given.cursor, given.picked, given.other);
        if (value.empty()) continue;
        add("Q" + std::to_string(number) + " " + cluster::one_line(value, 60));
        if (!apply) continue;
        a.answers[q.value("question", std::string())] = value;
        a.given[index] = given;
        if (!other.empty()) a.typed[index] = other;
    }
    std::string show;
    if (fill.is_object() && fill.contains("show")) {
        const cluster::Json& to = fill["show"];
        if (to.is_string() && lower(to.get<std::string>()) == "review" && a.questions.size() > 1) show = "review";
        else if (to.is_string() && lower(to.get<std::string>()) == "menu" && !cluster::ask_categories(a.questions).empty()) show = "menu";
        else if (to.is_number_integer() && to.get<int>() >= 1 && static_cast<std::size_t>(to.get<int>()) <= a.questions.size()) show = std::to_string(to.get<int>());
    }
    if (!show.empty()) add(show == "review" ? "shown: the review" : show == "menu" ? "shown: the menu" : "shown: Q" + show);
    if (!apply || said.empty()) return said;
    a.fix = false;
    const std::vector<cluster::AskCategory> categories = cluster::ask_categories(a.questions);
    if (show == "menu") {
        menu_(a, static_cast<int>(categories.size()));
        return said;
    }
    if (show == "review") {
        a.review = true;
        a.whole = !categories.empty(); // categories: the review of every answer
        a.menu = false;
        a.confirm = false;
        a.index = a.questions.size() - 1;
    } else if (!show.empty()) {
        a.review = false;
        a.whole = false;
        a.menu = false;
        a.confirm = false;
        a.index = static_cast<std::size_t>(std::stoi(show) - 1);
    }
    if (a.menu) return said; // the menu stays: the answers filled show in its marks
    if (!a.review) restore_(a); // the question shown as filled
    return said;
}

_cold static void keep_typed_(cluster::Ask& a)
{
    if (a.other.empty()) a.typed.erase(a.index);
    else a.typed[a.index] = a.other;
}

_cold static void record_(cluster::Ask& a)
{
    // a multi choice: the answer is the ticked options (and the Other text), recorded at each tick; none ticked: no answer
    const cluster::Json& q = question_at_(a.questions, a.index);
    const cluster::Json options = q.value("options", cluster::Json::array());
    const int count = static_cast<int>(options.size());
    std::string value;
    for (const int i: a.picked) {
        const std::string part = cluster::trim(i < count ? options[static_cast<std::size_t>(i)].value("label", std::string()) : i == count ? a.other : std::string());
        if (!part.empty()) value += (value.empty() ? "" : ", ") + part;
    }
    const std::string question = q.value("question", std::string());
    if (value.empty()) {
        a.answers.erase(question);
        if (a.other.empty()) a.given.erase(a.index);
        else a.given[a.index] = {a.cursor, a.picked, a.other}; // nothing ticked: its Other text still found when coming back
        return;
    }
    a.answers[question] = value;
    a.given[a.index] = {a.cursor, a.picked, a.other};
}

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
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_ask) {
        const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(this->_ask->session);
        const bool pending = snap && std::any_of(snap->permissions.begin(), snap->permissions.end(),
            [this](const cluster::Permission& p) {return p.requestId == this->_ask->requestId;});
        if (!pending) {
            this->_ask.reset();
            ++this->_version;
        }
        return false;
    }
    for (const cluster::Snapshot& snap: this->_manager.list(true))
        for (const cluster::Permission& p: snap.permissions) {
            if (p.tool != "AskUserQuestion" || this->_offered.contains(p.requestId) || !p.input.contains("questions") || !p.input["questions"].is_array()
                || p.input["questions"].empty()) continue;
            this->_offered.insert(p.requestId);
            cluster::Ask ask;
            ask.session = snap.spec.id;
            ask.name = snap.spec.global ? "global" : snap.spec.name;
            ask.requestId = p.requestId;
            ask.questions = cluster::Json::array();
            for (const cluster::Json& question: p.input["questions"])
                ask.questions.push_back(question_shaped_(question));
            if (this->_manager.config().pathPreviews)
                for (cluster::Json& question: ask.questions) // an image it names: shown in the preview pane
                    cluster::path_previews(question, snap.spec.cwd);
            if (const auto kept = this->_kept.find(p.requestId); kept != this->_kept.end()) { // a popup of the last run: as it was
                const cluster::Json& k = kept->second;
                const std::size_t last = ask.questions.size() - 1;
                try {
                    ask.index = std::min(k.value("index", std::size_t{0}), last);
                    ask.answers = k.value("answers", cluster::Json::object());
                    ask.review = k.value("review", false) && ask.questions.size() > 1;
                    ask.fillAllowed = k.value("fill_allowed", false);
                    ask.chatModel = k.value("chat_model", std::string());
                    for (const std::size_t i: k.value("adapted", std::set<std::size_t>()))
                        if (i <= last) ask.adapted.insert(i);
                    notes_read_(ask, k.value("notes", cluster::Json::array()));
                    for (const cluster::Json& m: k.value("chat", cluster::Json::array()))
                        if (m.is_object()) ask.chat.emplace_back(m.value("role", std::string()), m.value("text", std::string()));
                    for (const cluster::Json& g: k.value("given", cluster::Json::array()))
                        if (g.is_object() && g.value("index", last + 1) <= last)
                            ask.given[g.value("index", std::size_t{0})] = {g.value("cursor", 0), g.value("picked", std::set<int>()), g.value("other", std::string())};
                    for (const cluster::Json& t: k.value("typed", cluster::Json::array()))
                        if (t.is_object() && t.value("index", last + 1) <= last) ask.typed[t.value("index", std::size_t{0})] = t.value("text", std::string());
                } catch (const cluster::Json::exception&) {} // another shape (by hand): what was read kept
                restore_(ask);
                if (k.value("index", last + 1) <= last && !ask.given.contains(ask.index)) { // on its question: the cursor, the ticks as they were
                    ask.cursor = k.value("cursor", ask.cursor);
                    ask.picked = k.value("picked", ask.picked);
                    if (!k.value("other", std::string()).empty()) ask.other = k.value("other", std::string());
                }
                if (const std::vector<cluster::AskCategory> categories = cluster::ask_categories(ask.questions); !categories.empty()) { // its menu, its reviews
                    if (k.value("menu", false) || k.value("confirm", false)) menu_(ask, std::clamp(k.value("cursor", 0), 0, static_cast<int>(categories.size()) + 1));
                    ask.confirm = k.value("confirm", false);
                    if (ask.confirm) ask.cursor = std::clamp(k.value("cursor", 0), 0, 1);
                    ask.whole = ask.review && k.value("whole", false);
                }
                this->_kept.erase(kept);
            } else if (const std::vector<cluster::AskCategory> categories = cluster::ask_categories(ask.questions); !categories.empty()) {
                menu_(ask, static_cast<int>(categories.size())); // its questions sorted in categories: their menu first, the cursor on Next
            }
            this->_ask = ask;
            ++this->_version;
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
        ask.questions = j["questions"];
        ask.index = std::min(j.value("index", std::size_t{0}), ask.questions.size() - 1);
        ask.cursor = j.value("cursor", 0);
        ask.picked = j.value("picked", std::set<int>());
        ask.other = j.value("other", std::string());
        ask.answers = j.value("answers", cluster::Json::object());
        ask.chatting = j.value("chatting", false);
        ask.chatTokens = j.value("chat_tokens", std::int64_t{0});
        ask.fillSaid = j.value("fill_pending", std::string());
        ask.fillAllowed = j.value("fill_allowed", false);
        ask.telling = j.value("telling", false);
        ask.global = j.value("global", false);
        ask.work = j.value("work", cluster::Json());
        ask.adapted = j.value("adapted", std::set<std::size_t>());
        notes_read_(ask, j.value("notes", cluster::Json::array()));
        ask.chatSince = ask.chatting ? cluster::now_ms() - j.value("chat_seconds", std::int64_t{0}) * 1000 : 0;
        ask.review = j.value("review", false);
        ask.menu = j.value("menu", false);
        ask.whole = j.value("whole", false);
        ask.confirm = j.value("confirm", false);
        for (const cluster::Json& m: j.value("chat", cluster::Json::array()))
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
    for (const cluster::Json& tool: turn.value("tools", cluster::Json::array()))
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

_cold void cluster::Asking::move(const int delta)
{
    if (this->_manager.replica()) {
        this->local_([delta](cluster::Ask& a) {
            if (a.menu) { // the menu: its rows (the categories, Next, Submit), the confirmation: Submit / Cancel
                a.cursor = std::clamp(a.cursor + delta, 0, a.confirm ? 1 : static_cast<int>(cluster::ask_categories(a.questions).size()) + 1);
                return;
            }
            a.touched = true;
            const cluster::Json& q = question_at_(a.questions, a.index);
            const int count = static_cast<int>(q.value("options", cluster::Json::array()).size());
            a.cursor = std::clamp(a.cursor + delta, 0, count + (q.value("multiSelect", false) ? 1 : 0)); // a multi choice: its Next row too
        });
        this->post_({{"action", "move"}, {"delta", delta}});
        return;
    }

    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask) return;
    if (this->_ask->menu) { // the menu: its rows (the categories, Next, Submit), the confirmation: Submit / Cancel
        this->_ask->cursor = std::clamp(this->_ask->cursor + delta, 0, this->_ask->confirm ? 1 : static_cast<int>(cluster::ask_categories(this->_ask->questions).size()) + 1);
        ++this->_version;
        return;
    }
    const cluster::Json& q = question_at_(this->_ask->questions, this->_ask->index);
    const int count = static_cast<int>(q.value("options", cluster::Json::array()).size());
    this->_ask->cursor = std::clamp(this->_ask->cursor + delta, 0, count + (q.value("multiSelect", false) ? 1 : 0)); // a multi choice: after Other, its Next row
    this->_ask->touched = true; // only the cursor: no answer recorded
    ++this->_version;
}

_cold void cluster::Asking::choose(const int option)
{
    if (this->_manager.replica()) {
        this->local_([option](cluster::Ask& a) {
            if (a.menu) { // the menu: a row pointed at (Enter goes into it)
                if (option >= 0 && option <= (a.confirm ? 1 : static_cast<int>(cluster::ask_categories(a.questions).size()) + 1)) a.cursor = option;
                return;
            }
            const cluster::Json& q = question_at_(a.questions, a.index);
            const int count = static_cast<int>(q.value("options", cluster::Json::array()).size());
            if (option < 0 || option > count + (q.value("multiSelect", false) ? 1 : 0)) return;
            a.cursor = option;
            if (q.value("multiSelect", false) && option < count && !a.picked.erase(option)) a.picked.insert(option);
        });
        this->post_({{"action", "choose"}, {"option", option}});
        return;
    }

    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask) return;
    if (this->_ask->menu) { // the menu: a row pointed at (Enter goes into it)
        if (option >= 0 && option <= (this->_ask->confirm ? 1 : static_cast<int>(cluster::ask_categories(this->_ask->questions).size()) + 1)) this->_ask->cursor = option;
        ++this->_version;
        return;
    }
    const cluster::Json& q = question_at_(this->_ask->questions, this->_ask->index);
    const int count = static_cast<int>(q.value("options", cluster::Json::array()).size());
    if (option < 0 || option > count + (q.value("multiSelect", false) ? 1 : 0)) return; // a multi choice: its Next row (never ticked)
    this->_ask->cursor = option;
    this->_ask->touched = true;
    if (q.value("multiSelect", false)) {
        if (option < count && !this->_ask->picked.erase(option)) this->_ask->picked.insert(option);
        record_(*this->_ask); // a multi choice: the answer follows the ticks
    }
    ++this->_version;
}

_cold void cluster::Asking::toggle(void)
{
    if (this->_manager.replica()) {
        this->local_([](cluster::Ask& a) {
            if (a.menu || a.cursor > static_cast<int>(question_at_(a.questions, a.index).value("options", cluster::Json::array()).size())) return; // the menu, the Next row
            if (!a.picked.erase(a.cursor)) a.picked.insert(a.cursor);
        });
        this->post_({{"action", "toggle"}});
        return;
    }

    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask || this->_ask->menu || !question_at_(this->_ask->questions, this->_ask->index).value("multiSelect", false)) return;
    if (this->_ask->cursor > static_cast<int>(question_at_(this->_ask->questions, this->_ask->index).value("options", cluster::Json::array()).size())) return; // Next: no tick
    if (!this->_ask->picked.erase(this->_ask->cursor)) this->_ask->picked.insert(this->_ask->cursor);
    this->_ask->touched = true;
    record_(*this->_ask);
    ++this->_version;
}

_cold void cluster::Asking::type(const std::string& raw)
{
    const std::string text = cluster::head_utf8(cluster::clean_utf8(raw), OTHER_MAX); // a binary paste: never broken UTF-8 in the JSON, nor megabytes
    if (this->_manager.replica()) {
        this->flush_();
        cluster::Json request = {{"action", "type"}, {"text", text}};
        request["cmd"] = "ask";
        try {
            (void)this->_manager.call(request);
        } catch (const utils::exception::IException&) {}
        return;
    }

    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask || this->_ask->menu) return; // the menu: no question to type on
    this->_ask->other += text;
    keep_typed_(*this->_ask);
    this->_ask->touched = true;
    if (question_at_(this->_ask->questions, this->_ask->index).value("multiSelect", false)) {
        this->_ask->picked.insert(static_cast<int>(question_at_(this->_ask->questions, this->_ask->index).value("options", cluster::Json::array()).size()));
        record_(*this->_ask);
    }
    ++this->_version;
}

_cold void cluster::Asking::erase(void)
{
    if (this->_manager.replica()) {
        this->flush_();
        cluster::Json request = {{"action", "erase"}};
        request["cmd"] = "ask";
        try {
            (void)this->_manager.call(request);
        } catch (const utils::exception::IException&) {}
        return;
    }

    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask || this->_ask->menu) return;
    std::string& other = this->_ask->other;
    while (!other.empty() && (static_cast<unsigned char>(other.back()) & 0xC0) == 0x80) other.pop_back();
    if (!other.empty()) other.pop_back();
    keep_typed_(*this->_ask);
    if (question_at_(this->_ask->questions, this->_ask->index).value("multiSelect", false)) {
        if (other.empty()) this->_ask->picked.erase(static_cast<int>(question_at_(this->_ask->questions, this->_ask->index).value("options", cluster::Json::array()).size())); // empty: Other untick
        record_(*this->_ask);
    }
    ++this->_version;
}

_cold void cluster::Asking::setOther(const std::string& raw)
{
    const std::string text = cluster::head_utf8(cluster::clean_utf8(raw), OTHER_MAX); // a binary paste: never broken UTF-8 in the JSON, nor megabytes
    if (this->_manager.replica()) {
        this->local_([&text](cluster::Ask& a) {
            if (a.menu) return;
            const cluster::Json& q = question_at_(a.questions, a.index);
            const int count = static_cast<int>(q.value("options", cluster::Json::array()).size());
            a.other = text;
            a.cursor = count;
            if (q.value("multiSelect", false) && text.empty()) a.picked.erase(count); // its text emptied: Other no longer ticked
            else if (q.value("multiSelect", false)) a.picked.insert(count);
        });
        this->post_({{"action", "other"}, {"text", text}});
        return;
    }

    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask || this->_ask->menu) return;
    const cluster::Json& q = question_at_(this->_ask->questions, this->_ask->index);
    const int count = static_cast<int>(q.value("options", cluster::Json::array()).size());
    this->_ask->other = text;
    keep_typed_(*this->_ask);
    this->_ask->cursor = count;
    this->_ask->touched = true;
    if (q.value("multiSelect", false)) {
        if (text.empty()) this->_ask->picked.erase(count); // its text emptied: Other no longer ticked
        else this->_ask->picked.insert(count);
        record_(*this->_ask);
    }
    ++this->_version;
}

_cold std::string cluster::Asking::next(void)
{
    if (this->_manager.replica()) {
        this->flush_();
        try {
            const cluster::Json r = this->_manager.call({{"cmd", "ask"}, {"action", "next"}});
            return r.is_object() ? r.value("why", std::string()) : std::string();
        } catch (const utils::exception::IException& e) {
            return e.info();
        }
    }

    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->next_();
}

_cold void cluster::Asking::adopt(const std::string& from, const std::string& to)
{
    // the same questions asked again by a new call of the same agent (the earlier one dead): the popup open goes on under the new call, what was
    // chosen, typed and chatted kept; not open yet: the new one waits in its place
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_ask || this->_ask->requestId != from) return; // not open: the new one opened in its turn, like any question
        this->_offered.insert(to);
        this->_ask->requestId = to;
        ++this->_version;
    }
    std::lock_guard<std::mutex> lock(this->_localMutex);
    if (this->_local && this->_local->requestId == from) this->_local->requestId = to;
}

_cold std::string cluster::Asking::send_(void)
{
    // Submit: like Claude Code, what is answered is sent, even with questions left (the review, the confirmation flagged them)
    if (!this->_ask) return "no question";
    const cluster::Ask done = *this->_ask;
    this->_ask.reset();
    ++this->_version;
    try {
        this->_manager.answerQuestions(done.session, done.requestId, cluster::answers_noted(done, done.answers));
    } catch (const utils::exception::IException& e) {
        return e.info();
    }
    return "";
}

_cold std::string cluster::Asking::next_(void)
{
    // the answer of the question shown (labels of the options, several joined by ", "; other: the text typed)
    if (!this->_ask) return "no question";
    cluster::Ask& a = *this->_ask;
    const std::vector<cluster::AskCategory> categories = cluster::ask_categories(a.questions);
    const int rows = static_cast<int>(categories.size()); // the menu: the categories, then Next (rows), then Submit (rows + 1)
    if (a.confirm) { // the confirmation of Submit: sent, or back to the menu on Submit
        if (a.cursor == 0) return this->send_();
        menu_(a, rows + 1);
        ++this->_version;
        return "";
    }
    if (a.menu) { // the row of the cursor: into its category, Next (the next one not finished, or the review of all), Submit (its confirmation)
        if (a.cursor >= 0 && a.cursor < rows) enter_(a, categories[static_cast<std::size_t>(a.cursor)]);
        else if (a.cursor == rows) (void)next_category_(a, categories);
        else {
            a.confirm = true;
            a.cursor = 0;
        }
        ++this->_version;
        return "";
    }
    if (a.review && !categories.empty() && !a.whole) { // the review of a category: Done, back to the menu on Next
        menu_(a, rows);
        ++this->_version;
        return "";
    }
    if (a.review) return this->send_();
    const cluster::Json& q = question_at_(a.questions, a.index);
    const std::string value = answer_of_(q, a.cursor, a.picked, a.other);
    if (value.empty()) return "type the answer (other), or choose an option";
    a.answers[q.value("question", std::string())] = value;
    a.given[a.index] = {a.cursor, a.picked, a.other}; // kept: back shows it, Enter goes on with it
    a.adapted.erase(a.index); // validated by the user: no longer only adapted
    ++this->_version;
    if (!categories.empty()) { // a category: its next question, at its end its review (Done: the menu), a category of one question: the menu
        const cluster::AskCategory& category = categories[cluster::ask_category(categories, a.index)];
        if (a.fix || a.index + 1 >= category.to) {
            a.fix = false;
            a.index = category.to - 1;
            if (category.to - category.from > 1) a.review = true;
            else menu_(a, rows);
            return "";
        }
        ++a.index;
        restore_(a);
        return "";
    }
    if (a.fix) { // taken from the review to this one: back to the review (it flags the next one left, if any)
        a.fix = false;
        a.index = a.questions.size() - 1;
        a.review = true;
        return "";
    }
    if (++a.index < a.questions.size()) { // its kept selection (back, or an arrow, then here again): as it was
        restore_(a);
        return "";
    }
    a.index = a.questions.size() - 1;
    if (a.questions.size() > 1 && !a.review) { // like Claude Code: every answer reviewed before it is sent
        a.review = true;
        return "";
    }
    return this->send_();
}

_cold bool cluster::Asking::forward(void)
{
    // → / Tab: the next question, answered or not; no answer is recorded or changed by it (the review flags the questions not
    // answered); on the only question: sent, once it is answered (a multi choice: as ticked, none is an answer too)
    if (this->_manager.replica()) {
        this->flush_();
        try {
            return this->_manager.call({{"cmd", "ask"}, {"action", "forward"}}).value("moved", false);
        } catch (const utils::exception::IException&) {
            return false;
        }
    }

    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask || this->_ask->review || this->_ask->menu) return false;
    cluster::Ask& a = *this->_ask;
    if (const std::vector<cluster::AskCategory> categories = cluster::ask_categories(a.questions); !categories.empty()) {
        // a category: its next question, at its end its review; a category of one question: the menu, once answered (a multi choice: as ticked)
        const cluster::AskCategory& category = categories[cluster::ask_category(categories, a.index)];
        if (a.index + 1 < category.to) {
            ++a.index;
            restore_(a);
        } else if (category.to - category.from > 1) {
            a.review = true;
        } else if (question_at_(a.questions, a.index).value("multiSelect", false)) {
            return this->next_().empty();
        } else if (a.answers.contains(question_at_(a.questions, a.index).value("question", std::string()))) {
            menu_(a, static_cast<int>(categories.size()));
        } else {
            return false; // nothing validated: Enter on an option
        }
        ++this->_version;
        return true;
    }
    if (a.index + 1 < a.questions.size()) {
        ++a.index;
        restore_(a);
        ++this->_version;
        return true;
    }
    if (a.questions.size() > 1) {
        a.review = true;
        ++this->_version;
        return true;
    }
    const cluster::Json& q = question_at_(a.questions, a.index);
    if (q.value("multiSelect", false)) return this->next_().empty();
    if (!a.answers.contains(q.value("question", std::string()))) return false; // nothing validated: Enter on an option
    a.review = true;
    return this->next_().empty(); // sends what is recorded
}

_cold void cluster::Asking::back(void)
{
    if (this->_manager.replica()) {
        this->flush_();
        cluster::Json request = {{"action", "back"}};
        request["cmd"] = "ask";
        try {
            (void)this->_manager.call(request);
        } catch (const utils::exception::IException&) {}
        return;
    }

    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_ask) {
        cluster::Ask& a = *this->_ask;
        if (const std::vector<cluster::AskCategory> categories = cluster::ask_categories(a.questions); !categories.empty()) {
            // categories: the confirmation and the review of all back to the menu, the review of a category to its last question, its first question to the menu
            const std::size_t category = cluster::ask_category(categories, a.index);
            if (a.confirm) {
                a.confirm = false;
                a.cursor = static_cast<int>(categories.size()) + 1;
            } else if (a.menu) {
                return;
            } else if (a.review && a.whole) {
                menu_(a, static_cast<int>(categories.size()));
            } else if (a.review) {
                a.review = false;
                restore_(a);
            } else if (a.index <= categories[category].from) {
                menu_(a, static_cast<int>(category));
            } else {
                --a.index;
                restore_(a);
            }
            ++this->_version;
            return;
        }
    }
    if (this->_ask && this->_ask->review) { // the review left: the last question, as answered
        this->_ask->review = false;
        restore_(*this->_ask);
        ++this->_version;
        return;
    }
    if (!this->_ask || this->_ask->index == 0) return;
    --this->_ask->index; // its answer back as it was given, what was only browsed on this one dropped
    restore_(*this->_ask);
    ++this->_version;
}

_cold void cluster::Asking::decline(void)
{
    if (this->_manager.replica()) {
        this->flush_();
        cluster::Json request = {{"action", "decline"}};
        request["cmd"] = "ask";
        try {
            (void)this->_manager.call(request);
        } catch (const utils::exception::IException&) {}
        return;
    }

    std::optional<cluster::Ask> done;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        done = this->_ask;
        this->_ask.reset();
        ++this->_version;
    }
    if (!done) return;
    try {
        this->_manager.answer(done->session, done->requestId, "deny");
    } catch (const utils::exception::IException&) {}
}

_cold void cluster::Asking::enter(const int category)
{
    if (this->_manager.replica()) {
        this->flush_();
        try {
            (void)this->_manager.call({{"cmd", "ask"}, {"action", "category"}, {"option", category}});
        } catch (const utils::exception::IException&) {}
        return;
    }

    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask) return;
    const std::vector<cluster::AskCategory> categories = cluster::ask_categories(this->_ask->questions);
    if (categories.empty()) return;
    if (category >= 0 && category < static_cast<int>(categories.size())) enter_(*this->_ask, categories[static_cast<std::size_t>(category)]);
    else (void)next_category_(*this->_ask, categories);
    ++this->_version;
}

_cold void cluster::Asking::toMenu(void)
{
    if (this->_manager.replica()) {
        this->flush_();
        try {
            (void)this->_manager.call({{"cmd", "ask"}, {"action", "menu"}});
        } catch (const utils::exception::IException&) {}
        return;
    }

    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask) return;
    const std::vector<cluster::AskCategory> categories = cluster::ask_categories(this->_ask->questions);
    if (categories.empty()) return;
    cluster::Ask& a = *this->_ask;
    // the cursor where the user comes from: the category shown, Next after the review of all, Submit after its confirmation
    menu_(a, a.confirm ? static_cast<int>(categories.size()) + 1 : a.menu || a.whole ? static_cast<int>(categories.size())
        : static_cast<int>(cluster::ask_category(categories, a.index)));
    ++this->_version;
}

_cold std::string cluster::Asking::submit(const bool now)
{
    if (this->_manager.replica()) {
        this->flush_();
        try {
            (void)this->_manager.call({{"cmd", "ask"}, {"action", "submit"}, {"now", now}});
        } catch (const utils::exception::IException& e) {
            return e.info();
        }
        return "";
    }

    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask) return "no question";
    if (now) return this->send_();
    if (cluster::ask_categories(this->_ask->questions).empty()) return "no categories: Submit is on the review";
    menu_(*this->_ask, 0);
    this->_ask->confirm = true; // the menu with its confirmation: what is left told, Submit / Cancel
    ++this->_version;
    return "";
}

_cold std::string cluster::Asking::toGlobal(void)
{
    if (this->_manager.replica()) {
        this->flush_();
        try {
            const cluster::Json r = this->_manager.call({{"cmd", "ask"}, {"action", "global"}});
            return r.is_object() ? r.value("done", std::string()) : std::string();
        } catch (const utils::exception::IException& e) {
            return e.info();
        }
    }

    // every question of the set given to the global session (it answers with session_allow); the popup stays open, its turn shown live (its step,
    // time, tokens, tools), closed once it answered; answered here meanwhile: done all the same
    std::optional<cluster::Ask> ask;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_ask) return "no question";
        if (this->_ask->session == GLOBAL_ID) { // its own questions: its call gets "your choice", it picks and says which
            for (const cluster::Json& q: this->_ask->questions)
                if (q.is_object() && q.contains("question") && q["question"].is_string() && !this->_ask->answers.contains(q["question"].get<std::string>()))
                    this->_ask->answers[q["question"].get<std::string>()] = "Your choice: take the option you think best, say which and why in one line, then go on.";
            const std::string why = this->send_();
            return why.empty() ? std::string("the global session chooses itself") : why;
        }
        if (this->_ask->global) return "the global session already answers them";
        this->_ask->global = true;
        this->_ask->globalSince = cluster::now_ms();
        this->_ask->chat.emplace_back("xcluster", "given to the global session: its turn shown here live, closed once it answered");
        ask = this->_ask;
        ++this->_version;
    }
    try {
        this->_manager.askGlobal(ask->session, ask->requestId, ask->questions);
    } catch (const utils::exception::IException& e) {
        std::lock_guard<std::mutex> lock(this->_mutex); // not given: the popup as it was
        if (this->_ask && this->_ask->requestId == ask->requestId) {
            this->_ask->global = false;
            this->_ask->chat.emplace_back("xcluster", std::string("not given to the global session: ") + e.info());
            ++this->_version;
        }
        return std::string("not given to the global session: ") + e.info();
    }
    return "the global session answers it";
}

_cold bool cluster::Asking::givenToGlobal(const std::string& requestId) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->_ask && this->_ask->requestId == requestId && this->_ask->global;
}

_cold std::string cluster::Asking::filledBy(const std::string& requestId, const cluster::Json& answers, const cluster::Json& notes)
{
    // the global session answers questions the user gave it: filled in the popup, the review shown, never sent (the user checks, changes any,
    // submits); answers {question: "label" | "a, b" | its own text}, notes {question: {label: note}}
    if (this->_manager.replica() || !answers.is_object()) return "";
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask || this->_ask->requestId != requestId || !this->_ask->global) return "";
    cluster::Ask& a = *this->_ask;
    cluster::Json fill = {{"answers", cluster::Json::array()}, {"show", a.questions.size() > 1 ? cluster::Json("review") : cluster::Json(1)}};
    for (std::size_t i = 0; i < a.questions.size(); ++i) {
        const cluster::Json& q = a.questions[i];
        const std::string text = q.value("question", std::string());
        if (!answers.contains(text) || !answers[text].is_string()) continue;
        const std::string value = answers[text].get<std::string>();
        cluster::Json picks = cluster::Json::array();
        bool whole = false; // a label with a comma of its own
        for (const cluster::Json& o: q.value("options", cluster::Json::array()))
            whole = whole || cluster::lower(cluster::trim(o.value("label", std::string()))) == cluster::lower(cluster::trim(value));
        if (q.value("multiSelect", false) && !whole) {
            for (const std::string& part: cluster::split(value, ','))
                if (!cluster::trim(part).empty()) picks.push_back(cluster::trim(part));
        } else {
            picks.push_back(value);
        }
        fill["answers"].push_back({{"question", static_cast<int>(i) + 1}, {"pick", picks}});
    }
    const std::string said = fill_(a, fill, true);
    std::size_t noted = 0;
    if (notes.is_object())
        for (std::size_t i = 0; i < a.questions.size(); ++i) {
            const std::string text = a.questions[i].value("question", std::string());
            if (!notes.contains(text) || !notes[text].is_object()) continue;
            const cluster::Json options = a.questions[i].value("options", cluster::Json::array());
            for (const auto &[label, note]: notes[text].items()) {
                if (!note.is_string() || cluster::trim(note.get<std::string>()).empty()) continue;
                for (std::size_t k = 0; k < options.size(); ++k)
                    if (cluster::lower(options[k].value("label", std::string())) == cluster::lower(cluster::trim(label))) {
                        a.notes[i][static_cast<int>(k)] = cluster::trim(note.get<std::string>());
                        ++noted;
                    }
            }
        }
    a.global = false;
    a.chat.emplace_back("xcluster", "filled by the global session (" + (said.empty() ? std::string("nothing it could match") : said) + (noted ? ", " + std::to_string(noted)
        + " note(s)" : std::string()) + "): nothing sent - check every answer, change any (back), then Submit yourself");
    ++this->_version;
    return said.empty() ? std::string("nothing matched its questions") : said;
}

_cold std::string cluster::Asking::sessionAbout(std::string& id)
{
    id.clear();
    if (this->_manager.replica()) {
        this->flush_();
        try {
            const cluster::Json r = this->_manager.call({{"cmd", "ask"}, {"action", "session"}});
            if (!r.is_object()) return "no session opened";
            id = r.value("session", std::string());
            return r.value("done", std::string());
        } catch (const utils::exception::IException& e) {
            return e.info();
        }
    }

    // a whole session about the questions, the question left waiting (its popup back on its session, a chip in the bar)
    std::optional<cluster::Ask> ask;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_ask) return "no question";
        ask = this->_ask;
    }
    if (ask->requestId.starts_with("showcase-")) // nothing spent for the showcase
        return "the showcase: with a real question, this opens a whole session about it (the model of its session, tables, code, pictures)";
    try {
        id = this->_manager.sessionAbout(*ask);
    } catch (const utils::exception::IException& e) {
        return std::string("no session opened: ") + e.info();
    }
    const std::optional<cluster::Snapshot> made = this->_manager.snapshot(id);
    return "opened " + (made ? made->spec.name : id) + ": the question waits for your answer (" + this->_manager.config().keys.at("question") + ")";
}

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
        if (this->_ask->chatting) return "its answer is still coming";
        this->_ask->chat.emplace_back("user", message);
        this->_ask->chatting = true;
        this->_ask->chatSince = cluster::now_ms();
        this->_ask->chatTokens = 0;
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
        a.chat.clear(); // its answer coming, if any: dropped when it comes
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
        if (at >= a.questions.size() || option < 0 || option >= static_cast<int>(a.questions[at].value("options", cluster::Json::array()).size())) return;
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
    if (!this->_ask) return;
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
        for (const cluster::Json& o: q.value("options", cluster::Json::array()))
            out.push_back(o.value("label", std::string()));
        return out;
    };
    cluster::Json now = cluster::Json::array();
    for (const cluster::Json& q: questions)
        now.push_back(question_shaped_(q));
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
                for (std::size_t n = 0; k < static_cast<int>(old.value("options", cluster::Json::array()).size()) && n < q.value("options", cluster::Json::array()).size(); ++n)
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
        const std::string value = oldValue == "(none)" && q.value("multiSelect", false) ? oldValue : answer_of_(q, g.cursor, g.picked, g.other);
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
    restore_(a);
    if (a.menu) a.cursor = std::clamp(row, 0, static_cast<int>(categories.size()) + 1);
    a.telling = false;
    a.fillPending = nullptr;
    a.fillSaid.clear();
    a.chat.emplace_back("session", reply.empty() ? std::string("(the questions rewritten)") : reply);
    ++this->_version;
}

_cold void cluster::Asking::turnOver(const std::string& session)
{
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
    if (!this->_ask) return nullptr;
    const cluster::Ask& a = *this->_ask;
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
        {"adapted", a.adapted}, {"notes", notes_json_(a)}, {"menu", a.menu}, {"whole", a.whole}, {"confirm", a.confirm}};
}

_cold void cluster::Asking::restore(const cluster::Json& state)
{
    if (!state.is_object() || state.value("request_id", std::string()).empty()) return;
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_kept[state.value("request_id", std::string())] = state;
}

_cold std::string cluster::ask_state(const cluster::Ask& ask)
{
    // what the chat is told of the popup: where the user is, then each question - its answer (⚠ carried over a rewrite), on the one shown what is
    // ticked, typed or under the cursor and not given yet, on the others a text typed on Other; the notes on its options
    const std::size_t total = ask.questions.size();
    std::size_t done = 0;
    for (const cluster::Json& q: ask.questions)
        if (ask.answers.contains(q.value("question", std::string()))) ++done;
    const std::vector<cluster::AskCategory> categories = cluster::ask_categories(ask.questions);
    const std::size_t category = cluster::ask_category(categories, ask.index);
    const int rows = static_cast<int>(categories.size());
    std::string out;
    if (categories.empty()) {
        out = ask.review ? std::string("The user is on the review of every answer (all answered: Submit sends them)")
            : "The user is on question " + std::to_string(ask.index + 1) + " of " + std::to_string(total);
    } else if (ask.confirm) {
        out = "The user is on the menu of the categories, confirming Submit (every answer given sent at once, the questions left told to the agent)";
    } else if (ask.menu) {
        out = "The user is on the menu of the categories (they answer them in the order they like), the cursor on "
            + (ask.cursor >= 0 && ask.cursor < rows ? "the category \"" + categories[static_cast<std::size_t>(ask.cursor)].name + "\"" : ask.cursor == rows ? std::string("Next") : std::string("Submit"));
    } else if (ask.review && ask.whole) {
        out = "The user is on the review of every answer, by category (Submit sends them)";
    } else if (ask.review) {
        out = "The user is on the review of the category \"" + categories[category].name + "\" (Done: back to the menu)";
    } else {
        out = "The user is in the category \"" + categories[category].name + "\", on its question " + std::to_string(ask.index - categories[category].from + 1)
            + " of " + std::to_string(categories[category].to - categories[category].from) + " (Q" + std::to_string(ask.index + 1) + ")";
    }
    out += "; " + std::to_string(done) + " of " + std::to_string(total) + " answered so far, nothing sent to the agent yet.\n";
    for (std::size_t i = 0; i < total; ++i) {
        for (const cluster::AskCategory& c: categories)
            if (c.from == i) {
                const std::size_t answered = cluster::ask_answered(ask, c);
                out += "Category \"" + c.name + "\" (" + (answered == c.to - c.from ? std::string("answered") : answered == 0 ? std::string("empty") : "partial: "
                    + std::to_string(answered) + "/" + std::to_string(c.to - c.from)) + ")" + (c.about.empty() ? "" : ": " + cluster::one_line(c.about, 200)) + "\n";
            }
        const cluster::Json& q = ask.questions[i];
        const cluster::Json options = q.value("options", cluster::Json::array());
        const int count = static_cast<int>(options.size());
        const bool multi = q.value("multiSelect", false);
        const std::string key = q.value("question", std::string());
        const bool here = !ask.review && !ask.menu && i == ask.index;
        const std::function<std::string(int)> label = [&options, count](const int k) {
            return k >= 0 && k < count ? "\"" + options[static_cast<std::size_t>(k)].value("label", std::string()) + "\"" : std::string("Other");
        };
        std::string line = "Q" + std::to_string(i + 1) + " (" + (multi ? "several choices" : "one choice") + ") " + cluster::one_line(key, 160)
            + (here ? "  <- the user is here: " : ": ");
        if (ask.answers.contains(key) && ask.answers[key].is_string()) {
            line += "answered: " + ask.answers[key].get<std::string>();
            if (ask.adapted.contains(i)) line += " (carried over a rewrite of the question: to check by the user)";
        } else {
            line += "not answered yet";
        }
        if (here) {
            if (multi) {
                std::string ticked;
                for (const int k: ask.picked)
                    ticked += (ticked.empty() ? "" : ", ") + label(k);
                line += ticked.empty() ? std::string("; nothing ticked now") : "; ticked now: " + ticked;
            }
            line += "; the cursor on " + label(ask.cursor);
            if (!cluster::trim(ask.other).empty()) line += "; typed on Other: \"" + cluster::one_line(ask.other, 300) + "\"";
        } else if (const auto typed = ask.typed.find(i); typed != ask.typed.end() && !cluster::trim(typed->second).empty() && !ask.answers.contains(key)) {
            line += "; typed on Other, not given: \"" + cluster::one_line(typed->second, 300) + "\"";
        }
        if (const auto noted = ask.notes.find(i); noted != ask.notes.end())
            for (const auto &[option, note]: noted->second)
                line += "; a note on " + label(option) + ": \"" + cluster::one_line(note, 200) + "\"";
        out += line + "\n";
    }
    return out;
}

_cold cluster::Json cluster::answers_noted(const cluster::Ask& ask, const cluster::Json& answers)
{
    // each option chosen that has a note: "Red (note: warm tones)" in its answer (the answers kept bare while the popup is open: matched by label)
    cluster::Json out = answers.is_object() ? answers : cluster::Json::object();
    for (const auto &[index, notes]: ask.notes) {
        if (index >= ask.questions.size()) continue;
        const cluster::Json& q = ask.questions[index];
        const std::string key = q.value("question", std::string());
        if (!out.contains(key) || !out[key].is_string()) continue;
        const std::string value = out[key].get<std::string>();
        std::vector<std::string> items;
        for (std::size_t start = 0;;) { // the parts of the answer: the options chosen, then Other
            const std::size_t comma = value.find(", ", start);
            items.push_back(value.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
            if (comma == std::string::npos) break;
            start = comma + 2;
        }
        const cluster::Json options = q.value("options", cluster::Json::array());
        for (const auto &[option, note]: notes) {
            if (option < 0 || static_cast<std::size_t>(option) >= options.size() || cluster::trim(note).empty()) continue;
            const std::string label = options[static_cast<std::size_t>(option)].value("label", std::string());
            for (std::string& item: items)
                if (item == label) {
                    item += " (note: " + cluster::trim(note) + ")";
                    break;
                }
        }
        std::string joined;
        for (const std::string& item: items)
            joined += (joined.empty() ? "" : ", ") + item;
        out[key] = joined;
    }
    return out;
}

_cold std::vector<cluster::AskCategory> cluster::ask_categories(const cluster::Json& questions)
{
    // the questions of a call sorted in categories (the tool ask marks each with its name, the first one with its description): a run of the same
    // name is one category; none marked: a plain set of questions (no menu)
    std::vector<cluster::AskCategory> out;
    if (!questions.is_array()) return out;
    const std::function<bool(const cluster::Json&)> marked = [](const cluster::Json& q) {return q.is_object() && q.contains("category") && q["category"].is_string();};
    if (std::none_of(questions.begin(), questions.end(), marked)) return out;
    for (std::size_t i = 0; i < questions.size(); ++i) {
        const cluster::Json& q = questions[i];
        const std::string name = marked(q) ? q["category"].get<std::string>() : std::string("Other");
        if (out.empty() || out.back().name != name) {
            out.push_back({name, "", i, i});
            if (q.is_object() && q.contains("category_about") && q["category_about"].is_string()) out.back().about = q["category_about"].get<std::string>();
        }
        out.back().to = i + 1;
    }
    return out;
}

_cold std::size_t cluster::ask_category(const std::vector<cluster::AskCategory>& categories, const std::size_t index)
{
    for (std::size_t c = 0; c < categories.size(); ++c)
        if (index >= categories[c].from && index < categories[c].to) return c;
    return 0;
}

_cold std::size_t cluster::ask_answered(const cluster::Ask& ask, const cluster::AskCategory& category)
{
    std::size_t done = 0;
    for (std::size_t i = category.from; i < category.to; ++i)
        if (ask.answers.contains(question_at_(ask.questions, static_cast<int>(i)).value("question", std::string()))) ++done;
    return done;
}

_cold cluster::Json cluster::answers_grouped(const cluster::Json& questions, const cluster::Json& answers)
{
    // the answers of questions sorted in categories: [{category, answers: [{question, answer}]}] in their order, a question left told as such
    const std::vector<cluster::AskCategory> categories = cluster::ask_categories(questions);
    if (categories.empty() || !answers.is_object()) return answers;
    cluster::Json out = cluster::Json::array();
    for (const cluster::AskCategory& category: categories) {
        cluster::Json each = cluster::Json::array();
        for (std::size_t i = category.from; i < category.to; ++i) {
            const std::string question = question_at_(questions, static_cast<int>(i)).value("question", std::string());
            const bool given = answers.contains(question) && !(answers[question].is_string() && cluster::trim(answers[question].get<std::string>()).empty());
            each.push_back({{"question", question}, {"answer", given ? answers[question] : cluster::Json(nullptr)}}); // empty (the window): not answered
        }
        out.push_back({{"category", category.name}, {"answers", each}});
    }
    return out;
}

_cold cluster::Json cluster::ask_grouped(const cluster::Json& questions)
{
    // the questions as a model reads them best (the global session, a session about them, the chat): sorted in categories like the agent gave
    // them, their marks taken off; no categories: as they are
    const std::vector<cluster::AskCategory> categories = cluster::ask_categories(questions);
    if (categories.empty()) return questions;
    cluster::Json out = cluster::Json::array();
    for (const cluster::AskCategory& category: categories) {
        cluster::Json inside = cluster::Json::array();
        for (std::size_t i = category.from; i < category.to; ++i) {
            cluster::Json q = questions[i];
            if (q.is_object()) {
                q.erase("category");
                q.erase("category_about");
            }
            inside.push_back(std::move(q));
        }
        out.push_back({{"name", category.name}, {"description", category.about}, {"questions", std::move(inside)}});
    }
    return out;
}

_cold std::string cluster::answers_text(const cluster::Json& answers)
{
    // "question" = "answer". one after the other; by category: [its name] first, a question left: (not answered)
    const std::function<std::string(const cluster::Json&)> quoted = [](const cluster::Json& value) {
        return value.is_null() ? std::string("(not answered)") : value.dump(-1, ' ', false, cluster::JSON_LENIENT);
    };
    std::string said;
    if (answers.is_array()) {
        for (const cluster::Json& category: answers) {
            if (!category.is_object()) continue;
            said += (said.empty() ? "[" : " [") + category.value("category", std::string()) + "]";
            for (const cluster::Json& one: category.value("answers", cluster::Json::array()))
                if (one.is_object()) said += " " + quoted(one.value("question", cluster::Json(""))) + " = " + quoted(one.value("answer", cluster::Json(nullptr))) + ".";
        }
        return said;
    }
    if (!answers.is_object()) return said;
    for (const auto &[question, answer]: answers.items())
        said += (said.empty() ? "" : " ") + quoted(cluster::Json(question)) + " = " + quoted(answer) + ".";
    return said;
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
    const cluster::Json tools = w.value("tools", cluster::Json::array());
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
        const std::string what = fill.is_discarded() ? std::string() : fill_(a, fill, false);
        if (!what.empty() && a.fillAllowed) {
            said += "\n(filled: " + fill_(a, fill, true) + ")";
        } else if (!what.empty()) {
            a.fillPending = fill;
            a.fillSaid = what;
        }
    }
    a.chat.emplace_back("assistant", said.empty() ? std::string("(filled)") : said);
    a.chatting = false;
    ++this->_version;
}

_cold std::string cluster::Asking::fill(const bool allow)
{
    if (this->_manager.replica()) {
        this->flush_();
        try {
            return this->_manager.call({{"cmd", "ask"}, {"action", "fill"}, {"allow", allow}}).value("done", std::string());
        } catch (const utils::exception::IException& e) {
            return e.info();
        }
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask || this->_ask->fillSaid.empty()) return "nothing to fill";
    cluster::Ask& a = *this->_ask;
    const cluster::Json fill = a.fillPending;
    a.fillPending = nullptr;
    a.fillSaid.clear();
    ++this->_version;
    if (!allow) return "not filled (the chat asks again next time)";
    a.fillAllowed = true; // these questions: the chat fills them from now on without asking
    const std::string done = fill_(a, fill, true);
    a.chat.emplace_back("assistant", "(filled: " + done + ")");
    return "filled by the chat: " + done + " (check, then send it yourself)";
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
    if (is_(key, words.cancel)) {
        this->decline();
        return "question declined";
    }
    if (is_(key, words.send) || is_(key, words.next)) {
        const cluster::Json& shown = question_at_(ask->questions, ask->index);
        if (!ask->review && !ask->menu && !shown.value("multiSelect", false) && !ask->touched && !ask->answers.contains(shown.value("question", std::string())))
            return "choose an option first (a number, or its name)"; // the cursor alone is not an answer
        const std::string why = this->next();
        return why.empty() ? (this->current() ? "next question" : "answered") : why;
    }
    if (is_(key, words.back)) {
        this->back();
        return "previous question";
    }
    if (is_(key, words.global)) return this->toGlobal();
    // "<other word> <the answer>"
    const std::string text = cluster::trim(sentence);
    const std::size_t space = text.find(' ');
    if (space != std::string::npos && is_(cluster::vocabulary_key(text.substr(0, space)), words.other)) {
        std::string answer = cluster::trim(text.substr(space + 1));
        while (!answer.empty() && (answer.back() == '.' || answer.back() == '!')) answer.pop_back();
        this->setOther(answer);
        return "other: " + answer;
    }
    const cluster::Json options = question_at_(ask->questions, ask->index).value("options", cluster::Json::array());
    if (const int n = number_(key); n > 0 && n <= static_cast<int>(options.size()) + 1) {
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
    return "";
}

_cold cluster::Json cluster::Asking::json(void) const
{
    const std::optional<cluster::Ask> ask = this->current();
    if (!ask) return nullptr;
    return {{"session", ask->session}, {"name", ask->name}, {"request_id", ask->requestId}, {"questions", ask->questions}, {"index", ask->index},
        {"cursor", ask->cursor}, {"picked", ask->picked}, {"other", ask->other}, {"answers", ask->answers}, {"chatting", ask->chatting},
        {"chat_seconds", ask->chatting ? (cluster::now_ms() - ask->chatSince) / 1000 : 0}, {"chat_tokens", ask->chatTokens}, {"fill_pending", ask->fillSaid},
        {"fill_allowed", ask->fillAllowed}, {"telling", ask->telling}, {"global", ask->global}, {"work", ask->work}, {"adapted", ask->adapted}, {"notes", notes_json_(*ask)}, {"review", ask->review}, {"answered", ask->given.contains(ask->index)},
        {"menu", ask->menu}, {"whole", ask->whole}, {"confirm", ask->confirm},
        {"path_refs", [this, &ask]() { // the files and folders its texts name: links of the page
            const std::optional<cluster::Snapshot> asker = this->_manager.snapshot(ask->session);
            std::vector<std::string> texts;
            for (const cluster::Json& q: ask->questions) {
                texts.push_back(q.value("question", std::string()));
                for (const cluster::Json& o: q.value("options", cluster::Json::array()))
                    if (o.is_object()) texts.push_back(o.value("label", std::string()) + "\n" + o.value("description", std::string()) + "\n"
                        + (o.contains("preview") && o["preview"].is_string() ? o["preview"].get<std::string>() : std::string()));
            }
            for (const auto &[k, n]: ask->notes)
                for (const auto &[o, text]: n)
                    texts.push_back(text);
            return cluster::path_refs_json(texts, asker ? asker->spec.cwd : std::string("~"));
        }()},
        {"chat", [&ask]() {
            cluster::Json chat = cluster::Json::array();
            for (const auto &[role, text]: ask->chat)
                chat.push_back({{"role", role}, {"text", text}});
            return chat;
        }()}};
}

std::uint64_t cluster::Asking::version(void) const
{
    if (!this->_manager.replica()) return this->_version;
    const cluster::Json j = this->_manager.replicaState("asking");
    return std::hash<std::string>{}(j.dump(-1, ' ', false, cluster::JSON_LENIENT)); // its content: changed when it changes
}
