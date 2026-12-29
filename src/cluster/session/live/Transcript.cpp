/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Transcript.cpp

File Description:
##  A live session: the entries of its transcript written
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/session/live/SessionShared.hpp"
#include "cluster/tools/ToolManager.hpp"
#include "cluster/session/Embedded.hpp"
#include "cluster/session/Session.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/tools/Plugins.hpp"
#include "cluster/app/Showcase.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Wire.hpp"
#include <sys/epoll.h>
#include <filesystem>
#include <functional>
#include <algorithm>
#include <unistd.h>
#include <signal.h>
#include <fstream>
#include <sstream>
#include <fcntl.h>
#include <cstring>
#include <chrono>
#include <poll.h>
#include <cstdio>
#include <cctype>
#include <random>
#include <regex>
#include <tuple>
#include <array>
#include <cmath>
#include <set>
#include <map>

_cold static std::string todos_(const cluster::Json& input)
{
    // TodoWrite: the list as Claude Code shows it (☐ pending, ◼ in progress, ☒ done)
    std::string out;
    for (const cluster::Json& todo: input.value("todos", cluster::Json::array())) {
        const std::string status = todo.value("status", std::string());
        out += std::string(out.empty() ? "" : "\n") + (status == "completed" ? "☒ " : status == "in_progress" ? "◼ " : "☐ ")
            + todo.value("content", std::string());
    }
    return out;
}

_cold void cluster::Session::tool_(const std::string& id, const std::string& name, const cluster::Json& input)
{
    const std::string summary = cluster::session_detail::tool_summary_(name, input);
    this->_data.tools.push_back({id, name, summary, false, false, cluster::now(), ""});
    if (name == "Agent" || name == "Task") { // a sub-agent made: listed at once (claude tells its task just after)
        cluster::SubAgent& agent = this->agent_(id, "");
        agent.description = input.value("description", std::string());
        agent.type = input.value("subagent_type", std::string("general-purpose"));
        agent.prompt = cluster::session_detail::clip_(input.value("prompt", std::string()), 2000);
        if (input.contains("model") && input["model"].is_string()) agent.model = input["model"].get<std::string>();
        agent.background = input.value("run_in_background", false);
    }
    if (name == "Bash" && input.value("run_in_background", false)) { // a shell in the background: listed at once with its command (its task just after)
        cluster::SubAgent& agent = this->agent_(id, "");
        const std::string command = input.value("command", std::string());
        agent.kind = "shell";
        agent.type = "shell";
        agent.background = true;
        agent.prompt = cluster::session_detail::clip_(command, 2000);
        agent.script = cluster::session_detail::script_of_(command, cluster::expand_home(this->_data.spec.cwd).string());
        agent.description = input.value("description", std::string());
        if (agent.description.empty()) agent.description = cluster::one_line(command, 80);
    }
    if (name == "Read" && input.contains("file_path") && input["file_path"].is_string() && cluster::session_detail::is_picture_(input["file_path"].get<std::string>()))
        this->_data.tools.back().image = input["file_path"].get<std::string>(); // a picture read: shown from the rounds of the turn
    if (this->_data.tools.size() > 200) this->_data.tools.erase(this->_data.tools.begin());
    this->entry_(cluster::EntryKind::Tool, name == "TodoWrite" ? todos_(input) : summary, name);
    this->emit_(cluster::Event::Kind::Tool, cluster::tools_stat_name(name, input)); // the statistics (a skill by its name)
    this->nudge_(name);
    if (name == "TodoWrite") { // its list now (the Tasks session, its panel)
        std::vector<cluster::Todo> before;
        before.swap(this->_data.todos);
        for (const cluster::Json& todo: input.value("todos", cluster::Json::array()))
            if (todo.is_object())
                this->_data.todos.push_back({"", todo.value("content", std::string()), todo.value("status", std::string("pending")), todo.value("activeForm", std::string())});
        for (const cluster::Todo& old: before) // an open item the new list no longer has: told with its reply
            if (old.status != "completed" && std::none_of(this->_data.todos.begin(), this->_data.todos.end(), [&old](const cluster::Todo& now) {return now.content == old.content;}))
                this->_data.todoRemoved.push_back(old.content);
    }
    if (name == "TaskUpdate") { // Claude Code 2: its tasks one by one (TaskCreate: its number in the result)
        const std::string taskId = input.contains("taskId") ? (input["taskId"].is_string() ? input["taskId"].get<std::string>() : input["taskId"].dump(-1, ' ', false, cluster::JSON_LENIENT)) : "";
        const std::string status = input.value("status", std::string());
        for (auto it = this->_data.todos.begin(); it != this->_data.todos.end(); ++it) {
            if (it->id != taskId) continue;
            if (status == "deleted") {
                if (it->status != "completed") this->_data.todoRemoved.push_back(it->content);
                this->_data.todos.erase(it);
                break;
            }
            if (!status.empty()) it->status = status;
            if (input.contains("subject") && input["subject"].is_string()) it->content = input["subject"].get<std::string>();
            if (input.contains("activeForm") && input["activeForm"].is_string()) it->activeForm = input["activeForm"].get<std::string>();
            break;
        }
    }

    // Skills loaded and files modified, for their panels
    if (name == "Skill") {
        const std::string skill = input.value("skill", input.value("command", std::string()));
        if (!skill.empty() && std::find(this->_data.skillsLoaded.begin(), this->_data.skillsLoaded.end(), skill) == this->_data.skillsLoaded.end())
            this->_data.skillsLoaded.push_back(skill);
    }
    static const std::array<const char*, 7> editors = {"Edit", "Write", "MultiEdit", "NotebookEdit", "edit", "write", "patch"};
    if (std::find_if(editors.begin(), editors.end(), [&](const char* e) {return name == e;}) != editors.end()) {
        for (const char* key: {"file_path", "filePath", "notebook_path", "path"}) {
            if (!input.contains(key) || !input[key].is_string()) continue;
            const std::string path = input[key].get<std::string>();
            if (std::find(this->_data.files.begin(), this->_data.files.end(), path) == this->_data.files.end()) this->_data.files.push_back(path);
            break;
        }
    }
}

_cold void cluster::Session::append(const std::vector<cluster::Entry>& entries)
{
    // entries of a transcript from elsewhere (another agent, the session forked), shown and kept in its log
    std::lock_guard<std::mutex> lock(this->_mutex);
    for (const cluster::Entry& entry: entries) {
        this->_data.entries.push_back(entry);
        if (entry.kind != cluster::EntryKind::Display) this->log_(entry, entry.text);
        else this->logDisplay_(cluster::embedded_text(entry.text)); // whole in this log, not a reference to the other one
    }
    this->trim_();
    if (this->_log) this->_log.flush();
    this->touch_();
}

_cold void cluster::Session::log_(const cluster::Entry& entry, const std::string& text)
{
    if (this->_log) this->_log << cluster::Json{{"time", entry.time}, {"kind", static_cast<int>(entry.kind)}, {"text", text}, {"tool", entry.tool}, {"origin", entry.origin}}.dump(-1, ' ', false, cluster::JSON_LENIENT) << "\n";
}

_cold void cluster::Session::logDisplay_(const std::string& text)
{
    // the newest entry (a display) written whole, then its bytes left in the log (kept in memory when the write failed)
    cluster::Entry& entry = this->_data.entries.back();
    std::error_code error;
    this->_log.flush();
    const std::uintmax_t at = std::filesystem::file_size(this->_launch.log, error);
    entry.text = text;
    this->log_(entry, text);
    this->_log.flush();
    if (!error && this->_log) cluster::embedded_slim(entry.text, this->_launch.log, at);
}

static std::int64_t ms_(void)
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

void cluster::Session::step_(const std::string& name)
{
    if (name == this->_data.step) return;
    if (name != "thinking" || this->_data.step != "reading") this->_data.stepDetail.clear(); // the thinking keeps the context told
    const std::int64_t now = ms_();
    if (!this->_data.step.empty() && !(this->_data.step == "tools" && now - this->_data.stepSince < 300)) { // between two tools of a message: left out
        this->_data.steps.emplace_back(this->_data.step, now - this->_data.stepSince);
        if (this->_data.steps.size() > 60) this->_data.steps.erase(this->_data.steps.begin());
    }
    this->_data.step = name;
    this->_data.stepSince = now;
}

void cluster::Session::noVerdict_(const std::string& tool)
{
    // the classifier of the auto mode answered nothing (a failure on its side, not a refusal): one line counted; two in a
    // row: the rest of the turn in manual mode (the tool asked to the user instead of failing again), auto put back after
    ++this->_noVerdict;
    const std::string line = "auto mode: the safety classifier gave no verdict for " + tool + " (a transient failure on its side, retried)";
    if (!this->_data.entries.empty() && this->_data.entries.back().kind == cluster::EntryKind::Error && this->_data.entries.back().text.starts_with(line))
        this->_data.entries.back().text = line + " ×" + std::to_string(this->_noVerdict);
    else
        this->entry_(cluster::EntryKind::Error, line);
    if (this->_noVerdict < 2 || !this->_modeBack.empty() || this->_data.spec.mode != "auto") return;
    this->_modeBack = "auto";
    this->_restoreAfter = this->_data.metrics.turns + 1;
    this->write_({{"type", "control_request"}, {"request_id", "mode-verdict-" + std::to_string(cluster::now())},
        {"request", {{"subtype", "set_permission_mode"}, {"mode", "default"}}}});
    this->entry_(cluster::EntryKind::System, "the classifier of the auto mode does not answer: manual mode for the rest of this turn (its tools asked to "
        "you instead of failing), auto put back after it");
}

void cluster::Session::turnStart_(void)
{
    this->_data.steps.clear();
    this->_data.streamed = 0;
    this->_liveFrom = 0;
    this->_data.thinkingTokens = 0;
    this->_data.step = "model";
    this->_data.stepSince = this->_data.turnSince = ms_();
}

void cluster::Session::estimate_(void)
{
    // the context and the tokens of the turn while it streams: the last ones the API told, plus a guess of what it has not counted yet (the
    // output streamed since, what was put in the context since: ~4 characters a token), replaced as soon as it tells them
    cluster::Metrics& metrics = this->_data.metrics;
    if (!metrics.estimated) this->_contextReal = metrics.contextUsed;
    const std::int64_t streamed = static_cast<std::int64_t>(this->_data.streamed - std::min(this->_data.streamed, this->_liveFrom));
    const std::int64_t output = std::max<std::int64_t>(0, (streamed + 3) / 4 + this->_liveThinking - this->_live.output);
    const std::int64_t added = (this->_addedChars + 3) / 4;
    if (output + added <= 0) return;
    metrics.estimated = true;
    metrics.current = this->_turn;
    cluster::session_detail::add_(metrics.current, this->_live);
    metrics.current.output += output;
    metrics.contextUsed = this->_contextReal + output + added;
    cluster::session_detail::fit_window_(metrics);
}

void cluster::Session::real_(void)
{
    // the API told the tokens: the guess dropped, the next one starts from them
    this->_data.metrics.estimated = false;
    this->_contextReal = this->_data.metrics.contextUsed;
    this->_liveFrom = this->_data.streamed;
    this->_liveThinking = 0;
    this->_addedChars = 0;
}

_cold void cluster::Session::updateDisplay(const std::string& displayId, const std::string& text)
{
    // the last display of this id replaced; the log written again with it (the next start shows it so)
    std::lock_guard<std::mutex> lock(this->_mutex);
    const std::string mark = "\"id\":\"" + displayId + "\"";
    // the same as it is in a line of the log: inside a string of JSON
    const std::string quoted = cluster::Json(mark).dump(-1, ' ', false, cluster::JSON_LENIENT);
    const std::string escaped = quoted.substr(1, quoted.size() - 2);
    const std::string full = cluster::embedded_text(text); // read before its line is replaced
    cluster::Entry* held = nullptr;
    for (auto it = this->_data.entries.rbegin(); it != this->_data.entries.rend(); ++it)
        if (it->kind == cluster::EntryKind::Display && it->text.find(mark) != std::string::npos) {
            it->text = full;
            held = &*it;
            break;
        }
    std::ifstream in(this->_launch.log);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line))
        lines.push_back(line);
    in.close();
    std::size_t found = lines.size();
    for (std::size_t i = lines.size(); i-- > 0;) {
        if (lines[i].find(escaped) == std::string::npos) continue;
        cluster::Json json = cluster::json_parse(lines[i], nullptr, false);
        if (!json.is_object() || json.value("kind", 0) != static_cast<int>(cluster::EntryKind::Display)) continue;
        json["text"] = full;
        lines[i] = json.dump(-1, ' ', false, cluster::JSON_LENIENT);
        found = i;
        break;
    }
    std::string whole;
    std::uint64_t at = 0;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i == found) at = whole.size();
        whole += lines[i] + "\n";
    }
    this->_log.close();
    try {
        cluster::write_text(this->_launch.log, whole); // whole or not at all (a crash here never loses the transcript)
        if (held && found < lines.size()) cluster::embedded_slim(held->text, this->_launch.log, at);
    } catch (const utils::exception::IException& e) {
        cluster::debug("session", this->_data.spec.name + ": its log not written again: " + e.info());
    }
    this->_log.open(this->_launch.log, std::ios::app);
    this->touch_();
}

_cold static std::vector<std::string> files_named_(const std::string& text, const std::string& cwd)
{
    // the files an answer names that exist (made by the agent: pictures, documents, archives, apps...), 6 at most
    static const std::regex named(R"((?:^|[\s`'"(\[])((?:~|\.{1,2})?/?[\w@%+=:,./-]*[\w-]\.(?:png|jpe?g|gif|webp|svg|pdf|zip|tar\.gz|tgz|7z|apk|mp3|wav|ogg|mp4|webm|csv|docx|xlsx|pptx|epub))(?=$|[\s`'")\].,;:!?]))",
        std::regex::icase);
    std::vector<std::string> found;
    for (std::sregex_iterator it(text.begin(), text.end(), named), end; it != end && found.size() < 6; ++it) {
        std::filesystem::path path = cluster::expand_home((*it)[1].str());
        if (path.is_relative()) path = std::filesystem::path(cluster::expand_home(cwd)) / path;
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error)) continue;
        const std::string full = std::filesystem::weakly_canonical(path, error).string();
        if (std::find(found.begin(), found.end(), full) == found.end()) found.push_back(full);
    }
    return found;
}

_cold void cluster::Session::entry_(const cluster::EntryKind kind, const std::string& text, const std::string& tool, const std::string& origin)
{
    if (text.empty() && kind != cluster::EntryKind::Tool) return;
    // a keep-warm wake-up and its answer: kept as they are (the model's context, its cache untouched), drawn as one dim line (origin "warm")
    const bool warm = kind == cluster::EntryKind::User ? text == KEEP_WARM_PROMPT && origin == "wake"
        : this->_data.warming && this->_data.state != cluster::State::Idle && kind != cluster::EntryKind::Error && kind != cluster::EntryKind::Display;
    cluster::Entry entry{kind, text, tool, cluster::now(), warm ? std::string("warm") : origin};
    this->_data.entries.push_back(entry);
    // a real turn (a prompt, a task or a monitor that woke it, a reply): a use (keep_warm_hours), its keep-warm on again by itself after a cool-down
    if ((kind == cluster::EntryKind::User || kind == cluster::EntryKind::Assistant) && !warm) this->_data.spec.usedAt = entry.time;
    if (kind == cluster::EntryKind::Assistant) this->_data.spec.cachedAt = std::max(this->_data.spec.cachedAt, entry.time); // answered: its cache written / read
    if (kind == cluster::EntryKind::Assistant) { // the files it names: their card under it (open, download)
        const std::vector<std::string> files = files_named_(text, this->_data.spec.cwd);
        if (!files.empty()) {
            try {
                const cluster::Json card = cluster::display_prepare({{"type", "file"}, {"paths", files}, {"auto", true}});
                this->entry_(cluster::EntryKind::Display, card.dump(-1, ' ', false, cluster::Json::error_handler_t::replace));
            } catch (const std::exception&) {}
        }
    }
    if (kind == cluster::EntryKind::Display) this->logDisplay_(text);
    else {
        this->log_(entry, text);
        if (this->_log) this->_log.flush();
    }
    this->trim_();
}

_cold void cluster::Session::emit_(const cluster::Event::Kind kind, const std::string& text, const bool error, const bool interrupted, const bool spontaneous)
{
    cluster::session_detail::pending_events_.push_back({kind, this->_data.spec.id, text, error, interrupted, spontaneous, this->_data.warming});
    if (kind == cluster::Event::Kind::TurnDone) {
        cluster::session_detail::pending_events_.back().asked = std::exchange(this->_turnAsked, false);
        cluster::session_detail::pending_events_.back().askedLater = std::any_of(this->_pending.begin(), this->_pending.end(), [](const cluster::Queued& q) {return !q.given && cluster::session_detail::asked_(q);});
    }
}

/* actions */
_cold void cluster::Session::write_(const cluster::Json& message)
{
    if (this->_in == -1) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "session " + this->_data.spec.id + " is not running");
    const std::string line = message.dump(-1, ' ', false, cluster::JSON_LENIENT) + "\n";
    // non-blocking, under the lock: an agent that no longer reads (its stdin full) is waited for 30 s at most, then stopped - half a message
    // can't be taken back, and every interface reading this session would hang on this lock
    const std::int64_t end = cluster::now_ms() + 30000;
    std::size_t written = 0;
    while (written < line.size()) {
        const ssize_t size = ::write(this->_in, line.data() + written, line.size() - written);
        if (size > 0) {
            written += static_cast<std::size_t>(size);
            continue;
        }
        if (size < 0 && errno == EINTR) continue;
        if (size < 0 && errno == EAGAIN && cluster::now_ms() < end) {
            pollfd room{this->_in, POLLOUT, 0};
            (void)::poll(&room, 1, 100);
            continue;
        }
        if (size < 0 && errno == EAGAIN && this->_running > 0) (void)::kill(this->_running, SIGKILL);
        throw utils::exception::ErrorException(utils::exception::InternalCode::Write, "stdin of session " + this->_data.spec.id);
    }
}
