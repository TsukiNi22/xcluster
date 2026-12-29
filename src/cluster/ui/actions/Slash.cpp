/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Slash.cpp

File Description:
##  Actions of the front-ends: the slash commands, the help, the shortcuts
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
#include "cluster/base/Field.hpp"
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

/* prompt: completion and local /commands */
_cold const std::vector<std::pair<std::string, std::string>>& cluster::slash_commands(void)
{
    static const std::vector<std::pair<std::string, std::string>> list = {
        {"cd", "<folder>: move the session to another project"},
        {"pwd", "where the session runs (its folder, the computer, its pid) - shown here only, nothing sent to the agent"},
        {"new", "[folder] [backend]: new session (no folder: a scratch session)"},
        {"mode", "[mode]: permission mode of the session; none: pick it"},
        {"mode-local", "<mode>: permission mode of the session in its folder (= /mode)"},
        {"mode-extern", "[mode]: mode of its requests on files outside its folder (none: the setting extern_mode)"},
        {"report", "[session|all|end|none|default] | jobs self|parent|both|default: what the session reports up to who started it (none: what applies)"},
        {"rename", "<name>: rename the session"},
        {"describe", "[text]: its short description (none: written again)"},
        {"category", "[word]: its category (one word: bugfix, docs...; none: removed)"},
        {"tags", "[a b c]: its tags (words; none: removed; +a / -a: add / remove one)"},
        {"continue", "the session goes on where it stopped (interrupted, an error); a retry of the API waited: now (= F4)"},
        {"retry", "a failed turn (or an API error waiting) retried now (= /continue, F4)"},
        {"close", "close the session (to the trash)"},
        {"interrupt", "stop the running turn"},
        {"kill-session", "[session]: session stays open, its agent is stopped by force (hung, deaf to the interrupt)"},
        {"export", "[file]: conversation as Markdown"},
        {"restore", "<session>: reopen a closed session"},
        {"clear", "a new conversation for the session (the context again from 0; the transcript emptied, archived for the search)"},
        {"model", "[model]: the session on this model (opus, sonnet, an id, an Ollama model...), same conversation; none: pick it"},
        {"effort", "[level]: thinking / reasoning effort (default, low, medium, high, xhigh, max: per agent), same conversation; none: pick it"},
        {"cost", "cost and tokens of the session"},
        {"context", "[all|<session>|<size>]: the context of the session in a popup - its gauge, what fills it, its tokens and cost; all: every session of this instance; a size (200k, default): its own context at most"},
        {"autocompact", "[<size>]: as /context <size> while xcluster sets the size (alone: the list of sizes); at auto: the command of Claude Code"},
        {"usage", "the usage of the account (5 h / 7 d windows) and of this session: a popup, nothing asked to the agent"},
        {"skills", "the skills and plugins loaded for the sessions (yours, the project's, the plugins): a popup"},
        {"info", "everything about the session in focus: agent, model, thinking, api / login, cost, limits (a popup)"},
        {"stats", "the statistics: usage, activity (the Stats session, F10)"},
        {"tokens", "[all|sections] | export <md|pdf|html|json|rtk> [file]: where the tokens go (kind, origin, context part, tool, hot spots): a popup or a file"},
        {"jobs", "everything running in the background (!commands, heavy jobs, tasks, working sessions) in a popup; /kill <id> stops one"},
        {"agents", "the background work of this session by kind: agents, shells, monitors and wake-ups, heavy jobs; open one, stop one (a popup, F7)"},
        {"shells", "the !commands running in the background (and the last ended ones), then the agents and shells of this session: a popup; /kill <id|all> stops them"},
        {"kill", "<id|all>: stop one background command (and everything it started)"},
        {"status", "the same as /info"},
        {"mcp", "the MCP servers given to the sessions: a popup"},
        {"plugins", "the plugins browser: sources (repositories, folders, .zip), install / remove, on / off, their files"},
        {"update", "the newer xcluster installed: updated now (the turns end first, the sessions kept), an ignored one too; 'check': asked again in its popup; "
            "'session' / 'sessions': the settings waiting, applied now to this one / to all concerned"},
        {"schedule", "a prompt sent at a time or repeated (every N, every day / weekday / week at, a cron) to the global session, this one, another or a new one"},
        {"vision", "every project at a glance: a card per project, those needing you first, and a timeline (local, 0 token)"},
        {"helper", "[question] the helper chat (also ? at the start of a prompt): a read only model beside the sessions, its conversation kept until /clear"},
        {"improve", "[en] [text] | revert: the prompt rewritten by the helper model (also Alt+I), never sent"},
        {"autonome", "[now] [every=23:00-08:00 [nights=5]] [permissions=global|deny|allow|auto] [questions=later|recommended|global|mixed] [models=deny|allow|global] [global_questions=wait|answer] "
            "[retries=N] [for=8h|90m] [until=07:30] | state: the autonomous mode for the user away (local, 0 token); quit from its dashboard"},
        {"awake", "[on|off]: run while asleep - the computer never sleeps (idle, sleep menu, lid) while a session works, until turned off; local, 0 token"},
        {"keepwarm", "[on|off]: this session kept warm - woken up a little before its prompt cache expires (its context never unloaded); ♨ on it"},
        {"rewind", "go back in the conversation: the chooser of its prompts (= Esc on an empty prompt)"},
        {"exit", "close the session (= /close)"},
        {"delete", "delete the session for good: asked first (/delete! at once); /close keeps it in the trash"},
        {"now", "the next queued prompt sent now (the running turn interrupted, = F8)"},
        {"tasks", "the Tasks session: the todo lists, the task queue, the schedules"},
        {"settings", "the settings page"},
        {"group", "the session list grouped by category on / off"},
        {"vim", "vim mode of the prompt on / off"},
        {"help", "the local commands"},
    };
    return list;
}

_cold std::optional<cluster::Snapshot> cluster::light_session(const cluster::Manager& manager, const std::string& id)
{
    for (cluster::Snapshot& s: manager.listLight(true))
        if (s.spec.id == id) return std::move(s);
    return std::nullopt;
}

_cold std::vector<cluster::SlashEntry> cluster::slash_entries(cluster::Manager& manager, const std::string& session)
{
    std::vector<cluster::SlashEntry> entries;
    for (const auto &[name, description]: cluster::slash_commands())
        entries.push_back({name, "local", description, true, "c", false, ""});
    const std::optional<cluster::Snapshot> snap = cluster::light_session(manager, session);
    if (!snap) return entries;
    const std::map<std::string, std::string> imported = cluster::plugin_skill_sources();
    const std::set<std::string> skills(snap->skillsAvailable.begin(), snap->skillsAvailable.end());
    const std::function<std::string(const std::string&)> help = [&snap](const std::string& name) {
        return snap->commandHelp.contains(name) ? snap->commandHelp.at(name) : std::string();
    };
    for (const std::string& skill: snap->skillsAvailable) {
        const std::size_t colon = skill.find(':');
        const std::string text = help(skill).empty() ? "skill" : help(skill);
        if (colon != std::string::npos) entries.push_back({skill, skill.substr(0, colon), text, false, "p", false, ""});         // a plugin: "<plugin>:<skill>" (Claude Code)
        else if (imported.contains(skill)) entries.push_back({imported.at(skill) + ":" + skill, imported.at(skill), text, false, "l", false, ""}); // an imported link
        else entries.push_back({skill, "local", text, false, "s", false, ""});
    }
    for (const std::string& command: snap->slashCommands) {
        if (skills.contains(command)) continue;
        const std::size_t colon = command.find(':');
        const std::string text = help(command).empty() ? "command of the agent" : help(command);
        if (colon != std::string::npos) entries.push_back({command, command.substr(0, colon), text, false, "p", false, ""});
        else if (imported.contains(command)) entries.push_back({imported.at(command) + ":" + command, imported.at(command), text, false, "l", false, ""});
        else entries.push_back({command, "built-in", text, false, "a", false, ""});
    }
    // the same name more than once (a command of xcluster and the agent's own, a skill of the same name...): each one its id
    std::map<std::string, int> names;
    std::map<std::string, int> kinds;
    for (cluster::SlashEntry& entry: entries) {
        ++names[entry.name];
        const int n = ++kinds[entry.name + "\n" + entry.id];
        if (n > 1) entry.id += std::to_string(n);
    }
    for (cluster::SlashEntry& entry: entries) {
        entry.shared = names[entry.name] > 1;
        entry.cost = cluster::slash_cost(entry);
        entry.startOnly = cluster::slash_start_only(entry);
    }
    return entries;
}

// the commands of the agent its CLI answers itself, without the model
_cold static bool answered_by_cli_(const std::string& name)
{
    static const std::set<std::string> agent = {"add-dir", "autocompact", "clear", "config", "context", "cost", "doctor", "exit", "export", "heapdump", "help",
        "hooks", "login", "logout", "mcp", "memory", "model", "output-style", "permissions", "privacy-settings", "release-notes", "status", "todos",
        "upgrade", "usage", "vim"};
    return agent.contains(name);
}

_cold bool cluster::slash_start_only(const cluster::SlashEntry& entry)
{
    // read only as the first word of a prompt: the commands of xcluster, and those of the agent's CLI (a skill, a plugin: the model may
    // act on it wherever it is written)
    if (entry.command) return true;
    return entry.source == "built-in" && (entry.name == "compact" || answered_by_cli_(entry.name));
}

_cold std::string cluster::slash_cost(const cluster::SlashEntry& entry)
{
    // from what it does, never its name alone: a command of xcluster runs here (but these make the session work now or later, or ask a small
    // model); a command of the agent answered by its CLI without the model; anything else (a skill, a plugin, a command of the agent not
    // listed, a new one) is a turn of the model
    static const std::set<std::string> turns = {"continue", "retry", "now", "keepwarm", "schedule", "describe"};
    if (entry.command) return turns.contains(entry.name) ? "tokens" : "local";
    if (entry.source == "built-in" && answered_by_cli_(entry.name)) return "agent";
    return "tokens";
}

_cold std::string cluster::slash_cost_label(const std::string& cost)
{
    if (cost == "local") return "local · 0 tok";
    if (cost == "agent") return "agent · 0 tok";
    return cost.empty() ? std::string() : "tokens";
}

_cold const std::string& cluster::slash_cost_legend(void)
{
    static const std::string legend = "local · 0 tok: xcluster alone, the session not woken · agent · 0 tok: the agent answers without its model · tokens: a turn of the model";
    return legend;
}

namespace cluster::actions_detail { // namespace start

// a schedule made by its steps: its rule from the kind picked (in, at, every, daily, weekdays, weekly, cron) and the value typed
_cold cluster::Json sched_rule_(const std::string& kind, const std::string& value)
{
    const std::function<void(const std::string&)> bad = [](const std::string& why) {
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, why);
    };
    const std::function<std::string(const std::string&)> clock = [&bad](const std::string& text) { // "09:00" -> "0 9" (min hour of a cron)
        std::smatch m;
        if (!std::regex_match(text, m, std::regex(R"((\d{1,2}):(\d{2}))")) || std::stoi(m[1]) > 23 || std::stoi(m[2]) > 59) bad("a time HH:MM, not '" + text + "'");
        return std::to_string(std::stoi(m[2])) + " " + std::to_string(std::stoi(m[1]));
    };
    const std::string v = cluster::trim(value);
    if (kind == "in") return {{"when", v.starts_with("+") ? v : "+" + v}};
    if (kind == "at") return {{"when", v}};
    if (kind == "every") {
        std::smatch m;
        if (!std::regex_match(v, m, std::regex(R"(\+?(\d+)\s*([mhd]))")) || std::stoll(m[1]) <= 0) bad("how often: 30m, 2h, 1d - not '" + v + "'");
        static const std::map<std::string, std::int64_t> minutes = {{"m", 1}, {"h", 60}, {"d", 1440}};
        return {{"every", std::stoll(m[1]) * minutes.at(m[2])}};
    }
    if (kind == "daily") return {{"cron", clock(v) + " * * *"}};
    if (kind == "weekdays") return {{"cron", clock(v) + " * * 1-5"}};
    if (kind == "weekly") {
        static const std::map<std::string, int> days = {{"sun", 0}, {"mon", 1}, {"tue", 2}, {"wed", 3}, {"thu", 4}, {"fri", 5}, {"sat", 6}};
        const std::size_t space = v.find(' ');
        const std::string day = cluster::lower(v.substr(0, std::min<std::size_t>(space, 3)));
        if (space == std::string::npos || !days.contains(day)) bad("a day and a time: mon 09:00 - not '" + v + "'");
        return {{"cron", clock(cluster::trim(v.substr(space + 1))) + " * * " + std::to_string(days.at(day))}};
    }
    if (kind == "cron") return {{"cron", v}};
    bad("unknown kind of time " + kind);
    return {};
}

// its options: a prompt to a session (g: the global one), or a new session started then (new=<folder>) with the prompt
_cold cluster::Json sched_options_(const std::string& target, const cluster::Json& rule, const std::string& prompt)
{
    cluster::Json options = rule;
    options["text"] = prompt;
    if (target.starts_with("new=")) {
        options["action"] = "spawn";
        options["cwd"] = target.substr(4);
    } else {
        options["action"] = "prompt";
        options["session"] = target;
    }
    return options;
}

} // namespace end

// the names an entry is typed as: its own, and the plain "/<skill>" of a plugin or an imported one
_cold static void insert_names_(std::set<std::string>& names, const cluster::SlashEntry& entry)
{
    names.insert(entry.name);
    if (!entry.command && entry.source != "built-in" && entry.source != "local" && entry.name.size() > entry.source.size() + 1)
        names.insert(entry.name.substr(entry.source.size() + 1));
}

_cold std::set<std::string> cluster::slash_known(cluster::Manager& manager, const std::string& session)
{
    std::set<std::string> known;
    for (const cluster::SlashEntry& entry: cluster::slash_entries(manager, session))
        insert_names_(known, entry);
    for (const auto &[label, count]: cluster::label_counts(manager)) // the labels: "#" + each (never a /word: no # in those)
        known.insert("#" + label);
    for (const auto &[category, count]: cluster::category_counts(manager))
        known.insert("$" + category);
    return known;
}

/* prompt: its modes */

// the arguments a description opens with: "<folder>: ..." -> "<folder>", "[en] [text] | revert: ..." -> all of it ("": none)
_cold static std::string slash_hint_(const std::string& description)
{
    std::size_t end = 0;
    for (std::size_t at = 0; at < description.size();) {
        if (description[at] == ' ') {
            ++at;
            continue;
        }
        if (description[at] == '|' && end > 0) { // another form: "| revert"
            at = description.find_first_not_of(' ', at + 1);
            if (at == std::string::npos) break;
            if (description[at] != '<' && description[at] != '[') {
                at = std::min(description.find_first_of(" :", at), description.size());
                end = at;
                continue;
            }
        }
        if (description[at] != '<' && description[at] != '[') break;
        int depth = 0;
        do {
            const char c = description[at++];
            depth += c == '<' || c == '[' ? 1 : c == '>' || c == ']' ? -1 : 0;
        } while (depth > 0 && at < description.size());
        if (depth > 0) break;
        end = at;
    }
    return cluster::one_line(description.substr(0, end), 60);
}

_cold cluster::PromptCommands cluster::prompt_commands(cluster::Manager& manager, const std::string& session)
{
    cluster::PromptCommands commands;
    for (const cluster::SlashEntry& entry: cluster::slash_entries(manager, session)) {
        if (entry.startOnly) commands.start.push_back({entry.name, entry.id, entry.cost, slash_hint_(entry.description)});
        else insert_names_(commands.others, entry);
    }
    return commands;
}

_cold cluster::PromptMode cluster::prompt_mode(const std::string& text, const cluster::PromptCommands& commands)
{
    struct Row {
        char first;
        cluster::PromptModeKind kind;
        const char* sign;
        cluster::PromptInk ink;
        const char* label;
    };
    static const std::vector<Row> PROMPT_MODES = {
        {'!', cluster::PromptModeKind::Shell, "$", cluster::PromptInk::Warn, "shell"},
        {':', cluster::PromptModeKind::Ex, ":", cluster::PromptInk::Accent, "command"},
        {'/', cluster::PromptModeKind::Command, "/", cluster::PromptInk::Accent, "command"},
    };
    const auto row = std::find_if(PROMPT_MODES.begin(), PROMPT_MODES.end(), [&text](const Row& r) {return !text.empty() && text[0] == r.first;});
    if (row == PROMPT_MODES.end() || text.starts_with("::")) return {}; // ::name: a session
    cluster::PromptMode mode = {row->kind, row->sign, row->ink, row->label, 0, ""};
    if (mode.kind != cluster::PromptModeKind::Command) return mode;
    // its first word, as run_slash will read it: the one picked among several of the same name by its hidden id
    const std::size_t end = std::min(text.find_first_of(" \t\n"), text.size());
    std::string pick;
    const std::string word = cluster::slash_untag(text.substr(0, end), &pick).substr(1);
    const auto exact = std::find_if(commands.start.begin(), commands.start.end(),
        [&](const cluster::PromptCommand& c) {return c.name == word && (pick.empty() || c.id == pick);});
    mode.name = end;
    if (exact == commands.start.end()) {
        // still being written: shown while a command may come of it (a path, an unknown word, a skill: a plain prompt)
        if (end != text.size() || !pick.empty() || commands.others.contains(word)
            || std::none_of(commands.start.begin(), commands.start.end(), [&word](const cluster::PromptCommand& c) {return c.name.starts_with(word);}))
            return {};
        return mode;
    }
    mode.ink = exact->cost == "local" ? cluster::PromptInk::Ok : exact->cost == "agent" ? cluster::PromptInk::Accent : cluster::PromptInk::Warn;
    mode.label = (exact->cost == "local" ? "command · " : "") + cluster::slash_cost_label(exact->cost);
    if (text.find_first_not_of(' ', end) == std::string::npos) mode.hint = exact->hint;
    return mode;
}

_cold static std::optional<cluster::ActionResult> run_slash_(cluster::Manager& manager, const std::string& session, const std::string& line)
{
    // A local /command runs here; any other /command (skill, command of the agent) is sent as the prompt; !<command> and
    // :<command>: the modes of the prompt
    const bool mode = line.starts_with("!") || (line.starts_with(":") && !line.starts_with("::"));
    if (!line.starts_with("/") && !mode) return std::nullopt;
    if (manager.replica()) { // a replica: run by its core
        const cluster::Json r = manager.call({{"cmd", "slash"}, {"session", session}, {"text", line}, {"ui", true}});
        if (!r.value("local", false)) return std::nullopt;
        return cluster::ActionResult{r.value("message", std::string()), r.value("error", false), r.value("focus", std::string()), r.value("ui", std::string()),
            r.value("fill", std::string())};
    }
    if (mode) return cluster::run_prompt_mode(manager, session, line);
    const std::size_t space = line.find(' ');
    const std::string name = line.substr(1, space == std::string::npos ? std::string::npos : space - 1);
    if (name == "compact" && cluster::failure_popups()) { // typed in an interface: a costly one asks first (Cancel / Compact now), a cheap one goes
        const std::string cost = manager.compactAsk(session, line);
        if (cost.empty()) return std::nullopt;
        return cluster::ActionResult{cost + ": compact now?", false, "", "pick:compact:" + manager.resolve(session), ""};
    }
    const std::string arg = space == std::string::npos ? "" : cluster::unescape_path(cluster::trim(line.substr(space + 1)));
    const std::vector<std::pair<std::string, std::string>>& local = cluster::slash_commands();
    const std::string bare = name.ends_with("!") ? name.substr(0, name.size() - 1) : name; // /delete!: forced
    if (std::none_of(local.begin(), local.end(), [&](const std::pair<std::string, std::string>& c) {return c.first == bare;})) return std::nullopt;
    if (name == "autocompact") { // Claude Code refuses it while xcluster sets the size: then it is /context; at "auto" it stays the agent's own
        const std::optional<cluster::Snapshot> snap = manager.snapshot(session);
        if (!snap || cluster::model_info(manager, session).driver != "claude" || cluster::context_cap(manager.config(), snap->spec).size == "auto") return std::nullopt;
    }

    cluster::ActionResult result;
    try {
        if (name == "cd") {
            manager.cd(session, arg);
            result.message = "moved to " + cluster::short_path(arg);
        } else if (name == "pwd") {
            // where it runs: shown in the status line, never a prompt (the context untouched)
            const std::optional<cluster::Snapshot> snap = manager.snapshot(session);
            if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no such session");
            result.message = cluster::expand_home(snap->spec.cwd).string() + " · " + cluster::host_name() + (snap->pid > 0 ? " · pid " + std::to_string(snap->pid) : "");
        } else if (name == "now") {
            manager.sendNext(session);
            result.message = "the next queued prompt sent now";
        } else if (name == "tasks") {
            result.focus = TASKS_ID;
        } else if (name == "delete" || name == "delete!") {
            if (session == GLOBAL_ID) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the global session can't be deleted");
            if (name == "delete") {
                result.ui = "pick:delete:" + manager.resolve(session); // yes / no
            } else {
                const std::string id = manager.resolve(session);
                manager.close(id);
                manager.purge(id);
                result.message = "deleted for good";
                result.focus = GLOBAL_ID;
            }
        } else if (name == "new") {
            const cluster::SpawnRequest request = cluster::new_session_request(manager, arg);
            result.focus = manager.spawn(request);
            result.message = "session " + result.focus + " started" + (request.scratch ? " (a scratch folder of its own)" : "");
        } else if (name == "mode" && cluster::trim(arg).empty()) {
            result.ui = "pick:mode:"; // its choices to pick from (like Claude Code)
        } else if (name == "mode" || name == "mode-local") {
            manager.setMode(session, arg);
        } else if (name == "mode-extern") {
            manager.setModeExtern(session, cluster::trim(arg));
        } else if (name == "report") {
            const std::vector<std::string> words = cluster::split(cluster::lower(cluster::trim(arg)), ' ');
            const bool jobs = !words.empty() && words.front() == "jobs";
            result.message = manager.setReport(session, "user", jobs || words.empty() ? std::string() : words.front(), std::string(),
                jobs && words.size() > 1 ? words[1] : std::string());
        } else if (name == "continue" || name == "retry") {
            result.message = manager.resume(session);
        } else if (name == "rename") {
            manager.rename(session, arg);
        } else if (name == "describe") {
            manager.describe(session, arg);
            result.message = cluster::trim(arg).empty() ? "its description written again" : "described";
        } else if (name == "category") {
            manager.label(session, cluster::trim(arg), std::nullopt);
            result.message = cluster::trim(arg).empty() ? "category removed" : "category set";
        } else if (name == "tags") {
            // +a / -a: one added / removed; else the words replace them
            std::vector<std::string> add, remove;
            for (const std::string& word: cluster::split(arg, ' ')) {
                if (word.starts_with("+")) add.push_back(word.substr(1));
                else if (word.starts_with("-") && word.size() > 1) remove.push_back(word.substr(1));
            }
            const bool change = !add.empty() || !remove.empty();
            manager.label(session, std::nullopt, change ? std::nullopt : std::optional<std::vector<std::string>>(cluster::split_tags(arg)), add, remove);
            result.message = "tags: " + (cluster::split_tags(arg).empty() && !change ? std::string("removed") : "set");
        } else if (name == "clear") {
            manager.clear(session);
            result.message = "new conversation";
        } else if (name == "model") {
            if (arg.empty()) {
                // its choices to pick from (like Claude Code); none known: told
                const cluster::ModelInfo info = cluster::model_info(manager, session);
                if (!info.models.empty()) result.ui = "pick:model:";
                else result.message = "model: " + (info.model.empty() ? std::string("default of the provider") : info.model) + " (/model <name> to change)";
            } else if (const std::pair<std::int64_t, int> reload = cluster::model_reload(manager, arg, "here", session); reload.first > 0) { // its context loaded: asked first (Cancel the default)
                manager.setUi("apply", "model:" + arg);
                manager.setUi("model_warn", "here");
                result.message = cluster::actions_detail::model_warn_text_(arg, reload);
                result.ui = "pick:model_warn:" + manager.resolve(session);
            } else {
                manager.setModel(session, arg);
                result.message = "model " + arg + " (same conversation)";
            }
        } else if (name == "effort") {
            if (arg.empty()) {
                const cluster::ModelInfo info = cluster::model_info(manager, session);
                std::string levels = "default";
                for (const std::string& level: info.efforts)
                    levels += ", " + level;
                if (info.efforts.empty()) result.message = "no effort level for the " + info.driver + " driver";
                else result.ui = "pick:effort:"; // its choices to pick from
            } else {
                manager.setEffort(session, arg);
                result.message = "effort " + arg + " (same conversation)";
            }
        } else if (name == "autocompact" && cluster::trim(arg).empty()) {
            result.ui = "pick:context_size:"; // its sizes to pick from, or one typed
        } else if (name == "context" || name == "autocompact") {
            // a size (a refused one told with the bounds): its own context at most; else the popup (all, a session)
            const std::string text = cluster::lower(cluster::trim(arg));
            static const std::regex size(R"(default|auto|[0-9]+([.,][0-9]+)?\s*[km]?)");
            if (name == "autocompact" || std::regex_match(text, size)) result.message = manager.setContext(session, text);
            else {
                result.message = cluster::actions_detail::context_text_(manager, session, arg);
                result.ui = "message";
            }
        } else if (name == "cost") {
            const std::optional<cluster::Snapshot> snap = manager.snapshot(session);
            if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session");
            const cluster::Metrics& m = snap->metrics;
            result.message = "cost " + (m.costKnown ? cluster::actions_detail::cost_now_(manager.config(), *snap) + " (last turn " + cluster::human_cost(m.lastCost) + ")" : std::string("local / unknown"))
                + " · tokens " + manager.tokensLabel(*snap, false) + " in " + std::to_string(cluster::live_turns(m)) + " turn(s)";
        } else if (name == "stats") {
            result.message = "statistics: session " + cluster::stats_open(manager, true);
        } else if (name == "tokens") {
            result.message = cluster::actions_detail::tokens_text_(manager, arg);
            result.ui = "message";
        } else if (name == "jobs") {
            result.message = cluster::actions_detail::jobs_text_(manager);
            result.ui = "message";
        } else if (name == "shells") {
            const cluster::Json jobs = manager.shells();
            result.message = "# Shells";
            if (jobs.empty()) result.message += "\n\nno !command yet: the ones that last more than a few seconds run here in the background (!tail -f log, !npm run dev...)";
            else result.message += "\n\n| id | state | time | command | last line |\n|---|---|---|---|---|";
            for (const cluster::Json& j: jobs)
                result.message += "\n" + cluster::actions_detail::row_({j.value("id", std::string()), j.value("running", false) ? "running" : j.value("killed", false) ? "stopped" : "exit " + std::to_string(j.value("code", -1)),
                    std::to_string(j.value("seconds", std::int64_t{0})) + " s", cluster::one_line(j.value("command", std::string()), 70), cluster::one_line(j.value("tail", std::string()), 80)});
            result.message += jobs.empty() ? "" : "\n\n> /kill <id|all> stops one";
            // what the session made itself, in the background or in its turn
            std::string own;
            if (const std::optional<cluster::Snapshot> snap = manager.snapshot(session); snap)
                for (const cluster::SubAgent& a: snap->agents)
                    own += "\n" + cluster::actions_detail::agent_line_(a);
            if (!own.empty()) result.message += "\n\n## Agents and shells of this session\n\n| id | kind | state | time | what |\n|---|---|---|---|---|" + own
                + "\n\n> F7 / Alt+B opens them; /kill <id> stops a running one";
            result.ui = "message";
        } else if (name == "kill") {
            result.message = cluster::actions_detail::jobs_kill_(manager, arg);
        } else if (name == "info" || name == "status") {
            result.message = cluster::actions_detail::session_info_(manager, session);
            result.ui = "message";
        } else if (name == "usage") {
            // shown here (a popup), never asked to the agent: nothing in its conversation, nothing spent
            const std::optional<cluster::Snapshot> snap = manager.snapshot(session);
            if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session");
            const cluster::Metrics& m = snap->metrics;
            const std::string vendor = snap->spec.backend.substr(0, snap->spec.backend.find('/'));
            {
                const cluster::UsageReport u = manager.usage(vendor == "claude" ? "anthropic" : vendor);
                const std::string count = u.source.starts_with("the transcripts") ? " answer(s)" : " turn(s)";
                const std::function<std::string(const cluster::UsageSum&)> sum = [&count](const cluster::UsageSum& s) {
                    return cluster::human_tokens(s.tokens) + " tokens, " + std::to_string(s.turns) + count + (s.costKnown || s.cost > 0 ? ", " + cluster::human_cost(s.cost) : "");
                };
                // a title, each window of the account with its gauge, then a table of the scopes (each interface boxes it)
                const std::function<std::string(const double)> gauge = [](const double used) {return cluster::actions_detail::limit_gauge_(used, 20);};
                result.message = "# Usage (" + u.vendor + ")" + (u.windows.empty() && u.limit5h < 0 && u.limit7d < 0 ? "" : "\n");
                for (const cluster::UsageWindow& w: u.windows)
                    result.message += "\n" + w.name + ": " + (w.used < 0 ? std::string("?") : gauge(w.used))
                        + (cluster::left_time(w.reset).empty() ? "" : " · reset in " + cluster::left_time(w.reset)) + (w.locked.empty() ? "" : " · " + w.locked);
                if (u.windows.empty() && u.limit5h >= 0) result.message += "\n5h: " + gauge(u.limit5h) + (cluster::left_time(u.reset5h).empty() ? "" : " · reset in " + cluster::left_time(u.reset5h));
                if (u.windows.empty() && u.limit7d >= 0) result.message += "\n7d: " + gauge(u.limit7d) + (cluster::left_time(u.reset7d).empty() ? "" : " · reset in " + cluster::left_time(u.reset7d));
                if (u.windows.empty() && u.limit5h < 0 && u.limit7d < 0 && u.vendor != "anthropic")
                    result.message += "\nsubscription and limits: not available from " + (u.vendor.empty() ? std::string("this provider") : u.vendor);
                // the pace of the last minutes and when a limit runs out at it (A.d)
                if (const std::string burn = cluster::burn_text(manager.burn(), false); !burn.empty())
                    result.message += "\nburn (account readings): " + burn;
                // by scope: its tokens, the ones the limits count, its cost, its share of each window of the account
                const cluster::Json scopes = manager.usageScopes(u.vendor, session);
                const cluster::Json rows = cluster::json_field(scopes, "rows", cluster::Json::array());
                if (rows.empty()) {
                    result.message += "\n\ntoday: " + sum(u.today) + "\nlast 7 days: " + sum(u.week) + "\nthis session: " + cluster::human_tokens(cluster::live_total(m).total()) + " tokens, "
                        + std::to_string(cluster::live_turns(m)) + " turn(s)" + (m.costKnown ? ", " + cluster::actions_detail::cost_now_(manager.config(), *snap) : "");
                } else {
                    const cluster::Json windows = cluster::json_field(scopes, "windows", cluster::Json::array());
                    std::vector<std::string> head = {"scope", "tokens (no cache read)", "counted", "cost"};
                    for (const cluster::Json& w: windows) // of the window now, whatever the period of the row
                        head.push_back(w.get<std::string>() + " since reset");
                    std::string rule = "|"; // under the header: |---|---|... (one per column)
                    for (std::size_t c = 0; c < head.size(); ++c)
                        rule += "---|";
                    result.message += "\n\n" + cluster::actions_detail::row_(head) + "\n" + rule;
                    for (const cluster::Json& row: rows) {
                        const cluster::Json cost = cluster::json_field(row, "cost_usd", cluster::Json());
                        // what each scope is: the session asking (its name), this run (since when), this instance (its ● line below)
                        std::string scope = row.value("scope", std::string());
                        const std::int64_t since = row.value("since", std::int64_t{0});
                        if (scope == "this session") scope += " (" + cluster::one_line(snap->spec.name, 24) + "), all time";
                        else if (row.value("account_all_apps", false)) // the account counts the chats and Cowork too: its Claude Code part beside
                            scope += " (account, all apps" + (row.contains("claude_code_percent") ? " · Claude Code " + cluster::one_line(row["claude_code_percent"].dump(), 8) + "%" : std::string())
                                + ")";
                        else if (since > 0) scope += cluster::now() - since < 86400 ? " (since " + cluster::clock_time(since) + ")" : " (up " + cluster::human_age(since) + ")";
                        else if (scope == "7 days") scope = "last 7 days";
                        else if (scope != "today" && scope != "lifetime") scope += ", all time";
                        std::vector<std::string> cells = {scope, cluster::human_tokens(row.value("tokens", std::int64_t{0})),
                            cluster::human_tokens(row.value("counted", std::int64_t{0})), cost.is_number() ? cluster::human_cost(cost.get<double>()) : "?"};
                        const cluster::Json percent = cluster::json_field(row, "window_percent", cluster::Json::object());
                        for (const cluster::Json& w: windows) {
                            const std::string window = w.get<std::string>();
                            const bool own = row.value("scope", std::string()) == window + " window";
                            const bool estimated = percent.value(window + " estimated", false);
                            cells.push_back(!percent.contains(window) ? "" : percent[window].is_number() ? (own || !estimated ? "" : "~")
                                + cluster::limit_label(percent[window].get<double>()) : "?");
                        }
                        result.message += "\n" + cluster::actions_detail::row_(cells);
                    }
                    // every spender, one line each (this instance marked ●): the parts add up to the total, in tokens, cost and %
                    const cluster::Json instances = cluster::json_field(scopes, "instances", cluster::Json::array());
                    if (!instances.empty()) {
                        std::vector<std::string> by = {"instance", "today", "last 7 days", "lifetime", "cost, lifetime"};
                        for (const cluster::Json& w: windows)
                            by.push_back(w.get<std::string>() + " since reset");
                        std::string under = "|";
                        for (std::size_t c = 0; c < by.size(); ++c)
                            under += "---|";
                        result.message += "\n\n## By instance\n\n" + cluster::actions_detail::row_(by) + "\n" + under;
                        // a window cell: its share, then the tokens and the cost of the same window
                        const std::function<std::string(const double, const bool, const std::int64_t, const double, const bool, const bool)> cell =
                            [](const double percent, const bool estimated, const std::int64_t tokens, const double cost, const bool priced, const bool percentOnly) {
                                std::string text = (estimated ? "~" : "") + cluster::limit_label(percent);
                                if (percentOnly || tokens <= 0) return text;
                                return text + " · " + cluster::human_tokens(tokens) + (priced ? " · " + cluster::human_cost(cost) : std::string());
                            };
                        std::int64_t today = 0;
                        std::int64_t week = 0;
                        std::int64_t lifetime = 0;
                        double spent = 0.0;
                        bool priced = false;
                        std::map<std::string, std::pair<std::int64_t, double>> inWindow; // window -> tokens, cost of every line
                        std::size_t counted = 0;
                        for (const cluster::Json& it: instances) {
                            const cluster::Json cost = cluster::json_field(it, "cost_usd", cluster::Json());
                            const bool special = it.value("special", false);
                            const bool percentOnly = it.value("percent_only", false); // nothing of this computer: no tokens
                            std::vector<std::string> cells = {(it.value("this", false) ? "● " : "") + it.value("instance", std::string()),
                                percentOnly ? "-" : cluster::human_tokens(it.value("today", std::int64_t{0})), percentOnly ? "-" : cluster::human_tokens(it.value("week", std::int64_t{0})),
                                percentOnly ? "-" : cluster::human_tokens(it.value("tokens", std::int64_t{0})), percentOnly ? "-" : cost.is_number() ? cluster::human_cost(cost.get<double>()) : "?"};
                            const cluster::Json percent = cluster::json_field(it, "window_percent", cluster::Json::object());
                            const cluster::Json use = cluster::json_field(it, "window_use", cluster::Json::object());
                            const cluster::Json estimated = cluster::json_field(it, "estimated", cluster::Json::object());
                            for (const cluster::Json& w: windows) {
                                const std::string window = w.get<std::string>();
                                const cluster::Json in = cluster::json_field(use, window.c_str(), cluster::Json::object());
                                const cluster::Json paid = cluster::json_field(in, "cost_usd", cluster::Json());
                                const std::int64_t tokens = in.value("tokens", std::int64_t{0});
                                inWindow[window].first += tokens;
                                if (paid.is_number()) inWindow[window].second += paid.get<double>();
                                cells.push_back(percent.contains(window) && percent[window].is_number() ? cell(percent[window].get<double>(), estimated.value(window, false),
                                    tokens, paid.is_number() ? paid.get<double>() : 0.0, paid.is_number(), percentOnly) : "");
                            }
                            result.message += "\n" + cluster::actions_detail::row_(cells);
                            today += it.value("today", std::int64_t{0});
                            week += it.value("week", std::int64_t{0});
                            lifetime += it.value("tokens", std::int64_t{0});
                            if (cost.is_number()) spent += cost.get<double>();
                            priced = priced || cost.is_number();
                            if (!special) ++counted;
                        }
                        // the total of the columns, under a rule (kept in sight when the instances scroll): the shares add up to the account's
                        const cluster::Json account = cluster::json_field(scopes, "account_percent", cluster::Json::object());
                        std::vector<std::string> total = {"total (" + std::to_string(counted) + ")", cluster::human_tokens(today), cluster::human_tokens(week),
                            cluster::human_tokens(lifetime), priced ? cluster::human_cost(spent) : "?"};
                        for (const cluster::Json& w: windows) {
                            const std::string window = w.get<std::string>();
                            total.push_back(account.contains(window) && account[window].is_number() ? cell(account[window].get<double>(), false,
                                inWindow[window].first, inWindow[window].second, priced, false) : "");
                        }
                        result.message += "\n" + under + "\n" + cluster::actions_detail::row_(total);
                    }
                    result.message += "\n\n> " + scopes.value("note", std::string());
                }
            }
            result.ui = "message";
        } else if (name == "skills") {
            // the skills: of the user (~/.claude/skills), of the project (.claude/skills), the plugins of Claude Code
            const std::optional<cluster::Snapshot> snap = manager.snapshot(session);
            std::vector<std::string> lines;
            std::error_code error;
            for (const std::filesystem::path& dir: {cluster::expand_home("~/.claude/skills"), std::filesystem::path(snap ? cluster::expand_home(snap->spec.cwd) : "") / ".claude" / "skills"}) {
                if (!std::filesystem::is_directory(dir, error)) continue;
                std::vector<std::string> names;
                for (const std::filesystem::directory_entry& e: std::filesystem::directory_iterator(dir, error))
                    if (std::filesystem::exists(e.path() / "SKILL.md", error)) names.push_back(e.path().filename().string());
                std::sort(names.begin(), names.end());
                std::string row;
                for (const std::string& n: names)
                    row += (row.empty() ? "" : ", ") + n;
                lines.push_back("## " + cluster::short_path(dir.string()) + " (" + std::to_string(names.size()) + ")\n" + (row.empty() ? "none" : row));
            }
            const cluster::Json plugins = cluster::json_parse(cluster::capture({manager.config().command("claude"), "plugin", "list", "--json"}, "", 30).out, nullptr, false);
            std::string row;
            std::size_t count = 0;
            if (plugins.is_array())
                for (const cluster::Json& p: plugins)
                    if (p.is_object()) {
                        row += (row.empty() ? "" : ", ") + p.value("id", std::string()) + (p.value("enabled", true) ? "" : " (off)");
                        ++count;
                    }
            lines.push_back("## Plugins (" + std::to_string(count) + ")\n" + (row.empty() ? "none" : row));
            result.message = "# Skills and plugins\n\n> loaded for the sessions started now";
            for (const std::string& text: lines)
                result.message += "\n\n" + text;
            result.ui = "message";
        } else if (name == "mcp") {
            result.message = "# MCP servers\n\n| server | for |\n|---|---|\n" + cluster::actions_detail::row_({"xcluster", "the global session: its tools (settings > MCP)"});
            for (const std::string& server: manager.config().mcpServers)
                result.message += "\n" + cluster::actions_detail::row_({server, "the global session"});
            result.message += "\n" + cluster::actions_detail::row_({"the ones of Claude Code (claude mcp list)", "every session"});
            result.ui = "message";
        } else if (name == "plugins") {
            result.ui = "plugins";
        } else if (name == "schedule") { // /schedule: a prompt at a time or repeated (its steps in a popup)
            result.ui = "pick:sched_to:" + manager.resolve(session);
        } else if (name == "vision") { // /vision: every project at a glance (built from the sessions, their lists and tasks: no model)
            cluster::actions_detail::vision_result_(manager, result);
        } else if (name == "helper") { // /helper [question]: the helper chat
            result.message = cluster::trim(arg);
            result.ui = "helper";
        } else if (name == "improve") { // /improve [en] [text] | revert: the prompt rewritten, never sent
            result.message = cluster::trim(arg);
            result.ui = "improve";
        } else if (name == "autonome") { // /autonome [key=value...] [for=8h] [until=07:30] | state: the autonomous mode, local, 0 token
            if (cluster::trim(arg) == "state") {
                const cluster::Json state = manager.autonome();
                result.message = state.value("on", false) ? "autonomous mode on since " + cluster::clock_time(state.value("since", cluster::now())) + ": "
                    + cluster::json_field(state, "counts", cluster::Json::object()).dump(-1, ' ', false, cluster::JSON_LENIENT) : std::string("autonomous mode off");
            } else {
                result.message = cluster::actions_detail::autonome_run_(manager, session, arg);
            }
            if (!result.message.empty()) result.ui = "message"; // empty: its popup follows, nothing over it
        } else if (name == "awake") { // /awake [on|off]: run while asleep (a popup says it), never sent to the agent
            const std::string value = cluster::trim(arg) == "on" || cluster::trim(arg) == "off" ? cluster::trim(arg) : std::string("toggle");
            result.message = manager.setStayAwake(value);
            result.ui = "message";
        } else if (name == "keepwarm") { // /keepwarm [on|off]: this session kept warm (toggled without a word)
            const std::string value = cluster::trim(arg) == "on" || cluster::trim(arg) == "off" ? cluster::trim(arg) : std::string("toggle");
            if (manager.warmExpired(session, value)) {
                result.message = "its prompt cache already expired: keep it warm anyway?";
                result.ui = "pick:warm:" + manager.resolve(session);
            } else result.message = manager.setKeepWarm(session, value);
        } else if (name == "update") { // /update: the update now; /update check: its popup again (an ignored version too), or up to date
            const std::string what = cluster::trim(arg); // session | sessions: the settings waiting, applied now
            if (what == "session" || what == "sessions")
                result.message = manager.restartBehind(true, what == "session" ? manager.resolve(session) : std::string(), what == "sessions").value("message", std::string());
            else result.message = manager.upgradeAct(what == "check" ? "offer" : "update");
        } else if (name == "agents") {
            result.ui = "agents";
        } else if (name == "rewind") {
            result.ui = "rewind";
        } else if (name == "close" || name == "exit") {
            manager.close(session);
            result.focus = GLOBAL_ID;
            result.message = "closed (Ctrl+Shift+T / Alt+T to reopen)";
        } else if (name == "interrupt") {
            manager.interrupt(session);
        } else if (name == "kill-session") {
            const std::string said = manager.killSession(cluster::trim(arg).empty() ? session : manager.resolve(cluster::trim(arg)));
            result.message = said.substr(0, said.find('\n'));
        } else if (name == "export") {
            const std::optional<cluster::Snapshot> snap = manager.snapshot(session);
            const std::string path = arg.empty() ? cluster::actions_detail::export_file_(snap ? snap->spec.name : session) : arg;
            std::ofstream(cluster::expand_home(path)) << manager.exportMarkdown(session);
            result.message = "exported to " + cluster::expand_home(path).string();
        } else if (name == "restore") {
            if (arg.empty()) result.ui = "restore_menu";
            else result.focus = manager.restore(arg);
        } else if (name == "settings") {
            result.ui = "settings";
        } else if (name == "group") {
            const bool on = manager.ui("group_by_category", manager.config().groupByCategory ? "true" : "false") != "true";
            manager.setUi("group_by_category", on ? "true" : "false");
            result.message = on ? "the list grouped by category" : "the list in its order";
        } else if (name == "vim") {
            const bool on = manager.ui("vim", manager.config().vim ? "true" : "false") != "true";
            manager.setUi("vim", on ? "true" : "false");
            result.message = on ? "vim mode on (Esc: Normal, i: Insert)" : "vim mode off";
        } else if (name == "help") {
            result.message = "local commands (the other / commands go to the agent: skills, /compact...):";
            for (const auto &[command, description]: local)
                result.message += "\n/" + command + " " + description;
        }
    } catch (const utils::exception::IException& e) {
        result.message = std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info());
        result.error = true;
    }
    return result;
}

namespace cluster::actions_detail { // namespace start

_cold std::string autonome_run_(cluster::Manager& manager, const std::string& session, const std::string& arg)
{
    // nothing: its popup; "now": the settings [autonome]; key=value: those; every=23:00-08:00 [nights=N]: a schedule each night
    const std::string text = cluster::trim(arg);
    if (text.empty()) return manager.autonomeAsk(session);
    cluster::Json options = autonome_options_(text);
    if (options.contains("every")) {
        const std::string every = options.value("every", std::string());
        const int nights = options.contains("nights") ? std::atoi(options.value("nights", std::string()).c_str()) : 0;
        options.erase("every");
        options.erase("nights");
        const std::size_t dash = every.find('-');
        return manager.autonomeNightly(every.substr(0, dash), dash == std::string::npos ? std::string() : every.substr(dash + 1), nights, options, "user");
    }
    const cluster::Json state = manager.autonomeStart(options, "user");
    return state.value("message", std::string("autonomous mode on: quit it from its dashboard (two confirmations)"));
}

_cold cluster::Json autonome_options_(const std::string& arg)
{
    // /autonome key=value...: its options (for=8h | 90m: its window from now; until=07:30: the next such time)
    cluster::Json options = cluster::Json::object();
    for (const std::string& word: cluster::split(cluster::trim(arg), ' ')) {
        const std::size_t eq = word.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = word.substr(0, eq);
        const std::string value = word.substr(eq + 1);
        if (key == "for" && !value.empty()) {
            const std::int64_t n = std::atoll(value.c_str());
            options["minutes"] = value.back() == 'h' ? n * 60 : n;
        } else if (key == "until" && value.size() == 5 && value[2] == ':') {
            const std::time_t now = std::time(nullptr);
            std::tm local{};
            localtime_r(&now, &local);
            local.tm_hour = std::atoi(value.substr(0, 2).c_str());
            local.tm_min = std::atoi(value.substr(3, 2).c_str());
            local.tm_sec = 0;
            std::time_t at = std::mktime(&local);
            if (at <= now) at += 24 * 3600;
            options["until"] = static_cast<std::int64_t>(at);
        } else if (key == "retries") {
            options["retries"] = std::atoi(value.c_str());
        } else {
            options[key] = value;
        }
    }
    return options;
}

} // namespace end

_cold std::optional<cluster::ActionResult> cluster::run_slash(cluster::Manager& manager, const std::string& session, const std::string& tagged)
{
    // a local command run here: its popup while it takes time, its failure (OK / Retry); else sent as the prompt. The /word picked in
    // the completion among several of the same name (its hidden id): the agent's own one or a skill never run here
    if (cluster::pasted_first(tagged)) return std::nullopt; // what is pasted is never run: a text copied from a page, "!curl ... | sh" as its first line under its [Pasted text] block
    std::string pick;
    const std::string line = cluster::slash_untag(tagged, &pick);
    // the Features page of the stats (a skill typed as /name: its use, Settings > Tools); by the core only (a replica asks it: counted once)
    if (const std::size_t end = line.find_first_of(" \n"); !manager.replica() && line.starts_with("/") && line.size() > 1 && end != 1)
        cluster::stats_note(manager, "slash", line.substr(1, end == std::string::npos ? std::string::npos : end - 1));
    if (!pick.empty() && !pick.starts_with("c")) return std::nullopt;
    if (manager.replica() || !(line.starts_with("/") || line.starts_with("!") || (line.starts_with(":") && !line.starts_with("::")))) return run_slash_(manager, session, line);
    cluster::Busy busy(manager, cluster::one_line(line, 70), session);
    const std::optional<cluster::ActionResult> result = run_slash_(manager, session, line);
    if (!result) return result; // not a local one (its popup dropped: never shown)
    busy.end(!result->error, result->message);
    if (result->error && cluster::failure_popups()) (void)manager.fail(cluster::one_line(line, 70), cluster::actions_detail::session_name_(manager, session), result->message,
        [&manager, session, line]() {
        (void)cluster::run_slash(manager, session, line);
    });
    return result;
}

_cold std::string cluster::next_mode(const std::string& mode)
{
    static const std::vector<std::string> cycle = {"auto", "acceptEdits", "plan", "bypassPermissions", "manual"};
    auto it = std::find(cycle.begin(), cycle.end(), mode == "default" ? "manual" : mode);
    return it == cycle.end() || it + 1 == cycle.end() ? cycle.front() : *(it + 1);
}

_cold std::string cluster::help_text(const cluster::Config& config)
{
    static const std::vector<std::pair<std::string, std::string>> actions = {
        {"palette", "command palette"}, {"settings", "settings page"}, {"stats", "statistics (usage, activity)"}, {"vision", "vision view: every project at a glance, those needing you first (in it: arrows choose, Enter details then the session, t timeline, PgUp / PgDn scroll, Esc back / close)"}, {"helper", "helper chat (also ? in the prompt)"}, {"improve", "improve the prompt being written (never sends it)"}, {"graph", "graph view: the sessions around global (in it: Z Q S D / arrows pan, A / E zoom, 0 fit, f focus, Tab next, Enter open, l legend, m map, Esc)"}, {"help", "this help"},
        {"next_session", "next session"}, {"prev_session", "previous session"}, {"prefix", "then an arrow: session on the left / right / above / below"},
        {"global", "the global session"}, {"new_session", "new session"}, {"close_session", "close the session (trash)"},
        {"restore", "reopen a closed session"}, {"allow", "allow the permission"}, {"always", "always allow (rule)"}, {"deny", "deny the permission"},
        {"interrupt", "clear the prompt (copy with a selection), the turn running goes on; an empty prompt: stop the running turn; twice on an empty prompt, nothing running: quit; a voice prompt waiting is dropped first, once"}, {"mode_cycle", "next permission mode"},
        {"layout", "next layout"}, {"push_to_talk", "voice: listen / stop"}, {"resume", "retry now / continue the session"}, {"send_next", "the next queued prompt now (the turn interrupted)"}, {"mute", "voice: stop speaking"},
        {"question", "the question waiting: its popup put aside (it waits, a chip in the bar) / back to it"}, {"links", "the links shown (files, folders, pages, sessions) one by one: Enter opens it, Esc leaves"}, {"quit", "quit"},
        {"undo", "undo"}, {"redo", "redo"}, {"select_all", "select all"}, {"cut", "cut"}, {"paste", "paste (text or image)"},
        {"stash", "stash the prompt"}, {"unstash", "take the last stashed prompt back"}, {"stashes", "list of the stashed prompts"}, {"take_back", "take the prompt back / go back in the conversation"}, {"history", "history of the prompts"},
        {"search", "search in the transcript"}, {"edit", "edit the prompt in $EDITOR (Other / the chat of a question: that field)"},
        {"expand", "thinking and tool results: in full / short (a click on a folded line too)"},
        {"session_up", "session above (previous one in the list; the view follows)"}, {"session_down", "session below (next one)"},
        {"session_left", "session on the left (grid; previous one in the list)"}, {"session_right", "session on the right (grid; next one in the list)"},
        {"grid_open", "grid: open the focused session in the list layout"},
        {"session_page_up", "a page of sessions up (list, grid rows)"}, {"session_page_down", "a page of sessions down"}, {"session_first", "the first session"}, {"session_last", "the last session"},
        {"transcript_top", "jump to the start of the transcript"}, {"transcript_bottom", "jump to the end (follow the end again)"},
    };
    std::string text = "Keys (config [keys], settings page F9):";
    for (const auto &[action, description]: actions) {
        if (!config.keys.contains(action)) continue;
        const std::string key = config.keys.at(action);
        text += "\n" + key + std::string(key.size() < 30 ? 30 - key.size() : 1, ' ') + description;
    }
    text += "\n@ / :: # $                     complete a file / a skill / a session / a tag / a session category"
        "\nAlt+1..9                      session N"
        "\nAlt+Enter / Shift+Enter       new line in the prompt (grid: Shift+Enter opens the focused session in the list)"
        "\n← ↑ ↓ → (grid)              move between the cells when the prompt is empty (else they edit it); Alt + arrows always"
        "\nEsc                           queued or running prompt taken back to the editor; nothing running, empty prompt: the chooser of"
        "\n                              the point of the conversation to go back to (↑ ↓ Enter, Esc cancels); a prompt written: Esc Esc clears it"
        "\n↑ / ↓                         a visual row of the prompt; on its first / last row: the history"
        "\nEnter                         send (/local commands run here)"
        "\n/vim                          vim mode: Esc Normal (hjkl w b e 0 ^ $ gg G f t x X s S D C dd cc yy d/c/y+motion"
        "\n                              p P u Ctrl+R ~ J r v V counts), i a I A o O Insert, Enter sends"
        "\nShift / Ctrl+Shift + arrows   select; Ctrl + arrows: by word; Home / End"
        "\nPageUp / PageDown, wheel      scroll the transcript (Shift+PageUp / Shift+PageDown, Ctrl+Home / Ctrl+End: start / end)"
        "\n@ / /                         completion: Tab complete, Enter accept, arrows choose, Space / Esc close"
        "\nText fields (the popups, the settings, the forms, the chat of a question; the prompt for the keys not bound above):"
        "\n← → / Ctrl+← → / Alt+b Alt+f   one character (emoji and accents: one cell) / one word"
        "\nHome End / Ctrl+A Ctrl+E       start / end of the line; Ctrl+Home / Ctrl+End: of the text"
        "\n↑ ↓                           several lines (chat): one visual line (a single line keeps them for its list)"
        "\nBackspace / Delete             one character; Ctrl+Backspace / Alt+Backspace / Ctrl+W: the word before; Ctrl+Delete / Alt+d: the next word"
        "\nCtrl+U / Ctrl+K / Ctrl+Y       delete to the start / the end of the line (kept), put it back"
        "\nCtrl+Z / Ctrl+Shift+Z          undo / redo"
        "\nShift + arrows / Home / End    select (Ctrl+Shift: by word); typing replaces the selection"
        "\nCtrl+Shift+C / Ctrl+X / Ctrl+Shift+V / Ctrl+V   copy / cut / paste (a terminal paste works too)"
        "\nclick / drag / double click    place the cursor / select / select a word";
    return text;
}

_cold std::string cluster::key_action(const cluster::Config& config, const std::string& key)
{
    // a key can have alternatives: "Ctrl+Shift+T|Alt+T"
    for (const auto &[action, bound]: config.keys) {
        if (action.starts_with("graph_")) continue; // the keys inside the graph view: handled there (Shift+Tab is also the permission mode)
        for (const std::string& alternative: cluster::split(bound, '|'))
                if (cluster::lower(alternative) == cluster::lower(key)) return action;
    }
    return "";
}

/* model and effort */
_cold cluster::ModelInfo cluster::model_info(cluster::Manager& manager, const std::string& session)
{
    const std::optional<cluster::Snapshot> snap = cluster::light_session(manager, session);
    if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session '" + session + "'");
    const cluster::Auth auth(manager.config());
    const cluster::Backend backend = auth.resolve(snap->spec.backend);
    cluster::ModelInfo info;
    info.driver = backend.provider.driver;
    info.model = !backend.model.empty() ? backend.model : snap->modelUsed;
    info.effort = snap->spec.effort;
    info.defaultModel = !manager.config().policy.defaultModel.empty() ? manager.config().policy.defaultModel : backend.provider.model;
    info.defaultEffort = !manager.config().policy.defaultEffort.empty() ? manager.config().policy.defaultEffort : manager.config().effort;
    info.models = cluster::model_choices(manager.config(), backend.provider);
    info.efforts = cluster::effort_levels_of(backend.provider, backend.model);
    return info;
}
