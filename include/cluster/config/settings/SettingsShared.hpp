/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file SettingsShared.hpp

File Description:
##  The settings: what its .cpp files share (private)
\**************************************************************/

#ifndef SETTINGSSHARED_H
    #define SETTINGSSHARED_H
    #define _Exception
    #define _Attribute
    #include <utils/utils.hpp>                         // _cold, utils::exception::*
    #include "cluster/orchestrator/Orchestrator.hpp"   // cluster::Orchestrator, cluster::orchestrator_settings_page
    #include "cluster/voice/VoiceEngines.hpp"          // cluster::voice_engine_help
    #include "cluster/tools/CodeExternal.hpp"          // cluster::codemode_setting_set
    #include "cluster/tools/ToolManager.hpp"           // cluster::tools_state_set, cluster::tools_duplicate_set, cluster::tools_settings_page
    #include "cluster/voice/Vocabulary.hpp"            // Vocabulary.hpp
    #include "cluster/config/Settings.hpp"             // cluster::SettingKind, cluster::SettingsPage, cluster::Setting, cluster::Behaviour, ...
    #include "cluster/session/Context.hpp"             // cluster::context_choice, context_override, context_measured
    #include "cluster/config/Profiles.hpp"             // cluster::SettingsProfile, PROFILES_TRASH_DAYS, cluster::profiles_list
    #include "cluster/session/Display.hpp"             // cluster::took
    #include "cluster/desktop/Machine.hpp"             // cluster::projects, cluster::machine_age
    #include "cluster/tools/CodeMode.hpp"              // cluster::CodeMode
    #include "cluster/manager/Method.hpp"              // cluster::MethodPreset
    #include "cluster/tools/Plugins.hpp"               // cluster::PluginItem, cluster::PluginRepo, cluster::plugin_slug, cluster::plugins_index
    #include "cluster/agent/Models.hpp"                // Models.hpp
    #include "cluster/tools/Skills.hpp"                // cluster::skill_create, cluster::SkillInfo, cluster::skills_list, cluster::skill_check, ...
    #include "cluster/usage/Usage.hpp"                 // cluster::File, cluster::Transcripts, cluster::percent_note
    #include "cluster/control/Mcp.hpp"                 // cluster::mcp_tools
    #include "cluster/base/Match.hpp"                  // cluster::match_score, cluster::match_words
    #include "cluster/base/Tools.hpp"                  // cluster::trim, cluster::debug, cluster::split, cluster::lower, ...
    #include "cluster/base/Types.hpp"                  // cluster::Json, cluster::context, cluster::Permission, cluster::Task, ...
    #include "cluster/agent/Auth.hpp"                  // cluster::Provider, cluster::Auth, cluster::AuthKind
    #include "cluster/app/Demo.hpp"                    // cluster::demo_enabled
    #include "cluster/app/Name.hpp"                    // cluster::display_named, cluster::name_check
    #include <toml++/toml.hpp>                         // toml
    #include <filesystem>                              // std::filesystem
    #include <algorithm>                               // std::find_if, std::find, std::stable_sort, std::count_if, ...
    #include <unistd.h>                                // read, access, close, sleep, ...
    #include <fstream>                                 // std::ifstream
    #include <sstream>                                 // std::ostringstream
    #include <iomanip>                                 // std::setprecision
    #include <memory>                                  // std::shared_ptr, std::make_shared
    #include <mutex>                                   // std::mutex, std::lock_guard
    #include <set>                                     // std::set

namespace cluster::settings_detail { // namespace start

/* tools */
_cold std::string join_(const std::vector<std::string>& list);

_cold std::string number_(const double value);

} // namespace end
#endif /* SETTINGSSHARED_H */
