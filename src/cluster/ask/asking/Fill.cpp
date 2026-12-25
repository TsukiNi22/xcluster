/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file Fill.cpp

File Description:
##  A question asked: its questions read and filled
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

namespace cluster::asking_detail { // namespace start

/* tools */
// the question shown (its index past the last one: the review page, or a malformed ask): an empty object, never a null read
_cold const cluster::Json& question_at_(const cluster::Json& questions, const int index)
{
    static const cluster::Json none = cluster::Json::object();
    if (!questions.is_array() || index < 0 || static_cast<std::size_t>(index) >= questions.size() || !questions[static_cast<std::size_t>(index)].is_object()) return none;
    return questions[static_cast<std::size_t>(index)];
}

_cold std::string shown_text_(const cluster::Json& value)
{
    return value.is_string() ? value.get<std::string>() : value.is_null() ? std::string() : value.dump(-1, ' ', false, cluster::JSON_LENIENT);
}

_cold cluster::Json question_shaped_(const cluster::Json& given)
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

_cold int number_(const std::string& key)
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

_cold bool is_(const std::string& key, const std::vector<std::string>& words)
{
    return std::any_of(words.begin(), words.end(), [&key](const std::string& word) {return cluster::vocabulary_key(word) == key;});
}

_cold void restore_(cluster::Ask& a)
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
            a.cursor = static_cast<int>(cluster::json_field(q, "options", cluster::Json::array()).size());
            return;
        }
        // nothing yet: on the default option (a multi choice: the default ones ticked)
        const cluster::Json offered = cluster::json_field(q, "options", cluster::Json::array());
        for (std::size_t i = offered.size(); i-- > 0;) {
            if (!offered[i].is_object() || !offered[i].value("default", false)) continue;
            a.cursor = static_cast<int>(i);
            if (q.value("multiSelect", false)) a.picked.insert(static_cast<int>(i));
        }
        return;
    }
    // answered by another way (the voice, the page): from its text
    const cluster::Json options = cluster::json_field(q, "options", cluster::Json::array());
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

_cold void enter_(cluster::Ask& a, const cluster::AskCategory& category)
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

_cold void menu_(cluster::Ask& a, const int row)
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

_cold bool next_category_(cluster::Ask& a, const std::vector<cluster::AskCategory>& categories)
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

_cold std::string answer_of_(const cluster::Json& q, const int cursor, const std::set<int>& picked, const std::string& other)
{
    // the answer of a question as chosen (labels of the options, several joined by ", "; other: the text typed), "" none
    const cluster::Json options = cluster::json_field(q, "options", cluster::Json::array());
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

_cold cluster::Json notes_json_(const cluster::Ask& a)
{
    cluster::Json out = cluster::Json::array();
    for (const auto &[question, options]: a.notes)
        for (const auto &[option, text]: options)
            out.push_back({{"question", question}, {"option", option}, {"text", text}});
    return out;
}

_cold void notes_read_(cluster::Ask& a, const cluster::Json& notes)
{
    // the notes as json() / keep() give them: [{question, option, text}], the ones out of the questions left out
    if (!notes.is_array()) return;
    for (const cluster::Json& n: notes) {
        if (!n.is_object() || !cluster::json_field(n, "text", cluster::Json()).is_string()) continue;
        const std::size_t question = n.value("question", a.questions.size());
        const int option = n.value("option", -1);
        if (question >= a.questions.size() || option < 0 || option >= static_cast<int>(cluster::json_field(a.questions[question], "options", cluster::Json::array()).size())) continue;
        a.notes[question][option] = n["text"].get<std::string>();
    }
}

_cold std::string fill_(cluster::Ask& a, const cluster::Json& fill, const bool apply)
{
    // what the chat fills: {"answers": [{"question": 1, "pick": [labels], "other": text}], "show": N | "review"}, questions from 1, the labels
    // matched whatever their case (one not found: written on Other); in words, and done when apply (never sent: the user sends it)
    std::string said;
    const std::function<void(const std::string&)> add = [&said](const std::string& part) {said += (said.empty() ? "" : " · ") + part;};
    const std::function<std::string(std::string)> lower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
        return cluster::trim(s);
    };
    cluster::Json answers = fill.is_object() ? cluster::json_field(fill, "answers", cluster::Json::array()) : cluster::Json::array();
    if (!answers.is_array()) answers = cluster::Json::array();
    for (const cluster::Json& one: answers) {
        if (!one.is_object() || !one.contains("question") || !one["question"].is_number_integer()) continue;
        const int number = one["question"].get<int>();
        if (number < 1 || static_cast<std::size_t>(number) > a.questions.size()) continue;
        const std::size_t index = static_cast<std::size_t>(number - 1);
        const cluster::Json& q = a.questions[index];
        const cluster::Json options = cluster::json_field(q, "options", cluster::Json::array());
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

_cold void keep_typed_(cluster::Ask& a)
{
    if (a.other.empty()) a.typed.erase(a.index);
    else a.typed[a.index] = a.other;
}

_cold void record_(cluster::Ask& a)
{
    // a multi choice: the answer is the ticked options (and the Other text), recorded at each tick; none ticked: no answer
    const cluster::Json& q = question_at_(a.questions, a.index);
    const cluster::Json options = cluster::json_field(q, "options", cluster::Json::array());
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

} // namespace end
