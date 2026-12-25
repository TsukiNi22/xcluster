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
    #include <utils/utils.hpp>                         // _cold, utils::exception::*, utils::encapsulation::*
    #include "cluster/orchestrator/Orchestrator.hpp"   // GLOBAL_ID, cluster::Orchestrator, cluster::Caller, cluster::orchestrator_sub_tools
    #include "cluster/session/Attachments.hpp"         // cluster::json, cluster::AttachScope, cluster::Attachment, cluster::attach_link, ...
    #include "cluster/tools/CodeExternal.hpp"          // cluster::CodeProfile, cluster::code_profile_write, cluster::code_profiles, cluster::code_profile_applies, ...
    #include "cluster/voice/VoiceEngines.hpp"          // cluster::voice_engines_json
    #include "cluster/session/External.hpp"            // cluster::Conversation, cluster::external_conversations, cluster::external_json
    #include "cluster/manager/Services.hpp"            // cluster::services, cluster::service_act, cluster::ServiceLine, cluster::service_summary, ...
    #include "cluster/usage/TokenStats.hpp"            // cluster::token_stats, cluster::token_stats_text, cluster::token_stats_export
    #include "cluster/config/Settings.hpp"             // cluster::web_may, cluster::SettingKind, cluster::Setting, cluster::SettingsPage, ...
    #include "cluster/control/Control.hpp"             // cluster::Control
    #include "cluster/config/Profiles.hpp"             // cluster::profiles_json, cluster::profile_act
    #include "cluster/desktop/Service.hpp"             // Service.hpp
    #include "cluster/desktop/Machine.hpp"             // cluster::projects, cluster::Project, cluster::machine_scan, cluster::machine_age
    #include "cluster/session/Display.hpp"             // cluster::display_prepare
    #include "cluster/app/Supervisor.hpp"              // cluster::supervisor_act, cluster::supervisor_scan, cluster::supervisor_json
    #include "cluster/manager/Policy.hpp"              // cluster::policy_costly_model, cluster::policy_costly_effort, cluster::PolicyVerdict, cluster::policy_check, ...
    #include "cluster/tools/Skills.hpp"                // cluster::SkillInfo, cluster::skill_check, cluster::skill_audit, cluster::skill_read, ...
    #include "cluster/app/Showcase.hpp"                // cluster::showcase
    #include "cluster/session/Tree.hpp"                // cluster::SessionPolicy, cluster::Forest, cluster::TreeCall, cluster::SessionKind, ...
    #include "cluster/control/Mcp.hpp"                 // cluster::mcp_servers
    #include "cluster/usage/Stats.hpp"                 // cluster::stats_open, cluster::stats_note
    #include "cluster/ui/Actions.hpp"                  // cluster::actions, cluster::Action, cluster::ActionResult, cluster::run_slash, ...
    #include "cluster/ui/Actions.hpp"                  // cluster::actions, cluster::Action, cluster::ActionResult, cluster::run_slash, ...
    #include "cluster/base/Tools.hpp"                  // cluster::trim, cluster::lower, cluster::expand_home, cluster::one_line, ...
    #include "cluster/ui/Editor.hpp"                   // cluster::CompletionKind, cluster::Candidate
    #include "cluster/base/Wire.hpp"                   // Wire.hpp
    #include "cluster/ui/Simple.hpp"                   // cluster::simple_words, cluster::simple_lang
    #include "cluster/app/Docs.hpp"                    // cluster::docs_page, cluster::DocOpened, cluster::docs_url, cluster::docs_search, ...
    #include "cluster/web/Web.hpp"                     // cluster::Web, cluster::WebDevice, cluster::WebStatus
    #include <sys/socket.h>                            // socket, send, listen, connect, ...
    #include <sys/epoll.h>                             // epoll
    #include <sys/stat.h>                              // stat, chmod, lstat
    #include <algorithm>                               // std::clamp, std::any_of, std::all_of, std::find, ...
    #include <sys/un.h>                                // sockaddr_un
    #include <unistd.h>                                // read, close, access, fork, ...
    #include <iterator>                                // std::istreambuf_iterator
    #include <sstream>                                 // std::stringstream
    #include <cstdlib>                                 // getenv
    #include <fstream>                                 // std::ifstream, std::ofstream
    #include <cstring>                                 // std::strerror, std::strncpy
    #include <limits>                                  // std::numeric_limits
    #include <chrono>                                  // std::chrono
    #include <thread>                                  // std::this_thread
    #include <array>                                   // std::array
    #include <set>                                     // std::set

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

// the agent of the session asks a permission before heavy_run / jobs_add (the ask rules of the Claude Code driver only)
_cold bool asks_jobs_(cluster::Manager& manager, const std::string& id);

_cold cluster::Json sub_tools_(const cluster::Config& config, const bool lead, const bool asks);

// what a schedule of a sub-session wakes: itself, whatever it left out (no session: the global session; a task without a target: any idle session), a session of
// its own for a task that starts one. On an edit: what it runs after this edit
_cold cluster::Json sub_schedule_(cluster::Manager& manager, const cluster::Json& request, const std::string& owner);

// a sub-session asks: allowed only what the settings open, never a local command, never a prompt into another session (gated on what will run: its options too, any case)
_cold void subGate_(cluster::Manager& manager, const std::string& owner, const cluster::Json& request);

_cold void treeGate_(cluster::Manager& manager, const std::string& asker, const std::string& cmd, const cluster::Json& request);
_cold void userReleases_(cluster::Manager& manager, const std::string& target, const bool agent); // stopped by the user: no agent starts it again

} // namespace end
#endif /* CONTROLSHARED_H */
