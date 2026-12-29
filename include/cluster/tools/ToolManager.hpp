/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 15/12/2026 by @author Tsukini

File Name:
##  @file ToolManager.hpp

File Description:
##  The tool / skill manager: every MCP tool and skill the sessions were given (a catalog), its calls over a period (stats.jsonl),
##  a tag (new, useless, rare, normal, often) and a state (on, off, manual: hidden from the model, given for a turn when the prompt
##  names it), set by hand or by the auto mode; applied live to the claude sessions (apply_flag_settings: permissions.deny, skillOverrides)
\**************************************************************/

#ifndef TOOLMANAGER_H
    #define TOOLMANAGER_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>                   // _cold, _nodiscard

    /* project */
    #include "../config/Config.hpp"              // cluster::Config
    #include "../base/Types.hpp"                 // cluster::Json

    /* type */
    #include <filesystem>                        // std::filesystem::path
    #include <cstdint>                           // std::uint64_t
    #include <string>                            // std::string
    #include <vector>                            // std::vector
    #include <map>                               // std::map
    #include <set>                               // std::set

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* DEFINE */

struct SettingsPage;

constexpr std::size_t TOOLS_BIG_SERVER = 40;    // a server with more tools: the ones used, named or set listed on the page, the others set with it

//----------------------------------------------------------------//
/* STRUCT */

struct ToolItem {
    std::string name;                   // mcp__<server>__<tool> | mcp__<server> (a whole server) | a skill
    std::string kind;                   // mcp | server | skill
    std::string server;                 // mcp, server: the key of its server (xcluster, claude_ai_Gmail...)
    long calls = 0;                     // over the period (a server: its tools together)
    long named = 0;                     // named in a prompt (a skill: typed as /name too) over the period
    long tools = 0;                     // a server: its tools known
    std::string tag;                    // new | useless | rare | normal | often
    std::string state = "auto";         // the choice of the user: auto | on | off | manual
    std::string effective = "on";       // what applies: on | off | manual (a server: mixed too)
    std::string why;                    // where the effective state comes from
    bool listed = true;                 // on the settings page (a tool of a big server: when used, named or set)
    std::string duplicate;              // a skill found in two places: identical | different ("" alone)
    std::string note;                   // what the duplicates choice says of it
};

struct SkillCopy {
    std::string name;                   // as the agents list it: <skill> | <plugin>:<skill>
    std::string plugin;                 // "": a personal skill, else <plugin>@<marketplace>
    std::string file;                   // its SKILL.md, links resolved
    std::uint64_t hash = 0;             // of that file
    long tokens = 0;                    // its line of the skills list (name, description), 0 when not told to the model
};

struct SkillPlugin {
    std::string key;                    // <plugin>@<marketplace>
    std::vector<std::string> skills;    // as listed
    bool other = false;                 // it holds more than skills (hooks, agents, commands, MCP)
};

struct SkillDisk {
    std::vector<cluster::SkillCopy> copies;     // the personal skills then the ones of the enabled plugins
    std::vector<cluster::SkillPlugin> plugins;  // the enabled plugins with skills
};

struct SkillPair {
    std::string base;                           // the name after plugin:
    bool identical = false;                     // every copy has the same SKILL.md
    std::string keep;                           // the copy kept ("both": every copy)
    std::vector<cluster::SkillCopy> copies;     // the recommended one first
};

struct Duplicates {
    std::vector<cluster::SkillPair> pairs;
    std::set<std::string> off;                  // the personal copies turned off
    std::set<std::string> plugins;              // the plugins switched off (every skill of theirs kept elsewhere)
    std::map<std::string, std::string> left;    // a copy not kept that stays -> why
    long tokens = 0;                            // of the skills list saved in each session
    long repeated = 0;                          // of the copies besides the first of each pair
};

struct ToolsView {
    std::vector<cluster::ToolItem> items;   // each server then its tools, then the skills
    long historyDays = 0;                   // the days the stats hold
    bool autoActs = false;                  // auto mode with stats enough
    cluster::Duplicates duplicates;         // what the duplicates choice would do (applied when dedup)
    bool dedup = false;                     // [tools page] the copies not kept turned off
};

//----------------------------------------------------------------//
/* FUNCTION */

// The view of now (cached a minute, made again at once after a change of a state, of the catalog or of the [tools] settings)
_cold _nodiscard cluster::ToolsView tools_view(const cluster::Config& config);

// The states set by hand (<config>/tools.json); "auto" removes one
_cold _nodiscard std::map<std::string, std::string> tools_states(void);
_cold void tools_state_set(const std::string& name, const std::string& state);

// The choices on the duplicate skills (<config>/tools.json): "duplicates" on | off (off: the copies not kept turned off),
// keep:<skill> a copy's name | both
_cold void tools_duplicate_set(const std::string& key, const std::string& value);

// Claude Code's own directory (CLAUDE_CONFIG_DIR, ~/.claude)
_cold _nodiscard std::filesystem::path claude_home(void);

// The skills read on disk: the personal ones and the ones of the plugins the user's settings enable
_cold _nodiscard cluster::SkillDisk skills_on_disk(const std::filesystem::path& home);

// The skills of the same name in two places, and what turning the copies off does: keep (skill -> copy kept), states (set by hand, they win).
// Nothing is applied: a plan
_cold _nodiscard cluster::Duplicates duplicates_plan(const cluster::SkillDisk& disk, const std::map<std::string, std::string>& keep,
    const std::map<std::string, std::string>& states);

// The init of a claude session: its tools (the MCP ones kept) and skills added to the catalog (<data>/tools-catalog.json)
_cold void tools_catalog_note(const std::vector<std::string>& tools, const std::vector<std::string>& skills);

// The items hidden (manual) that a prompt names: a tool by its name (mcp__s__t, s__t, t with a _), a connector by its name, a skill by /name
// (or its name with a - or :); a server named gives its tools
_cold _nodiscard std::set<std::string> tools_named(const cluster::ToolsView& view, const std::string& text);

// What the agents are refused: {"deny": [tool or mcp__<server>...], "skills": {name: off | user-invocable-only}}, the items of lifted given
_cold _nodiscard cluster::Json tools_flags(const cluster::ToolsView& view, const std::set<std::string>& lifted);

// What a session is told of the MCP tools hidden from it (a call of one answers "no such tool": not broken, the user turns it back
// on), empty when none
_cold _nodiscard std::string tools_hidden_note(const cluster::ToolsView& view);

// The name of a call in the stats: Skill -> Skill:<its skill>, the others as they are
_cold _nodiscard std::string tools_stat_name(const std::string& tool, const cluster::Json& input);

// The Tools page of the settings: the [tools] options, then a line per server, tool and skill (section toolstate: auto | on | off | manual)
_cold _nodiscard cluster::SettingsPage tools_settings_page(const cluster::Config& config);

// The skillOverrides of the user's own settings for a folder (user < project < local): what a skill goes back to when xcluster lets it go
_cold _nodiscard std::map<std::string, std::string> tools_user_skills(const std::string& cwd);

} // namespace end
#endif /* TOOLMANAGER_H */
