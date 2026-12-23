/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file ManagerShared.hpp

File Description:
##  Manager of the sessions: what its .cpp files share (private)
\**************************************************************/

#ifndef MANAGERSHARED_H
    #define MANAGERSHARED_H
    #define _Exception
    #define _Attribute
    #include <utils/utils.hpp>                         // _cold, _nodiscard, utils::exception::*
    #include "cluster/orchestrator/Orchestrator.hpp"   // GLOBAL_ID
    #include "cluster/session/Attachments.hpp"         // cluster::json, cluster::attach_purge
    #include "cluster/tools/CodeExternal.hpp"          // cluster::code_route, cluster::codemode_script, cluster::codemode_servers_sync, cluster::codemode_entry
    #include "cluster/session/Display.hpp"             // cluster::took, cluster::continue_text
    #include "cluster/config/Settings.hpp"             // cluster::SettingKind, cluster::Setting, cluster::settings_set, cluster::settings_write, ...
    #include "cluster/manager/Manager.hpp"             // cluster::Manager, GLOBAL_ID, cluster::cache_ttl, cluster::Notice, ...
    #include "cluster/session/Context.hpp"             // cluster::context_cap
    #include "cluster/desktop/Machine.hpp"             // cluster::MachineProgress, cluster::projects, cluster::machine_scan, cluster::resolve_folder, ...
    #include "cluster/manager/Method.hpp"              // cluster::method_text
    #include "cluster/tools/Plugins.hpp"               // cluster::plugin_slug, cluster::plugin_auto, cluster::PluginRepo, cluster::PluginSetup, ...
    #include "cluster/tools/Skills.hpp"                // cluster::skills_link
    #include "cluster/session/Tree.hpp"                // cluster::SessionKind, cluster::kind_name, cluster::kind_of, cluster::KindView, ...
    #include "cluster/app/Showcase.hpp"                // cluster::showcase
    #include "cluster/agent/Models.hpp"                // cluster::effort_levels_of
    #include "cluster/usage/Stats.hpp"                 // cluster::stats_refresh
    #include "cluster/control/Mcp.hpp"                 // cluster::mcp_servers
    #include "cluster/usage/Usage.hpp"                 // cluster::File, cluster::Price, cluster::price_of
    #include "cluster/ui/Actions.hpp"                  // cluster::actions, cluster::session_groups_note
    #include "cluster/base/Tools.hpp"                  // cluster::lower, cluster::detach, cluster::guarded, cluster::debug, ...
    #include "cluster/Templates.hpp"                   // Templates
    #include "cluster/base/Wire.hpp"                   // Wire.hpp
    #include "cluster/app/Name.hpp"                    // cluster::display_named, cluster::display_name, cluster::NameApplied, cluster::name_installed, ...
    #include <sys/prctl.h>                             // prctl, PR_SET_PDEATHSIG
    #include <filesystem>                              // std::filesystem
    #include <sys/wait.h>                              // wait, waitpid
    #include <algorithm>                               // std::max, std::any_of, std::transform, std::none_of, ...
    #include <malloc.h>                                // malloc
    #include <unistd.h>                                // read, close, fork, sleep, ...
    #include <fcntl.h>                                 // open, O_CLOEXEC, O_WRONLY
    #include <csignal>                                 // signal, SIGKILL, kill, raise
    #include <fstream>                                 // std::ifstream
    #include <sstream>                                 // std::stringstream
    #include <cstdio>                                  // std::snprintf
    #include <thread>                                  // std::this_thread
    #include <chrono>                                  // std::chrono
    #include <regex>                                   // std::regex, std::regex_replace
    #include <cmath>                                   // std::isfinite

namespace cluster::manager_detail { // namespace start

// what a permission asks for, whole: the command, the paths, the address (the global decides on it, not on a description)
_cold std::string asked_of_(const cluster::Json& input);

/* tools */
_cold cluster::Json spec_to_json_(const cluster::SessionSpec& spec);

_cold cluster::SessionSpec spec_from_json_(const cluster::Json& json);

_cold std::size_t migrate_tree_(std::vector<cluster::SessionSpec>& open, std::vector<cluster::SessionSpec>& trash, const std::vector<cluster::Task>& tasks);

_cold std::string why_(const std::exception& e);

_cold std::filesystem::path log_file_(const std::string& id);

_cold std::string orchestration_text_(const std::string& mode);

_cold std::string workflow_text_(const bool allowed);

_cold std::string questions_text_(const cluster::Config& config);

_cold std::string language_text_(const cluster::Config& config, const std::string& model);

_cold std::vector<std::string> prompt_args_(const std::string& file, const bool global, const std::string& method, const std::string& orchestration, const bool workflow,
    const std::string& questions, const std::string& language = "");

} // namespace end
#endif /* MANAGERSHARED_H */
