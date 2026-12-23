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
    #include <utils/utils.hpp>
    #include "cluster/tools/CodeExternal.hpp"
    #include "cluster/orchestrator/Orchestrator.hpp"
    #include "cluster/ui/Actions.hpp"
    #include "cluster/session/Display.hpp"
    #include "cluster/session/Attachments.hpp"
    #include "cluster/Templates.hpp"
    #include "cluster/config/Settings.hpp"
    #include "cluster/app/Name.hpp"
    #include "cluster/tools/Plugins.hpp"
    #include "cluster/tools/Skills.hpp"
    #include "cluster/manager/Manager.hpp"
    #include "cluster/session/Context.hpp"      // cluster::context_cap
    #include "cluster/session/Tree.hpp"
    #include "cluster/app/Showcase.hpp"
    #include "cluster/usage/Stats.hpp"
    #include "cluster/desktop/Machine.hpp"
    #include "cluster/agent/Models.hpp"
    #include "cluster/manager/Method.hpp"
    #include "cluster/base/Tools.hpp"
    #include "cluster/base/Wire.hpp"
    #include "cluster/control/Mcp.hpp"
    #include "cluster/usage/Usage.hpp"
    #include <filesystem>
    #include <algorithm>
    #include <sys/prctl.h>
    #include <sys/wait.h>
    #include <malloc.h>
    #include <unistd.h>
    #include <fcntl.h>
    #include <csignal>
    #include <fstream>
    #include <sstream>
    #include <cstdio>
    #include <thread>
    #include <chrono>
    #include <regex>
    #include <cmath>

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
