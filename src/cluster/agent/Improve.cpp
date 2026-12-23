/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 22/12/2026 by @author Tsukini

File Name:
##  @file Improve.cpp

File Description:
##  Improve the prompt being written: what is kept as it is, the answer of the model checked, the rewrites kept
\**************************************************************/

//----------------------------------------------------------------//
/* INCLUDE */

/* utils */
#define _Attribute
#define _Exception
#include <utils/utils.hpp>

/* cluster */
#include "cluster/agent/Improve.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/base/Tools.hpp"

/* std */
#include <algorithm>
#include <cctype>
#include <regex>

/* mask */
_cold static std::string mark_(const std::size_t number)
{
    return "⟦" + std::to_string(number) + "⟧";
}

_cold static bool space_(const char c)
{
    return std::isspace(static_cast<unsigned char>(c)) != 0;
}

_cold static bool atom_at_(const std::string& text, const std::size_t at)
{
    // a chip of the prompt field (a picture, a pasted block): a character of the private planes U+F0000..U+FFFFF
    return at + 4 <= text.size() && static_cast<unsigned char>(text[at]) == 0xF3 && (static_cast<unsigned char>(text[at + 1]) & 0xF0) == 0xB0;
}

_cold static std::size_t word_end_(const std::string& text, const std::size_t at)
{
    // the end of the word from at, the punctuation closing its sentence left out
    std::size_t end = at;
    while (end < text.size() && !space_(text[end]) && text[end] != '`' && !atom_at_(text, end) && text.compare(end, 3, "⟦") != 0)
        ++end;
    while (end > at + 1 && std::string_view(".,;:!?)]}\"'").find(text[end - 1]) != std::string_view::npos)
        --end;
    return end;
}

_cold static bool path_like_(const std::string& word)
{
    // a path, a URL, a file name: never reworded
    static const std::regex file("^[^/]*[A-Za-z0-9_\\-]\\.(c|h|cpp|hpp|py|sh|rs|go|js|ts|java|kt|lua|md|txt|json|toml|yaml|yml|xml|html|css|cmake|cfg|ini|log|csv|pdf|png|jpg|jpeg|svg)$",
        std::regex::icase);
    if (word.size() < 2 || word.size() > 1000) return false;
    if (word.starts_with("~/") || word.starts_with("./") || word.starts_with("../") || word.starts_with("/")) return true;
    if (word.find("://") != std::string::npos) return true;
    const std::size_t slash = word.rfind('/');
    if (slash != std::string::npos && word.find('.', slash) != std::string::npos) return true;
    if (slash != std::string::npos && std::count(word.begin(), word.end(), '/') > 1) return true;
    return std::regex_match(word, file);
}

_cold static std::size_t kept_end_(const std::string& text, const std::size_t at)
{
    // the end of a part kept as it is starting at at; at: none
    static const std::string open = cluster::slash_tag("paste{");
    static const std::string close = cluster::slash_tag("}paste");
    const char c = text[at];
    if (text.compare(at, open.size(), open) == 0) { // pasted inline, between its invisible marks
        const std::size_t found = text.find(close, at + open.size());
        return found == std::string::npos ? text.size() : found + close.size();
    }
    if (atom_at_(text, at)) return at + 4;
    if (text.compare(at, 3, "```") == 0 || text.compare(at, 3, "~~~") == 0) { // a code block, to its end (else all the rest)
        const std::size_t found = text.find(text.substr(at, 3), at + 3);
        return found == std::string::npos ? text.size() : found + 3;
    }
    if (c == '`') {
        const std::size_t found = text.find('`', at + 1);
        const std::size_t line = text.find('\n', at + 1);
        return found != std::string::npos && found < line ? found + 1 : at;
    }
    if (text.compare(at, 6, "[Image") == 0 || text.compare(at, 12, "[Pasted text") == 0) {
        const std::size_t found = text.find(']', at);
        const std::size_t line = text.find('\n', at);
        return found != std::string::npos && found < line ? found + 1 : at;
    }
    if (text.compare(at, 3, "⟦") == 0) return at + 3; // written by the user: never taken for a mark of ours
    if (at > 0 && !space_(text[at - 1]) && std::string_view("([{\"'").find(text[at - 1]) == std::string_view::npos) return at;
    const std::size_t end = word_end_(text, at);
    const char next = at + 1 < text.size() ? text[at + 1] : '\0';
    if (text.compare(at, 2, "::") == 0 && end > at + 2) return end;                              // ::session
    if (c == '#' && std::isalnum(static_cast<unsigned char>(next))) return end;                  // #label
    if (c == '$' && (std::isalnum(static_cast<unsigned char>(next)) || next == '{' || next == '(')) return std::max(end, at + 2); // $category, $VAR
    if (c == '@' && end > at + 1) return end;                                                    // @file
    return path_like_(text.substr(at, end - at)) ? end : at;
}

/* function */
_cold std::string cluster::improve_refusal(const std::string& text)
{
    const std::string trimmed = cluster::trim(text);
    if (trimmed.empty()) return "nothing to improve: the field is empty";
    if (trimmed.size() > cluster::IMPROVE_MAX) return "too long to improve (" + std::to_string(cluster::IMPROVE_MAX / 1000) + "k characters at most)";
    if (cluster::pasted_first(text)) return "";
    if (trimmed.starts_with("!")) return "a shell command (!): never rewritten";
    if (trimmed.starts_with(":")) return "a :command: never rewritten";
    return "";
}

_cold cluster::Masked cluster::improve_mask(const std::string& text)
{
    cluster::Masked out;
    std::size_t at = 0;
    static const std::regex command("^\\s*(\\?|/[A-Za-z][A-Za-z0-9:_\\-]*(?![A-Za-z0-9:_\\-/.])[^\\s]*)\\s*");
    std::smatch head;
    const std::string first = text.substr(0, 400);
    if (!cluster::pasted_first(text) && std::regex_search(first, head, command)) {
        out.head = head[0].str();
        at = out.head.size();
    }
    while (at < text.size()) {
        const std::size_t end = kept_end_(text, at);
        if (end > at) {
            out.parts.push_back(text.substr(at, end - at));
            out.text += mark_(out.parts.size());
            at = end;
        } else {
            out.text += text[at++];
        }
    }
    return out;
}

_cold std::optional<std::string> cluster::improve_unmask(const std::string& answer, const cluster::Masked& masked)
{
    std::string rewrite = cluster::trim(answer);
    // the frame of the request given back with it: taken off
    if (rewrite.starts_with("<<<PROMPT")) rewrite = cluster::trim(rewrite.substr(9));
    if (rewrite.ends_with("PROMPT>>>")) rewrite = cluster::trim(rewrite.substr(0, rewrite.size() - 9));
    if (rewrite.empty()) return std::nullopt;
    // every mark of ours exactly once, no other: checked on the answer before anything is put back (a kept part may hold a ⟦ of its own)
    std::size_t marks = 0;
    for (std::size_t at = rewrite.find("⟦"); at != std::string::npos; at = rewrite.find("⟦", at + 3))
        ++marks;
    if (marks != masked.parts.size()) return std::nullopt;
    std::vector<std::pair<std::size_t, std::size_t>> places; // where each mark is, its part
    for (std::size_t i = 0; i < masked.parts.size(); ++i) {
        const std::size_t found = rewrite.find(mark_(i + 1));
        if (found == std::string::npos) return std::nullopt;
        places.emplace_back(found, i);
    }
    std::sort(places.begin(), places.end(), [](const std::pair<std::size_t, std::size_t>& a, const std::pair<std::size_t, std::size_t>& b) {return a.first > b.first;}); // from the end: the places before hold
    for (const auto &[found, i]: places)
        rewrite.replace(found, mark_(i + 1).size(), masked.parts[i]);
    return masked.head + rewrite;
}

_cold std::optional<cluster::Json> cluster::improve_questions(const std::string& answer)
{
    const std::size_t from = answer.find("<ask>");
    const std::size_t to = answer.find("</ask>");
    if (from == std::string::npos || to == std::string::npos || to < from) return std::nullopt;
    const cluster::Json block = cluster::json_parse(answer.substr(from + 5, to - from - 5), nullptr, false);
    if (block.is_discarded() || !block.is_object() || !block.contains("questions") || !block["questions"].is_array()) return std::nullopt;
    cluster::Json questions = cluster::Json::array();
    for (const cluster::Json& q: block["questions"]) {
        if (!q.is_object() || !q.contains("question") || !q["question"].is_string() || questions.size() >= 3) continue;
        cluster::Json options = cluster::Json::array();
        const cluster::Json given = q.contains("options") && q["options"].is_array() ? q["options"] : cluster::Json::array();
        for (const cluster::Json& o: given) {
            const std::string label = o.is_string() ? o.get<std::string>() : o.is_object() && o.contains("label") && o["label"].is_string() ? o["label"].get<std::string>() : "";
            if (!label.empty() && options.size() < 4) options.push_back({{"label", label}, {"description", ""}});
        }
        if (options.size() < 2) continue;
        const std::string header = q.contains("header") && q["header"].is_string() ? q["header"].get<std::string>() : "Improve";
        questions.push_back({{"question", q["question"]}, {"header", cluster::one_line(header, 12)}, {"options", options}, {"multiSelect", false}});
    }
    if (questions.empty()) return std::nullopt;
    return questions;
}

/* improver */
_cold static cluster::Json job_json_(const cluster::ImproveJob& job)
{
    return {{"id", job.id}, {"session", job.session}, {"state", job.state}, {"before", job.before}, {"after", job.after}, {"note", job.note},
        {"cost", job.cost}, {"translate", job.translate}};
}

_cold std::string cluster::Improver::start(const std::string& text, const std::string& session, const bool translate)
{
    if (this->_manager.replica()) {
        const cluster::Json r = this->_manager.call({{"cmd", "improve"}, {"action", "start"}, {"text", text}, {"session", session}, {"translate", translate}});
        return r.is_object() ? r.value("id", std::string()) : std::string();
    }
    if (const std::string why = cluster::improve_refusal(text); !why.empty())
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, why);
    const cluster::Masked masked = cluster::improve_mask(text);
    std::string id;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        id = "i" + std::to_string(cluster::now()) + "-" + std::to_string(++this->_next);
        this->_jobs.push_back({id, session, text, "", "working", "", "", translate});
        if (this->_jobs.size() > cluster::IMPROVE_KEPT) this->_jobs.pop_front();
        ++this->_version;
    }
    try {
        this->_manager.improveRun(id, masked, session, translate);
    } catch (const utils::exception::IException& e) {
        this->fail(id, e.info());
    }
    return id;
}

_cold void cluster::Improver::asking(const std::string& id)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    for (cluster::ImproveJob& job: this->_jobs)
        if (job.id == id) job.state = "asking";
    ++this->_version;
}

_cold void cluster::Improver::working(const std::string& id)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    for (cluster::ImproveJob& job: this->_jobs)
        if (job.id == id) job.state = "working";
    ++this->_version;
}

_cold void cluster::Improver::done(const std::string& id, const std::string& after, const std::string& cost)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    for (cluster::ImproveJob& job: this->_jobs)
        if (job.id == id) {
            job.state = "done";
            job.after = after;
            job.cost = cost;
        }
    ++this->_version;
}

_cold void cluster::Improver::fail(const std::string& id, const std::string& why)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    for (cluster::ImproveJob& job: this->_jobs)
        if (job.id == id) {
            job.state = "failed";
            job.note = why;
        }
    ++this->_version;
}

_cold cluster::Json cluster::Improver::all(void)
{
    if (this->_manager.replica()) {
        const cluster::Json state = this->_manager.replicaState("improve");
        return state.is_object() ? state : cluster::Json::object();
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    cluster::Json out = cluster::Json::object();
    for (const cluster::ImproveJob& job: this->_jobs)
        out[job.id] = job_json_(job);
    return out;
}

_cold cluster::Json cluster::Improver::json(const std::string& id)
{
    const cluster::Json jobs = this->all();
    return jobs.contains(id) ? jobs[id] : cluster::Json();
}
