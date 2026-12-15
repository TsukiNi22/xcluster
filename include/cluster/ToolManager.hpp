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
    #include <utils/utils.hpp>              // _cold, _nodiscard

    /* project */
    #include "Config.hpp"                   // cluster::Config
    #include "Types.hpp"                    // cluster::Json

    /* type */
    #include <string>                       // std::string
    #include <vector>                       // std::vector
    #include <map>                          // std::map
    #include <set>                          // std::set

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
};

struct ToolsView {
    std::vector<cluster::ToolItem> items;   // each server then its tools, then the skills
    long historyDays = 0;                   // the days the stats hold
    bool autoActs = false;                  // auto mode with stats enough
};

//----------------------------------------------------------------//
/* FUNCTION */

// The view of now (cached a minute, made again at once after a change of a state, of the catalog or of the [tools] settings)
_cold _nodiscard cluster::ToolsView tools_view(const cluster::Config& config);

// The states set by hand (<config>/tools.json); "auto" removes one
_cold _nodiscard std::map<std::string, std::string> tools_states(void);
_cold void tools_state_set(const std::string& name, const std::string& state);

// The init of a claude session: its tools (the MCP ones kept) and skills added to the catalog (<data>/tools-catalog.json)
_cold void tools_catalog_note(const std::vector<std::string>& tools, const std::vector<std::string>& skills);

// The items hidden (manual) that a prompt names: a tool by its name (mcp__s__t, s__t, t with a _), a connector by its name, a skill by /name
// (or its name with a - or :); a server named gives its tools
_cold _nodiscard std::set<std::string> tools_named(const cluster::ToolsView& view, const std::string& text);

// What the agents are refused: {"deny": [tool or mcp__<server>...], "skills": {name: off | user-invocable-only}}, the items of lifted given
_cold _nodiscard cluster::Json tools_flags(const cluster::ToolsView& view, const std::set<std::string>& lifted);

// The name of a call in the stats: Skill -> Skill:<its skill>, the others as they are
_cold _nodiscard std::string tools_stat_name(const std::string& tool, const cluster::Json& input);

// The Tools page of the settings: the [tools] options, then a line per server, tool and skill (section toolstate: auto | on | off | manual)
_cold _nodiscard cluster::SettingsPage tools_settings_page(const cluster::Config& config);

// The skillOverrides of the user's own settings for a folder (user < project < local): what a skill goes back to when xcluster lets it go
_cold _nodiscard std::map<std::string, std::string> tools_user_skills(const std::string& cwd);

} // namespace end
#endif /* TOOLMANAGER_H */
