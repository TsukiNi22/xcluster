/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Claude.cpp

File Description:
##  A live session: the events of the claude CLI
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/session/live/SessionShared.hpp"
#include "cluster/session/Attachments.hpp"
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

_cold cluster::Usage usage_of_(const cluster::Json& usage)
{
    cluster::Usage result;
    if (!usage.is_object()) return result;
    result.input = usage.value("input_tokens", std::int64_t{0});
    result.output = usage.value("output_tokens", std::int64_t{0});
    result.cacheRead = usage.value("cache_read_input_tokens", std::int64_t{0});
    result.cacheCreation = usage.value("cache_creation_input_tokens", std::int64_t{0});
    if (usage.contains("cache_creation") && usage["cache_creation"].is_object())
        result.cacheCreation1h = usage["cache_creation"].value("ephemeral_1h_input_tokens", std::int64_t{0});
    if (usage.contains("output_tokens_details") && usage["output_tokens_details"].is_object())
        result.thinking = usage["output_tokens_details"].value("thinking_tokens", std::int64_t{0});
    return result;
}

_cold cluster::Usage sent_apart_(cluster::Usage usage)
{
    // Codex and Qwen Code count the cached tokens in the input too (the OpenAI way): kept apart, like Claude's
    usage.input = std::max<std::int64_t>(0, usage.input - usage.cacheRead - usage.cacheCreation);
    return usage;
}

} // namespace end

// a turn whose answer ended by itself (end_turn, no error of the API): no error, whatever is_error says (the CLI's own note about its last
// message: an error_during_execution of "[ede_diagnostic]" lines only)
_cold static bool ended_(const cluster::Json& event)
{
    const std::function<std::string(const char*)> said = [&event](const char* key) {
        return event.contains(key) && event[key].is_string() ? event[key].get<std::string>() : std::string();
    };
    const std::string subtype = said("subtype");
    if (said("stop_reason") != "end_turn" || (subtype != "success" && subtype != "error_during_execution")) return false;
    if ((event.contains("api_error_status") && !event["api_error_status"].is_null()) || said("result").starts_with("API Error")) return false;
    const cluster::Json errors = event.value("errors", cluster::Json::array());
    return errors.is_array() && std::all_of(errors.begin(), errors.end(), [](const cluster::Json& e) {
        return e.is_string() && e.get<std::string>().starts_with("[ede_diagnostic]");
    });
}

// why a turn failed, in a line: what its retry says
_cold static std::string failure_of_(const cluster::Json& event)
{
    const std::string subtype = event.contains("subtype") && event["subtype"].is_string() ? event["subtype"].get<std::string>() : std::string();
    if (subtype == "error_max_turns") return "the limit of turns reached";
    if (subtype == "error_max_budget_usd") return "the budget limit reached";
    std::string told;
    if (event.contains("errors") && event["errors"].is_array())
        for (const cluster::Json& e: event["errors"])
            if (e.is_string() && !e.get<std::string>().starts_with("[ede_diagnostic]")) told += (told.empty() ? "" : ", ") + e.get<std::string>();
    if (told.empty() && event.contains("result") && event["result"].is_string()) told = event["result"].get<std::string>();
    if (told.empty() && event.contains("api_error_status") && event["api_error_status"].is_number())
        told = "API error " + std::to_string(event["api_error_status"].get<int>());
    return cluster::one_line(told.empty() ? std::string("the agent gave no reason") : told, 160);
}

namespace cluster::session_detail { // namespace start

_cold void fit_window_(cluster::Metrics& metrics)
{
    // the window Claude Code tells (modelUsage.contextWindow) may lag behind what the API accepted (a 1M model told 200k):
    // a request larger than the window shown means the next tier
    if (metrics.contextWindow > 0 && metrics.contextUsed > metrics.contextWindow && metrics.contextWindow <= 200000) metrics.contextWindow = 1000000;
}

} // namespace end

_cold static std::int64_t context_every_(void)
{
    // how often a turn running has its context by part asked again (ms): 15 s, XCLUSTER_CONTEXT_SECONDS for the tests
    static const std::int64_t every = [] {
        const char* seconds = std::getenv("XCLUSTER_CONTEXT_SECONDS");
        try {
            return seconds != nullptr ? std::max<std::int64_t>(0, std::stoll(seconds)) * 1000 : std::int64_t{15000};
        } catch (const std::exception&) {
            return std::int64_t{15000};
        }
    }();
    return every;
}

namespace cluster::session_detail { // namespace start

_cold std::string tool_summary_(const std::string& name, const cluster::Json& input)
{
    // One line describing a tool call: the command, the file, the pattern...; a question of the agent: its questions
    if (!input.is_object()) return "";
    if (name == "AskUserQuestion" && input.contains("questions") && input["questions"].is_array()) {
        std::string questions;
        for (const cluster::Json& q: input["questions"])
            if (q.is_object() && q.contains("question") && q["question"].is_string()) questions += (questions.empty() ? "" : " / ") + q["question"].get<std::string>(); // as an agent wrote it: any shape
        return cluster::one_line(questions, 160);
    }
    for (const char* key: {"command", "file_path", "filePath", "notebook_path", "path", "pattern", "url", "query", "skill", "description", "prompt"})
        if (input.contains(key) && input[key].is_string()) return cluster::one_line(input[key].get<std::string>(), 120);
    return name == "TodoWrite" ? "todo list" : cluster::one_line(input.dump(-1, ' ', false, cluster::JSON_LENIENT), 120);
}

_cold std::string clip_(const std::string& text, const std::size_t max)
{
    // a tool result kept on its lines (the interfaces show the first ones, Ctrl+O all of them)
    std::string out = cluster::head_utf8(text, max);
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
    return out;
}

} // namespace end

_cold void cluster::Session::claude_(const cluster::Json& event)
{
    const std::string type = event.value("type", std::string());
    const std::string subtype = event.value("subtype", std::string());
    cluster::Metrics& metrics = this->_data.metrics;

    if (type == "system" && subtype.starts_with("task_")) {
        this->agentTask_(subtype, event); // a sub-agent of this session: started, going on, ended
        return;
    }
    if ((type == "assistant" || type == "user") && event.contains("message") && event.value("parent_tool_use_id", cluster::Json()).is_string()) {
        this->agentMessage_(event);
        return;
    }
    if (type == "stream_event" && event.value("parent_tool_use_id", cluster::Json()).is_string()) return; // the words of a sub-agent: not the answer of the session
    if (type == "stream_event" || type == "assistant") this->_turnOver = false; // a turn runs (claude starts some by itself)
    if (type == "system" && subtype == "init") {
        this->_data.spec.claudeId = event.value("session_id", this->_data.spec.claudeId);
        this->_data.spec.fork = false; // forked once: the copy goes on under its own id
        this->_data.modelUsed = event.value("model", std::string());
        this->_data.spec.modelSeen = this->_data.modelUsed;
        if (event.contains("permissionMode") && this->_modeBack.empty()) this->_data.spec.mode = event.value("permissionMode", this->_data.spec.mode); // not a switch of a turn
        this->_data.skillsAvailable.clear();
        this->_data.slashCommands.clear(); // the ones of initialize too: told again here
        if (event.contains("slash_commands") && event["slash_commands"].is_array())
            for (const cluster::Json& command: event["slash_commands"])
                if (command.is_string()) this->_data.slashCommands.push_back(command.get<std::string>());
        if (event.contains("skills") && event["skills"].is_array())
            for (const cluster::Json& skill: event["skills"])
                if (skill.is_string()) this->_data.skillsAvailable.push_back(skill.get<std::string>());
        this->_data.mcpServers.clear();
        if (event.contains("mcp_servers") && event["mcp_servers"].is_array())
            for (const cluster::Json& server: event["mcp_servers"])
                if (server.is_object() && server.contains("name") && server["name"].is_string()) this->_data.mcpServers.push_back(server["name"].get<std::string>());
        std::vector<std::string> tools; // the catalog of the tool manager: its MCP tools and skills
        for (const cluster::Json& tool: event.value("tools", cluster::Json::array()))
            if (tool.is_string() && tool.get<std::string>().starts_with("mcp__")) tools.push_back(tool.get<std::string>());
        cluster::tools_catalog_note(tools, this->_data.skillsAvailable);
        if (this->_data.state == cluster::State::Starting) this->_data.state = cluster::State::Idle;
        this->emit_(cluster::Event::Kind::Init);
    } else if (type == "system" && subtype == "bridge_state") {
        const std::string state = event.value("state", std::string());
        if (state != this->_data.bridgeState && (state == "disconnected" || state == "failed" || state == "error"))
            this->entry_(cluster::EntryKind::Error, "Remote Control: " + state);
        else if (state != this->_data.bridgeState && (state == "connected" || state == "ready")) // after its "connecting…": told it works
            this->entry_(cluster::EntryKind::System, "Remote Control: " + state + (this->_data.remoteUrl.empty() ? std::string(" (claude.ai / app)") : " - " + this->_data.remoteUrl));
        this->_data.bridgeState = state;
    } else if (type == "system" && subtype == "compact_boundary") {
        this->entry_(cluster::EntryKind::System, "context compacted");
        const cluster::Json meta = event.value("compact_metadata", cluster::Json::object());
        this->_data.turnCompacted += meta.is_object() ? std::max<std::int64_t>(1, meta.value("pre_tokens", std::int64_t{1})) : 1;
        // its fill shown at once, not after the next turn: what the boundary tells (post_tokens), else what its context answer tells below
        if (const std::int64_t after = meta.is_object() ? meta.value("post_tokens", std::int64_t{0}) : 0; after > 0) {
            this->_data.metrics.contextUsed = after;
            this->_contextReal = after;
            this->_data.spec.held = after;
        }
        this->_compactFresh = true;
        this->askContext_(500); // its parts no longer the ones told: what is left of them
        this->compacted_();
    } else if (type == "system" && subtype == "status") {
        // the request sent / the context being compacted (a null status: only its permission mode told)
        const std::string status = event.contains("status") && event["status"].is_string() ? event["status"].get<std::string>() : "";
        if (status == "requesting") this->step_("requesting");
        else if (status == "compacting") this->step_("compacting");
    } else if (type == "system" && subtype == "thinking_tokens") {
        // the thinking estimated while its text is not sent
        this->step_("thinking");
        this->_data.stepDetail = "~" + cluster::human_tokens(event.value("estimated_tokens", static_cast<std::int64_t>(0))) + " tokens of thinking (its text not sent by the model)";
        this->_liveThinking = std::max(this->_liveThinking, event.value("estimated_tokens", static_cast<std::int64_t>(0)));
        this->estimate_();
    } else if (type == "system" && subtype == "api_retry") {
        // an error of the API: tried again after a delay
        const std::string error = event.value("error", cluster::Json("")).is_string() ? event.value("error", std::string()) : event["error"].dump(-1, ' ', false, cluster::JSON_LENIENT);
        const cluster::Json status = event.value("error_status", cluster::Json());
        this->step_("retry");
        this->_data.stepDetail = "API error" + (status.is_number() ? " " + std::to_string(status.get<int>()) : std::string()) + (error.empty() ? "" : " (" + error + ")")
            + ", attempt " + std::to_string(event.value("attempt", 0)) + "/" + std::to_string(event.value("max_retries", 0)) + ", again in "
            + std::to_string(event.value("retry_delay_ms", 0) / 1000) + " s";
    } else if (type == "system" && subtype == "model_fallback") {
        this->entry_(cluster::EntryKind::System, "model fallback: " + event.value("original_model", std::string()) + " → " + event.value("fallback_model", std::string())
            + (event.value("content", std::string()).empty() ? "" : " (" + cluster::one_line(event.value("content", std::string()), 160) + ")"));
    } else if (type == "system" && subtype == "hook_started" && this->_data.state == cluster::State::Working) {
        this->step_("hook");
        this->_data.stepDetail = event.value("hook_name", std::string());
    } else if (type == "system" && subtype == "hook_response" && this->_data.step == "hook") {
        this->step_("model");
    } else if (type == "stream_event" && event.contains("event")) {
        const cluster::Json& e = event["event"];
        const std::string kind = e.value("type", std::string());
        if (kind == "message_start" && e.contains("message")) {
            this->seenModel_(e["message"].value("model", std::string())); // a model changed mid-turn: from this request on
            this->_live = cluster::session_detail::usage_of_(e["message"].value("usage", cluster::Json::object()));
            metrics.contextUsed = this->_live.context();
            cluster::session_detail::fit_window_(metrics);
            this->real_(); // the request read: what it was given counted
            this->askContext_(context_every_()); // a long turn: what fills its context told again as it grows, not only at its end
            // the model has the request: it reads it (and thinks, its text maybe not sent) before its first words
            const std::int64_t context = this->_live.context();
            this->step_("reading");
            if (context > 0)
                this->_data.stepDetail = cluster::human_tokens(context) + " tokens of context" + (this->_live.cacheRead > 0 ? " (" + std::to_string(this->_live.cacheRead * 100 / context)
                    + " % cached)" : std::string());
        } else if (kind == "message_delta" && e.contains("usage")) {
            const cluster::Usage delta = cluster::session_detail::usage_of_(e["usage"]);
            this->_live.output = delta.output;
            if (delta.input + delta.cacheRead + delta.cacheCreation > 0) {
                this->_live.input = delta.input;
                this->_live.cacheRead = delta.cacheRead;
                this->_live.cacheCreation = delta.cacheCreation;
            }
            metrics.contextUsed = this->_live.context();
            cluster::session_detail::fit_window_(metrics);
            this->real_(); // its output counted
        } else if (kind == "message_stop") {
            cluster::session_detail::add_(this->_turn, this->_live);
            this->_live = {};
            const bool running = std::any_of(this->_data.tools.begin(), this->_data.tools.end(), [](const cluster::ToolRun& t) {return !t.done;});
            this->step_(running ? "tools" : "model");
        } else if (kind == "content_block_start" && e.contains("content_block")) {
            // the step of the turn: thinking, writing, a tool being written
            const cluster::Json& block = e["content_block"];
            const std::string block_type = block.value("type", std::string());
            if (block_type == "thinking" || block_type == "redacted_thinking") this->step_("thinking");
            else if (block_type == "text") this->step_("writing");
            else if (block_type == "tool_use" || block_type == "server_tool_use") this->step_(block.value("name", std::string("tool")));
        } else if (kind == "content_block_delta" && e.contains("delta") && e["delta"].value("type", std::string()) == "text_delta") {
            this->_data.partial += e["delta"].value("text", std::string());
            this->_data.streamed += e["delta"].value("text", std::string()).size();
        } else if (kind == "content_block_delta" && e.contains("delta") && e["delta"].value("type", std::string()) == "thinking_delta") {
            this->_data.thinking += e["delta"].value("thinking", std::string());
            this->_data.streamed += e["delta"].value("thinking", std::string()).size();
        } else if (kind == "content_block_delta" && e.contains("delta") && e["delta"].value("type", std::string()) == "input_json_delta") {
            this->_data.streamed += e["delta"].value("partial_json", std::string()).size();
        }
        if (kind == "message_delta" && e.contains("usage") && e["usage"].contains("output_tokens_details"))
            this->_data.thinkingTokens += e["usage"]["output_tokens_details"].value("thinking_tokens", static_cast<std::int64_t>(0));
        metrics.current = this->_turn;
        cluster::session_detail::add_(metrics.current, this->_live);
        this->estimate_();
    } else if (type == "assistant" && event.contains("message")) {
        if (!event.value("parent_tool_use_id", cluster::Json()).is_null()) return; // inside a sub-agent
        this->_data.spec.cachedAt = cluster::now(); // a request of the agent: its cache written / read now
        if (const std::int64_t held = cluster::session_detail::usage_of_(event["message"].value("usage", cluster::Json::object())).context(); held > 0) this->_data.spec.held = held;
        this->seenModel_(event["message"].value("model", std::string()));
        if (const int ttl = cluster::cache_ttl_seen(event["message"].value("usage", cluster::Json::object())); ttl > 0) this->_data.spec.cacheTtl = ttl; // keep_warm_ttl auto
        if (event.contains("uuid") && event["uuid"].is_string()) this->_data.spec.leaf = event["uuid"].get<std::string>();
        for (const cluster::Json& block: event["message"].value("content", cluster::Json::array())) {
            const std::string kind = block.value("type", std::string());
            if (kind == "text") {
                this->_lastText = block.value("text", std::string());
                this->entry_(cluster::EntryKind::Assistant, this->_lastText);
                this->_data.partial.clear();
            } else if (kind == "thinking") {
                this->entry_(cluster::EntryKind::Thinking, block.value("thinking", std::string()));
                this->_data.thinking.clear();
            } else if (kind == "tool_use") {
                if (const std::string name = block.value("name", std::string()); name == "ScheduleWakeup" || name == "CronCreate") this->_timers = true;
                this->tool_(block.value("id", std::string()), block.value("name", std::string()), block.value("input", cluster::Json::object()));
                this->delegateWork_(block.value("name", std::string()), block.value("input", cluster::Json::object()));
                this->step_("tools");
                this->giveQueued_(); // its next step: after this tool
                if (this->_inputs.size() > 200) this->_inputs.erase(this->_inputs.begin());
                this->_inputs[block.value("id", std::string())] = {{"name", block.value("name", std::string())}, {"input", block.value("input", cluster::Json::object())}};
            }
        }
        // idle until now: a turn no prompt of ours started (a Monitor, a background task): real, told, never taken for the wake-up before it
        if (this->persistent() && this->_data.state == cluster::State::Idle) this->_data.warming = false;
        if (this->persistent() && this->_data.state != cluster::State::Waiting) this->_data.state = cluster::State::Working;
        // per-turn drivers (qwen) don't stream: the usage of the message is the one of the turn so far
        if (!this->persistent()) {
            const cluster::Usage told = cluster::session_detail::usage_of_(event["message"].value("usage", cluster::Json::object()));
            cluster::session_detail::add_(this->_turn, this->_launch.backend.provider.driver == "qwen" ? cluster::session_detail::sent_apart_(told) : told);
            metrics.current = this->_turn;
        }
    } else if (type == "user" && event.contains("message")) {
        if (event.contains("uuid") && event["uuid"].is_string() && event.value("parent_tool_use_id", cluster::Json()).is_null())
            this->_data.spec.leaf = event["uuid"].get<std::string>();
        const cluster::Json content = event["message"].value("content", cluster::Json());
        // the replay of a prompt: written here (its uuid known: already shown) or sent from claude.ai (Remote Control)
        const std::string uuid = event.value("uuid", std::string());
        if (event.value("isReplay", false) && this->_sent.erase(uuid) > 0) return;
        if (event.value("isReplay", false) && event.value("parent_tool_use_id", cluster::Json()).is_null() && !event.value("isSynthetic", false)
            && !event.value("isMeta", false)) {
            std::string text;
            if (content.is_string()) text = content.get<std::string>();
            else if (content.is_array())
                for (const cluster::Json& block: content)
                    if (block.value("type", std::string()) == "text") text += block.value("text", std::string());
            const bool tool = content.is_array() && std::any_of(content.begin(), content.end(), [](const cluster::Json& b) {return b.value("type", std::string()) == "tool_result";});
            if (!tool && !cluster::trim(text).empty() && !cluster::trim(text).starts_with("<") && text.find("[Request interrupted") == std::string::npos) {
                text = cluster::attach_strip(text); // sent from here to claude.ai and back: the line of the pictures is not said
                this->entry_(cluster::EntryKind::User, text);
                this->_data.state = cluster::State::Working;
                this->_turnOver = false;
                this->_data.warming = false; // a real prompt, even during a wake-up: told
                this->_turn = {};
                this->turnStart_();
                this->_prompted = true;
                this->emit_(cluster::Event::Kind::Prompt, text); // the history of the prompts too
            }
            return;
        }
        if (!content.is_array()) return;
        for (const cluster::Json& block: content) {
            if (block.value("type", std::string()) != "tool_result") continue;
            const std::string id = block.value("tool_use_id", std::string());
            const bool error = block.value("is_error", false);
            for (cluster::ToolRun& run: this->_data.tools)
                if (run.id == id) {
                    run.done = true;
                    run.error = error;
                }
            for (cluster::SubAgent& agent: this->_data.agents) // its Agent call answered: the agent done (one in the background goes on)
                if (agent.toolUseId == id && agent.status == "running" && (!agent.background || error)) {
                    agent.status = error ? "failed" : "done";
                    agent.ended = cluster::now_ms();
                    agent.stopping = false;
                }
            if (std::none_of(this->_data.tools.begin(), this->_data.tools.end(), [](const cluster::ToolRun& t) {return !t.done;}) && this->_data.step == "tools")
                this->step_("model");
            std::string text;
            if (block.contains("content") && block["content"].is_string()) text = block["content"].get<std::string>();
            else if (block.contains("content") && block["content"].is_array())
                for (const cluster::Json& part: block["content"])
                    text += part.value("text", std::string());
            this->picture_(id, block, error);
            { // the tokens it brings to the context (the statistics): ~4 characters a token, a picture ~1600
                std::int64_t pictures = 0;
                if (block.contains("content") && block["content"].is_array())
                    for (const cluster::Json& part: block["content"])
                        if (part.is_object() && part.value("type", std::string()) == "image") ++pictures;
                const std::string tool = this->_inputs.contains(id) ? this->_inputs[id].value("name", std::string("?")) : std::string("?");
                this->_data.turnTools[tool] += static_cast<std::int64_t>(text.size() + 3) / 4 + pictures * 1600;
                this->_addedChars += static_cast<std::int64_t>(text.size()) + pictures * 1600 * 4; // in the context of the next request: guessed until it is read
                this->estimate_();
            }
            if (error && text.find("auto mode classifier gave no verdict") != std::string::npos) {
                this->noVerdict_(this->_inputs.contains(id) ? this->_inputs[id].value("name", std::string("a tool")) : std::string("a tool"));
                continue;
            }
            if (!error) this->_noVerdict = 0;
            if (error && this->_interrupted && text.starts_with("The user doesn't want to proceed with this tool use")) { // the user's interrupt, not a refusal
                this->entry_(cluster::EntryKind::System, "⏹ stopped by the user's interrupt (a message sent, Ctrl+C): not a refusal of the tool; it may have run in part");
                this->_interruptNote = true;
                continue;
            }
            this->entry_(error ? cluster::EntryKind::Error : cluster::EntryKind::ToolResult, cluster::session_detail::clip_(text, 6000));
            if (!error && this->_inputs.contains(id)) this->taskTool_(this->_inputs[id], text); // its todo list (TaskCreate, TaskList)
            if (error && text.find("denied by a built-in Claude Code safety check") != std::string::npos && this->_inputs.contains(id)) {
                // a mode that never asks (auto, dontAsk): the safety check denied it at once; asked here instead, allowed it runs again
                const cluster::Json& tool = this->_inputs[id];
                cluster::Permission permission;
                permission.requestId = "safety-" + id;
                permission.tool = tool.value("name", std::string());
                permission.input = tool.value("input", cluster::Json::object());
                permission.description = "stopped by the safety check of Claude Code: " + cluster::session_detail::tool_summary_(permission.tool, permission.input);
                const std::size_t flagged = text.find("What was flagged:");
                permission.reason = flagged == std::string::npos ? "only a person may approve it" : cluster::one_line(text.substr(flagged + 17), 240);
                permission.time = cluster::now();
                permission.safety = true;
                this->_data.permissions.push_back(permission);
                this->emit_(cluster::Event::Kind::Permission, permission.tool + ": " + cluster::one_line(permission.description, 120));
            }
            this->_inputs.erase(id);
        }
    } else if (type == "control_request" && event.contains("request")) {
        const cluster::Json& request = event["request"];
        if (request.value("subtype", std::string()) != "can_use_tool") return;
        cluster::Permission permission;
        permission.requestId = event.value("request_id", std::string());
        permission.tool = request.value("tool_name", std::string());
        permission.description = request.value("description", cluster::session_detail::tool_summary_(permission.tool, request.value("input", cluster::Json::object())));
        permission.input = request.value("input", cluster::Json::object());
        permission.suggestions = request.value("permission_suggestions", cluster::Json::array());
        permission.reason = request.value("decision_reason", std::string());
        if (request.value("agent_id", cluster::Json()).is_string()) permission.agent = request["agent_id"].get<std::string>();
        permission.time = cluster::now();
        if (!this->_approved.empty() && permission.input.dump(-1, ' ', false, cluster::JSON_LENIENT) == this->_approved) {
            this->write_({{"type", "control_response"}, {"response", {{"subtype", "success"}, {"request_id", permission.requestId},
                {"response", {{"behavior", "allow"}, {"updatedInput", permission.input}}}}}});
            this->entry_(cluster::EntryKind::System, "allowed " + permission.tool + " (the user allowed it after the safety check)");
            this->_approved.clear();
            return;
        }
        this->_data.permissions.push_back(permission);
        this->_data.state = cluster::State::Waiting;
        this->_turnOver = false;
        this->emit_(cluster::Event::Kind::Permission, permission.tool + ": " + cluster::one_line(permission.description, 120));
    } else if (type == "control_response" && event.contains("response")) {
        const cluster::Json& response = event["response"];
        // the models of this account, told at the start: the ones the pickers offer (Anthropic itself only)
        if (response.value("request_id", std::string()).starts_with("init-") && this->_launch.backend.provider.baseUrl.empty()
            && response.contains("response") && response["response"].is_object() && response["response"].contains("models"))
            cluster::models_learn(response["response"]["models"]);
        if (response.value("request_id", std::string()).starts_with("int-")) this->_interruptAcked = true;
        if (response.value("request_id", std::string()).starts_with("stop-agent-") && response.value("subtype", std::string()) == "error") {
            for (cluster::SubAgent& agent: this->_data.agents)
                agent.stopping = false;
            this->_data.warning = "the agent was not stopped: " + cluster::one_line(response.value("error", std::string("refused by claude")), 160);
            this->_data.warningAt = cluster::now();
        }
        if (const std::string id = response.value("request_id", std::string()); id.starts_with("live-model-") && this->_liveAsked.contains(id)) {
            const cluster::Json asked = this->_liveAsked[id];
            this->_liveAsked.erase(id);
            if (response.value("subtype", std::string()) != "error") {
                this->entry_(cluster::EntryKind::System, "model " + asked.value("model", std::string()) + " (the same agent, from its next request: nothing sent again)");
            } else { // an older claude, a model it refuses: back to the one it runs, a new agent on it instead (at the end of its turn)
                this->_data.spec.model = asked.value("before_model", std::string());
                this->_data.spec.backend = asked.value("before_backend", std::string());
                this->_launch.backend.model = asked.value("before_launch", std::string());
                this->_launch.spec.model = this->_data.spec.model;
                this->_launch.spec.backend = this->_data.spec.backend;
                this->_liveFailed.push_back({{"model", asked.value("model", std::string())}, {"backend", asked.value("backend", std::string())},
                    {"error", cluster::one_line(response.value("error", std::string("refused")), 160)}});
            }
            this->touch_();
            return;
        }
        if (response.value("request_id", std::string()).starts_with("ctx-")) {
            // its context by part: a claude without it (older) never asked again, never an error shown
            if (response.value("subtype", std::string()) == "error" || !response.contains("response") || !response["response"].is_object()) {
                this->_contextAsked = -1;
                return;
            }
            const cluster::Json& answer = response["response"];
            cluster::ContextUsage usage;
            for (const cluster::Json& part: answer.value("categories", cluster::Json::array()))
                if (part.is_object())
                    usage.parts.push_back({part.value("id", std::string()), part.value("name", std::string()), part.value("tokens", std::int64_t{0}), part.value("kind", std::string())});
            usage.total = answer.value("totalTokens", std::int64_t{0});
            usage.window = answer.value("maxTokens", std::int64_t{0});
            usage.threshold = answer.value("isAutoCompactEnabled", true) ? answer.value("autoCompactThreshold", std::int64_t{0}) : 0;
            const cluster::Json messages = answer.value("messageBreakdown", cluster::Json::object());
            if (messages.is_object())
                usage.messages = {{"tool calls", messages.value("toolCallTokens", std::int64_t{0})}, {"tool results", messages.value("toolResultTokens", std::int64_t{0})},
                    {"attachments", messages.value("attachmentTokens", std::int64_t{0})}, {"assistant", messages.value("assistantMessageTokens", std::int64_t{0})},
                    {"user", messages.value("userMessageTokens", std::int64_t{0})}};
            usage.at = cluster::now();
            this->_data.context = std::move(usage);
            if (this->_data.context.total > 0) this->_data.spec.held = this->_data.context.total;
            if (this->_data.context.window > 0) this->_data.metrics.contextWindow = this->_data.context.window; // the real one (settings, its variable)
            if (this->_compactFresh && this->_data.context.total > 0) { // just compacted: its fill is this total until the next turn tells it
                this->_data.metrics.contextUsed = this->_data.context.total;
                this->_contextReal = this->_data.context.total;
                this->_data.metrics.estimated = false;
            }
            this->_compactFresh = false;
            this->touch_();
            return;
        }
        if (response.value("request_id", std::string()).starts_with("init-")) {
            // its commands and skills (the user's, its plugins'), with their description: completed from the start
            const cluster::Json answer = response.value("response", cluster::Json::object());
            if (answer.contains("commands") && answer["commands"].is_array()) {
                for (const cluster::Json& command: answer["commands"]) {
                    const std::string name = command.value("name", std::string());
                    if (name.empty()) continue;
                    if (std::find(this->_data.slashCommands.begin(), this->_data.slashCommands.end(), name) == this->_data.slashCommands.end())
                        this->_data.slashCommands.push_back(name);
                    this->_data.commandHelp[name] = cluster::one_line(command.value("description", std::string()), 140);
                }
            }
            if (response.value("subtype", std::string()) != "error") this->emit_(cluster::Event::Kind::Init);
            this->askContext_(0);
            return;
        }
        if (response.value("subtype", std::string()) == "error") {
            this->entry_(cluster::EntryKind::Error, response.value("error", std::string("request refused by the agent")));
            if (response.value("request_id", std::string()).starts_with("rc-on-")) this->_launch.remoteName.clear();
        } else if (response.contains("response") && response["response"].is_object() && response["response"].contains("session_url")) {
            this->_data.remoteUrl = response["response"].value("session_url", std::string());
            this->entry_(cluster::EntryKind::System, "Remote Control on: " + this->_data.remoteUrl);
        } else if (response.contains("response") && response["response"].is_object() && response["response"].contains("mode")) {
            // xcluster's own switch for one turn (a safety check approved, a classifier without verdict): the session keeps its mode (saved, shown)
            const std::string request = response.value("request_id", std::string());
            const std::string told = response["response"].value("mode", this->_data.spec.mode);
            if (request.starts_with("mode-ask-") || request.starts_with("mode-verdict-"))
                this->entry_(cluster::EntryKind::System, "permission mode: " + told + " for this turn only (the session stays " + this->_data.spec.mode + ")");
            else {
                this->_data.spec.mode = told;
                this->entry_(cluster::EntryKind::System, "permission mode: " + this->_data.spec.mode);
            }
        }
    } else if (type == "control_cancel_request") {
        const std::string id = event.value("request_id", std::string());
        const std::size_t before = this->_data.permissions.size();
        std::erase_if(this->_data.permissions, [&](const cluster::Permission& p) {return p.requestId == id;});
        if (this->_data.permissions.size() != before) this->entry_(cluster::EntryKind::System, "permission request cancelled by the agent");
        this->unblock_();
    } else if (type == "rate_limit_event" && event.contains("rate_limit_info")) {
        const cluster::Json windows = event["rate_limit_info"].value("unifiedWindows", cluster::Json::object());
        // utilization 0..1 and the reset (unix seconds, or milliseconds) when it is told
        const std::function<std::int64_t(const cluster::Json&)> reset = [](const cluster::Json& window) -> std::int64_t {
            for (const char* key: {"resets_at", "resetsAt", "reset_at"}) {
                if (!window.contains(key) || !window[key].is_number()) continue;
                const std::int64_t value = window[key].get<std::int64_t>();
                return value > 100000000000 ? value / 1000 : value;
            }
            return 0;
        };
        if (windows.contains("five_hour") || windows.contains("seven_day")) metrics.limitAt = cluster::now();
        if (windows.contains("five_hour")) {
            metrics.limit5h = windows["five_hour"].value("utilization", -1.0);
            if (const std::int64_t at = reset(windows["five_hour"]); at > 0) metrics.reset5h = at;
        }
        if (windows.contains("seven_day")) {
            metrics.limit7d = windows["seven_day"].value("utilization", -1.0);
            if (const std::int64_t at = reset(windows["seven_day"]); at > 0) metrics.reset7d = at;
        }
    } else if (type == "result") {
        const cluster::Usage told = cluster::session_detail::usage_of_(event.value("usage", cluster::Json::object()));
        const cluster::Usage usage = this->_launch.backend.provider.driver == "qwen" ? cluster::session_detail::sent_apart_(told) : told;
        metrics.last = usage.total() > 0 ? usage : this->_turn;
        if (this->persistent()) cluster::session_detail::add_(metrics.total, metrics.last);
        else this->_turn = metrics.last; // added to the total at the end of the process
        metrics.current = this->persistent() ? cluster::Usage{} : metrics.last; // still counted until then: no step back
        metrics.agentsLast = metrics.agents;
        this->clearRunning_();
        this->_turn = this->persistent() ? cluster::Usage{} : this->_turn;
        this->_live = {};
        if (metrics.estimated) metrics.contextUsed = this->_contextReal; // a turn stopped while it streamed: back to what the API told
        this->real_();
        metrics.turns += this->persistent() ? 1 : 0;
        this->step_("");
        this->_noVerdict = 0;
        if (!this->_modeBack.empty() && metrics.turns >= this->_restoreAfter) {
            // the command allowed after the safety check ran (or was not asked again): its mode back
            this->write_({{"type", "control_request"}, {"request_id", "mode-back-" + std::to_string(cluster::now())},
                {"request", {{"subtype", "set_permission_mode"}, {"mode", this->_modeBack}}}});
            this->_modeBack.clear();
            this->_approved.clear();
        }
        // total_cost_usd is cumulative over the life of the process (a restart begins again at 0)
        const double billed = event.value("total_cost_usd", 0.0);
        const double cost = std::isfinite(billed) ? billed : this->_processCost;
        if (this->_baseline < 0.0) {
            const std::string& model = this->_data.modelUsed.empty() ? this->_launch.backend.model : this->_data.modelUsed;
            this->_baseline = cluster::resumed_baseline(cost, this->_toldBefore, cluster::cost_of(cluster::Config{}, model, metrics.last).value_or(-1.0));
            this->_processCost = this->_baseline;
        }
        metrics.lastCost = std::max(0.0, cost - this->_processCost);
        this->_processCost = cost;
        this->_told = cost;
        this->_toldOf = this->_data.spec.claudeId;
        if (std::isfinite(this->_costBase + cost - this->_baseline)) metrics.cost = this->_costBase + std::max(0.0, cost - this->_baseline); // never infinite: written as null, state.json no longer read
        if (event.contains("modelUsage") && event["modelUsage"].is_object())
            for (const auto &[model, data]: event["modelUsage"].items()) // the window of the model, unless claude told the one it uses (its settings)
                if (!event["modelUsage"].contains(this->_data.modelUsed) || model == this->_data.modelUsed) // several in the turn: the one in use
                    metrics.contextWindow = this->_data.context.window > 0 ? this->_data.context.window : std::max<std::int64_t>(data.value("contextWindow", std::int64_t{0}), 1000);
        bool interrupted = std::exchange(this->_interrupted, false); // its end is not an error
        // it ended by itself as the interrupt reached it: nothing was cut, nothing to set right
        if (interrupted && subtype == "success" && !event.value("is_error", false) && event.contains("stop_reason") && event["stop_reason"] == "end_turn") {
            interrupted = false;
            this->noteTaken_();
        }
        this->_interruptAfterCompaction = false;
        if (!interrupted && !event.value("is_error", false)) this->_stallRecovered = false;
        const bool error = event.value("is_error", false) && !interrupted && !ended_(event);
        const bool toldResult = event.contains("result") && event["result"].is_string();
        const std::string failure = error ? failure_of_(event) : std::string();
        std::string text = toldResult ? event["result"].get<std::string>() : this->_lastText;
        if (event.value("is_error", false) && !interrupted) // what made the CLI flag it, for the next time
            cluster::debug("session", this->_data.spec.id + (error ? " turn failed: " : " turn ended by itself, flagged by the agent: ") + "subtype=" + subtype + " stop_reason="
                + event.value("stop_reason", cluster::Json()).dump() + " errors=" + event.value("errors", cluster::Json::array()).dump(-1, ' ', false, cluster::JSON_LENIENT));
        if (error) {
            this->entry_(cluster::EntryKind::Error, toldResult && !text.empty() ? text : failure); // never the last answer drawn again in red
            if (!toldResult) text = failure + (text.empty() ? "" : "\n" + text);
        }
        this->_data.partial.clear();
        if (this->persistent()) {
            this->_turnOver = true;
            this->_cutAfterCompaction = false; // its turn over: the queue goes out below
            this->_interruptAt = this->_interruptDue = 0;
            // an interrupted turn answers nothing it asked any more (claude dropped its question / permission): never Waiting on it
            if (interrupted && std::erase_if(this->_data.permissions, [](const cluster::Permission& p) {return !p.safety && !p.later;}) > 0)
                this->entry_(cluster::EntryKind::System, "permission request cancelled by the interrupt");
            // a stop of the safety check or a popup of xcluster itself shown to the user is no request claude waits for: the turn is over
            const bool asked = std::any_of(this->_data.permissions.begin(), this->_data.permissions.end(), [](const cluster::Permission& p) {return !p.safety && !p.core() && !p.later;});
            this->_data.state = asked ? cluster::State::Waiting : cluster::State::Idle;
            this->_data.stopped = error || interrupted; // to continue (Continue / F4)
            this->_data.failure = failure;
            if (!std::exchange(this->_turnDispatched, false)) { // started by claude itself (its background done, a monitor)
                this->_data.turnOrigin = "agent";
                this->_data.turnTools.clear();
            }
            this->emit_(cluster::Event::Kind::TurnDone, text, error, interrupted, !std::exchange(this->_prompted, false));
            this->askContext_(500); // what fills its context now, the last answer counted
            if (std::erase_if(this->_pending, [](const cluster::Queued& q) {return q.given;}) > 0) this->queue_(); // given: claude has them
            this->_idleAt = cluster::now_ms();
            if (!this->_pending.empty() && this->_data.state == cluster::State::Idle && !this->held_()) this->dispatchNext_(); // held: for the new agent
        } else {
            this->_lastText = text;
        }
    }
}

_cold void cluster::Session::lateWakes(void)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    const std::int64_t now = cluster::now_ms();
    while (!this->_lateWakes.empty() && this->_lateWakes.front().due <= now) {
        const LateWake late = this->_lateWakes.front();
        this->_lateWakes.erase(this->_lateWakes.begin());
        // a turn came since, or runs: it had the notification
        if (late.turns != this->_data.metrics.turns || this->_data.state != cluster::State::Idle || this->_in == -1) continue;
        try {
            this->dispatch_(late.prompt);
        } catch (const utils::exception::IException&) {
            this->_pending.push_back(late.prompt);
            this->queue_();
        }
    }
}
