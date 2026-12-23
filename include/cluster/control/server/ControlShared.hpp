/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file ControlShared.hpp

File Description:
##  The control socket: what its .cpp files share (private)
\**************************************************************/

#ifndef CONTROLSHARED_H
    #define CONTROLSHARED_H
    #define _Exception
    #define _Attribute
    #define _Encapsulation
    #include <utils/utils.hpp>
    #include "cluster/tools/CodeExternal.hpp"
    #include "cluster/tools/Skills.hpp"
    #include "cluster/control/Mcp.hpp"
    #include "cluster/voice/VoiceEngines.hpp"
    #include "cluster/orchestrator/Orchestrator.hpp"
    #include "cluster/session/Attachments.hpp"
    #include "cluster/session/External.hpp"
    #include "cluster/config/Settings.hpp"
    #include "cluster/manager/Services.hpp"
    #include "cluster/app/Showcase.hpp"
    #include "cluster/ui/Actions.hpp"
    #include "cluster/control/Control.hpp"
    #include "cluster/session/Tree.hpp"
    #include "cluster/app/Supervisor.hpp"
    #include "cluster/config/Profiles.hpp"
    #include "cluster/app/Docs.hpp"
    #include "cluster/ui/Actions.hpp"
    #include "cluster/desktop/Service.hpp"
    #include "cluster/desktop/Machine.hpp"
    #include "cluster/session/Display.hpp"
    #include "cluster/manager/Policy.hpp"
    #include "cluster/ui/Editor.hpp"
    #include "cluster/usage/Stats.hpp"
    #include "cluster/usage/TokenStats.hpp"
    #include "cluster/base/Tools.hpp"
    #include "cluster/base/Wire.hpp"
    #include "cluster/web/Web.hpp"
    #include "cluster/ui/Simple.hpp"
    #include <sys/socket.h>
    #include <sys/epoll.h>
    #include <sys/stat.h>
    #include <algorithm>
    #include <sstream>
    #include <cstdlib>
    #include <limits>
    #include <set>
    #include <sys/un.h>
    #include <unistd.h>
    #include <iterator>
    #include <fstream>
    #include <cstring>
    #include <chrono>
    #include <thread>
    #include <array>

namespace cluster::control_detail { // namespace start

_cold bool send_line_(const int fd, const std::string& line);

_cold std::string arg_(const cluster::Json& request, const char* key, const std::string& fallback = "");

_cold cluster::Json narrow_(const cluster::Json& items, const cluster::Json& request, const char* kindKey, const bool model, const long count);

_cold cluster::Json brief_(const cluster::Json& full, const bool hints);

_cold bool carries_command_(const cluster::Json& json);

_cold bool command_shaped_(const cluster::Json& json);

_cold bool spawns_(const cluster::Json& options);

_cold std::string web_action_refused_(const cluster::Config& config, const std::string& id, const std::string& input);

_cold bool web_action_listed_(const cluster::Config& config, const std::string& id);

_cold std::string hidden_in_(const cluster::Json& json);

/* the heavy jobs (Orchestrator.hpp): the commands, and the wrapper xcluster-run whose connection is its job's until it ends */
_cold bool job_command_(const std::string& cmd);

_cold bool job_serve_(cluster::Manager& manager, const int fd, const std::string& line);

/* editable files */
struct ConfigFile {
    std::string name;
    std::filesystem::path path;
    std::string what;
    std::string applied;            // when a change is taken
    bool editable = true;
    bool globalMay = true;          // the global session may write it (the settings of the prompts)
};

_cold std::vector<ConfigFile> config_files_(cluster::Manager& manager);

_cold ConfigFile config_file_(cluster::Manager& manager, const std::string& name);

_cold void config_file_gate_(const ConfigFile& file);

/* everything about this xcluster */
_cold std::string resolve_command_(const std::string& name);

_cold cluster::Json cluster_info_(cluster::Manager& manager);

/* commands */
/* the MCP of a sub-session: its own tasks and schedules (the ones it made) */
_cold bool task_mine_(const cluster::Task& t, const std::string& owner, const bool sub);

_cold bool schedule_mine_(const cluster::Schedule& w, const std::string& owner, const bool sub);

_cold void ensure_task_(cluster::Manager& manager, const std::string& id, const std::string& owner, const bool sub);

_cold void ensure_schedule_(cluster::Manager& manager, const std::string& id, const std::string& owner, const bool sub);

// the tools a sub-session gets (the settings [agent] sub_*), and what they may do
// the skills of the sessions: read, checked, audited and created at once; a change, a removal or an install asks the user first (the diff, the
// files, the audit beside Allow), the answer comes back to the session that asked as a message
_cold std::string skill_verdict_(const cluster::Json& check, const cluster::Json& audit);

_cold void tell_back_(cluster::Manager& manager, const std::string& caller, const std::string& said);

_cold cluster::Json lead_start_(cluster::Manager& manager, const std::string& category, const std::string& cwd, const std::string& backend,
    const std::string& prompt, const bool reply);

_cold cluster::Json lead_spawn_(cluster::Manager& manager, const cluster::Json& request, const bool from_global);

_cold std::string tree_named_(cluster::Manager& manager, const std::string& id);

_cold cluster::Json tree_move_(cluster::Manager& manager, const cluster::Json& request, const std::string& asker);

_cold cluster::Json request_split_(cluster::Manager& manager, const cluster::Json& request, const std::string& asker);

_cold cluster::Json lead_push_(cluster::Manager& manager, const cluster::Json& request, const std::string& owner);

_cold cluster::Json image_generate_(cluster::Manager& manager, const cluster::Json& request, const std::string& caller);

_cold cluster::Json skill_cmd_(cluster::Manager& manager, const cluster::Json& request, const std::string& cmd, const std::string& caller, const bool from_web);

_cold std::string lead_of_(cluster::Manager& manager, const std::string& id);

_cold bool drives_(cluster::Manager& manager, const std::string& id);

_cold bool peers_(const cluster::Config& config);

_cold bool of_category_(cluster::Manager& manager, const std::string& session, const std::string& category);

_cold cluster::Json sub_tools_(const cluster::Config& config, const bool lead);

// what a schedule of a sub-session wakes: itself, whatever it left out (no session: the global session; a task without a target: any idle session), a session of
// its own for a task that starts one. On an edit: what it runs after this edit
_cold cluster::Json sub_schedule_(cluster::Manager& manager, const cluster::Json& request, const std::string& owner);

// a sub-session asks: allowed only what the settings open, never a local command, never a prompt into another session (gated on what will run: its options too, any case)
_cold void subGate_(cluster::Manager& manager, const std::string& owner, const cluster::Json& request);

_cold void treeGate_(cluster::Manager& manager, const std::string& asker, const std::string& cmd, const cluster::Json& request);

} // namespace end
#endif /* CONTROLSHARED_H */
