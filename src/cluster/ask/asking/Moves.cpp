/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file Moves.cpp

File Description:
##  A question asked: moving, choosing, sending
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

static constexpr std::size_t OTHER_MAX = 256 * 1024; // the answer typed on Other: a long paste kept whole (never megabytes)

_cold void cluster::Asking::move(const int delta)
{
    if (this->_manager.replica()) {
        this->local_([delta](cluster::Ask& a) {
            if (a.menu) { // the menu: its rows (the categories, Next, Submit), the confirmation: Submit / Cancel
                a.cursor = std::clamp(a.cursor + delta, 0, a.confirm ? 1 : static_cast<int>(cluster::ask_categories(a.questions).size()) + 1);
                return;
            }
            a.touched = true;
            const cluster::Json& q = cluster::asking_detail::question_at_(a.questions, a.index);
            a.cursor = std::clamp(a.cursor + delta, 0, cluster::ask_last(q));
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
    const cluster::Json& q = cluster::asking_detail::question_at_(this->_ask->questions, this->_ask->index);
    this->_ask->cursor = std::clamp(this->_ask->cursor + delta, 0, cluster::ask_last(q)); // a multi choice: after Other, its Next row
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
            const cluster::Json& q = cluster::asking_detail::question_at_(a.questions, a.index);
            const int count = static_cast<int>(cluster::json_field(q, "options", cluster::Json::array()).size());
            if (option < 0 || option > cluster::ask_last(q)) return;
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
    const cluster::Json& q = cluster::asking_detail::question_at_(this->_ask->questions, this->_ask->index);
    const int count = static_cast<int>(cluster::json_field(q, "options", cluster::Json::array()).size());
    if (option < 0 || option > cluster::ask_last(q)) return; // a multi choice: its Next row (never ticked)
    this->_ask->cursor = option;
    this->_ask->touched = true;
    if (q.value("multiSelect", false)) {
        if (option < count && !this->_ask->picked.erase(option)) this->_ask->picked.insert(option);
        cluster::asking_detail::record_(*this->_ask); // a multi choice: the answer follows the ticks
    }
    ++this->_version;
}

_cold void cluster::Asking::toggle(void)
{
    if (this->_manager.replica()) {
        this->local_([](cluster::Ask& a) {
            if (a.menu || a.cursor > static_cast<int>(cluster::json_field(cluster::asking_detail::question_at_(a.questions, a.index), "options", cluster::Json::array()).size())) return; // the menu, the Next row
            if (!a.picked.erase(a.cursor)) a.picked.insert(a.cursor);
        });
        this->post_({{"action", "toggle"}});
        return;
    }

    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_ask || this->_ask->menu || !cluster::asking_detail::question_at_(this->_ask->questions, this->_ask->index).value("multiSelect", false)) return;
    if (this->_ask->cursor > static_cast<int>(cluster::json_field(cluster::asking_detail::question_at_(this->_ask->questions, this->_ask->index), "options", cluster::Json::array()).size())) return; // Next: no tick
    if (!this->_ask->picked.erase(this->_ask->cursor)) this->_ask->picked.insert(this->_ask->cursor);
    this->_ask->touched = true;
    cluster::asking_detail::record_(*this->_ask);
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
    if (!this->_ask || this->_ask->menu || !cluster::ask_other(cluster::asking_detail::question_at_(this->_ask->questions, this->_ask->index))) return; // no question to type on
    this->_ask->other += text;
    cluster::asking_detail::keep_typed_(*this->_ask);
    this->_ask->touched = true;
    if (cluster::asking_detail::question_at_(this->_ask->questions, this->_ask->index).value("multiSelect", false)) {
        this->_ask->picked.insert(static_cast<int>(cluster::json_field(cluster::asking_detail::question_at_(this->_ask->questions, this->_ask->index), "options", cluster::Json::array()).size()));
        cluster::asking_detail::record_(*this->_ask);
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
    cluster::asking_detail::keep_typed_(*this->_ask);
    if (cluster::asking_detail::question_at_(this->_ask->questions, this->_ask->index).value("multiSelect", false)) {
        if (other.empty()) this->_ask->picked.erase(static_cast<int>(cluster::json_field(cluster::asking_detail::question_at_(this->_ask->questions, this->_ask->index), "options", cluster::Json::array()).size())); // empty: Other untick
        cluster::asking_detail::record_(*this->_ask);
    }
    ++this->_version;
}

_cold void cluster::Asking::setOther(const std::string& raw)
{
    const std::string text = cluster::head_utf8(cluster::clean_utf8(raw), OTHER_MAX); // a binary paste: never broken UTF-8 in the JSON, nor megabytes
    if (this->_manager.replica()) {
        this->local_([&text](cluster::Ask& a) {
            if (a.menu) return;
            const cluster::Json& q = cluster::asking_detail::question_at_(a.questions, a.index);
            const int count = static_cast<int>(cluster::json_field(q, "options", cluster::Json::array()).size());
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
    const cluster::Json& q = cluster::asking_detail::question_at_(this->_ask->questions, this->_ask->index);
    if (!cluster::ask_other(q)) return;
    const int count = static_cast<int>(cluster::json_field(q, "options", cluster::Json::array()).size());
    this->_ask->other = text;
    cluster::asking_detail::keep_typed_(*this->_ask);
    this->_ask->cursor = count;
    this->_ask->touched = true;
    if (q.value("multiSelect", false)) {
        if (text.empty()) this->_ask->picked.erase(count); // its text emptied: Other no longer ticked
        else this->_ask->picked.insert(count);
        cluster::asking_detail::record_(*this->_ask);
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

    std::string why;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        why = this->next_();
    }
    this->read_();
    return why;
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
        cluster::asking_detail::menu_(a, rows + 1);
        ++this->_version;
        return "";
    }
    if (a.menu) { // the row of the cursor: into its category, Next (the next one not finished, or the review of all), Submit (its confirmation)
        if (a.cursor >= 0 && a.cursor < rows) cluster::asking_detail::enter_(a, categories[static_cast<std::size_t>(a.cursor)]);
        else if (a.cursor == rows) (void)cluster::asking_detail::next_category_(a, categories);
        else {
            a.confirm = true;
            a.cursor = 0;
        }
        ++this->_version;
        return "";
    }
    if (a.review && !categories.empty() && !a.whole) { // the review of a category: Done, back to the menu on Next
        cluster::asking_detail::menu_(a, rows);
        ++this->_version;
        return "";
    }
    if (a.review) return this->send_();
    const cluster::Json& q = cluster::asking_detail::question_at_(a.questions, a.index);
    const std::string value = cluster::asking_detail::answer_of_(q, a.cursor, a.picked, a.other);
    if (value.empty()) return "type the answer (other), or choose an option";
    if (!q.value("multiSelect", false) && a.cursor == static_cast<int>(cluster::json_field(q, "options", cluster::Json::array()).size())) { // typed on Other
        if (const std::string why = cluster::ask_invalid(q, value); !why.empty()) return why;
        if (cluster::ask_interpreted(q)) return this->interpret_();
    }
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
            else cluster::asking_detail::menu_(a, rows);
            return "";
        }
        ++a.index;
        cluster::asking_detail::restore_(a);
        return "";
    }
    if (a.fix) { // taken from the review to this one: back to the review (it flags the next one left, if any)
        a.fix = false;
        a.index = a.questions.size() - 1;
        a.review = true;
        return "";
    }
    if (++a.index < a.questions.size()) { // its kept selection (back, or an arrow, then here again): as it was
        cluster::asking_detail::restore_(a);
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
            cluster::asking_detail::restore_(a);
        } else if (category.to - category.from > 1) {
            a.review = true;
        } else if (cluster::asking_detail::question_at_(a.questions, a.index).value("multiSelect", false)) {
            return this->next_().empty();
        } else if (a.answers.contains(cluster::asking_detail::question_at_(a.questions, a.index).value("question", std::string()))) {
            cluster::asking_detail::menu_(a, static_cast<int>(categories.size()));
        } else {
            return false; // nothing validated: Enter on an option
        }
        ++this->_version;
        return true;
    }
    if (a.index + 1 < a.questions.size()) {
        ++a.index;
        cluster::asking_detail::restore_(a);
        ++this->_version;
        return true;
    }
    if (a.questions.size() > 1) {
        a.review = true;
        ++this->_version;
        return true;
    }
    const cluster::Json& q = cluster::asking_detail::question_at_(a.questions, a.index);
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
                cluster::asking_detail::menu_(a, static_cast<int>(categories.size()));
            } else if (a.review) {
                a.review = false;
                cluster::asking_detail::restore_(a);
            } else if (a.index <= categories[category].from) {
                cluster::asking_detail::menu_(a, static_cast<int>(category));
            } else {
                --a.index;
                cluster::asking_detail::restore_(a);
            }
            ++this->_version;
            return;
        }
    }
    if (this->_ask && this->_ask->review) { // the review left: the last question, as answered
        this->_ask->review = false;
        cluster::asking_detail::restore_(*this->_ask);
        ++this->_version;
        return;
    }
    if (!this->_ask || this->_ask->index == 0) return;
    --this->_ask->index; // its answer back as it was given, what was only browsed on this one dropped
    cluster::asking_detail::restore_(*this->_ask);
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
    if (category >= 0 && category < static_cast<int>(categories.size())) cluster::asking_detail::enter_(*this->_ask, categories[static_cast<std::size_t>(category)]);
    else (void)cluster::asking_detail::next_category_(*this->_ask, categories);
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
    cluster::asking_detail::menu_(a, a.confirm ? static_cast<int>(categories.size()) + 1 : a.menu || a.whole ? static_cast<int>(categories.size())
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
    cluster::asking_detail::menu_(*this->_ask, 0);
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
        if (!this->_ask->can("global")) return "not for this question";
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
        this->_cancelled.erase(this->_ask->requestId); // given again: its answers taken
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
        for (const cluster::Json& o: cluster::json_field(q, "options", cluster::Json::array()))
            whole = whole || cluster::lower(cluster::trim(o.value("label", std::string()))) == cluster::lower(cluster::trim(value));
        if (q.value("multiSelect", false) && !whole) {
            for (const std::string& part: cluster::split(value, ','))
                if (!cluster::trim(part).empty()) picks.push_back(cluster::trim(part));
        } else {
            picks.push_back(value);
        }
        fill["answers"].push_back({{"question", static_cast<int>(i) + 1}, {"pick", picks}});
    }
    const std::string said = cluster::asking_detail::fill_(a, fill, true);
    std::size_t noted = 0;
    if (notes.is_object())
        for (std::size_t i = 0; i < a.questions.size(); ++i) {
            const std::string text = a.questions[i].value("question", std::string());
            if (!notes.contains(text) || !notes[text].is_object()) continue;
            const cluster::Json options = cluster::json_field(a.questions[i], "options", cluster::Json::array());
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
        if (!this->_ask->can("session")) return "not for this question";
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
