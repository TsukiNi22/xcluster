/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Agents.cpp

File Description:
##  A live session: its sub-agents and background tasks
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

_cold std::string script_of_(const std::string& command, const std::string& cwd)
{
    // the script a command runs (bash x.sh, python3 tools/y.py, ./run.sh): the first word naming a script that exists (by its
    // extension or its #!), relative to the folder of the session; empty: none (a binary, an inline command)
    static const std::set<std::string> scripts = {".sh", ".bash", ".zsh", ".py", ".js", ".mjs", ".ts", ".rb", ".pl", ".lua", ".php"};
    std::istringstream words(command);
    std::string word;
    for (int n = 0; n < 40 && words >> word; ++n) {
        if (word.size() > 1 && (word.front() == '"' || word.front() == '\'') && word.back() == word.front()) word = word.substr(1, word.size() - 2);
        if (word.empty() || word.front() == '-' || word.find('=') != std::string::npos) continue;
        std::filesystem::path path = cluster::expand_home(word);
        if (path.is_relative()) path = std::filesystem::path(cwd) / path;
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error)) continue;
        if (scripts.contains(cluster::lower(path.extension().string()))) return path.lexically_normal().string();
        std::ifstream in(path, std::ios::binary);
        std::array<char, 2> head{};
        if (in.read(head.data(), 2) && head[0] == '#' && head[1] == '!') return path.lexically_normal().string();
    }
    return std::string();
}

} // namespace end

_cold static std::string task_output_(const std::string& claudeId, const std::string& task)
{
    // a shell in the background whose output file claude did not tell: where Claude Code writes it,
    // <tmp>/claude-<uid>/<its folder>/<its session>/tasks/<task>.output (the file may come a moment later)
    if (claudeId.empty() || task.empty()) return std::string();
    const char* tmp = std::getenv("TMPDIR");
    const std::filesystem::path base = std::filesystem::path(tmp != nullptr && *tmp ? tmp : "/tmp") / ("claude-" + std::to_string(::getuid()));
    std::error_code error;
    for (const std::filesystem::directory_entry& folder: std::filesystem::directory_iterator(base, error))
        if (std::filesystem::is_directory(folder.path() / claudeId / "tasks", error)) return (folder.path() / claudeId / "tasks" / (task + ".output")).string();
    return std::string();
}

static constexpr std::int64_t LATE_WAKE_MS = 8000; // the end of a task never seen starting: a moment for claude to start a turn by itself

/* sub-agents */
_cold static std::string agent_status_(const std::string& status)
{
    // the words of claude for a task: running, done, failed or stopped
    if (status == "completed" || status == "done" || status == "success") return "done";
    if (status == "failed" || status == "error") return "failed";
    if (status == "killed" || status == "stopped" || status == "cancelled" || status == "canceled" || status == "interrupted") return "stopped";
    return "running";
}

_cold cluster::SubAgent& cluster::Session::agent_(const std::string& toolUseId, const std::string& taskId)
{
    // found by its task (sure), else by its call when it has no task yet; a new one: the oldest ended one dropped past 40
    std::vector<cluster::SubAgent>& agents = this->_data.agents;
    if (!taskId.empty())
        for (cluster::SubAgent& agent: agents)
            if (agent.taskId == taskId) {
                if (agent.toolUseId.empty()) agent.toolUseId = toolUseId;
                return agent;
            }
    if (!toolUseId.empty())
        for (cluster::SubAgent& agent: agents)
            if (agent.toolUseId == toolUseId && (agent.taskId.empty() || taskId.empty())) {
                if (agent.taskId.empty()) agent.taskId = taskId;
                return agent;
            }
    if (agents.size() >= 40) {
        const auto ended = std::find_if(agents.begin(), agents.end(), [](const cluster::SubAgent& a) {return a.status != "running";});
        agents.erase(ended != agents.end() ? ended : agents.begin());
    }
    cluster::SubAgent agent;
    agent.taskId = taskId;
    agent.toolUseId = toolUseId;
    agent.effort = this->_data.spec.effort;
    if (const auto above = this->_agentParents.find(toolUseId); above != this->_agentParents.end()) agent.parent = above->second;
    agent.started = cluster::now_ms();
    agents.push_back(std::move(agent));
    return agents.back();
}

_cold void cluster::Session::agentTask_(const std::string& subtype, const cluster::Json& event)
{
    // the tasks of claude: its agents and its shells run in the background (a script, a server: their output file)
    const std::string task = event.value("task_id", cluster::Json()).is_string() ? event["task_id"].get<std::string>() : std::string();
    const std::string call = event.value("tool_use_id", cluster::Json()).is_string() ? event["tool_use_id"].get<std::string>() : std::string();
    if (task.empty()) return;
    // its task id first (it names the task for sure), its call id only for a task not known by its id yet
    auto known = std::find_if(this->_data.agents.begin(), this->_data.agents.end(), [&](const cluster::SubAgent& a) {return a.taskId == task;});
    if (known == this->_data.agents.end())
        known = std::find_if(this->_data.agents.begin(), this->_data.agents.end(), [&](const cluster::SubAgent& a) {return !call.empty() && a.toolUseId == call && a.taskId.empty();});
    const std::string kind = event.value("task_type", std::string());
    const bool agentLike = event.value("subagent_type", cluster::Json()).is_string() || kind.find("agent") != std::string::npos;
    const bool shellLike = kind.find("bash") != std::string::npos || kind.find("shell") != std::string::npos;
    const bool monitor = kind.find("monitor") != std::string::npos
        || std::any_of(this->_data.tools.begin(), this->_data.tools.end(), [&call](const cluster::ToolRun& run) {return run.id == call && run.name == "Monitor";});
    const bool workflow = kind.find("workflow") != std::string::npos;
    // its end, even for a task not seen starting (a kind not known here, a core started since): its callback would be lost with it
    const cluster::Json endPatch = event.value("patch", cluster::Json::object());
    const std::string endStatus = subtype == "task_notification" ? event.value("status", std::string("completed"))
        : subtype == "task_updated" && endPatch.is_object() && endPatch.value("status", cluster::Json()).is_string() ? endPatch["status"].get<std::string>() : std::string();
    const bool ending = !endStatus.empty() && agent_status_(endStatus) != "running";
    if (known == this->_data.agents.end() && !(subtype == "task_started" && (agentLike || shellLike || monitor || workflow)) && !ending) return;
    const bool unseen = known == this->_data.agents.end() && subtype != "task_started";
    cluster::SubAgent& agent = this->agent_(call, task);
    if (unseen) {
        agent.kind = shellLike && !agentLike ? "shell" : "agent";
        agent.type = agent.kind == "shell" ? "shell" : kind;
        agent.background = true;
        if (event.value("summary", cluster::Json()).is_string()) agent.description = cluster::session_detail::clip_(event["summary"].get<std::string>(), 80);
        if (agent.description.empty()) agent.description = task;
    }
    if (subtype == "task_started" && shellLike && !agentLike) {
        agent.kind = "shell";
        agent.type = "shell";
        agent.background = true;
    }
    if (subtype == "task_started" && !agentLike && !shellLike && (monitor || workflow)) { // not a shell, not an agent: its own kind
        agent.kind = monitor ? "shell" : "agent";
        agent.type = monitor ? "monitor" : "workflow";
        agent.background = true;
    }
    if (agent.group.empty() && (monitor || workflow)) agent.group = monitor ? "monitor" : "workflow";
    if (event.value("parent_task_id", cluster::Json()).is_string()) agent.parent = event["parent_task_id"].get<std::string>();
    if (event.value("output_file", cluster::Json()).is_string() && !event["output_file"].get<std::string>().empty()) agent.outputFile = event["output_file"].get<std::string>();
    if (agent.kind == "shell" && agent.outputFile.empty()) agent.outputFile = task_output_(this->_data.spec.claudeId, task); // its last lines shown live
    if (agent.kind == "shell" && agent.prompt.empty() && !call.empty()) // a command put in the background later (not seen as one): its call
        for (const cluster::ToolRun& run: this->_data.tools)
            if (run.id == call && run.name == "Bash") {
                agent.prompt = run.summary;
                agent.script = cluster::session_detail::script_of_(run.summary, cluster::expand_home(this->_data.spec.cwd).string());
            }
    const cluster::Json usage = event.value("usage", cluster::Json::object());
    if (event.value("description", cluster::Json()).is_string() && !event["description"].get<std::string>().empty())
        agent.description = event["description"].get<std::string>();
    if (event.value("subagent_type", cluster::Json()).is_string()) agent.type = event["subagent_type"].get<std::string>();
    if (usage.is_object() && usage.value("total_tokens", cluster::Json()).is_number()) agent.tokens = usage["total_tokens"].get<std::int64_t>();
    if (usage.is_object() && usage.value("tool_uses", cluster::Json()).is_number()) agent.toolUses = usage["tool_uses"].get<int>();
    if (event.value("summary", cluster::Json()).is_string() && !event["summary"].get<std::string>().empty())
        agent.summary = cluster::session_detail::clip_(event["summary"].get<std::string>(), 600);
    if (subtype == "task_started") {
        if (event.value("is_backgrounded", cluster::Json()).is_boolean()) agent.background = event["is_backgrounded"].get<bool>();
        if (agent.prompt.empty() && event.value("prompt", cluster::Json()).is_string()) agent.prompt = cluster::session_detail::clip_(event["prompt"].get<std::string>(), 2000);
        if (agent.label.empty()) agent.label = cluster::command_label(agent.description + "\n" + agent.prompt); // safe | dangerous, once at its start
    } else if (subtype == "task_progress") {
        if (event.value("last_tool_name", cluster::Json()).is_string()) agent.lastTool = event["last_tool_name"].get<std::string>();
    } else if (subtype == "task_updated") {
        const cluster::Json patch = event.value("patch", cluster::Json::object());
        if (patch.value("status", cluster::Json()).is_string()) agent.status = agent_status_(patch["status"].get<std::string>());
        if (patch.value("description", cluster::Json()).is_string()) agent.description = patch["description"].get<std::string>();
        if (patch.value("error", cluster::Json()).is_string()) agent.error = cluster::session_detail::clip_(patch["error"].get<std::string>(), 600);
        if (patch.value("is_backgrounded", cluster::Json()).is_boolean()) agent.background = patch["is_backgrounded"].get<bool>();
    } else if (subtype == "task_notification") {
        agent.status = agent_status_(event.value("status", std::string("completed")));
        if (event.value("reason", cluster::Json()).is_string() && agent.status != "done") agent.error = cluster::session_detail::clip_(event["reason"].get<std::string>(), 600);
    }
    if (agent.status != "running") {
        const bool first = agent.ended == 0; // task_updated then task_notification: told once
        if (first) agent.ended = cluster::now_ms();
        agent.stopping = false;
        if (first) this->agentEnded_(agent, endStatus.empty() ? std::string("completed") : endStatus, unseen || agent.type == "monitor" || agent.type == "workflow");
    }
}

_cold void cluster::Session::agentEnded_(cluster::SubAgent& agent, const std::string& status, const bool unseen)
{
    // (locked) a shell or an agent of the background over. Its output kept for its log (claude removes its file with its session); its end a line of the conversation,
    // whatever the model does with it; then its callback: the session idle (no turn to take it) woken with the notification, like Claude Code does; a turn running (the
    // user's, a keep-warm wake-up) gets it from claude itself, and its end now is that result: told to whoever follows this session, never taken back
    const bool background = agent.background || agent.kind == "shell";
    const std::string told = agent.summary; // what claude says of it, for its prompt: the text of a process never given to the model as words of the user (it reads its file: a tool result)
    if (agent.kind == "shell" && agent.summary.empty() && !agent.outputFile.empty()) agent.summary = cluster::session_detail::clip_(cluster::trim(cluster::clean_utf8(cluster::read_end(agent.outputFile, 1500))), 600);
    if (background) {
        const std::string what = (agent.kind == "shell" ? "background shell \"" : "background agent \"") + cluster::one_line(agent.description, 80) + "\" " + agent.status;
        const std::string why = !agent.error.empty() ? agent.error : agent.summary;
        this->entry_(cluster::EntryKind::System, what + (why.empty() ? std::string() : ": " + cluster::one_line(why, 200)));
    }
    if (!this->persistent() || this->_in == -1) return;
    const bool running = this->_data.state == cluster::State::Working || this->_data.state == cluster::State::Waiting;
    if (running) {
        if (background) {
            this->_prompted = false;
            this->_data.warming = false;
        }
        return;
    }
    if (this->_data.state == cluster::State::Starting) return;
    cluster::Queued wake{"<task-notification>\n<task-id>" + (agent.taskId.empty() ? agent.toolUseId : agent.taskId) + "</task-id>\n<status>" + status + "</status>\n<summary>"
        + (agent.kind == "shell" ? "Background command \"" : "Agent \"") + agent.description + "\" " + agent.status
        + (told.empty() ? std::string() : ": " + told) + "</summary>"
        + (agent.outputFile.empty() ? std::string() : "\n<output-file>" + agent.outputFile + "</output-file>") + "\n</task-notification>", {}, {}};
    wake.at = cluster::now_ms();
    wake.origin = "wake"; // a turn of its own (not asked by a prompt): its end goes to whoever follows the session
    if (unseen) { // never seen starting: a Monitor, for which claude starts its own turn; woken only if it does not (twice would be a turn paid for nothing)
        this->_lateWakes.push_back({wake, cluster::now_ms() + LATE_WAKE_MS, this->_data.metrics.turns});
        return;
    }
    try {
        this->dispatch_(wake);
    } catch (const utils::exception::IException&) { // its stdin full, the agent ending: waits in the queue, never lost with this event
        this->_pending.push_back(wake);
        this->queue_();
    }
}

_cold void cluster::Session::clearRunning_(void)
{
    this->_agentRequests.clear();
    this->_data.metrics.agents.clear();
    this->_data.metrics.earlier.clear();
}

_cold void cluster::Session::agentUsage_(const cluster::Json& message, const std::string& model)
{
    // one message comes once per block with the same id: its last usage is the one of the request
    const std::string id = message.value("id", std::string());
    if (id.empty() || !message.contains("usage")) return;
    this->_agentRequests[id] = {model, cluster::session_detail::usage_of_(message["usage"])};
    std::map<std::string, cluster::Usage> byModel;
    for (const auto &[request, told]: this->_agentRequests)
        cluster::session_detail::add_(byModel[told.first], told.second);
    this->_data.metrics.agents.assign(byModel.begin(), byModel.end());
}

_cold void cluster::Session::agentMessage_(const cluster::Json& event)
{
    // a message of a sub-agent: its model, its words, its tools and their results in its own activity (the last 120)
    cluster::SubAgent& agent = this->agent_(event["parent_tool_use_id"].get<std::string>(), "");
    const cluster::Json& message = event["message"];
    const std::int64_t at = cluster::now();
    const std::function<void(const cluster::EntryKind, const std::string&, const std::string&)> add = [&agent, at](const cluster::EntryKind kind, const std::string& text, const std::string& tool) {
        agent.entries.push_back({kind, text, tool, at, ""});
        if (agent.entries.size() > 120) agent.entries.erase(agent.entries.begin());
    };
    if (message.value("model", cluster::Json()).is_string() && !message["model"].get<std::string>().empty()) agent.model = message["model"].get<std::string>();
    if (event.value("type", std::string()) == "assistant") this->agentUsage_(message, agent.model);
    const cluster::Json content = message.value("content", cluster::Json());
    if (content.is_string()) {
        if (agent.entries.empty()) add(cluster::EntryKind::User, cluster::session_detail::clip_(content.get<std::string>(), 1500), "");
        return;
    }
    if (!content.is_array()) return;
    for (const cluster::Json& block: content) {
        const std::string kind = block.value("type", std::string());
        if (kind == "text" && event.value("type", std::string()) == "assistant") {
            add(cluster::EntryKind::Assistant, cluster::session_detail::clip_(block.value("text", std::string()), 1500), "");
        } else if (kind == "text" && agent.entries.empty()) {
            add(cluster::EntryKind::User, cluster::session_detail::clip_(block.value("text", std::string()), 1500), "");
        } else if (kind == "tool_use") {
            const std::string name = block.value("name", std::string());
            add(cluster::EntryKind::Tool, cluster::session_detail::tool_summary_(name, block.value("input", cluster::Json::object())), name);
            agent.lastTool = name;
            ++agent.toolUses;
            if (this->_agentParents.size() >= 400) this->_agentParents.clear(); // only the recent ones ever start something
            if (name == "Agent" || name == "Task" || name == "Bash" || name == "Monitor" || name == "Workflow") // what it may start: under it
                this->_agentParents[block.value("id", std::string())] = event["parent_tool_use_id"].get<std::string>();
        } else if (kind == "tool_result") {
            std::string text;
            if (block.value("content", cluster::Json()).is_string()) text = block["content"].get<std::string>();
            else if (block.value("content", cluster::Json()).is_array())
                for (const cluster::Json& part: block["content"])
                    text += part.value("text", std::string());
            add(block.value("is_error", false) ? cluster::EntryKind::Error : cluster::EntryKind::ToolResult, cluster::session_detail::clip_(text, 400), "");
        }
    }
}

_cold void cluster::Session::stopAgent(const std::string& task)
{
    // its stop_task: the agent ends, the session goes on (its turn too)
    std::lock_guard<std::mutex> lock(this->_mutex);
    const auto found = std::find_if(this->_data.agents.begin(), this->_data.agents.end(), [&task](const cluster::SubAgent& a) {
        return (!a.taskId.empty() && a.taskId == task) || a.toolUseId == task;
    });
    if (found == this->_data.agents.end())
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no agent '" + task + "' in " + this->_data.spec.name);
    if (found->status != "running") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "this agent already ended");
    if (found->taskId.empty())
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "claude did not tell its task yet (an older claude): stop the turn of the session instead");
    if (this->_in == -1) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, this->_data.spec.name + " is not running");
    this->write_({{"type", "control_request"}, {"request_id", "stop-agent-" + std::to_string(cluster::now_ms())}, {"request", {{"subtype", "stop_task"}, {"task_id", found->taskId}}}});
    found->stopping = true;
    this->touch_();
}

_cold void cluster::Session::taskTool_(const cluster::Json& tool, const std::string& result)
{
    // TaskCreate: "Task #N created successfully: <subject>"; TaskList: "#N [status] <subject>" a line each (the whole list)
    const std::string name = tool.value("name", std::string());
    const cluster::Json input = tool.value("input", cluster::Json::object());
    std::smatch match;
    if (name == "TaskCreate" && std::regex_search(result, match, std::regex(R"(Task #(\d+) created)"))) {
        this->_data.todos.push_back({match[1].str(), input.value("subject", std::string()), "pending", input.value("activeForm", std::string())});
    } else if (name == "TaskList") {
        std::vector<cluster::Todo> list;
        std::istringstream lines(result);
        for (std::string line; std::getline(lines, line);)
            if (std::regex_search(line, match, std::regex(R"(^#(\d+) \[(\w+)\] (.*)$)")))
                list.push_back({match[1].str(), match[3].str(), match[2].str(), ""});
        if (!list.empty()) this->_data.todos = list;
    }
}
