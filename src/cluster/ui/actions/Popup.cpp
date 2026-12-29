/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Popup.cpp

File Description:
##  Actions of the front-ends: the popup of an action, the action list filtered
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
#include "cluster/base/Tools.hpp"           // cluster::debug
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

_cold static std::vector<cluster::Action> generated_(cluster::Manager& manager, const std::string& wanted)
{
    // the lists made for a filter: new: (a project of the map, its folder), menu:<id> (what a session can do: its right
    // click), delete:<id> (its confirmation); none: not one of them
    std::vector<cluster::Action> out;
    if (cluster::lower(wanted).starts_with("new:")) {
        const std::string query = cluster::trim(wanted.substr(4));
        for (const cluster::Project& p: cluster::projects(query)) {
            out.push_back({"new:" + p.path, "New session on " + p.name + "  · " + (p.kind.empty() ? std::string("git") : p.kind) + " · " + p.path
                + (p.byName || query.empty() ? "" : "  (found by its path / kind)"), "", "", false});
            if (out.size() >= 40) break;
        }
        std::error_code error;
        if (!query.empty() && std::filesystem::is_directory(cluster::expand_home(query), error))
            out.insert(out.begin(), cluster::Action{"new:" + query, "New session in the folder " + query, "", "", false});
        if (out.empty()) out.push_back({"new_session", "New session: a folder (no project matches" + std::string(query.empty() ? ": map this computer first" : "") + ")", "folder [backend]", ".", false});
        return out;
    }
    const std::function<std::string(const std::string&)> who = [&manager](const std::string& by) {
        if (by.empty()) return std::string("you");
        if (by == GLOBAL_ID) return std::string("the global session");
        const std::optional<cluster::Snapshot> s = manager.snapshot(by);
        return s ? s->spec.name : by;
    };
    if (cluster::lower(wanted).starts_with("task:")) {
        const std::string id = cluster::trim(wanted.substr(5));
        for (const cluster::Task& t: manager.tasks()) {
            if (t.id != id) continue;
            const std::string told = "a reason (optional: told to " + who(t.by) + ")";
            if (t.status == "queued") out.push_back({"task_act:" + id + ":force", "Start " + id + " now (past the limit of parallel sessions)", "", "", false});
            if (t.status == "queued" || t.status == "running") out.push_back({"task_act:" + id + ":cancel", "Cancel " + id, told, "", false});
            if (t.status == "failed" || t.status == "cancelled" || t.status == "stopped") out.push_back({"task_act:" + id + ":retry", "Run " + id + " again", "", "", false});
            if (!t.session.empty()) out.push_back({"focus:" + t.session, "Open its session (" + (manager.snapshot(t.session) ? manager.snapshot(t.session)->spec.name : t.session) + ")", "", "", false});
            out.push_back({"task_act:" + id + (t.archived ? ":unarchive" : ":archive"), t.archived ? "Back in the list" : "Archive " + id, "", "", false});
            out.push_back({"task_act:" + id + ":delete", "Delete " + id + " for good", told, "", false});
        }
        return out;
    }
    if (cluster::lower(wanted).starts_with("job:")) { // a heavy job of the orchestrator
        const std::string id = cluster::trim(wanted.substr(4));
        try {
            const cluster::Json job = manager.jobsCommand("job_status", {{"id", id}});
            const std::string state = job.value("state", std::string());
            const std::string told = "a reason (optional: told to " + who(job.value("session", std::string())) + ")";
            out.push_back({"cancel", id + " · " + job.value("message", std::string()), "", "", false});
            if (state == "queued") out.push_back({"job_act:" + id + ":first", "Run " + id + " first (top priority)", "", "", false});
            if (state == "queued" || state == "running" || state == "stopped") {
                out.push_back({"job_act:" + id + ":prio_up", "Priority of " + id + " +1", "", "", false});
                out.push_back({"job_act:" + id + ":prio_down", "Priority of " + id + " -1", "", "", false});
            }
            if (state == "running") out.push_back({"job_act:" + id + ":stop", "Stop " + id + " (SIGSTOP: keeps its memory, uses no CPU)", "", "", false});
            if (state == "stopped") out.push_back({"job_act:" + id + ":resume", "Resume " + id, "", "", false});
            if (state == "queued" || state == "running" || state == "stopped") out.push_back({"job_act:" + id + ":kill", "Kill " + id, told, "", false});
            if (!job.value("session", std::string()).empty() && manager.snapshot(job.value("session", std::string()))) out.push_back({"focus:" + job.value("session", std::string()), "Open its session", "", "", false});
        } catch (const utils::exception::IException&) {
            out.push_back({"cancel", "Job " + id + " is gone", "", "", false});
        }
        return out;
    }
    if (cluster::lower(wanted).starts_with("sched:")) {
        const std::string id = cluster::trim(wanted.substr(6));
        for (const cluster::Schedule& w: manager.schedules()) {
            if (w.id != id) continue;
            const std::string told = "a reason (optional: told to " + who(w.by) + ")";
            if (w.status == "waiting") out.push_back({"sched_act:" + id + ":trigger", "Run " + id + " now" + (w.every > 0 ? " (its next time kept)" : ""), "", "", false});
            if (w.status == "waiting") out.push_back({"sched_act:" + id + ":pause", "Pause " + id, "", "", false});
            if (w.status == "paused") out.push_back({"sched_act:" + id + ":resume", "Resume " + id, "", "", false});
            if (w.status == "waiting" || w.status == "paused") out.push_back({"sched_act:" + id + ":snooze", "Snooze " + id + " (push it back)", "minutes (default 30)", "", false});
            if (w.ack && w.pending) out.push_back({"sched_act:" + id + ":ack", "Acknowledge " + id + " (stop asking)", "", "", false});
            if (w.status == "waiting" || w.status == "paused") {
                out.push_back({"sched_edit:" + id + ":when", "Change the time of " + id, "when: +30m, 18:00, 2026-11-02 09:00", "", false});
                out.push_back({"sched_edit:" + id + ":text", "Change the text of " + id, "the new text", "", false});
                out.push_back({"sched_edit:" + id + ":every", "Change the repeat of " + id, "minutes between two (0: once)", "", false});
                out.push_back({"sched_edit:" + id + ":cron", "Change the cron of " + id, "min hour day month weekday (empty: none)", "", false});
            }
            if (w.status == "waiting" || w.status == "paused") out.push_back({"sched_act:" + id + ":cancel", "Cancel " + id, told, "", false});
            if (w.action == "prompt") out.push_back({"focus:" + w.session, "Open its session", "", "", false});
            out.push_back({"sched_act:" + id + (w.archived ? ":unarchive" : ":archive"), w.archived ? "Back in the list" : "Archive " + id, "", "", false});
            out.push_back({"sched_act:" + id + ":delete", "Delete " + id + " for good", told, "", false});
        }
        return out;
    }
    if (cluster::lower(wanted).starts_with("trash_item:")) {
        const std::string id = cluster::trim(wanted.substr(11));
        for (const cluster::SessionSpec& spec: manager.trash())
            if (spec.id == id) {
                out.push_back({"cancel", "Cancel", "", "", false});
                out.push_back({"restore:" + id, "Restore " + spec.name + " (back in the list, its conversation kept)", "", "", false});
                out.push_back({"purge:" + id, "Delete " + spec.name + " for good (its conversation and history)", "", "", false});
            }
        if (out.empty()) out.push_back({"cancel", "No archived session " + id, "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("trash:")) {
        // newest first: its name, labels, summary, folder, when it was closed
        std::vector<cluster::SessionSpec> trashed = manager.trash();
        std::sort(trashed.begin(), trashed.end(), [](const cluster::SessionSpec& a, const cluster::SessionSpec& b) {return a.deleted > b.deleted;});
        for (const cluster::SessionSpec& spec: trashed)
            out.push_back({"trash_item:" + spec.id, spec.name + (spec.category.empty() && spec.tags.empty() ? std::string() : " · " + cluster::label_text(spec))
                + (spec.summary.empty() ? std::string() : " - " + cluster::one_line(spec.summary, 60)) + "  (" + cluster::short_path(spec.cwd) + ", closed "
                + cluster::human_age(spec.deleted) + " ago)", "", "", false});
        if (trashed.empty()) out.push_back({"cancel", "No archived session", "", "", false});
        else out.push_back({"purge_all", "Empty the whole trash (" + std::to_string(trashed.size()) + " session(s), for good)", "type yes to confirm", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("importer_agent:")) {
        const std::string agent = cluster::trim(wanted.substr(15));
        for (const cluster::Conversation& c: cluster::external_conversations(agent, 60, manager.conversationIds()))
            out.push_back({"import:" + c.agent + ":" + c.id, cluster::one_line(c.title, 60) + "  · " + cluster::short_path(c.cwd) + " · " + cluster::human_age(c.updated)
                + " ago", "", "", false});
        if (out.empty()) out.push_back({"cancel", "Nothing to import from " + agent, "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("importer:")) {
        // each agent with its conversations not imported yet (its newest first in its own list)
        static const std::vector<std::pair<std::string, std::string>> agents = {{"claude", "Claude Code"}, {"codex", "Codex"}, {"qwen", "Qwen Code"}, {"opencode", "opencode"}};
        for (const auto &[agent, name]: agents) {
            if (agent == "opencode") { // its own command, slow: listed only when opened
                if (cluster::has_command("opencode")) out.push_back({"importer_agent:opencode", name + "  (its sessions read when opened)", "", "", false});
                continue;
            }
            const std::size_t count = cluster::external_conversations(agent, 40, manager.conversationIds()).size(); // 40 at most read here (40+)
            if (count > 0) out.push_back({"importer_agent:" + agent, name + "  (" + std::to_string(count) + (count >= 40 ? "+" : "") + " conversation(s))", "", "", false});
        }
        if (out.empty()) out.push_back({"cancel", "No conversation of another agent on this computer", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("sched_to:")) {
        const std::string current = cluster::trim(wanted.substr(9));
        if (manager.snapshot(GLOBAL_ID)) out.push_back({"sched_when:" + std::string(GLOBAL_ID), "To the global session (default)", "", "", false});
        if (const std::optional<cluster::Snapshot> here = manager.snapshot(current); here && current != GLOBAL_ID && current != TASKS_ID)
            out.push_back({"sched_when:" + current, "To this session (" + here->spec.name + ")", "", "", false});
        out.push_back({"sched_pick", "To another session…", "", "", false});
        out.push_back({"sched_when:new", "To a new session (started then, in a folder)", "its folder (~/..., /..., or a mapped project)", "", false});
        out.push_back({"cancel", "Cancel", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("sched_session:")) {
        for (const cluster::Snapshot& s: manager.listLight(true))
            if (s.spec.id != GLOBAL_ID && s.spec.id != TASKS_ID) out.push_back({"sched_when:" + s.spec.id, s.spec.name + "  · " + cluster::short_path(s.spec.cwd), "", "", false});
        if (out.empty()) out.push_back({"cancel", "No other session", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("sched_how:")) {
        const std::string target = cluster::trim(wanted.substr(10));
        out.push_back({"sched_text:" + target + "|in", "Once, in some time…", "how long: 30m, 2h, 1d", "1h", false});
        out.push_back({"sched_text:" + target + "|at", "Once, at a time…", "HH:MM (today, else tomorrow) or YYYY-MM-DD HH:MM", "09:00", false});
        out.push_back({"sched_text:" + target + "|every", "Every…", "how often: 30m, 2h, 1d (the first after that much)", "1h", false});
        out.push_back({"sched_text:" + target + "|daily", "Every day at…", "HH:MM", "09:00", false});
        out.push_back({"sched_text:" + target + "|weekdays", "Every weekday (Monday to Friday) at…", "HH:MM", "09:00", false});
        out.push_back({"sched_text:" + target + "|weekly", "Every week at…", "a day and a time: mon 09:00", "mon 09:00", false});
        out.push_back({"sched_text:" + target + "|cron", "A cron rule…", "min hour day month weekday (0 9 * * 1-5)", "0 9 * * 1-5", false});
        out.push_back({"cancel", "Cancel", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("sched_make:")) {
        const std::string rest = cluster::trim(wanted.substr(11));
        out.push_back({"sched_make:" + rest, "Write the prompt to send…", "the prompt", "", false});
        out.push_back({"cancel", "Cancel", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("model_warn:")) {
        // a model change on loaded contexts: Cancel first (a stray Enter changes nothing), what it reads again told
        const std::string id = cluster::trim(wanted.substr(11));
        const std::string pending = manager.ui("apply", "");
        const std::string model = pending.starts_with("model:") ? pending.substr(6) : std::string();
        const std::pair<std::int64_t, int> reload = cluster::model_reload(manager, model, manager.ui("model_warn", "here"), id);
        const std::string where = reload.second > 1 ? std::to_string(reload.second) + " sessions" : std::string("this session");
        out.push_back({"cancel", "Cancel: keep the model (the context of " + where + ", " + cluster::human_tokens(reload.first) + " tokens, stays cached)", "", "", false});
        out.push_back({"model_go", "Change to " + model + " anyway: its next turn reads the whole context again (" + cluster::human_tokens(reload.first)
            + " tokens used by " + where + "), written to the cache of the new model at full price", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("warm:")) {
        // keep warm while its cache already expired: Cancel first (a stray Enter keeps it cold)
        const std::string id = cluster::trim(wanted.substr(5));
        const std::optional<cluster::Snapshot> snap = manager.snapshot(id);
        if (!snap) return out;
        out.push_back({"cancel", "Cancel: leave " + snap->spec.name + " cold (its cache " + cluster::cache_text(manager.config(), *snap) + ")", "", "", false});
        out.push_back({"keep_warm_force:" + id, "Keep it warm anyway: one turn now reads its whole context again (cached again: the cost of a new start)", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("compact:")) {
        // a costly /compact: Cancel first (a stray Enter keeps the context as it is); not a session: a search being typed
        const std::string id = cluster::trim(wanted.substr(8));
        if (!manager.snapshot(id)) return out;
        const std::string cost = manager.compactAsk(id, "");
        out.push_back({"cancel", "Cancel: keep the context as it is", "", "", false});
        out.push_back({"compact_go:" + id, "Compact now" + (cost.empty() ? std::string() : ": " + cost.substr(cost.find(' ') + 1)), "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("archive:")) {
        for (const cluster::Task& t: manager.tasks())
            if (t.archived) out.push_back({"task_menu:" + t.id, "Task " + t.id + " (" + t.status + ") · " + cluster::one_line(t.prompt, 70), "", "", false});
        for (const cluster::Schedule& w: manager.schedules())
            if (w.archived) out.push_back({"sched_menu:" + w.id, "Schedule " + w.id + " (" + w.status + ") · " + cluster::one_line(w.text, 70), "", "", false});
        if (out.empty()) out.push_back({"cancel", "Nothing archived", "", "", false});
        return out;
    }
    if (cluster::lower(wanted).starts_with("instance:")) { // the other xclusters: this interface goes to the one picked
        for (const auto &[name, told]: cluster::other_instances())
            out.push_back({"instance_open:" + name, name + " · " + told, "", "", true});
        if (out.empty()) out.push_back({"cancel", "No other instance (xcluster --instance <name> makes one)", "", "", true});
        return out;
    }
    if (cluster::lower(wanted).starts_with("pin_menu:")) {
        // the right click on a message / a block of a transcript: <session>:<entry>
        const std::string rest = cluster::trim(wanted.substr(9));
        const std::size_t colon = rest.rfind(':');
        const std::optional<cluster::Snapshot> shown = manager.snapshot(rest.substr(0, colon));
        if (!shown || colon == std::string::npos) return out;
        const std::string index = rest.substr(colon + 1);
        const std::size_t at = static_cast<std::size_t>(std::strtoul(index.c_str(), nullptr, 10));
        const bool block = at < shown->entries.size() && shown->entries[at].kind == cluster::EntryKind::Display;
        if (!index.empty() && std::isdigit(static_cast<unsigned char>(index[0]))) out.push_back({"pin_entry:" + index, std::string("Pin this ") + (block ? "block" : "message") + " (kept at the bottom of the view)", "", "", false});
        if (shown->spec.pin.is_object()) out.push_back({"unpin", "Unpin: " + shown->spec.pin.value("title", std::string("the pinned item")), "", "", false});
        return out;
    }
    const bool menu = cluster::lower(wanted).starts_with("menu:");
    const bool remove = cluster::lower(wanted).starts_with("delete:");
    if (!menu && !remove) return out;
    const std::string id = cluster::trim(wanted.substr(menu ? 5 : 7));
    const std::optional<cluster::Snapshot> snap = manager.snapshot(id);
    if (!snap) return out;
    const std::string name = snap->spec.name;
    if (remove) {
        out.push_back({"delete_session:" + id, "Yes: delete " + name + " for good (its conversation gone, not in the trash)", "", "", false});
        out.push_back({"cancel", "No: keep " + name, "", "", false});
        return out;
    }
    out.push_back({"focus:" + id, "Open " + name, "", "", false});
    if (snap->spec.global) return out;
    static const std::vector<std::string> kept = {"rename", "describe", "category", "tags", "cd", "resume", "where_folder", "where_terminal", "close_session"};
    for (const cluster::Action& a: cluster::actions(manager, id))
        if (std::find(kept.begin(), kept.end(), a.id.substr(0, a.id.find(':'))) != kept.end()) {
            cluster::Action shown = a;
            if (a.id == "close_session") shown.title = "Archive " + name + ": closed, to the trash (restorable " + std::to_string(manager.config().trashDays) + " days)";
            out.push_back(shown);
        }
    out.push_back({"delete_ask:" + id, "Delete " + name + " for good… (asked first)", "", "", false});
    return out;
}

_cold cluster::Json cluster::popup_json(const cluster::ActionPopup& popup)
{
    return {{"title", popup.title}, {"effect", popup.effect}, {"label", popup.label}, {"placeholder", popup.placeholder}, {"receiver", popup.receiver},
        {"enter", popup.enter}, {"escape", popup.escape}, {"field", popup.field}, {"danger", popup.danger}};
}

_cold cluster::ActionPopup cluster::action_popup(cluster::Manager& manager, const cluster::Action& action)
{
    struct Words {
        const char* title;          // "": the title of the action kept
        const char* effect;
        const char* label;          // "": the input label of the action
        const char* placeholder;
        const char* enter;
        const char* escape;
        bool danger;
    };
    static const std::map<std::string, Words> words = {
        {"delete_session", {"Delete for good", "Its conversation is gone, it is not in the trash.", "", "", "delete it for good", "keep it", true}},
        {"close_session", {"Archive", "Closed, to the trash (restorable).", "", "", "archive it", "keep it open", false}},
        {"restore", {"Restore", "Back in the list, its conversation kept.", "", "", "restore it", "leave it archived", false}},
        {"purge", {"Delete for good", "Its conversation and history are gone.", "", "", "delete it for good", "keep it", true}},
        {"purge_all", {"Empty the trash", "Every archived session is gone for good.", "Type yes to confirm", "yes", "empty the trash", "keep them", true}},
        {"start_over", {"Start over", "Every sub-session to the trash, the queued tasks cancelled, a new global conversation.", "Type yes to confirm", "yes", "start over",
            "keep everything", true}},
        {"wipe", {"Wipe everything", "Every session, the trash and the conversations overwritten: nothing can be restored.", "Type wipe to confirm", "wipe", "wipe everything",
            "keep everything", true}},
        {"rename", {"", "", "New name", "", "rename it", "keep the name", false}},
        {"describe", {"Describe the session", "", "New description", "empty: written again", "save the description", "keep the old one", false}},
        {"category", {"Category of the session", "", "Category", "one word, empty removes it", "set the category", "keep it", false}},
        {"tags", {"Tags of the session", "", "Tags", "words separated by spaces", "set the tags", "keep them", false}},
        {"model", {"", "Used from the next turn.", "Model id", "", "use this model", "keep the model", false}},
        {"context_size", {"Context at most, compacted past it", "", "Size", "e.g. 180k, 180000, 0.5M", "use this size", "keep it", false}},
        {"cd", {"", "", "New folder", "", "move it there", "stay here", false}},
        {"export", {"", "", "File to write", "", "export it", "export nothing", false}},
        {"send", {"", "", "Prompt", "", "send it", "send nothing", false}},
        {"new_session", {"New session", "", "Folder and backend", "empty: a scratch session", "open the session", "open none", false}},
        {"task_add", {"Queue a task", "", "Task: [target |] prompt", "", "queue it", "queue nothing", false}},
        {"search", {"", "", "Text to search", "", "search", "close", false}},
        {"docs", {"Open the documentation", "", "Word to search", "empty: the home page", "open the docs", "close", false}},
        {"voice_edit", {"", "", "Text", "", "use this text", "keep the old one", false}},
        {"display_form", {"", "", "", "", "send the values", "send nothing", false}},
        {"auth_key", {"", "Stored on this computer only.", "API key", "", "store the key", "store nothing", false}},
        {"sched_when", {"", "", "", "", "continue", "schedule nothing", false}},
        {"sched_text", {"", "", "", "", "continue", "schedule nothing", false}},
        {"sched_make", {"", "", "Prompt to send", "", "schedule it", "schedule nothing", false}},
        {"taxonomy_parent", {"Set the parent", "", "Node and its parent", "", "set the parent", "keep it", false}},
        {"taxonomy_rename", {"Rename a category or tag", "Renamed on every session.", "Node and its new name", "", "rename it", "keep the name", false}},
        {"taxonomy_merge", {"Merge a category or tag", "Merged on every session.", "Node and the one it goes into", "", "merge them", "keep both", false}},
        {"taxonomy_delete", {"Delete a node", "Its children go to its parent; the sessions keep the label.", "Node to delete", "", "delete the node", "keep it", true}},
    };
    const std::size_t colon = action.id.find(':');
    const std::string base = action.id.substr(0, colon);
    const std::string rest = colon == std::string::npos ? std::string() : action.id.substr(colon + 1);
    const std::function<std::string(const std::string&)> who = [&manager](const std::string& by) {
        if (by == GLOBAL_ID) return std::string("the global session");
        const std::optional<cluster::Snapshot> s = by.empty() ? std::optional<cluster::Snapshot>() : manager.snapshot(by);
        return s ? "the session " + s->spec.name : std::string(); // nobody: the user's own, or one closed since
    };
    cluster::ActionPopup popup{action.title, "", action.input, "", "", "confirm", "go back", true, false};

    // a task, a schedule, a job: <base>:<id>:<verb>
    if (base == "task_act" || base == "sched_act" || base == "job_act" || base == "sched_edit") {
        const std::size_t split = rest.find(':');
        const std::string id = rest.substr(0, split);
        const std::string verb = split == std::string::npos ? std::string() : rest.substr(split + 1);
        const std::string kind = base == "task_act" ? "task" : base == "job_act" ? "job" : "schedule";
        std::string name;
        std::string by;
        if (kind == "task") {
            for (const cluster::Task& t: manager.tasks())
                if (t.id == id) {
                    name = t.prompt;
                    by = t.by;
                }
        } else if (kind == "schedule") {
            for (const cluster::Schedule& w: manager.schedules())
                if (w.id == id) {
                    name = w.text;
                    by = w.by;
                }
        } else {
            try {
                const cluster::Json job = manager.jobsCommand("job_status", {{"id", id}});
                name = job.value("label", job.value("command", std::string()));
                by = job.value("session", std::string());
            } catch (const utils::exception::IException&) {}
        }
        const std::string item = kind + " " + id + (name.empty() ? std::string() : ": " + cluster::one_line(name, 40));
        const std::function<void(const std::string&, const std::string&, const std::string&, const std::string&, const bool)> say =
            [&](const std::string& title, const std::string& effect, const std::string& enter, const std::string& escape, const bool danger) {
                popup.title = title + " " + item;
                popup.effect = effect;
                popup.enter = enter;
                popup.escape = escape;
                popup.danger = danger;
            };
        // the reason of an action: asked only when somebody gets it
        const std::function<void(const std::string&, const std::string&)> reason = [&](const std::string& verbed, const std::string& noun) {
            const std::string receiver = who(by);
            popup.field = !receiver.empty();
            popup.label = popup.field ? "Why " + verbed + " it? (optional)" : "";
            popup.placeholder = popup.field ? "e.g. no longer needed - leave empty for no reason" : "";
            popup.receiver = popup.field ? "sent to " + receiver + " with the " + noun : "";
        };
        if (base == "sched_edit") {
            say("Change the " + (verb == "when" ? std::string("time") : verb == "every" ? std::string("repeat") : verb) + " of", "", "change it", "keep it as it is", false);
        } else if (verb == "cancel") {
            say("Cancel", kind == "task" ? "Its turn stops if it runs; it stays in the list as cancelled." : "It will not run any more; it stays in the list as cancelled.",
                "cancel " + id, "keep it", true);
            reason("cancel", "cancellation");
        } else if (verb == "delete") {
            say("Delete", "Removed from the list for good.", "delete " + id, "keep it", true);
            reason("delete", "deletion");
        } else if (verb == "kill") {
            say("Kill", "Its processes are ended now; what it had not finished is lost.", "kill " + id, "let it run", true);
            reason("kill", "kill");
        } else if (verb == "stop") {
            say("Stop", "Paused: it keeps its memory and uses no CPU.", "stop " + id, "let it run", true);
        } else if (verb == "force" || verb == "trigger" || verb == "run") {
            say("Run now", "It starts now.", "run it now", "do not run", false);
        } else if (verb == "retry") {
            say("Run again", "It is queued again from the start.", "run it again", "do not run", false);
        } else if (verb == "pause") {
            say("Pause", "It waits until resumed.", "pause " + id, "let it go on", false);
        } else if (verb == "resume") {
            say("Resume", "It goes on.", "resume " + id, "keep it paused", false);
        } else if (verb == "archive") {
            say("Archive", "Hidden from the list, back any time.", "archive " + id, "leave it listed", false);
        } else if (verb == "unarchive") {
            say("Show again", "Back in the list.", "show " + id, "leave it archived", false);
        } else if (verb == "snooze") {
            say("Snooze", "Its time is pushed back.", "snooze " + id, "leave its time", false);
            popup.label = "By how many minutes?";
            popup.placeholder = "30";
        } else if (verb == "ack") {
            say("Acknowledge", "It stops asking.", "acknowledge " + id, "keep asking", false);
        } else if (verb == "first" || verb == "prio_up" || verb == "prio_down") {
            say("Move", "Its place in the queue changes.", "move " + id, "leave it", false);
        }
        if (popup.label.empty()) popup.field = false;
        return popup;
    }
    if (const auto found = words.find(base); found != words.end()) {
        const Words& w = found->second;
        if (*w.title != '\0') popup.title = w.title;
        popup.effect = w.effect;
        if (*w.label != '\0') popup.label = w.label;
        popup.placeholder = w.placeholder;
        popup.enter = w.enter;
        popup.escape = w.escape;
        popup.danger = w.danger;
        // the session named in the title
        std::string name;
        if (base == "delete_session" || base == "restore" || base == "purge") {
            if (const std::optional<cluster::Snapshot> s = manager.snapshot(rest)) name = s->spec.name;
            for (const cluster::SessionSpec& spec: manager.trash())
                if (spec.id == rest) name = spec.name;
        }
        if (!name.empty()) popup.title += " " + name;
        if (base == "context_size") popup.label += " (" + cluster::Config::contextBounds() + ")";
    }
    if (popup.label.empty()) popup.field = false;
    return popup;
}

_cold std::string cluster::action_refusal(const cluster::Action& action, const std::string& input)
{
    if (action.id != "context_size:custom") return "";
    return !cluster::trim(input).empty() && cluster::context_session_choice(input) ? "" : cluster::context_expected();
}

_cold std::vector<cluster::Action> cluster::filter_actions(const std::vector<cluster::Action>& actions, const std::string& filter, cluster::Manager* manager)
{
    // the palette: the actions matching, the closest first (no filter: their order); a manager: the lists made for a filter
    // (new:, menu:<id>, delete:<id>) and the settings found too (after the actions as close; setting: alone: only them),
    // Enter opens the settings page at it
    if (manager != nullptr)
        try {
            if (std::vector<cluster::Action> made = generated_(*manager, cluster::trim(filter)); !made.empty()) return made;
        } catch (const std::exception& e) { // the core refuses or does not answer: a search never fails, the text matched as usual
            cluster::debug("palette", "the list of '" + filter + "' could not be made: " + e.what());
        }
    const cluster::Config* config = manager != nullptr ? &manager->config() : nullptr;
    std::vector<std::pair<float, cluster::Action>> found;
    std::string wanted = cluster::trim(filter);
    const bool settingsOnly = cluster::lower(wanted).starts_with("setting:");
    if (!settingsOnly)
        for (const cluster::Action& action: actions)
            if (const std::optional<float> score = cluster::action_score(action, filter)) found.emplace_back(*score, action);
    if (settingsOnly) wanted = cluster::trim(wanted.substr(8));
    const std::size_t colon = wanted.find(':');
    if (config != nullptr && !wanted.empty() && (settingsOnly || colon == std::string::npos || wanted.find(' ') < colon)) {
        const std::vector<cluster::SettingsPage> pages = cluster::settings_pages(*config);
        for (const cluster::SettingHit& hit: cluster::settings_search(pages, wanted)) {
            const cluster::Setting& s = pages[hit.page].settings[hit.item];
            found.emplace_back(hit.score + 2.0F, cluster::Action{"setting:" + s.section + "." + s.key, "⚙ Setting: " + s.label + "  · " + pages[hit.page].title
                + (hit.name ? "" : "  (found in its description)"), "", "", false});
        }
    }
    std::stable_sort(found.begin(), found.end(), [](const std::pair<float, cluster::Action>& a, const std::pair<float, cluster::Action>& b) {return a.first < b.first;});
    std::vector<cluster::Action> out;
    for (const auto &[score, action]: found)
        out.push_back(action);
    return out;
}

_cold std::optional<float> cluster::action_score(const cluster::Action& action, const std::string& filter)
{
    // a prefix ("apply:", "mode:"): the actions of that kind, the rest matched in their title or id; else the words of the
    // title / the id ([ui] matching)
    const std::string wanted = cluster::trim(cluster::lower(filter));
    if (wanted.empty()) return 0.0F;
    const std::size_t colon = wanted.find(':');
    if (colon != std::string::npos && colon > 0 && wanted.find(' ') > colon) {
        // a kind: its actions first; another action only when it holds the text as typed
        if (!cluster::lower(action.id).starts_with(wanted.substr(0, colon + 1))) {
            if (cluster::lower(action.title).find(wanted) == std::string::npos && cluster::lower(action.id).find(wanted) == std::string::npos) return std::nullopt;
            return 0.0F;
        }
        const std::string rest = cluster::trim(wanted.substr(colon + 1));
        if (rest.empty()) return -1000.0F;
        const std::optional<float> t = cluster::match_words(rest, action.title);
        const std::optional<float> i = cluster::match_words(rest, action.id);
        if (!t && !i) return std::nullopt;
        return std::min(t.value_or(1e9F), i.value_or(1e9F)) - 1000.0F;
    }
    const std::optional<float> t = cluster::match_words(wanted, action.title);
    const std::optional<float> i = cluster::match_words(wanted, action.id);
    if (!t && !i) return std::nullopt;
    return std::min(t.value_or(1e9F), i.value_or(1e9F));
}

_cold bool cluster::action_matches(const cluster::Action& action, const std::string& filter)
{
    // a prefix ("apply:", "mode:"): the actions of that kind, the rest found in their title or id; else anywhere
    const std::string wanted = cluster::lower(filter);
    const std::string title = cluster::lower(action.title);
    const std::string id = cluster::lower(action.id);
    if (wanted.empty()) return true;
    const std::size_t colon = wanted.find(':');
    if (colon != std::string::npos && colon > 0 && wanted.find(' ') > colon) {
        const std::string prefix = wanted.substr(0, colon + 1);
        const std::string rest = cluster::trim(wanted.substr(colon + 1));
        if (id.starts_with(prefix)) return rest.empty() || title.find(rest) != std::string::npos || id.find(rest) != std::string::npos;
    }
    return title.find(wanted) != std::string::npos || id.find(wanted) != std::string::npos;
}

_cold cluster::ActionResult cluster::tasks_prompt(cluster::Manager& manager, const std::string& line)
{
    // the prompt of the Tasks session: "<when> <text>" a reminder to the global session (+30m, +2h, 18:00...), "<target> |
    // <prompt>" a task for it, else a task for any free session
    cluster::ActionResult result;
    const std::string text = cluster::trim(line);
    const std::size_t space = text.find(' ');
    const std::string first = text.substr(0, space);
    const bool when = space != std::string::npos && (std::regex_match(first, std::regex(R"(\+\d+[smhd])")) || std::regex_match(first, std::regex(R"(\d{1,2}:\d{2})")));
    if (when) {
        // a prompt to the global session; none (off): a notification
        const bool global = manager.snapshot(GLOBAL_ID).has_value();
        const std::string id = manager.addSchedule(first, global ? "prompt" : "notify", GLOBAL_ID, cluster::trim(text.substr(space + 1)), 0);
        result.message = "schedule " + id + " at " + first + (global ? ": a prompt to the global session" : ": a notification (no global session)");
        return result;
    }
    const std::size_t bar = text.find(" | ");
    const std::string id = bar == std::string::npos ? manager.addTask(text, "", {}) : manager.addTask(cluster::trim(text.substr(bar + 3)), cluster::trim(text.substr(0, bar)), {});
    result.message = "task " + id + " queued" + (bar == std::string::npos ? " (any free session)" : " for " + cluster::trim(text.substr(0, bar)));
    return result;
}
