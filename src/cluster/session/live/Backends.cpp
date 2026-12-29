/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Backends.cpp

File Description:
##  A live session: the events of opencode and codex
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/session/live/SessionShared.hpp"
#include "cluster/tools/ToolManager.hpp"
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

namespace cluster::session_detail { // namespace start

_cold bool is_picture_(const std::string& path)
{
    std::string extension = std::filesystem::path(path).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
    return extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".webp" || extension == ".gif";
}

} // namespace end

_cold static std::string picture_in_(const std::string& command, const std::filesystem::path& cwd)
{
    // a screenshot made by a command (gnome-screenshot -f x.png, grim, spectacle -o, import...): the picture it names, when it exists now
    for (const std::string& word: cluster::split(command, ' ')) {
        std::string path = word;
        while (!path.empty() && (path.back() == '\'' || path.back() == '"' || path.back() == ';' || path.back() == ')')) path.pop_back();
        while (!path.empty() && (path.front() == '\'' || path.front() == '"' || path.front() == '(')) path.erase(0, 1);
        if (path.empty() || !cluster::session_detail::is_picture_(path)) continue;
        std::error_code error;
        const std::filesystem::path full = std::filesystem::path(path).is_absolute() ? std::filesystem::path(path) : cwd / path;
        if (std::filesystem::is_regular_file(full, error) && std::filesystem::last_write_time(full, error) + std::chrono::minutes(10) > std::filesystem::file_time_type::clock::now())
            return full.lexically_normal().string();
    }
    return "";
}

_cold void cluster::Session::opencode_(const cluster::Json& event)
{
    const std::string type = event.value("type", std::string());
    const cluster::Json part = event.value("part", cluster::Json::object());

    if (event.contains("sessionID")) this->_data.spec.claudeId = event.value("sessionID", this->_data.spec.claudeId);
    if (type == "text") {
        this->_lastText = part.value("text", std::string());
        this->entry_(cluster::EntryKind::Assistant, this->_lastText);
    } else if (type == "reasoning") {
        this->entry_(cluster::EntryKind::Thinking, part.value("text", std::string()));
    } else if (type == "tool_use") {
        const cluster::Json state = part.value("state", cluster::Json::object());
        const std::string id = part.value("callID", std::string());
        this->tool_(id, part.value("tool", std::string()), state.value("input", cluster::Json::object()));
        const bool error = state.value("status", std::string()) == "error";
        for (cluster::ToolRun& run: this->_data.tools)
            if (run.id == id) {
                run.done = true;
                run.error = error;
            }
        const cluster::Json output = state.value("output", cluster::Json());
        this->entry_(error ? cluster::EntryKind::Error : cluster::EntryKind::ToolResult, cluster::session_detail::clip_(output.is_string() ? output.get<std::string>() : output.dump(-1, ' ', false, cluster::JSON_LENIENT), 6000));
    } else if (type == "step_finish") {
        const cluster::Json tokens = part.value("tokens", cluster::Json::object());
        cluster::Usage usage;
        usage.input = tokens.value("input", std::int64_t{0});
        usage.thinking = tokens.value("reasoning", std::int64_t{0});
        usage.output = tokens.value("output", std::int64_t{0}) + usage.thinking;
        usage.cacheRead = tokens.contains("cache") ? tokens["cache"].value("read", std::int64_t{0}) : 0;
        usage.cacheCreation = tokens.contains("cache") ? tokens["cache"].value("write", std::int64_t{0}) : 0;
        cluster::session_detail::add_(this->_turn, usage);
        this->_data.metrics.current = this->_turn;
        this->_data.metrics.contextUsed = usage.context();
        cluster::session_detail::fit_window_(this->_data.metrics);
        this->real_();
        const double cost = part.value("cost", 0.0);
        if (cost > 0) this->_data.metrics.costKnown = true; // a paid provider of opencode gives its real cost
        if (std::isfinite(this->_data.metrics.cost + cost)) this->_data.metrics.cost += cost; // never infinite: written as null, state.json no longer read
        if (std::isfinite(this->_data.metrics.lastCost + cost)) this->_data.metrics.lastCost += cost;
    } else if (type == "error") {
        const cluster::Json error = event.value("error", cluster::Json::object());
        const std::string message = error.contains("data") ? error["data"].value("message", error.dump(-1, ' ', false, cluster::JSON_LENIENT)) : error.dump(-1, ' ', false, cluster::JSON_LENIENT);
        this->entry_(cluster::EntryKind::Error, message);
    }
}

_cold void cluster::Session::codex_(const cluster::Json& event)
{
    const std::string type = event.value("type", std::string());

    if (type == "thread.started") {
        const std::string thread = event.value("thread_id", this->_data.spec.claudeId);
        // a thread resumed without its total kept (a state of before): read from its rollout, before this turn is in it
        if (!thread.empty() && thread == this->_data.spec.claudeId && thread != this->_codexToldOf)
            if (const std::optional<cluster::CodexReport> report = this->codexReport_(); report && report->total) {
                this->_codexTold = *report->total;
                this->_codexToldOf = thread;
            }
        this->_data.spec.claudeId = thread;
    } else if (type == "item.started" || type == "item.completed") {
        const cluster::Json item = event.value("item", cluster::Json::object());
        const std::string kind = item.value("type", std::string());
        const std::string id = item.value("id", std::string());
        if (kind == "agent_message" && type == "item.completed") {
            this->_lastText = item.value("text", std::string());
            this->entry_(cluster::EntryKind::Assistant, this->_lastText);
        } else if (kind == "reasoning" && type == "item.completed") {
            this->entry_(cluster::EntryKind::Thinking, item.value("text", std::string()));
        } else if (kind == "command_execution") {
            if (type == "item.started") {
                this->tool_(id, "shell", {{"command", item.value("command", std::string())}});
                return;
            }
            const bool error = item.value("exit_code", 0) != 0;
            for (cluster::ToolRun& run: this->_data.tools)
                if (run.id == id) {
                    run.done = true;
                    run.error = error;
                }
            this->entry_(error ? cluster::EntryKind::Error : cluster::EntryKind::ToolResult, cluster::session_detail::clip_(item.value("aggregated_output", std::string()), 6000));
        } else if (kind == "file_change" && type == "item.completed") {
            for (const cluster::Json& change: item.value("changes", cluster::Json::array())) {
                const std::string path = change.value("path", std::string());
                if (std::find(this->_data.files.begin(), this->_data.files.end(), path) == this->_data.files.end()) this->_data.files.push_back(path);
                this->entry_(cluster::EntryKind::Tool, change.value("kind", std::string("edit")) + " " + path, "file_change");
            }
        } else if (kind == "mcp_tool_call" && type == "item.started") {
            this->tool_(id, item.value("server", std::string()) + "." + item.value("tool", std::string()), item.value("arguments", cluster::Json::object()));
        }
    } else if (type == "turn.completed") {
        const cluster::Json usage = event.value("usage", cluster::Json::object());
        cluster::Usage turn;
        turn.input = usage.value("input_tokens", std::int64_t{0});
        turn.cacheRead = usage.value("cached_input_tokens", std::int64_t{0});
        turn.cacheCreation = usage.value("cache_write_input_tokens", std::int64_t{0});
        turn.output = usage.value("output_tokens", std::int64_t{0});
        turn.thinking = usage.value("reasoning_output_tokens", std::int64_t{0});
        // told: the total of the thread, never the turn alone - this turn is what it gained (a total smaller than before: a count started again)
        const std::string& thread = this->_data.spec.claudeId;
        const cluster::Usage told = turn;
        if (const cluster::Usage& before = this->_codexTold; thread == this->_codexToldOf && told.input >= before.input && told.output >= before.output) {
            turn.input -= before.input;
            turn.output -= before.output;
            turn.cacheRead = std::max<std::int64_t>(0, turn.cacheRead - before.cacheRead);
            turn.cacheCreation = std::max<std::int64_t>(0, turn.cacheCreation - before.cacheCreation);
            turn.thinking = std::max<std::int64_t>(0, turn.thinking - before.thinking);
        }
        this->_codexTold = told;
        this->_codexToldOf = thread;
        this->_turn = cluster::session_detail::sent_apart_(turn);
        this->codexRollout_();
    } else if (type == "turn.failed" || type == "error") {
        const cluster::Json error = event.value("error", cluster::Json::object());
        this->entry_(cluster::EntryKind::Error, error.is_object() ? error.value("message", event.dump(-1, ' ', false, cluster::JSON_LENIENT)) : event.value("message", event.dump(-1, ' ', false, cluster::JSON_LENIENT)));
    }
}

_cold std::optional<cluster::CodexReport> cluster::Session::codexReport_(void)
{
    const std::string& thread = this->_data.spec.claudeId;
    if (thread.empty()) return std::nullopt;
    if (std::error_code error; this->_codexRollout.empty() || !std::filesystem::exists(this->_codexRollout, error)) {
        std::string home;
        for (const auto &[name, value]: this->_launch.env)
            if (name == "CODEX_HOME") home = value;
        if (const char* set = std::getenv("CODEX_HOME"); home.empty() && set) home = set;
        this->_codexRollout = cluster::codex_rollout(home.empty() ? cluster::expand_home("~/.codex") : std::filesystem::path(home), thread);
    }
    return cluster::codex_report(cluster::read_end(this->_codexRollout.string(), 256 * 1024));
}

_cold void cluster::Session::codexRollout_(void)
{
    // the usage of a turn is the sum of its requests: what fills the context now, its window and the limits of the ChatGPT plan are
    // in the rollout file Codex writes for the thread
    const std::optional<cluster::CodexReport> report = this->codexReport_();
    if (!report) return;
    cluster::Metrics& metrics = this->_data.metrics;
    if (report->window > 0) metrics.contextWindow = report->window;
    if (report->contextUsed > 0) metrics.contextUsed = report->contextUsed;
    if (report->limit5h >= 0.0) {
        metrics.limit5h = report->limit5h;
        metrics.reset5h = report->reset5h;
    }
    if (report->limit7d >= 0.0) {
        metrics.limit7d = report->limit7d;
        metrics.reset7d = report->reset7d;
    }
    if (report->limit5h < 0.0 && report->limit7d < 0.0) return;
    // as old as the rollout that tells them
    std::error_code error;
    const std::filesystem::file_time_type written = std::filesystem::last_write_time(this->_codexRollout, error);
    if (!error) metrics.limitAt = cluster::now() - std::chrono::duration_cast<std::chrono::seconds>(std::filesystem::file_time_type::clock::now() - written).count();
}

_cold void cluster::Session::picture_(const std::string& id, const cluster::Json& block, const bool error)
{
    // the picture of a tool result (an image block: saved in the data folder; a command that made a screenshot: its file) kept on the call
    for (cluster::ToolRun& run: this->_data.tools) {
        if (run.id != id) continue;
        if (block.contains("content") && block["content"].is_array()) {
            for (const cluster::Json& part: block["content"]) {
                if (part.value("type", std::string()) != "image" || !part.contains("source") || !part["source"].is_object()) continue;
                const cluster::Json& source = part["source"];
                if (source.value("type", std::string()) != "base64" || !source.contains("data") || !source["data"].is_string()) continue;
                const std::string media = source.value("media_type", std::string("image/png"));
                const std::string extension = media == "image/jpeg" ? ".jpg" : media == "image/gif" ? ".gif" : media == "image/webp" ? ".webp" : ".png";
                try {
                    const std::filesystem::path folder = cluster::data_dir() / "pictures";
                    std::filesystem::create_directories(folder);
                    const std::filesystem::path path = folder / (this->_data.spec.id + "-" + std::to_string(cluster::now()) + extension);
                    std::ofstream(path, std::ios::binary) << utils::smanip::codec::Base64Codec().decode(source["data"].get<std::string>());
                    run.image = path.string();
                } catch (const std::exception&) {}
                break;
            }
        }
        if (run.image.empty() && !error && (run.name == "Bash" || run.name == "Shell" || run.name == "shell_command" || run.name == "Execute"))
            run.image = picture_in_(run.summary, this->_data.spec.cwd);
        if (!run.image.empty()) this->entry_(cluster::EntryKind::Tool, "[Image: " + run.image + "]", "picture");
        return;
    }
}
