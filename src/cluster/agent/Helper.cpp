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
##  @file Helper.cpp

File Description:
##  The helper chat: its conversation, its commands, the context of its model and what it may read
\**************************************************************/

#define _Exception
#define _Attribute
#define _SManip
#include <utils/utils.hpp>
#include "cluster/manager/Manager.hpp"
#include "cluster/config/Config.hpp"
#include "cluster/agent/Helper.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"
#include <algorithm>
#include <regex>
#include <set>
#include <map>

/* tools */
_cold static std::filesystem::path file_(void) {return cluster::data_dir() / "helper.json";}

/* function */
_cold std::optional<std::string> cluster::helper_prefix(const std::string& line)
{
    const std::string text = cluster::trim(line);
    if (!text.starts_with("?")) return std::nullopt;
    return cluster::trim(text.substr(1));
}

_cold bool cluster::helper_tool(const std::string& tool)
{
    static const std::set<std::string> tools = {"session_list", "session_status", "session_read", "session_transcript", "session_messages", "session_context",
        "search", "cluster_info", "config_files", "config_read", "settings_get", "usage", "token_stats", "task_list", "schedule_list", "group_status",
        "providers", "docs", "models_policy", "work_method", "session_pin_get", "session_display_get", "skill_list", "skill_read", "skill_check",
        "code_profile_list", "code_profile_read", "jobs_list", "job_status", "ui_state"};
    return tools.contains(tool);
}

_cold bool cluster::helper_may(const std::string& cmd, const cluster::Json& request)
{
    // the read commands of those tools; work_method: read and sample only (propose asks the user)
    static const std::set<std::string> read = {"list", "status", "read", "transcript", "messages", "context", "search", "cluster_info", "config_files",
        "config_read", "settings_get", "settings_search", "usage", "token_stats", "task_list", "schedule_list", "group_status", "providers", "docs",
        "models_policy", "pin_get", "display_get", "skill_list", "skill_read", "skill_check", "code_profile_list", "code_profile_read", "job_list",
        "job_status", "ui_state", "mcp_off"};
    if (cmd == "work_method") {
        const std::string action = request.value("action", std::string("read"));
        return action == "read" || action == "sample";
    }
    return read.contains(cmd);
}

/* helper */
_cold void cluster::Helper::load_(void)
{
    if (std::exchange(this->_loaded, true)) return;
    const std::optional<cluster::Json> kept = cluster::read_json(file_());
    if (!kept || !kept->is_object()) return;
    try {
        this->_model = kept->value("model", std::string());
        this->_total = kept->value("total", std::int64_t{0});
        this->_usd = kept->value("usd", 0.0);
        for (const cluster::Json& m: kept->value("messages", cluster::Json::array()))
            this->_messages.push_back({m.value("role", std::string()), m.value("text", std::string()), m.value("cost", std::string()), m.value("at", std::int64_t{0})});
    } catch (const cluster::Json::exception&) {
        this->_messages.clear(); // a file written by hand: the conversation starts again
    }
}

_cold void cluster::Helper::save_(void) const
{
    cluster::Json messages = cluster::Json::array();
    for (const cluster::HelperMessage& m: this->_messages)
        messages.push_back({{"role", m.role}, {"text", m.text}, {"cost", m.cost}, {"at", m.at}});
    try {
        cluster::write_json(file_(), {{"model", this->_model}, {"total", this->_total}, {"usd", this->_usd}, {"messages", messages}});
    } catch (const utils::exception::IException&) {
        // not written: kept in memory for this run
    }
}

_cold void cluster::Helper::command_(const std::string& name, const std::string& argument)
{
    std::string lowered = name;
    std::transform(lowered.begin(), lowered.end(), lowered.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
    const std::string setting = !this->_manager.config().helperModel.empty() ? this->_manager.config().helperModel + " ([helper] model)"
        : !this->_manager.config().chatModel.empty() ? this->_manager.config().chatModel + " ([sessions] chat_model)"
        : std::string("a small model (haiku for Anthropic, else the model of the session)");
    std::string said;
    if (lowered == "clear") {
        if (this->_busy && this->_abort) this->_abort->stop();
        this->_messages.clear(); // its answer coming, if any: dropped when it comes
        this->_busy = false;
        this->_total = 0;
        this->_usd = 0.0;
        ++this->_turn;
    } else if (lowered == "model" && argument.empty()) {
        said = "/model: this chat answers with " + (this->_model.empty() ? setting : this->_model + " (this chat)");
    } else if (lowered == "model") {
        const bool reset = argument == "default" || argument == "reset" || argument == "-";
        this->_model = reset ? std::string() : argument;
        said = "/model " + argument + ": this chat answers with " + (reset ? setting : argument + " from now");
    } else {
        said = lowered == "help" ? std::string("the commands of this chat (never sent to its model nor to a session):")
            : "/" + name + " is not a command of this chat: nothing sent; its commands:";
        for (const auto &[command, what]: cluster::HELPER_COMMANDS)
            said += "\n/" + command + ": " + what;
    }
    if (!said.empty()) this->_messages.push_back({"xcluster", said, "", cluster::now_ms()});
    ++this->_version;
    this->save_();
}

_cold std::string cluster::Helper::say(const std::string& text, const std::string& focus)
{
    if (this->_manager.replica()) {
        try {
            const cluster::Json r = this->_manager.call({{"cmd", "helper"}, {"action", "say"}, {"text", text}, {"session", focus}});
            return r.is_object() ? r.value("done", std::string()) : std::string();
        } catch (const utils::exception::IException& e) {
            return e.info();
        }
    }
    const std::string message = cluster::trim(text);
    if (message.empty()) return "";
    static const std::regex command("^/([A-Za-z][A-Za-z0-9_-]*)(\\s+[\\s\\S]*)?$");
    std::vector<cluster::HelperMessage> told;
    std::string model;
    std::uint64_t turn = 0;
    std::shared_ptr<cluster::Abort> abort;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->load_();
        if (std::smatch found; std::regex_match(message, found, command)) {
            this->command_(found[1].str(), cluster::trim(found[2].str()));
            return "";
        }
        if (this->_busy) return "its answer is still coming";
        this->_messages.push_back({"user", message, "", cluster::now_ms()});
        if (this->_messages.size() > cluster::HELPER_KEPT)
            this->_messages.erase(this->_messages.begin(), this->_messages.end() - static_cast<std::ptrdiff_t>(cluster::HELPER_KEPT));
        this->_busy = true;
        this->_since = cluster::now_ms();
        this->_tokens = 0;
        this->_phase = "waiting for the model";
        this->_partial.clear();
        abort = this->_abort = std::make_shared<cluster::Abort>();
        turn = ++this->_turn;
        ++this->_version;
        this->save_();
        told = this->_messages;
        model = this->_model;
    }
    try {
        this->_manager.helperRun(turn, told, model, focus, abort);
    } catch (const utils::exception::IException& e) {
        this->answer(turn, std::string("(no answer: ") + e.info() + ")", {}, 0.0);
    }
    return "";
}

_cold void cluster::Helper::progress(const std::uint64_t turn, const std::int64_t tokens, const std::string& phase, const std::string& partial)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (turn != this->_turn || !this->_busy) return;
    this->_tokens = tokens;
    this->_phase = phase;
    this->_partial = partial;
    ++this->_version;
}

_cold bool cluster::Helper::stop(void)
{
    if (this->_manager.replica()) {
        try {
            const cluster::Json r = this->_manager.call({{"cmd", "helper"}, {"action", "stop"}});
            return r.is_object() && r.value("done", false);
        } catch (const utils::exception::IException&) {
            return false;
        }
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_busy) return false;
    if (this->_abort) this->_abort->stop();
    ++this->_turn; // its end, when it comes: dropped
    this->_messages.push_back({"helper", this->_partial.empty() ? std::string("*(stopped before an answer)*") : this->_partial + "\n\n*(stopped)*", "", cluster::now_ms()});
    this->_busy = false;
    this->_tokens = 0;
    ++this->_version;
    this->save_();
    return true;
}

_cold void cluster::Helper::answer(const std::uint64_t turn, const std::string& text, const cluster::Usage& usage, const double usd)
{
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (turn != this->_turn || !this->_busy) return; // cleared since: dropped
        std::string cost;
        if (usage.total() > 0) {
            cost = this->_manager.costLabel(usage);
            if (usd > 0.0) cost += " · " + cluster::human_cost(usd);
        }
        this->_messages.push_back({"helper", text, cost, cluster::now_ms()});
        this->_total += usage.total();
        this->_usd += usd;
        this->_busy = false;
        this->_tokens = 0;
        ++this->_version;
        this->save_();
    }
}

_cold cluster::Json cluster::Helper::json(void)
{
    if (this->_manager.replica()) {
        const cluster::Json state = this->_manager.replicaState("helper");
        return state.is_object() ? state : cluster::Json{{"messages", cluster::Json::array()}, {"busy", false}};
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->load_();
    cluster::Json messages = cluster::Json::array();
    for (const cluster::HelperMessage& m: this->_messages)
        messages.push_back({{"role", m.role}, {"text", m.text}, {"cost", m.cost}, {"at", m.at}});
    std::string total;
    if (this->_total > 0) total = cluster::human_tokens(this->_total) + (this->_usd > 0.0 ? " · " + cluster::human_cost(this->_usd) : std::string());
    return {{"messages", messages}, {"busy", this->_busy}, {"since", this->_since}, {"tokens", this->_tokens}, {"model", this->_model}, {"total", total},
        {"phase", this->_busy ? this->_phase : std::string()}, {"partial", this->_busy ? this->_partial : std::string()}, {"version", this->_version.load()}};
}
