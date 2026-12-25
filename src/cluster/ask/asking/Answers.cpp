/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file Answers.cpp

File Description:
##  A question asked: the answers as text and JSON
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
        const cluster::Json options = cluster::json_field(q, "options", cluster::Json::array());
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
        const cluster::Json options = cluster::json_field(q, "options", cluster::Json::array());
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
        if (ask.answers.contains(cluster::asking_detail::question_at_(ask.questions, static_cast<int>(i)).value("question", std::string()))) ++done;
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
            const std::string question = cluster::asking_detail::question_at_(questions, static_cast<int>(i)).value("question", std::string());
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
            for (const cluster::Json& one: cluster::json_field(category, "answers", cluster::Json::array()))
                if (one.is_object()) said += " " + quoted(one.value("question", cluster::Json(""))) + " = " + quoted(one.value("answer", cluster::Json(nullptr))) + ".";
        }
        return said;
    }
    if (!answers.is_object()) return said;
    for (const auto &[question, answer]: answers.items())
        said += (said.empty() ? "" : " ") + quoted(cluster::Json(question)) + " = " + quoted(answer) + ".";
    return said;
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
    const std::string done = cluster::asking_detail::fill_(a, fill, true);
    a.chat.emplace_back("assistant", "(filled: " + done + ")");
    return "filled by the chat: " + done + " (check, then send it yourself)";
}

_cold cluster::Json cluster::Asking::json(void) const
{
    const std::optional<cluster::Ask> ask = this->current();
    if (!ask) return nullptr;
    return {{"session", ask->session}, {"name", ask->name}, {"request_id", ask->requestId}, {"questions", ask->questions}, {"index", ask->index},
        {"cursor", ask->cursor}, {"picked", ask->picked}, {"other", ask->other}, {"answers", ask->answers}, {"chatting", ask->chatting},
        {"chat_seconds", ask->chatting ? (cluster::now_ms() - ask->chatSince) / 1000 : 0}, {"chat_tokens", ask->chatTokens}, {"fill_pending", ask->fillSaid},
        {"fill_allowed", ask->fillAllowed}, {"telling", ask->telling}, {"global", ask->global}, {"work", ask->work}, {"adapted", ask->adapted}, {"notes", cluster::asking_detail::notes_json_(*ask)}, {"review", ask->review}, {"answered", ask->given.contains(ask->index)},
        {"menu", ask->menu}, {"whole", ask->whole}, {"confirm", ask->confirm}, {"supports", ask->supports}, {"by_global", ask->byGlobal}, {"reading", ask->reading},
        {"path_refs", [this, &ask]() { // the files and folders its texts name: links of the page
            const std::optional<cluster::Snapshot> asker = this->_manager.snapshot(ask->session);
            std::vector<std::string> texts;
            for (const cluster::Json& q: ask->questions) {
                texts.push_back(q.value("question", std::string()));
                for (const cluster::Json& o: cluster::json_field(q, "options", cluster::Json::array()))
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
