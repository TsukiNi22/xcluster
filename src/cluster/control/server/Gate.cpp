/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Gate.cpp

File Description:
##  The control socket: what a session may ask (the gates of the sub-sessions)
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#include <utils/utils.hpp>
#include "cluster/control/server/ControlShared.hpp"
#include "cluster/orchestrator/Orchestrator.hpp"
#include "cluster/session/Attachments.hpp"
#include "cluster/tools/CodeExternal.hpp"
#include "cluster/voice/VoiceEngines.hpp"
#include "cluster/session/External.hpp"
#include "cluster/manager/Services.hpp"
#include "cluster/usage/TokenStats.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/control/Control.hpp"
#include "cluster/config/Profiles.hpp"
#include "cluster/desktop/Service.hpp"
#include "cluster/desktop/Machine.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/app/Supervisor.hpp"
#include "cluster/manager/Policy.hpp"
#include "cluster/tools/Skills.hpp"
#include "cluster/app/Showcase.hpp"
#include "cluster/session/Tree.hpp"
#include "cluster/control/Mcp.hpp"
#include "cluster/usage/Stats.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/ui/Editor.hpp"
#include "cluster/base/Wire.hpp"
#include "cluster/ui/Simple.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/web/Web.hpp"
#include <sys/socket.h>
#include <sys/epoll.h>
#include <sys/stat.h>
#include <algorithm>
#include <sys/un.h>
#include <unistd.h>
#include <iterator>
#include <sstream>
#include <cstdlib>
#include <fstream>
#include <cstring>
#include <limits>
#include <chrono>
#include <thread>
#include <array>
#include <set>

namespace cluster::control_detail { // namespace start

_cold std::string arg_(const cluster::Json& request, const char* key, const std::string& fallback)
{
    if (!request.contains(key) || request[key].is_null()) return fallback;
    return request[key].is_string() ? request[key].get<std::string>() : request[key].dump(-1, ' ', false, cluster::JSON_LENIENT);
}

_cold cluster::Json narrow_(const cluster::Json& items, const cluster::Json& request, const char* kindKey, const bool model, const long count)
{
    // a list read by a model, never whole by default: the items asked (query: every word in its texts, any case; kinds: of these
    // kinds), a window of the matches (from: the first, negative: from the end; count), each text cut past max_chars (0: whole);
    // total / matched told, to ask the rest
    std::vector<std::string> words;
    std::stringstream query(cluster::lower(arg_(request, "query")));
    for (std::string word; query >> word;)
        words.push_back(word);
    std::set<std::string> kinds;
    std::stringstream list(arg_(request, "kinds"));
    for (std::string kind; std::getline(list, kind, ',');)
        if (!cluster::trim(kind).empty()) kinds.insert(cluster::trim(kind));
    cluster::Json matched = cluster::Json::array();
    for (const cluster::Json& item: items) {
        if (!kinds.empty() && !kinds.contains(item.value(kindKey, std::string()))) continue;
        if (!words.empty()) {
            std::string hay;
            for (const auto &[key, value]: item.items())
                if (value.is_string()) hay += cluster::lower(value.get<std::string>()) + "\n";
                else if (value.is_array()) hay += cluster::lower(value.dump()) + "\n";
            if (!std::all_of(words.begin(), words.end(), [&hay](const std::string& word) {return hay.find(word) != std::string::npos;})) continue;
        }
        matched.push_back(item);
    }
    const long total = static_cast<long>(matched.size());
    const long from = request.contains("from") && request["from"].is_number_integer() ? request["from"].get<long>() : -count;
    const long start = std::clamp(from < 0 ? total + from : from, 0L, total);
    const long wanted = std::clamp(request.contains("count") && request["count"].is_number_integer() ? request["count"].get<long>() : count, 1L, model ? 500L : std::numeric_limits<long>::max());
    const long end = start + std::min(wanted, total - start);
    const std::size_t cut = request.contains("max_chars") && request["max_chars"].is_number_integer() ? request["max_chars"].get<std::size_t>() : model ? 2000 : 0;
    cluster::Json shown = cluster::Json::array();
    for (long i = start; i < end; ++i) {
        cluster::Json item = matched[static_cast<std::size_t>(i)];
        const std::string text = item.value("text", std::string());
        if (cut > 0 && text.size() > cut)
            item["text"] = cluster::head_utf8(text, cut) + " (+" + std::to_string(text.size() - cut) + " characters: max_chars 0 for the whole)";
        shown.push_back(item);
    }
    return {{"total", items.size()}, {"matched", total}, {"from", start}, {"items", shown}};
}

_cold cluster::Json brief_(const cluster::Json& full, const bool hints)
{
    // a session for a model listing them: what tells them apart and what needs it (detail: true, or session_status, for the rest)
    cluster::Json brief = cluster::Json::object();
    for (const char* key: {"id", "name", "cwd", "backend", "model_label", "state", "mode", "category", "lead", "role", "tags", "queued", "permissions", "error", "warning", "pinned", "cost_usd", "todo"})
        if (full.contains(key)) brief[key] = full[key];
    brief["summary"] = cluster::one_line(full.value("summary", std::string()), 160);
    const cluster::Json context = full.value("context", cluster::Json::object());
    if (context.value("window", std::int64_t{0}) > 0)
        brief["context"] = cluster::human_tokens(context.value("used", std::int64_t{0})) + " / " + cluster::human_tokens(context.value("window", std::int64_t{0}));
    if (full.contains("tokens") && full["tokens"].is_object()) {
        brief["tokens"] = full["tokens"].value("total", std::int64_t{0});
        // a subscription: "144k (52k / 3%)" (weighted / share of a 5 h window), shown as it is to the user (A.k)
        if (const std::string label = full["tokens"].value("label", std::string()); label.find('%') != std::string::npos) brief["tokens_label"] = label;
    }
    if (full.contains("agents") && full["agents"].value("running", 0) > 0) brief["agents_running"] = full["agents"]["running"];
    if (hints && full.value("category", std::string()).empty() && full.value("tags", cluster::Json::array()).empty() && full.value("kind", std::string()) != "global")
        brief["labels"] = "none: give it a category and tags (session_describe)";
    else if (hints && full.value("labels_auto", false))
        brief["labels"] = "guessed from its prompt: check them (session_describe)";
    return brief;
}

_cold bool carries_command_(const cluster::Json& json)
{
    // a local command somewhere in a task or a schedule (action command, command, if.command, on_event {type: command}): a shell of this computer. As the
    // core reads them: action and type lower-cased; a command of any type (what is no text is given as its JSON, and /bin/sh runs that JSON: {"a": "$(x)"})
    if (json.is_array()) return std::any_of(json.begin(), json.end(), [](const cluster::Json& item) {return carries_command_(item);});
    if (!json.is_object()) return false;
    for (const auto &[key, value]: json.items()) {
        if (key == "command" && !value.is_null() && value != "") return true;
        if ((key == "action" || key == "type") && value.is_string() && cluster::lower(value.get<std::string>()) == "command") return true;
        if (carries_command_(value)) return true;
    }
    return false;
}

_cold bool command_shaped_(const cluster::Json& json)
{
    // a command given as anything but a text, somewhere in a task or a schedule: never run, whoever asks
    if (json.is_array()) return std::any_of(json.begin(), json.end(), [](const cluster::Json& item) {return command_shaped_(item);});
    if (!json.is_object()) return false;
    for (const auto &[key, value]: json.items()) {
        if (key == "command" && !value.is_null() && !value.is_string()) return true;
        if (command_shaped_(value)) return true;
    }
    return false;
}

_cold bool spawns_(const cluster::Json& options)
{
    // a task that starts its own session, as the core reads it: a spawn without a folder is none (the task then goes to any idle session)
    return options.is_object() && options.contains("spawn") && options["spawn"].is_object() && !arg_(options["spawn"], "cwd").empty();
}

_cold std::string web_action_refused_(const cluster::Config& config, const std::string& id, const std::string& input)
{
    // a key of the terminal page (the palette, a click): what the API of the page lets a device do (Web.cpp), under the same gates, and the moves of its interface.
    // Never the web access itself, the voice, the keys of the providers, the desktop of this computer, an update, the trash emptied. Why, "" allowed
    static const std::set<std::string> open = {"new_session", "new", "profile", "send", "close_session", "delete_ask", "delete_session", "restore", "rename", "describe", "category", "tags", "cd", "fork",
        "resume", "send_next", "interrupt", "kill_session", "allow", "always", "deny", "mode", "model", "effort", "context_size", "apply", "model_go", "share", "export", "keep_warm", "keep_warm_force", "compact_go", "vision", "helper", "improve",
        "task_add", "task_act", "task_menu", "sched_new", "sched_pick", "sched_when", "sched_text", "sched_make", "sched_act", "sched_edit", "sched_menu", "job_act",
        "display_tick", "display_click", "display_form", "display_play", "pin_display", "pin_entry", "pin_last", "unpin", "import", "importer", "importer_agent",
        "focus", "tasks_view", "cancel", "trash_view", "trash_item", "panel", "stats", "jobs", "shells", "info", "group", "vim"};
    const std::size_t colon = id.find(':');
    const std::string base = id.substr(0, colon);
    if (!open.contains(base)) return "the palette is the user's (its keys, its web access): on the computer only";
    if (base == "send" || base == "export") return cluster::prompt_refused(config, base == "send" ? input : "/export " + input, true, false);
    const bool warm = (base == "keep_warm" || base == "keep_warm_force") && config.keepWarm == "off";
    const bool newOnes = base == "apply" && colon != std::string::npos && id.substr(colon + 1) == "new";
    return (warm && !cluster::web_may(config, "sessions")) || (newOnes && !cluster::web_may(config, "agent")) || (base == "job_act" && !cluster::web_may(config, "orchestrator")) ? WEB_READ_ONLY : "";
}

_cold bool web_action_listed_(const cluster::Config& config, const std::string& id)
{
    // the palette a device sees: what it may run, and what its terminal does by itself; never the rest (the title of web_show holds the code)
    static const std::set<std::string> own = {"settings", "settings_search", "setting", "plugins", "graph", "agents", "restore_menu", "new_project", "layout", "style", "transcript_top", "transcript_bottom", "quit"};
    return own.contains(id.substr(0, id.find(':'))) || web_action_refused_(config, id, "").empty();
}

_cold std::string hidden_in_(const cluster::Json& json)
{
    // a hidden file named somewhere in a display (path, paths, files [{path}]): the one found, "" none
    if (json.is_array()) {
        for (const cluster::Json& item: json)
            if (std::string found = hidden_in_(item); !found.empty()) return found;
        return "";
    }
    if (!json.is_object()) return "";
    for (const auto &[key, value]: json.items()) {
        if (key == "path" && value.is_string() && cluster::hidden_path(value.get_ref<const std::string&>())) return value.get<std::string>();
        if (key == "paths" && value.is_array())
            for (const cluster::Json& path: value)
                if (path.is_string() && cluster::hidden_path(path.get_ref<const std::string&>())) return path.get<std::string>();
        if (std::string found = hidden_in_(value); !found.empty()) return found;
    }
    return "";
}

_cold std::vector<ConfigFile> config_files_(cluster::Manager& manager)
{
    const cluster::Config& c = manager.config();
    return {
        {"global_prompt", cluster::expand_home(c.globalPrompt), "the system prompt of the global session (added to CLAUDE.md)",
            "the global session is started again on it (same conversation) after its turn", true, c.globalPromptWrite},
        {"sessions_prompt", cluster::expand_home(c.sessionsPrompt), "the system prompt of every sub-session (claude driver; empty: none)",
            "each sub-session takes it after its next compaction or /clear", true, c.sessionsPromptWrite},
        {"vocabulary", cluster::vocabulary_path(c.voice.vocabulary), "proper names written back in what the voice hears: \"name = how it is heard, ...\"",
            "the next sentence heard", true},
        {"voice_words", cluster::voice_words_path(c.voice.words), "words said alone while a voice transcription waits: [cancel] / [send], one per line",
            "the next sentence heard", true},
        {"config", c.path(), "every option of xcluster (TOML)", "reloaded at once (the options marked at_next_start: at the next start)", true},
        {"machine_map", cluster::config_dir() / "machine.md", "the map of this computer (written by its scan: machine_sync)", "read only", false},
    };
}

_cold ConfigFile config_file_(cluster::Manager& manager, const std::string& name)
{
    for (const ConfigFile& file: config_files_(manager))
        if (file.name == name) return file;
    throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId,
        "no file '" + name + "' (global_prompt, sessions_prompt, vocabulary, voice_words, config, machine_map)");
}

_cold void config_file_gate_(const ConfigFile& file)
{
    // the global session and a device: these paths come from settings (voice.words, global.prompt...), never a way to any file (~/.bashrc, ~/.ssh/id_rsa, config.toml under another
    // name): a .md / .txt of the folder of the config, or out of the hidden folders
    if (file.name == "config") return;
    std::error_code error;
    const std::string real = std::filesystem::weakly_canonical(file.path, error).string();
    std::error_code noFolder;
    const std::string folder = std::filesystem::weakly_canonical(cluster::config_dir(), noFolder).string();
    const bool own = !error && !noFolder && !folder.empty() && real.starts_with(folder + "/");
    if (!(real.ends_with(".md") || real.ends_with(".txt")) || (!own && cluster::hidden_path(file.path.string())))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: " + file.name + " is at " + file.path.string()
            + ": the global session and the page reach a .md / .txt of the folder of the config or out of the hidden folders only: the user edits it");
}

/* everything about this xcluster */
_cold std::string resolve_command_(const std::string& name)
{
    // a command: its file in PATH (completed at the start: ~/.local/bin...), "" not found
    if (name.find('/') != std::string::npos) return std::filesystem::exists(cluster::expand_home(name)) ? cluster::expand_home(name).string() : "";
    const char* path = std::getenv("PATH");
    for (const std::string& dir: cluster::split(path ? path : "", ':'))
        if (::access((std::filesystem::path(dir) / name).c_str(), X_OK) == 0) return (std::filesystem::path(dir) / name).string();
    return "";
}

// the tools a sub-session gets (the settings [agent] sub_*), and what they may do
// the skills of the sessions: read, checked, audited and created at once; a change, a removal or an install asks the user first (the diff, the
// files, the audit beside Allow), the answer comes back to the session that asked as a message
_cold std::string skill_verdict_(const cluster::Json& check, const cluster::Json& audit)
{
    std::string text = "check: " + std::string(check.value("ok", false) ? "ok" : "errors");
    for (const cluster::Json& e: check.value("errors", cluster::Json::array()))
        text += "\n  - " + e.get<std::string>();
    for (const cluster::Json& w: check.value("warnings", cluster::Json::array()))
        text += "\n  ~ " + w.get<std::string>();
    text += "\naudit: " + audit.value("verdict", std::string("?"));
    std::size_t shown = 0;
    for (const cluster::Json& f: audit.value("findings", cluster::Json::array())) {
        if (f.value("level", "") == "info" || ++shown > 12) continue;
        text += "\n  " + f.value("level", std::string()) + " " + f.value("kind", std::string()) + " " + f.value("file", std::string())
            + (f.value("line", 0) > 0 ? ":" + std::to_string(f.value("line", 0)) : std::string()) + " - " + f.value("what", std::string())
            + (f.value("text", std::string()).empty() ? std::string() : ": " + f.value("text", std::string()));
    }
    return text;
}

_cold std::string lead_of_(cluster::Manager& manager, const std::string& id)
{
    // the category a session leads (a sub-global), empty: none
    const std::optional<cluster::Snapshot> snap = id.empty() ? std::nullopt : manager.snapshot(id);
    return snap ? snap->spec.lead : std::string();
}

_cold bool asks_jobs_(cluster::Manager& manager, const std::string& id)
{
    const std::optional<cluster::Snapshot> snap = manager.snapshot(id);

    try {
        return snap && cluster::Auth(manager.config()).resolve(snap->spec.backend).provider.driver == "claude";
    } catch (const utils::exception::IException&) {
        return false; // a provider removed since: nothing known of its permissions
    }
}

_cold bool drives_(cluster::Manager& manager, const std::string& id)
{
    // a session with sessions under it: a sub-global (a lead of a category, or made one: session_promote)
    if (!lead_of_(manager, id).empty()) return true;
    const cluster::Forest forest = manager.forest();
    const auto at = forest.find(id);
    return at != forest.end() && at->second.kind == cluster::SessionKind::SubGlobal;
}

_cold bool peers_(const cluster::Config& config)
{
    // the session policy lets a session reach others than its children: siblings, all levels, across the trees
    const cluster::SessionPolicy policy = cluster::policy_parse(config.sessionPolicy).value_or(cluster::SessionPolicy::ParentChild);
    return policy != cluster::SessionPolicy::ParentChild && policy != cluster::SessionPolicy::ParentChildStrict;
}

_cold bool of_category_(cluster::Manager& manager, const std::string& session, const std::string& category)
{
    // a session (not the global one) of this category
    const std::string id = manager.resolve(session);
    const std::optional<cluster::Snapshot> snap = id.empty() || id == GLOBAL_ID ? std::nullopt : manager.snapshot(id);
    return snap && snap->spec.category == category;
}

// why a tool is not one of a sub-session, and who can change it: said to the session, for it to tell the user
_cold static std::string sub_refusal_(const std::string& tool)
{
    static const std::set<std::string> queued = {"task_list", "task_add", "task_cancel", "task_act", "schedule_list", "schedule_add", "schedule_edit", "schedule_cancel", "schedule_act"};
    static const std::set<std::string> peers = {"session_list", "session_status", "session_read", "session_send"};

    if (tool == "heavy_run" || tool == "jobs_add")
        return "[orchestrator] sub_add is off in the settings, or its agent asks no permission for it (in a shell, xcluster-run works as usual): the user changes it";
    if (queued.contains(tool)) return "[agent] sub_read / sub_tasks / sub_schedules in the settings: the user changes them";
    if (peers.contains(tool)) return "the session policy of the settings lets it reach no other session: the user changes it, or ask your parent session";
    if (tool == "ask") return "the settings give its questions to AskUserQuestion: use that one";
    if (tool == "review_request") return "the cross review is off in the settings: the user turns it on";
    if (tool == "image_generate") return "images are off in the settings ([images]): the user turns them on";
    return "it is of the global session (or of a lead session), no setting opens it: say in your answer what you need done";
}

// a sub-session asks: allowed only what the settings open, never a local command, never a prompt into another session (gated on what will run: its options too, any case)
_cold void subGate_(cluster::Manager& manager, const std::string& owner, const cluster::Json& request)
{
    const std::function<void(const std::string&)> refuse = [](const std::string& why) {
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why);
    };
    const std::string tool = request.value("tool", std::string());
    const std::string cmd = arg_(request, "cmd");
    if (owner.empty() || owner == GLOBAL_ID || !manager.snapshot(owner)) refuse("not allowed: a sub-session only");
    if (cmd == "sub_tools") return;
    const std::string lead = lead_of_(manager, owner);
    const bool drives = drives_(manager, owner);
    const cluster::Json allowed = sub_tools_(manager.config(), drives, asks_jobs_(manager, owner)).at("tools");
    if (tool.empty() || std::find(allowed.begin(), allowed.end(), tool) == allowed.end())
        refuse("not allowed: the tool " + tool + " is off for the sub-sessions: " + sub_refusal_(tool));
    if (cmd == "allow") { // a sub-global decides the requests it was given, one at a time; the others are the user's
        const std::string request_id = arg_(request, "request_id");
        if (request_id.empty() || !manager.mayAnswer(owner, manager.resolve(arg_(request, "session")), request_id))
            refuse("not allowed: a session answers only the requests of its sessions it was given (with their request_id)");
        if (arg_(request, "behavior") == "always") refuse("not allowed: a rule kept for good is the user's; allow or deny this one");
    }
    const bool spawn = manager.config().subSpawn;
    const cluster::Json options = request.contains("options") && request["options"].is_object() ? request["options"] : cluster::Json::object();
    // a sub-global: the sessions under it and of its category only (the category of one stays its own), what reaches others refused; the session
    // policy checked after (treeGate_)
    const cluster::Forest forest = manager.forest();
    const std::function<bool(const std::string&)> mine = [&manager, &owner, &lead, &forest](const std::string& session) {
        const std::string id = manager.resolve(session);
        return id == owner || (!lead.empty() && of_category_(manager, session, lead)) || cluster::tree_under(forest, id, owner);
    };
    if (drives && tool.starts_with("session_") && tool != "session_list") {
        if (!mine(arg_(request, "session")))
            refuse("not allowed: a sub-global drives the sessions under it" + (lead.empty() ? std::string() : " and of its category (" + lead + ")") + " only");
        if (tool == "session_describe" && request.contains("category") && cluster::clean_label(request.value("category", std::string())) != lead)
            refuse("not allowed: the category of a session of " + lead + " stays " + lead + " (the global session or the user moves it)");
    }
    if (tool == "task_add") {
        if (spawns_(request) && !spawn) refuse("not allowed: a task that starts a session is off for the sub-sessions ([agent] sub_spawn)");
        if (carries_command_(request)) refuse("not allowed: a sub-session waits for session_idle / git_push / file events; a local command is the user's");
        const std::string target = arg_(request, "target");
        if (!target.empty() && !mine(target)) refuse(lead.empty() ? "not allowed: a sub-session queues tasks for itself (or for a session of its own, spawn)"
            : "not allowed: a sub-global queues tasks for the sessions of " + lead + " only");
    } else if (tool == "schedule_add" || tool == "schedule_edit") {
        if (!arg_(request, "session").empty() && !mine(arg_(request, "session"))) refuse(lead.empty() ? "not allowed: a schedule of a sub-session wakes that sub-session only"
            : "not allowed: a schedule of a sub-global wakes the sessions of " + lead + " only");
        if (carries_command_(request)) refuse("not allowed: a schedule that runs a local command is the user's");
        if (cluster::lower(arg_(request, "action")) == "autonome") refuse("not allowed: the autonomous mode is the user's");
        if ((cluster::lower(arg_(request, "action")) == "spawn" || spawns_(request) || spawns_(options)) && !spawn) refuse("not allowed: a schedule that starts sessions is off for the sub-sessions ([agent] sub_spawn)");
        for (const cluster::Json* where: {&request, &options})
            if (!arg_(*where, "target").empty() && !mine(arg_(*where, "target"))) refuse("not allowed: a sub-session queues tasks for itself");
    } else if (tool == "review_request" && !arg_(request, "session").empty() && !mine(arg_(request, "session"))) {
        refuse(lead.empty() ? "not allowed: a sub-session asks a review of its own changes" : "not allowed: a sub-global asks reviews for the sessions of " + lead + " only");
    } else if (tool == "task_act" && arg_(request, "action") == "force") {
        refuse("not allowed: the limit of parallel sessions is not for a sub-session to lift");
    }
}

_cold void userReleases_(cluster::Manager& manager, const std::string& target, const bool agent)
{
    if (const std::optional<cluster::Snapshot> snap = manager.snapshot(manager.resolve(target)); agent && snap && snap->spec.halted)
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the user stopped " + snap->spec.name
            + " by force: only a prompt of theirs or /continue-work starts it again (your messages wait in its queue)");
}

_cold void treeGate_(cluster::Manager& manager, const std::string& asker, const std::string& cmd, const cluster::Json& request)
{
    // the session policy ([sessions] session_policy, annex_to_global): what a session may do to the other ones (you: everything); its reports and the
    // answers relayed by the core never pass here
    static const std::set<std::string> acting = {"send", "slash", "read", "status", "close", "interrupt", "kill_session", "wait", "model", "mode", "connectors", "allow", "rename", "describe", "pin",
        "unpin", "pin_get", "fork", "restore", "purge", "delete", "rewind", "keep_warm", "unqueue", "send_next", "agent_stop", "work", "transcript","messages", "older",
        "export", "context", "set_context", "todos", "spawn", "task_add", "fanout", "schedule_add", "schedule_edit", "review_request", "lead_push", "cd", "resume", "wipe",
        "background", "edit", "compact_ask", "compact_go"};
    if (asker.empty() || !acting.contains(cmd)) return;
    if (cmd == "allow" && asker == GLOBAL_ID && request.contains("answers") && manager.asking().givenToGlobal(arg_(request, "request_id")))
        return; // questions the user gave the global session: its answers fill the popup (never sent), whatever the tree
    std::vector<std::string> targets;
    const std::function<void(const cluster::Json&, const char*)> take = [&targets](const cluster::Json& from, const char* key) {
        if (from.is_object() && from.contains(key) && from[key].is_string() && !from[key].get<std::string>().empty()) targets.push_back(from[key].get<std::string>());
    };
    take(request, "session");
    take(request, "target");
    if (cmd == "spawn") take(request, "parent");
    if (request.contains("options")) take(request["options"], "target");
    for (const cluster::Json& task: request.value("tasks", cluster::Json::array()))
        take(task, "session");
    if (targets.empty()) return;
    const cluster::Config& config = manager.config();
    const cluster::SessionPolicy policy = cluster::policy_parse(config.sessionPolicy).value_or(cluster::SessionPolicy::ParentChild);
    const cluster::AnnexReach reach = cluster::annex_reach_parse(config.annexToGlobal).value_or(cluster::AnnexReach::None);
    const cluster::Forest forest = manager.forest();
    if (asker == GLOBAL_ID && !forest.contains(asker)) return; // the global session off (--no-global): its tools as the user's, nothing to keep apart
    for (const std::string& named: targets) {
        std::string target;
        try {
            target = manager.resolve(named);
        } catch (const std::exception&) {
            continue; // no such session (a project folder for task_add): the command tells
        }
        if (target == asker || !forest.contains(target)) continue;
        const auto self = forest.find(asker);
        cluster::TreeCall call = cluster::TreeCall::Act;
        if ((cmd == "send" || cmd == "slash") && self != forest.end() && self->second.parent == target) // to its parent: an answer, else a message of its own
            call = manager.answers(asker, target) ? cluster::TreeCall::Answer : cluster::TreeCall::Message;
        const cluster::TreeVerdict verdict = cluster::tree_allows(forest, policy, reach, asker, target, call);
        if (!verdict.ok) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, verdict.why);
        if (cmd == "send" || cmd == "slash") manager.wrote(asker, target);
    }
}

} // namespace end
