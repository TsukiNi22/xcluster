/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Jobs.cpp

File Description:
##  The control socket: heavy jobs, tasks, schedules
\**************************************************************/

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
#include "cluster/control/server/ControlShared.hpp"

namespace cluster::control_detail { // namespace start

/* the heavy jobs (Orchestrator.hpp): the commands, and the wrapper xcluster-run whose connection is its job's until it ends */
_cold bool job_command_(const std::string& cmd)
{
    return cmd.starts_with("job_") || cmd == "heavy_run" || cmd == "hardware_scan" || cmd.starts_with("orch_");
}

_cold bool job_serve_(cluster::Manager& manager, const int fd, const std::string& line)
{
    cluster::Json request;
    try {
        request = cluster::json_parse(line);
    } catch (const cluster::Json::exception&) {
        return false;
    }
    if (request.value("cmd", std::string()) != "job_run") return false;
    if (manager.orchestrator() == nullptr) {
        (void)send_line_(fd, cluster::Json{{"ok", false}, {"error", "the orchestrator is not running here"}}.dump(-1, ' ', false, cluster::JSON_LENIENT));
        return true;
    }
    manager.orchestrator()->serve(fd, request);
    return true;
}

/* commands */
/* the MCP of a sub-session: its own tasks and schedules (the ones it made) */
_cold bool task_mine_(const cluster::Task& t, const std::string& owner, const bool sub)
{
    return !sub || t.by == owner;
}

_cold bool schedule_mine_(const cluster::Schedule& w, const std::string& owner, const bool sub)
{
    return !sub || w.by == owner;
}

_cold void ensure_task_(cluster::Manager& manager, const std::string& id, const std::string& owner, const bool sub)
{
    if (!sub) return;
    for (const cluster::Task& t: manager.tasks())
        if (t.id == id && task_mine_(t, owner, sub)) return;
    throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no task '" + id + "' of yours");
}

_cold void ensure_schedule_(cluster::Manager& manager, const std::string& id, const std::string& owner, const bool sub)
{
    if (!sub) return;
    for (const cluster::Schedule& w: manager.schedules())
        if (w.id == id && schedule_mine_(w, owner, sub)) return;
    throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no schedule '" + id + "' of yours");
}

// what a schedule of a sub-session wakes: itself, whatever it left out (no session: the global session; a task without a target: any idle session), a session of
// its own for a task that starts one. On an edit: what it runs after this edit
_cold cluster::Json sub_schedule_(cluster::Manager& manager, const cluster::Json& request, const std::string& owner)
{
    cluster::Json options = request;
    options["session"] = owner;
    std::string action = cluster::lower(arg_(request, "action"));
    cluster::Json given = request.contains("options") && request["options"].is_object() ? request["options"] : cluster::Json();
    if (arg_(request, "cmd") == "schedule_edit")
        for (const cluster::Schedule& w: manager.schedules())
            if (w.id == arg_(request, "id")) {
                if (action.empty()) action = w.action;
                if (given.is_null()) given = w.options;
            }
    if (action == "task" && !spawns_(given)) options["target"] = owner;
    return options;
}

} // namespace end
