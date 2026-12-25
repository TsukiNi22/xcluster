/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Settings.hpp

File Description:
##  Settings page (BIOS-like) of xcluster: every option of
##  config.toml with its kind, and the writing of the changes in
##  the file (its comments kept)
\**************************************************************/

#ifndef CLUSTER_SETTINGS_H
    #define CLUSTER_SETTINGS_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>        // _cold, _nodiscard
    #include "../base/Types.hpp"      // cluster::Json
    #include "Config.hpp"             // cluster::Config
    #include <functional>             // std::function
    #include <string>                 // std::string
    #include <vector>                 // std::vector
    #include <map>                    // std::map

namespace cluster { // namespace start
class Manager;
//----------------------------------------------------------------//
/* ENUM */

enum class SettingKind {
    Bool,
    Int,
    Float,
    Text,
    Choice,
    List,       // comma separated in the page, a TOML array in the file
    Action,     // not an option: Enter runs it (its key names it), its value is a status
};

//----------------------------------------------------------------//
/* STRUCT */

struct Setting {
    std::string section;                // page / TOML table ("ui", "agent"...)
    std::string key;
    std::string label;
    cluster::SettingKind kind = cluster::SettingKind::Text;
    std::vector<std::string> choices;   // Choice
    std::string description;
    bool restart = false;               // applied at the next start only
    std::function<std::string(const cluster::Config&)> value;   // current value, as shown
    std::function<std::string(const std::string&)> choiceHelp{}; // Choice: the help of a value (shown with the description)
    std::function<std::string(const std::string&)> danger{};     // a value to confirm first: its warning (empty: safe)
    std::function<std::string(const cluster::Config&)> greyed{}; // no effect with the other settings of the moment: why (shown greyed, still editable)
};

struct SettingsPage {
    std::string section;
    std::string title;
    std::vector<cluster::Setting> settings;
};

struct Requirement {
    std::string problem;            // what this value needs and is missing, empty: fine
    std::string package;            // the package installing it, empty: done by hand (told in problem)
};

struct Behaviour {                      // a setting that changes what an agent does: its change told to the sessions it concerns
    std::string key;                    // section.key; file.global_prompt / file.sessions_prompt: the text of a system prompt file
    std::string audience;               // global | subs | all
    bool restart = false;               // taken by an agent at its start only (its tools, its system prompt): told, then started again
    std::string theme;                  // its group on the Overview page
};

struct SettingHit {
    std::size_t page = 0;       // in the pages searched
    std::size_t item = 0;       // in its page
    float score = 0.0F;         // lower: closer
    bool name = true;           // matched by its name (its label, its key); false: by its description only
};

//----------------------------------------------------------------//
/* FUNCTION */

_cold _nodiscard std::vector<cluster::SettingsPage> settings_pages(const cluster::Config& config);
_cold _nodiscard std::string setting_next(const cluster::Setting& setting, const std::string& value, const int step); // Bool / Choice / Int / Float
// The values a text setting takes, for what is typed so far (models, providers, folders, files, programs; a list: the last item), the closest first;
// each one is the whole new value
// The alternatives of a key setting (separated by |) that are not a key (Ctrl+Shift+Q is, Ctrl+Foo is not); none for the other settings
_cold _nodiscard std::vector<std::string> setting_invalid_parts(const cluster::Setting& setting, const std::string& value);
// The alternatives of the keys of an action also given to another action of the same view (the graph has its own keys), each with those
// actions; keys: every action and its keys as shown (the changes not saved yet included). Ctrl+Shift+T and Shift+Ctrl+T, q and Q: the same key
_cold _nodiscard std::vector<std::pair<std::string, std::vector<std::string>>> setting_key_clashes(const std::map<std::string, std::string>& keys,
    const std::string& action);
// local: the folders / files / programs of this computer too (never for the web page: names only)
_cold _nodiscard std::vector<std::string> setting_suggestions(const cluster::Config& config, const cluster::Setting& setting, const std::string& typed, const bool local = true);
_cold _nodiscard std::string setting_check(const cluster::Setting& setting, const std::string& value); // error message, empty: valid
_cold bool settings_set(const cluster::Config& config, const std::string& section, const std::string& key, const std::string& value);
// the settings matching a text: their name (c2dmp-hsm, [ui] matching) far before their description, the closest first
_cold _nodiscard std::vector<cluster::SettingHit> settings_search(const std::vector<cluster::SettingsPage>& pages, const std::string& query);
_cold _nodiscard inline std::string setting_danger(const cluster::Setting& setting, const std::string& value) {return setting.danger ? setting.danger(value) : std::string();}; // its warning, empty: safe
// Requirements.cpp: what a setting needs with this value, its package; installed by the password window of the desktop
_cold _nodiscard cluster::Requirement setting_requirement(cluster::Manager& manager, const cluster::Setting& setting, const std::string& value);
_cold _nodiscard std::vector<std::string> install_command(const std::string& package);   // dnf / apt-get / pacman / zypper, empty: none
_cold _nodiscard std::string install_package(const std::string& package, cluster::Manager* manager = nullptr); // pkexec (its popup): its error, empty: ok
// the settings only the user changes (a shell, the web open to the Internet, a program run as the user...): never by the
// global session (MCP: settings_set, config_write) - it asks the user to change them in the settings page
// the Code mode page (CodeMode-Settings.cpp): the stats of the code modes for a period, the settings of the code-mode skill, the route of each server, the profiles
_cold _nodiscard cluster::SettingsPage code_mode_settings_page(const cluster::Config& config);
// the Aliases page (Aliases.cpp): what the sessions decide, then every alias of the shell, the ones to decide first
_cold _nodiscard cluster::SettingsPage aliases_settings_page(void);
_cold _nodiscard bool setting_protected(const std::string& section, const std::string& key);
_cold _nodiscard bool web_may(const cluster::Config& config, const std::string& section);   // a device of the web page may change this section ([web] settings)
inline constexpr const char* WEB_READ_ONLY = "read only from the web page: the computer allows it in its settings (Web > Settings from the page)";
_cold _nodiscard std::vector<std::string> protected_changes(const std::string& oldToml, const std::string& newToml); // "section.key" changed
_cold void settings_write(const cluster::Config& config, const std::map<std::pair<std::string, std::string>, std::pair<cluster::Setting, std::string>>& changes);

// A special page of the settings (Overview, Debug): at the end, its tabs on a line of their own (the web page: a group of its own)
_nodiscard inline bool settings_special(const std::string& section) {return section == "overview" || section == "code_mode" || section == "debug";};
// The settings that change what an agent does, in the order of the Overview page; one of them (null: not one)
_cold _nodiscard const std::vector<cluster::Behaviour>& behaviour_settings(void);
_cold _nodiscard const cluster::Behaviour* setting_behaviour(const std::string& key);
// The state the Overview page shows (computed by the core: the sessions told or behind, the notes given), read by every interface
_cold void overview_status_set(const cluster::Json& status);
_cold _nodiscard cluster::Json overview_status_get(void);
_cold _nodiscard std::string overview_waits(const std::string& session); // why a setting waits in a session, "" when none

// The state of the providers and the spending (computed by the core, read by every interface: the Accounts page)
_cold void accounts_status_set(const cluster::Json& status);
_cold _nodiscard cluster::Json accounts_status_get(void);

} // namespace end

#endif /* CLUSTER_SETTINGS_H */
