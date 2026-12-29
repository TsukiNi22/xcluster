/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Spawn.cpp

File Description:
##  Manager of the sessions: a session made: its arguments, its system prompt, its place
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/orchestrator/Orchestrator.hpp"
#include "cluster/session/Attachments.hpp"
#include "cluster/tools/ToolManager.hpp"   // cluster::tools_view, cluster::tools_hidden_note
#include "cluster/tools/CodeExternal.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/session/Context.hpp"      // cluster::context_cap
#include "cluster/tools/Plugins.hpp"
#include "cluster/tools/Skills.hpp"
#include "cluster/session/Tree.hpp"
#include "cluster/app/Showcase.hpp"
#include "cluster/usage/Stats.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/Templates.hpp"
#include "cluster/app/Name.hpp"

#include "cluster/manager/core/ManagerShared.hpp"
#include "cluster/desktop/Machine.hpp"
#include "cluster/manager/Method.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/control/Mcp.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Wire.hpp"
#include <sys/prctl.h>
#include <filesystem>
#include <sys/wait.h>
#include <algorithm>
#include <malloc.h>
#include <unistd.h>
#include <fcntl.h>
#include <csignal>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <thread>
#include <chrono>
#include <regex>
#include <cmath>

namespace cluster::manager_detail { // namespace start

// what a permission asks for, whole: the command, the paths, the address (the global decides on it, not on a description)
_cold std::string asked_of_(const cluster::Json& input)
{
    std::string out;
    for (const char* key: {"command", "file_path", "notebook_path", "path", "pattern", "url"}) {
        if (!input.is_object() || !input.contains(key) || !input[key].is_string()) continue;
        std::string value = input[key].get<std::string>();
        if (value.size() > 4000) {
            std::size_t cut = 4000;
            while (cut > 0 && (static_cast<unsigned char>(value[cut]) & 0xC0) == 0x80) --cut; // never inside a character
            value = value.substr(0, cut) + " [... " + std::to_string(value.size() - cut) + " more bytes]";
        }
        out += "\n  " + std::string(key) + ": " + value;
    }
    return out;
}

/* tools */
_cold cluster::Json spec_to_json_(const cluster::SessionSpec& spec)
{
    return {
        {"id", spec.id}, {"name", spec.name}, {"cwd", spec.cwd}, {"backend", spec.backend}, {"claude_id", spec.claudeId}, {"leaf", spec.leaf}, {"resume_at", spec.resumeAt}, {"fork", spec.fork},
        {"model", spec.model}, {"model_seen", spec.modelSeen}, {"mode", spec.mode}, {"effort", spec.effort}, {"profile", spec.profile}, {"extra_args", spec.extraArgs},
        {"panels", spec.panels}, {"global", spec.global}, {"created", spec.created}, {"deleted", spec.deleted}, {"cost", std::isfinite(spec.cost) ? spec.cost : 0.0}, {"tokens", spec.tokens}, {"usage", spec.usage},
        {"summary", spec.summary}, {"summary_auto", spec.summaryAuto}, {"summary_turns", spec.summaryTurns}, {"category", spec.category}, {"lead", spec.lead}, {"role", spec.role}, {"tags", spec.tags}, {"labels_auto", spec.labelsAuto}, {"former_names", spec.formerNames}, {"mode_extern", spec.modeExtern}, {"turns", spec.turns},
        {"pin", spec.pin}, {"context", spec.context}, {"one_shot", spec.oneShot}, {"cached_at", spec.cachedAt}, {"cache_ttl", spec.cacheTtl}, {"used_at", spec.usedAt}, {"held", spec.held},
        {"keep_warm", spec.keepWarm}, // chosen (/keepwarm): kept over a restart or an update
        {"kind", spec.kind}, {"parent", spec.parent}, // its place in the trees (3.0.0)
        {"pin_folded", spec.pinFolded}, // the view of its kind (3.1.0: state.json views)
        {"connectors", spec.connectors}, // the claude.ai connectors given to it (3.2.0)
        {"halted", spec.halted}, // stopped by force by the user (3.24.0)
        {"report", spec.report}, {"job_report", spec.jobReport}, // what of it reaches who started it (3.24.1)
    };
}

_cold cluster::SessionSpec spec_from_json_(const cluster::Json& json)
{
    cluster::SessionSpec spec;
    spec.id = json.value("id", std::string());
    spec.name = json.value("name", spec.id);
    spec.cwd = json.value("cwd", std::string("~"));
    spec.backend = json.value("backend", std::string("claude"));
    spec.claudeId = json.value("claude_id", std::string());
    spec.leaf = json.value("leaf", std::string());
    spec.resumeAt = json.value("resume_at", std::string());
    spec.halted = json.value("halted", false);
    spec.report = json.value("report", std::string());
    spec.jobReport = json.value("job_report", std::string());
    spec.fork = json.value("fork", false);
    spec.model = json.value("model", std::string());
    spec.modelSeen = json.value("model_seen", std::string());
    spec.mode = json.value("mode", std::string("default"));
    spec.effort = json.value("effort", std::string());
    spec.profile = json.value("profile", std::string());
    spec.extraArgs = json.value("extra_args", std::vector<std::string>());
    spec.panels = json.value("panels", std::set<std::string>());
    spec.pinFolded = json.value("pin_folded", false);
    spec.global = json.value("global", false);
    spec.created = json.value("created", std::int64_t{0});
    spec.deleted = json.value("deleted", std::int64_t{0});
    spec.cost = json.contains("cost") && json["cost"].is_number() ? json["cost"].get<double>() : 0.0; // an infinite one was written as null: never a reason to lose the session
    spec.tokens = json.value("tokens", std::int64_t{0});
    spec.usage = json.value("usage", cluster::Json::object());
    spec.summary = json.value("summary", std::string());
    spec.summaryAuto = json.value("summary_auto", true);
    spec.summaryTurns = json.value("summary_turns", std::int64_t{0});
    spec.category = json.value("category", std::string());
    spec.lead = json.value("lead", std::string());
    spec.role = json.value("role", std::string());
    spec.tags = json.value("tags", std::vector<std::string>());
    spec.labelsAuto = json.value("labels_auto", false);
    spec.formerNames = json.value("former_names", std::vector<std::string>());
    spec.modeExtern = json.value("mode_extern", std::string());
    spec.turns = json.value("turns", std::int64_t{0});
    spec.pin = json.value("pin", cluster::Json());
    spec.context = json.value("context", std::string());
    spec.oneShot = json.value("one_shot", false);
    spec.cachedAt = json.value("cached_at", std::int64_t{0});
    spec.cacheTtl = json.value("cache_ttl", 0);
    spec.held = json.value("held", std::int64_t{0});
    spec.usedAt = std::max(json.value("used_at", std::int64_t{0}), json.value("rewound_at", std::int64_t{0}));
    spec.keepWarm = json.value("keep_warm", false);
    spec.connectors = json.value("connectors", std::vector<std::string>());
    spec.kind = json.value("kind", std::string());     // none: a state before 3.0.0, placed by tree_migrate
    spec.parent = json.value("parent", std::string());
    return spec;
}

_cold std::size_t migrate_tree_(std::vector<cluster::SessionSpec>& open, std::vector<cluster::SessionSpec>& trash, const std::vector<cluster::Task>& tasks)
{
    // a state before 3.0.0: each session put in a tree (Tree.hpp: tree_migrate), the one that spawned it known from its task; g always a global (started later when missing)
    std::map<std::string, std::string> spawners;
    for (const cluster::Task& task: tasks)
        if (task.spawned && !task.session.empty() && !task.by.empty()) spawners[task.session] = task.by;
    const std::function<std::size_t(std::vector<cluster::SessionSpec>&, const std::vector<cluster::SessionSpec>&)> place = [&spawners](
        std::vector<cluster::SessionSpec>& specs, const std::vector<cluster::SessionSpec>& around) {
        std::vector<cluster::SessionSpec> all = specs;
        all.insert(all.end(), around.begin(), around.end());
        if (std::none_of(all.begin(), all.end(), [](const cluster::SessionSpec& s) {return s.id == GLOBAL_ID;})) {
            cluster::SessionSpec primary;
            primary.id = GLOBAL_ID;
            primary.global = true;
            primary.kind = cluster::kind_name(cluster::SessionKind::Global);
            all.push_back(primary);
        }
        const std::size_t placed = cluster::tree_migrate(all, spawners, GLOBAL_ID);
        for (std::size_t k = 0; k < specs.size(); ++k) { // the first ones of all: these specs, in their order
            specs[k].kind = all[k].kind;
            specs[k].parent = all[k].parent;
        }
        return placed;
    };
    std::size_t placed = place(open, {});
    placed += place(trash, open); // a closed one: its parent an open session or g (checked again when it is restored)
    return placed;
}

_cold std::filesystem::path log_file_(const std::string& id)
{
    return cluster::data_dir() / "logs" / (id + ".jsonl");
}

_cold std::string orchestration_text_(const std::string& mode)
{
    // the mode of orchestration of the user ([agent] orchestration), told to the global session
    if (mode == "compact")
        return "## Orchestration mode: compact\n"
                "The user wants the fewest tokens and the fewest sessions. Put several tasks of the same project in ONE session (one session per "
                "project, reusing the one that already has the context; `task_add` to it). Never spawn a sub-session for a medium task. "
                "When splitting would clearly help (very large or independent jobs), ask the user with an `AskUserQuestion` popup first and do not do it yourself.\n";
    if (mode == "ultra")
        return "## Orchestration mode: ultra\n"
                "The user wants maximum parallelism: use a separate sub-session for each different task, and one `session_fanout` group for work across "
                "several sessions, without asking, whenever it makes the work faster or the contexts cleaner.\n";
    return "## Orchestration mode: hybrid\n"
            "Balance tokens and speed: reuse a session for follow-ups and small or medium tasks of the same project; spawn several sub-sessions only when the jobs are "
            "independent and large enough to pay for a new context (tell the user when you split); work across several projects goes in one `session_fanout`.\n";
}

_cold std::string workflow_text_(const bool allowed)
{
    // [agent] workflow: the multi-agent workflows of the model itself, told to every session
    if (allowed)
        return "## Workflows of the model: asked\n"
                "The user allows and asks your own multi-agent workflows when you have them (Claude Code: the Workflow tool, ultracode): this setting is their opt-in. On a big task "
                "that gains from them (many files, independent parts, several passes), use them, without asking; a small task stays a small task.\n";
    return "## Workflows of the model: not allowed\n"
            "The user does not allow your own multi-agent workflows (Claude Code: the Workflow tool, ultracode): never start one, even for a big task. Use your usual tools; "
            "they turn it on in Settings > Agent > Workflows of the model.\n";
}

_cold std::string questions_text_(const cluster::Config& config)
{
    // [agent] questions: which tool asks the user, told to every session (the skills, CLAUDE.md and the memories often name AskUserQuestion)
    if (config.questions != "xcluster")
        return "## Questions to the user: AskUserQuestion\n"
                "Ask the user with AskUserQuestion (4 questions a call, 2 to 4 options each at most); more than that: several calls.\n";
    const std::function<std::string(const int, const std::string&)> size = [](const int n, const std::string& what) {
        return n > 0 ? std::to_string(n) + " " + what + " at most" : "any number of " + what;
    };
    return "## Questions to the user: the tool ask of xcluster\n"
            "AskUserQuestion is not available here (xcluster takes it away): never call it, not even first. Every question to the user goes "
            "through the tool `ask` of xcluster (`mcp__xcluster__ask`), also when a skill, CLAUDE.md, a memory or an instruction says "
            "AskUserQuestion, a QCM, a popup or \"ask the user\": the same input ({questions: [{question, header, options: [{label, "
            "description, preview}], multiSelect}]}), " + size(config.questionCount, "questions a call") + ", " + size(config.questionOptions, "options a question")
            + " (not the limit of 4 of AskUserQuestion); the call waits for the user and gives back their answers.\n"
            "A big set of questions (a clarification, a survey, more than one call holds, several themes): sort them in categories instead of several "
            "calls - {categories: [{name, description, questions: [...]}]}, " + size(config.questionCategories, "categories a call") + ", each held to the "
            "sizes above; the user answers them in the order they like from a menu of the categories (each answered / partial / empty) and sends all of "
            "them at once.\n";
}

_cold std::string language_text_(const cluster::Config& config, const std::string& model)
{
    // [language] answers = english (task 13): English always, the user reads the translated view; the form by model (the study: telegraphic
    // saves ~24 % of the output of Sonnet / Opus, dense writing makes Haiku think more). Never a line about the language of the thinking
    if (config.languageAnswers != "english") return "";
    const bool small = cluster::lower(model).find("haiku") != std::string::npos;
    return std::string("## Language of your answers\nWrite every answer in English, even when the user writes in another language: xcluster shows them "
        "a translated view. This wins over any rule asking for the language of the user's message. Form: ")
        + (small ? "plain, clear English." : "telegraphic English - drop articles, filler and politeness; keep every fact, number, path, name, "
        "command and step.") + " Code, paths, identifiers and quotes stay as they are.";
}

_cold std::vector<std::string> prompt_args_(const std::string& file, const bool global, const std::string& method, const std::string& orchestration, const bool workflow,
    const std::string& questions, const std::string& language)
{
    // a system prompt file added to the one of claude (CLAUDE.md kept), then how the answers are drawn (always, from
    // the binary: the files of the user are copies never refreshed); the display blocks for the global session only
    std::ifstream in(cluster::expand_home(file));
    std::stringstream prompt;
    prompt << in.rdbuf();
    std::string rendering(cluster::templates::RENDERING);
    const std::size_t mark = rendering.find("<!-- global -->");
    if (mark != std::string::npos) rendering = global ? rendering.erase(mark, 15) : rendering.substr(0, mark);
    if (global) rendering += std::string("\n") + std::string(cluster::templates::ROUTING) + "\n" + orchestration_text_(orchestration); // how to choose the model and the thinking of the sub-sessions, how readily to split
    rendering += std::string("\n") + workflow_text_(workflow);
    rendering += std::string("\n") + questions;
    if (!method.empty()) rendering += std::string("\n") + method; // the work method of the user (short)
    if (!language.empty()) rendering += std::string("\n") + language; // English always ([language] answers)
    const std::string text = cluster::trim(prompt.str()).empty() ? rendering : prompt.str() + "\n" + rendering;
    return {"--append-system-prompt", text};
}

} // namespace end

_cold static std::string lead_text_(const std::string& category)
{
    // the part of the system prompt of a sub-global: templates/lead.md, its category written in
    std::string text(cluster::templates::LEAD_PROMPT);
    for (std::size_t at = text.find("{category}"); at != std::string::npos; at = text.find("{category}", at + category.size()))
        text.replace(at, 10, category);
    return text;
}

_cold std::string cluster::Manager::promptPart_(const std::string& key, const bool global) const
{
    // a change of settings told to a session: the part of its system prompt this setting writes, as it reads now (empty: no part)
    const cluster::Config& config = this->config();
    if (key == "agent.orchestration") return global ? cluster::manager_detail::orchestration_text_(config.orchestration) : std::string();
    if (key == "agent.workflow") return cluster::manager_detail::workflow_text_(config.workflow);
    if (key == "agent.questions") return cluster::manager_detail::questions_text_(config);
    if (key == "agent.work_method") {
        const std::string method = cluster::method_text(config, global);
        return method.empty() ? std::string("## Work method: none\nThe user removed the work method: work as you judge best.\n") : method;
    }
    return "";
}

/* sessions */
_cold std::shared_ptr<cluster::Session> cluster::Manager::get_(const std::string& id) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    auto it = this->_sessions.find(id);
    if (it == this->_sessions.end()) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session '" + id + "'");
    return it->second;
}

_cold std::shared_ptr<cluster::Session> cluster::Manager::make_(cluster::SessionSpec spec)
{
    const cluster::Config& config = this->config();
    cluster::Launch launch;
    launch.backend = this->_auth.resolve(spec.backend);
    launch.env = this->_auth.env(launch.backend);
    for (const auto &[name, value]: this->jobEnv_(spec.id)) // xcluster-run: its session, the socket, its folder first in the PATH
        launch.env.push_back({name, value});
    launch.command = config.command(launch.backend.provider.driver);
    launch.allowBypass = config.allowBypass;
    if (!cluster::has_command(launch.command))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument,
            "`" + launch.command + "` is not installed (backend " + spec.backend + ")");
    if (launch.backend.provider.driver == "claude") {
        launch.extraArgs = config.extraArgs;
        std::vector<std::string> taken = {"--disallowedTools"}; // the tools taken away from it (one flag: its values follow it)
        if (!config.workflow) taken.push_back("Workflow"); // [agent] workflow off: its multi-agent workflows
        if (!spec.lead.empty()) taken.push_back("Bash(git push:*)"); // a sub-global pushes through lead_push: the user asked each time
        if (config.leanProfile && !spec.global && spec.kind == "sub-session") taken.insert(taken.end(), config.leanDeny.begin(), config.leanDeny.end()); // lean profile
        const cluster::SessionKind kind = cluster::kind_of(spec);
        if (config.taskTools == "global" && kind != cluster::SessionKind::Global && kind != cluster::SessionKind::SubGlobal)
            taken.insert(taken.end(), {"TaskCreate", "TaskGet", "TaskUpdate", "TaskList", "TodoWrite"}); // some models have them without being asked
        if (config.questions == "xcluster") {
            // its questions through the tool ask of xcluster (no limit of 4): AskUserQuestion taken away, the call of the tool waits for the
            // user as long as it takes (the timeout of an MCP tool of claude and its idle timeout - 30 min without a response or a progress,
            // then the call dropped and the agent asking again: a day, unless the user set them; the tool sends a progress every minute anyway)
            taken.push_back("AskUserQuestion");
            if (std::getenv("MCP_TOOL_TIMEOUT") == nullptr) launch.env.push_back({"MCP_TOOL_TIMEOUT", "86400000"});
            if (std::getenv("CLAUDE_CODE_MCP_TOOL_IDLE_TIMEOUT") == nullptr) launch.env.push_back({"CLAUDE_CODE_MCP_TOOL_IDLE_TIMEOUT", "86400000"});
        }
        if (taken.size() > 1) launch.extraArgs.insert(launch.extraArgs.end(), taken.begin(), taken.end());
        if (const std::string settings = this->sessionSettings_(spec); !settings.empty()) launch.extraArgs.insert(launch.extraArgs.end(), {"--settings", settings});
        if (!spec.global) {
            std::vector<std::string> prompt = cluster::manager_detail::prompt_args_(config.sessionsPrompt, false, cluster::method_text(config, false), config.orchestration, config.workflow,
                cluster::manager_detail::questions_text_(config), cluster::manager_detail::language_text_(config, spec.model.empty() ? spec.backend : spec.model));
            if (!spec.lead.empty()) prompt.back() += "\n" + lead_text_(spec.lead); // a sub-global: its category, its rights
            launch.extraArgs.insert(launch.extraArgs.end(), prompt.begin(), prompt.end());
            const std::vector<std::string> mcp = this->subArgs_(spec.id, !spec.lead.empty());
            launch.extraArgs.insert(launch.extraArgs.end(), mcp.begin(), mcp.end());
        }
    } else if (!spec.global && config.mcpShared != "off") {
        this->connectorsShare_(spec, launch); // the connectors of the user for the other agents too
    }
    if (spec.global) {
        this->writeMcpConfig_(); // each start of it (a restart for a change of settings too): the servers and their routes as they are now
        const std::vector<std::string> global = this->globalArgs_();
        launch.extraArgs.insert(launch.extraArgs.end(), global.begin(), global.end());
        if (this->remote() && launch.backend.provider.driver == "claude") launch.remoteName = config.remoteName; // on again
    }
    if (spec.model != launch.backend.model) spec.modelSeen.clear(); // another choice: what ran before says nothing of it
    spec.model = launch.backend.model;
    if (launch.backend.provider.driver == "claude") { // its context at most (compacted past it): the rule winning for it (Context.hpp)
        launch.contextCap = cluster::context_cap(config, spec).size;
        if (launch.contextCap != "auto") launch.env.push_back({"CLAUDE_CODE_AUTO_COMPACT_WINDOW", launch.contextCap});
    }
    // the tools hidden from it told after its instructions: a call of one fails as not found, with no reason of its own
    if (const std::vector<std::string>::iterator at = std::find(launch.extraArgs.begin(), launch.extraArgs.end(), "--append-system-prompt");
        at != launch.extraArgs.end() && std::next(at) != launch.extraArgs.end())
        if (const std::string note = cluster::tools_hidden_note(cluster::tools_view(config)); !note.empty())
            *std::next(at) += "\n" + note;
    launch.spec = spec;
    launch.log = cluster::manager_detail::log_file_(spec.id);
    launch.transcriptLimitMb = config.transcriptLimitMb;
    launch.memoryBytes = static_cast<std::uintmax_t>(std::max(1, config.memoryMb)) * 1024 * 1024;
    launch.memoryEntries = static_cast<std::size_t>(std::max(0, config.memoryEntries));
    launch.listener = [this](const cluster::Event& event) {this->event_(event);};
    const std::shared_ptr<cluster::Session> session = std::make_shared<cluster::Session>(std::move(launch));
    session->giveQueued(config.queueGiven == "end" ? -1 : 800, config.queueGiven, config.delegateReminder); // its first prompt already under them (then each second)
    session->protectQueue(config.queueProtect);
    session->nudges(config.listReminder, config.codeNudge);
    return session;
}

_cold std::string cluster::Manager::spawn(const cluster::SpawnRequest& request)
{
    const cluster::Config& config = this->config();
    cluster::SpawnRequest req = request;
    if (!req.profile.empty()) {
        auto it = config.profiles.find(req.profile);
        if (it == config.profiles.end()) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no profile '" + req.profile + "'");
        const cluster::Profile& profile = it->second;
        if (req.cwd.empty()) req.cwd = profile.cwd;
        if (req.backend.empty()) req.backend = profile.backend;
        if (req.mode.empty()) req.mode = profile.mode;
        if (req.prompt.empty()) req.prompt = profile.prompt;
    }
    std::filesystem::path cwd = req.scratch ? cluster::data_dir() / "scratch" : cluster::resolve_folder(req.cwd); // a folder, or a project of the map by its name

    cluster::SessionSpec spec;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->place_(req, spec); // its place in the trees first: a parent against the rules is refused before an id is taken
        spec.id = "s" + std::to_string(this->_next++);
        if (req.scratch) cwd /= spec.id; // a neutral session: a folder of its own
        std::string name = req.name.empty() ? (req.scratch ? std::string("scratch") : cwd.filename().string()) : req.name;
        const std::string base = name;
        for (int n = 2; std::any_of(this->_sessions.begin(), this->_sessions.end(), [&](const std::pair<const std::string, std::shared_ptr<cluster::Session>>& s) {return s.second->spec().name == name;}); ++n)
            name = base + "-" + std::to_string(n);
        spec.name = name;
    }
    if (req.scratch) {
        std::error_code error;
        std::filesystem::create_directories(cwd, error);
        if (error) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "its scratch folder " + cwd.string() + ": " + error.message());
    }
    spec.cwd = cwd.string();
    spec.backend = req.backend.empty() ? config.backend : req.backend;
    spec.mode = req.mode.empty() ? config.mode : req.mode;
    spec.effort = req.effort.empty() ? config.effort : req.effort;
    if (!req.context.empty()) {
        const std::optional<std::string> window = cluster::Config::contextWindow(req.context);
        if (!window) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "context: auto, or " + cluster::context_expected());
        spec.context = *window;
    }
    if (req.cheap) { // nothing of these asks for a big model: the smallest one, no thinking to speak of
        const std::string provider = spec.backend.substr(0, spec.backend.find('/'));
        if (this->vendorOf(spec.backend) == "anthropic") {
            spec.backend = provider + "/haiku";
            spec.model = "haiku";
        }
        const cluster::Backend backend = this->_auth.resolve(spec.backend);
        const std::vector<std::string> levels = cluster::effort_levels_of(backend.provider, backend.model);
        if (!levels.empty()) spec.effort = levels.front();
    }
    spec.profile = req.profile;
    spec.lead = req.lead;
    spec.role = cluster::clean_label(req.role);
    if (cluster::report_rank(req.report) >= 0) spec.report = req.report;
    spec.connectors = req.connectors;
    spec.oneShot = req.oneShot || req.oneTask;
    if (!req.lead.empty()) spec.category = req.lead; // a sub-global is of the category it leads
    if (config.autoLabel && spec.category.empty() && spec.tags.empty() && !req.scratch && cluster::kind_of(spec) != cluster::SessionKind::Global) {
        // no labels given: a category from the words of its prompt, its folder as tag (no model; the global session or the user change them any time)
        spec.category = cluster::auto_category(req.prompt);
        const char* home = std::getenv("HOME");
        if (cwd.has_filename() && (!home || cwd != std::filesystem::path(home))) spec.tags = cluster::clean_tags({cwd.filename().string()});
        spec.labelsAuto = !spec.category.empty() || !spec.tags.empty();
    }
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const cluster::KindViews::const_iterator view = this->_views.find(cluster::kind_name(cluster::kind_of(spec)));
        spec.panels = view != this->_views.end() ? view->second.panels : std::set<std::string>(config.panels.begin(), config.panels.end()); // its kind's, else the default
        spec.pinFolded = view != this->_views.end() && view->second.pinFolded;
    }
    spec.created = cluster::now();
    spec.claudeId = req.resume;     // a conversation resumed (another agent's, a fork of a session)
    spec.fork = req.fork && !req.resume.empty();
    if (!req.profile.empty()) spec.extraArgs = config.profiles.at(req.profile).extraArgs;

    if (config.policy.crossReview == "auto") this->reviewBaseline_(spec); // its repository as it starts: its first turn compared with it
    const std::shared_ptr<cluster::Session> session = this->make_(spec);
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_sessions[spec.id] = session;
        this->_order.push_back(spec.id);
    }
    session->append(req.history);   // its transcript so far, shown (and in its log)
    if (!req.note.empty()) session->mark(req.note);
    session->start();
    if (!req.prompt.empty()) {
        if (req.reply) this->replyTo(spec.id); // before the prompt: a short turn could end before it is known
        if (req.oneShot && req.reply) {
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_oneShot.insert(spec.id);
        }
        if (!this->hold_(spec.id, req.prompt, {}, req.origin)) this->deliver_(session, req.prompt, {}, req.origin);
    }
    this->notice_(spec.id, "new session " + spec.name + " (" + spec.backend + ") in " + cluster::short_path(spec.cwd));
    this->save();
    return spec.id;
}

_cold cluster::Forest cluster::Manager::forest_(void) const
{
    std::vector<cluster::SessionSpec> specs;
    for (const auto &[id, session]: this->_sessions)
        specs.push_back(session->spec());
    return cluster::tree_forest(specs);
}

_cold cluster::Forest cluster::Manager::forest(void) const
{
    if (this->_replica) { // an interface of the core: its own map is empty, the trees of the sessions it is told
        std::vector<cluster::SessionSpec> specs;
        for (const cluster::Snapshot& snap: this->replicaLight_(true))
            specs.push_back(snap.spec);
        return cluster::tree_forest(specs);
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->forest_();
}

_cold void cluster::Manager::wrote(const std::string& from, const std::string& to)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_written.insert({from, to});
}

_cold bool cluster::Manager::answers(const std::string& from, const std::string& to)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->_written.erase({to, from}) > 0;
}

_cold void cluster::Manager::place_(const cluster::SpawnRequest& request, cluster::SessionSpec& spec) const
{
    // asked, else a lead a sub-global, a parent known a sub-session of it, none an annex (made in an interface); a sub-session has no children: the
    // one it spawns goes under its parent
    const cluster::Forest forest = this->forest_();
    std::string parent = request.parent;
    if (!parent.empty() && !forest.contains(parent) && request.kind.empty()) parent = forest.contains(GLOBAL_ID) ? GLOBAL_ID : ""; // its spawner gone meanwhile
    if (const auto at = forest.find(parent); at != forest.end() && !cluster::kind_has_children(at->second.kind) && request.kind.empty()) parent = at->second.parent;
    cluster::SessionKind kind = parent.empty() ? cluster::SessionKind::Annex : request.lead.empty() ? cluster::SessionKind::SubSession : cluster::SessionKind::SubGlobal;
    if (!request.kind.empty()) {
        const std::optional<cluster::SessionKind> asked = cluster::kind_parse(request.kind);
        if (!asked) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "kind: global, sub-global, sub-session or annex (not " + request.kind + ")");
        kind = *asked;
    }
    if (kind == cluster::SessionKind::Global || kind == cluster::SessionKind::Annex) parent.clear(); // a root: whoever made it
    if (const std::string why = cluster::tree_parent_error(forest, kind, parent); !why.empty())
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, why);
    spec.kind = cluster::kind_name(kind);
    spec.parent = parent;
}

void cluster::Manager::setOrigin(const std::string& id, const std::string& origin)
{
    const std::string resolved = this->resolve(id); // before the lock (it takes it)
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_origin[resolved] = origin;
}

std::string cluster::Manager::origin(const std::string& id) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    auto it = this->_origin.find(id);
    return it == this->_origin.end() ? std::string("host") : it->second;
}
