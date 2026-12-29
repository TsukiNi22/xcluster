/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Mcp.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#define _SManip
#include <utils/utils.hpp>
#include "cluster/orchestrator/Orchestrator.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/control/Control.hpp"
#include "cluster/tools/CodeMode.hpp"
#include "cluster/config/Config.hpp"
#include "cluster/agent/Helper.hpp"
#include "cluster/control/Mcp.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/ask/Asking.hpp"
#include <functional>
#include <algorithm>
#include <unistd.h>
#include <iterator>
#include <iostream>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <string>
#include <chrono>
#include <memory>
#include <thread>
#include <set>
#include <mutex>
#include <map>

/* tools */
_cold static bool sub_only_(const std::string& tool) {return tool == "report_status" || tool == "lead_push" || tool == "session_request_split";} // a sub-session's only

_cold static cluster::Json tool_(const std::string& name, const std::string& description, const cluster::Json& properties, const std::vector<std::string>& required)
{
    return {{"name", name}, {"description", description},
        {"inputSchema", {{"type", "object"}, {"properties", properties.is_null() ? cluster::Json::object() : properties}, {"required", required}}}};
}

_cold static cluster::Json str_(const std::string& description)
{
    return {{"type", "string"}, {"description", description}};
}

_cold static cluster::Json int_(const std::string& description)
{
    return {{"type", "integer"}, {"description", description}};
}

_cold static cluster::Json question_schema_(void)
{
    // a question of the tool ask (questions, or each category of it)
    const std::function<cluster::Json(const std::string&)> text = [](const std::string& description) {return cluster::Json{{"type", "string"}, {"description", description}};};
    return {{"type", "object"}, {"properties", {
        {"question", text("the full question, ending with ?")}, {"header", text("chip label, 12 characters at most")},
        {"multiSelect", {{"type", "boolean"}, {"description", "several options may be chosen"}}},
        {"was", {{"type", "integer"}, {"description", "with update: the question (from 1) this one replaces"}}},
        {"answer", text("with update: keep | adapt | reset")},
        {"options", {{"type", "array"}, {"items", {{"type", "object"}, {"properties", {
            {"label", text("1-5 words")}, {"description", text("its meaning, trade-offs")}, {"preview", text("optional, see above")}}},
            {"required", {"label"}}}}}}}}, {"required", {"question", "options"}}};
}

_cold static cluster::Json bool_(const std::string& description)
{
    return {{"type", "boolean"}, {"description", description}};
}

_cold static cluster::Json obj_(const std::string& description)
{
    return {{"type", "object"}, {"description", description}};
}

_cold static cluster::Json strs_(const std::string& description)
{
    return {{"type", "array"}, {"items", {{"type", "string"}}}, {"description", description}};
}

/* mcp */
_cold cluster::Json cluster::mcp_tools(void)
{
    const cluster::Json session = str_("id (s1, g) or name of the session");
    cluster::Json tools = cluster::Json::array({
        tool_("session_list", "Every session of the cluster: id, name, project folder, backend, state, category, tags, permission mode, tokens, context, cost, pending permissions. "
            "Filters: category, tag (one or several, all required), under (a node of the taxonomy: every session below it), state (open: the live ones, default | "
            "archived: the trash | all | working, idle...). A category / tag matches the labels below it too. "
            "Each session in short (detail: true for every field, its token breakdown, folder, cache...).",
            {{"category", str_("only this category")}, {"tag", str_("only the sessions with this tag (several: comma separated)")},
             {"under", str_("every session under this category / tag node of the taxonomy")}, {"descendants", bool_("false: not the labels below them (default true)")},
             {"state", str_("open (default) | archived (the trash) | all | a state: working, idle, waiting...")}, {"detail", bool_("every field of each session")}}, {}),
        tool_("session_status", "Details of one session and its last 20 messages (skills loaded, files modified).", {{"session", session}}, {"session"}),
        tool_("session_read", "Same as session_status: the last messages of a session.", {{"session", session}}, {"session"}),
        tool_("session_spawn", "Start a new session in a project folder. backend: <provider>[/<model>] (claude, ollama/<model>, openai/<model>, opencode/<provider>/<model>, codex...). "
            "For a one-off task set one_shot: true, the session is then archived by itself when it is done.",
            {{"cwd", str_("project folder (~ allowed) or a project name of machine.md")}, {"name", str_("name of the session (default: the folder name)")}, {"backend", str_("provider[/model], default from the config")},
             {"mode", str_("auto | manual | acceptEdits | plan | dontAsk | bypassPermissions")}, {"profile", str_("profile of the config")}, {"prompt", str_("first prompt")}, {"reply", {{"type", "boolean"}, {"description", "its answers (first prompt, wake-ups) sent back to you as \"[reply from ...]\" (default true)"}}},
             {"one_shot", {{"type", "boolean"}, {"description", "for ONE task: trashed once its answer is relayed (needs reply + setting Archive one-shot sessions; kept if the user uses it). Not for a project you will talk to again (default false)"}}},
             {"effort", str_("thinking effort: default | low | medium | high | xhigh | max")},
             {"context", str_("its context at most, compacted past it: " + cluster::Config::contextBounds() + " (200k, 500k) or auto (the setting); size it to the task")},
             {"role", str_("its role in a team (plan, code, review, cheap...: models_policy roles): a badge; the policy's team on and no backend: that role's backend")},
             {"report", str_("reaches you: session (default) | all | end | none")},
             {"kind", str_("sub-session (default: a worker under its parent) | sub-global (may have sessions under it) | global (root of a new tree) | annex (outside every tree)")},
             {"parent", str_("the global / sub-global it goes under (default: you)")},
             {"connectors", {{"type", "array"}, {"items", {{"type", "string"}}}, {"description", "WHEN its task needs a claude.ai connector (Gmail, Canva...): their "
                 "names, or \"*\" for all (else none)"}}}}, {"cwd"}),
        tool_("session_send", "Send a prompt to a session (queued when it is working). By default (reply: true) its answer comes back to you as a message "
            "\"[reply from <name> (<id>)] ...\" when it is done: go on with something else or end your turn, never poll it with session_read / session_status. "
            "xcluster commands (/clear, /model, /close, /cost...) run at once, no reply.",
            {{"session", session}, {"text", str_("the prompt")}, {"reply", {{"type", "boolean"}, {"description", "its answer sent back to you when done (default true)"}}},
             {"attachments", {{"type", "array"}, {"items", {{"type", "string"}}}, {"description", "paths of local files to attach to the prompt (images as pictures, the others as @path): "
                 "in the session's project or the user's home only, no hidden folder"}}}},
            {"session", "text"}),
        tool_("session_wait", "WHEN you need a short job's answer this turn (else end your turn: the reply comes back; never sleep for it). Waits (110 s max), returns its last answer only; outcome: finished | cancelled "
            "| error | closed, only finished is done. A permission waiting is told.", {{"session", session}, {"timeout", {{"type", "integer"}, {"description", "seconds (default 100)"}}}},
            {"session"}),
        tool_("session_allow", "Answer a pending permission of a session; a question of its agent (AskUserQuestion, its options in "
            "session_status): answers {question text: the label chosen, several joined by \", \"} - with categories: every question "
            "by its text (behavior deny: declined).",
            {{"session", session}, {"request_id", str_("request id (empty: the oldest one)")}, {"behavior", str_("allow | always | deny")},
             {"answers", {{"type", "object"}, {"description", "AskUserQuestion: {question text: answer}"}}},
             {"notes", {{"type", "object"}, {"description", "questions the user gave you: a note on an option {question text: {label: note}}"}}}}, {"session"}),
        tool_("session_connectors", "WHEN a sub-session needs a claude.ai connector (Gmail, Canva...) it was not given: the connectors it may use from now "
            "(a new agent on the same conversation, after its running turn); [] takes them all away, [\"*\"] gives all.", {{"session", session},
            {"connectors", {{"type", "array"}, {"items", {{"type", "string"}}}, {"description", "connector names (\"Gmail\", \"Canva\") or \"*\""}}}}, {"session", "connectors"}),
        tool_("session_set_context", "The context a session holds at most (compacted past it), over the settings; the same conversation goes on, applied "
            "once idle. Smaller: cheaper per step, forgets sooner.", {{"session", session}, {"context", str_(cluster::Config::contextBounds() + " (180k, 200k, 500000, 1M); default: back to the settings")}},
            {"session", "context"}),
        tool_("session_update", "Apply now the settings open sessions wait for (a compaction size under what they hold, tools): costs tokens, so only when the "
            "user asks. Over their threshold it only tells the cost: give it to them, call again (within 2 min) on their yes.",
            {{"session", str_("one session; none: all concerned")}}, {}),
        tool_("session_set_mode", "Permission mode of a session / what it reports to you.",{{"session", session}, {"mode", str_("auto | manual | acceptEdits | plan | dontAsk | bypassPermissions")},
            {"report", str_("session|all|end|none|default")}, {"subscribe", str_("steps,errors,ends|all|none")}, {"jobs", str_("its job ends: self|parent|both")}}, {"session"}),
        tool_("models_policy", "The model / thinking policy of the user: the default model and effort, whether they are advised or forced, the allowed ones, "
            "the costly ones (the user is asked first), and the model of the global session. Read it before choosing the model of a sub-session.", {}, {}),
        tool_("session_set_model", "Model and / or thinking effort of a session (the same conversation goes on); none given: its current ones and the "
            "choices of its backend. Under the policy of the user (models_policy): a forbidden one is refused with the reason; a costly one (opus, xhigh...) "
            "returns {asked}: the user answers Allow / Deny in their interface and the result comes back to you as a message.", {{"session", session}, {"model", str_("a model of its provider (opus, sonnet, claude-opus-5-5, an Ollama model...)")},
            {"effort", str_("default | low | medium | high | xhigh | max (claude); minimal... (codex, opencode)")}}, {"session"}),
        tool_("work_method", "The work method of the user (how they like the work organised: a task list then a review repeated until good, one task at a time, "
            "plan first, free): read it (default) to split the requests accordingly. Only the user changes the setting. Detection (when the user turned it on; a spawn "
            "result tells work_method_due): action sample (a few of their prompts, no model, once), then action propose "
            "(preset, text, reason in one sentence) ONLY when their habits clearly differ from the current method - the user answers Allow / Deny in a popup, the "
            "answer comes back to you as a message; never apply or repeat a refused one.",
            {{"action", {{"type", "string"}, {"enum", {"read", "sample", "propose"}}, {"description", "read (default) | sample | propose"}}},
             {"preset", str_("propose: free | list-review | one-task | plan-first | plan-verify | tasks-verify | custom")}, {"text", str_("propose: the user's words added to the preset (short; alone with custom)")},
             {"reason", str_("propose: why, one sentence shown to the user")}, {"max", {{"type", "integer"}, {"description", "sample: prompts shown (10, 20 at most)"}}}}, {}),
        tool_("usage", "Tokens and cost used per vendor (anthropic, ollama, openai...) over every session: today, the last 7 days, lifetime; "
            "the 5 h / 7 d limits left when the vendor tells them; scopes inside each other: by session (yours by default), this run of xcluster, "
            "this instance (every run of it), every instance of the computer, and each window of the account (tokens, counted ones, cost, share); "
            "scopes.instances: the same by instance (main, the independent ones).", {{"vendor", str_("one vendor (empty: all)")},
            {"session", str_("the session of the scopes (empty: the one that asks)")}}, {}),
        tool_("token_stats", "Where the tokens go (the sessions of xcluster), today / 7 days / 30 days / lifetime: by kind (input, cache "
            "written, cache read, output, thinking), by origin of the turn (prompts, communication between sessions, callbacks, keep-warm "
            "wake-ups, compactions, turns of the agent itself), by part of the context, by tool, session, model and day, the heaviest turns and the hot "
            "spots with what would spend less. Compact by default (total, origin, context, hot); export: a file (md, pdf...), its path.",
            {{"sections", str_("comma separated: total, kind, origin, context, tools, sessions, models, days, heaviest, hot, all (default: total,origin,context,hot)")},
             {"session", str_("one session only (empty: all)")}, {"format", str_("rtk (default, compact), md, json")},
             {"export", str_("md | rtk | json | html | pdf: written to a file instead (path: optional), its path returned")}, {"path", str_("export: the file")}}, {}),
        tool_("cluster_info", "Everything about this xcluster in one call, instead of searching its files: version, binary, the paths "
            "of its files (config, logs, history, usage, prompts, vocabulary, voice words, map of this computer), the global session, the "
            "agents and their commands, the voice (speech model, models installed, what is missing), the service, the interface, counts.", {}, {}),
        tool_("config_files", "The editable files of xcluster: your own system prompt, the one of the sub-sessions, the vocabulary and the "
            "words of the voice, config.toml, the map of this computer (read only); their path, what they hold, when a change is taken.", {}, {}),
        tool_("config_read", "The content of one of them (config_files).", {{"name", str_("global_prompt | sessions_prompt | vocabulary | voice_words | config | machine_map")}}, {"name"}),
        tool_("config_write", "Replace one of them with this content: read it first (config_read) and keep what the user did not ask to change. "
            "config is checked (TOML) before it is written, its protected settings stay the user's; the system prompts only when the user allowed it "
            "(settings: Global session can rewrite its own system prompt / the system prompt of the sub-sessions, one each), else give them the text; your own system prompt: you are started again on it after this turn.",
            {{"name", str_("global_prompt | sessions_prompt | vocabulary | voice_words | config")}, {"content", str_("the whole new content")}}, {"name", "content"}),
        tool_("machine_sync", "Ask the user to map this computer again (when asked to, or the map is clearly outdated): its question is shown "
            "in the interface (yes / no), the scan then runs as started by hand.", {}, {}),
        tool_("session_interrupt", "Stop the running turn of a session. force: its agent stopped by force (hung, deaf to the interrupt), the session left open, its queue "
            "waiting for the user; never on yourself, only when the user asks or the interrupt did nothing.", {{"session", session}, {"force", {{"type", "boolean"}}}}, {"session"}),
        tool_("session_close", "Close a session: it goes to the trash, restorable with session_restore.", {{"session", session}}, {"session"}),
        tool_("session_restore", "Restore a closed session from the trash (with its conversation).", {{"session", str_("id or name in the trash")}}, {"session"}),
        tool_("session_trash", "Closed sessions that can still be restored.", nullptr, {}),
        tool_("session_purge", "Delete for good a session of the trash (its conversation and history), \"*\" for the whole trash. Irreversible: only when the user asked it.",
            {{"session", str_("id or name in the trash, or *")}}, {"session"}),
        tool_("session_rename", "Rename a session.", {{"session", session}, {"name", str_("new name")}}, {"session", "name"}),
        tool_("session_continue", "A session goes on where it stopped (interrupted, an error of the API or of the connection): \"continue\" sent in "
            "the same conversation; a turn waiting for a retry of the API: stopped and asked again at once.", {{"session", session}}, {"session"}),
        tool_("taxonomy", "The tree of the categories and tags of the sessions (a node without parent hangs under the root \"global\"; "
            "a session under its category, else its first tag); session_list filters take the descendants. "
            "action list (default): {parents: {node: parent}, labels: {label: sessions}}; set_parent (node, parent; none or global: the root; a cycle is refused); "
            "rename (node, to: also on every session); merge (node, to: the node it joins); delete (node: its children go to its parent; strip: the label also removed from "
            "the sessions). Group the tags you reuse (api, ui, db) under broader nodes (backend, frontend). "
            "Only when the user allowed it (settings: Global session can edit the taxonomy); they edit it by hand too.",
            {{"action", {{"type", "string"}, {"enum", {"list", "set_parent", "rename", "merge", "delete"}}, {"description", "default list"}}},
             {"node", str_("the category / tag to change")}, {"parent", str_("set_parent: its parent node (none or global: under the root)")},
             {"to", str_("rename: the new name; merge: the node it joins")}, {"strip", bool_("delete: also remove the label from the sessions (default false)")}}, {}),
        tool_("session_describe", "Give a session its short description (a few words on what it works on; shown under its name"
            "), its category (ONE word: bugfix, feature, docs, refactor, research, ops...) and its tags (several short words: the topic, the project, the "
            "kind of work), the way to find and group sessions (session_list filters, search \"#tag\"). Set them when you spawn or route a session, keep them "
            "true; reuse the ones already in session_list. A text given: kept; empty: xcluster writes it again; no text: untouched. "
            "category \"\" removes it; tags replaces all of them, add_tags / remove_tags change some. The user can edit them too; no model is called.",
            {{"session", session}, {"text", str_("a few words, empty: written again; leave out to keep it")}, {"category", str_("one word, \"\" removes it")},
             {"tags", {{"type", "array"}, {"items", {{"type", "string"}}}, {"description", "all its tags (replaces them)"}}},
             {"add_tags", {{"type", "array"}, {"items", {{"type", "string"}}}, {"description", "tags to add"}}},
             {"remove_tags", {{"type", "array"}, {"items", {{"type", "string"}}}, {"description", "tags to remove"}}}}, {"session"}),
        tool_("session_cd", "Move a session to another project folder (a new conversation there, same name).", {{"session", session}, {"cwd", str_("folder")}}, {"session", "cwd"}),
        tool_("task_add", "WHEN work must wait for other work (after, after_sessions) or an event (on_event). Queues a task for a free session (target: session, folder, empty: any idle); runs when triggers met "
            "and a place is free (max_parallel). Its result (capped) stays in task_list; \"{{t3.result}}\" in a prompt: the result of t3 (t3 runs first). "
            "Cheaper than a session: no new context.",
            {{"prompt", str_("the task")}, {"target", str_("session or folder (optional)")}, {"after", strs_("task ids to finish first")},
             {"after_sessions", strs_("sessions (id / name) that must be idle first")},
             {"on_event", obj_("{type: session_idle (session) | git_push (repo, branch) | command (command; met on exit 0 or code: N, and stdout / contains / regex; every: seconds | 'constantly' (default 30); fail_after: N failures in a row fail it, 0 never) | file (path, changed: modified)}")},
             {"spawn", obj_("its own session instead of looking for one: {cwd, name, backend, mode, effort, profile, one_shot (closed to the trash after it)}")},
             {"priority", int_("higher first (default 0)")}, {"timeout_minutes", int_("stopped when running longer")},
             {"retry", int_("tried again this many times after an error")}, {"retry_delay_minutes", int_("wait before a new try")},
             {"max_concurrency", int_("at most this many tasks of its lane running")}, {"lane", str_("the group max_concurrency counts in")},
             {"max_cost", {{"type", "number"}, {"description", "stopped when its session costs more (USD)"}}}, {"max_tokens", int_("stopped past this many tokens")},
             {"expect", str_("output asked: compact, or a file path it writes (the result is then the file)")}, {"notify", bool_("a desktop notification at its end")},
             {"reply", bool_("its end told to you as a message (default true)")}}, {"prompt"}),
        tool_("task_list", "Queued tasks: status, result, retries (failure reason in \"error\"; finished ones archived after 30 min: archived: true lists them).",
            {{"archived", bool_("also the archived tasks (default false)")}, {"status", str_("only this status: queued | running | done | failed | cancelled")}, {"id", str_("one task")}}, {}),
        tool_("session_fanout", "WHEN one request goes to 3+ sessions or projects: one call, one answer for all. A task each, as parallel as allowed (the rest queued); you are woken ONCE with "
            "their answers as [group fN ...] to merge - end your turn, never poll. tasks: [{session or cwd, prompt (else the common one), after: [indexes "
            "whose answers it gets]}]; match: {under: folder, has: a project marker file (default: git), name, max}: every project found (its session reused, "
            "else created: show the user, then confirmed: true); wait: {mode: all | first | count, count, timeout_minutes (then woken with what came), "
            "stop_others}; retry (a failed task once more, default true); merge: here | session (a session of its own merges); table: a comparison table too.",
            {{"label", str_("what the group does, a few words")}, {"prompt", str_("the common prompt")},
                {"tasks", {{"type", "array"}, {"items", {{"type", "object"}}}, {"description", "[{session | cwd, prompt, after: [index]}]"}}},
                {"match", {{"type", "object"}, {"description", "{under, has, name, max}"}}},
                {"wait", {{"type", "object"}, {"description", "{mode: all | first | count, count, timeout_minutes, stop_others}"}}},
                {"retry", {{"type", "boolean"}}}, {"merge", str_("here | session")}, {"table", {{"type", "boolean"}}},
                {"confirmed", {{"type", "boolean"}, {"description", "the user agreed to the projects found (match)"}}}}, {"label"}),
        tool_("group_status", "The progress of a group (its tasks, their state and answers so far); none: every group of this run.", {{"group", str_("fN")}}, {}),
        tool_("group_cancel", "Stop a group: its tasks not started are cancelled, the running ones interrupted when interrupt is true.",
            {{"group", str_("fN")}, {"interrupt", {{"type", "boolean"}}}}, {"group"}),
        tool_("task_act", "Act on a task: cancel | delete | archive | unarchive | force (started now, past the limit of parallel sessions) | retry (a failed one again) | "
            "set (change priority, timeout_minutes, retry, max_cost, max_tokens, notify, prompt of one not ended).",
            {{"id", str_("task id (task_list)")}, {"action", str_("cancel | delete | archive | unarchive | force | retry | set")}, {"reason", str_("why (optional)")},
             {"priority", int_("set")}, {"timeout_minutes", int_("set")}, {"retry", int_("set")}, {"max_cost", {{"type", "number"}}}, {"max_tokens", int_("set")}, {"notify", bool_("set")}}, {"id", "action"}),
        tool_("schedule_add", "WHEN something must happen at a time or repeatedly (while xcluster runs). action: prompt (default; to session, else you: \"[scheduled wN] text\") | notify "
            "(desktop) | spawn (options.cwd, text: its prompt) | task | command (options.command run locally, NO model, output sent when not empty: 0 token). "
            "When: when once, every, cron or reset (at each reset of that limit window). Condition if: {session_idle, command (exits 0), file_changed, usage: \"5h>80\" | \"7d<30\"}; "
            "not met: that run is skipped. ack: asked again every nag minutes until schedule_act ack. dry_run: only shows when it would fire.",
            {{"when", str_("+30m, +2h, +1d, HH:MM (today, else tomorrow), YYYY-MM-DD HH:MM (in tz)")}, {"text", str_("the prompt / the notification / the task")},
             {"action", str_("default prompt; autonome (cron, end HH:MM or minutes, options) only after the user's yes")}, {"session", str_("the session of a prompt / of the output (default: g, you)")},
             {"every", int_("minutes between two (0 / missing: once)")}, {"cron", str_("min hour day month weekday: */15 9-17 * * mon-fri")},
             {"days", str_("only these days: mon-fri, mon,wed, weekdays, weekend")}, {"window", str_("only inside: HH:MM-HH:MM[,HH:MM-HH:MM]")}, {"quiet", str_("never inside: HH:MM-HH:MM")},
             {"tz", str_("timezone of the above (default: this computer's)")}, {"until", str_("ended after this time (when's formats)")}, {"max_runs", int_("ended after this many runs")},
             {"reset", str_("5h | 7d")}, {"ack", bool_("asked again until acknowledged")}, {"nag", int_("minutes between asks (default 10)")},
             {"if", obj_("{session_idle, command (+ code, stdout / contains / regex: what it must return; fail_after: failures in a row before the schedule is cancelled), file_changed, usage}")},
             {"options", obj_("spawn: {cwd, name, backend, mode, effort, profile, one_shot}; task: task_add options; command: {command, output: prompt | notify, cwd, timeout_seconds}; autonome: {minutes or end HH:MM, permissions, models, questions, global_questions, retries}")},
             {"dry_run", bool_("nothing made: the next times it would fire")}}, {"text"}),
        tool_("schedule_list", "The schedules: id, status, next time and the next ones, rules, conditions, runs, skipped, last runs (history), note.",
            {{"archived", bool_("also the archived")}, {"id", str_("one schedule")}}, {}),
        tool_("schedule_edit", "Change a schedule not ended: any field of schedule_add (when, text, every, cron, days, window, quiet, tz, until, max_runs, if, options...), pause: true / false.",
            {{"id", str_("schedule id (w1...)")}, {"when", str_("a new time")}, {"text", str_("")}, {"every", int_("minutes")}, {"cron", str_("")}, {"days", str_("")}, {"window", str_("")}, {"quiet", str_("")},
             {"tz", str_("")}, {"until", str_("")}, {"max_runs", int_("")}, {"pause", bool_("paused / resumed")}, {"if", obj_("")}, {"options", obj_("")}}, {"id"}),
        tool_("schedule_act", "Schedule: pause | resume | snooze (minutes, default 30) | ack (stops an ack reminder) | trigger (now, conditions skipped) | cancel | delete | archive | unarchive.",
            {{"id", str_("schedule id")}, {"action", str_("pause | resume | snooze | ack | trigger | cancel | delete | archive | unarchive")}, {"minutes", int_("snooze")}, {"reason", str_("why (optional)")}}, {"id", "action"}),
        tool_("ask", "Ask the user in xcluster's popup (replaces AskUserQuestion) and wait for the answers: for a real choice, "
            "not a question in text. Paths become links, an option naming an image shows it. Sizes: the user's. Option preview (shown beside the list): markdown, a ```diff block, an image path, a "
            "display block as JSON ({\"type\": \"image\" | \"table\" | \"chart\", ...}) or a fixed-width mock-up - one for EVERY option compared. Recommended option "
            "first, \" (Recommended)\" ending its label. The user may type another answer, or answer later: the call returns at "
            "once, the answers come as a message. A message of the user while it waits: the call returns "
            "it and the popup id (still open); call again with update: <id> and the questions as they should be now - an answer is "
            "kept on a question of the same text, \"was\" names the question (from 1) a rewritten one replaces, \"answer\": keep | adapt (kept, to check) | reset; "
            "reply: one short line shown in the popup (nothing to change: reply alone, same questions). A big set (several themes): "
            "categories instead, each held to the size of one call, answered in any order, sent "
            "at once; with update, \"was\" counts across the categories in order.",
            {{"update", str_("popup id to rewrite in place (given when the user wrote to you)")},
             {"reply", str_("with update: a short line shown in the popup")},
             {"questions", {{"type", "array"}, {"description", "asked one after the other in one popup"}, {"items", question_schema_()}}},
             {"categories", {{"type", "array"}, {"description", "instead of questions: a menu of themes"}, {"items", {{"type", "object"}, {"properties", {
                {"name", str_("short, shown in the menu")}, {"description", str_("one line: what its questions decide")},
                {"questions", {{"type", "array"}, {"description", "each one like an item of questions"}, {"items", {{"type", "object"}}}}}}},
                {"required", {"name", "questions"}}}}}}}, {}),
        tool_("notify", "A desktop notification to the user now (something done, something needing them); off when the user turned them off.",
            {{"text", str_("the message")}, {"title", str_("its title (default: xcluster)")}, {"urgent", {{"type", "boolean"}, {"description", "stays on screen"}}}}, {"text"}),
        tool_("report_status", "WHEN a long turn has news before its end (milestone, blocker, question). Tells whoever follows you now, turn not ended: \"[status from <name> (<id>)] text\". "
            "Only for what cannot wait for your final message. One every 30 s, each costs them a turn.", {{"text", str_("the status, compact")},
                {"kind", str_("step|error|critical")}, {"next", {{"type", "boolean"}, {"description", "send up your next background wake"}}}}, {}),
        tool_("shell_alias", "The aliases of the user's shell and what agents do with each: keep, bypass (command <name>) or refuse. list: those nobody "
            "decided (or one by name). decide: one of those, when its use is clear.", {{"action", str_("list|decide")}, {"name", str_("alias")},
                {"decision", str_("keep|bypass|refuse")}, {"note", str_("why, short")}}, {}),
        tool_("schedule_cancel", "Cancel a schedule.", {{"id", str_("schedule id (w1...)")}}, {"id"}),
        tool_("task_cancel", "Cancel a task.", {{"id", str_("task id (t1...)")}}, {"id"}),
        tool_("search", "Full-text search in the history of every session, and in their categories and tags (\"#bugfix\": the sessions with that category or tag only). "
            "The first 20 hits, each cut at 400 characters (limit, max_chars).", {{"text", str_("text to find")}, {"session", str_("in this session only")},
            {"limit", int_("hits (default 20)")}, {"max_chars", int_("characters of each hit (default 400)")}}, {"text"}),
        tool_("export", "Export the conversation of a session as Markdown (to a file when path is given: a .md / .txt out of the hidden folders).",
            {{"session", session}, {"path", str_("file (optional)")}}, {"session"}),
        tool_("providers", "Providers / backends and whether they are ready (logged in, key stored, server up).", nullptr, {}),
        tool_("web_access", "The web access of xcluster on this LAN (a browser of the same network drives it after a 6-digit code, one at a "
            "time): its address, code and the browser connected; action on / off (this run), kick (the browser out, a new code), pin (a new code). "
            "Give the user the address and the code when they ask to open it.",
            {{"action", {{"type", "string"}, {"enum", {"", "on", "off", "kick", "pin"}}, {"description", "empty: the state only"}}}}, {}),
        tool_("external_conversations", "The conversations of the agents of this computer opened outside xcluster (Claude Code, Codex, opencode, "
            "Qwen Code): agent, id, title, folder, first prompt, age; the newest first. To open one here: session_import.",
            {{"agent", str_("claude | codex | opencode | qwen (empty: all)")}, {"limit", {{"type", "integer"}, {"description", "30 by default"}}}}, {}),
        tool_("session_import", "Open a conversation of another agent (external_conversations) as a sub-session resuming it: its transcript shown, the "
            "same conversation goes on here. fork (Claude Code): a copy, the original untouched - use it when it may still be open elsewhere.",
            {{"agent", str_("claude | codex | opencode | qwen")}, {"id", str_("its id (a unique prefix is enough)")}, {"name", str_("name of the session")},
             {"fork", {{"type", "boolean"}, {"description", "a copy (Claude Code)"}}}}, {"agent", "id"}),
        tool_("session_fork", "A copy of a sub-session of Claude Code: a new sub-session with its conversation so far (its context), each one goes on "
            "apart. Only when the user allowed it (settings: Global session can fork).", {{"session", session}, {"name", str_("name of the copy")}}, {"session"}),
        tool_("session_transcript", "The transcript of a session: index, kind (user, assistant, thinking, tool, tool_result, system, error, display), "
            "text. Read only what you need: query (every word, any case) and kinds narrow it, from / count take a window of the matches "
            "(from negative: from the end; default the last 50, 500 max), each text cut at 2000 characters (max_chars, 0: whole); total and "
            "matched tell what is left. A long one to understand: summarize instead.",
            {{"session", session}, {"query", str_("only the entries with these words")}, {"kinds", str_("only these kinds, comma separated: user,assistant,tool_result...")},
             {"from", int_("first match (negative: from the end, default -50)")}, {"count", int_("how many (default 50, 500 max)")},
             {"max_chars", int_("characters of each entry (default 2000, 0: whole)")}}, {"session"}),
        tool_("session_context", "Give a context to a session as a prompt it keeps for its next requests (it answers \"ok\"): source = session:<id> "
            "(the conversation of another session), <agent>:<id> (a conversation of external_conversations), or a file path.",
            {{"session", session}, {"source", str_("session:<id> | claude:<id> | codex:<id> | qwen:<id> | a file")},
             {"summarize", bool_("give its summary by a small model instead (a few hundred tokens, not up to 60k characters)")}, {"focus", str_("summarize: what matters")}}, {"session", "source"}),
        tool_("summarize", "WHEN a transcript, log or file is too long to read whole. The gist of something too long to read whole, by a small model (haiku for Anthropic; it reads, you get ~words "
            "words): a session (session:<id>), a conversation of another agent (claude:<id>...), a file, or a text. Use it before reading a big "
            "transcript, log or file into your context.", {{"source", str_("session:<id> | claude:<id> | codex:<id> | qwen:<id> | a file (or text)")},
             {"text", str_("the text itself (no source)")}, {"focus", str_("what matters: a question, a topic")}, {"words", int_("at most (default 200)")}}, {}),
        tool_("session_messages", "The real conversation of a sub-session of Claude Code (what its model sees): its messages with index, role, text, "
            "tools; the last 40 by default, each text cut at 2000 characters - query, kinds (roles: user, assistant), from / count, max_chars "
            "like session_transcript. To rewrite it: session_edit.", {{"session", session}, {"query", str_("only the messages with these words")},
             {"kinds", str_("roles: user, assistant")}, {"from", int_("first match (negative: from the end, default -40)")}, {"count", int_("how many (500 max)")},
             {"max_chars", int_("characters of each text (default 2000, 0: whole)")}}, {"session"}),
        tool_("session_edit", "Rewrite the conversation of a sub-session of Claude Code (indexes of session_messages): replace texts, delete messages "
            "(a tool call and its result go together), keep only the first N; written as a new conversation (the old one kept), the session "
            "started again on it, its transcript shown again. Only when it is idle and the user allowed it (settings: Global session can edit).",
            {{"session", session}, {"replace", {{"type", "array"}, {"description", "[{index, text}]"}}},
             {"delete", {{"type", "array"}, {"description", "[index, ...]"}}}, {"keep", {{"type", "integer"}, {"description", "keep the first N messages"}}}},
            {"session"}),
        tool_("session_display", "WHEN you show the user a checklist, table or progress. Adds it to a session's transcript (a sub-session, or g: yours) without a prompt: "
            "the user sees it, its agent never. display = {type, title?, ...}: " + cluster::display_help() + ". Or only text (markdown).", {{"session", session}, {"display", {{"type", "object"}, {"description", "{type, ...}"}}},
            {"text", str_("markdown (when no display)")}, {"title", str_("its title")}}, {"session"}),
        tool_("session_display_update", "Replace a display you put (its id, given back by session_display): the steps of a long work, a "
            "progress, a checklist, a table that changes. The user sees it change in place.",
            {{"session", session}, {"id", str_("its id")}, {"display", {{"type", "object"}, {"description", "{type, ...}"}}}}, {"session", "id", "display"}),
        tool_("session_display_get", "A display of a session as it is now: the items the user ticked (checklist), the buttons clicked "
            "(actions), the values sent (form, they also come to you as a message).", {{"session", session}, {"id", str_("its id")}}, {"session", "id"}),
        tool_("session_pin", "WHEN something must stay in view whatever the scroll (a plan, checklist, form, table, status, note): pinned above the session's prompt (one pin "
            "per session, a new one replaces it). A live "
            "display stays live while pinned (session_display_update). Give display (the id of a display, or a block {type, ...} put in the "
            "transcript and pinned at once) or index (an entry of session_transcript: a display or a message). Only when the user allowed it "
            "(settings: Global session can pin); they can unpin by hand.",
            {{"session", session}, {"display", {{"description", "id of a display (session_display), or a block {type, ...}"}}},
             {"index", {{"type", "integer"}, {"description", "an entry of the transcript (negative: from the end)"}}}, {"title", str_("its title")}}, {"session"}),
        tool_("session_unpin", "Remove the pin of a session (its item stays in the transcript).", {{"session", session}}, {"session"}),
        tool_("autonome", "The autonomous mode (user away: sessions go on, asks decided by its options, screens locked): state (options, counts, last decisions) or start - only after the user's yes in a question (\"I'm leaving\": "
            "ask them its options first). Options: permissions global|deny|allow|auto, models deny|allow|global, questions later|recommended|global|mixed, "
            "global_questions wait|answer, retries (0 no limit), minutes or until (unix s: the end of its window). Every night: schedule_add action autonome. "
            "aside: leave a question or a permission request you were given to the user (session, request_id, why). Only the user quits it.",
            {{"action", {{"type", "string"}, {"enum", {"state", "start", "aside"}}}}, {"options", {{"type", "object"}}}, {"session", session},
             {"request_id", str_("aside: of the question")}, {"why", str_("aside: in one line")}}, {"action"}),
        tool_("session_pin_get", "What is pinned on a session: {kind, id, title, by}, or nothing.", {{"session", session}}, {"session"}),
        tool_("docs", "The documentation of xcluster itself (its sessions, tools, settings, keys, interfaces, security), online (its index read once a day): action search (default) "
            "finds the pages, settings, tools and keys that answer a question (typos are tolerated); page gives the page of a screen of the app or a page name; open shows it to the user "
            "in their browser. Use it to answer a question about how xcluster works instead of guessing.",
            {{"action", str_("search (default) | page | open")}, {"query", str_("what to look for (search)")}, {"page", str_("a page (settings, orchestrator, taxonomy...) or a screen of the app (settings, question, graph...) (page, open)")},
             {"lang", str_("en (default) | fr")}}, {}),
        tool_("voice_engines", "The engines of the voice: speech to text ([voice] listen_model) and text to speech ([voice] say_engine), "
            "local or free-tier APIs: what each one handles (languages), its strengths and limits against the others, its free use, its "
            "voices, its links, ready (installed / API key stored), used. To change one: settings_set; a key: the user runs "
            "xcluster auth login <provider>.", nullptr, {}),
        tool_("code_profile_list", "WHEN you drive an MCP server through code mode the first time. The profiles of the code mode: notes per kind of MCP server (how to use it well through code), shared by xcluster and the "
            "code-mode skill - name, server (name patterns), tools, mode (the route of the servers it applies to: auto | internal | external | direct), "
            "shipped or yours, the custom servers it applies to now. Write one (code_profile_write) when you learn how a server is best used.", nullptr, {}),
        tool_("code_profile_read", "The whole text of one profile of the code mode (code_profile_list).", {{"name", str_("its name")}}, {"name"}),
        tool_("code_profile_write", "Create or replace a profile of the code mode in the user's folder (a shipped one of the same name is replaced). Text: header lines "
            "`tools: a, b` (it applies to a server having one of these tools) and / or `server: *pattern*` (its name), optional `mode: auto | internal | external | "
            "direct` (the route of those servers: profile > the server's own route > the global one), optional `connection: shared`, then a line `---`, then the "
            "notes shown the first time the server comes up (what to do in one script, what to print, its pitfalls). Short and concrete.",
            {{"name", str_("its name: letters, digits, - and _")}, {"text", str_("the whole file: header, ---, notes")}}, {"name", "text"}),
        tool_("review_request", "A cross review ([policy] cross_review on): the changes of a session (its git diff, its last commits) read by an agent of another "
            "provider (review_with, else the review role, else another one than the session's) in a one-shot session of its own that edits nothing; its answer goes to "
            "the session reviewed as \"[review by <backend> of your changes]\", which checks and fixes. Use it for a risky change, before a push or a release. A "
            "sub-session reviews its own changes (session empty).", {{"session", str_("the session whose changes are reviewed (a sub-session: empty, itself)")},
            {"focus", str_("what to look at first (a file, a risk)")}, {"backend", str_("<provider>[/<model>] of the reviewer (default: the policy's)")}}, {}),
        tool_("image_generate", "Generate an image ([images] on, Settings > Images): by the provider of the settings (openai, google Imagen / Gemini, xai, "
            "stability, replicate, fal, bfl FLUX, a local ComfyUI or Ollama). [images] ask (the default): the user decides each time, the path of the image comes back "
            "to you as a message; else it is made now and its path is in the answer (view: true shows you the image too). Its file: out (a path in your folder), "
            "else the folder of the images. Limited to max_per_day a day; every image may cost: one when it is needed, a precise prompt.",
            {{"prompt", str_("what the image shows: subject, style, composition, colors, text in it (4000 characters at most)")},
            {"provider", str_("one of the providers above (default: [images] provider)")}, {"model", str_("a model of that provider (default: [images] model, else its own)")},
            {"size", str_("WIDTHxHEIGHT, 1024x1024 by default (an aspect ratio for the providers that take one)")},
            {"out", str_("the file to write, in your folder (its extension follows the image: .png, .jpg, .webp)")},
            {"view", bool_("made now (ask off): the image in the answer too, to look at it")}}, {"prompt"}),
        tool_("lead_spawn", "Start a sub-global for a category: a session that drives the sessions of that category (prompts, follow-ups, one integration and build) and "
            "reports to you, so you talk to it instead of each of them. One per category ([global] max_leads at once); worth it when a category has several active "
            "sessions or a long running theme, not for one session. [global] leads: ask (the default: the user decides, their answer comes back to you as a message), "
            "auto (started at once), off (refused).", {{"category", str_("the category it leads (lower case, as session_describe sets it)")},
            {"reason", str_("why it is useful now, shown to the user")}, {"cwd", str_("its folder (default: the one of a session of the category)")},
            {"prompt", str_("its first prompt (default: list the sessions of the category and report)")}, {"backend", str_("<provider>[/<model>] (default: [agent])")}},
            {"category"}),
        tool_("lead_push", "A sub-global's push: `git push` is taken away from you; this asks the user, each time, with what goes out (git status and the commits), and "
            "pushes on their Allow; their answer and the outcome come back to you as a message. Call it once per push, after the build and the checks.",
            {{"cwd", str_("a folder of the repository (default: yours)")}, {"remote", str_("the remote (default: the upstream)")}, {"branch", str_("the branch (default: the current one)")},
            {"reason", str_("what goes out, in a few words, shown to the user")}}, {}),
        tool_("session_promote", "Make a sub-session under you a sub-global: the same session and conversation, it may then have sessions of its own (session_split). "
            "Done at the end of its running turn (never interrupted); it is told its new place (hidden). [agent] orchestration ultra: at once; hybrid / compact: the user "
            "decides first, their answer comes back to you as a message.", {{"session", session}, {"reason", str_("why, in a few words, shown to the user")}}, {"session"}),
        tool_("session_demote", "Make a sub-global under you a sub-session again; its children go to its parent (children: reattach, the default) or are closed with "
            "it (close). Asked to the user like session_promote.", {{"session", session}, {"children", str_("reattach (default: to its parent) | close")},
            {"reason", str_("why, shown to the user")}}, {"session"}),
        tool_("session_split", "Split the work of a session under you in parts: each part a task that starts its own sub-session under it, with a written "
            "brief (no fork of its conversation: name the files to read, session_context of it if useful), their answers going back to it. A sub-session split "
            "becomes a sub-global first. Asked to the user like session_promote; [global] max_leads and [agent] sub_spawn_cap kept.",
            {{"session", session}, {"parts", {{"type", "array"}, {"description", "1 to 8 parts"}, {"items", {{"type", "object"}, {"properties", {
                {"name", str_("the name of its session")}, {"prompt", str_("its brief: the part it takes, what to read, what to answer")},
                {"cwd", str_("its folder (default: the one of the session split)")}, {"backend", str_("<provider>[/<model>] (default: the one of the session split)")}}},
                {"required", {"name", "prompt"}}}}}}, {"reason", str_("why, shown to the user")}}, {"session", "parts"}),
        tool_("session_reparent", "Move a session of your tree under another parent (a global or a sub-global), or out of the trees (parent empty: a global if it has "
            "children, else an annex). kind: its kind there (default: kept when it fits). Asked to the user like session_promote.",
            {{"session", session}, {"parent", str_("its new parent (empty: no parent)")}, {"kind", str_("global | sub-global | sub-session | annex (default: kept when it fits)")},
            {"reason", str_("why, shown to the user")}}, {"session"}),
        tool_("session_request_split", "Your work is too big for one session (its context fills, it runs for long, several parts could run side by side): asks your "
            "parent to split it (session_split). It decides; its answer comes back as a message. Never stops your turn.",
            {{"reason", str_("why: what is too big")}, {"parts", str_("the parts you see, in a few words each")}}, {"reason"}),
        tool_("skill_list", "The skills the agents see: xcluster's (its folder, linked for Claude Code, Codex... - [plugins] skill_links), the user's "
            "(~/.claude/skills), the project's (.claude/skills), the plugin sources' and the other agents': name, description, where, path, the agents linked.", nullptr, {}),
        tool_("skill_read", "The files of a skill and the text of one (SKILL.md by default).", {{"name", str_("its name")}, {"file", str_("a file of it: scripts/x.py, "
            "references/y.md (default SKILL.md)")}}, {"name"}),
        tool_("skill_check", "A skill against the Agent Skills format (Claude Code, Codex and opencode read the same): SKILL.md, its --- block (name = its folder, "
            "a-z 0-9 -, description: what it does and when to use it, 1024 at most), the files it names, its scripts. {ok, errors, warnings}.", {{"name", str_("its name")}}, {"name"}),
        tool_("skill_audit", "Audit a skill before it is used or installed: rules on each line (downloads run, trees removed, root, keys read, data sent out, "
            "persistence, encoded blobs, orders to ignore instructions or hide from the user), permissions (setuid, world writable, links out, executables), "
            "integrity (changed since xcluster wrote it). {verdict danger | review | clean, findings}.",
            {{"name", str_("its name")}}, {"name"}),
        tool_("skill_create", "Create a skill in xcluster's folder, linked at once for the agents of the user (Claude Code, Codex...): SKILL.md written from name, "
            "description and body, other files given in files. Make one when a way of working repeats (a procedure, a checklist, scripts); body: short "
            "instructions, details in references/, code in scripts/. Checked and audited: its result says.",
            {{"name", str_("a-z, 0-9 and -, 64 at most (its folder)")}, {"description", str_("what it does and when to use it, one line, 1024 at most")},
             {"body", str_("the instructions (Markdown) after the --- block")}, {"files", {{"type", "object"}, {"description", "other files: {\"scripts/run.py\": \"text\", "
             "\"references/api.md\": \"...\"} (a #! script made executable)"}}}}, {"name", "description", "body"}),
        tool_("skill_write", "Change or add one file of an existing skill (not a plugin source's): the user is asked Allow / Deny beside the diff; returns {asked}, "
            "the answer comes back to you as a message ([reply] ...). One call per file; give the whole new text.",
            {{"name", str_("its name")}, {"file", str_("SKILL.md (default) or scripts/x.py...")}, {"text", str_("the whole new text of the file")},
             {"reason", str_("why, one sentence (shown to the user)")}}, {"name", "text"}),
        tool_("skill_install", "Install a skill from a folder, a .zip or a repository (owner/repo, an https URL): copied apart, checked and audited, then the user is "
            "asked Allow / Deny beside the audit; returns {asked, verdict, findings}, the answer comes back to you as a message. Several skills in the source: name picks one.",
            {{"source", str_("a folder (~/... or /...), a .zip, owner/repo or a git URL")}, {"name", str_("the skill in the source (several in it)")}}, {"source"}),
        tool_("skill_remove", "Remove a skill (xcluster's, the user's or the project's; a plugin source's: Settings > Plugins): the user is asked Allow / Deny; "
            "moved to the trash of xcluster, unlinked. Returns {asked}, the answer comes back to you as a message.",
            {{"name", str_("its name")}, {"reason", str_("why, one sentence (shown to the user)")}}, {"name"}),
        tool_("remote_control", "Remote Control of the global session (you): on, the user can go on with you from claude.ai / the Claude app (live both ways); off.",
            {{"on", {{"type", "boolean"}, {"description", "true: on, false: off"}}}}, {"on"}),
        tool_("ui_state", "What the interface of xcluster shows: the session shown, the layout, the style, Remote Control, vim; the choices.", nullptr, {}),
        tool_("ui_focus", "Show a session in the interface (a sub-session, or g: you again), while you go on talking.", {{"session", session}}, {"session"}),
        tool_("ui_layout", "Layout of the interface: list (the list + one session), grid (every session at once), tabs (window / web page only: the terminal shows the list).",
            {{"layout", str_("list | grid | tabs")}}, {"layout"}),
        tool_("ui_style", "Colors of the interface (ui_state: the styles).", {{"style", str_("a style name")}}, {"style"}),
        tool_("ui_panel", "Show / hide a panel for every session of the kind of the one given (global, sub-global, sub-session, annex): skills, tokens, "
            "context, cost, git, diff, tools, files.",
            {{"session", session}, {"panel", str_("skills | tokens | context | cost | git | diff | tools | files")}}, {"session", "panel"}),
        tool_("settings_get", "The settings of xcluster (the settings page): section, key, value, choices, help. section: one section only.",
            {{"section", str_("ui | agent | commands | global | sessions | voice | service (optional)")}}, {}),
        tool_("settings_set", "Change one setting of xcluster (written in its config.toml, applied live except the ones marked at_next_start).",
            {{"section", str_("section of the option")}, {"key", str_("its key (settings_get)")}, {"value", str_("the new value (true / false, a number, a choice, a text)")},
                {"confirmed", str_("\"true\" only when the user explicitly asked for this value: a dangerous one is refused without it - ask the user first. "
                    "Protected ones (shell / web access, permissions, programs run, MCP) are always refused: the user changes them in the settings")}},
            {"section", "key", "value"}),
    });
    for (const cluster::Json& tool: cluster::orchestrator_tools()) // the heavy jobs (Orchestrator-Control.cpp)
        tools.push_back(tool);
    return tools;
}

_cold static void core_back_(void)
{
    // xcluster being updated: its socket is back in a moment, the agent went on meanwhile
    for (int i = 0; i < 50 && !cluster::Control::alive(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
}

_cold static cluster::Json sub_allowed_(const std::string& session)
{
    // what the core opens to a sub-session, empty when it did not say (not reached, or starting again: its sessions not back yet)
    try {
        const cluster::Json answer = cluster::Control::request({{"cmd", "sub_tools"}, {"origin", "sub"}, {"owner", session}});
        return answer.value("ok", false) ? answer.value("data", cluster::Json::object()) : cluster::Json::object();
    } catch (const utils::exception::IException&) {
        return cluster::Json::object();
    } catch (const std::exception&) { // an odd answer: never the end of the server
        return cluster::Json::object();
    }
}

_cold cluster::Json cluster::mcp_sub_tools(const std::string& session, std::string* told)
{
    // the tools of a sub-session: the ones the settings open to it, lighter (no local command, nothing it cannot use). Never an
    // empty list for a core not there for a moment (every tool of xcluster gone in the middle of a chat): the last list it gave,
    // or the ones open to every sub-session - each call is checked by the core, and the list put right once it answers
    static std::mutex mutex;
    static cluster::Json last = cluster::Json::object();
    core_back_();
    cluster::Json allowed = sub_allowed_(session);
    for (int i = 0; i < 10 && allowed.empty(); ++i) { // its session not back yet
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        allowed = sub_allowed_(session);
    }
    if (told != nullptr) *told = allowed.empty() ? std::string() : allowed.value("tools", cluster::Json::array()).dump();
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (!allowed.empty()) last = allowed;
        else allowed = last;
    }
    if (allowed.empty())
        allowed = {{"tools", {"report_status", "summarize", "shell_alias", "ask", "session_request_split", "code_profile_list", "code_profile_read", "code_profile_write",
            "skill_list", "skill_read", "skill_check", "skill_audit", "schedule_list", "schedule_add", "schedule_edit", "schedule_cancel", "schedule_act",
            "task_list", "task_add", "task_cancel", "task_act"}}};
    const cluster::Json names = allowed.value("tools", cluster::Json::array());
    const bool spawn = allowed.value("spawn", false);
    cluster::Json out = cluster::Json::array();
    for (cluster::Json tool: mcp_tools()) {
        const std::string name = tool.value("name", std::string());
        if (std::find(names.begin(), names.end(), name) == names.end()) continue;
        cluster::Json& properties = tool["inputSchema"]["properties"];
        if (name == "task_add") {
            tool["description"] = "Queue a task for yourself: it runs after your turn (or when its triggers are met: after task ids, after_sessions idle, on_event session_idle / git_push / file) and its "
                "result comes back to you as a message. \"{{t3.result}}\" in a prompt is replaced by the result of t3. Cheaper than a new session: use it for a follow-up, a retry, "
                "something to do later; keep prompts short.";
            for (const char* key: {"target", "lane", "max_concurrency", "notify"})
                properties.erase(key);
            if (!spawn) properties.erase("spawn");
        } else if (name == "session_pin" || name == "session_unpin" || name == "session_pin_get") {
            properties.erase("session");   // its own view only
            tool["inputSchema"]["required"] = cluster::Json::array();
        } else if (name == "schedule_add" || name == "schedule_edit") {
            for (const char* key: {"session", "dry_run"})
                properties.erase(key);
            if (!spawn) properties.erase("options");
            if (name == "schedule_add") tool["description"] = "Wake yourself up (a prompt \"[scheduled wN] text\") or notify the user at a time or on a rule: when (+30m, HH:MM), every (minutes), cron, "
                "days / window / quiet / tz, until, max_runs, if {session_idle, file_changed, usage: \"5h>80\"}; ack: asked again until schedule_act ack. action: prompt (default) | notify"
                + std::string(spawn ? " | spawn | task (options)" : " | task") + ". Every wake-up costs tokens: few, spaced.";
        }
        out.push_back(tool);
    }
    return out;
}

_cold static cluster::Json ask_(const cluster::Json& arguments, const std::atomic<bool>* cancelled)
{
    // the question put in the popup of every interface, then its answer waited for (a long wait in steps of 50 s, the call
    // cancelled by the agent - its turn stopped - closes the popup)
    const std::function<cluster::Json(const std::string&)> text = [](const std::string& said) {return cluster::Json{{"content", {{{"type", "text"}, {"text", said}}}}, {"isError", false}};};
    const std::function<cluster::Json(const std::string&)> error = [](const std::string& said) {return cluster::Json{{"content", {{{"type", "text"}, {"text", said}}}}, {"isError", true}};};
    cluster::Json request = {{"cmd", "question_ask"}, {"origin", "mcp"}, {"tool", "ask"}, {"questions", arguments.value("questions", cluster::Json())},
        {"categories", arguments.value("categories", cluster::Json())}};
    for (const char* key: {"update", "reply"}) // its popup open rewritten in place (after the user wrote to the session)
        if (arguments.contains(key) && arguments[key].is_string()) request[key] = arguments[key];
    const char* sub = std::getenv("XCLUSTER_SESSION");
    if (sub != nullptr && *sub != '\0') {
        request["origin"] = "sub";
        request["owner"] = sub;
    }
    std::string id;
    try {
        core_back_();
        const cluster::Json opened = cluster::Control::request(request);
        if (!opened.value("ok", false)) return error(opened.value("error", std::string("refused")));
        id = opened.value("data", cluster::Json::object()).value("id", std::string());
    } catch (const utils::exception::IException& e) {
        return error(e.info());
    }
    cluster::Json wait = request;
    wait.erase("questions");
    wait.erase("update");
    wait.erase("reply");
    wait["cmd"] = "question_wait";
    wait["id"] = id;
    wait["seconds"] = 2;
    for (;;) {
        if (cancelled != nullptr && cancelled->load()) {
            wait["cmd"] = "question_cancel";
            try {
                (void)cluster::Control::request(wait);
            } catch (const utils::exception::IException&) {} // xcluster gone: nothing left to close
            return error("cancelled");
        }
        cluster::Json state;
        try {
            state = cluster::Control::request(wait).value("data", cluster::Json::object());
        } catch (const utils::exception::IException&) {
            std::this_thread::sleep_for(std::chrono::seconds(2)); // xcluster restarting: asked again
            continue;
        }
        if (!state.value("done", false)) continue;
        if (state.contains("told")) // the user wrote to the session: the popup stays open, rewritten by a call with update
            return text("The user wrote to you about these questions, still open in their popup (id " + id + "; the answers given so far: "
                + state.value("answers", cluster::Json::object()).dump(-1, ' ', false, cluster::JSON_LENIENT) + "): "
                + cluster::Json(state.value("told", std::string())).dump(-1, ' ', false, cluster::JSON_LENIENT) + ". Do what it asks, then call ask with update: \"" + id
                + "\" and the questions as they should be now - in categories again if they were (rewritten, added, removed; per question \"was\" and \"answer\": "
                "keep | adapt | reset) and a short reply - "
                "the popup changes in place and waits for the answers. Nothing to change: the same questions and a reply.");
        if (state.value("parked", false)) // an update of xcluster: the question stays open, its answers come as a prompt
            return text("xcluster is being updated: these questions stay open in the user's popup with what they already chose (id " + id + "), and their "
                "answers come as your next message. Stop here: do not ask them again, do nothing until then.");
        if (state.value("later", false)) { // put on later by the user: no call waits for it
            const cluster::Json given = state.value("answers", cluster::Json());
            return text("question " + id + " will be answered later; treat it as half answered: go on with what you were doing, what depends on it waits or takes a "
                "reversible default, do not ask it again." + (given.is_null() ? std::string() : " Answered so far: " + cluster::answers_text(given)));
        }
        if (state.value("gone", false)) return error("the question was closed without an answer (the session moved on or xcluster restarted): ask again if you still need it");
        if (state.value("declined", false)) return error("The user declined to answer the questions (closed the popup). Do not ask the same thing again right away: go on with what you know, or ask in text.");
        const cluster::Json answers = state.value("answers", cluster::Json::object()); // by category when they were sorted in categories
        return text("The user answered your questions: " + cluster::answers_text(answers) + (answers.is_array() ? " (a question \"(not answered)\": left by the user, "
            "decide it yourself or ask it again later if it matters)" : "") + " Go on with these answers in mind.");
    }
}

// what to ask for less, by tool (said when an answer is cut)
_cold static std::string narrower_(const std::string& tool)
{
    static const std::map<std::string, std::string> hints = {{"session_transcript", "query, kinds, from / count, max_chars"},
        {"session_messages", "query, kinds, from / count, max_chars"}, {"search", "session, limit, max_chars"}, {"export", "path (a file, not the answer)"},
        {"token_stats", "sections"}, {"session_list", "state, category, tag, under"}, {"config_read", "summarize (source: its path)"},
        {"docs", "a narrower question"}, {"external_conversations", "agent"}, {"task_list", "its filters"}, {"schedule_list", "its filters"}};
    const std::map<std::string, std::string>::const_iterator found = hints.find(tool);
    return found != hints.end() ? found->second : "the filters of the tool";
}

// an answer for a model kept in its budget (characters): the biggest lists shortened first (the end of a transcript / messages kept,
// the start of the others), then the longest texts cut; what was cut told in note ("" when it fitted)
_cold static std::string fit_(cluster::Json data, const std::size_t budget, std::string& note)
{
    const std::function<std::string(const cluster::Json&)> dump = [](const cluster::Json& value) {
        return value.is_string() ? value.get<std::string>() : value.dump(-1, ' ', false, cluster::JSON_LENIENT);
    };
    std::string text = dump(data);
    if (text.size() <= budget) return text;
    std::vector<std::string> told;
    if (data.is_string()) { // a text (rtk lines, Markdown): its first lines
        std::size_t cut = text.rfind('\n', budget);
        cut = cut == std::string::npos || cut < budget / 2 ? budget : cut;
        note = "its first " + std::to_string(std::count(text.begin(), text.begin() + static_cast<long>(cut), '\n') + 1) + " lines of "
            + std::to_string(std::count(text.begin(), text.end(), '\n') + 1);
        return cluster::head_utf8(text, cut);
    }
    std::map<std::string, std::size_t> before; // a list cut: its size first, what is left of it
    std::map<std::string, std::size_t> after;
    for (int round = 0; round < 16 && text.size() > budget; ++round) {
        cluster::Json* biggest = nullptr;
        std::size_t size = 0;
        std::string where;
        const std::function<void(cluster::Json&, const std::string&, int)> walk = [&](cluster::Json& value, const std::string& path, const int depth) {
            if (value.is_array() && value.size() > 1)
                if (const std::size_t weight = dump(value).size(); weight > size) {
                    size = weight;
                    biggest = &value;
                    where = path;
                }
            if (depth >= 3) return;
            if (value.is_object())
                for (auto &[key, child]: value.items())
                    walk(child, path.empty() ? key : path + "." + key, depth + 1);
            else if (value.is_array())
                for (cluster::Json& child: value)
                    walk(child, path, depth + 1);
        };
        walk(data, "", 0);
        if (biggest == nullptr) break;
        const std::string named = where.empty() ? "the list" : where;
        before.emplace(named, biggest->size());
        const std::size_t count = biggest->size();
        std::size_t keep = std::max<std::size_t>(1, static_cast<std::size_t>(static_cast<double>(count) * 0.9 * static_cast<double>(budget) / static_cast<double>(text.size())));
        keep = std::min(keep, count - 1);
        const bool tail = where.ends_with("entries") || where.ends_with("messages") || where.ends_with("items");
        if (tail) biggest->erase(biggest->begin(), biggest->begin() + static_cast<long>(count - keep));
        else biggest->erase(biggest->begin() + static_cast<long>(keep), biggest->end());
        after[named] = keep;
        text = dump(data);
    }
    for (const auto &[where, count]: before) {
        const bool tail = where.ends_with("entries") || where.ends_with("messages") || where.ends_with("items");
        told.push_back(where + ": the " + (tail ? "last " : "first ") + std::to_string(after[where]) + " of " + std::to_string(count));
    }
    std::size_t texts = 0;
    for (int round = 0; round < 24 && text.size() > budget; ++round) { // the longest texts cut
        cluster::Json* longest = nullptr;
        std::size_t size = 0;
        const std::function<void(cluster::Json&)> walk = [&](cluster::Json& value) {
            if (value.is_string() && value.get_ref<const std::string&>().size() > size) {
                size = value.get_ref<const std::string&>().size();
                longest = &value;
            } else if (value.is_object() || value.is_array()) {
                for (cluster::Json& child: value)
                    walk(child);
            }
        };
        walk(data);
        if (longest == nullptr || size < 400) break;
        const std::size_t over = text.size() - budget;
        *longest = cluster::head_utf8(longest->get<std::string>(), std::max<std::size_t>(300, size > over + 200 ? size - over - 200 : 300)) + " [cut]";
        ++texts;
        text = dump(data);
    }
    if (texts > 0) told.push_back(std::to_string(texts) + " long text" + (texts > 1 ? "s" : "") + " cut");
    if (text.size() > budget) {
        text = cluster::head_utf8(text, budget);
        told.push_back("the rest of it");
    }
    for (const std::string& part: told)
        note += (note.empty() ? "" : "; ") + part;
    return text;
}

_cold static cluster::Json own_tools_(void)
{
    // the tools of the caller: what an unknown name can have meant
    if (const char* sub = std::getenv("XCLUSTER_SESSION"); sub != nullptr && *sub != '\0') return cluster::mcp_sub_tools(sub);
    cluster::Json tools = cluster::mcp_tools();
    tools.erase(std::remove_if(tools.begin(), tools.end(), [](const cluster::Json& tool) {return sub_only_(tool.value("name", std::string()));}), tools.end());
    return tools;
}

_cold cluster::Json cluster::mcp_call(const std::string& asked, const cluster::Json& arguments, const std::atomic<bool>* cancelled)
{
    const std::string name = asked.starts_with("mcp__xcluster__") ? asked.substr(15) : asked; // a script giving the full name
    if (name == "ask" && std::getenv("XCLUSTER_HELPER") == nullptr) return ask_(arguments.is_object() ? arguments : cluster::Json::object(), cancelled);
    static const std::map<std::string, std::string> commands = {
        {"session_list", "list"}, {"session_status", "status"}, {"session_read", "read"}, {"session_spawn", "spawn"}, {"session_send", "send"}, {"session_wait", "wait"},
        {"session_allow", "allow"}, {"session_set_mode", "mode"}, {"session_set_context", "set_context"}, {"session_update", "restart_behind"},{"session_connectors", "connectors"}, {"session_set_model", "model"}, {"models_policy", "models_policy"}, {"work_method", "work_method"}, {"usage", "usage"}, {"token_stats", "token_stats"}, {"cluster_info", "cluster_info"}, {"config_files", "config_files"}, {"config_read", "config_read"}, {"config_write", "config_write"}, {"machine_sync", "machine_sync"}, {"session_interrupt", "interrupt"}, {"session_close", "close"},
        {"session_restore", "restore"}, {"session_trash", "trash"}, {"session_purge", "purge"}, {"session_rename", "rename"}, {"session_describe", "describe"}, {"taxonomy", "taxonomy"}, {"session_continue", "resume"}, {"session_fanout", "fanout"}, {"group_status", "group_status"}, {"group_cancel", "group_cancel"}, {"session_cd", "cd"},
        {"report_status", "report_status"}, {"shell_alias", "shell_alias"}, {"task_add", "task_add"}, {"task_list", "task_list"}, {"schedule_add", "schedule_add"}, {"schedule_list", "schedule_list"}, {"schedule_edit", "schedule_edit"}, {"schedule_act", "schedule_act"}, {"schedule_cancel", "schedule_cancel"}, {"notify", "notify"}, {"task_cancel", "task_cancel"}, {"task_act", "task_act"}, {"search", "search"}, {"export", "export"},
        {"providers", "providers"}, {"voice_engines", "voice_engines"}, {"docs", "docs"}, {"web_access", "web"},
        {"session_display", "display"}, {"session_display_update", "display_update"}, {"session_display_get", "display_get"}, {"session_pin", "pin"}, {"session_unpin", "unpin"}, {"session_pin_get", "pin_get"}, {"autonome", "autonome"}, {"external_conversations", "external"}, {"session_import", "import"}, {"session_fork", "fork"}, {"session_transcript", "transcript"},
        {"session_context", "context"}, {"summarize", "summarize"}, {"session_messages", "messages"}, {"session_edit", "edit"}, {"remote_control", "remote"}, {"ui_state", "ui_state"}, {"ui_focus", "ui_focus"}, {"ui_layout", "ui_layout"},
        {"ui_style", "ui_style"}, {"ui_panel", "ui_panel"}, {"settings_get", "settings_get"}, {"settings_set", "settings_set"},
        {"code_profile_list", "code_profile_list"}, {"code_profile_read", "code_profile_read"}, {"code_profile_write", "code_profile_write"},
        {"review_request", "review_request"}, {"image_generate", "image_generate"}, {"lead_spawn", "lead_spawn"}, {"lead_push", "lead_push"}, {"session_promote", "promote"}, {"session_demote", "demote"}, {"session_split", "split"}, {"session_reparent", "reparent"},
        {"session_request_split", "request_split"}, {"skill_list", "skill_list"}, {"skill_read", "skill_read"}, {"skill_check", "skill_check"}, {"skill_audit", "skill_audit"}, {"skill_create", "skill_create"},
        {"skill_write", "skill_write"}, {"skill_install", "skill_install"}, {"skill_remove", "skill_remove"},
    };
    auto it = commands.find(name);
    const std::string orchestrator = cluster::orchestrator_command(name); // heavy_run, jobs_*, job_*, hardware_scan, orchestrator_config
    if (it == commands.end() && orchestrator.empty())
        return {{"content", {{{"type", "text"}, {"text", cluster::mcp_unknown_help(name, own_tools_())}}}}, {"isError", true}};

    cluster::Json request = arguments.is_object() ? arguments : cluster::Json::object();
    request["cmd"] = orchestrator.empty() ? it->second : orchestrator;
    request["origin"] = "mcp"; // the global session: the limits the user set for it
    request["tool"] = name;    // off in the settings (MCP page): refused
    if (const char* helper = std::getenv("XCLUSTER_HELPER"); helper != nullptr && *helper != '\0') {
        if (!cluster::helper_tool(name))
            return {{"content", {{{"type", "text"}, {"text", "the helper only reads: " + name + " refused (the ? chat never changes anything: tell the user to ask a session for it)"}}}}, {"isError", true}};
        request["origin"] = "helper"; // read only: the core checks it too
        request.erase("tool");
    }
    if (const char* sub = std::getenv("XCLUSTER_SESSION"); sub != nullptr && *sub != '\0') {
        request["origin"] = "sub"; // the MCP of a sub-session: its own tasks / schedules only (the core checks it)
        request["owner"] = sub;
    }
    if (name == "session_list") request["global"] = request.value("origin", std::string()) == "helper"; // the global session lists the others
    if (name == "session_send" && !request.contains("text")) { // the model names it like the prompt of session_spawn: never sent empty
        for (const char* alias: {"prompt", "message", "content"})
            if (request.contains(alias)) {
                request["text"] = request[alias];
                break;
            }
    }
    if (name == "session_send" && !request.contains("reply")) request["reply"] = true; // its answer comes back (no polling)
    if (name == "session_send") request["from"] = "global"; // marked for the sub-session: a compact answer, for a model
    if (name == "token_stats" && request.value("sections", std::string()).empty() && request.value("format", std::string()) != "json") request["sections"] = "total,origin,context,hot";
    cluster::Json response;
    try {
        core_back_();
        response = cluster::Control::request(request);
    } catch (const utils::exception::IException& e) {
        return {{"content", {{{"type", "text"}, {"text", e.info()}}}}, {"isError", true}};
    }
    const bool ok = response.value("ok", false);
    std::string help; // a call badly made: the arguments of the tool said with its error, a misspelled one even when it went through
    for (const cluster::Json& tool: cluster::mcp_tools())
        if (tool.value("name", std::string()) == name) {
            const bool refused = !ok && response.value("error", std::string()).starts_with("not allowed"); // the arguments are not the matter
            if (!refused) help = cluster::mcp_arguments_help(tool, arguments, !ok);
            break;
        }
    // read by a model, not a human: compact JSON, its empty fields left out (like rtk: every token says something)
    const std::function<void(cluster::Json&)> prune = [&prune](cluster::Json& value) {
        if (value.is_object()) {
            for (auto it = value.begin(); it != value.end();) {
                prune(*it);
                const bool empty = it->is_null() || (it->is_string() && it->get_ref<const std::string&>().empty()) || ((it->is_array() || it->is_object()) && it->empty());
                it = empty ? value.erase(it) : std::next(it);
            }
        } else if (value.is_array()) {
            for (cluster::Json& item: value)
                prune(item);
        }
    };
    cluster::Json data = response.value("data", cluster::Json());
    prune(data);
    if (!ok) return {{"content", {{{"type", "text"}, {"text", response.value("error", std::string("error")) + (help.empty() ? "" : "\n" + help)}}}}, {"isError", true}};
    if (data.is_null() || (data.is_object() && data.empty())) return {{"content", {{{"type", "text"}, {"text", "done"}}}}, {"isError", false}};
    if (name == "image_generate" && request.value("view", false) == true && data.is_object() && data.contains("path") && data["path"].is_string()) {
        // the image made now, shown to the session beside its path (8 MB at most)
        std::ifstream file(data["path"].get<std::string>(), std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        cluster::Json content = cluster::Json::array({{{"type", "text"}, {"text", data.dump(-1, ' ', false, cluster::JSON_LENIENT)}}});
        if (!bytes.empty() && bytes.size() <= 8u << 20u)
            content.push_back({{"type", "image"}, {"data", utils::smanip::codec::Base64Codec().encode(bytes)}, {"mimeType", data.value("mime", std::string("image/png"))}});
        return {{"content", content}, {"isError", false}};
    }
    // never more than the context of the session that asks can take: a budget from what is left of it (a tenth, 1.5k to 8k tokens; 6k
    // when unknown), answer_tokens to change it, full: true for the whole answer; past it, cut with what to ask instead
    const cluster::Json caller = response.value("caller", cluster::Json::object());
    const std::int64_t used = caller.value("context", std::int64_t{0});
    const std::int64_t limit = caller.value("limit", std::int64_t{0});
    std::int64_t tokens = limit > 0 ? std::clamp<std::int64_t>((limit - used) / 10, 1500, 8000) : 6000;
    if (request.contains("answer_tokens") && request["answer_tokens"].is_number_integer()) tokens = std::clamp<std::int64_t>(request["answer_tokens"].get<std::int64_t>(), 200, 200000);
    const bool whole = request.value("full", false) == true;
    std::string note;
    const std::string full = data.is_string() ? data.get<std::string>() : data.dump(-1, ' ', false, cluster::JSON_LENIENT); // a text answer (rtk lines, Markdown) kept as it is
    std::string text = whole ? full : fit_(data, static_cast<std::size_t>(tokens) * 4, note);
    // what was cut, what it weighs: a block of its own (the first one stays the data, read as it is by a script)
    const std::string yours = limit > 0 ? " · your context " + cluster::human_tokens(used) + " / " + cluster::human_tokens(limit) : std::string();
    std::string told;
    if (!note.empty())
        told = "[cut by xcluster to ~" + cluster::human_tokens(tokens) + " tokens of ~" + cluster::human_tokens(static_cast<std::int64_t>(full.size() / 4)) + yours + "] shown: " + note
            + ". Ask for less (" + narrower_(name) + "), or again with answer_tokens: N / full: true; summarize gives the gist of a long source.";
    else if (text.size() > 8000) // a big answer: what it weighs
        told = "[~" + cluster::human_tokens(static_cast<std::int64_t>(text.size() / 4)) + " tokens" + yours + "]";
    cluster::Json content = cluster::Json::array({{{"type", "text"}, {"text", text}}});
    if (!told.empty()) content.push_back({{"type", "text"}, {"text", told}});
    return {{"content", content}, {"isError", false}};
}

_cold int cluster::mcp_call_cli(const std::string& tool)
{
    // a call of a script of execute: the arguments on stdin, the whole answer on stdout (:list: the tool definitions)
    if (tool == ":list") {
        cluster::Json tools = cluster::mcp_tools();
        tools.erase(std::remove_if(tools.begin(), tools.end(), [](const cluster::Json& one) {return sub_only_(one.value("name", std::string()));}), tools.end());
        std::cout << tools.dump(-1, ' ', false, cluster::JSON_LENIENT) << std::endl;
        return 0;
    }
    const std::string input((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
    cluster::Json arguments = cluster::Json::object();
    try {
        if (!input.empty()) arguments = cluster::json_parse(input);
    } catch (const cluster::Json::exception&) {
        arguments = cluster::Json::object();
    }
    if (!arguments.is_object()) arguments = cluster::Json::object();
    arguments["full"] = true; // the script reads it all, prints what is needed
    const cluster::Json result = tool == "execute" || tool == "search_tools"
        ? cluster::Json{{"content", {{{"type", "text"}, {"text", tool + " is not called from a script"}}}}, {"isError", true}}
        : cluster::mcp_call(tool, arguments);
    std::cout << result.dump(-1, ' ', false, cluster::JSON_LENIENT) << std::endl;
    return 0;
}

_cold int cluster::mcp_run(const std::string& name)
{
    // a local server of [mcp] servers in place of this process (its stdin / stdout the ones of the agent that started it)
    cluster::Config config;
    config.load();
    const cluster::Json servers = cluster::mcp_servers(config.mcpServers);
    if (name.empty() || !servers.contains(name) || servers[name].value("type", std::string()) != "stdio") {
        std::cerr << "xcluster mcp-run: no local server '" << name << "' in [mcp] servers" << std::endl;
        return 1;
    }
    std::vector<std::string> words = {servers[name].value("command", std::string())};
    for (const cluster::Json& arg: servers[name].value("args", cluster::Json::array()))
        words.push_back(arg.get<std::string>());
    std::vector<char*> argv;
    for (std::string& word: words)
        argv.push_back(word.data());
    argv.push_back(nullptr);
    (void)execvp(argv[0], argv.data()); // returns on a failure only
    std::cerr << "xcluster mcp-run: " << words[0] << ": " << std::strerror(errno) << std::endl;
    return 127;
}

_cold cluster::Json cluster::mcp_servers(const std::vector<std::string>& servers)
{
    cluster::Json out = cluster::Json::object();
    for (const std::string& entry: servers) {
        const std::size_t colon = entry.find(':');
        if (colon == std::string::npos) continue;
        const std::string name = cluster::trim(entry.substr(0, colon));
        const std::string rest = cluster::trim(entry.substr(colon + 1));
        if (name.empty() || rest.empty() || name == "xcluster") continue;
        if (rest.starts_with("http://") || rest.starts_with("https://")) {
            out[name] = {{"type", "http"}, {"url", rest}};
            continue;
        }
        // a command and its arguments (words; "quoted words" kept as one)
        std::vector<std::string> words;
        std::string word;
        char quote = 0;
        for (const char c: rest) {
            if (quote) {
                if (c == quote) quote = 0;
                else word += c;
            } else if (c == '"' || c == '\'') {
                quote = c;
            } else if (c == ' ' || c == '\t') {
                if (!word.empty()) words.push_back(word);
                word.clear();
            } else {
                word += c;
            }
        }
        if (!word.empty()) words.push_back(word);
        cluster::Json server = {{"type", "stdio"}, {"command", cluster::expand_home(words[0]).string()}, {"args", cluster::Json::array()}};
        for (std::size_t i = 1; i < words.size(); ++i)
            server["args"].push_back(words[i]);
        out[name] = server;
    }
    return out;
}

_cold static cluster::Json ask_sized_(cluster::Json tools)
{
    // the tool ask told the sizes the user allows (questions of a call, options of a question): asked to fit them, not refused after
    for (cluster::Json& tool: tools) {
        if (tool.value("name", std::string()) != "ask") continue;
        try {
            const cluster::Json sizes = cluster::Control::request({{"cmd", "question_sizes"}}).value("data", cluster::Json::object());
            const int questions = sizes.value("questions", 0);
            const int options = sizes.value("options", 0);
            const int categories = sizes.value("categories", 0);
            tool["description"] = tool.value("description", std::string()) + " Sizes of this user: " + (questions > 0 ? std::to_string(questions) : std::string("any number of"))
                + " questions per call (per category with categories), " + (options > 0 ? std::to_string(options) : std::string("any number of")) + " options per question, "
                + (categories > 0 ? std::to_string(categories) : std::string("any number of")) + " categories per call at most.";
        } catch (const utils::exception::IException&) {} // xcluster not reached: the description as it is
    }
    return tools;
}

/* code mode */
_cold static cluster::Json code_state_(const bool beat = false)
{
    // what the core says of the code mode of the global session (unreached: nothing, every tool direct); beat: the poll of its watcher, the core
    // knows this server is alive (lost: the global session started again, its tools back)
    try {
        return cluster::Control::request({{"cmd", "code_mode"}, {"beat", beat}}).value("data", cluster::Json::object());
    } catch (const utils::exception::IException&) {
        return cluster::Json::object();
    } catch (const std::exception&) { // an odd answer: never the end of the server (its client would not start it again)
        return cluster::Json::object();
    }
}

_cold static std::string code_key_(const cluster::Json& state)
{
    // what changes the tool list: the mode, execute there or not, the tools kept direct
    return state.value("mode", std::string("direct")) + (state.value("execute", false) == true ? "+x|" : "|") + state.value("direct", cluster::Json::array()).dump();
}

_cold static std::string code_notice_(const cluster::Json& state)
{
    const std::string reason = state.value("reason", std::string());
    if (state.value("mode", std::string()) == "code") {
        std::string direct;
        for (const cluster::Json& tool: state.value("direct", cluster::Json::array()))
            direct += (direct.empty() ? "" : ", ") + tool.get<std::string>();
        return "[xcluster] code mode is on now (" + reason + "): your tool list of xcluster was refreshed - direct: " + direct + "; every other tool through execute "
            "(xc(\"tool\", **args) in one Python script; search_tools finds them). The ones you already called directly stay in your list.";
    }
    return "[xcluster] code mode is off now (" + reason + "): every tool of xcluster is direct again (your tool list was refreshed)"
        + (state.value("execute", false) == true ? std::string("; execute stays for batches of calls.") : std::string("."));
}

_cold static cluster::Json code_text_(const std::string& text, const bool error)
{
    return {{"content", {{{"type", "text"}, {"text", text}}}}, {"isError", error}};
}

_cold static cluster::Json execute_(const cluster::Json& arguments, const cluster::Json& state, const cluster::Json& servers, cluster::Json& record)
{
    // one script: its output (cut past ~8k tokens: head and tail), then what it did in a block of its own
    if (state.value("execute", false) != true)
        return code_text_("execute is not available: " + state.value("reason", std::string("xcluster not reached")) + ". Call the tools of xcluster directly (your tool list was refreshed)"
            + (servers.empty() ? std::string() : std::string("; the custom servers come back as direct tools at the next start of the global session")) + ".", true);
    const std::string code = arguments.contains("code") && arguments["code"].is_string() ? arguments["code"].get<std::string>() : std::string();
    if (cluster::trim(code).empty()) return code_text_("execute: code (a Python script) is missing", true);
    const int timeout = arguments.contains("timeout") && arguments["timeout"].is_number() ? std::clamp(arguments["timeout"].get<int>(), 5, 600) : 120;
    const cluster::Json run = cluster::code_execute(code, timeout, servers);
    std::string output = run.value("output", std::string());
    const std::size_t printed = output.size();
    if (output.size() > 32000)
        output = cluster::head_utf8(output, 8000) + "\n[... " + std::to_string(output.size() - 28000) + " characters cut: print less ...]\n" + output.substr(output.size() - 20000);
    const int status = run.value("code", -1);
    const double seconds = run.value("seconds", 0.0);
    std::string used;
    const cluster::Json eachServer = run.value("servers", cluster::Json::object()); // kept: items() of a temporary would dangle
    for (const auto &[server, counted]: eachServer.items())
        used += (used.empty() ? "" : ", ") + server + " " + std::to_string(counted.value("calls", 0));
    std::ostringstream footer;
    footer << "[execute: " << run.value("calls", 0) << " calls" << (used.empty() ? "" : " (" + used + ")") << " · ~" << cluster::human_tokens(run.value("tokens", std::int64_t{0}))
        << " tokens read by the script, ~" << cluster::human_tokens(static_cast<std::int64_t>(printed / 4)) << " printed · " << std::fixed << std::setprecision(1) << seconds << " s";
    if (seconds + 0.5 >= timeout) footer << " · stopped at its timeout (timeout: up to 600)";
    else if (status != 0) footer << " · exit " << status;
    footer << "]";
    record = {{"tool", "execute"}, {"calls", run.value("calls", 0)}, {"tokens", run.value("tokens", std::int64_t{0})}, {"printed", printed / 4}, {"script", code.size() / 4},
        {"servers", run.value("servers", cluster::Json::object())}, {"tools", run.value("tools", cluster::Json::object())}};
    return {{"content", {{{"type", "text"}, {"text", output.empty() ? std::string("(nothing printed)") : output}}, {{"type", "text"}, {"text", footer.str()}}}}, {"isError", status != 0}};
}

_cold int cluster::mcp_serve(void)
{
    // every tools/call in a thread of its own (the question of the tool ask waits for the user: the other calls go on meanwhile), the
    // answers written whole one at a time; a call cancelled by the client is told (notifications/cancelled)
    std::mutex out;
    std::mutex callsMutex;
    std::map<std::string, std::shared_ptr<std::atomic<bool>>> calls;   // by the JSON of their id
    const std::function<void(const cluster::Json&)> write = [&out](const cluster::Json& response) {
        std::lock_guard<std::mutex> lock(out);
        std::cout << response.dump(-1, ' ', false, cluster::JSON_LENIENT) << std::endl;
    };
    // a call that lasts (the tool ask waits for the user): a progress every minute when the client gave a token, never after its answer (a
    // client drops a call silent too long - Claude Code: 30 min - and its agent asks again, the answer given to the first one lost)
    const char* every = std::getenv("XCLUSTER_MCP_PROGRESS_SECONDS"); // the tests: sooner
    const int period = every != nullptr && std::atoi(every) > 0 ? std::atoi(every) : 60;
    const std::function<void(const cluster::Json&, std::shared_ptr<std::atomic<bool>>)> beat = [&out, period](const cluster::Json& token, std::shared_ptr<std::atomic<bool>> ended) {
        std::thread([&out, period, token, ended]() {
            for (int seconds = 1, n = 1; !ended->load(); ++seconds) {
                std::this_thread::sleep_for(std::chrono::seconds(1));
                if (seconds % period != 0) continue;
                std::lock_guard<std::mutex> lock(out);
                if (ended->load()) return;
                const cluster::Json progress = {{"jsonrpc", "2.0"}, {"method", "notifications/progress"},
                    {"params", {{"progressToken", token}, {"progress", n++}, {"message", "still running (the tool ask: waiting for the user)"}}}};
                std::cout << progress.dump(-1, ' ', false, cluster::JSON_LENIENT) << std::endl;
            }
        }).detach();
    };
    // the global session: its tool list follows the code mode, the client told at once (list_changed) and the model by the next answer
    // (a switch never needs a restart; a tool of the other mode still answers); a sub-session has its own few tools
    const char* owner = std::getenv("XCLUSTER_SESSION");
    const char* helping = std::getenv("XCLUSTER_HELPER"); // the helper chat: its read only tools, no code mode, nothing watched
    const bool helper = helping != nullptr && *helping != '\0';
    const bool global = !helper && (owner == nullptr || *owner == '\0');
    cluster::Json servers = cluster::Json::object(); // the custom servers reached by execute only
    if (const char* code = std::getenv("XCLUSTER_CODE_SERVERS"); global && code != nullptr && *code != '\0') {
        try {
            servers = cluster::json_parse(code);
        } catch (const cluster::Json::exception&) {
            servers = cluster::Json::object();
        }
    }
    std::mutex codeMutex;
    cluster::Json latest = cluster::Json::object(); // the code mode last asked
    std::string listed;                             // the one of the last tools/list (or list_changed sent)
    std::string told;                               // the one the model knows
    std::set<std::string> used;                     // the tools called directly: they stay listed when the code mode comes on
    cluster::Json off = cluster::Json::array();     // the ones off in the settings, as last told by the core
    std::mutex subMutex;
    std::string subListed;                          // the tools the core opened to this sub-session at its last tools/list
    bool subServed = false;
    bool watching = false;
    std::string line;
    while (std::getline(std::cin, line)) {
        cluster::Json message;
        try {
            message = cluster::json_parse(line);
        } catch (const cluster::Json::exception&) {
            continue;
        }
        const std::string method = message.value("method", std::string());
        const cluster::Json params = message.value("params", cluster::Json::object());
        if (!message.contains("id")) { // notifications (initialized, cancelled...)
            if (method == "notifications/cancelled" && params.contains("requestId")) {
                std::lock_guard<std::mutex> lock(callsMutex);
                if (const auto it = calls.find(params["requestId"].dump()); it != calls.end()) *it->second = true;
            }
            continue;
        }
        cluster::Json response = {{"jsonrpc", "2.0"}, {"id", message["id"]}};
        if (method == "tools/call") {
            if (global) used.insert(params.value("name", std::string()));
            const std::string key = message["id"].dump();
            const std::shared_ptr<std::atomic<bool>> cancelled = std::make_shared<std::atomic<bool>>(false);
            const std::shared_ptr<std::atomic<bool>> ended = std::make_shared<std::atomic<bool>>(false);
            {
                std::lock_guard<std::mutex> lock(callsMutex);
                calls[key] = cancelled;
            }
            if (params.contains("_meta") && params["_meta"].is_object() && params["_meta"].contains("progressToken")) beat(params["_meta"]["progressToken"], ended);
            std::thread([&write, &calls, &callsMutex, &codeMutex, &latest, &told, &servers, global, key, cancelled, ended, response, params]() mutable {
                const std::string name = params.value("name", std::string());
                const cluster::Json arguments = params.value("arguments", cluster::Json::object());
                cluster::Json record;
                try {
                    cluster::Json state;
                    if (global && (name == "execute" || name == "search_tools")) {
                        state = code_state_(); // fresh: a script never runs on a mode switched off a moment ago
                        std::lock_guard<std::mutex> lock(codeMutex);
                        if (!state.empty()) latest = state;
                    }
                    if (global && name == "execute") response["result"] = execute_(arguments.is_object() ? arguments : cluster::Json::object(), state, servers, record);
                    else if (global && name == "search_tools") response["result"] = code_text_(cluster::code_search(arguments.is_object() ? arguments : cluster::Json::object(), state, cluster::mcp_tools(), servers), false);
                    else response["result"] = cluster::mcp_call(name, arguments, cancelled.get());
                } catch (const std::exception& e) {
                    response["result"] = {{"content", {{{"type", "text"}, {"text", std::string("failed: ") + e.what()}}}}, {"isError", true}};
                }
                if (global) {
                    // the profile of its calls (what each answer weighs); a switch of the code mode the model has not seen yet: told here
                    if (record.empty()) {
                        std::size_t size = 0;
                        for (const cluster::Json& block: response["result"].value("content", cluster::Json::array()))
                            size += block.value("text", std::string()).size();
                        record = {{"tool", name}, {"tokens", size / 4}};
                    }
                    std::string notice;
                    {
                        std::lock_guard<std::mutex> lock(codeMutex);
                        if (!latest.empty() && code_key_(latest) != told) {
                            notice = code_notice_(latest);
                            told = code_key_(latest);
                        }
                    }
                    if (!notice.empty() && response["result"].contains("content")) response["result"]["content"].push_back({{"type", "text"}, {"text", notice}});
                }
                *ended = true; // its progress stops before its answer
                write(response);
                if (global && name != "search_tools") {
                    record["cmd"] = "code_mode_record";
                    try {
                        (void)cluster::Control::request(record);
                    } catch (const utils::exception::IException&) {
                        // xcluster not reached: not profiled
                    }
                }
                std::lock_guard<std::mutex> lock(callsMutex);
                calls.erase(key);
            }).detach();
            continue;
        }

        if (method == "initialize") {
            response["result"] = {
                {"protocolVersion", params.value("protocolVersion", std::string("2025-06-18"))},
                {"capabilities", {{"tools", {{"listChanged", true}}}}},
                {"serverInfo", {{"name", "xcluster"}, {"version", CLUSTER_VERSION}}},
                {"instructions", "Tools of xcluster: manage the other Claude Code / agent sessions of the user (list, spawn, send, permissions, modes, tasks), its interface (session shown, layout, style, panels), its settings and the Remote Control of the global session. "
                    "Never wait in a foreground shell (no sleep over 30 s, no until / while loop with sleep): run_in_background, a Monitor, or a job's callback."},
            };
            if (!global && !helper && !std::exchange(watching, true)) {
                // a sub-session: its tools follow its place in the trees and the session policy (session_promote, the settings): asked every 5 s, the
                // client told to list them again (list_changed) - no new agent
                std::thread([&write, &subMutex, &subListed, &subServed, owner]() {
                    while (true) {
                        std::this_thread::sleep_for(std::chrono::seconds(5));
                        const cluster::Json allowed = sub_allowed_(owner);
                        if (allowed.empty()) continue; // not told: the list kept
                        const std::string now = allowed.value("tools", cluster::Json::array()).dump();
                        bool changed = false;
                        {
                            std::lock_guard<std::mutex> lock(subMutex);
                            changed = subServed && now != subListed; // a list served without the core ("") included
                            if (changed) subListed = now;
                        }
                        if (changed) write({{"jsonrpc", "2.0"}, {"method", "notifications/tools/list_changed"}});
                    }
                }).detach();
            }
            if (global && !std::exchange(watching, true)) {
                // the code mode asked every 3 s: a switch (the settings, auto) refreshes the tool list of the client (list_changed)
                std::thread([&write, &codeMutex, &latest, &listed]() {
                    while (true) {
                        std::this_thread::sleep_for(std::chrono::seconds(3));
                        const cluster::Json state = code_state_(true);
                        if (state.empty()) continue;
                        bool changed = false;
                        {
                            std::lock_guard<std::mutex> lock(codeMutex);
                            latest = state;
                            changed = !listed.empty() && code_key_(state) != listed;
                            if (changed) listed = code_key_(state);
                        }
                        if (changed) write({{"jsonrpc", "2.0"}, {"method", "notifications/tools/list_changed"}});
                    }
                }).detach();
            }
        } else if (method == "tools/list" && helper) {
            cluster::Json tools = cluster::mcp_tools();
            tools.erase(std::remove_if(tools.begin(), tools.end(), [](const cluster::Json& tool) {return !cluster::helper_tool(tool.value("name", std::string()));}), tools.end());
            response["result"] = {{"tools", tools}};
        } else if (method == "tools/list" && std::getenv("XCLUSTER_SESSION") != nullptr && *std::getenv("XCLUSTER_SESSION") != '\0') {
            std::string names;
            response["result"] = {{"tools", ask_sized_(cluster::mcp_sub_tools(std::getenv("XCLUSTER_SESSION"), &names))}};
            std::lock_guard<std::mutex> lock(subMutex);
            subListed = names;
            subServed = true;
        } else if (method == "tools/list") {
            // the ones off in the settings (MCP page) left out; code mode: execute and search_tools, and on, only the tools kept direct
            cluster::Json tools = cluster::mcp_tools();
            tools.erase(std::remove_if(tools.begin(), tools.end(), [](const cluster::Json& tool) {return sub_only_(tool.value("name", std::string()));}), tools.end()); // a sub-session's
            core_back_();
            cluster::Json state = code_state_();
            if (state.empty()) { // not reached: the last state known, not another list
                std::lock_guard<std::mutex> lock(codeMutex);
                state = latest;
            }
            if (state.value("execute", false) == true)
                for (const cluster::Json& tool: cluster::code_tools(servers))
                    tools.push_back(tool);
            if (state.value("mode", std::string()) == "code") {
                const cluster::Json direct = state.value("direct", cluster::Json::array());
                tools.erase(std::remove_if(tools.begin(), tools.end(), [&direct, &used](const cluster::Json& tool) {
                    const std::string name = tool.value("name", std::string());
                    return name != "execute" && name != "search_tools" && !used.contains(name) && std::find(direct.begin(), direct.end(), name) == direct.end();
                }), tools.end());
            }
            {
                std::lock_guard<std::mutex> lock(codeMutex);
                latest = state;
                listed = told = code_key_(state);
            }
            try {
                off = cluster::Control::request({{"cmd", "mcp_off"}}).value("data", cluster::Json::array());
            } catch (const utils::exception::IException&) {
                // xcluster not reached: the ones last told left out (each call says it)
            }
            tools.erase(std::remove_if(tools.begin(), tools.end(), [&off](const cluster::Json& tool) {
                return std::find(off.begin(), off.end(), tool.value("name", std::string())) != off.end();
            }), tools.end());
            response["result"] = {{"tools", ask_sized_(tools)}};
        } else if (method == "ping") {
            response["result"] = cluster::Json::object();
        } else {
            response["error"] = {{"code", -32601}, {"message", "method not found: " + method}};
        }
        write(response);
    }
    // the client gone: the questions still open closed, then out at once (the threads of the calls hold this frame)
    {
        std::lock_guard<std::mutex> lock(callsMutex);
        for (auto &[key, cancelled]: calls)
            *cancelled = true;
    }
    for (int i = 0; i < 30; ++i) {
        {
            std::lock_guard<std::mutex> lock(callsMutex);
            if (calls.empty()) break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    std::cout.flush();
    std::_Exit(0);
}
