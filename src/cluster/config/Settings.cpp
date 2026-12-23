/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Settings.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/app/Demo.hpp"
#include "cluster/orchestrator/Orchestrator.hpp"
#include "cluster/voice/VoiceEngines.hpp"
#include "cluster/voice/Vocabulary.hpp"
#include "cluster/tools/CodeMode.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/session/Context.hpp"      // cluster::context_choice, context_override, context_measured
#include "cluster/tools/CodeExternal.hpp"
#include "cluster/app/Name.hpp"
#include "cluster/config/Profiles.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/tools/Plugins.hpp"
#include "cluster/tools/Skills.hpp"
#include <memory>
#include "cluster/session/Display.hpp"
#include "cluster/desktop/Machine.hpp"
#include "cluster/manager/Method.hpp"
#include "cluster/base/Match.hpp"
#include "cluster/tools/ToolManager.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Types.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/agent/Auth.hpp"
#include "cluster/control/Mcp.hpp"
#include <toml++/toml.hpp>
#include <filesystem>
#include <algorithm>
#include <unistd.h>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <mutex>
#include <set>

/* tools */
_cold static std::string join_(const std::vector<std::string>& list)
{
    std::string text;
    for (const std::string& item: list)
        text += (text.empty() ? "" : ", ") + item;
    return text;
}

_cold static std::string number_(const double value)
{
    std::ostringstream out;
    out << std::setprecision(10) << value;
    return out.str();
}

_cold static std::string quote_(const std::string& text)
{
    // a TOML basic string on one line: a line break in a value (a device of the page, the global session) broke the whole file (its defaults at the next start)
    std::string out = "\"";
    for (const char c: text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (c == '\n') {
            out += "\\n";
        } else if (c == '\r') {
            out += "\\r";
        } else if (c == '\t') {
            out += "\\t";
        } else if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) {
            static const char* hex = "0123456789ABCDEF";
            out += std::string("\\u00") + hex[(static_cast<unsigned char>(c) >> 4) & 15] + hex[static_cast<unsigned char>(c) & 15];
        } else {
            out += c;
        }
    }
    return out + "\"";
}

_cold static std::string encode_(const cluster::Setting& setting, const std::string& value)
{
    // The value shown in the page -> its TOML form
    switch (setting.kind) {
        case cluster::SettingKind::Bool: return value == "true" ? "true" : "false";
        case cluster::SettingKind::Int: return std::to_string(std::stol(value));
        case cluster::SettingKind::Float: {
            const std::string number = number_(std::stod(value));
            return number.find_first_of(".e") == std::string::npos ? number + ".0" : number;
        }
        case cluster::SettingKind::List: {
            std::string out = "[";
            for (const std::string& item: cluster::split(value, ','))
                out += (out.size() > 1 ? ", " : "") + quote_(item);
            return out + "]";
        }
        default: return quote_(value);
    }
}

_cold static std::size_t comment_start_(const std::string& line)
{
    // first # outside a string ("..." or '...'), npos when there is none
    char quote = 0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quote) {
            if (c == '\\' && quote == '"') ++i;
            else if (c == quote) quote = 0;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '#') {
            return i;
        }
    }
    return std::string::npos;
}

/* pages */
_cold const std::vector<cluster::Behaviour>& cluster::behaviour_settings(void)
{
    // the settings that change what an agent does: who is told of a change (global | subs | all), taken at the start of an agent only
    // (its tools, its system prompt: started again once idle), the theme of its row on the Overview page; a default for the sessions to
    // come (provider, mode, effort, context) is not one: a session running keeps its own
    static const std::vector<cluster::Behaviour> list = {
        {"policy.default_model", "global", false, "Models"}, {"policy.model_mode", "global", false, "Models"},
        {"policy.default_effort", "global", false, "Models"}, {"policy.effort_mode", "global", false, "Models"},
        {"policy.allowed_models", "global", false, "Models"}, {"policy.allowed_efforts", "global", false, "Models"},
        {"policy.ask_costly", "global", false, "Models"}, {"policy.costly_models", "global", false, "Models"},
        {"policy.costly_efforts", "global", false, "Models"}, {"sessions.budget_usd", "global", false, "Models"},
        {"policy.team", "global", false, "Models"}, {"policy.roles", "global", false, "Models"}, {"policy.cross_review", "all", true, "Models"},
        {"policy.review_with", "global", false, "Models"},
        {"agent.orchestration", "global", false, "Orchestration"}, {"sessions.max_parallel", "global", false, "Orchestration"},
        {"agent.sub_spawn_cap", "all", false, "Orchestration"}, {"sessions.questions_to_global", "global", false, "Orchestration"},
        {"sessions.global_answers", "global", false, "Orchestration"}, {"sessions.bypass_to_global", "global", false, "Orchestration"},
        {"sessions.global_fork", "global", false, "Orchestration"}, {"sessions.global_edit", "global", false, "Orchestration"},
        {"sessions.archive_one_shot", "global", false, "Orchestration"}, {"agent.global_pin", "global", false, "Orchestration"},
        {"agent.taxonomy_edit", "global", false, "Orchestration"}, {"sessions.rewrite_global_prompt", "global", false, "Orchestration"},
        {"sessions.rewrite_sessions_prompt", "global", false, "Orchestration"}, {"agent.allow_bypass", "global", false, "Orchestration"},
        {"agent.work_method", "all", false, "Work method"}, {"agent.work_method_text", "all", false, "Work method"},
        {"agent.work_method_detect", "global", false, "Work method"},
        {"agent.questions", "all", true, "Questions"}, {"agent.question_options", "all", false, "Questions"},
        {"agent.question_count", "all", false, "Questions"}, {"agent.question_categories", "all", false, "Questions"},
        {"agent.workflow", "all", true, "Agent"}, {"agent.extra_args", "subs", true, "Agent"}, {"tooldup.duplicates", "all", true, "Agent"},
        {"agent.sub_read", "subs", false, "Sub-sessions"}, {"agent.sub_tasks", "subs", false, "Sub-sessions"},
        {"agent.sub_schedules", "subs", false, "Sub-sessions"}, {"agent.sub_spawn", "subs", false, "Sub-sessions"},
        {"agent.sub_pin", "subs", false, "Sub-sessions"},
        {"sessions.session_policy", "all", false, "Session trees"}, {"sessions.annex_to_global", "all", false, "Session trees"},
        {"global.prompt", "global", true, "Prompts"}, {"sessions.prompt", "subs", true, "Prompts"},
        {"file.global_prompt", "global", true, "Prompts"}, {"file.sessions_prompt", "subs", true, "Prompts"},
        {"mcp.servers", "global", true, "MCP"}, {"mcp.shared", "subs", true, "MCP"}, {"mcp.code_mode", "global", false, "MCP"},
        {"images.enabled", "all", true, "Images"}, {"images.ask", "all", false, "Images"}, {"images.provider", "all", false, "Images"},
        {"images.max_per_day", "all", false, "Images"},
        {"mcp.code_external", "global", true, "MCP"}, {"mcp.direct_servers", "global", true, "MCP"},
        {"mcp.code_default", "global", true, "MCP"}, {"mcp.code_routing", "global", true, "MCP"},
    };
    return list;
}

_cold const cluster::Behaviour* cluster::setting_behaviour(const std::string& key)
{
    for (const cluster::Behaviour& b: cluster::behaviour_settings())
        if (b.key == key) return &b;
    return nullptr;
}

_cold static cluster::SettingsPage overview_page_(const std::vector<cluster::SettingsPage>& pages)
{
    // Overview: what drives the agents in one place, gathered from every page (ov:<section.key> opens it; a value that is not the default
    // marked ✱), how far each session follows it (ovs:<id>: told, a note waiting, behind until its next start), the notes given (ovn:<n>, in full)
    static const cluster::Config defaults; // a bare config: every default
    cluster::SettingsPage page{"overview", "Overview", {}};
    const cluster::Json status = cluster::overview_status_get();
    // at a glance (task 11): "N settings · N changed · N behind · N notes", drawn as tiles where the interface can (the web page, the window)
    std::shared_ptr<std::vector<std::function<std::string(const cluster::Config&)>>> reads = std::make_shared<std::vector<std::function<std::string(const cluster::Config&)>>>();
    page.settings.push_back({"overview", "ov_summary", "At a glance", cluster::SettingKind::Action, {}, "the settings that drive the agents, how many "
        "differ from their default (✱), the sessions behind a change they take at their start only, the notes given", false, [reads](const cluster::Config& cf) {
            std::size_t changed = 0;
            for (const std::function<std::string(const cluster::Config&)>& read: *reads)
                changed += read(cf) != read(defaults) ? 1 : 0;
            const cluster::Json now = cluster::overview_status_get();
            std::size_t behind = 0;
            std::size_t waits = 0;
            for (const cluster::Json& s: now.value("sessions", cluster::Json::array())) {
                behind += s.value("state", std::string()).starts_with("behind") ? 1 : 0;
                waits += s.value("state", std::string()).starts_with("a note waits") ? 1 : 0;
            }
            return std::to_string(reads->size()) + " settings · " + std::to_string(changed) + " changed · " + std::to_string(behind) + " behind · "
                + std::to_string(waits) + " waiting · " + std::to_string(now.value("notes", cluster::Json::array()).size()) + " notes";
        }});
    page.settings.push_back({"overview", "ov_restart", "Restart the sessions behind", cluster::SettingKind::Action, {}, "the sessions whose agent misses a change it takes at its start "
        "only (its tools, its system prompt): the idle ones started again now, the others once their turn is over. Each one reads its whole context again at its "
        "next turn (cached again: the cost shown); without it, an idle one starts again by itself once its cache is cold (free)", false,
        [](const cluster::Config&) {
            const std::string behind = cluster::overview_status_get().value("behind", std::string());
            return behind.empty() ? std::string("none: every session has every setting") : behind;
        }});
    for (const cluster::Behaviour& b: cluster::behaviour_settings()) {
        const std::size_t dot = b.key.find('.');
        const std::string section = b.key.substr(0, dot);
        const std::string key = b.key.substr(dot + 1);
        const cluster::Setting* found = nullptr;
        std::string where;
        for (const cluster::SettingsPage& p: pages)
            for (const cluster::Setting& s: p.settings)
                if (found == nullptr && s.section == section && s.key == key && s.kind != cluster::SettingKind::Action) {
                    found = &s;
                    where = p.title;
                }
        if (found == nullptr) continue;
        reads->push_back(found->value);
        const std::string who = b.audience == "global" ? "told to the global session" : b.audience == "subs" ? "told to the sub-sessions" : "told to every session";
        page.settings.push_back({"overview", "ov:" + b.key, b.theme + " · " + found->label, cluster::SettingKind::Action, {}, where + " > " + found->label + " (" + who
            + (b.restart ? ", taken at the start of an agent" : "") + "): " + found->description, false, [read = found->value](const cluster::Config& cf) {
                const std::string value = read(cf);
                const std::string original = read(defaults);
                return (value.empty() ? std::string("(none)") : value) + (value != original ? "   ✱ default " + (original.empty() ? std::string("(none)") : original) : std::string());
            }});
    }
    for (const cluster::Json& s: status.value("sessions", cluster::Json::array())) {
        const std::string id = s.value("id", std::string());
        page.settings.push_back({"overview", "ovs:" + id, "Session · " + s.value("name", std::string()), cluster::SettingKind::Action, {},
            s.value("detail", std::string()), false, [id](const cluster::Config&) {
                for (const cluster::Json& now: cluster::overview_status_get().value("sessions", cluster::Json::array()))
                    if (now.value("id", std::string()) == id) return now.value("state", std::string());
                return std::string("closed");
            }});
    }
    const cluster::Json notes = status.value("notes", cluster::Json::array());
    for (std::size_t i = notes.size(); i > 0 && notes.size() - i < 20; --i) { // the newest first, 20
        const cluster::Json& n = notes[i - 1];
        const std::string line = cluster::one_line(n.value("line", std::string()), 120);
        page.settings.push_back({"overview", "ovn:" + std::to_string(i - 1), "Note · " + n.value("when", std::string()) + " · " + n.value("name", std::string()),
            cluster::SettingKind::Action, {}, n.value("text", std::string()), false, [line](const cluster::Config&) {return line;}});
    }
    return page;
}

// the context a session holds at most, by its type, then the overrides (Context.hpp)
_cold static std::vector<cluster::Setting> compaction_(void)
{
    using cluster::SettingKind;
    const std::string meaning = "compacted past it: smaller = cheaper at each step but forgets sooner, bigger = the reverse (100k to 1M, any value like 180k; "
        "auto: the window of the model)";
    const std::function<std::string(const std::string&)> about = [&meaning](const std::string& type) {
        const std::string measured = cluster::context_measured(type);
        return meaning + (measured.empty() ? std::string() : " · " + measured);
    };
    const std::string inherit = "; \"same as <type>\": the value of that type";
    std::vector<cluster::Setting> settings = {
        {"global", "context", "Root global session", SettingKind::Text, {}, about("root"), false, [](const cluster::Config& cf) {return cf.globalContext;}},
        {"compaction", "global", "Other globals", SettingKind::Text, {}, about("global") + inherit, false, [](const cluster::Config& cf) {return cf.compactGlobal;}},
        {"compaction", "sub_global", "Sub-globals", SettingKind::Text, {}, about("sub-global") + inherit, false, [](const cluster::Config& cf) {return cf.compactSubGlobal;}},
        {"sessions", "context", "Sub-sessions", SettingKind::Text, {}, about("sub-session"), false, [](const cluster::Config& cf) {return cf.sessionsContext;}},
        {"compaction", "one_shot", "One-shot sessions", SettingKind::Text, {}, about("one-shot") + inherit, false, [](const cluster::Config& cf) {return cf.compactOneShot;}},
        {"compaction", "annex", "Annex (scratch) sessions", SettingKind::Text, {}, about("annex") + inherit, false, [](const cluster::Config& cf) {return cf.compactAnnex;}},
        {"compaction", "by_label", "By category or tag", SettingKind::List, {}, "over the type: \"docs=120k, review=400k\" (the first that matches)", false,
            [](const cluster::Config& cf) {return join_(cf.compactByLabel);}},
        {"compaction", "by_project", "By project folder", SettingKind::List, {}, "over the model and the type: \"xcluster=300k, ~/work=200k\" (a folder name, or a path and what is under it)",
            false, [](const cluster::Config& cf) {return join_(cf.compactByProject);}},
        {"compaction", "by_model", "By provider or model", SettingKind::List, {}, "over the type: \"opus=400k, ollama=100k, anthropic/claude-haiku-5-5=150k\"", false,
            [](const cluster::Config& cf) {return join_(cf.compactByModel);}},
    };
    return settings;
}

_cold std::vector<cluster::SettingsPage> cluster::settings_pages(const cluster::Config& config)
{
    using cluster::SettingKind;
    std::vector<std::string> modes = {""};
    const std::vector<std::string> efforts = {"", "low", "medium", "high", "xhigh", "max", "minimal"}; // claude; codex / opencode: minimal...
    for (const auto &[mode, description]: cluster::permission_modes())
        modes.push_back(mode);
    std::vector<std::string> styles;
    for (const auto &[name, style]: config.styles)
        styles.push_back(name);
    const cluster::Config& c = config;

    std::vector<cluster::SettingsPage> pages = {
        {"ui", "Interface", {
            {"ui", "frontend", "Front-end", SettingKind::Choice, {"auto", "tty", "gui"}, "auto: terminal when in a terminal, else a window (--tty / --gui win); "
                "also what the wake phrase opens when xcluster is closed (auto: a window, a terminal on its failure)", true,
                [](const cluster::Config& cf) {return cf.frontend;}},
            {"ui", "terminal", "Terminal emulator", SettingKind::Text, {}, "the terminal opened when one is needed (the wake phrase with Front-end tty, or "
                "a window that failed), with its option to run a command (kitty, alacritty -e...); empty: the first installed", false,
                [](const cluster::Config& cf) {return cf.service.terminal;}},
            {"ui", "matching", "Matching of the lists", SettingKind::Choice, {"c2dmp", "raw"}, "the completions (/command, @file, !command, :command, "
                "models...), the palette and the search of the settings: c2dmp (c2dmp-hsm of libutils: typos and misplaced letters found, the "
                "closest first) or raw (what starts with the text typed, then what contains it)", false,
                [](const cluster::Config& cf) {return cf.matching;},
                [](const std::string& v) {return v == "c2dmp" ? std::string("fuzzy, ranked by distance (\"modle\" finds model)") : std::string("a prefix, then contained");}},
            {"ui", "shell_context", "!command given to the agent", SettingKind::Choice, {"ask", "always", "never"}, "a !command typed in the prompt: its "
                "command and its output given to the agent of the session with your next prompt (like Claude Code); ask: chosen after it ran "
                "(this time, always, not this time, never: always / never are written here, ask again from here)", false,
                [](const cluster::Config& cf) {return cf.shellContext;},
                [](const std::string& v) {return v == "ask" ? std::string("asked after each !command") : v == "always" ? std::string("always given, never asked")
                    : std::string("never given (only shown in the conversation)");}},
            {"ui", "shared_core", "Several terminals / windows at once", SettingKind::Bool, {}, "xcluster opened again: attached to the one running, every "
                "terminal and window in sync (the core of the sessions in a process of its own, until the last one closes); off: opened again is refused", true,
                [](const cluster::Config& cf) {return cf.sharedCore ? std::string("true") : std::string("false");}},
            {"ui", "restart_core", "Restart a crashed core", SettingKind::Bool, {}, "the core runs under a small watcher: crashed (a fault, an abort), it is "
                "started again with its sessions restored - never after a normal end, never over another core, at most 5 times in 10 minutes; off: no watcher "
                "(at the next start of the core)", true,
                [](const cluster::Config& cf) {return cf.restartCore ? std::string("true") : std::string("false");}},
            {"ui", "quit_background", "Quit with sessions running", SettingKind::Choice, {"ask", "always", "never"}, "the last terminal / window closed while a "
                "session works (or has prompts queued):\n• ask: a popup - keep them running in background (the core goes on without interface, its web access closed, "
                "stopped by itself once every session is idle; xcluster opened again meanwhile shows them) / stop everything / back\n• always: kept without asking\n"
                "• never: stopped (the turns interrupted, the sessions kept for the next start)", false,
                [](const cluster::Config& cf) {return cf.quitBackground;}},
            {"ui", "gui_mode", "Window mode", SettingKind::Choice, {"gui", "tty"}, "gui: the window and its own interface; tty: the window shows the terminal "
                "interface (a real terminal inside it, every key of it; -g --tty-mode for one run)", false,
                [](const cluster::Config& cf) {return cf.guiMode;}},
            {"ui", "mode", "Interface", SettingKind::Choice, {"classic", "simple"}, "classic: every view and every setting; simple: what needs you first, a card "
                "per session in plain words, the same prompt, the useful settings only (--simple / --ipad-kid for one run)", false,
                [](const cluster::Config& cf) {return cf.uiMode;}},
            {"ui", "language", "Language of the simple mode", SettingKind::Choice, {"en", "fr"}, "the words of the simple interface (English, French)", false,
                [](const cluster::Config& cf) {return cf.uiLanguage;}},
            {"ui", "name", "Name of xcluster", SettingKind::Text, {}, "its name on this computer: the window, the terminal, the web page, the "
                "notifications, the app built next (xcluster app build) and a command of its own (~/.local/bin/<name>, its completion), the previous "
                "one removed; letters, digits, - _ .; empty: the default name (also: xcluster name <name> | default)", false,
                [](const cluster::Config& cf) {return cf.uiName;}},
            {"ui", "layout", "Layout", SettingKind::Choice, {"list", "grid", "graph", "hub", "tree", "tabs"}, "the view at the start, the same five everywhere (F2 goes through them): "
                "list (the sessions and the active one), grid (every session in a cell), graph (the global session in the middle, its categories / tags, then their "
                "sessions), hub (every session around the global one), tree (the sessions by project folder); tabs: the window only", false,
                [](const cluster::Config& cf) {return cf.layout;}},
            {"ui", "style", "Style", SettingKind::Choice, styles, "colors of the interface (own ones: [styles.<name>] in the file)", false,
                [](const cluster::Config& cf) {return cf.style;}},
            {"ui", "prompt_origin", "Prompts coloured by origin", SettingKind::Bool, {}, "the prompts of a transcript by where they come from: you, mcp (the global session, replies, "
                "answers), task (tasks and schedules); with a label in the header. Off: all prompts as before", false,
                [](const cluster::Config& cf) {return cf.promptOrigin ? std::string("true") : std::string("false");}},
            {"ui", "prompt_color_user", "Color of your prompts", SettingKind::Text, {}, "#rrggbb, empty: the accent of the style (as before)", false,
                [](const cluster::Config& cf) {return cf.promptColorUser;}},
            {"ui", "prompt_color_mcp", "Color of the mcp prompts", SettingKind::Text, {}, "#rrggbb, empty: violet (#8a3fb5 light, #bb8cf2 dark)", false,
                [](const cluster::Config& cf) {return cf.promptColorMcp;}},
            {"ui", "prompt_color_task", "Color of the task prompts", SettingKind::Text, {}, "#rrggbb, empty: magenta (#b3267a light, #f08ccb dark); tasks and schedules", false,
                [](const cluster::Config& cf) {return cf.promptColorTask;}},
            {"ui", "panels", "Panels of a new session", SettingKind::List, {}, "skills, tokens, context, cost, git, diff, tools, files: the panels of a kind of "
                "session (global, sub-global, sub-session, annex) until one is shown or hidden on a session of it (Ctrl+K), then every session of that kind shares them", false,
                [](const cluster::Config& cf) {return join_(cf.panels);}},
            {"ui", "restore", "Previous sessions at start", SettingKind::Choice, {"ask", "always", "never"}, "ask at every start (default, like Firefox: r restore, n new, q quit), always restore, never (to the trash)", true,
                [](const cluster::Config& cf) {return cf.restore;}},
            {"ui", "vim", "Vim mode of the prompt", SettingKind::Bool, {}, "Esc: Normal mode (hjkl w b e 0 $ x dd dw cw yy p u v V...), i / a / o: Insert", false,
                [](const cluster::Config& cf) {return cf.vim ? std::string("true") : std::string("false");}},
            {"ui", "group_by_category", "Group the session list by category", SettingKind::Bool, {}, "the sessions under the category the global session or you gave them (terminal, window, web page; the palette: Group by category)", false,
                [](const cluster::Config& cf) {return cf.groupByCategory ? std::string("true") : std::string("false");}},
            {"ui", "paste_lines", "Paste collapsed above (lines)", SettingKind::Int, {}, "a longer paste is one [Pasted text #N +L lines] in the prompt and in the prompt sent (0: never)", false,
                [](const cluster::Config& cf) {return std::to_string(cf.pasteLines);}},
            {"ui", "stash_max", "Stash: prompts kept", SettingKind::Int, {}, "the prompts put aside (Ctrl+S, the list: Ctrl+L); the prompts copied by themselves "
                "(a prompt replaced by another one) never are refused", false, [](const cluster::Config& cf) {return std::to_string(cf.stashMax);}},
            {"ui", "stash_full", "Stash: when it is full", SettingKind::Choice, {"refuse", "drop_oldest"}, "refuse: the prompt stays in the editor, nothing is lost; "
                "drop_oldest: the oldest stashed prompt makes room (with a notice)", false, [](const cluster::Config& cf) {return cf.stashFull;}},
            {"ui", "stash_rewound", "Stash: the prompts a rewind drops", SettingKind::Bool, {}, "Esc (the chooser of the points of the conversation): the prompts it removes "
                "are put in the stash too", false, [](const cluster::Config& cf) {return cf.stashRewound ? std::string("true") : std::string("false");}},
            {"ui", "paste_chars", "Paste collapsed above (characters)", SettingKind::Int, {}, "a longer paste is one [Pasted text #N] in the prompt and in the prompt sent (0: never)", false,
                [](const cluster::Config& cf) {return std::to_string(cf.pasteChars);}},
            {"ui", "editor", "Editor of the prompt (Ctrl+E)", SettingKind::Text, {}, "empty: nvim, vim, vi, $VISUAL, $EDITOR, emacs -nw, nano (the first installed)", false,
                [](const cluster::Config& cf) {return cf.editor;}},
            {"ui", "image_viewer", "Image viewer (right click on a chip)", SettingKind::Text, {}, "empty: xdg-open (the viewer of the desktop)", false,
                [](const cluster::Config& cf) {return cf.imageViewer;}},
            {"ui", "image_preview", "Image preview (terminal)", SettingKind::Choice, {"blocks", "chafa"}, "blocks: the pixels as half blocks; chafa: its symbols", false,
                [](const cluster::Config& cf) {return cf.imagePreview;}},
            {"ui", "path_previews", "Images named in a question shown", SettingKind::Bool, {}, "question popup: an option (or its question) that names an image file shows it in the preview pane", false,
                [](const cluster::Config& cf) {return cf.pathPreviews ? std::string("true") : std::string("false");}},
            {"ui", "typewriter", "Answers typed as they come", SettingKind::Bool, {}, "the text appears a few characters at a time, also when the agent sends it at once", false,
                [](const cluster::Config& cf) {return cf.typewriter ? std::string("true") : std::string("false");}},
            {"ui", "typewriter_speed", "Typing speed (characters / s)", SettingKind::Int, {}, "faster by itself when a long text is behind (never more than ~1.5 s late)", false,
                [](const cluster::Config& cf) {return std::to_string(cf.typewriterSpeed);}},
        }},
        {"notify", "Notifications", {
            {"ui", "notify", "Desktop notifications", SettingKind::Bool, {}, "all of them (off: none); their face, their buttons (Allow / Deny, the options of a question, Open), one per session", false,
                [](const cluster::Config& cf) {return cf.notify ? std::string("true") : std::string("false");}},
            {"ui", "start_menu", "Start menu", SettingKind::Bool, {}, "at each start of the terminal: open the xcluster that runs, an independent instance (its own sessions "
                "and global session), restore the previous run, start new, or quit (off: the previous run is asked only when there is one)", false,
                [](const cluster::Config& cf) {return cf.startMenu ? std::string("true") : std::string("false");}},
            {"ui", "start_instance", "Start: which instance", SettingKind::Choice, {"ask", "main", "last"}, "when independent instances exist: ask which one before anything starts "
                "(the main one preselected), main (never asked), last (the one opened last); --instance <name> wins, the start menu off: never asked", false,
                [](const cluster::Config& cf) {return cf.startInstance;}},
            {"ui", "notify_when", "When", SettingKind::Choice, {"unfocused", "always"}, "unfocused: only when xcluster is not in front (its terminal / window "
                "not focused: its own popups are in front of you); always: also when it is", false,
                [](const cluster::Config& cf) {return cf.notifyWhen;}},
            {"ui", "notify_global", "The global session answers", SettingKind::Bool, {}, "^_^ the end of its answers (their first words)", false,
                [](const cluster::Config& cf) {return cf.notifyGlobal ? std::string("true") : std::string("false");}},
            {"ui", "notify_done", "A session finishes", SettingKind::Bool, {}, ">‿< the end of a turn of a sub-session (its tokens)", false,
                [](const cluster::Config& cf) {return cf.notifyDone ? std::string("true") : std::string("false");}},
            {"ui", "notify_permission", "A permission waits", SettingKind::Bool, {}, "•_• a tool waits for your yes (Allow / Deny from the notification); o_o: the safety check", false,
                [](const cluster::Config& cf) {return cf.notifyPermission ? std::string("true") : std::string("false");}},
            {"ui", "notify_question", "A question of an agent", SettingKind::Bool, {}, "•_• its options as buttons when there is one question", false,
                [](const cluster::Config& cf) {return cf.notifyQuestion ? std::string("true") : std::string("false");}},
            {"ui", "notify_error", "An error, a crash", SettingKind::Bool, {}, "o_o a turn failed, a session stopped", false,
                [](const cluster::Config& cf) {return cf.notifyError ? std::string("true") : std::string("false");}},
            {"ui", "notify_limits", "A limit close or reached", SettingKind::Bool, {}, "o_o 80 % / 95 % of the 5 h / 7 d windows; -_- reached (until its reset)", false,
                [](const cluster::Config& cf) {return cf.notifyLimits ? std::string("true") : std::string("false");}},
            {"ui", "tokens_format", "Token counts", SettingKind::Choice, {"both", "raw", "weighted"}, "the tokens of each session: both = raw (weighted / %), "
                "raw (%), weighted (%) - weighted: cache read x0.1, written x1.25 / x2; the % only on a subscription", false,
                [](const cluster::Config& cf) {return cf.tokensFormat;}},
            {"ui", "tokens_window", "Token % of", SettingKind::Choice, {"5h", "7d"}, "the % beside the token counts: of the 5 h window or of the week "
                "(the tooltip gives both); a window the account does not report now: another live one, told beside the %", false,
                [](const cluster::Config& cf) {return cf.tokensWindow;}, {}, {}, [](const cluster::Config&) {return cluster::percent_note();}},
            {"ui", "tips", "Tips", SettingKind::Bool, {}, "a tip once for a feature you never used in the last month (at most one an hour, "
                "only while you are there, in the status line)", false, [](const cluster::Config& cf) {return cf.tips ? std::string("true") : std::string("false");}},
            {"ui", "burn_rate", "Burn rate and run-out", SettingKind::Bool, {}, "the spending per hour (% of the 5 h / 7 d windows, $ on an API key) and the "
                "time a limit runs out at this pace, in the Cost panels, usage and the web page", false,
                [](const cluster::Config& cf) {return cf.burnRate ? std::string("true") : std::string("false");}},
            {"ui", "burn_minutes", "Burn rate window (minutes)", SettingKind::Int, {}, "the rate is measured on the turns of the last that many minutes (5-300)", false,
                [](const cluster::Config& cf) {return std::to_string(cf.burnMinutes);}},
            {"ui", "notify_web", "Web devices", SettingKind::Bool, {}, "•_• a device asks to connect (Allow / Allow and trust / Deny), ^_^ a device connected", false,
                [](const cluster::Config& cf) {return cf.notifyWeb ? std::string("true") : std::string("false");}},
            {"ui", "notify_tasks", "The task queue done", SettingKind::Bool, {}, ">‿< one summary when every task is over", false,
                [](const cluster::Config& cf) {return cf.notifyTasks ? std::string("true") : std::string("false");}},
            {"ui", "notify_task_each", "Each task done", SettingKind::Bool, {}, "a notification at the end of each task (task_add notify: true asks it for one)", false,
                [](const cluster::Config& cf) {return cf.notifyTaskEach ? std::string("true") : std::string("false");}},
            {"ui", "notify_reminders", "Reminders", SettingKind::Bool, {}, "•_• schedule add --notify, at its time", false,
                [](const cluster::Config& cf) {return cf.notifyReminders ? std::string("true") : std::string("false");}},
            {"ui", "notify_ready", "Something slow is ready", SettingKind::Bool, {}, "^_^ xcluster started (its global session), the speech "
                "model loaded, the map of this computer written: come back when it is there", false,
                [](const cluster::Config& cf) {return cf.notifyReady ? std::string("true") : std::string("false");}},
            {"ui", "notify_app", "Android app", SettingKind::Bool, {}, "the same notifications published to the Android app (the kinds above apply; shown when the app is not in front, "
                "each phone chooses its own kinds in its This device page; off: none sent)", false,
                [](const cluster::Config& cf) {return cf.notifyApp ? std::string("true") : std::string("false");}},
            {"ui", "notify_sound", "With a sound", SettingKind::Bool, {}, "a short sound of the desktop theme, one per kind (done, question, error, web)", false,
                [](const cluster::Config& cf) {return cf.notifySound ? std::string("true") : std::string("false");}},
        }},
        {"agent", "Agent", {
            {"agent", "provider", "Provider of every session", SettingKind::Text, {}, "the global session, every sub-session (existing, new, imported conversations): "
                "<provider>[/<model>] - claude, ollama/<model>, openai/<model>, opencode/<p>/<m>, codex; the global session needs Claude Code (its tools on the cluster, live "
                "permissions, resume): claude, anthropic-api, ollama, openrouter, deepseek, kimi, zai, minimax or your own claude one; codex, opencode, qwen can't run it "
                "(it stays on claude)", true,
                [](const cluster::Config& cf) {return cf.provider;}},
            {"agent", "permission_mode", "Permission mode", SettingKind::Choice, modes, "mode of the new sessions (empty: the default of the agent)", false,
                [](const cluster::Config& cf) {return cf.mode;}},
            {"agent", "extern_mode", "Extern mode", SettingKind::Choice, modes, "mode of the requests on files outside a session's folder (per session: /mode-extern)", false,
                [](const cluster::Config& cf) {return cf.externMode;}},
            {"agent", "effort", "Thinking effort", SettingKind::Choice, efforts, "of the new sessions (empty: the default of the agent; per session: /effort, the palette)", false,
                [](const cluster::Config& cf) {return cf.effort;}},
            {"agent", "allow_bypass", "bypassPermissions possible", SettingKind::Bool, {}, "claude launched with --allow-dangerously-skip-permissions (needed to switch to bypass)", true,
                [](const cluster::Config& cf) {return cf.allowBypass ? std::string("true") : std::string("false");}},
            {"agent", "orchestration", "Orchestration mode", SettingKind::Choice, {"compact", "hybrid", "ultra"},
                "how readily the global session splits work into sub-sessions (told to it in its system prompt; a change told to it at once): compact - the fewest tokens, "
                "medium tasks go in ONE session (one per project), it asks you before splitting; hybrid - several sub-sessions when it pays; ultra - "
                "a sub-session for each different task", false,
                [](const cluster::Config& cf) {return cf.orchestration;},
                [](const std::string& value) {
                    return value == "compact" ? std::string("one session per project, asks before splitting") : value == "ultra" ? std::string("a sub-session per task")
                        : std::string("several sub-sessions when it pays");
                }},
            {"agent", "workflow", "Workflows of the model", SettingKind::Bool, {}, "the multi-agent workflows of the model itself, when it has them (Claude Code: its Workflow tool, ultracode: "
                "dozens of agents, a lot of tokens): on - allowed and asked, it uses them on a big task; off - never (the tool taken away from it). For the sessions started from now", true,
                [](const cluster::Config& cf) {return cf.workflow ? std::string("true") : std::string("false");}},
            {"agent", "questions", "Questions of the agents", SettingKind::Choice, {"xcluster", "claude"},
                "the tool the agents ask you with (a popup in every interface): xcluster - its own MCP tool ask, as many questions and options as the sizes below allow "
                "(the popup scrolls, every option may carry a preview); claude - AskUserQuestion of Claude Code (4 questions, 2 to 4 options at most). For the sessions started from now", false,
                [](const cluster::Config& cf) {return cf.questions;},
                [](const std::string& value) {
                    return value == "claude" ? std::string("AskUserQuestion: 4 questions, 4 options at most") : std::string("the tool ask of xcluster: the sizes below");
                }},
            {"agent", "question_options", "Options of a question at most", SettingKind::Int, {}, "the options one question may offer with the tool ask of xcluster (0: no limit; "
                "past what the screen shows, the list scrolls); a bigger list is refused with the limit told to the agent", false,
                [](const cluster::Config& cf) {return std::to_string(cf.questionOptions);}},
            {"agent", "question_count", "Questions of a call at most", SettingKind::Int, {}, "the questions one call of the tool ask may hold, one category of it when "
                "the agent sorts them in categories (0: no limit)", false,
                [](const cluster::Config& cf) {return std::to_string(cf.questionCount);}},
            {"agent", "question_categories", "Categories of a call at most", SettingKind::Int, {}, "a big set of questions (a clarification, a survey): the agent may sort "
                "them in categories, a menu of them in the popup (each answered / partial / empty), the questions of each held to the size above (0: no limit)", false,
                [](const cluster::Config& cf) {return std::to_string(cf.questionCategories);}},
            {"service", "keep_awake", "Keep the computer awake", SettingKind::Choice, {"off", "working", "always"},
                "the computer does not go to sleep by itself (idle suspend; a locked screen never stops xcluster, only a suspend does): off - never; working - while a "
                "session works on a turn; always - while xcluster runs. The lid and the suspend menu still work (systemd-inhibit, idle only)", false,
                [](const cluster::Config& cf) {return cf.keepAwake;},
                [](const std::string& value) {
                    return value == "off" ? std::string("the computer sleeps as usual") : value == "always" ? std::string("no idle sleep while xcluster runs")
                        : std::string("no idle sleep while a session works");
                }},
            {"agent", "work_method", "Work method", SettingKind::Choice, {"free", "list-review", "one-task", "plan-first", "plan-verify", "tasks-verify", "custom"},
                "how the work is organised: injected, short, in the system prompt of the sub-sessions and of the global session, which splits the requests accordingly; "
                "a change told to each session at once (Agent > Tell the sessions of a change)", false,
                [](const cluster::Config& cf) {return cf.workMethod;},
                [](const std::string& value) {
                    const cluster::MethodPreset* preset = cluster::method_preset(value);
                    return preset == nullptr ? std::string() : value == "free" ? std::string("no method") : value == "custom" ? std::string("only the text below")
                        : preset->label + ": " + preset->sub;
                }},
            {"agent", "work_method_text", "Work method (free text)", SettingKind::Text, {}, "your own words, added to the preset (alone with custom): short, 400 characters at most", false,
                [](const cluster::Config& cf) {return cf.workMethodText;}},
            {"agent", "work_method_detect", "Detect the work method", SettingKind::Bool, {}, "the global session may PROPOSE a method from how you phrase your requests (a small sample of your "
                "prompts, no model): a popup you answer Allow / Deny - never applied alone", false,
                [](const cluster::Config& cf) {return cf.workMethodDetect ? std::string("true") : std::string("false");}},
            {"agent", "work_method_every", "Detection: every N sessions", SettingKind::Int, {}, "sessions started by the global session between two checks (0: only when asked)", false,
                [](const cluster::Config& cf) {return std::to_string(cf.workMethodEvery);}},
            {"agent", "change_notes", "Tell the sessions of a change", SettingKind::Choice, {"hidden", "line", "full"}, "a setting that changes what an agent does (the "
                "policy, the work method, the questions, the MCP servers, the system prompts... the Overview page lists them), changed here, in the file or by the "
                "global session: told to each session it concerns with its next prompt, or at the next step of a turn running (never to the global session for "
                "its own change); one taken at the start of an agent only (its tools, its system prompt) also starts the idle ones again once their cache is cold "
                "(Overview > Restart: all of them now). How it shows in their transcript:", false,
                [](const cluster::Config& cf) {return cf.changeNotes;},
                [](const std::string& value) {
                    return value == "line" ? std::string("one dim line: what it was told") : value == "full" ? std::string("the note itself, as the agent reads it")
                        : std::string("nothing: the agent alone sees it (Overview: every note in full)");
                }},
            {"agent", "delegate_reminder", "Global session: dispatch reminder", SettingKind::Choice, {"both", "prompt", "work", "off"}, "the global session reminded (hidden, "
                "never in its transcript) that the work of a project goes to the sub-session of that project and that it ends its turn while the answer comes back: "
                "prompt - with each prompt you send it (~100 tokens); work - once a turn, at its next step, when it does the work itself (an edit out of its folder, a "
                "build, a test, five reads or commands); both - the two", false,
                [](const cluster::Config& cf) {return cf.delegateReminder;},
                [](const std::string& value) {
                    return value == "prompt" ? std::string("with each of your prompts") : value == "work" ? std::string("when it works on a project itself")
                        : value == "off" ? std::string("never") : std::string("with each of your prompts and when it works itself");
                }},
            {"agent", "list_reminder", "Task list reminder", SettingKind::Bool, {}, "a session reminded (hidden, once a turn) to keep a task list: a turn "
                "of 15 tool calls without one, or a list with an item open not changed for 10 calls (drawn stale in the lists)", false,
                [](const cluster::Config& cf) {return cf.listReminder ? std::string("true") : std::string("false");}},
            {"agent", "code_nudge", "Code mode reminder", SettingKind::Bool, {}, "a session reminded (hidden, once a turn) at its 3rd call of xcluster's "
                "tools one by one: one code mode script for 3+ calls, a loop or a big result", false,
                [](const cluster::Config& cf) {return cf.codeNudge ? std::string("true") : std::string("false");}},
            {"agent", "relay", "Sub-sessions: turns told to the global", SettingKind::Choice, {"final", "all"}, "the turns a sub-session starts by itself (a "
                "background job or a Monitor done) told the global session: final - not the ones that end while its background still runs (told after 10 "
                "minutes if nothing follows); all - every one (a turn of the global session each)", false, [](const cluster::Config& cf) {return cf.relay;}},
            {"agent", "relay_batch", "Answers to the global: grouped (s)", SettingKind::Int, {}, "the answers for the global session that come within so many "
                "seconds go as one prompt (one turn of it for several); 0: each at once", false, [](const cluster::Config& cf) {return std::to_string(cf.relayBatch);}},
            {"agent", "compact_wait", "Compact while a long job runs", SettingKind::Bool, {}, "a sub-session whose turn ends on a background job still "
                "running, its context over half full, is compacted meanwhile: its wake-up turn re-reads less (it keeps a summary of the conversation only)",
                false, [](const cluster::Config& cf) {return cf.compactWait ? std::string("true") : std::string("false");}},
            {"agent", "poll_hint", "Advice on polling waits", SettingKind::Bool, {}, "a Bash call of a session that waits by polling (sleep over 20 s, an "
                "until / while loop around a sleep) gets one line of advice: run_in_background or one Monitor (each wake-up re-reads the whole context); once "
                "in 10 minutes per session at most. Taken at the start of a session", false, [](const cluster::Config& cf) {return cf.pollHint ? std::string("true") : std::string("false");}},
            {"agent", "rtk_hook", "rtk on the commands of the sessions", SettingKind::Bool, {}, "rtk (when installed) rewrites the commands of the sessions it "
                "compresses (git, ls, find, test runners...): their output costs fewer tokens. Not added when ~/.claude/settings.json has it already, nor in "
                "auto mode (a rewritten call is reviewed again)", false, [](const cluster::Config& cf) {return cf.rtkHook ? std::string("true") : std::string("false");}},
            {"agent", "sub_connectors", "Sub-sessions: claude.ai connectors", SettingKind::Bool, {}, "the claude.ai connectors (Gmail, Canva...) in every "
                "sub-session. Off: a sub-session has only the ones it is given (the global session at its spawn, session_connectors): their tools stay out "
                "of its context", false, [](const cluster::Config& cf) {return cf.subConnectors ? std::string("true") : std::string("false");}},
            {"agent", "lean_profile", "Sub-sessions: lean profile", SettingKind::Bool, {}, "a sub-session starts without the tools of lean_deny, and the "
                "skills made for another kind of project than its folder (C++, Python, Roblox, media...) listed by their name only: a smaller context at "
                "each turn", false, [](const cluster::Config& cf) {return cf.leanProfile ? std::string("true") : std::string("false");}},
            {"agent", "lean_deny", "Lean profile: tools taken away", SettingKind::List, {}, "the tools a sub-session never gets, comma separated", false,
                [](const cluster::Config& cf) {
                    std::string out;
                    for (const std::string& tool: cf.leanDeny)
                        out += (out.empty() ? "" : ", ") + tool;
                    return out;
                }},
            {"agent", "sub_read", "Sub-sessions: see their tasks", SettingKind::Bool, {}, "a sub-session lists its own tasks and schedules (MCP task_list, "
                "schedule_list: the ones it made; never the others). Off: it has no such tool", false, [](const cluster::Config& cf) {return cf.subRead ? std::string("true") : std::string("false");}},
            {"agent", "sub_tasks", "Sub-sessions: queue tasks", SettingKind::Bool, {}, "a sub-session queues tasks for itself or another session (MCP "
                "task_add, task_cancel, task_act on its own tasks)", false, [](const cluster::Config& cf) {return cf.subTasks ? std::string("true") : std::string("false");}},
            {"agent", "sub_schedules", "Sub-sessions: create schedules", SettingKind::Bool, {}, "a sub-session schedules prompts, notifications or tasks "
                "(MCP schedule_add, schedule_edit): off by default - a repeated schedule runs by itself, long after", false, [](const cluster::Config& cf) {return cf.subSchedules ? std::string("true") : std::string("false");}},
            {"agent", "sub_spawn", "Sub-sessions: tasks that start sessions", SettingKind::Bool, {}, "a task or a schedule of a sub-session may start "
                "sessions of its own (each costs tokens): off by default", false, [](const cluster::Config& cf) {return cf.subSpawn ? std::string("true") : std::string("false");}},
            {"agent", "global_pin", "Global session can pin", SettingKind::Bool, {}, "the global session may pin a message or a display block at the bottom of the view of "
                "any session (MCP session_pin, session_unpin); you can always pin by hand (right click, Ctrl+K: Pin / Unpin)", false,
                [](const cluster::Config& cf) {return cf.pinGlobal ? std::string("true") : std::string("false");}},
            {"agent", "taxonomy_edit", "Global session can edit the taxonomy", SettingKind::Bool, {}, "the global session may set the parent of a category / tag, rename, delete "
                "and merge them (MCP taxonomy), which moves the sessions in the graph and the grouped list; you can always edit it by hand (graph, palette, `xcluster taxonomy`)", false,
                [](const cluster::Config& cf) {return cf.taxonomyEdit ? std::string("true") : std::string("false");}},
            {"agent", "sub_pin", "Sub-sessions can pin", SettingKind::Bool, {}, "a sub-session may pin an item on its own view (a task list, a form you keep seeing); "
                "never on another session", false, [](const cluster::Config& cf) {return cf.subPin ? std::string("true") : std::string("false");}},
            {"agent", "sub_spawn_cap", "Sub-sessions: sessions started at most", SettingKind::Int, {}, "the sessions of its tasks / schedules a sub-session "
                "may have waiting or open at once (past it a new one is refused); the global session has no cap", false,
                [](const cluster::Config& cf) {return std::to_string(cf.subSpawnCap);}},
            {"agent", "extra_args", "Extra arguments (claude)", SettingKind::List, {}, "added to every claude session, comma separated", true,
                [](const cluster::Config& cf) {return join_(cf.extraArgs);}},
        }},
        {"commands", "Commands", {}},
        {"global", "Global session", {
            {"global", "enabled", "Enabled", SettingKind::Bool, {}, "the session that manages the others (MCP)", true,
                [](const cluster::Config& cf) {return cf.globalEnabled ? std::string("true") : std::string("false");}},
            {"global", "model", "Model", SettingKind::Text, {}, "empty: the default model of the provider ([agent] provider)", true,
                [](const cluster::Config& cf) {return cf.globalModel;}},
            {"global", "permission_mode", "Permission mode", SettingKind::Choice, modes, "applied at every start (bypassPermissions: it never asks)", true,
                [](const cluster::Config& cf) {return cf.globalMode;}},
            {"global", "effort", "Thinking effort", SettingKind::Choice, efforts, "applied at every start (empty: its own, /effort, else the one of [agent])", true,
                [](const cluster::Config& cf) {return cf.globalEffort;}},
            {"global", "cwd", "Folder", SettingKind::Text, {}, "working folder of the global session", true,
                [](const cluster::Config& cf) {return cf.globalCwd;}},
            {"global", "prompt", "System prompt file", SettingKind::Text, {}, "its own system prompt, added to CLAUDE.md", true,
                [](const cluster::Config& cf) {return cf.globalPrompt;}},
            {"global", "leads", "Sub-globals", SettingKind::Choice, {"ask", "auto", "off"}, "a lead session per category that drives its sessions and reports to the "
                "global session (lead_spawn): ask (the global session proposes, you decide each one), auto (started without asking, within the maximum), off (never)", false,
                [](const cluster::Config& cf) {return cf.globalLeads;}},
            {"global", "max_leads", "Sub-globals at most", SettingKind::Int, {}, "sub-globals alive at once at most (1..20)", false,
                [](const cluster::Config& cf) {return std::to_string(cf.maxLeads);}},
            {"global", "remote_name", "Remote Control name", SettingKind::Text, {}, "name of the Remote Control session", false,
                [](const cluster::Config& cf) {return cf.remoteName;}},
            {"global", "edit_prompt", "System prompt (edit)", SettingKind::Action, {},
                "opens it in the editor ([ui] editor, else nvim, vim, vi, $VISUAL, $EDITOR...); saved: the global session restarted on the same conversation", false,
                [](const cluster::Config& cf) {return cluster::short_path(cluster::expand_home(cf.globalPrompt).string());}},
            {"global", "machine_sync", "Map of this computer (sync)", SettingKind::Action, {},
                "scans again what the global session knows of this computer (asks first): OS, user, shell aliases, tools, git repositories", false,
                [](const cluster::Config&) {
                    const std::string age = cluster::machine_age();
                    return age.empty() ? std::string("never: Enter to scan") : "last " + age;
                }},
        }},
        {"sessions", "Sessions", {
            {"sessions", "auto_label", "Labels at the start", SettingKind::Bool, {}, "a session started without labels gets a category from the words of "
                "its prompt (bugfix, docs, feature, refactor, tests, research, ops) and its folder as tag; no model, changed any time", false,
                [](const cluster::Config& cf) {return cf.autoLabel ? std::string("true") : std::string("false");}},
            {"sessions", "label_hints", "Point out unlabelled sessions", SettingKind::Bool, {}, "the session lists and spawns of the global session say "
                "which sessions have no category / tag yet (it labels them with session_describe)", false,
                [](const cluster::Config& cf) {return cf.labelHints ? std::string("true") : std::string("false");}},
            {"sessions", "describe", "Short descriptions", SettingKind::Choice, {"model", "prompt", "off"}, "a few words under the name of each session (the trash too), "
                "to find it again: model: the title Claude Code made, else written by a model (Model of the descriptions; its own process, nothing kept) after its 1st, "
                "3rd, 9th... turn; prompt: its first prompt; off: none written (the ones given kept)", false,
                [](const cluster::Config& cf) {return cf.describe;}},
            {"sessions", "describe_model", "Model of the descriptions", SettingKind::Text, {}, "<provider>/<model> writing them, any provider (claude, "
                "codex / OpenAI, opencode, qwen, a local one: ollama/llama3.2...), or a model alone (sonnet, claude-sonnet-5-6: Anthropic; another: the "
                "provider of the session); empty: the provider of each session (haiku for Anthropic); session: the model of the session", false,
                [](const cluster::Config& cf) {return cf.describeModel;}},
            {"sessions", "chat_model", "Model of the chat about a question", SettingKind::Text, {}, "the chat about a question (Alt+C, Chat about this): one call "
                "per message with the questions, the last messages of the session and the chat, never the whole conversation (no fork, no resume); empty: a "
                "small model (haiku for Anthropic, else the model of the session); session: the model of the session; else <provider>/<model>, any provider "
                "(a local one: ollama/llama3.2...), or a model alone (sonnet, claude-sonnet-5-6: Anthropic; another: the provider of the session)", false,
                [](const cluster::Config& cf) {return cf.chatModel;}},
            {"helper", "model", "Model of the helper chat (?)", SettingKind::Text, {}, "the helper chat (a prompt starting with ?, Alt+C): a read only model "
                "beside the sessions that reads anything of xcluster and answers critically; empty: the model of the chat about a question "
                "(chat_model above); else <provider>/<model> or a model alone (sonnet). The same one rewrites a prompt asked to be improved (Alt+I)", false,
                [](const cluster::Config& cf) {return cf.helperModel;}},
            {"sessions", "trash_days", "Trash kept (days)", SettingKind::Int, {}, "a closed session stays restorable this long", false,
                [](const cluster::Config& cf) {return std::to_string(cf.trashDays);}},
            {"sessions", "max_parallel", "Parallel sessions", SettingKind::Int, {}, "sub-sessions working at the same time: past it, the tasks (task_add, the "
                "groups of the global session) wait in the task queue and are sent as soon as a place is free", false,
                [](const cluster::Config& cf) {return std::to_string(cf.maxParallel);}},
            {"sessions", "queue_protect", "Protect queued prompts of others", SettingKind::Bool, {}, "a queued prompt you did not type (the global session, another "
                "session, a task, a schedule, a form...) is never taken back from the prompt line (↑, Esc): only yours are; F8 or a click still sends any of them now",
                false, [](const cluster::Config& cf) {return std::string(cf.queueProtect ? "true" : "false");}},
            {"sessions", "queue_given", "Queued prompts", SettingKind::Choice, {"auto", "one", "step", "end"}, "a prompt typed while the turn runs (Claude Code sessions): "
                "given to claude while one of its tools runs (0.8 s after it was typed at the soonest), taken at its next step, the request after the tool; "
                "editable (Esc, ↑) or sent now (F8) until then, given it can no longer be taken back; a turn that only writes: sent at its end\n"
                "• auto (default): every prompt waiting at once when they go together (from the same one, 2000 characters at most, its context under "
                "70 %, no compaction running), else one a step\n"
                "• one: one a step - the next given once claude took the previous one\n"
                "• step: every prompt waiting at once, like the queue of Claude Code\n"
                "• end: held here until the end of the turn, then one turn each - editable, cancelled (Esc, ↑) or sent now (F8: the turn interrupted) until then", false,
                [](const cluster::Config& cf) {return cf.queueGiven;}},
            {"sessions", "history_limit", "Prompt history (prompts)", SettingKind::Int, {}, "the prompts kept for ↑ / Ctrl+R (history.jsonl): the oldest "
                "dropped beyond it; 0: all", false, [](const cluster::Config& cf) {return std::to_string(cf.historyLimit);}},
            {"sessions", "transcript_limit_mb", "Transcript size (MB)", SettingKind::Int, {}, "each conversation kept here (logs/<session>.jsonl, the "
                "pictures and display blocks in it): its oldest entries dropped beyond this size (the conversation of the agent itself untouched); 0: no "
                "limit", false, [](const cluster::Config& cf) {return std::to_string(cf.transcriptLimitMb);}},
            {"sessions", "memory_mb", "Transcript in memory (MB)", SettingKind::Int, {}, "each conversation shown: its newest entries kept in memory within "
                "this size (1 to 1024; its last 60 kept past it while under 8 MB); scrolled to its top or too short to fill its view, the older ones "
                "are read again from its log, up to its very start", false,
                [](const cluster::Config& cf) {return std::to_string(cf.memoryMb);}},
            {"sessions", "memory_total_mb", "Transcripts in memory, all (MB)", SettingKind::Int, {}, "every conversation in memory together: past this size, the "
                "oldest entries of each are dropped from memory (still in their log, read again on demand)", false,
                [](const cluster::Config& cf) {return std::to_string(cf.memoryTotalMb);}},
            {"sessions", "memory_entries", "Transcript in memory (entries)", SettingKind::Int, {}, "also at most this number of entries in memory per "
                "conversation; 0: off (the size only, the default)", false, [](const cluster::Config& cf) {return std::to_string(cf.memoryEntries);}},
            {"sessions", "session_policy", "Session policy", SettingKind::Choice, {"parent-child-strict", "parent-child", "siblings", "all-levels", "cross-tree"},
                "which session may act on which other one (send, read, spawn, close, its model, mode, tasks, pins...: the MCP tools and the xcluster CLI run in "
                "a session's shell; you are never limited). Each global session and the sessions under it make a tree; the strictest first, each level adds "
                "to the one before:\n• parent-child-strict: a parent on its own children; a child answers its parent (a message received, its reports) but "
                "never writes to it first\n• parent-child: the same, a child may write to its parent (the default)\n• siblings: also the sessions of the same "
                "depth in the same tree (cousins too)\n• all-levels: any session of the same tree\n• cross-tree: between the trees too (the globals included)",
                false, [](const cluster::Config& cf) {return cf.sessionPolicy;}},
            {"sessions", "annex_to_global", "Annex sessions reach", SettingKind::Choice, {"none", "globals", "sub-globals"}, "what an annex session (outside "
                "every tree: made in an interface, the neutral one) may act on\n• none: no other session (the default)\n• globals: the global sessions\n"
                "• sub-globals: the global and the sub-global sessions", false, [](const cluster::Config& cf) {return cf.annexToGlobal;}},
            {"sessions", "keep_warm", "Keep warm (auto wake-up)", SettingKind::Choice, {"off", "chosen", "all", "background"}, "an idle session woken up a little before its "
                "prompt cache expires, so its context is never unloaded (the next prompt fast and cheap): a tiny turn (the agent answers ok) costing a "
                "cache read.\n• off: never (the default)\n• chosen: the sessions marked (/keepwarm, the palette: Keep this session warm)\n• all: every "
                "session\n• background: only a session waiting on its background (shells / agents running: a long compilation), so its context is not "
                "unloaded then loaded again when they end\nThe sessions kept warm show ♨", false, [](const cluster::Config& cf) {return cf.keepWarm;}},
            {"sessions", "keep_warm_ttl", "Keep warm: cache life (min)", SettingKind::Choice, {"5", "60", "auto"}, "how long the prompt cache of the agent "
                "lives, the wake-ups following it (shown while keep warm is on)\n• 5: about 14 wake-ups an hour, safe with any cache (the default)\n• 60: 1 an "
                "hour, needs the 1 h cache (a subscription); in usage overage the cache falls back to 5 min, the wake-up then comes too late and costs a "
                "cold reload\n• auto: the cache each session's turns really write (their usage: ephemeral_5m / ephemeral_1h tokens), 5 until seen", false,
                [](const cluster::Config& cf) {return cf.keepWarmTtl == 0 ? std::string("auto") : std::to_string(cf.keepWarmTtl);}},
            {"sessions", "keep_warm_margin", "Keep warm: margin (s)", SettingKind::Int, {}, "the wake-up this long before the cache expires (16 to 600 s: checked every 10 s; "
                "45: room for a slow start)", false, [](const cluster::Config& cf) {return std::to_string(cf.keepWarmMargin);}},
            {"sessions", "keep_warm_hours", "Keep warm: for (hours)", SettingKind::Int, {}, "kept warm so long after its last real use (a prompt, a take-back, /keepwarm), then "
                "left to cool, its ♨ gone (0: never stops)", false, [](const cluster::Config& cf) {return std::to_string(cf.keepWarmHours);}},
            {"sessions", "task_queue", "Task queue", SettingKind::Int, {}, "tasks waiting for a free place, at most (a new one past it is refused)", false,
                [](const cluster::Config& cf) {return std::to_string(cf.taskQueue);}},
            {"sessions", "task_result_chars", "Task result size", SettingKind::Int, {}, "the answer kept in a task (its result, chained into the prompt of the "
                "next one with {{tN.result}}): its first characters, at most", false, [](const cluster::Config& cf) {return std::to_string(cf.taskResultChars);}},
            {"sessions", "budget_usd", "Budget per session (USD)", SettingKind::Float, {}, "0: none; reached: the session refuses new prompts", false,
                [](const cluster::Config& cf) {return number_(cf.budget);}},
            {"sessions", "questions_to_global", "Questions on the global session", SettingKind::Bool, {}, "a question of the agent of a "
                "sub-session (AskUserQuestion) shown on the global session, its own one greyed while it waits; answered with the keys, the mouse "
                "or the voice (a number or an option, valide / suivant, retour, autre <answer>, annule); off: on its own session only", false,
                [](const cluster::Config& cf) {return cf.questionsToGlobal ? std::string("true") : std::string("false");}},
            {"sessions", "global_answers", "Global session answers questions", SettingKind::Bool, {}, "the global session is told the questions "
                "of the sub-sessions and may choose their answer (MCP session_allow answers) when it knows what you want; you can answer first", false,
                [](const cluster::Config& cf) {return cf.globalAnswers ? std::string("true") : std::string("false");}},
            {"sessions", "bypass_to_global", "Bypass / auto: global decides", SettingKind::Bool, {}, "a sub-session that never asks you (bypassPermissions, auto, dontAsk) still asks for "
                "some commands (the safety check of Claude Code: a removal it cannot resolve...): the global session decides them (it asks you when "
                "unsure); off: you answer them. In the other modes such a command is asked to you (auto mode: after the check stopped it)", false,
                [](const cluster::Config& cf) {return cf.bypassToGlobal ? std::string("true") : std::string("false");}},
            {"sessions", "global_fork", "Global session can fork", SettingKind::Bool, {}, "the global session may copy a sub-session of Claude Code "
                "(MCP session_fork: its conversation so far, each one goes on apart) to give a new one its context; you can always (palette, fork)", false,
                [](const cluster::Config& cf) {return cf.globalFork ? std::string("true") : std::string("false");}},
            {"sessions", "global_edit", "Global session can edit", SettingKind::Bool, {}, "the global session may rewrite the conversation of a sub-session "
                "of Claude Code (MCP session_edit: texts replaced, messages deleted, its end cut; a new conversation, the old one kept)", false,
                [](const cluster::Config& cf) {return cf.globalEdit ? std::string("true") : std::string("false");}},
            {"sessions", "archive_one_shot", "Archive one-shot sessions", SettingKind::Bool, {}, "a session the global session started for ONE task "
                "(session_spawn one_shot) is closed to the trash (restorable) once its answer is relayed; kept when you typed in it, look at it or it waits for you. "
                "Off: the flag is ignored", false, [](const cluster::Config& cf) {return cf.archiveOneShot ? std::string("true") : std::string("false");}},
            {"sessions", "rewrite_global_prompt", "Global session can rewrite its own system prompt", SettingKind::Bool, {}, "the global session may rewrite "
                "its own system prompt (MCP config_write global_prompt): what it obeys at every start, it is started again on it. Off: it asks you (Ctrl+K: edit the system prompt)",
                false, [](const cluster::Config& cf) {return cf.globalPromptWrite ? std::string("true") : std::string("false");}},
            {"sessions", "rewrite_sessions_prompt", "Global session can rewrite the system prompt of the sub-sessions", SettingKind::Bool, {}, "the global session may "
                "rewrite the system prompt of the sub-sessions (MCP config_write sessions_prompt): each one is told to read it again, and starts again on it once idle. Off: it asks you (Ctrl+K: edit the system prompt)",
                false, [](const cluster::Config& cf) {return cf.sessionsPromptWrite ? std::string("true") : std::string("false");}},
            {"sessions", "prompt", "System prompt file", SettingKind::Text, {}, "system prompt of every sub-session (claude driver), added to CLAUDE.md; empty file: none", false,
                [](const cluster::Config& cf) {return cf.sessionsPrompt;}},
            {"sessions", "edit_sessions_prompt", "System prompt (edit)", SettingKind::Action, {},
                "opens it in the editor ([ui] editor, else nvim, vim, vi, $VISUAL, $EDITOR...); each sub-session is told to read it again, and starts again on it once idle",
                false,
                [](const cluster::Config& cf) {return cluster::short_path(cluster::expand_home(cf.sessionsPrompt).string());}},
        }},
        {"compaction", "Compaction, by type of session", compaction_()},
        {"voice", "Voice", {
            {"voice", "enabled", "Enabled", SettingKind::Bool, {}, "voice of the global session (voice-listen / voice-say)", true,
                [](const cluster::Config& cf) {return cf.voice.enabled ? std::string("true") : std::string("false");}},
            {"voice", "mode", "Listening", SettingKind::Choice, {"push", "auto", "wake"}, "push-to-talk key, always, or after the wake phrase", true,
                [](const cluster::Config& cf) {return cf.voice.mode;}},
            {"voice", "source", "Microphone", SettingKind::Text, {}, "PulseAudio / PipeWire source of the wake phrase heard while xcluster is closed "
                "(Services > Service), empty: the default one", false,
                [](const cluster::Config& cf) {return cf.service.source;}},
            {"voice", "wake_word", "Wake phrase", SettingKind::Text, {}, "wake mode, variants separated by commas (ok claude, okay claude)", false,
                [](const cluster::Config& cf) {return cf.voice.wakeWord;}},
            {"voice", "wake_seconds", "Armed (seconds)", SettingKind::Int, {}, "the phrase alone: the next sentence within this time is the command", false,
                [](const cluster::Config& cf) {return std::to_string(cf.voice.wakeSeconds);}},
            {"voice", "wake_reply", "Spoken when armed", SettingKind::Text, {}, "ex: Oui ? (empty: silent)", false,
                [](const cluster::Config& cf) {return cf.voice.wakeReply;}},
            {"voice", "only_me", "Only my voice", SettingKind::Bool, {}, "voice-listen --only-me (needs voice-enroll)", true,
                [](const cluster::Config& cf) {return cf.voice.onlyMe ? std::string("true") : std::string("false");}},
            {"voice", "confirm_seconds", "Confirmation (seconds)", SettingKind::Int, {}, "the transcription is shown this long before it is sent", false,
                [](const cluster::Config& cf) {return std::to_string(cf.voice.confirmSeconds);}},
            {"voice", "speak", "Spoken answers", SettingKind::Bool, {}, "short summary of the answers of the global session", false,
                [](const cluster::Config& cf) {return cf.voice.speak ? std::string("true") : std::string("false");}},
            {"voice", "summary_chars", "Summary length", SettingKind::Int, {}, "characters of the spoken summary", false,
                [](const cluster::Config& cf) {return std::to_string(cf.voice.summaryChars);}},
            {"voice", "say_engine", "Speech engine", SettingKind::Choice, {"piper", "kokoro", "elevenlabs", "cartesia"},
                "text to speech of the answers (←→: what each one handles); an engine failing (no key, quota, model missing): Piper", false,
                [](const cluster::Config& cf) {return cf.voice.sayEngine;}},
            {"voice", "say_voices", "Voices of the engine", SettingKind::Text, {},
                "its voice per language: fr=ff_siwis, en=bf_emma (voice-tts --list <engine>); another engine for a language: "
                "es=kokoro:ef_dora; a language missing: the default voice of the engine", false,
                [](const cluster::Config& cf) {return cf.voice.sayVoices;}},
            {"voice", "voice_fr", "French voice (Piper)", SettingKind::Text, {}, "Piper voice of the French answers (engine piper, the fallback of the others)", false,
                [](const cluster::Config& cf) {return cf.voice.voiceFr;}},
            {"voice", "voice_en", "English voice (Piper)", SettingKind::Text, {}, "Piper voice of the English answers (engine piper, the fallback of the others)", false,
                [](const cluster::Config& cf) {return cf.voice.voiceEn;}},
            {"voice", "listen_command", "Listen command", SettingKind::Text, {}, "speech to text (one JSON per sentence)", true,
                [](const cluster::Config& cf) {return cf.voice.listenCommand;}},
            {"voice", "say_command", "Say command", SettingKind::Text, {}, "text to speech", false,
                [](const cluster::Config& cf) {return cf.voice.sayCommand;}},
            {"voice", "listen_model", "Speech recognition", SettingKind::Choice, {"", "parakeet", "whisper", "kroko-fr", "groq", "deepgram"},
                "speech to text (←→: what each one handles): local models, or the free-tier APIs groq / deepgram (their key: "
                "xcluster auth login groq); an API failing: the local model", false,
                [](const cluster::Config& cf) {return cf.voice.listenModel;}},
            {"voice", "listen_language", "Language spoken", SettingKind::Text, {}, "for whisper / groq / deepgram: fr, en...; empty: found by the model (deepgram: multi, languages mixed)", false,
                [](const cluster::Config& cf) {return cf.voice.listenLanguage;}},
            {"voice", "end_silence", "End of a sentence (seconds)", SettingKind::Float, {}, "the silence that ends a sentence (0: 1.0); a short pause goes on the same one", false,
                [](const cluster::Config& cf) {return number_(cf.voice.endSilence);}},
            {"voice", "words", "Voice words file", SettingKind::Text, {}, "the cancel / send words said alone while a transcription waits; empty: voice-words.txt", false,
                [](const cluster::Config& cf) {return cf.voice.words;}},
            {"voice", "edit_words", "Voice words (edit)", SettingKind::Action, {}, "opens it in the editor: one word per line under [cancel] / [send]", false,
                [](const cluster::Config& cf) {return cluster::short_path(cluster::voice_words_path(cf.voice.words).string());}},
            {"voice", "vocabulary", "Vocabulary file", SettingKind::Text, {}, "proper names written back in what is heard (+ sessions, projects, your names); empty: vocabulary.txt of the config folder", false,
                [](const cluster::Config& cf) {return cf.voice.vocabulary;}},
            {"voice", "edit_vocabulary", "Vocabulary (edit)", SettingKind::Action, {}, "opens it in the editor: one name per line, \"name = how it is heard, ...\"", false,
                [](const cluster::Config& cf) {return cluster::short_path(cluster::vocabulary_path(cf.voice.vocabulary).string());}},
        }},
        {"user", "User", {
            {"user", "nickname", "Nickname", SettingKind::Text, {}, "how the global session calls you", false,
                [](const cluster::Config& cf) {return cf.user.nickname;}},
            {"user", "email", "Contact email", SettingKind::Text, {}, "for commits, messages the global session writes for you", false,
                [](const cluster::Config& cf) {return cf.user.email;}},
            {"user", "editor", "Main editor", SettingKind::Text, {}, "nvim, vim, code... (Ctrl+E too when [ui] editor is empty)", false,
                [](const cluster::Config& cf) {return cf.user.editor;}},
            {"user", "language", "Language of the answers", SettingKind::Choice, {"", "fr", "en"}, "empty: the one of each message", false,
                [](const cluster::Config& cf) {return cf.user.language;}},
            {"user", "notes", "Notes", SettingKind::Text, {}, "anything the global session should know about you", false,
                [](const cluster::Config& cf) {return cf.user.notes;}},
            {"ui", "machine_days", "Map: sync proposed after (days)", SettingKind::Int, {}, "the map of this computer older: a sync proposed at start (0: never)", false,
                [](const cluster::Config& cf) {return std::to_string(cf.machineDays);}},
        }},
        {"web", "Web", {
            {"web", "enabled", "Open the web access at start", SettingKind::Bool, {}, "a browser or the app of a phone / another computer drives xcluster.\n"
                "• who: the devices of this network (same LAN); beyond it: Beyond the LAN\n"
                "• how: the address and the 6-digit code shown at the top (a click copies the code), then your yes here (a popup)\n"
                "• several at once; trusted: no code next time; banned: refused (devices › at the top, the palette: Web devices)\n"
                "• opened / closed live: the palette, Web access", false,
                [](const cluster::Config& cf) {return cf.web.enabled ? std::string("true") : std::string("false");}},
            {"web", "approve", "Approve each new device", SettingKind::Bool, {}, "after its code, a new device waits for your yes here.\n"
                "• a popup: its name, its address, its browser; allow, allow and trust, deny\n"
                "• off: the code is enough on the LAN (from outside the LAN: always asked)", false,
                [](const cluster::Config& cf) {return cf.web.approve ? std::string("true") : std::string("false");}},
            {"web", "port", "Port", SettingKind::Int, {}, "the address shown: https://<this computer on the LAN>:<port>", false,
                [](const cluster::Config& cf) {return std::to_string(cf.web.port);}},
            {"web", "remote_port", "Port outside", SettingKind::Int, {}, "router: the port opened on the router (0: the same as here)", false,
                [](const cluster::Config& cf) {return std::to_string(cf.web.remotePort);}},
            {"web", "supervisor_port", "Supervisor port", SettingKind::Int, {}, "the web access of the supervisor (xcluster --supervisor, w): every "
                "xcluster of this computer at a glance in the page and the app, its own code and devices", true,
                [](const cluster::Config& cf) {return std::to_string(cf.web.supervisorPort);}},
            {"web", "tty_port", "Terminal page port", SettingKind::Int, {}, "the terminal interface of xcluster in a browser (its own port, the same code and "
                "approval): a real terminal of this computer, its keys, its mouse; the browser only (never the app); 0: off", false,
                [](const cluster::Config& cf) {return std::to_string(cf.web.ttyPort);}},
            {"web", "tty_remote_port", "Terminal page port outside", SettingKind::Int, {}, "router: the port opened outside for the terminal page (0: the same)", false,
                [](const cluster::Config& cf) {return std::to_string(cf.web.ttyRemotePort);}},
            {"web", "discovery", "Found by the app", SettingKind::Bool, {}, "the app searching this network finds this computer by itself (its setup page: "
                "Search this network; its address changed: found again).\n"
                "• while the web access is open: an answer on UDP 8789 to the devices of this network only\n"
                "• told: its name, its port, the fingerprint of its authority - never its code (still asked, then your yes)\n"
                "• off: the address typed in the app", false,
                [](const cluster::Config& cf) {return cf.web.discovery ? std::string("true") : std::string("false");}},
            {"web", "app", "The Android app", SettingKind::Bool, {}, "the Android app of this computer built here at each new version, in the background "
                "(the Android SDK and a JDK found: xcluster app tells what is missing).\n"
                "• the web page offers it to a phone (/app.apk), xcluster app install puts it on a phone plugged in (adb)\n"
                "• its own signing key (~/.config/xcluster/android): the updates need the same one\n"
                "• off: built only by xcluster app build", false,
                [](const cluster::Config& cf) {return cf.web.app ? std::string("true") : std::string("false");}},
            {"web", "remote", "Beyond the LAN", SettingKind::Choice, {"off", "tailscale", "router"}, "the page reached away from home (the app goes there by itself when the LAN is not reached), encrypted end to end.\n"
                "tailscale (recommended: nothing open to the Internet)\n"
                "  1. install Tailscale here and on the phone, log in both with the same account\n"
                "  2. choose tailscale here: the address shown at the top becomes its tailnet one\n"
                "router (open to the Internet)\n"
                "  1. choose router: the port is opened on the router by UPnP (upnpc), else forward it yourself (TCP, Port outside → Port)\n"
                "  2. a changing public address: a dynamic DNS name in Name from outside\n"
                "Always from outside: each new device approved here, 5 wrong codes block its address 15 min, the bans apply", false,
                [](const cluster::Config& cf) {return cf.web.remote;}},
            {"web", "remote_host", "Name from outside", SettingKind::Text, {}, "router: a dynamic DNS name pointing at your router (duckdns, no-ip...).\n"
                "• empty: its public address\n• put in the certificate (the browser checks it)", false,
                [](const cluster::Config& cf) {return cf.web.remoteHost;}},
            {"web", "shell", "Shell from the page", SettingKind::Bool, {}, "!command (and :r !command) typed in the web page or the app run on this computer.\n"
                "• in the folder of the session, like in the terminal\n"
                "• off (default): refused there - on, every device connected gets a shell of this computer, from outside the LAN too", false,
                [](const cluster::Config& cf) {return cf.web.shell ? std::string("true") : std::string("false");}},
            {"web", "settings", "Settings from the page", SettingKind::List, {}, "the sections of the settings a device of the web page (the app) may change; "
                "empty (default): none, the settings read only there (This device stays its own).\n"
                "• sections: ui, notify, agent, commands, global, sessions, voice, user, service, web, mcp, services (the actions of the Services tab: "
                "start / stop, open / close, restart...)\n• all: every one (web itself: never this option from the page)", false,
                [](const cluster::Config& cf) {
                    std::string out;
                    for (const std::string& s: cf.web.settings)
                        out += (out.empty() ? "" : ", ") + s;
                    return out;
                }},
            {"web", "https", "HTTPS", SettingKind::Bool, {}, "TLS with a certificate of its own, made once.\n"
                "• the conversation and the code encrypted, the microphone of the page allowed\n"
                "• the browser asks to accept it the first time (or: the palette, Web access: trust its certificate)\n"
                "• off: plain http, no microphone", false,
                [](const cluster::Config& cf) {return cf.web.https ? std::string("true") : std::string("false");}},
        }},
        {"attachments", "Attachments", {
            {"attachments", "enabled", "Attachments", SettingKind::Bool, {}, "files, images and photos attached to a prompt (the paperclip, a drop, a paste; the app: the camera)", false,
                [](const cluster::Config& cf) {return cf.attach.enabled ? std::string("true") : std::string("false");}},
            {"attachments", "max_mb", "Largest file (MB)", SettingKind::Int, {}, "a bigger file is refused", false,
                [](const cluster::Config& cf) {return std::to_string(cf.attach.maxMb);}},
            {"attachments", "max_files", "Files per prompt", SettingKind::Int, {}, "at most this many attached to one prompt", false,
                [](const cluster::Config& cf) {return std::to_string(cf.attach.maxFiles);}},
            {"attachments", "keep", "Kept per session", SettingKind::Int, {}, "the oldest attachments of a session go past this many (0: all kept); all of them go when the session is deleted", false,
                [](const cluster::Config& cf) {return std::to_string(cf.attach.keep);}},
            {"attachments", "max_pixels", "Downscale images above (px)", SettingKind::Int, {}, "a photo larger than this side is reduced before it is stored and sent (0: as it is); needs ImageMagick (magick)", false,
                [](const cluster::Config& cf) {return std::to_string(cf.attach.maxPixels);}},
            {"attachments", "strip_exif", "Strip the EXIF of images", SettingKind::Bool, {}, "photos re-encoded without their metadata (GPS position, camera, date); needs ImageMagick (magick)", false,
                [](const cluster::Config& cf) {return cf.attach.stripExif ? std::string("true") : std::string("false");}},
            {"attachments", "dir", "Stored in", SettingKind::Text, {}, "the folder of the attachments, one folder per session (empty: <data>/attachments)", false,
                [](const cluster::Config& cf) {return cf.attach.dir;}},
            {"attachments", "link", "Allow link mode", SettingKind::Bool, {}, "a file of this computer linked by its path, nothing copied (window, terminal, a page opened on this computer); "
                "a phone or another computer always uploads", false,
                [](const cluster::Config& cf) {return cf.attach.link ? std::string("true") : std::string("false");}},
            {"attachments", "global", "The global session may attach", SettingKind::Bool, {}, "it may attach a local file to a prompt it sends (MCP session_send attachments): "
                "the project folder of the session and the home of the user only (no hidden folder of the home, nothing of xcluster itself)", false,
                [](const cluster::Config& cf) {return cf.attach.globalAttach ? std::string("true") : std::string("false");}},
            {"attachments", "global_max", "Files per prompt of the global session", SettingKind::Int, {}, "at most this many", false,
                [](const cluster::Config& cf) {return std::to_string(cf.attach.globalMax);}},
        }},
        {"mcp", "MCP", {
            {"mcp", "servers", "Custom MCP servers", SettingKind::List, {}, "more tools for the global session (MCP servers), comma separated.\n"
                "• a local program: name: command args (stdio; env VAR=value command... for its variables)\n"
                "  e.g. files: npx -y @modelcontextprotocol/server-filesystem ~/notes\n"
                "• a site: name: https://url (HTTP)\n"
                "• its tools: mcp__<name>__*, on / off one by one in this MCP page\n"
                "Applied at the next start of the global session", true,
                [](const cluster::Config& cf) {return join_(cf.mcpServers);}},
            {"mcp", "shared", "Shared connectors", SettingKind::Choice, {"off", "custom", "all"}, "the MCP servers given to the sub-sessions of every "
                "agent too (Claude Code, codex, opencode, qwen), at their next start:\n"
                "• off: the global session only\n"
                "• custom: the custom servers above\n"
                "• all: those and xcluster's own server (the tools of the sub-sessions: report_status, ask, review_request...)", true,
                [](const cluster::Config& cf) {return cf.mcpShared;}},
            {"mcp", "code_mode", "Code mode (xcluster's tools)", SettingKind::Choice, {"auto", "on", "off"}, "one Python script calls the tools (execute: "
                "xc(\"tool\", ...), call(server, tool, ...), pmap) and only what it prints comes back to the global session.\n"
                "• on: a few tools stay direct (learned from use), every other one through execute and search_tools\n"
                "• off: every tool direct, no execute\n"
                "• auto: learned - turned on when its turns make 3+ calls or get big answers, off again when its scripts save too little\n"
                "Only when the global session runs in bypassPermissions (a script runs with your rights, like its shell). Applied at once: "
                "its tool list refreshed, the switch told to it", false,
                [](const cluster::Config& cf) {return cf.mcpCodeMode;}},
            {"mcp", "code_external", "Custom servers through code", SettingKind::Bool, {}, "the custom servers reached by execute scripts "
                "(call(\"name\", \"tool\", ...)): their tools out of its list, started only when a script uses them; not the ones of Direct "
                "servers, nor one whose scripts made single small calls (learned); applied at the next start of the global session", false,
                [](const cluster::Config& cf) {return cf.mcpCodeExternal ? std::string("true") : std::string("false");}},
            {"mcp", "direct_servers", "Custom servers kept direct", SettingKind::List, {}, "a custom server whose name contains one of these "
                "words keeps its tools in the list (its own tools already run code - Blender, Roblox Studio: nothing to gain)", false,
                [](const cluster::Config& cf) {return join_(cf.mcpDirectServers);}},
            {"mcp", "code_mode_profile", "Code mode: what it learned", SettingKind::Action, {}, "the profile of its calls: the mode and why, what "
                "the scripts saved, the heavy turns, each tool (calls, size, called alone); Enter: the whole profile (palette: code_mode_reset "
                "forgets it)", false,
                [](const cluster::Config& cf) {
                    cluster::CodeMode profile;
                    profile.load(cluster::data_dir() / "code-mode.json");
                    return profile.brief(cf.mcpCodeMode);
                }},
        }},
        {"images", "Images", {
            {"images", "enabled", "Image generation", SettingKind::Bool, {}, "the sessions may make images (MCP image_generate, the sub-sessions too): by the provider "
                "below, with its key (xcluster auth login <provider>); off: the tool refused", false,
                [](const cluster::Config& cf) {return cf.images.enabled ? std::string("true") : std::string("false");}},
            {"images", "provider", "Provider", SettingKind::Choice, {"openai", "google", "xai", "stability", "replicate", "fal", "bfl", "comfyui", "ollama"},
                "openai (gpt-image-1), google (Imagen / Gemini), xai (Grok), stability, replicate, fal, bfl (FLUX): an API key each; comfyui, ollama: "
                "local, no key; a session may ask another one", false,
                [](const cluster::Config& cf) {return cf.images.provider;}},
            {"images", "model", "Model", SettingKind::Text, {}, "empty: the default of the provider (gpt-image-1, imagen-4.0-generate-001, grok-2-image, core, "
                "flux-schnell, flux-pro-1.1; comfyui: its first checkpoint; ollama: x/z-image-turbo)", false,
                [](const cluster::Config& cf) {return cf.images.model;}},
            {"images", "size", "Size", SettingKind::Text, {}, "WIDTHxHEIGHT (1024x1024, 1536x1024...): an aspect ratio for the providers that take one", false,
                [](const cluster::Config& cf) {return cf.images.size;}},
            {"images", "ask", "Ask each time", SettingKind::Bool, {}, "each image asked to you first (Allow / Deny), its path told back to the session; off: "
                "made at once", false,
                [](const cluster::Config& cf) {return cf.images.ask ? std::string("true") : std::string("false");}},
            {"images", "max_per_day", "Images a day", SettingKind::Int, {}, "every session together; 0: no limit", false,
                [](const cluster::Config& cf) {return std::to_string(cf.images.maxPerDay);}},
            {"images", "dir", "Folder", SettingKind::Text, {}, "where an image goes when the session names no file (one in its own folder); empty: "
                "~/.local/share/xcluster/images", false,
                [](const cluster::Config& cf) {return cf.images.dir;}},
            {"images", "url", "Address", SettingKind::Text, {}, "the server of the provider; empty: its own (comfyui http://127.0.0.1:8188, ollama "
                "http://localhost:11434); openai: an OpenAI-compatible server (LocalAI, a proxy: no key needed then)", false,
                [](const cluster::Config& cf) {return cf.images.url;}},
            {"images", "workflow", "ComfyUI workflow", SettingKind::Text, {}, "a workflow of yours exported in the API format (%prompt% %width% %height% "
                "%seed% replaced); empty: a plain text-to-image graph", false,
                [](const cluster::Config& cf) {return cf.images.workflow;}},
            {"images", "timeout", "Time limit (s)", SettingKind::Int, {}, "for one image", false,
                [](const cluster::Config& cf) {return std::to_string(cf.images.timeout);}},
        }},
        {"usage", "Usage", {
            {"usage", "account", "Account windows", SettingKind::Bool, {}, "the 5 h / 7 d windows of the Claude account logged in here (the usage endpoint of claude.ai, "
                "the token of Claude Code: ~/.claude/.credentials.json, never shown), read again once too old (Account refresh) and after each turn; off: the ones the "
                "last turn told only", false,
                [](const cluster::Config& cf) {return cf.usage.account ? std::string("true") : std::string("false");}},
            {"usage", "account_refresh", "Account refresh (s)", SettingKind::Int, {}, "the account windows read again past this age (30 to 3600 s); one read shared by "
                "every instance of this user (~/.cache/xcluster/account-usage.json): an independent instance or a second core reads the one already made", false,
                [](const cluster::Config& cf) {return std::to_string(cf.usage.accountRefresh);}},
            {"usage", "transcripts", "Claude Code transcripts", SettingKind::List, {}, "the folders of the transcripts of Claude Code (~/.claude/projects): every answer's usage "
                "(the API's own numbers: input, cache written / read, output, thinking) summed by day and model, every session of this computer - in xcluster or not; "
                "empty: the ledger of xcluster's own sessions only.\nThe prices: [usage.prices] in config.toml (model = $ per million input tokens), else the ones learned "
                "from the cost Claude Code tells, else the public table", false,
                [](const cluster::Config& cf) {
                    std::string out;
                    for (const std::string& s: cf.usage.transcripts)
                        out += (out.empty() ? "" : ", ") + s;
                    return out;
                }},
        }},
        {"language", "Language", {
            {"language", "answers", "Language of the answers", SettingKind::Choice, {"english", "user"}, "english = every session writes English "
                "(telegraphic on Sonnet / Opus, plain on Haiku: the cheapest), you read the translated view; user = the language of your message", false,
                [](const cluster::Config& cf) {return cf.languageAnswers;}},
            {"language", "view", "Translation policy", SettingKind::Choice, {"hybrid", "fallback", "local", "model", "off"}, "display only (the models read the "
                "originals), tagged (translated en→fr), Ctrl+K > Original shows them: hybrid = a local engine at once then the model on what you read (daily "
                "cap), fallback = the engine, the model only where it failed, local = the engine only, model = the model only, off", false, [](const cluster::Config& cf) {return cf.languageView;}},
            {"language", "target", "Your language", SettingKind::Text, {}, "the language you read (fr, de, es...; the local engines know fr <-> en)", false,
                [](const cluster::Config& cf) {return cf.languageTarget;}},
            {"language", "engine", "Local engine", SettingKind::Choice, {"bergamot", "opus-base", "opus-big", "argos", "nllb-600m"}, "the local translator "
                "(installed in the folder of the engines; missing: the view uses the model only, said here)", false, [](const cluster::Config& cf) {return cf.languageEngine;}},
            {"language", "model", "Model of the view", SettingKind::Choice, {"haiku", "sonnet", "opus"}, "haiku advised (the cheapest); sonnet / opus: better, dearer (the cap holds)", false, [](const cluster::Config& cf) {return cf.languageModel;}},
            {"language", "daily_cap_usd", "Daily cap of the model ($)", SettingKind::Float, {}, "the model's spending a day at most, then local only", false,
                [](const cluster::Config& cf) {return number_(cf.languageCapUsd);}},
            {"language", "mt_dir", "Folder of the engines", SettingKind::Text, {}, "models/, venv/ (CTranslate2), venv310/ (Bergamot); empty: <data>/mt",
                false, [](const cluster::Config& cf) {return cf.languageMtDir;}},
            {"language", "translate_answers", "Translate the answers", SettingKind::Bool, {}, "the answers of the global session and the sessions", false,
                [](const cluster::Config& cf) {return cf.languageAnswersPart ? std::string("true") : std::string("false");}},
            {"language", "translate_titles", "Translate the titles", SettingKind::Bool, {}, "names, descriptions, task names, statuses", false,
                [](const cluster::Config& cf) {return cf.languageTitles ? std::string("true") : std::string("false");}},
            {"language", "translate_popups", "Translate the popups", SettingKind::Bool, {}, "the questions and their options", false, [](const cluster::Config& cf) {return cf.languagePopups ? std::string("true") : std::string("false");}},
            {"language", "translate_reports", "Translate the reports", SettingKind::Bool, {}, "the .md files shown by the sessions: a translated copy (its code and tables kept) to open", false, [](const cluster::Config& cf) {return cf.languageReports ? std::string("true") : std::string("false");}},
            {"language", "in_terminal", "In the terminal", SettingKind::Bool, {}, "the translated view in the terminal", false,
                [](const cluster::Config& cf) {return cf.languageTerminal ? std::string("true") : std::string("false");}},
            {"language", "in_window", "In the window", SettingKind::Bool, {}, "the translated view in the window", false,
                [](const cluster::Config& cf) {return cf.languageWindow ? std::string("true") : std::string("false");}},
            {"language", "in_web", "In the web page", SettingKind::Bool, {}, "the translated view in the web page and the phone app", false,
                [](const cluster::Config& cf) {return cf.languageWeb ? std::string("true") : std::string("false");}},
            {"language", "prompts", "Translate your prompts", SettingKind::Bool, {}, "to English before the model (off: the study measured Haiku changing "
                "the meaning of 15 % of prompts, Bergamot 69 %, for a gain of ~$1 / 4 weeks)", false, [](const cluster::Config& cf) {return cf.languagePrompts ? std::string("true") : std::string("false");}},
            {"language", "prompt_engine", "Engine of the prompts", SettingKind::Choice, {"local", "model"}, "local engine or the model of the view", false,
                [](const cluster::Config& cf) {return cf.languagePromptEngine;}},
            {"language", "glossary", "Glossary of the view", SettingKind::List, {}, "your terms, over the shipped ones (xcluster's words, the names of your sessions, "
                "projects, categories, tags, providers: already there), comma separated: term (kept as it is), term = french (| plural) (f), -term (removed)", false,
                [](const cluster::Config& cf) {
                    std::string out;
                    for (const std::string& entry: cf.languageGlossary)
                        out += (out.empty() ? "" : ", ") + entry;
                    return out;
                }},
        }},
        {"autonome", "Autonomous mode", {
            {"autonome", "permissions", "Permissions", SettingKind::Choice, {"global", "deny", "allow", "auto"}, "the tools and commands the sessions ask: global = "
                "the global session judges (refuses what is too dangerous), deny = refused with \"user away\", allow = every one allowed (no guardrail at all), "
                "auto = the auto mode of Claude Code (its classifier)", false, [](const cluster::Config& cf) {return cf.autonomePermissions;}},
            {"autonome", "models", "Costly models / efforts", SettingKind::Choice, {"deny", "allow", "global"}, "a costlier model or effort the global session asks "
                "for a session: deny, allow, or global (its own judgment: allowed)", false, [](const cluster::Config& cf) {return cf.autonomeModels;}},
            {"autonome", "questions", "Questions of the sessions", SettingKind::Choice, {"later", "recommended", "global", "mixed"}, "later = the recommended option "
                "taken as a hypothesis, the question in the recap at the return; recommended = the same, not listed; global = the global session answers; "
                "mixed = the global answers what it can, a choice of product or that cannot be undone set aside", false,
                [](const cluster::Config& cf) {return cf.autonomeQuestions;}},
            {"autonome", "global_questions", "Questions of the global session", SettingKind::Choice, {"wait", "answer"}, "wait = left for the user (it goes "
                "on with the rest), answer = its recommended option taken", false, [](const cluster::Config& cf) {return cf.autonomeGlobalQuestions;}},
            {"autonome", "retries", "Retries of a stopped session", SettingKind::Int, {}, "a session stopped (an API error, a cut, a usage limit) started again "
                "after growing delays (30 s to 30 min): that many times at most, 0 = no limit", false,
                [](const cluster::Config& cf) {return std::to_string(cf.autonomeRetries);}},
            {"autonome", "idle_minutes", "On by itself after (minutes)", SettingKind::Int, {}, "the mode turns itself on after so long without a prompt of the "
                "user while sessions still work (0: never)", false, [](const cluster::Config& cf) {return std::to_string(cf.autonomeIdleMinutes);}},
        }},
        {"debug", "Debug", {
            {"debug", "showcase_all", "Show everything", SettingKind::Action, {}, "every popup below in a row (the sounds apart), on this interface: the display blocks in the "
                "showcase session, its states, a progress popup, a failure popup, a notification, a permission, the questions (QCM, Q&A, chat, review)", false,
                [](const cluster::Config&) {return std::string("run");}},
            {"debug", "showcase_displays", "Display blocks", SettingKind::Action, {}, "markdown, callouts, code, table, charts (bar, line, pie), progress, "
                "metrics, heatmap, image, svg, diagram, diff, json, tree, terminal, checklist, steps, timeline, kanban, buttons, form, details, compare, math, "
                "audio, files - and how this platform draws each one", false, [](const cluster::Config&) {return std::string("show");}},
            {"debug", "showcase_questions", "Questions popup", SettingKind::Action, {}, "the questions of an agent: a single choice, a multiple choice, "
                "a free answer (Other), the chat about them, back / next, the review before Submit / Cancel - answered here, sent to nobody", false,
                [](const cluster::Config&) {return std::string("show");}},
            {"debug", "showcase_categories", "Questions in categories", SettingKind::Action, {}, "a big set of questions sorted in categories (the tool ask of "
                "xcluster): the menu of them (answered / partial / empty), Next, the review of a category with Done, Submit and its confirmation - answered here, "
                "sent to nobody", false, [](const cluster::Config&) {return std::string("show");}},
            {"debug", "showcase_previews", "Questions with previews", SettingKind::Action, {}, "a question whose options carry a preview beside the list: markdown, "
                "a coloured diff, a table, a chart, a mock-up and a picture - answered here, sent to nobody", false, [](const cluster::Config&) {return std::string("show");}},
            {"debug", "showcase_upgrade", "Update popup", SettingKind::Action, {}, "the popup of a newer xcluster installed (Update / Ignore / Quit with the arrows "
                "and Enter): a pretend version, nothing is installed or stopped", false, [](const cluster::Config&) {return std::string("show");}},
            {"debug", "showcase_permission", "Permission popup", SettingKind::Action, {}, "a permission asked by an agent (Allow / Always / Deny): "
                "nothing is run", false, [](const cluster::Config&) {return std::string("show");}},
            {"debug", "showcase_states", "Session states", SettingKind::Action, {}, "the showcase session working, waiting, in error, idle: its icon, "
                "the title of the terminal / window / tab, the face", false, [](const cluster::Config&) {return std::string("show");}},
            {"debug", "showcase_progress", "Progress popup", SettingKind::Action, {}, "a long action: its steps, its log scrolling, then done", false,
                [](const cluster::Config&) {return std::string("show");}},
            {"debug", "showcase_failure", "Failure popup", SettingKind::Action, {}, "an action that failed: what went wrong, OK / Retry", false,
                [](const cluster::Config&) {return std::string("show");}},
            {"debug", "showcase_notify", "Notifications", SettingKind::Action, {}, "a desktop / phone notification and the notices (information, error)",
                false, [](const cluster::Config&) {return std::string("show");}},
            {"debug", "sound_all", "Sounds: all of them", SettingKind::Action, {}, "every sound of the notifications, one after the other, on this computer (whatever "
                "With a sound says): what you hear when something happens", false, [](const cluster::Config&) {return std::string("play");}},
            {"debug", "sound_message", "Sound: a turn done", SettingKind::Action, {}, "message: a turn done, a message", false, [](const cluster::Config&) {return std::string("play");}},
            {"debug", "sound_complete", "Sound: a job done", SettingKind::Action, {}, "complete: a heavy job done", false, [](const cluster::Config&) {return std::string("play");}},
            {"debug", "sound_message-new-instant", "Sound: for you", SettingKind::Action, {}, "message-new-instant: a question, a permission, a reminder", false,
                [](const cluster::Config&) {return std::string("play");}},
            {"debug", "sound_dialog-warning", "Sound: a problem", SettingKind::Action, {}, "dialog-warning: an error, a dangerous permission, a job failed", false,
                [](const cluster::Config&) {return std::string("play");}},
            {"debug", "sound_service-login", "Sound: ready", SettingKind::Action, {}, "service-login: xcluster ready, a device connected", false,
                [](const cluster::Config&) {return std::string("play");}},
        }},
        {"services", "Services", {
            {"services", "refresh", "Refresh", SettingKind::Choice, {"live", "interval", "manual"},
                "live: what changes shown at once (the voice heard, the web, the sessions), the slow parts (systemd, its journal, tailscale) read every Delay;\n"
                "interval: everything every Delay; manual: R reads it again (and after each action)", false,
                [](const cluster::Config& cf) {return cf.services.refresh;}},
            {"services", "delay", "Delay (s)", SettingKind::Int, {}, "seconds between two reads (interval), the slow parts kept so long (live)", false,
                [](const cluster::Config& cf) {return std::to_string(cf.services.delay);}},
            {"services", "svc_service", "Service (systemd)", SettingKind::Action, {},
                "the service of your session (systemd --user): it listens for the wake phrase while xcluster is closed and opens it when heard.\n"
                "• Setup: its unit written · Enable: started now and with your session · Disable: stopped, not started any more\n"
                "• Start / Stop / Restart: now only · Remove: its unit and its detector removed\n"
                "Its detector is paused while xcluster runs (the microphone is the voice's of the core): what is heard now is under Voice", false,
                [](const cluster::Config&) {return std::string("service");}},
            {"services", "svc_web", "Web access", SettingKind::Action, {},
                "the web page and the app of the phone: open / close it now (Open the web access at start: at the start), a new code (the devices "
                "connected stay), the router asked again (Beyond the LAN)", false, [](const cluster::Config&) {return std::string("web");}},
            {"services", "svc_core", "Core", SettingKind::Action, {},
                "the process that runs the sessions, shared by the terminals and windows (Several terminals / windows at once).\n"
                "• Restart: it stops, its terminals / windows start it again, the sessions resumed (their conversations kept)\n"
                "• Stop all: the core and every terminal / window closed", false, [](const cluster::Config&) {return std::string("core");}},
            {"services", "svc_processes", "Processes and version", SettingKind::Action, {},
                "what xcluster runs now: its version (this interface and the core), since when, the changes of the last versions; the memory of the "
                "core, of each interface and of each session with what it started (its shells, its MCP servers), the tokens of this launch.\n"
                "• Stop the shells of a session (or every shell): the shells it runs in the background stopped, the session goes on", false,
                [](const cluster::Config&) {return std::string("processes");}},
            {"services", "svc_voice", "Voice", SettingKind::Action, {},
                "the voice of the core: listening or not, what it hears now (what is being said, the transcriptions waiting), what it misses", false,
                [](const cluster::Config&) {return std::string("voice");}},
            {"services", "svc_update", "Update", SettingKind::Action, {},
                "the version running and the one installed on disk (its package, or cmake --install): a newer one is offered in a popup (Update / Ignore / "
                "Quit); ignored, it comes back here.\n• Update now: the smooth update (the turns end first, the sessions kept)\n• Offer it again: its popup back "
                "(no longer ignored)\n• Check again: the binary on disk read again (also /update)", false, [](const cluster::Config&) {return std::string("update");}},
            {"services", "svc_mcp", "MCP servers", SettingKind::Action, {},
                "the MCP servers given to the global session (MCP > Custom MCP servers): Restart the global session to load them again", false,
                [](const cluster::Config&) {return std::string("mcp");}},
            {"services", "svc_outside", "Outside (router / tailscale)", SettingKind::Action, {},
                "how the web access is reached from outside (Web > Beyond the LAN): ask the router again (UPnP), remove its redirection, "
                "log this computer in to tailscale", false, [](const cluster::Config&) {return std::string("outside");}},
        }},
        {"keys", "Keys", {}},
    };

    // the dangerous values: confirmed first (the terminal, the window, the web page, :set!, the MCP)
    static const std::map<std::string, std::function<std::string(const std::string&)>> dangers = {
        {"agent.permission_mode", [](const std::string& v) {return v == "bypassPermissions" ? std::string("every new session runs any tool and "
            "command without asking you (files changed or deleted, commands run)") : std::string();}},
        {"global.permission_mode", [](const std::string& v) {return v == "bypassPermissions" ? std::string("the global session runs anything without "
            "asking you, the sub-sessions too through it") : std::string();}},
        {"agent.allow_bypass", [](const std::string& v) {return v == "true" ? std::string("a session may be switched to bypassPermissions: no "
            "permission asked any more") : std::string();}},
        {"agent.extra_args", [](const std::string& v) {return v.find("dangerously") != std::string::npos ? std::string("these arguments skip the "
            "permissions of claude") : std::string();}},
        {"sessions.bypass_to_global", [](const std::string& v) {return v == "true" ? std::string("the global session decides the commands the "
            "safety check of Claude Code stopped (a removal...), without you") : std::string();}},
        {"web.approve", [](const std::string& v) {return v == "false" ? std::string("a device of the network giving the code is in at once, without "
            "your yes (from outside the LAN: still asked)") : std::string();}},
        {"web.remote", [](const std::string& v) {return v == "router" ? std::string("a port of your router opened to the Internet: anyone may reach "
            "the page (the code, your approval and the bans still apply). Tailscale opens nothing") : std::string();}},
        {"web.shell", [](const std::string& v) {return v == "true" ? std::string("every device connected runs commands on this computer "
            "(!command), from outside the LAN too") : std::string();}},
        {"sessions.rewrite_global_prompt", [](const std::string& v) {return v == "true" ? std::string("the global session rewrites what it obeys "
            "at its start: a prompt injected once (a web page read) could stay for good") : std::string();}},
        {"sessions.rewrite_sessions_prompt", [](const std::string& v) {return v == "true" ? std::string("the global session rewrites what every sub-session obeys "
            "at its start: a prompt injected once (a web page read) could spread to them") : std::string();}},
        {"web.settings", [](const std::string& v) {return cluster::trim(v).empty() ? std::string() : std::string("every device connected to the page changes "
            "these settings of this computer (" + cluster::trim(v) + "): a phone lost or unlocked changes them too");}},
        {"web.https", [](const std::string& v) {return v == "false" ? std::string("the conversation, the code and the cookies go in clear on the "
            "network (anyone on it can read them); no microphone") : std::string();}},
        {"mcp.servers", [](const std::string& v) {return cluster::trim(v).empty() ? std::string() : std::string("an MCP server runs a program (or "
            "reaches a site) with the rights of the global session: only the ones you trust");}},
        {"mcp.shared", [](const std::string& v) {return v == "off" ? std::string() : std::string("every sub-session, of every agent, runs these servers "
            "with its own rights: only the ones you trust");}},
        {"images.ask", [](const std::string& v) {return v == "false" ? std::string("the sessions make images without asking you (up to max_per_day a day): "
            "each one may cost on the account of the provider") : std::string();}},
        // a program run with your rights: the one you mean only (a path, a name of the PATH)
        {"ui.editor", [](const std::string& v) {return cluster::trim(v).empty() ? std::string() : std::string("this program is run with your rights (Ctrl+E)");}},
        {"ui.image_viewer", [](const std::string& v) {return cluster::trim(v).empty() ? std::string() : std::string("this program is run with your rights (a picture opened)");}},
        {"ui.terminal", [](const std::string& v) {return cluster::trim(v).empty() ? std::string() : std::string("this program is run with your rights by the service");}},
        {"user.editor", [](const std::string& v) {return cluster::trim(v).empty() ? std::string() : std::string("this program is run with your rights (Ctrl+E)");}},
        {"service.python", [](const std::string& v) {return cluster::trim(v).empty() ? std::string() : std::string("this program runs the wake word detector with your rights");}},
        {"voice.listen_command", [](const std::string& v) {return cluster::trim(v).empty() ? std::string() : std::string("this program hears the microphone, with your rights");}},
        {"voice.say_command", [](const std::string& v) {return cluster::trim(v).empty() ? std::string() : std::string("this program is run with your rights (the voice)");}},
    };
    for (cluster::SettingsPage& page: pages)
        for (cluster::Setting& setting: page.settings) {
            if (auto it = dangers.find(setting.section + "." + setting.key); it != dangers.end()) setting.danger = it->second;
            if (setting.section == "sessions" && setting.key == "annex_to_global") // everything allowed already: no effect
                setting.greyed = [](const cluster::Config& cf) {return cf.sessionPolicy == "cross-tree" ? std::string("already allowed by policy: cross-tree") : std::string();};
        }

    // the engines of the voice: what the value chosen handles
    for (cluster::SettingsPage& page: pages)
        for (cluster::Setting& setting: page.settings)
            if (setting.section == "voice" && (setting.key == "listen_model" || setting.key == "say_engine")) {
                const std::string kind = setting.key == "listen_model" ? "listen" : "say";
                setting.choiceHelp = [kind](const std::string& value) {return cluster::voice_engine_help(kind, value);};
            }

    // pages built from the config itself
    for (const auto &[driver, command]: c.commands) {
        const std::string name = driver;
        std::find_if(pages.begin(), pages.end(), [](const cluster::SettingsPage& page) {return page.section == "commands";})->settings.push_back({"commands", name, name, SettingKind::Text, {}, "program of the " + name + " driver", true,
            [name](const cluster::Config& cf) {return cf.command(name);}, {},
            [name](const std::string& v) {return cluster::trim(v).empty() ? std::string() : "this program is run as the " + name + " agent, with your rights, in your projects";}});
    }
    // the tools of the global session (xcluster MCP): each one on / off
    for (cluster::SettingsPage& page: pages) {
        if (page.section != "mcp") continue;
        for (const cluster::Json& tool: cluster::mcp_tools()) {
            const std::string name = tool.value("name", std::string());
            std::string description = tool.value("description", std::string());
            if (const std::size_t end = description.find(". "); end != std::string::npos && end < 220) description = description.substr(0, end + 1);
            if (name == "session_fork" || name == "session_edit")
                description += std::string(" Also needs Sessions > Global session can ") + (name == "session_fork" ? "fork." : "edit.");
            page.settings.push_back({"mcp_tools", name, name, SettingKind::Bool, {}, description + " Off: refused at once, out of its tool list at its "
                "next start (mcp__xcluster__" + name + ")", false,
                [name](const cluster::Config& cf) {return cf.mcpTool(name) ? std::string("true") : std::string("false");}});
        }
    }
    // plugins / skills of sources: one row per source like the Services (its counts, its last sync and commit; Enter: its page in the
    // Plugins browser - sync, auto sync, pause, its skills on / off, remove), a source added, how often they are pulled
    {
        const std::vector<cluster::PluginRepo> repos = cluster::plugins_index();
        cluster::SettingsPage page{"plugins", "Plugins", {}};
        const std::function<std::string(const std::int64_t)> ago = [](const std::int64_t at) {return at > 0 ? cluster::human_age(at) : std::string("never");};
        for (const std::string& url: config.pluginRepos) {
            const std::string slug = cluster::plugin_slug(url);
            const auto repo = std::find_if(repos.begin(), repos.end(), [&slug](const cluster::PluginRepo& r) {return r.slug == slug;});
            std::string value = "not read yet (Sync)";
            std::string detail = url;
            if (repo != repos.end()) {
                const long installed = std::count_if(repo->items.begin(), repo->items.end(), [](const cluster::PluginItem& i) {return i.installed;});
                const long enabled = std::count_if(repo->items.begin(), repo->items.end(), [](const cluster::PluginItem& i) {return i.installed && i.enabled;});
                value = repo->error.empty() ? std::to_string(repo->items.size()) + " available · " + std::to_string(installed) + " installed · "
                    + std::to_string(enabled) + " on · synced " + ago(repo->synced) : "✗ " + cluster::one_line(repo->error, 80);
                detail = url + " (" + repo->kind + (repo->marketplace.empty() ? ", skills" : ", a Claude Code marketplace") + ")"
                    + (repo->commit.empty() ? std::string() : "\nlast commit: " + repo->commit + (repo->commitTime > 0 ? " (" + ago(repo->commitTime) + ")" : std::string()))
                    + (repo->synced > 0 ? "\nlast sync: " + ago(repo->synced) : std::string());
            }
            page.settings.push_back({"plugins", "plugsrc_" + slug, slug, SettingKind::Action, {}, detail + "\nEnter: its page in the Plugins browser - Sync now, "
                "auto sync on / off, Pause (every item off, kept installed), its plugins / skills (install, remove, on / off, several at once), remove the source",
                false, [value, slug](const cluster::Config& cf) {
                    const bool paused = cf.pluginPaused.contains(slug) && cf.pluginPaused.at(slug);
                    const bool manual = cf.pluginAuto.contains(slug) && !cf.pluginAuto.at(slug);
                    return value + (paused ? " · paused" : "") + (manual ? " · sync by hand" : "");
                }});
        }
        page.settings.push_back({"plugins", "plugsrc_add", "+ Add a source", SettingKind::Action, {}, "a repository (GitHub owner/repo, an https URL), a folder "
            "of this computer (~/... or /...), a .zip (a path; dropped on the terminal: its path).\n• a Claude Code marketplace (.claude-plugin/marketplace.json): "
            "its plugins (claude plugin install)\n• else its skills (the folders with a SKILL.md): linked in ~/.claude/skills\nCode of these sources runs as you: "
            "only sources you trust", false, [](const cluster::Config& cf) {return std::to_string(cf.pluginRepos.size()) + " source(s)";}});
        page.settings.push_back({"plugins", "sync_hours", "Sync every (hours)", SettingKind::Int, {}, "the sources with auto sync pulled again every N hours (and at "
            "each start of the core); 0: at the start only. A source with auto sync off is pulled only by hand (Sync in its page)", false,
            [](const cluster::Config& cf) {return std::to_string(cf.pluginSyncHours);}});
        // the skills of the sessions (skill_create / skill_install): their folder, the agents they are linked for, each one checked and audited
        page.settings.push_back({"plugins", "skills_dir", "Skills · folder", SettingKind::Text, {}, "where the skills made or installed by the sessions are kept "
            "(their tools skill_create / skill_install); empty: " + (cluster::data_dir() / "skills").string() + ". Moved: linked again from the new one", false,
            [](const cluster::Config& cf) {return cf.pluginSkillsDir;}});
        page.settings.push_back({"plugins", "skill_links", "Skills · linked for", SettingKind::List, {}, "the agents that get them (a link in their skills folder): "
            "claude (~/.claude/skills; opencode reads it too), codex (~/.codex/skills), opencode (~/.config/opencode/skill), qwen, gemini, agents (~/.agents/skills), "
            "or a folder; an agent not installed is left out. A name already taken there is left alone (told)", false,
            [](const cluster::Config& cf) {return join_(cf.pluginSkillLinks);}});
        const std::map<std::string, std::filesystem::path> targets = cluster::skill_targets(config);
        for (const cluster::SkillInfo& skill: cluster::skills_list(config, "")) {
            if (!skill.managed) continue;
            const cluster::Json check = cluster::skill_check(skill.path);
            const cluster::Json audit = cluster::skill_audit(skill.path, skill.name);
            std::string help = skill.description + "\n\n" + skill.path.string() + "\nlinked for: " + (skill.linked.empty() ? std::string("none") : join_(skill.linked))
                + "\ncheck: " + (check.value("ok", false) ? "ok" : "errors");
            for (const char* group: {"errors", "warnings"})
                for (const cluster::Json& line: check.value(group, cluster::Json::array()))
                    help += "\n  " + line.get<std::string>();
            help += "\naudit: " + audit.value("verdict", std::string());
            for (const cluster::Json& f: audit.value("findings", cluster::Json::array()))
                help += "\n  " + f.value("level", std::string()) + " " + f.value("file", std::string()) + (f.value("line", 0) > 0 ? ":" + std::to_string(f.value("line", 0))
                    : std::string()) + " - " + f.value("what", std::string());
            const std::string value = std::string(audit.value("verdict", "") == "danger" ? "✗ danger · " : audit.value("verdict", "") == "review" ? "⚠ to review · " : "")
                + (check.value("ok", false) ? "" : "format errors · ") + std::to_string(skill.linked.size()) + "/" + std::to_string(targets.size()) + " agents";
            page.settings.push_back({"plugins", "sk_" + skill.name, "Skill · " + skill.name, SettingKind::Action, {}, help + "\n\n(the sessions change it with "
                "skill_write, remove it with skill_remove: you are asked each time)", false, [value](const cluster::Config&) {return value;}});
        }
        const auto mcp = std::find_if(pages.begin(), pages.end(), [](const cluster::SettingsPage& p) {return p.section == "mcp";});
        pages.insert(mcp == pages.end() ? pages.end() : mcp + 1, page);
    }
    // settings profiles: the card of the profiles (a new one from the settings of now, undo the last apply) and a card per profile (its buttons:
    // apply, save into it, rename, note, archive, delete / restore), the same cards as the Services page
    {
        cluster::SettingsPage page{"profiles", "Profiles", {}};
        page.settings.push_back({"profiles", "svc_profiles", "Profiles", SettingKind::Action, {}, "a profile keeps every setting of now under the name you "
            "choose; Apply puts them back on every xcluster of this computer (they share config.toml and read it again when it changes), Undo "
            "brings back the settings before. Archive keeps one apart, Delete puts it in the trash for " + std::to_string(PROFILES_TRASH_DAYS)
            + " days (Restore), then it goes for good", false, [](const cluster::Config&) {return std::string();}});
        for (const cluster::SettingsProfile& p: cluster::profiles_list())
            page.settings.push_back({"profiles", "svc_profile:" + p.name, p.name + (p.deleted > 0 ? "  (trash)" : p.archived > 0 ? "  (archived)" : ""),
                SettingKind::Action, {}, p.note.empty() ? "a profile of settings: Apply, save the settings of now into it, rename, note, archive, delete" : p.note,
                false, [](const cluster::Config&) {return std::string();}});
        const auto services = std::find_if(pages.begin(), pages.end(), [](const cluster::SettingsPage& s) {return s.section == "services";});
        pages.insert(services == pages.end() ? pages.end() : services + 1, page);
    }
    // accounts & limits: the providers (store / remove a key, log in) and what the sessions may spend together
    {
        const std::function<std::string(const std::string&)> state = [](const std::string& name) {
            for (const cluster::Json& p: accounts_status_get().value("providers", cluster::Json::array()))
                if (p.value("name", std::string()) == name)
                    return std::string(p.value("ready", false) ? "ready" : "not ready") + " · " + p.value("detail", std::string());
            return std::string("(the core has not answered yet)");
        };
        const std::function<std::string(const std::string&, double)> spent = [](const std::string& window, const double limit) {
            const double now = accounts_status_get().value("spent", cluster::Json::object()).value(window, 0.0);
            return cluster::human_cost(now) + (limit > 0 ? " of " + cluster::human_cost(limit) + " (" + std::to_string(static_cast<int>(now / limit * 100.0 + 0.5)) + "%)" : std::string(" (no limit)"));
        };
        cluster::SettingsPage page{"accounts", "Accounts & limits", {}};
        for (const cluster::Provider& p: cluster::Auth(c).providers()) {
            const std::string name = p.name;
            if (p.auth == cluster::AuthKind::None) continue;
            page.settings.push_back({"accounts", "account_" + name, name + " (" + p.driver + ")", SettingKind::Action, {}, p.auth == cluster::AuthKind::Key
                ? "an API key for " + name + ": Enter stores / replaces it (asked without echo; the keyring of the system, else credentials.json 0600; never in config.toml). "
                  "Use it: [agent] provider = \"" + name + "\", or /model, or a profile's backend"
                : name + " logs in with its own tool (" + cluster::one_line(cluster::Auth(c).loginCommand(p).empty() ? std::string() : cluster::Auth(c).loginCommand(p)[0], 40)
                  + "): Enter runs it in a terminal; xcluster stores nothing", false,
                [name, state](const cluster::Config&) {return state(name);}});
            if (p.auth == cluster::AuthKind::Key)
                page.settings.push_back({"accounts", "account_rm_" + name, "  remove the key of " + name, SettingKind::Action, {}, "Enter removes the stored key of " + name, false,
                    [](const cluster::Config&) {return std::string("remove");}});
        }
        page.settings.push_back({"limits", "daily_usd", "Limit per day (USD)", SettingKind::Float, {}, "what all the sessions may spend since the local midnight; 0: none. Reached: the prompts "
            "are refused (Block) and you are notified; warned at the share of Warn at", false, [](const cluster::Config& cf) {return number_(cf.limits.dailyUsd);}});
        page.settings.push_back({"accounts", "spent_day", "  spent today", SettingKind::Action, {}, "the spending of today (the usage ledger, the scope below)", false,
            [spent](const cluster::Config& cf) {return spent("day", cf.limits.dailyUsd);}});
        page.settings.push_back({"limits", "weekly_usd", "Limit per week (USD)", SettingKind::Float, {}, "the last 7 days; 0: none", false,
            [](const cluster::Config& cf) {return number_(cf.limits.weeklyUsd);}});
        page.settings.push_back({"accounts", "spent_week", "  spent this week", SettingKind::Action, {}, "the last 7 days", false,
            [spent](const cluster::Config& cf) {return spent("week", cf.limits.weeklyUsd);}});
        page.settings.push_back({"limits", "monthly_usd", "Limit per month (USD)", SettingKind::Float, {}, "since the 1st of the local month; 0: none", false,
            [](const cluster::Config& cf) {return number_(cf.limits.monthlyUsd);}});
        page.settings.push_back({"accounts", "spent_month", "  spent this month", SettingKind::Action, {}, "since the 1st of the month", false,
            [spent](const cluster::Config& cf) {return spent("month", cf.limits.monthlyUsd);}});
        page.settings.push_back({"limits", "scope", "Counted", SettingKind::Choice, {"keys", "all"}, "what the limits count.\n• keys: only the turns billed through an API key "
            "(openrouter, anthropic-api...): a subscription costs nothing more per turn\n• all: every turn, the notional cost of a subscription too (the price of its tokens)", false,
            [](const cluster::Config& cf) {return cf.limits.scope;}});
        page.settings.push_back({"limits", "block", "Block at the limit", SettingKind::Bool, {}, "true: a limit reached refuses the new prompts (send --force passes); false: only warned",
            false, [](const cluster::Config& cf) {return cf.limits.block ? std::string("true") : std::string("false");}});
        page.settings.push_back({"limits", "warn_percent", "Warn at (%)", SettingKind::Int, {}, "warned (a notice and a notification) at this share of a limit; 0: only when it is reached",
            false, [](const cluster::Config& cf) {return std::to_string(cf.limits.warnPercent);}});
        page.settings.push_back({"sessions", "budget_usd", "Budget per session (USD)", SettingKind::Float, {}, "0: none; reached: the session refuses new prompts (also in Sessions)",
            false, [](const cluster::Config& cf) {return number_(cf.budget);}});
        const auto usage = std::find_if(pages.begin(), pages.end(), [](const cluster::SettingsPage& p) {return p.section == "usage";});
        pages.insert(usage == pages.end() ? pages.end() : usage + 1, page);
    }
    // the model / thinking policy of the global session
    {
        const std::vector<std::string> policyModes = {"free", "advise", "force"};
        const std::function<std::string(const std::string&)> modeHelp = [](const std::string& value) {
            return value == "free" ? "no default: the global session chooses by the difficulty of each task"
                : value == "force" ? "the default is the only one the global session may use (anything else is refused)"
                : "the default is the start: the global session may deviate for a reason (cheaper for easy tasks, stronger for hard ones)";
        };
        cluster::SettingsPage page{"policy", "Model policy", {}};
        page.settings.push_back({"global", "model", "Model of the global session", SettingKind::Text, {}, "the model the global session itself runs on (empty: the default of "
            "the agent). Also in Global session", true, [](const cluster::Config& cf) {return cf.globalModel;}});
        page.settings.push_back({"global", "effort", "Thinking of the global session", SettingKind::Choice, efforts, "its thinking effort (empty: the default of the agent). "
            "Also in Global session", true, [](const cluster::Config& cf) {return cf.globalEffort;}});
        page.settings.push_back({"policy", "default_model", "Default model of the sub-sessions", SettingKind::Text, {}, "the model the sub-sessions start from (opus, sonnet, haiku, "
            "an id...); empty: none. The global session chooses the model of each sub-session by the difficulty of its task, from this one", false,
            [](const cluster::Config& cf) {return cf.policy.defaultModel;}});
        page.settings.back().choiceHelp = nullptr;
        page.settings.push_back({"policy", "model_mode", "Model: how the default applies", SettingKind::Choice, policyModes, "free: no default | advise: the default is the start, "
            "deviate for a reason | force: nothing else is allowed (refused, with the reason)", false, [](const cluster::Config& cf) {return cf.policy.modelMode;}, modeHelp});
        page.settings.push_back({"policy", "default_effort", "Default thinking of the sub-sessions", SettingKind::Choice, efforts, "the thinking effort they start from (empty: the "
            "default of the agent)", false, [](const cluster::Config& cf) {return cf.policy.defaultEffort;}});
        page.settings.push_back({"policy", "effort_mode", "Thinking: how the default applies", SettingKind::Choice, policyModes, "free | advise | force, like the model", false,
            [](const cluster::Config& cf) {return cf.policy.effortMode;}, modeHelp});
        page.settings.push_back({"policy", "allowed_models", "Allowed models", SettingKind::List, {}, "the only models the global session may choose, comma separated (a name or a "
            "part: haiku, sonnet); empty: every one", false, [](const cluster::Config& cf) {return join_(cf.policy.allowedModels);}});
        page.settings.push_back({"policy", "allowed_efforts", "Allowed thinking efforts", SettingKind::List, {}, "the only efforts it may choose, comma separated; empty: every one",
            false, [](const cluster::Config& cf) {return join_(cf.policy.allowedEfforts);}});
        page.settings.push_back({"policy", "ask_costly", "Ask before a costly choice", SettingKind::Bool, {}, "true: the global session asks you (a popup: Allow / Deny, on every "
            "interface and a notification) before running a session on a costly model or thinking effort (below); false: it chooses alone inside the limits above", false,
            [](const cluster::Config& cf) {return cf.policy.askCostly ? std::string("true") : std::string("false");}});
        page.settings.push_back({"policy", "costly_models", "Costly models", SettingKind::List, {}, "models that cost as much or more than these (a name or a part: opus, fable)", false,
            [](const cluster::Config& cf) {return join_(cf.policy.costlyModels);}});
        page.settings.push_back({"policy", "costly_efforts", "Costly thinking efforts", SettingKind::List, {}, "efforts of this level or above (xhigh, max)", false,
            [](const cluster::Config& cf) {return join_(cf.policy.costlyEfforts);}});
        page.settings.push_back({"policy", "team", "Team of providers", SettingKind::Bool, {}, "the global session splits a task by roles (plan, code, review, cheap...), "
            "each part on the provider of its role (session_spawn role, the roles below); off: one provider as it chooses", false,
            [](const cluster::Config& cf) {return cf.policy.team ? std::string("true") : std::string("false");}});
        page.settings.push_back({"policy", "roles", "Roles", SettingKind::List, {}, "role=<provider>[/<model>], comma separated: plan=anthropic/opus, code=codex, "
            "review=anthropic/sonnet, cheap=ollama/qwen3 (any role name)", false, [](const cluster::Config& cf) {return join_(cf.policy.roles);}});
        page.settings.push_back({"policy", "cross_review", "Cross review", SettingKind::Choice, {"off", "on_demand", "auto"}, "the changes of a session read by an agent of "
            "another provider, its answer told to the session: off | on_demand (review_request of the sessions) | auto (also after each turn that changed its git "
            "repository; the fixes that follow are not reviewed again)", false, [](const cluster::Config& cf) {return cf.policy.crossReview;}});
        page.settings.push_back({"policy", "review_with", "Reviewer", SettingKind::Text, {}, "<provider>[/<model>] of the cross review (codex, anthropic/sonnet, "
            "ollama/qwen3...); empty: the review role, else another provider than the session's", false, [](const cluster::Config& cf) {return cf.policy.reviewWith;}});
        const auto accounts = std::find_if(pages.begin(), pages.end(), [](const cluster::SettingsPage& p) {return p.section == "accounts";});
        pages.insert(accounts == pages.end() ? pages.end() : accounts + 1, page);
    }
    for (const auto &[action, key]: c.keys) {
        const std::string name = action;
        pages.back().settings.push_back({"keys", name, name, SettingKind::Text, {}, "Ctrl+<letter>, Ctrl+Shift+<letter>, Alt+<letter>, F1..F12, Tab, Escape; alternatives separated by |", false,
            [name](const cluster::Config& cf) {return cf.keys.contains(name) ? cf.keys.at(name) : std::string();}});
    }
    pages.push_back(cluster::orchestrator_settings_page()); // Orchestrator-Settings.cpp
    // the special pages at the end (a line of tabs of their own): the Overview, Code mode, then Debug
    pages.push_back(overview_page_(pages));
    pages.push_back(cluster::code_mode_settings_page(c));
    pages.push_back(cluster::tools_settings_page(c)); // ToolManager.cpp: the MCP tools and skills, each on | off | manual
    if (const auto debug = std::find_if(pages.begin(), pages.end(), [](const cluster::SettingsPage& p) {return p.section == "debug";}); debug != pages.end()) {
        cluster::SettingsPage moved = std::move(*debug);
        pages.erase(debug);
        pages.push_back(std::move(moved));
    }
    if (config.keepWarm == "off") // the cache life of keep warm: shown with it, once it is on
        for (cluster::SettingsPage& page: pages)
            std::erase_if(page.settings, [](const cluster::Setting& s) {return s.section == "sessions" && s.key == "keep_warm_ttl";});
    for (cluster::SettingsPage& page: pages) { // the name of xcluster on this computer in what is shown
        page.title = cluster::display_named(page.title);
        for (cluster::Setting& s: page.settings) {
            s.label = cluster::display_named(s.label);
            s.description = cluster::display_named(s.description);
            if (s.choiceHelp) s.choiceHelp = [help = s.choiceHelp](const std::string& value) {return cluster::display_named(help(value));};
        }
    }
    return pages;
}

/* editing */
_cold std::string cluster::setting_next(const cluster::Setting& setting, const std::string& value, const int step)
{
    switch (setting.kind) {
        case cluster::SettingKind::Bool: return value == "true" ? "false" : "true";
        case cluster::SettingKind::Choice: {
            if (setting.choices.empty()) return value;
            auto it = std::find(setting.choices.begin(), setting.choices.end(), value);
            const long size = static_cast<long>(setting.choices.size());
            const long index = it == setting.choices.end() ? 0 : ((it - setting.choices.begin()) + step % size + size) % size;
            return setting.choices[static_cast<std::size_t>(index)];
        }
        case cluster::SettingKind::Int:
            try {
                return std::to_string(std::max(0L, std::stol(value) + step));
            } catch (const std::exception&) {
                return value;
            }
        case cluster::SettingKind::Float:
            try {
                return number_(std::max(0.0, std::stod(value) + step * 0.5));
            } catch (const std::exception&) {
                return value;
            }
        default: return value;
    }
}

_cold std::string cluster::setting_check(const cluster::Setting& setting, const std::string& value)
{
    try {
        std::size_t used = 0;
        if (setting.kind == cluster::SettingKind::Int) {
            const long number = std::stol(value, &used);
            if (used != cluster::trim(value).size()) return "not an integer";
            if (setting.key.ends_with("port") && (number < 0 || number > 65535)) return "a port: 0 to 65535";
            if (number < 0) return "0 or more";
        } else if (setting.kind == cluster::SettingKind::Float) {
            (void)std::stod(value, &used);
            if (used != cluster::trim(value).size()) return "not a number";
        }
    } catch (const std::exception&) {
        return "not a number";
    }
    if (setting.kind == cluster::SettingKind::Choice && std::find(setting.choices.begin(), setting.choices.end(), value) == setting.choices.end())
        return "one of the choices only";
    if (setting.section == "ui" && setting.key == "name") return cluster::name_check(cluster::trim(value));
    if (setting.key == "context" && (setting.section == "global" || setting.section == "sessions"))
        return cluster::Config::contextWindow(value) ? "" : "auto, or 100k to 1M tokens (180k, 500000, 1M)";
    if (setting.section == "compaction" && setting.kind == cluster::SettingKind::Text)
        return cluster::context_choice(value) ? "" : "auto, 100k to 1M tokens, or same as <" + join_(cluster::context_types()) + ">";
    if (setting.section == "compaction" && setting.kind == cluster::SettingKind::List)
        for (const std::string& entry: cluster::split(value, ','))
            if (!cluster::trim(entry).empty() && !cluster::context_override(entry)) return "name=size, comma separated (docs=120k): " + cluster::trim(entry);
    return "";
}

_cold bool cluster::settings_set(const cluster::Config& config, const std::string& section, const std::string& key, const std::string& value)
{
    // one option of the settings page by its section / key: written; true when applied at the next start only
    for (const cluster::SettingsPage& page: cluster::settings_pages(config))
        for (const cluster::Setting& setting: page.settings)
            if (setting.section == section && setting.key == key && setting.kind != cluster::SettingKind::Action) {
                if (const std::string why = cluster::setting_check(setting, value); !why.empty())
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, section + "." + key + ": " + why);
                cluster::settings_write(config, {{{section, key}, {setting, value}}});
                return setting.restart;
            }
    if (section == "sessions" && key == "keep_warm_ttl") // hidden while keep warm is off
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "sessions.keep_warm_ttl: keep warm is off (sessions.keep_warm first)");
    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no option " + section + "." + key);
}

_cold std::vector<cluster::SettingHit> cluster::settings_search(const std::vector<cluster::SettingsPage>& pages, const std::string& query)
{
    // the name: its label (every word typed close to one of its words), its key, section.key; the description: the same,
    // 6 further (a word of a description never before a name close to it). Overview and Debug left out: their lines are the settings of the other
    // pages again (found there), or no setting (a session, a note, a showcase, a sound)
    constexpr float DESCRIPTION = 6.0F;
    std::vector<cluster::SettingHit> hits;
    if (cluster::trim(query).empty()) return hits;
    for (std::size_t p = 0; p < pages.size(); ++p) {
        if (pages[p].section == "overview" || pages[p].section == "debug") continue;
        for (std::size_t i = 0; i < pages[p].settings.size(); ++i) {
            const cluster::Setting& s = pages[p].settings[i];
            std::optional<float> name = cluster::match_words(query, s.label);
            for (const std::string& key: {s.key, s.section + "." + s.key}) {
                if (const std::optional<float> k = cluster::match_score(cluster::trim(query), key); k && (!name || *k < *name)) name = k;
                std::string spaced = key; // "shell_context" found by "shell context"
                std::replace_if(spaced.begin(), spaced.end(), [](const char c) {return c == '_' || c == '.';}, ' ');
                if (const std::optional<float> k = cluster::match_words(query, spaced); k && (!name || *k < *name)) name = k;
            }
            const std::optional<float> about = cluster::match_words(query, s.description);
            if (!name && !about) continue;
            const float described = about ? *about + DESCRIPTION : 1e9F;
            hits.push_back({p, i, name ? std::min(*name, described) : described, name && *name <= described});
        }
    }
    std::stable_sort(hits.begin(), hits.end(), [](const cluster::SettingHit& a, const cluster::SettingHit& b) {return a.score < b.score;});
    if (hits.size() > 50) hits.resize(50);
    return hits;
}

_cold void cluster::settings_write(const cluster::Config& config,
    const std::map<std::pair<std::string, std::string>, std::pair<cluster::Setting, std::string>>& changes)
{
    if (cluster::demo_enabled()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the demo: the settings are shown, not changed");
    // the settings of the code-mode skill: its own config.json (never config.toml)
    bool others = false;
    for (const auto &[where, change]: changes) {
        if (where.first == "codemode") cluster::codemode_setting_set(where.second, change.second);
        else if (where.first == "toolstate") cluster::tools_state_set(where.second, change.second); // <config>/tools.json, never config.toml
        else if (where.first == "tooldup") cluster::tools_duplicate_set(where.second, change.second); // the same file
        else others = true;
    }
    if (!others) return;
    // Line edit of config.toml: the value of "key = value" in its [section] is replaced (comment kept), a missing key
    // is added at the end of its section, a missing section at the end of the file; one writer at a time (a change read and written back: never lost)
    static std::mutex writing;
    const std::lock_guard<std::mutex> lock(writing);
    std::vector<std::string> lines;
    {
        std::ifstream in(config.path());
        std::string line;
        while (std::getline(in, line))
            lines.push_back(line);
    }
    for (const auto &[where, change]: changes) {
        const auto &[section, key] = where;
        if (section == "codemode" || section == "toolstate" || section == "tooldup") continue;
        const std::string value = encode_(change.first, change.second);
        std::size_t start = lines.size();
        std::size_t end = lines.size();
        for (std::size_t i = 0; i < lines.size(); ++i) {
            const std::string line = cluster::trim(lines[i]);
            if (line == "[" + section + "]") start = i;
            else if (start != lines.size() && i > start && line.starts_with("[")) {
                end = i;
                break;
            }
        }
        if (start == lines.size()) {
            lines.push_back("");
            lines.push_back("[" + section + "]");
            lines.push_back(key + " = " + value);
            continue;
        }
        bool done = false;
        for (std::size_t i = start + 1; i < end && !done; ++i) {
            const std::string line = cluster::trim(lines[i]);
            if (line.starts_with("#") || line.find('=') == std::string::npos) continue;
            if (cluster::trim(line.substr(0, line.find('='))) != key) continue;
            const std::size_t comment = comment_start_(lines[i]);
            const std::string before = key + " = " + value;
            if (comment == std::string::npos) lines[i] = before;
            else lines[i] = before + std::string(before.size() < comment ? comment - before.size() : 1, ' ') + lines[i].substr(comment);
            done = true;
        }
        if (!done) {
            std::size_t at = end;
            while (at > start + 1 && cluster::trim(lines[at - 1]).empty()) --at;
            lines.insert(lines.begin() + static_cast<long>(at), key + " = " + value);
        }
    }
    std::string text;
    for (const std::string& line: lines)
        text += line + "\n";
    // never a file it could not read at its next start: every other setting back to its default
    if (const std::string why = cluster::Config::check(text); !why.empty())
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "config.toml not written: " + why);
    cluster::write_text(config.path(), text);
}

/* the overview */
static std::mutex overview_mutex_;     // NOLINT: the state the core computed
static cluster::Json overview_json_;   // NOLINT

_cold void cluster::overview_status_set(const cluster::Json& status)
{
    std::lock_guard<std::mutex> lock(overview_mutex_);
    overview_json_ = status;
}

_cold cluster::Json cluster::overview_status_get(void)
{
    std::lock_guard<std::mutex> lock(overview_mutex_);
    return overview_json_.is_object() ? overview_json_ : cluster::Json::object();
}

/* the accounts */
static std::mutex accounts_mutex_;     // NOLINT: the cache of the core's answer
static cluster::Json accounts_json_;   // NOLINT

_cold void cluster::accounts_status_set(const cluster::Json& status)
{
    std::lock_guard<std::mutex> lock(accounts_mutex_);
    accounts_json_ = status;
}

_cold cluster::Json cluster::accounts_status_get(void)
{
    std::lock_guard<std::mutex> lock(accounts_mutex_);
    return accounts_json_.is_object() ? accounts_json_ : cluster::Json::object(); // nothing yet: no state
}

/* the keys */
_cold static const std::vector<std::string>& key_names_(void)
{
    static const std::vector<std::string> names = {"Enter", "Tab", "Escape", "Space", "Backspace", "Delete", "Insert", "Home", "End", "PageUp", "PageDown", "Up", "Down", "Left", "Right",
        "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12"};
    return names;
}

_cold static bool key_valid_(const std::string& key)
{
    // modifiers (Ctrl, Alt, Shift, each once) joined by +, then a key: one character (a letter, a digit, a sign, the plus itself: "+", "Ctrl++"), or a name of the list
    std::string modifiers;
    std::string last;
    if (key == "+") return true;
    if (key.size() >= 2 && key.back() == '+' && key[key.size() - 2] == '+') { // "Ctrl++": the plus is the key
        modifiers = key.substr(0, key.size() - 2);
        last = "+";
    } else {
        const std::size_t plus = key.rfind('+');
        modifiers = plus == std::string::npos ? std::string() : key.substr(0, plus);
        last = plus == std::string::npos ? key : key.substr(plus + 1);
    }
    std::set<std::string> used;
    if (!modifiers.empty() || key.find('+') != std::string::npos) {
        for (const std::string& m: cluster::split(modifiers, '+')) {
            if ((m != "Ctrl" && m != "Alt" && m != "Shift") || !used.insert(m).second) return false;
        }
    }
    if (last.size() == 1 && static_cast<unsigned char>(last[0]) > 32) return true;
    return std::find(key_names_().begin(), key_names_().end(), last) != key_names_().end();
}

_cold std::vector<std::string> cluster::setting_invalid_parts(const cluster::Setting& setting, const std::string& value)
{
    std::vector<std::string> bad;
    if (setting.section != "keys") return bad;
    for (const std::string& part: cluster::split(value, '|')) {
        const std::string key = cluster::trim(part);
        if (!key.empty() && !key_valid_(key)) bad.push_back(key);
    }
    return bad;
}

_cold static std::string key_canon_(const std::string& key)
{
    // a key in one spelling: its modifiers in the order Ctrl, Alt, Shift, its key in lower case (Return / Enter, Esc / Escape: one key)
    std::string modifiers;
    std::string last;
    if (key == "+") return "+";
    if (key.size() >= 2 && key.back() == '+' && key[key.size() - 2] == '+') {
        modifiers = key.substr(0, key.size() - 2);
        last = "+";
    } else {
        const std::size_t plus = key.rfind('+');
        modifiers = plus == std::string::npos ? std::string() : key.substr(0, plus);
        last = plus == std::string::npos ? key : key.substr(plus + 1);
    }
    std::set<std::string> held;
    for (const std::string& m: cluster::split(modifiers, '+'))
        if (!cluster::trim(m).empty()) held.insert(cluster::lower(cluster::trim(m)));
    last = cluster::lower(cluster::trim(last));
    if (last == "return") last = "enter";
    if (last == "esc") last = "escape";
    return (held.contains("ctrl") ? "ctrl+" : "") + std::string(held.contains("alt") ? "alt+" : "") + (held.contains("shift") ? "shift+" : "") + last;
}

_cold std::vector<std::pair<std::string, std::vector<std::string>>> cluster::setting_key_clashes(const std::map<std::string, std::string>& keys,
    const std::string& action)
{
    std::vector<std::pair<std::string, std::vector<std::string>>> clashes;
    const auto mine = keys.find(action);
    if (mine == keys.end()) return clashes;
    const std::function<bool(const std::string&)> graph = [](const std::string& name) {return name.starts_with("graph_");}; // the keys of the graph view: its own
    for (const std::string& part: cluster::split(mine->second, '|')) {
        const std::string key = cluster::trim(part);
        if (key.empty()) continue;
        const std::string canon = key_canon_(key);
        std::vector<std::string> others;
        for (const auto &[other, value]: keys) {
            if (other == action || graph(other) != graph(action)) continue;
            for (const std::string& theirs: cluster::split(value, '|'))
                if (!cluster::trim(theirs).empty() && key_canon_(cluster::trim(theirs)) == canon) {
                    others.push_back(other);
                    break;
                }
        }
        if (!others.empty()) clashes.emplace_back(key, others);
    }
    return clashes;
}

/* the suggestions of a text value */
_cold std::vector<std::string> cluster::setting_suggestions(const cluster::Config& config, const cluster::Setting& setting, const std::string& typed, const bool local)
{
    if (setting.kind != SettingKind::Text && setting.kind != SettingKind::List) return {};
    if (setting.section == "compaction" || (setting.key == "context" && (setting.section == "global" || setting.section == "sessions"))) {
        // the sizes offered (any other typed), "same as" for the types that have no key of before; a list: the size of the entry typed
        const std::size_t comma = setting.kind == SettingKind::List ? typed.rfind(',') : std::string::npos;
        const std::size_t equal = typed.rfind('=');
        const bool list = setting.kind == SettingKind::List;
        if (list && (equal == std::string::npos || (comma != std::string::npos && equal < comma))) return {};
        const std::string head = list ? typed.substr(0, equal + 1) : std::string();
        const std::string word = cluster::lower(cluster::trim(list ? typed.substr(equal + 1) : typed));
        std::vector<std::string> pool = cluster::context_sizes();
        if (setting.section == "compaction" && !list)
            for (const std::string& type: cluster::context_types())
                pool.push_back("same as " + type);
        std::vector<std::string> out;
        const bool whole = std::find(pool.begin(), pool.end(), cluster::trim(typed)) != pool.end(); // a value picked: the others offered again
        for (const std::string& choice: pool)
            if (whole || cluster::lower(choice).find(word) != std::string::npos) out.push_back(head + choice);
        return out;
    }
    // a list: the item being typed is the one completed, the others kept
    std::string head;
    std::string word = typed;
    if (setting.kind == SettingKind::List) {
        const std::size_t comma = typed.rfind(',');
        if (comma != std::string::npos) {
            head = typed.substr(0, comma + 1) + (typed.size() > comma + 1 && typed[comma + 1] == ' ' ? " " : "");
            word = cluster::trim(typed.substr(comma + 1));
        }
    }
    if (setting.section == "keys") { // the last alternative: its modifiers kept, then the modifiers left and the keys
        const std::size_t bar = typed.rfind('|');
        const std::string before = bar == std::string::npos ? std::string() : typed.substr(0, bar + 1);
        const std::string alternative = cluster::trim(bar == std::string::npos ? typed : typed.substr(bar + 1));
        const std::size_t plus = alternative.rfind('+');
        const std::string modifiers = plus == std::string::npos ? std::string() : alternative.substr(0, plus + 1);
        const std::string last = plus == std::string::npos ? alternative : alternative.substr(plus + 1);
        std::vector<std::string> pool;
        for (const char* modifier: {"Ctrl", "Alt", "Shift"})
            if (modifiers.find(std::string(modifier) + "+") == std::string::npos) pool.push_back(modifier);
        for (const std::string& name: key_names_())
            pool.push_back(name);
        std::vector<std::pair<float, std::string>> found;
        for (const std::string& name: pool) {
            if (last.empty()) found.emplace_back(0.0F, name);
            else if (const std::optional<float> score = cluster::match_score(last, name)) found.emplace_back(*score, name);
        }
        std::stable_sort(found.begin(), found.end(), [](const std::pair<float, std::string>& a, const std::pair<float, std::string>& b) {return a.first < b.first;});
        std::vector<std::string> out;
        for (std::size_t i = 0; i < found.size() && out.size() < 8; ++i) {
            const bool modifier = found[i].second == "Ctrl" || found[i].second == "Alt" || found[i].second == "Shift";
            const std::string whole = before + (before.empty() || before.back() != '|' ? "" : "") + modifiers + found[i].second + (modifier ? "+" : "");
            if (whole != typed) out.push_back(whole);
        }
        return out;
    }
    const std::string key = setting.key;
    const std::string lowered = [&key]() {std::string s = key; std::transform(s.begin(), s.end(), s.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));}); return s;}();
    const std::function<bool(const char*)> ends = [&lowered](const char* tail) {return lowered.size() >= std::string(tail).size() && lowered.compare(lowered.size() - std::string(tail).size(), std::string::npos, tail) == 0;};
    std::vector<std::string> pool;
    bool names = true; // ranked by the matching; a path or a program: the entries of the folder / PATH starting with the word
    if (ends("cwd") || ends("dir") || ends("folder") || ends("path") || ends("file") || ends("editor") || setting.section == "commands" || ends("command") || ends("terminal")) {
        if (!local) return {};
        const bool program = setting.section == "commands" || ends("command") || ends("editor") || ends("terminal");
        const bool pathy = word.find('/') != std::string::npos || word.starts_with("~") || word.starts_with(".");
        if (!program || pathy) { // a path: the folder typed, its entries
            std::string dirPart = word.substr(0, word.rfind('/') == std::string::npos ? 0 : word.rfind('/') + 1);
            const std::string base = word.substr(dirPart.size());
            std::error_code error;
            const std::filesystem::path folder = dirPart.empty() ? std::filesystem::path(".") : cluster::expand_home(dirPart);
            for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator(folder, std::filesystem::directory_options::skip_permission_denied, error)) {
                const std::string name = entry.path().filename().string();
                if (!base.starts_with(".") && name.starts_with(".")) continue;
                if (name.compare(0, base.size(), base) != 0) continue;
                const bool directory = entry.is_directory(error);
                if (!directory && (ends("cwd") || ends("dir") || ends("folder"))) continue; // a folder wanted
                pool.push_back(dirPart + name + (directory ? "/" : ""));
                if (pool.size() >= 200) break;
            }
            std::sort(pool.begin(), pool.end());
            names = false;
        } else { // a program: the executables of the PATH
            const char* path = std::getenv("PATH");
            std::set<std::string> seen;
            for (const std::string& dir: cluster::split(path != nullptr ? path : "", ':')) {
                std::error_code error;
                for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator(dir, std::filesystem::directory_options::skip_permission_denied, error))
                    if (seen.size() < 6000 && entry.is_regular_file(error) && ::access(entry.path().c_str(), X_OK) == 0) seen.insert(entry.path().filename().string());
            }
            pool.assign(seen.begin(), seen.end());
        }
    } else if (lowered.find("model") != std::string::npos) {
        pool.clear(); // Claude's, as Claude Code last told them (else the known ones)
        if (const std::optional<cluster::Provider> claude = cluster::Auth(config).find("anthropic"))
            for (const auto &[model, description]: cluster::model_choices(config, *claude))
                pool.push_back(model);
    } else if (lowered.find("provider") != std::string::npos || lowered.find("backend") != std::string::npos) {
        pool = {"claude"}; // the drivers, then every provider known: the logins and the API ones (anthropic-api, openrouter, deepseek...), the own ones of config.toml too
        for (const cluster::Provider& provider: cluster::Auth(config).providers())
            if (provider.driver != "voice" && provider.driver != "image" && std::find(pool.begin(), pool.end(), provider.name) == pool.end()) pool.push_back(provider.name);
    } else if (ends("effort") || ends("efforts")) {
        pool = {"low", "medium", "high", "xhigh", "max"};
    } else if (ends("shell") || ends("frontend")) {
        pool = {"tty", "gui", "web"};
    }
    if (pool.empty()) return {};
    std::vector<std::pair<float, std::string>> ranked;
    for (const std::string& item: pool) {
        if (word.empty()) {
            ranked.emplace_back(0.0f, item);
        } else if (!names) {
            ranked.emplace_back(0.0f, item);
        } else if (const std::optional<float> score = cluster::match_score(word, item)) {
            ranked.emplace_back(*score, item);
        }
    }
    std::stable_sort(ranked.begin(), ranked.end(), [](const std::pair<float, std::string>& a, const std::pair<float, std::string>& b) {return a.first < b.first;});
    std::vector<std::string> out;
    for (std::size_t i = 0; i < ranked.size() && i < 8; ++i)
        if (head + ranked[i].second != typed) out.push_back(head + ranked[i].second);
    return out;
}

/* the protected settings */
_cold bool cluster::setting_protected(const std::string& section, const std::string& key)
{
    // a shell / a program run as the user, the web opened wider, the permissions of the agents, the tools of the global session
    static const std::set<std::string> keys = {"web.shell", "web.settings", "web.tty_port", "web.tty_remote_port", "web.discovery", "web.app", "usage.transcripts", "web.remote", "web.remote_host", "web.remote_port", "web.approve", "web.https", "web.enabled", "web.port",
        "agent.permission_mode", "agent.allow_bypass", "agent.extra_args", "agent.work_method", "agent.orchestration", "agent.workflow", "agent.work_method_text", "agent.work_method_detect", "agent.work_method_every", "global.permission_mode", "sessions.bypass_to_global", "sessions.global_prompts", "sessions.rewrite_global_prompt", "sessions.rewrite_sessions_prompt", "sessions.global_answers", "sessions.global_fork", "sessions.global_edit", "agent.global_pin", "agent.taxonomy_edit", "agent.sub_read", "agent.sub_tasks", "agent.sub_schedules", "agent.sub_spawn", "agent.sub_spawn_cap", "agent.sub_pin", "global.leads", "global.max_leads", "sessions.session_policy", "sessions.annex_to_global",
        "mcp.servers", "mcp.shared", "orchestrator.sub_add", "orchestrator.sub_kill_own", "orchestrator.sub_see_others", "orchestrator.kill_on_oom", "orchestrator.memory_guard", "orchestrator.guard_free_mb", "ui.editor", "ui.image_viewer", "ui.terminal", "user.editor", "service.terminal", "service.python", "service.frontend", "voice.listen_command", "voice.say_command",
        // the path of a file the global session may then read and write (config_read, config_write): ~/.bashrc, ~/.ssh/id_rsa
        "voice.words", "voice.vocabulary", "global.prompt", "sessions.prompt",
        "codemode.sandbox"}; // the scripts of the code-mode skill out of the OS sandbox: with the rights of the user
    return section == "commands" || section == "mcp_tools" || section == "plugins" || section.starts_with("plugins.") || section == "tooldup" || section == "limits" || section == "policy" || section == "attachments" || section == "images"
        || (section == "sessions" && key == "budget_usd") || keys.contains(section + "." + key);
}

_cold std::vector<std::string> cluster::protected_changes(const std::string& oldToml, const std::string& newToml)
{
    // the protected settings whose value differs between two config.toml texts (unparsable: everything counts as changed)
    std::vector<std::string> changed;
    toml::table before;
    toml::table after;
    try {
        before = toml::parse(oldToml);
        after = toml::parse(newToml);
    } catch (const toml::parse_error&) {
        return {"config.toml (unreadable)"};
    }
    const std::function<std::string(const toml::table&, const std::string&, const std::string&)> value = [](const toml::table& table, const std::string& section, const std::string& key) {
        const toml::node* node = table.at_path(section + "." + key).node();
        if (node == nullptr) return std::string();
        std::ostringstream out;
        out << toml::node_view<const toml::node>(node);
        return out.str();
    };
    std::set<std::string> keys;
    for (const char* section: {"web", "agent", "global", "sessions", "mcp", "ui", "user", "service", "voice", "usage", "limits", "policy", "orchestrator", "attachments"})
        for (const toml::table* table: {before.at_path(section).as_table(), after.at_path(section).as_table()})
            if (table != nullptr)
                for (const auto &[key, node]: *table)
                    if (cluster::setting_protected(section, std::string(key.str()))) keys.insert(std::string(section) + "." + std::string(key.str()));
    for (const char* section: {"commands", "mcp_tools"})
        for (const toml::table* table: {before.at_path(section).as_table(), after.at_path(section).as_table()})
            if (table != nullptr)
                for (const auto &[key, node]: *table)
                    keys.insert(std::string(section) + "." + std::string(key.str()));
    {
        // the plugins: code of repositories run as the user (their links, their ticks)
        std::ostringstream a;
        std::ostringstream b;
        if (const toml::table* t = before.at_path("plugins").as_table()) a << *t;
        if (const toml::table* t = after.at_path("plugins").as_table()) b << *t;
        if (a.str() != b.str()) changed.push_back("plugins");
    }
    for (const std::string& path: keys) {
        const std::size_t dot = path.find('.');
        if (value(before, path.substr(0, dot), path.substr(dot + 1)) != value(after, path.substr(0, dot), path.substr(dot + 1))) changed.push_back(path);
    }
    return changed;
}

_cold bool cluster::web_may(const cluster::Config& config, const std::string& section)
{
    // a device of the web page: the sections it may change ([web] settings: "all", or the sections)
    for (const std::string& s: config.web.settings)
        if (s == "all" || s == section) return true;
    return false;
}
