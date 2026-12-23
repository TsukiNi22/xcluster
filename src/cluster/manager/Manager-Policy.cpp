/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 20/10/2026 by @author Tsukini

File Name:
##  @file Manager-Policy.cpp

File Description:
##  A question of the core to the user (Allow / Deny, answered in the popup of every interface) and the change of model /
##  thinking of a session under the policy of the global session
\**************************************************************/

#include "cluster/manager/Manager.hpp"
#include "cluster/manager/Policy.hpp"
#include "cluster/app/Showcase.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"
#include <algorithm>
#include <cctype>
#include <thread>

//----------------------------------------------------------------//
/* FUNCTION */

_cold void cluster::Manager::askUser(const std::string& session, const std::string& header, const std::string& question,
    const std::vector<std::pair<std::string, std::string>>& options, const std::function<void(const std::string&)>& onAnswer, const std::vector<std::string>& previews)
{
    // the question of an agent (AskUserQuestion) posed by the core on a session: every interface draws its popup, the answer
    // goes to the callback, never to an agent
    cluster::Permission permission;
    permission.requestId = "core-q" + std::to_string(++this->_coreAskN);
    permission.tool = "AskUserQuestion";
    permission.description = question;
    permission.time = cluster::now();
    cluster::Json choices = cluster::Json::array();
    for (const auto &[label, description]: options) {
        choices.push_back({{"label", label}, {"description", description}});
        if (choices.size() <= previews.size() && !previews[choices.size() - 1].empty()) choices.back()["preview"] = previews[choices.size() - 1];
    }
    permission.input = {{"questions", cluster::Json::array({{{"question", question}, {"header", header}, {"multiSelect", false}, {"other", false}, {"options", choices}}})},
        {"supports", cluster::Json::array()}}; // a choice of xcluster: no free text, no agent behind it
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_coreAsks[permission.requestId] = onAnswer;
    }
    this->get_(session)->showcasePermission(permission);
    ++this->_version;
    this->notice_(session, question);
    cluster::guarded([this, question]() {
        (void)this->notify({"core-ask", "xcluster · a question", question, cluster::Face::Waiting, true, "dialog-question"}, "permission");
    }).detach();
}

_cold void cluster::Manager::askForm(const std::string& session, const std::string& notice, const cluster::Json& questions,
    const std::function<void(const cluster::Json&)>& onAnswers, const std::set<std::string>& supports)
{
    // like askUser, several questions in one popup: every answer to the callback, never to an agent
    cluster::Permission permission;
    permission.requestId = "core-q" + std::to_string(++this->_coreAskN);
    permission.tool = "AskUserQuestion";
    permission.description = notice;
    permission.time = cluster::now();
    permission.input = {{"questions", questions}, {"supports", supports}};
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_coreForms[permission.requestId] = onAnswers;
    }
    this->get_(session)->showcasePermission(permission);
    ++this->_version;
    this->notice_(session, notice);
}

_cold std::function<void(const cluster::Json&)> cluster::Manager::takeCoreForm_(const std::string& requestId)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    const auto it = this->_coreForms.find(requestId);
    if (it == this->_coreForms.end()) return {};
    std::function<void(const cluster::Json&)> callback = std::move(it->second);
    this->_coreForms.erase(it);
    return callback;
}

_cold std::string cluster::Manager::askToolTell(const std::string& requestId, const std::string& text, const cluster::Json& answers)
{
    // Alt+R: what the user writes to the session asking about its questions, in its own conversation (no fork): its call of ask returns it, the
    // popup stays open (the session rewrites the questions in place: ask with update); no call waits (it died, its turn over): given as a prompt
    std::string session;
    bool waiting = false;
    {
        std::lock_guard<std::mutex> lock(this->_toolAskMutex);
        const auto it = this->_toolAsks.find(requestId);
        if (it == this->_toolAsks.end() || it->second.done) return "this question is no longer open";
        session = it->second.session;
        it->second.cancelled = false;
        waiting = cluster::now_ms() - it->second.polled <= 8000;
        if (waiting) {
            it->second.told = text;
            it->second.toldAnswers = answers.is_object() ? answers : cluster::Json::object();
        }
    }
    if (waiting) {
        this->_toolAskDone.notify_all();
        return "";
    }
    try {
        this->send(session, "[the user writes to you about your questions still open in their popup (id " + requestId + ", the answers given so far: "
            + answers.dump(-1, ' ', false, cluster::JSON_LENIENT) + "): " + cluster::Json(text).dump(-1, ' ', false, cluster::JSON_LENIENT) + "]\nDo what it asks; to change "
            "the questions call the tool ask with update: \"" + requestId + "\" and the questions as they should be now - in categories again if they were (see its description: was, answer, reply).", true, {}, "wake");
    } catch (const std::exception& e) {
        return e.what();
    }
    return "";
}

_cold void cluster::Manager::askWithdraw(const std::string& session, const std::string& requestId, const std::string& note)
{
    {
        std::lock_guard<std::mutex> lock(this->_toolAskMutex);
        if (const auto it = this->_toolAsks.find(requestId); it != this->_toolAsks.end() && it->second.session == session && !it->second.told.empty()) {
            it->second.told.clear(); // its call did not return it yet
            return;
        }
    }
    try {
        const std::shared_ptr<cluster::Session> target = this->get_(session);
        if (target->withdraw(requestId)) { // still in its queue
            ++this->_version;
            return;
        }
        {
            std::lock_guard<std::mutex> lock(this->_toolAskMutex);
            if (const auto it = this->_toolAsks.find(requestId); it != this->_toolAsks.end() && it->second.session == session) it->second.cancelled = true;
        }
        target->tellPlace(note, "popup request cancelled", this->config().changeNotes);
        ++this->_version;
    } catch (const utils::exception::IException&) {} // the session closed meanwhile: nothing to withdraw
}

_cold void cluster::Manager::askTurnOver(const std::string& session)
{
    std::lock_guard<std::mutex> lock(this->_toolAskMutex);
    for (auto &[_, asked]: this->_toolAsks)
        if (asked.session == session) asked.cancelled = false;
}

_cold std::string cluster::Manager::askTool(const std::string& session, const cluster::Json& plain, const std::string& update, const std::string& reply,
    const cluster::Json& categories)
{
    // the MCP tool ask of xcluster (AskUserQuestion holds an agent to 4 questions of 2 to 4 options): any number, held to the
    // sizes the user chose for the popup; shown like a question of the agent, its answer waited for by the call (askToolWait)
    const cluster::Config& config = this->config();
    const std::function<void(const std::string&)> refuse = [](const std::string& why) {
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, why);
    };
    // categories: their questions one after the other, each marked with its category (its name; the first one with its description too): the popup
    // shows a menu of them, every other part of the popup (its answers, a rewrite, a restart) reads the questions as they are
    cluster::Json wanted = plain;
    const bool sorted = categories.is_array() && !categories.empty();
    if (sorted) {
        if (wanted.is_array() && !wanted.empty()) refuse("questions or categories, not both: with categories, every question goes in one of them");
        if (config.questionCategories > 0 && static_cast<int>(categories.size()) > config.questionCategories)
            refuse(std::to_string(categories.size()) + " categories: " + std::to_string(config.questionCategories) + " at most in one call (the user's choice for the popup, "
                "[agent] question_categories): merge the closest ones, or ask the most important ones first and the others in a second call");
        wanted = cluster::Json::array();
        std::set<std::string> names;
        for (const cluster::Json& category: categories) {
            if (!category.is_object() || !category.contains("name") || !category["name"].is_string() || cluster::trim(category["name"].get<std::string>()).empty())
                refuse("each category: an object with its \"name\", a \"description\" and its \"questions\"");
            const std::string name = cluster::trim(category["name"].get<std::string>());
            if (!names.insert(name).second) refuse("two categories named \"" + name + "\": each name once");
            const cluster::Json inside = category.value("questions", cluster::Json());
            if (!inside.is_array() || inside.empty()) refuse("category \"" + name + "\": its questions, one at least");
            if (config.questionCount > 0 && static_cast<int>(inside.size()) > config.questionCount)
                refuse("category \"" + name + "\": " + std::to_string(inside.size()) + " questions, " + std::to_string(config.questionCount) + " at most in one category (the "
                    "user's choice for the popup, [agent] question_count): split it in two categories");
            for (std::size_t i = 0; i < inside.size(); ++i) {
                cluster::Json q = inside[i];
                if (!q.is_object()) refuse("each question: an object with its text in \"question\"");
                q["category"] = name;
                if (i == 0 && category.contains("description") && category["description"].is_string() && !category["description"].get<std::string>().empty())
                    q["category_about"] = category["description"];
                wanted.push_back(std::move(q));
            }
        }
    }
    // how each answer is carried over a rewrite (was: the question it replaces, answer: keep | adapt | reset): out of the questions shown
    cluster::Json questions = wanted;
    cluster::Json carry = cluster::Json::array();
    if (questions.is_array())
        for (cluster::Json& q: questions) {
            cluster::Json how = cluster::Json::object();
            if (q.is_object())
                for (const char* key: {"was", "answer"})
                    if (q.contains(key)) {
                        how[key] = q[key];
                        q.erase(key);
                    }
            carry.push_back(how);
        }
    if (!questions.is_array() || questions.empty())
        refuse("questions: [{question, header, options: [{label, description, preview}], multiSelect}], one at least (or categories: [{name, description, questions}])");
    if (!sorted && config.questionCount > 0 && static_cast<int>(questions.size()) > config.questionCount)
        refuse(std::to_string(questions.size()) + " questions: " + std::to_string(config.questionCount) + " at most in one call (the user's choice for the popup, [agent] question_count): "
            "ask the most important ones first, the others in a second call - or sort them in categories (categories: [{name, description, questions}])");
    std::set<std::string> texts;
    for (const cluster::Json& q: questions) {
        if (!q.is_object() || !q.contains("question") || !q["question"].is_string() || cluster::trim(q["question"].get<std::string>()).empty())
            refuse("each question: an object with its text in \"question\"");
        if (!texts.insert(q["question"].get<std::string>()).second) refuse("two questions with the same text: the answers are given by question text");
        const cluster::Json options = q.value("options", cluster::Json::array());
        if (!options.is_array()) refuse("options: an array of {label, description, preview}");
        if (config.questionOptions > 0 && static_cast<int>(options.size()) > config.questionOptions)
            refuse(std::to_string(options.size()) + " options: " + std::to_string(config.questionOptions) + " at most for one question (the user's choice for the popup, "
                "[agent] question_options): keep the strongest ones, or split the question");
        for (const cluster::Json& option: options)
            if (!option.is_object() || !option.contains("label") || !option["label"].is_string() || option["label"].get<std::string>().empty())
                refuse("each option: an object with its \"label\" (and a \"description\", a \"preview\")");
    }
    const std::shared_ptr<cluster::Session> target = this->get_(session);
    if (!update.empty()) { // its popup open rewritten in place (after the user told it something, Alt+R): the same request, the answers carried
        {
            std::lock_guard<std::mutex> lock(this->_toolAskMutex);
            const auto it = this->_toolAsks.find(update);
            if (it == this->_toolAsks.end() || it->second.session != session || it->second.done)
                refuse("question " + update + " is no longer open (answered or declined: its answers came to you, or the user closed it): do not ask it again unless the user asks for it");
            if (std::exchange(it->second.cancelled, false)) { // the rewrite of what the user cancelled: dropped, its call waits for the answers
                it->second.polled = cluster::now_ms();
                return update;
            }
            it->second.questions = questions;
            it->second.told.clear();
            it->second.polled = cluster::now_ms();
        }
        cluster::Permission permission;
        permission.requestId = update;
        permission.tool = "AskUserQuestion";
        permission.time = cluster::now();
        permission.input = {{"questions", questions}};
        for (const cluster::Json& q: questions)
            permission.description += (permission.description.empty() ? "" : " / ") + q["question"].get<std::string>();
        target->updateQuestion(permission);
        this->asking().rewrite(update, questions, carry, reply);
        ++this->_version;
        return update;
    }
    // the same questions asked again by the same session while their popup still waits: the earlier call is dead (its client dropped it - Claude
    // Code after 30 min without a response or a progress - and the agent asked again), so the popup carries on under the new call, what the user
    // already chose and typed kept: never answered into a dead call, never asked twice
    const std::function<std::vector<std::string>(const cluster::Json&)> textsOf = [](const cluster::Json& set) {
        std::vector<std::string> out;
        for (const cluster::Json& q: set)
            out.push_back(q.is_object() ? cluster::trim(q.value("question", std::string())) : "");
        return out;
    };
    std::vector<std::string> stale;
    {
        std::lock_guard<std::mutex> lock(this->_toolAskMutex);
        for (const auto &[id, asked]: this->_toolAsks)
            if (asked.session == session && !asked.done && textsOf(asked.questions) == textsOf(questions)) stale.push_back(id);
    }
    cluster::Permission permission;
    permission.requestId = "core-ask-" + std::to_string(++this->_coreAskN);
    permission.tool = "AskUserQuestion";
    permission.time = cluster::now();
    permission.input = {{"questions", questions}};
    for (const cluster::Json& q: questions)
        permission.description += (permission.description.empty() ? "" : " / ") + q["question"].get<std::string>();
    {
        std::lock_guard<std::mutex> lock(this->_toolAskMutex);
        ToolAsk fresh;
        fresh.session = session;
        fresh.questions = questions;
        fresh.polled = cluster::now_ms(); // its call waits for it from now
        this->_toolAsks[permission.requestId] = fresh;
    }
    target->toolQuestion(permission);
    for (const std::string& old: stale) {
        this->asking().adopt(old, permission.requestId); // first: its popup never closed meanwhile
        {
            std::lock_guard<std::mutex> lock(this->_toolAskMutex);
            this->_toolAsks.erase(old); // the dead call: gone
        }
        target->dropQuestion(old);
    }
    if (!stale.empty()) this->_toolAskDone.notify_all();
    ++this->_version;
    return permission.requestId;
}

_cold cluster::Json cluster::Manager::askToolWait(const std::string& requestId, const int seconds, const std::string& owner)
{
    // owner: the session of the MCP that asks (the question of another one is not its own: gone for it)
    std::unique_lock<std::mutex> lock(this->_toolAskMutex);
    if (const auto it = this->_toolAsks.find(requestId); it != this->_toolAsks.end() && it->second.session != owner) return {{"done", true}, {"declined", true}, {"gone", true}};
    const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now() + std::chrono::seconds(std::clamp(seconds, 0, 100));
    this->_toolAskDone.wait_until(lock, end, [&]() {
        const auto it = this->_toolAsks.find(requestId);
        return it == this->_toolAsks.end() || it->second.done || !it->second.told.empty() || it->second.parked;
    });
    const auto it = this->_toolAsks.find(requestId);
    if (it == this->_toolAsks.end()) return {{"done", true}, {"declined", true}, {"gone", true}};
    // its call returned, the question still open: the session at work again (the popup shows its turn, its line under its transcript)
    const std::function<void(std::string)> aside = [this, &lock](std::string session) { // a copy: the entry may go once unlocked
        lock.unlock();
        try {
            this->get_(session)->questionAside();
        } catch (const utils::exception::IException&) {} // the session closed meanwhile
        ++this->_version;
    };
    if (it->second.parked) { // put on hold by an update: its call ends with that, the question stays open (no call waits for it: its answers as a prompt)
        it->second.parked = false;
        it->second.polled = 0;
        aside(it->second.session);
        return {{"done", true}, {"parked", true}, {"id", requestId}};
    }
    it->second.polled = cluster::now_ms(); // a call waits for it: its answer goes to that call
    if (!it->second.told.empty()) { // the user wrote to the session (Alt+R): the call returns it, the question stays open
        const cluster::Json out = {{"done", true}, {"told", it->second.told}, {"answers", it->second.toldAnswers}, {"id", requestId}};
        it->second.told.clear();
        aside(it->second.session);
        return out;
    }
    if (!it->second.done) return {{"done", false}};
    const cluster::Json out = {{"done", true}, {"declined", it->second.declined}, {"answers", it->second.answers}};
    this->_toolAsks.erase(it);
    return out;
}

_cold void cluster::Manager::askToolCancel(const std::string& requestId, const std::string& owner)
{
    std::string session;
    {
        std::lock_guard<std::mutex> lock(this->_toolAskMutex);
        const auto it = this->_toolAsks.find(requestId);
        if (it == this->_toolAsks.end() || it->second.session != owner) return;
        session = it->second.session;
        this->_toolAsks.erase(it);
    }
    this->_toolAskDone.notify_all();
    if (const std::optional<cluster::Snapshot> snap = this->snapshot(session); snap) {
        try {
            this->get_(session)->dropQuestion(requestId);
        } catch (const utils::exception::IException&) {} // the session closed meanwhile: nothing to close
    }
    ++this->_version;
}

_cold void cluster::Manager::toolAnswered_(const std::string& requestId, const bool declined, const cluster::Json& answers)
{
    std::string orphan; // a question no call waits for (it died with the agent at a restart, it returned what the user told it): its answers given as a prompt
    bool restored = false;
    cluster::Json grouped;
    {
        std::lock_guard<std::mutex> lock(this->_toolAskMutex);
        const auto it = this->_toolAsks.find(requestId);
        if (it == this->_toolAsks.end()) return;
        it->second.done = true;
        it->second.declined = declined;
        // its questions sorted in categories: the answers by category, the questions left told (the user sent them partly answered)
        it->second.answers = cluster::answers_grouped(it->second.questions, answers.is_object() ? answers : cluster::Json::object());
        grouped = it->second.answers;
        if (cluster::now_ms() - it->second.polled > 8000) { // a call waiting asks every 2 s
            orphan = declined ? std::string() : it->second.session; // declined: nothing to go on with, no turn spent
            restored = it->second.restored;
            this->_toolAsks.erase(it);
        }
    }
    this->_toolAskDone.notify_all();
    if (orphan.empty()) return;
    const std::string said = cluster::answers_text(grouped);
    const std::string text = std::string(restored ? "[xcluster restarted while you were asking the user (an update, a crash): your questions were put on hold"
        : "[your call to the tool ask ended before the user answered (it returned what the user wrote to you, or it was dropped)") + "; they stayed open "
        "in their popup and the user answered them now: " + said + " Go on with these answers in mind - do not ask them again.]";
    cluster::guarded([this, orphan, text]() { // never under the lock of the popup that answered
        try {
            this->send(orphan, text, true, {}, "wake");
        } catch (const std::exception& e) {
            this->notice_(orphan, std::string("the answers of its questions not sent: ") + e.what(), true);
        }
    }).detach();
}

_cold void cluster::Manager::keepAsks_(const bool force)
{
    // the questions waiting (the tool ask, AskUserQuestion) and what their popup holds, in asks.json: an update, a restart, a crash kills the
    // agents and their calls, the next run opens them again as they were (restoreAsks_). Written when it changes, at most once a tick
    if (this->_replica || (this->_closing && !force)) return;
    cluster::Json asks = cluster::Json::array();
    std::set<std::string> seen;
    {
        std::lock_guard<std::mutex> lock(this->_toolAskMutex);
        for (const auto &[id, asked]: this->_toolAsks)
            if (!asked.done && seen.insert(id).second) asks.push_back({{"id", id}, {"session", asked.session}, {"questions", asked.questions}});
        for (const cluster::Json& kept: this->_asksKept) // not open again yet: kept for the run after
            if (seen.insert(kept.value("id", std::string())).second) asks.push_back(kept);
    }
    for (const cluster::Snapshot& snap: this->list(true)) // AskUserQuestion of the agents (questions = claude)
        for (const cluster::Permission& p: snap.permissions)
            if (p.tool == "AskUserQuestion" && !cluster::showcase_request(p.requestId) && p.input.contains("questions") && p.input["questions"].is_array()
                && seen.insert(p.requestId).second)
                asks.push_back({{"id", p.requestId}, {"session", snap.spec.id}, {"questions", p.input["questions"]}});
    const cluster::Json popup = this->asking().keep();
    if (popup.is_object())
        for (cluster::Json& ask: asks)
            if (ask.value("id", std::string()) == popup.value("request_id", std::string())) ask["popup"] = popup;
    const std::filesystem::path file = cluster::data_dir() / "asks.json";
    const std::string dump = asks.dump(-1, ' ', false, cluster::JSON_LENIENT);
    if (dump == this->_asksWritten) return;
    try {
        if (asks.empty()) {
            std::error_code error;
            std::filesystem::remove(file, error);
        } else {
            cluster::write_json(file, {{"asks", asks}, {"at", cluster::now()}});
        }
        this->_asksWritten = dump;
    } catch (const utils::exception::IException& e) { // tried again at the next tick
        cluster::debug("core", std::string("the questions waiting not kept: ") + e.info());
    }
}

_cold void cluster::Manager::restoreAsks_(void)
{
    // the questions of the last run (asks.json): open again once their session runs here, the same popup (what was chosen, typed, chatted);
    // answered, their answers go to the call of the agent if it asked them again, else to its session as a prompt (toolAnswered_)
    if (this->_replica) return;
    std::vector<cluster::Json> ready;
    {
        std::lock_guard<std::mutex> lock(this->_toolAskMutex);
        if (!this->_asksRead) {
            this->_asksRead = true;
            this->_asksSince = cluster::now();
            const cluster::Json kept = cluster::read_json(cluster::data_dir() / "asks.json").value_or(cluster::Json());
            if (kept.is_object() && kept.contains("asks") && kept["asks"].is_array())
                for (const cluster::Json& ask: kept["asks"])
                    if (ask.is_object() && ask.contains("questions") && ask["questions"].is_array() && !ask["questions"].empty()
                        && !ask.value("session", std::string()).empty() && !ask.value("id", std::string()).empty())
                        this->_asksKept.push_back(ask);
            for (const cluster::Json& ask: this->_asksKept) { // its ids never given again to a new question
                const std::string id = ask.value("id", std::string());
                if (!id.starts_with("core-ask-")) continue;
                const int n = std::atoi(id.c_str() + 9);
                for (int seen = this->_coreAskN.load(); seen < n && !this->_coreAskN.compare_exchange_weak(seen, n);) {}
            }
        }
        if (this->_asksKept.empty()) return;
        cluster::Json left = cluster::Json::array();
        for (const cluster::Json& ask: this->_asksKept) {
            const std::optional<cluster::Snapshot> snap = this->snapshot(ask.value("session", std::string()));
            if (snap && snap->state != cluster::State::Starting && snap->state != cluster::State::Working) ready.push_back(ask); // never in the middle of a turn
            else if (snap || cluster::now() - this->_asksSince < 600) left.push_back(ask); // a session not back after 10 min: closed, its question with it
        }
        this->_asksKept = left;
    }
    for (cluster::Json ask: ready) {
        const std::string session = ask.value("session", std::string());
        cluster::Permission permission;
        permission.requestId = ask.value("id", std::string());
        if (!permission.requestId.starts_with("core-ask-")) permission.requestId = "core-ask-" + std::to_string(++this->_coreAskN); // an AskUserQuestion: the ask of xcluster now
        permission.tool = "AskUserQuestion";
        permission.time = cluster::now();
        permission.input = {{"questions", ask["questions"]}};
        for (const cluster::Json& q: ask["questions"])
            if (q.is_object()) permission.description += (permission.description.empty() ? "" : " / ") + q.value("question", std::string());
        if (ask.contains("popup") && ask["popup"].is_object()) {
            ask["popup"]["request_id"] = permission.requestId;
            this->asking().restore(ask["popup"]);
        }
        {
            std::lock_guard<std::mutex> lock(this->_toolAskMutex);
            ToolAsk restored;
            restored.session = session;
            restored.questions = ask["questions"];
            restored.restored = true;
            this->_toolAsks[permission.requestId] = restored;
        }
        try {
            this->get_(session)->toolQuestion(permission);
            this->notice_(session, "its question of the last run open again (xcluster restarted): your answers go to it");
        } catch (const std::exception& e) {
            std::lock_guard<std::mutex> lock(this->_toolAskMutex);
            this->_toolAsks.erase(permission.requestId);
        }
    }
    if (!ready.empty()) ++this->_version;
}

_cold bool cluster::Manager::askKeptFor_(const std::string& session)
{
    std::lock_guard<std::mutex> lock(this->_toolAskMutex);
    for (const cluster::Json& ask: this->_asksKept)
        if (ask.value("session", std::string()) == session) return true;
    return std::any_of(this->_toolAsks.begin(), this->_toolAsks.end(), [&session](const std::pair<const std::string, ToolAsk>& a) {
        return a.second.restored && !a.second.done && a.second.session == session;
    });
}

_cold std::function<void(const std::string&)> cluster::Manager::takeCoreAsk_(const std::string& requestId)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    const auto it = this->_coreAsks.find(requestId);
    if (it == this->_coreAsks.end()) return {};
    std::function<void(const std::string&)> callback = std::move(it->second);
    this->_coreAsks.erase(it);
    return callback;
}

_cold std::string cluster::Manager::modelChange(const std::string& id, const std::string& model, const std::string& effort, const bool gated)
{
    // the model and / or the effort of a session; gated (the global session asks): the policy judges it - refused (an error that
    // tells why), allowed, or the user asked first (the text of the question returned, the change applied on Allow)
    const std::optional<cluster::Snapshot> snap = this->snapshot(id);
    if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session '" + id + "'");
    const std::function<void(void)> apply = [this, id, model, effort]() {
        if (!model.empty()) this->setModel(id, model);
        if (!effort.empty()) this->setEffort(id, effort);
    };
    if (!gated) {
        apply();
        return "";
    }
    const cluster::PolicyVerdict verdict = cluster::policy_check(this->config(), model, effort, snap->spec.model, snap->spec.effort);
    if (verdict.kind == "refuse") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "refused by the policy: " + verdict.reason);
    if (verdict.kind == "allow") {
        apply();
        return "";
    }
    const std::string name = snap->spec.name;
    const std::string question = "The global session wants to run " + name + " on " + verdict.what + " (it costs more per token). Allow it?";
    this->askUser(id, "Costly", question, {{"Allow", "run " + name + " on " + verdict.what}, {"Deny", "keep " + name + " as it is"}},
        [this, id, name, verdict, apply](const std::string& answer) {
            std::string said;
            if (answer == "Allow") {
                try {
                    apply();
                    said = "[reply] the user allowed " + verdict.what + " for " + name + ": applied";
                } catch (const utils::exception::IException& e) {
                    said = "[reply] the user allowed " + verdict.what + " for " + name + " but it failed: " + e.info();
                }
            } else {
                said = "[reply] the user refused " + verdict.what + " for " + name + ": it stays as it was (choose a cheaper model / effort, or explain why it is needed)";
            }
            if (this->snapshot(GLOBAL_ID)) {
                try {
                    this->send(GLOBAL_ID, said, true, {}, "mcp");
                } catch (const utils::exception::IException&) {} // the global session gone: nobody to tell
            }
        });
    return question;
}

_cold static std::string tier_(const std::string& model)
{
    // a rough class of a model by its name: what it costs against the others of its provider
    std::string name = model;
    std::transform(name.begin(), name.end(), name.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
    for (const char* word: {"haiku", "mini", "flash", "lite", "small", "nano"})
        if (name.find(word) != std::string::npos) return "cheap";
    for (const char* word: {"opus", "fable", "large", "pro", "max", "ultra"})
        if (name.find(word) != std::string::npos) return "premium";
    for (const char* word: {"sonnet", "medium", "codex", "coder"})
        if (name.find(word) != std::string::npos) return "balanced";
    return "unknown";
}

_cold cluster::Json cluster::Manager::modelsPolicyJson(void)
{
    cluster::Json json = cluster::policy_json(this->config());
    // the provider of the sub-sessions: the one of the global session, else the default backend
    std::string backend = this->config().backend;
    if (const std::optional<cluster::Snapshot> global = this->snapshot(GLOBAL_ID)) backend = global->spec.backend;
    const std::string name = this->vendorOf(backend);
    json["provider"] = name;
    json["billing"] = this->authKind(backend);
    const std::optional<cluster::Provider> provider = this->_auth.find(name);
    json["models"] = cluster::Json::array();
    json["efforts"] = cluster::Json::array();
    if (provider) {
        std::vector<cluster::UsageRecord> ledger;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            ledger = this->_usage;
        }
        for (const auto &[model, description]: cluster::model_choices(this->config(), *provider)) {
            double total = 0.0;
            int turns = 0;
            for (const cluster::UsageRecord& r: ledger)
                if (r.costKnown && r.cost > 0.0 && cluster::policy_matches(r.model, model)) {
                    total += r.cost;
                    ++turns;
                }
            cluster::Json entry = {{"model", model}, {"description", description}, {"tier", tier_(model)}, {"costly", cluster::policy_costly_model(this->config(), model)},
                {"allowed", this->config().policy.allowedModels.empty() || cluster::policy_matches(model, cluster::Json(this->config().policy.allowedModels).dump(-1, ' ', false, cluster::JSON_LENIENT))
                    || [&]() {
                        for (const std::string& allowed: this->config().policy.allowedModels)
                            if (cluster::policy_matches(model, allowed)) return true;
                        return false;
                    }()}};
            if (const std::optional<cluster::Price> price = cluster::price_of(this->config(), model))
                entry["price"] = {{"input_per_mtok", price->input}, {"output_per_mtok", price->output}};
            if (turns > 0) entry["avg_turn_usd"] = total / turns;
            json["models"].push_back(entry);
        }
        int rank = 0;
        for (const std::string& level: cluster::effort_levels_of(*provider, "")) {
            const bool allowed = this->config().policy.allowedEfforts.empty() || std::find(this->config().policy.allowedEfforts.begin(), this->config().policy.allowedEfforts.end(), level)
                != this->config().policy.allowedEfforts.end();
            json["efforts"].push_back({{"effort", level}, {"rank", ++rank}, {"costly", cluster::policy_costly_effort(this->config(), level)}, {"allowed", allowed}});
        }
    }
    const cluster::Json accounts = this->accountsJson();
    const cluster::Json spent = accounts.is_object() ? accounts.value("spent", cluster::Json::object()) : cluster::Json::object();
    const cluster::LimitsConf& limits = this->config().limits;
    json["limits"] = {{"scope", limits.scope}, {"block", limits.block}, {"session_budget_usd", this->config().budget},
        {"day", {{"spent", spent.value("day", 0.0)}, {"limit", limits.dailyUsd}}}, {"week", {{"spent", spent.value("week", 0.0)}, {"limit", limits.weeklyUsd}}},
        {"month", {{"spent", spent.value("month", 0.0)}, {"limit", limits.monthlyUsd}}}};
    return json;
}
