/**************************************************************\
Edition:
##  @date 04/12/2026 by @author Tsukini

File Name:
##  @file CodeExternal.hpp

File Description:
##  The code-mode skill of this computer (the external engine: ~/.claude/skills/code-mode, its home ~/.local/share/codemode):
##  its stats by period, its settings (config.json), its profiles (the notes per kind of server, with an optional mode:),
##  and the route of each custom MCP server of the global session - profile > source > global default > auto
\**************************************************************/

#ifndef CODEEXTERNAL_H
    #define CODEEXTERNAL_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>                // _cold, _nodiscard

    /* project */
    #include "../base/Types.hpp"              // cluster::Json

    /* type */
    #include <filesystem>                     // std::filesystem::path
    #include <string>                         // std::string
    #include <vector>                         // std::vector

namespace cluster { // namespace start

class Config;

//----------------------------------------------------------------//
/* STRUCT */

// A profile of the code mode: header lines tools: / server: / mode: / connection:, then ---, then the notes
struct CodeProfile {
    std::string name;
    std::vector<std::string> tools;         // it applies when the server has one of these tools
    std::vector<std::string> server;        // or when its name matches one of these patterns (*blender*)
    std::string mode;                       // "" | auto | internal | external | direct: the route of the servers it applies to
    bool shipped = false;                   // the skill's own (a copy in the user's folder replaces it)
    std::filesystem::path path;
    std::string text;                       // the whole file
};

// The route of a custom server and what decided it
struct CodeRoute {
    std::string mode = "auto";              // auto | internal | external | direct
    std::string by = "auto";                // profile <name> | source | global | auto
};

//----------------------------------------------------------------//
/* FUNCTION */

/* the engine */
_cold _nodiscard std::filesystem::path codemode_script(void);       // its codemode.py, empty when the skill is not installed
_cold _nodiscard std::filesystem::path codemode_home(void);         // CODEMODE_HOME, else $XDG_DATA_HOME/codemode, else ~/.local/share/codemode
_cold _nodiscard cluster::Json codemode_config(void);               // config.json: the values set (the rest: its defaults)
// one of its settings as the settings page shows it: priority (tokens), sandbox (false), remind_after / compress_over_tokens (0: the preset)
_cold _nodiscard std::string codemode_setting(const std::string& key);
_cold void codemode_setting_set(const std::string& key, const std::string& value); // "0" / "": back to the default of the priority
// its stats for a period (1d | 7d | 30d | all): the last ones read (never waits, read again in the background past 60 s; wait: read now)
_cold _nodiscard cluster::Json codemode_stats(const std::string& period, const bool wait = false);
// the servers of xcluster it drives (servers.json, origin "xcluster"): the external ones put there, the others taken back
_cold void codemode_servers_sync(const cluster::Json& external);
// its MCP server for the global session (python3 codemode.py serve): null when Claude Code gives it already (user scope) or not installed
_cold _nodiscard cluster::Json codemode_entry(void);

/* the profiles */
_cold _nodiscard std::vector<cluster::CodeProfile> code_profiles(void);           // the skill's, then the user's (same name wins)
_cold _nodiscard inline std::filesystem::path code_profiles_dir(void) {return cluster::codemode_home() / "profiles";}; // the user's: <home>/profiles
// a profile written in the user's folder (its header checked: tools: or server:, a known mode:, then ---); its path
_cold std::filesystem::path code_profile_write(const std::string& name, const std::string& text);
_cold _nodiscard bool code_profile_applies(const cluster::CodeProfile& profile, const std::string& server, const std::vector<std::string>& tools);

/* the routes */
_cold _nodiscard inline bool code_route_known(const std::string& mode) {return mode == "auto" || mode == "internal" || mode == "external" || mode == "direct";};
// the route asked for a custom server: the mode: of a profile that applies, its [mcp_sources] entry, [mcp] code_default; auto when none
_cold _nodiscard cluster::CodeRoute code_route(const cluster::Config& config, const std::string& server, const std::vector<std::string>& tools = {});
// every custom server of [mcp] servers -> its route ("name=mode by" lines): what a change of the routing compares
_cold _nodiscard std::string code_routes_text(const cluster::Config& config);

} // namespace end

#endif /* CODEEXTERNAL_H */
