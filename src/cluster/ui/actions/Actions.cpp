/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Actions.cpp

File Description:
##  Actions of the front-ends: the actions, what they run, the new sessions
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/actions/ActionsShared.hpp"
#include "cluster/session/External.hpp"
#include "cluster/usage/TokenStats.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/session/Context.hpp"      // cluster::context_cap, context_text
#include "cluster/desktop/Machine.hpp"
#include "cluster/app/StartMenu.hpp"
#include "cluster/tools/Plugins.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/usage/Stats.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/base/Match.hpp"
#include "cluster/base/Paths.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/ui/Vision.hpp"
#include "cluster/base/Cron.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/web/Web.hpp"
#include <filesystem>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cctype>
#include <chrono>
#include <ctime>
#include <regex>
#include <mutex>
#include <set>

namespace cluster::actions_detail { // namespace start

// the share of a window as of now, ~ when tokens were spent since the account told it
_cold std::string account_share_(const cluster::Manager& manager, const std::string& vendor, const cluster::UsageWindow& w)
{
    const std::optional<double> now = manager.usedNow(vendor, w.name);
    return (now ? "~" : "") + std::to_string(static_cast<int>(now.value_or(w.used) * 100 + 0.5)) + "%";
}

// the cost of a session as of now, ~ while a turn runs (its part guessed until the agent tells it)
_cold std::string cost_now_(const cluster::Config& config, const cluster::Snapshot& snap)
{
    return (cluster::running_cost(config, snap) ? "~" : "") + cluster::human_cost(cluster::live_cost(config, snap));
}

// the sizes of Ctrl+K and /context: the default, the presets, one typed; the one of the session marked
_cold void context_actions_(std::vector<cluster::Action>& list, const cluster::Config& config, const cluster::SessionSpec& spec)
{
    const std::vector<std::string> sizes = cluster::context_sizes();
    const std::string current = cluster::context_session_choice(spec.context).value_or("");
    const std::string measured = cluster::context_measured(cluster::context_type(spec));

    list.push_back({"context_size:default", std::string("Context at most: default, the settings") + (current.empty() ? " (current)" : "") + " - now "
        + cluster::context_text(cluster::context_cap(config, spec)) + (measured.empty() ? "" : "; " + measured), "", "", false});
    if (!current.empty() && std::find(sizes.begin(), sizes.end(), current) == sizes.end())
        list.push_back({"context_size:" + current, "Context at most: " + current + " (custom) (current)", "", "", false});
    for (const std::string& size: sizes)
        if (size != "auto") list.push_back({"context_size:" + size, "Context at most: " + size + (size == current ? " (current)" : ""), "", "", false});
    list.push_back({"context_size:custom", "Context at most: Custom... (" + cluster::Config::contextBounds() + ")", "size", current, false});
}

_cold std::string export_file_(const std::string& name)
{
    // the file /export and :w write without a path: one file of the home, not hidden. The name of a session is a text anyone renames, never a path (".claude/CLAUDE": the prompt of every agent)
    std::string file;
    for (const char c: name)
        file += c == '/' || c == '\\' || static_cast<unsigned char>(c) < 32 ? '_' : c;
    file.erase(0, file.find_first_not_of('.'));
    return "~/" + (file.empty() ? std::string("session") : file) + ".md";
}

} // namespace end

/* actions */
_cold std::vector<cluster::Action> cluster::actions(cluster::Manager& manager, const std::string& session)
{
    if (manager.replica()) { // a replica: the palette of its core
        std::vector<cluster::Action> list;
        try {
            for (const cluster::Json& a: manager.call({{"cmd", "actions"}, {"session", session}}))
                list.push_back({a.value("id", std::string()), a.value("title", std::string()), a.value("input", std::string()), a.value("fill", std::string()),
                    a.value("ui", false)});
        } catch (const utils::exception::IException&) {}
        return list;
    }
    const cluster::Config& config = manager.config();
    const std::optional<cluster::Snapshot> snap = session.empty() ? std::nullopt : manager.snapshot(session);
    std::vector<cluster::Action> list = {
        {"settings", "Settings: every option (setup page, like a BIOS)", "", "", true},
        {"plugins", "Plugins: sources (a repository, a folder, a .zip), install / remove, on / off, their files", "", "", true},
        {"awake", manager.stayAwake() ? "Run while asleep: ON (☾ awake) - turn it off, the computer sleeps as usual"
            : "Run while asleep: keep the computer awake while a session works (idle, sleep menu, lid), until turned off", "", "", false},
        {"keep_warm", "Keep this session warm (or not): woken up before its prompt cache expires, ♨ on it", "", "", false},
        {"autonome", "Autonomous mode: you leave, the sessions go on - what they ask decided by [autonome], the screens locked until you quit (twice)", "", "", false},
        {"original", "Original / translated: the answers as the sessions wrote them, or the translated view ([language], display only)", "", "", false},
        {"vision", "Vision: every project at a glance - a card per project, those needing you first (step, summary, sessions); Enter its details, t the timeline (Alt+V)", "", "", false},
        {"helper", "Helper chat (? in the prompt, Alt+C): a read only model beside the sessions - ask it anything about them and xcluster", "", "", false},
        {"improve", "Improve the prompt being written (Alt+I): the helper model rewrites it, before / after - never sends it", "", "", false},
        {"graph", "Graph (terminal): the global session and the sessions around it, moved / zoomed with the mouse or Z Q S D / A E (Alt+G)", "", "", true},
        {"upgrade", "Update xcluster to the newer version installed (the sessions kept, nothing to restart)", "", "", false},
        {"update_session", "Apply to this session the settings it waits for (compaction size, tools; /update session)", "", "", false},
        {"update_sessions", "Apply the waiting settings to every session concerned (a big cost asked first; /update sessions)", "", "", false},
        {"info", "Session info: model, thinking, api / login, cost, limits, everything about the one in focus", "", "", false},
        {"stats", "Statistics: cost and tokens per day / model / provider, sessions ranking, cache, uptime, heatmap, tools, limits (F10)", "", "", false},
        {"tokens", "Token statistics: where the tokens go - by kind, origin (prompts, callbacks, wake-ups...), part of the context, tool; the hot spots (a popup)", "", "", false},
        {"tokens_pdf", "Token statistics exported: a PDF report (every period and breakdown), its path told", "", "", false},
        {"tokens_md", "Token statistics exported: a Markdown report, its path told", "", "", false},
        {"code_mode", "Code mode of the MCP: the mode and why, what the scripts saved, each tool of the global session (a popup)", "", "", false},
        {"code_mode_reset", "Code mode of the MCP: forget what it learned (auto starts over, direct)", "", "", false},
        {"jobs", "Background jobs: what runs (!commands, heavy jobs, tasks, working sessions) with the id to stop it (a popup, /kill <id>)", "", "", false},
        {"agents", "Background work of this session, by kind: agents (its Agent tool), shells, monitors and wake-ups, heavy jobs; open one, stop one (F7)", "", "", true},
        {"shells", "Background shells: the !commands running and the agents and shells of this session (a popup), stop one with /kill", "", "", false},
        {"shells_kill", "Background shells: stop them all", "", "", false},
        {"settings_search", "Settings: search one (its name, its description) and open it", "", "", true},
        {"machine_sync", "Map of this computer: scan again (asks first)", "", "", true},
        {"edit_global_prompt", "System prompt of the global session: edit it", "", "", true},
        {"edit_sessions_prompt", "System prompt of the sub-sessions: edit it (empty: none)", "", "", true},
        {"edit_vocabulary", "Vocabulary of the voice: edit it (proper names heard)", "", "", true},
        {"edit_words", "Voice words: edit them (cancel / send said alone)", "", "", true},
        {"restore_menu", "Reopen a closed session (the trash)", "", "", true},
        {"start_over", "Start over: every sub-session to the trash (restorable), the queued tasks cancelled, a new conversation for the global session",
            "type yes to confirm", "", false},
        {"wipe", "Wipe everything (sensitive): like start over, but nothing kept - every session and the trash deleted for good, their transcripts, "
            "attachments, pictures, prompt history, drafts and the conversations Claude Code kept of them overwritten with zeros, their texts zeroed "
            "in memory", "type wipe to confirm (nothing can be restored)", "", false},
        {"group", std::string("Group the session list by category: ") + (manager.ui("group_by_category", config.groupByCategory ? "true" : "false") == "true" ? "turn off" : "turn on"), "", "", true},
        {"taxonomy_parent", "Taxonomy: set the parent of a category / tag (the graph and the grouped list nest by it; none: under global)", "node [parent]", "", false},
        {"taxonomy_rename", "Taxonomy: rename a category / tag (on every session)", "node new-name", "", false},
        {"taxonomy_merge", "Taxonomy: merge a category / tag into another", "node into", "", false},
        {"taxonomy_delete", "Taxonomy: delete a node (its children go to its parent; the sessions keep the label)", "node", "", false},
        {"vim", std::string("Vim mode of the prompt: ") + (manager.ui("vim", config.vim ? "true" : "false") == "true" ? "turn off" : "turn on"), "", "", true},
        {"new_session", "New session: folder [backend] (empty: a scratch session)", "folder [backend]", "", false},
        {"new_project", "New session on a project of this computer (search it by its name)", "", "", true},
        {"tasks_view", "Tasks: the todo lists of the sessions, the task queue, the schedules", "", "", false},
        {"sched_new", "Schedule a prompt… (at a time or repeated: to the global session, this one, another or a new one)", "", "", false},
        {"send", "Send a prompt to the session", "prompt", "", false},
    };

    if (snap) {
        if (const cluster::Permission* p = snap->firstAsked()) {
            list.push_back({"allow", "Allow: " + cluster::one_line(p->tool + " " + p->description, 70), "", "", false});
            list.push_back({"always", "Always allow (this rule)", "", "", false});
            list.push_back({"deny", "Deny the permission", "", "", false});
            list.push_back({"ask_later", "Answer later: it goes to the pending list, the session goes on", "", "", false});
        }
        for (const cluster::Permission& p: snap->permissions)
            if (p.hidden) list.push_back({"ask_open:" + p.requestId, "Pending (put on later), answer now: " + cluster::one_line(p.tool + " " + p.description, 70), "", "", false});
        list.push_back({"interrupt", "Interrupt the running turn", "", "", false});
        list.push_back({"kill_session", "Kill session: session stays open, its agent is stopped by force", "", "", false});
        list.push_back({"rename", "Rename the session", "name", snap->spec.name, false});
        list.push_back({"describe", "Describe the session (its short description: " + (snap->spec.summary.empty() ? std::string("none yet") : cluster::one_line(snap->spec.summary, 50)) + ")",
            "a few words (empty: written again)", snap->spec.summary, false});
        list.push_back({"category", "Category of the session (" + (snap->spec.category.empty() ? std::string("none") : snap->spec.category) + "): one word, empty removes it",
            "bugfix, docs, feature...", snap->spec.category, false});
        list.push_back({"tags", "Tags of the session (" + (snap->spec.tags.empty() ? std::string("none") : cluster::label_text(snap->spec)) + "): words separated by spaces or commas",
            "a b c", cluster::join_labels(snap->spec.tags), false});
        if (snap->spec.backend.starts_with("anthropic") || snap->spec.backend.starts_with("claude")) { // api | auth: how it is billed
            const bool api = manager.authKind(snap->spec.backend) == "api";
            list.push_back({"backend:anthropic", std::string("Billing: auth - the Claude Code login, a subscription") + (api ? "" : " (current)"), "", "", false});
            list.push_back({"backend:anthropic-api", std::string("Billing: api - an Anthropic API key, per token (the key: F9 > Accounts)") + (api ? " (current)" : ""), "", "", false});
        }
        for (const auto &[mode, description]: cluster::permission_modes())
            list.push_back({"mode:" + mode, "Permission mode: " + mode + (snap->spec.mode == mode ? " (current)" : "") + " - " + description, "", "", false});
        try {
            const cluster::ModelInfo info = cluster::model_info(manager, session);
            for (const auto &[model, description]: info.models)
                list.push_back({"model:" + model, "Model: " + model + (info.model == model ? " (current)" : "") + (info.defaultModel == model ? " (default)" : "") + " - " + description, "", "", false});
            list.push_back({"model", "Model: another one (any id of the provider)", "model", info.model, false});
            if (info.driver == "claude") cluster::actions_detail::context_actions_(list, manager.config(), snap->spec);
            if (!info.efforts.empty()) list.push_back({"effort:default", std::string("Effort (thinking): default of the agent") + (info.effort.empty() || info.effort == "default" ? " (current)" : "") + (info.defaultEffort.empty() ? " (default)" : ""), "", "", false});
            for (const std::string& level: info.efforts)
                list.push_back({"effort:" + level, "Effort (thinking): " + level + (info.effort == level ? " (current)" : "") + (info.defaultEffort == level ? " (default)" : ""), "", "", false});
        } catch (const utils::exception::IException&) {} // an unknown provider: no choice
        const std::string kind = cluster::kind_name(cluster::kind_of(snap->spec)); // a view preference: shared by the sessions of its kind
        for (const char* panel: {"skills", "tokens", "context", "cost", "usage", "git", "diff", "tools", "files", "tasks"})
            list.push_back({std::string("panel:") + panel, std::string("Panel ") + panel + (snap->spec.panels.contains(panel) ? ": hide" : ": show") + " (every " + kind + " session)",
                "", "", false});
        // a !command waiting: given to the agent or not
        if (manager.ui("share", "") == session) {
            list.push_back({"share:yes", "Give the !command and its output to the agent: this time", "", "", false});
            list.push_back({"share:always", "Give it to the agent: always (not asked again)", "", "", false});
            list.push_back({"share:no", "Not given to the agent: this time", "", "", false});
            list.push_back({"share:never", "Never given to the agent (not asked again)", "", "", false});
        }
        // a model / mode / effort picked: where it applies (this session first: Enter at once)
        if (const std::string pending = manager.ui("apply", ""); !pending.empty()) {
            const std::string what = pending.substr(0, pending.find(':')) + " " + pending.substr(pending.find(':') + 1);
            const std::vector<cluster::Snapshot> subs = manager.listLight(false);
            list.push_back({"apply:here", "Apply " + what + " to this session (" + snap->spec.name + ")", "", "", false});
            if (!snap->spec.global) list.push_back({"apply:global", "Apply " + what + " to the global session", "", "", false});
            list.push_back({"apply:subs", "Apply " + what + " to every sub-session (" + std::to_string(subs.size()) + ")", "", "", false});
            list.push_back({"apply:all", "Apply " + what + " to every session (" + std::to_string(subs.size() + 1) + ")", "", "", false});
            list.push_back({"apply:new", "Apply " + what + " to the next new sub-sessions (their default)", "", "", false});
            for (const cluster::Snapshot& other: subs)
                if (other.spec.id != session)
                    list.push_back({"apply:" + other.spec.id, "Apply " + what + " to " + other.spec.name + " only", "", "", false});
        }
        if (!snap->spec.global) {
            list.push_back({"cd", "Move the session to another folder", "folder", snap->spec.cwd, false});
            list.push_back({"close_session", "Close the session (to the trash)", "", "", false});
            if (snap->queued > 0)
                list.push_back({"send_next", "Send the next queued prompt now (the running turn interrupted): " + cluster::one_line(snap->queue.empty() ? std::string() : snap->queue.front(), 50),
                    "", "", false});
            const std::string can = cluster::resumable(*snap);
            list.push_back({"resume", can == "retry" ? "Retry now (the API error waits for its retry)" : can == "failed" ? "Retry the turn which failed"
                : can == "continue" ? "Continue the session (interrupted)"
                : "Continue the session (\"continue\" sent)", "", "", false});
        } else {
            list.push_back({manager.remote() ? "remote_off" : "remote_on", manager.remote() ? "Remote Control: off (back here)" : "Remote Control: on (claude.ai / app)", "", "", false});
        }
        list.push_back({"export", "Export the conversation to Markdown", "file", cluster::actions_detail::export_file_(snap->spec.name), false});
        list.push_back({"where_folder", "Open its folder (" + cluster::short_path(snap->spec.cwd) + ")", "", "", false});
        list.push_back({"where_terminal", "Open a terminal in its folder (" + cluster::short_path(snap->spec.cwd) + ")", "", "", false});
        if (!snap->spec.global && !snap->spec.claudeId.empty() && snap->spec.backend.substr(0, snap->spec.backend.find('/')) != "codex")
            list.push_back({"fork", "Fork the session (a copy of its conversation, each one goes on apart)", "", "", false});
        // the pin of its view: removed, or the last answer pinned
        if (snap->spec.pin.is_object()) list.push_back({"unpin", "Unpin: " + snap->spec.pin.value("title", std::string("the pinned item")), "", "", false});
        list.push_back({"pin_last", "Pin the last answer (kept at the bottom of the view)", "", "", false});
        // its displays: tick, click, fill, play (the last 30)
        std::size_t seen = 0;
        for (auto it = snap->entries.rbegin(); it != snap->entries.rend() && seen < 30; ++it) {
            if (it->kind != cluster::EntryKind::Display) continue;
            ++seen;
            const cluster::Json d = cluster::json_parse(it->text, nullptr, false);
            if (!d.is_object()) continue;
            const std::string id = d.value("id", std::string());
            const std::string type = d.value("type", std::string());
            const std::string title = d.value("title", type);
            if (type == "checklist")
                for (std::size_t i = 0; i < d["items"].size(); ++i)
                    list.push_back({"display_tick:" + id + ":" + std::to_string(i), std::string(d["items"][i].value("done", false) ? "Untick: " : "Tick: ")
                        + cluster::one_line(d["items"][i].value("text", std::string()), 60) + " (" + title + ")", "", "", false});
            if (!(snap->spec.pin.is_object() && snap->spec.pin.value("id", std::string()) == id))
                list.push_back({"pin_display:" + id, "Pin: " + title + " (" + type + ")", "", "", false});
            if (type == "actions")
                for (std::size_t i = 0; i < d["buttons"].size(); ++i)
                    list.push_back({"display_click:" + id + ":" + std::to_string(i), "Action: " + d["buttons"][i].value("label", std::string())
                        + (d["buttons"][i].contains("clicked") ? " (again)" : ""), "", "", false});
            if (type == "form" && !d.value("submitted", false)) {
                std::string fill;
                for (const cluster::Json& field: d["fields"])
                    fill += (fill.empty() ? "" : "; ") + field.value("name", std::string()) + "=" + (field.contains("value") ? (field["value"].is_string()
                        ? field["value"].get<std::string>() : field["value"].dump(-1, ' ', false, cluster::JSON_LENIENT)) : "");
                list.push_back({"display_form:" + id, "Fill the form: " + title, "name=value; ...", fill, false});
            }
            if (type == "audio") list.push_back({"display_play:" + id, "Play: " + title, "", "", false});
        }
    }
    for (const cluster::Snapshot& s: manager.listLight(false)) // the sessions with a category or tags: found by them (#tag, the category)
        if (!s.spec.global && (!s.spec.category.empty() || !s.spec.tags.empty())) {
            std::string labels; // $category, the nodes above it, #tags: each form finds it
            if (!s.spec.category.empty())
                for (const std::string& node: manager.taxonomy().path(s.spec.category))
                    labels += "$" + node + " ";
            for (const std::string& tag: s.spec.tags)
                labels += "#" + tag + " ";
            list.push_back({"focus:" + s.spec.id, "Open " + s.spec.name + " · " + cluster::trim(labels), "", "", false});
        }
    // the archived sessions and the conversations of the other agents: behind their own lists, not one entry each here
    list.push_back({"trash_view", "Archived sessions… (" + std::to_string(manager.trash().size()) + ": restore, delete for good, empty the trash)", "", "", false});
    list.push_back({"importer", "Import a session from another agent… (Claude Code, Codex, Qwen Code, opencode)", "", "", false});
    for (const auto &[name, profile]: config.profiles)
        list.push_back({"profile:" + name, "New session from the profile " + name, "", "", false});
    list.push_back({"task_add", "Queue a task: [target |] prompt", "task", "", false});
    list.push_back({"jobs_scan", "Orchestrator: scan this computer (cores, RAM, swap, GPU, power)", "", "", false});
    list.push_back({"search", "Search in the history", "text", "", false});
    list.push_back({"docs", "Docs: open the documentation (a word to search it)", "Search the documentation (empty: the home page)", "", false});
    for (const std::string& screen: cluster::docs_screens()) // the help of each screen of the app
        list.push_back({"docs:" + screen, "Docs: " + screen, "", "", false});
    list.push_back({"transcript_top", "Go to the start of the transcript", "", "", false});
    list.push_back({"transcript_bottom", "Go to the end of the transcript", "", "", false});
    list.push_back({"providers", "Providers / backends: state", "", "", false});
    for (const cluster::Provider& p: manager.auth().providers()) {
        if (p.auth == cluster::AuthKind::Key) {
            list.push_back({"auth_key:" + p.name, "Provider " + p.name + ": store the API key", "API key", "", false});
            list.push_back({"auth_logout:" + p.name, "Provider " + p.name + ": remove the API key", "", "", false});
        } else if (p.auth == cluster::AuthKind::Login) {
            list.push_back({"auth_login:" + p.name, "Provider " + p.name + ": log in (" + cluster::one_line(manager.auth().loginCommand(p).empty() ? "" : manager.auth().loginCommand(p)[0], 20) + ")", "", "", true});
            list.push_back({"auth_logout:" + p.name, "Provider " + p.name + ": log out", "", "", true});
        }
    }
    if (const cluster::Web* web = manager.web()) {
        const cluster::WebStatus status = web->status();
        list.push_back({status.on ? "web_off" : "web_on", status.on ? "Web access: close (" + status.url + ")" : "Web access: open (a browser of this network, a code)", "", "", false});
        // its devices: connected, trusted, banned (the trusted / banned ones edited while it is closed too)
        list.push_back({"web_devices", "Web devices: connected, trusted, banned (kick, trust no more, ban / unban)", "", "", true});
        if (status.on) {
            list.push_back({"web_show", "Web access: address and code (" + status.url + ", " + status.pin + ")", "", "", false});
            list.push_back({"web_pin", "Web access: a new code", "", "", false});
            if (status.https) list.push_back({"web_trust_ca", "Web access: trust its certificate on this computer (no browser warning; asks the password)", "", "", false});
            for (const cluster::WebDevice& d: status.devices) {
                if (d.state == "waiting") {
                    list.push_back({"web_approve:" + d.id + ":allow", "Web: allow " + d.name + " (" + d.address + ")", "", "", false});
                    list.push_back({"web_approve:" + d.id + ":trust", "Web: allow and trust " + d.name + " (" + d.address + ")", "", "", false});
                    list.push_back({"web_approve:" + d.id + ":deny", "Web: deny " + d.name + " (" + d.address + ")", "", "", false});
                } else if (d.state == "connected") {
                    list.push_back({"web_kick:" + d.id, "Web: disconnect " + d.name + " (" + d.address + ")", "", "", false});
                }
            }
            if (!status.client.empty()) list.push_back({"web_kick", "Web access: disconnect every device (a new code)", "", "", false});
            for (const cluster::WebDevice& d: status.trusted)
                list.push_back({"web_untrust:" + d.id, "Web: trust " + d.name + " no more (the code asked again)", "", "", false});
        }
    }
    list.push_back({"voice_toggle", "Voice: listen / stop (push-to-talk)", "", "", false});
    list.push_back({"voice_confirm", "Voice: send the transcription now", "", "", false});
    list.push_back({"voice_cancel", "Voice: drop the transcription", "", "", false});
    list.push_back({"voice_edit", "Voice: correct the transcription", "text", "", false});
    list.push_back({"mute", "Voice: stop speaking", "", "", false});
    list.push_back({"voice_setup", "Voice: what is missing to set it up", "", "", false});
    for (const char* layout: {"list", "grid", "tabs", "hub"})
        list.push_back({std::string("layout:") + layout, std::string("Layout: ") + layout, "", "", true});
    for (const auto &[name, style]: config.styles)
        list.push_back({"style:" + name, "Style: " + name + (style.dark ? " (dark)" : " (light)"), "", "", true});
    list.push_back({"purge", "Empty the expired sessions of the trash", "", "", false});
    list.push_back({"config", "Open the config file (path)", "", "", false});
    list.push_back({"instance", "Switch instance: another xcluster of this computer (the main one, the independent ones)…", "", "", true});
    list.push_back({"quit", "Quit xcluster (sessions kept for the next run)", "", "", true});
    return list;
}

_cold void cluster::new_session_folder(cluster::Manager& manager, cluster::SpawnRequest& request)
{
    if (!cluster::trim(request.cwd).empty() || !request.profile.empty()) return;
    const std::optional<cluster::SessionKind> kind = request.kind.empty() ? std::nullopt : cluster::kind_parse(request.kind);
    if ((!kind && request.parent.empty()) || kind == cluster::SessionKind::Annex) {
        request.scratch = true;
    } else if (kind == cluster::SessionKind::Global) {
        request.cwd = "~";
    } else {
        const std::optional<cluster::Snapshot> above = manager.snapshot(request.parent.empty() ? std::string(GLOBAL_ID) : request.parent);
        request.cwd = above ? above->spec.cwd : "~";
    }
}

_cold cluster::SpawnRequest cluster::new_session_request(cluster::Manager& manager, const std::string& input)
{
    cluster::SpawnRequest request;
    const std::string text = cluster::trim(input);
    if (text.starts_with("{")) {
        const cluster::Json form = cluster::Json::parse(text, nullptr, false);
        if (!form.is_object()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "the form of a new session is not JSON");
        const std::function<std::string(const char*)> field = [&form](const char* key) {
            return form.contains(key) && form[key].is_string() ? cluster::trim(form[key].get<std::string>()) : std::string();
        };
        request.cwd = field("cwd");
        request.name = field("name");
        request.backend = field("backend");
        const std::string kind = cluster::lower(field("kind").substr(0, field("kind").find(' '))); // "session (annex)": session
        const std::optional<cluster::SessionKind> parsed = kind.empty() ? std::optional<cluster::SessionKind>(cluster::SessionKind::Annex) : cluster::kind_parse(kind);
        if (!parsed) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "kind: global, sub-global, sub-session or session (not " + kind + ")");
        request.kind = cluster::kind_name(*parsed);
        const std::string parent = field("parent").substr(0, field("parent").find(' ')); // "s4 · lead (sub-global)": s4
        if (*parsed == cluster::SessionKind::SubGlobal || *parsed == cluster::SessionKind::SubSession)
            request.parent = manager.resolve(parent.empty() ? std::string(GLOBAL_ID) : parent);
    } else {
        const std::vector<std::string> parts = cluster::split(text, ' ');
        if (!parts.empty()) request.cwd = parts[0];
        if (parts.size() > 1) request.backend = parts[1];
    }
    cluster::new_session_folder(manager, request);
    return request;
}

_cold cluster::Json cluster::new_session_kinds(const bool parents)
{
    // the line under the kind chosen in the form of a new session (terminal, window, web)
    const std::string none = "none here: no global / sub-global to be its parent";
    return {{"annex", "on its own, no parent: talks with the global session only"},
        {"sub-session", parents ? "a worker under a global or a sub-global (its parent below)" : none},
        {"sub-global", parents ? "leads its own sub-sessions, under a global (its parent below)" : none},
        {"global", "an extra global session: dispatches to the others"}};
}

_cold std::vector<std::string> cluster::new_session_parents(cluster::Manager& manager)
{
    std::vector<std::string> out;
    const cluster::Forest forest = manager.forest();
    for (const cluster::Snapshot& snap: manager.list(true)) {
        const auto at = forest.find(snap.spec.id);
        if (at == forest.end() || !cluster::kind_has_children(at->second.kind)) continue;
        const std::string line = snap.spec.id + " · " + snap.spec.name + " (" + cluster::kind_name(at->second.kind) + ")";
        if (snap.spec.id == GLOBAL_ID) out.insert(out.begin(), line);
        else out.push_back(line);
    }
    return out;
}

_cold static cluster::ActionResult run_action_(cluster::Manager& manager, cluster::Voice& voice, const std::string& id,
    const std::string& session, const std::string& input)
{
    if (manager.replica()) { // a replica: run by its core (its voice, its sessions)
        cluster::ActionResult result;
        try {
            const cluster::Json r = manager.call({{"cmd", "action"}, {"id", id}, {"session", session}, {"input", input}, {"ui", true}});
            result = {r.value("message", std::string()), r.value("error", false), r.value("focus", std::string()), r.value("ui", std::string())};
        } catch (const utils::exception::IException& e) {
            result = {e.info(), true, "", ""};
        }
        return result;
    }
    const std::string arg = id.find(':') == std::string::npos ? "" : id.substr(id.find(':') + 1);
    const std::string base = id.substr(0, id.find(':'));
    cluster::ActionResult result;

    try {
        if (base == "vision") { // every project at a glance (its own view)
            cluster::actions_detail::vision_result_(manager, result);
        } else if (base == "helper") { // the helper chat: its panel in the interface
            result.ui = "helper";
        } else if (base == "improve") { // the prompt being written rewritten: the panel of the interface
            result.ui = "improve";
        } else if (base == "original") { // the translated view of this interface: the originals, or the translations again
            manager.translator().showOriginals(!manager.translator().originals());
            manager.bump();
            result.message = manager.translator().originals() ? std::string("the originals shown (the translated view: Ctrl+K > Original again)")
                : "the translated view: " + manager.translator().state();
            result.ui = "message";
        } else if (base == "autonome") { // the autonomous mode: its activation popup (options given: at once)
            result.message = cluster::actions_detail::autonome_run_(manager, session, input);
            if (!result.message.empty()) result.ui = "message"; // empty: its popup follows, nothing over it
        } else if (base == "awake") { // run while asleep: toggled by the user (its popup says it)
            result.message = manager.setStayAwake("toggle");
            result.ui = "message";
        } else if (base == "new_session") {
            const cluster::SpawnRequest request = cluster::new_session_request(manager, input);
            result.focus = manager.spawn(request);
            result.message = "session " + result.focus + " started" + (request.scratch ? " (a scratch folder of its own)" : "");
        } else if (base == "send") {
            // a local /command runs like typed in the prompt, the others go to the agent
            const std::optional<cluster::ActionResult> local = cluster::run_slash(manager, session, cluster::trim(input));
            if (local) result = *local;
            else manager.send(session, input);
            manager.addHistory({input, {}, {}}, session);
        } else if (base.starts_with("taxonomy_")) {
            const std::vector<std::string> parts = cluster::split(cluster::trim(input), ' ');
            const std::string kind = base.substr(9); // parent | rename | merge | delete
            if (parts.empty() || parts[0].empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "give the node first: <node> [parent]");
            if ((kind == "rename" || kind == "merge") && parts.size() < 2) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "give <node> <" + std::string(kind == "rename" ? "new name" : "into") + ">");
            manager.taxonomyEdit(kind == "parent" ? "set_parent" : kind, parts[0], parts.size() > 1 ? parts[1] : "", false);
            result.message = "taxonomy: " + kind + " " + parts[0];
        } else if (base == "group") {
            const bool on = manager.ui("group_by_category", manager.config().groupByCategory ? "true" : "false") != "true";
            manager.setUi("group_by_category", on ? "true" : "false");
            result.message = on ? "the list grouped by category" : "the list in its order";
        } else if (base == "vim") {
            const bool on = manager.ui("vim", manager.config().vim ? "true" : "false") != "true";
            manager.setUi("vim", on ? "true" : "false");
            result.message = on ? "vim mode on (Esc: Normal, i: Insert)" : "vim mode off";
        } else if (base == "ask_later") {
            result.message = manager.askLater(session);
        } else if (base == "ask_open") {
            result.message = manager.askOpen(session, arg);
        } else if (base == "allow" || base == "always" || base == "deny") {
            manager.answer(session, "", base);
            result.message = base == "deny" ? "denied" : "allowed";
        } else if (base == "interrupt") {
            manager.interrupt(session);
            voice.mute(); // the answer stopped: its reading too
        } else if (base == "kill_session") {
            const std::string said = manager.killSession(session);
            voice.mute();
            result.message = said.substr(0, said.find('\n'));
        } else if (base == "send_next") {
            manager.sendNext(session);
            result.message = "the next queued prompt sent now";
        } else if (base == "resume") {
            result.message = manager.resume(session);
        } else if (base == "rename") {
            manager.rename(session, input);
        } else if (base == "describe") {
            manager.describe(session, input);
            result.message = cluster::trim(input).empty() ? "its description written again" : "described";
        } else if (base == "category") {
            manager.label(session, cluster::trim(input), std::nullopt);
            result.message = cluster::trim(input).empty() ? "category removed" : "category set";
        } else if (base == "tags") {
            manager.label(session, std::nullopt, cluster::split_tags(input));
            result.message = cluster::split_tags(input).empty() ? "tags removed" : "tags set";
        } else if (base == "backend") {
            manager.setBackend(session, arg);
            result.message = "billing: " + manager.authKind(arg);
        } else if (base == "context_size") {
            if (arg == "custom" && cluster::trim(input).empty())
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "context: " + cluster::context_expected());
            result.message = manager.setContext(session, arg.empty() || arg == "custom" ? input : arg);
        } else if (base == "mode" || base == "model" || base == "effort") {
            // the value picked: where it applies is asked next (Enter at once: this session)
            const std::string value = arg.empty() ? cluster::trim(input) : arg;
            if (value.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no " + base);
            manager.setUi("apply", base + ":" + value);
            result.ui = "pick:apply:";
        } else if (base == "share") {
            result.message = manager.shareShell(session, arg);
            manager.setUi("share", "");
        } else if (base == "apply") {
            const std::string pending = manager.ui("apply", "");
            if (pending.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "nothing to apply");
            const std::string kind = pending.substr(0, pending.find(':'));
            const std::string value = pending.substr(pending.find(':') + 1);
            // a model on loaded contexts: asked first (Cancel the default), their size told
            const std::pair<std::int64_t, int> reload = kind == "model" ? cluster::model_reload(manager, value, arg, session) : std::pair<std::int64_t, int>{0, 0};
            if (reload.first > 0) {
                manager.setUi("model_warn", arg.empty() ? std::string("here") : arg);
                result.message = cluster::actions_detail::model_warn_text_(value, reload);
                result.ui = "pick:model_warn:" + manager.resolve(session);
            } else {
                result.message = manager.applyTo(kind, value, arg, session);
                manager.setUi("apply", "");
            }
        } else if (base == "model_go") { // the model changed anyway: its loaded contexts read again
            const std::string pending = manager.ui("apply", "");
            const std::string scope = manager.ui("model_warn", "");
            if (!pending.starts_with("model:") || scope.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no model change asked");
            result.message = manager.applyTo("model", pending.substr(6), scope, session);
            manager.setUi("apply", "");
            manager.setUi("model_warn", "");
        } else if (base == "panel") {
            manager.togglePanel(session, arg);
        } else if (base == "cd") {
            manager.cd(session, input);
        } else if (base == "new" && !arg.empty()) {
            result.focus = manager.spawn({arg, "", "", "", "", "", ""});
            result.message = "session " + result.focus + " started in " + cluster::short_path(arg);
        } else if (base == "focus") {
            result.focus = arg;
        } else if (base == "tasks_view") {
            result.focus = TASKS_ID;
        } else if (base == "task_act" || base == "sched_act") {
            const std::size_t colon = arg.rfind(':');
            const std::string target = arg.substr(0, colon);
            const std::string what = colon == std::string::npos ? "" : arg.substr(colon + 1);
            result.message = base == "task_act" ? manager.taskAct(target, what, cluster::trim(input)) : manager.scheduleAct(target, what, cluster::trim(input));
        } else if (base == "sched_edit") {
            const std::size_t colon = arg.rfind(':');
            const std::string field = colon == std::string::npos ? "" : arg.substr(colon + 1);
            const cluster::Json patch = {{field == "when" || field == "text" || field == "every" || field == "cron" ? field : "text", cluster::trim(input)}};
            const cluster::Json done = manager.scheduleEdit(arg.substr(0, colon), patch);
            result.message = "schedule " + arg.substr(0, colon) + " changed: next " + done.value("at", std::string("-"));
        } else if (base == "trash_view") { // the archived sessions: their list
            result.ui = "pick:trash:";
        } else if (base == "trash_item") { // one of them: restore / delete for good
            result.ui = "pick:trash_item:" + arg;
        } else if (base == "importer") { // the other agents, by agent
            result.ui = "pick:importer:";
        } else if (base == "importer_agent") { // the conversations of one agent
            result.ui = "pick:importer_agent:" + arg;
        } else if (base == "sched_new") { // 1. to whom (the global session first: the default)
            result.ui = "pick:sched_to:" + manager.resolve(session);
        } else if (base == "sched_pick") { // ... another session: the list
            result.ui = "pick:sched_session:";
        } else if (base == "sched_when") { // 2. when; a new session: its folder checked now
            std::string target = arg;
            if (target == "new") {
                if (cluster::trim(input).empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "the folder of the new session");
                target = "new=" + cluster::resolve_folder(cluster::trim(input)).string();
            }
            result.ui = "pick:sched_how:" + target;
        } else if (base == "sched_text") { // 3. its time checked, then the prompt
            const cluster::Json rule = cluster::actions_detail::sched_rule_(arg.substr(arg.find('|') + 1), cluster::trim(input));
            (void)manager.addScheduleJson(cluster::actions_detail::sched_options_(arg.substr(0, arg.find('|')), rule, "check"), "", true); // refused now, not after the prompt
            result.ui = "pick:sched_make:" + arg + "|" + cluster::trim(input);
        } else if (base == "sched_make") { // 4. made
            const std::vector<std::string> parts = cluster::split(arg, '|');
            if (parts.size() < 3 || cluster::trim(input).empty())
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "the prompt to send is empty");
            std::string value = parts[2];
            for (std::size_t i = 3; i < parts.size(); ++i)
                value += "|" + parts[i];
            const cluster::Json made = manager.addScheduleJson(cluster::actions_detail::sched_options_(parts[0], cluster::actions_detail::sched_rule_(parts[1], value), cluster::trim(input)));
            std::string rule = "-";
            for (const cluster::Schedule& w: manager.schedules())
                if (w.id == made.value("id", std::string())) rule = cluster::schedule_rule(w);
            result.message = "schedule " + made.value("id", std::string()) + " made: " + rule + " · next " + made.value("next", std::string("-"))
                + " (Tasks: its list, pause, edit, cancel)";
        } else if (base == "task_menu") {
            result.ui = "pick:task:" + arg;
        } else if (base == "sched_menu") {
            result.ui = "pick:sched:" + arg;
        } else if (base == "job_act") { // a heavy job (the orchestrator): kill | stop | resume | prio_up | prio_down | first
            const std::size_t colon = arg.rfind(':');
            const std::string target = arg.substr(0, colon);
            const std::string what = colon == std::string::npos ? "" : arg.substr(colon + 1);
            if (what == "kill") {
                result.message = manager.jobsCommand("job_kill", {{"id", target}, {"reason", cluster::trim(input)}}).value("message", std::string("killed"));
            } else if (what == "stop" || what == "resume") {
                result.message = manager.jobsCommand("job_" + what, {{"id", target}}).value("message", what);
            } else if (what == "prio_up" || what == "prio_down" || what == "first") {
                const int current = manager.jobsCommand("job_status", {{"id", target}}).value("prio", 0);
                result.message = manager.jobsCommand("job_prio", {{"id", target}, {"prio", what == "first" ? 10 : current + (what == "prio_up" ? 1 : -1)}}).value("message", std::string("priority changed"));
            } else {
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "kill | stop | resume | prio_up | prio_down | first");
            }
        } else if (base == "jobs_scan") {
            result.message = manager.jobsCommand("hardware_scan").value("text", std::string("scanned"));
        } else if (base == "cancel") {
            if (!manager.ui("model_warn", "").empty()) { // a model change cancelled: forgotten (its places to apply no longer offered)
                manager.setUi("model_warn", "");
                manager.setUi("apply", "");
            }
            result.message = "nothing changed";
        } else if (base == "instance") {
            result.ui = "pick:instance:";
        } else if (base == "instance_open") {
            result.ui = "instance:" + arg; // taken by the interface itself
        } else if (base == "delete_ask") {
            result.ui = "pick:delete:" + arg; // its confirmation (yes / no)
        } else if (base == "delete_session") {
            // closed, then out of the trash: its conversation gone
            const std::optional<cluster::Snapshot> gone = manager.snapshot(arg);
            const std::string target = gone ? gone->spec.id : arg;
            manager.close(target);
            manager.purge(target);
            result.message = (gone ? gone->spec.name : arg) + " deleted for good";
            result.focus = GLOBAL_ID;
        } else if (base == "close_session") {
            manager.close(session);
            result.message = "closed (restorable from the palette)";
            result.focus = GLOBAL_ID;
        } else if (base == "where_folder" || base == "where_terminal") {
            const std::optional<cluster::Snapshot> where = manager.snapshot(session);
            if (!where) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session " + session);
            const std::filesystem::path folder = cluster::expand_home(where->spec.cwd);
            if (base == "where_folder") {
                cluster::open_folder(folder);
                result.message = "opened " + folder.string();
            } else {
                const std::string terminal = cluster::open_terminal(folder);
                result.message = terminal.empty() ? "no terminal found (ptyxis, gnome-terminal, kitty, konsole, alacritty, xterm...)" : terminal + " opened in " + folder.string();
                result.error = terminal.empty();
            }
        } else if (base == "docs") {
            // the documentation online: a word searched (its best page opened), else the page of a screen (docs:settings) or the home page
            std::string target = arg;
            if (!arg.empty() && cluster::docs_page(arg) == "index.html") { // not a page or a screen: a search, its best hit
                const cluster::Json found = cluster::docs_search(arg, "en", 1);
                if (!found["results"].empty()) target = found["results"][0].value("u", std::string());
            }
            const cluster::DocOpened opened = cluster::docs_open(target);
            result.message = (opened.opened ? "docs opened: " : "docs, no display: open ") + opened.url;
        } else if (base == "web_trust_ca") {
            // xcluster web trust-ca in the background (the window of the password), its end told
            cluster::guarded([&manager]() {
                const cluster::Captured done = cluster::capture({cluster::self_exe().string(), "web", "trust-ca"}, "", 300);
                manager.notice(GLOBAL_ID, done.code == 0 ? "web: its certificate trusted by this computer (restart the browser: no warning)"
                    : "web: certificate not trusted (" + cluster::one_line(done.out, 160) + ")", done.code != 0);
            }).detach();
            result.message = "web: the password asked by its window...";
        } else if (base == "web_approve" || base == "web_untrust" || (base == "web_kick" && !arg.empty())) {
            cluster::Web* web = manager.web();
            if (web == nullptr) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no web access here");
            if (base == "web_approve") {
                const std::size_t colon = arg.rfind(':');
                web->approve(arg.substr(0, colon), arg.substr(colon + 1));
                result.message = "web: " + arg.substr(colon + 1) + (arg.substr(colon + 1) == "deny" ? "" : "ed");
            } else if (base == "web_untrust") {
                web->untrust({arg});
                result.message = "web: trusted no more";
            } else {
                web->kick({arg});
                result.message = "web: disconnected";
            }
        } else if (base == "web_on" || base == "web_off" || base == "web_pin" || base == "web_kick" || base == "web_show") {
            cluster::Web* web = manager.web();
            if (web == nullptr) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no web access here");
            if (base == "web_on" || base == "web_off") web->setOn(base == "web_on");
            if (base == "web_on" || base == "web_off") web->tick();
            if (base == "web_pin") web->renewPin();
            if (base == "web_kick") web->kick();
            const cluster::WebStatus status = web->status();
            result.message = status.on ? "open " + status.url + " on a device of this network, code " + status.pin
                + (status.client.empty() ? "" : " (" + status.client + " connected)") + " (click the code: copied)"
                + (status.https ? "; certificate SHA-256 " + status.fingerprint.substr(0, 23) + "... (the browser shows it)" : "")
                : status.error.empty() ? "web access closed" : "web access: " + status.error;
        } else if (base == "import") {
            // used less than 2 min ago: maybe still open elsewhere, a copy (Claude Code)
            const std::size_t colon = arg.find(':');
            const std::optional<cluster::Conversation> found = cluster::external_conversation(arg.substr(0, colon), arg.substr(colon + 1));
            const bool recent = found && cluster::now() - found->updated < 120;
            result.focus = manager.importConversation(arg.substr(0, colon), arg.substr(colon + 1), "", recent);
            result.message = std::string("opened") + (recent && found->agent == "claude" ? " as a copy (used less than 2 min ago: maybe still open elsewhere)" : "");
        } else if (base == "display_tick" || base == "display_click" || base == "display_play") {
            const std::size_t colon = arg.rfind(':');
            const std::string display = base == "display_play" ? arg : arg.substr(0, colon);
            const std::size_t item = base == "display_play" ? 0 : static_cast<std::size_t>(std::stoul(arg.substr(colon + 1)));
            result.message = manager.displayAct(session, display, {{"item", item}});
        } else if (base == "display_form") {
            // "name=value; name2=value2"
            cluster::Json values = cluster::Json::object();
            for (const std::string& pair: cluster::split(input, ';')) {
                const std::size_t equal = pair.find('=');
                if (equal != std::string::npos) values[cluster::trim(pair.substr(0, equal))] = cluster::trim(pair.substr(equal + 1));
            }
            result.message = manager.displayAct(session, arg, {{"values", values}});
        } else if (base == "stats") {
            result.message = "statistics: session " + cluster::stats_open(manager, true);
        } else if (base == "tokens" || base == "tokens_pdf" || base == "tokens_md") {
            result.message = cluster::actions_detail::tokens_text_(manager, base == "tokens" ? "" : base == "tokens_pdf" ? "export pdf" : "export md");
            result.ui = "message";
        } else if (base == "code_mode") {
            result.message = cluster::actions_detail::code_mode_text_(manager);
            result.ui = "message";
        } else if (base == "code_mode_reset") {
            manager.codeMode().reset();
            result.message = "code mode: the profile forgotten (auto starts over, direct)";
        } else if (base == "jobs") {
            const std::optional<cluster::ActionResult> shown = cluster::run_slash(manager, session, "/jobs");
            if (shown) result = *shown;
        } else if (base == "shells") {
            const std::optional<cluster::ActionResult> shown = cluster::run_slash(manager, session, "/shells");
            if (shown) result = *shown;
        } else if (base == "shells_kill") {
            result.message = manager.shellKill("all");
        } else if (base == "info") {
            result.message = cluster::actions_detail::session_info_(manager, session);
            result.ui = "message"; // a popup in every interface
        } else if (base == "keep_warm") {
            if (manager.warmExpired(session, "toggle")) {
                result.message = "its prompt cache already expired: keep it warm anyway?";
                result.ui = "pick:warm:" + manager.resolve(session); // Cancel first
            } else result.message = manager.setKeepWarm(session, "toggle");
        } else if (base == "compact_go") { // Compact now (its popup): the /compact typed sent, its cost accepted
            manager.compactGo(arg.empty() ? session : arg);
            result.message = "compacting";
        } else if (base == "keep_warm_force") { // kept warm anyway: its cache expired, one wake-up now
            result.message = manager.warmNow(arg.empty() ? session : arg);
        } else if (base == "upgrade") { // the update by hand: its progress popup (waiting for the turns, saving, starting the new version) in every interface
            result.message = manager.upgradeAct("update");
        } else if (base == "update_session" || base == "update_sessions") {
            const bool all = base == "update_sessions";
            result.message = manager.restartBehind(true, all ? std::string() : manager.resolve(session), all).value("message", std::string());
        } else if (base == "pin_display" || base == "pin_entry" || base == "pin_last") {
            // pinned by the user at the bottom of the view: a display (its id), an entry (its index), the last answer
            cluster::Json what = cluster::Json::object();
            if (base == "pin_display") what["display"] = arg;
            else if (base == "pin_entry") what["index"] = std::stol(arg);
            else if (const std::optional<cluster::Snapshot> shown = manager.snapshot(session)) {
                long found = -1;
                for (std::size_t i = shown->entries.size(); i > 0; --i)
                    if (shown->entries[i - 1].kind == cluster::EntryKind::Assistant) {
                        found = static_cast<long>(i - 1);
                        break;
                    }
                if (found < 0) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no answer to pin yet");
                what["index"] = found;
            }
            result.message = "pinned: " + manager.pin(session, what).value("title", std::string());
        } else if (base == "unpin") {
            manager.unpin(session);
            result.message = "unpinned";
        } else if (base == "fork") {
            result.focus = manager.forkSession(session, "");
            result.message = "forked";
        } else if (base == "remote_on" || base == "remote_off") {
            manager.setRemote(base == "remote_on");
        } else if (base == "export") {
            std::ofstream(cluster::expand_home(input)) << manager.exportMarkdown(session);
            result.message = "exported to " + cluster::expand_home(input).string();
        } else if (base == "restore") {
            result.focus = manager.restore(arg);
            result.message = "restored";
        } else if (base == "profile") {
            result.focus = manager.spawn({"", "", "", "", arg, "", ""});
        } else if (base == "task_add") {
            // "target | prompt" or just the prompt
            const std::size_t bar = input.find('|');
            const std::string target = bar == std::string::npos ? "" : cluster::trim(input.substr(0, bar));
            result.message = "task " + manager.addTask(cluster::trim(bar == std::string::npos ? input : input.substr(bar + 1)), target, {}) + " queued";
        } else if (base == "search") {
            const std::vector<cluster::Hit> hits = manager.search(input, 8);
            result.message = hits.empty() ? "nothing found" : std::to_string(hits.size()) + " hit(s):";
            for (const cluster::Hit& hit: hits)
                result.message += "\n" + hit.name + " " + cluster::human_age(hit.time) + ": " + cluster::one_line(hit.text, 100);
        } else if (base == "providers") {
            for (const cluster::Provider& p: manager.auth().providers()) {
                const auto [ready, detail] = manager.auth().status(p);
                result.message += (result.message.empty() ? "" : "\n") + std::string(ready ? "[ok] " : "[--] ") + p.name + " (" + p.driver + "): " + detail;
            }
        } else if (base == "auth_key") {
            manager.auth().storeKey(arg, cluster::trim(input));
            result.message = arg + ": key stored";
        } else if (base == "auth_logout") {
            const std::optional<cluster::Provider> provider = manager.auth().find(arg);
            if (provider && provider->auth == cluster::AuthKind::Key) manager.auth().clearKey(arg);
            result.message = arg + ": logged out";
        } else if (base == "voice_toggle") {
            if (!manager.config().voice.enabled) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "voice disabled: [voice] enabled = true in the config");
            voice.toggle();
            result.message = voice.listening() ? "listening..." : "voice stopped";
        } else if (base == "voice_confirm") {
            voice.confirm();
        } else if (base == "voice_cancel") {
            voice.cancel();
        } else if (base == "voice_edit") {
            voice.edit(input);
        } else if (base == "mute") {
            voice.mute();
        } else if (base == "voice_setup") {
            const std::vector<std::string> missing = voice.setup();
            result.message = missing.empty() ? "voice: everything is set up" : "voice setup:";
            for (const std::string& line: missing)
                result.message += "\n- " + line;
        } else if (base == "purge") {
            manager.purge(arg);
            result.message = arg.empty() ? "trash purged (expired sessions)" : "deleted for good";
        } else if (base == "start_over") {
            // everything from zero: the sub-sessions closed (the trash keeps them), the tasks and groups stopped, the global session cleared
            if (cluster::lower(cluster::trim(input)) != "yes") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not confirmed: nothing changed");
            for (const cluster::Json& group: manager.groupStatus("")) {
                if (group.value("finished", false)) continue;
                try {
                    manager.groupCancel(group.value("group", std::string()), true);
                } catch (const utils::exception::IException&) {}
            }
            for (const cluster::Task& task: manager.tasks())
                if (task.status == "queued") manager.cancelTask(task.id);
            std::size_t closed = 0;
            for (const cluster::Snapshot& snap: manager.listLight(false)) {
                manager.close(snap.spec.id);
                ++closed;
            }
            manager.clear(GLOBAL_ID);
            result.focus = GLOBAL_ID;
            result.message = "started over: " + std::to_string(closed) + " session(s) to the trash, a new conversation for the global session";
        } else if (base == "wipe") {
            if (cluster::lower(cluster::trim(input)) != "wipe") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not confirmed: nothing changed");
            const cluster::Json done = manager.wipe();
            result.focus = GLOBAL_ID;
            result.message = "wiped: " + std::to_string(done.value("sessions", 0)) + " session(s) deleted for good, " + std::to_string(done.value("files", 0))
                + " file(s) overwritten with zeros (" + cluster::size_text(done.value("bytes", static_cast<std::uintmax_t>(0))) + "); an interface still open keeps "
                "what it showed until it is closed";
        } else if (base == "purge_all") {
            if (cluster::lower(cluster::trim(input)) != "yes") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not confirmed: the trash is kept");
            manager.purge("*");
            result.message = "trash emptied";
        } else if (base == "config") {
            result.message = manager.config().path().string() + " (reloaded when saved), system prompts: " + manager.config().globalPrompt
                + " (global session), " + manager.config().sessionsPrompt + " (sub-sessions)";
        } else {
            result.message = "unknown action " + id;
            result.error = true;
        }
    } catch (const utils::exception::IException& e) {
        result.message = std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info());
        result.error = true;
    }
    return result;
}

_cold std::pair<std::int64_t, int> cluster::model_reload(cluster::Manager& manager, const std::string& model, const std::string& scope,
    const std::string& current)
{
    // the sessions a model change reaches (the scopes of Manager::applyTo) whose context is loaded (its prompt cache alive, or a turn
    // running): the cache belongs to a model, the next turn on the new one reads that whole context again (written at full price). A
    // cache already expired reads it all anyway: nothing more to lose
    std::vector<std::string> ids;
    if (scope.empty() || scope == "here") ids.push_back(manager.resolve(current));
    else if (scope == "global") ids.push_back(GLOBAL_ID);
    else if (scope == "subs" || scope == "all")
        for (const cluster::Snapshot& snap: manager.listLight(scope == "all"))
            ids.push_back(snap.spec.id);
    else if (scope != "new") ids.push_back(manager.resolve(scope));
    std::pair<std::int64_t, int> out = {0, 0};
    for (const std::string& id: ids) {
        const std::optional<cluster::Snapshot> snap = manager.snapshot(id);
        if (!snap || snap->metrics.contextUsed <= 0 || snap->spec.model == model) continue;
        const std::optional<std::int64_t> left = cluster::cache_left(manager.config(), *snap);
        if (snap->state != cluster::State::Working && (!left || *left <= 0)) continue;
        out.first += snap->metrics.contextUsed;
        ++out.second;
    }
    return out;
}

namespace cluster::actions_detail { // namespace start

_cold std::string model_warn_text_(const std::string& model, const std::pair<std::int64_t, int>& reload)
{
    return "Change to " + model + "? Its next turn reads the whole context again: " + cluster::human_tokens(reload.first) + " tokens used by "
        + (reload.second > 1 ? std::to_string(reload.second) + " sessions" : std::string("this session")) + ", written to the cache of the new model at full price";
}

_cold void vision_result_(cluster::Manager& manager, cluster::ActionResult& result)
{
    cluster::Json vision = cluster::vision_data(manager);
    cluster::vision_gists(manager, vision, true); // the view open: the gists changed since asked again (A.a)
    cluster::vision_translate(manager, vision);
    result.message = cluster::vision_text(vision, 100);
    vision["svg"] = cluster::vision_svg(vision);
    result.data = std::move(vision);
    result.ui = "vision";
}

} // namespace end

_cold cluster::ActionResult cluster::run_action(cluster::Manager& manager, cluster::Voice& voice, const std::string& id,
    const std::string& session, const std::string& input)
{
    // run here: its popup while it takes time, its failure (OK / Retry); an interface of the core: run by the core (so)
    if (manager.replica()) return run_action_(manager, voice, id, session, input);
    if (const std::string why = cluster::action_refusal({id, "", "", "", false}, input); !why.empty()) return {why, true, "", "", ""}; // to correct: no failure popup
    cluster::stats_note(manager, "palette", id.substr(0, id.find(':'))); // the Features page of the stats (the core runs every one: counted once)
    std::string title = id.substr(0, id.find(':'));
    std::replace(title.begin(), title.end(), '_', ' ');
    if (!title.empty()) title[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(title[0])));
    if (id.find(':') != std::string::npos) title += " " + id.substr(id.find(':') + 1);
    if (!cluster::trim(input).empty() && input.size() < 60 && !id.starts_with("auth_")) title += " " + cluster::trim(input); // never a key
    cluster::Busy busy(manager, title, session);
    const cluster::ActionResult result = run_action_(manager, voice, id, session, input);
    busy.end(!result.error, result.message);
    if (result.error && cluster::failure_popups()) (void)manager.fail(title, cluster::actions_detail::session_name_(manager, session), result.message, [&manager, &voice, id, session, input]() {
        (void)cluster::run_action(manager, voice, id, session, input);
    });
    return result;
}

_cold int cluster::grid_step(const int index, const int cells, const int columns, const int dx, const int dy)
{
    const int rows = (cells + columns - 1) / columns;
    int row = index / columns;
    int column = index % columns;
    if (dx != 0) {
        const int width = std::min(columns, cells - row * columns);
        column = (column + dx + width) % width;
    } else {
        row = (row + dy + rows) % rows;
        column = std::min(column, cells - row * columns - 1);
    }
    return row * columns + column;
}
