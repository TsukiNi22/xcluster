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

namespace cluster::settings_detail { // namespace start

/* tools */
_cold std::string join_(const std::vector<std::string>& list);

_cold std::string number_(const double value);

} // namespace end
#endif /* SETTINGSSHARED_H */
