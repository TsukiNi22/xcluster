/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file ActionsShared.hpp

File Description:
##  Actions of the front-ends: what its .cpp files share (private)
\**************************************************************/

#ifndef ACTIONSSHARED_H
    #define ACTIONSSHARED_H
    #define _Exception
    #define _Attribute
    #include <utils/utils.hpp>
    #include "cluster/session/External.hpp"
    #include "cluster/usage/TokenStats.hpp"
    #include "cluster/config/Settings.hpp"
    #include "cluster/session/Display.hpp"
    #include "cluster/session/Context.hpp"      // cluster::context_cap, context_text
    #include "cluster/desktop/Machine.hpp"
    #include "cluster/app/StartMenu.hpp"
    #include "cluster/tools/Plugins.hpp"
    #include "cluster/agent/Models.hpp"
    #include "cluster/usage/Stats.hpp"
    #include "cluster/usage/Usage.hpp"
    #include "cluster/ui/Actions.hpp"
    #include "cluster/base/Match.hpp"
    #include "cluster/base/Paths.hpp"
    #include "cluster/base/Tools.hpp"
    #include "cluster/ui/Vision.hpp"
    #include "cluster/base/Cron.hpp"
    #include "cluster/app/Docs.hpp"
    #include "cluster/web/Web.hpp"
    #include <filesystem>
    #include <algorithm>
    #include <fstream>
    #include <sstream>
    #include <cstdlib>
    #include <cctype>
    #include <chrono>
    #include <ctime>
    #include <regex>
    #include <mutex>
    #include <set>

namespace cluster::actions_detail { // namespace start

_cold cluster::Json autonome_options_(const std::string& arg); // /autonome key=value...: its options

_cold std::string autonome_run_(cluster::Manager& manager, const std::string& session, const std::string& arg); // /autonome [...]

// the share of a window as of now, ~ when tokens were spent since the account told it
_cold std::string account_share_(const cluster::Manager& manager, const std::string& vendor, const cluster::UsageWindow& w);

// the cost of a session as of now, ~ while a turn runs (its part guessed until the agent tells it)
_cold std::string cost_now_(const cluster::Config& config, const cluster::Snapshot& snap);

_cold std::string session_info_(cluster::Manager& manager, const std::string& id); // everything about a session (a popup)

_cold std::string jobs_text_(cluster::Manager& manager);

_cold std::string tokens_text_(cluster::Manager& manager, const std::string& args);

_cold std::string context_text_(cluster::Manager& manager, const std::string& session, const std::string& args); // /context [all|<session>] (a popup)

_cold std::string gauge_(const double used, const int cells);                                                     // █████░░░░░ 50%: coloured by its level

_cold std::string code_mode_text_(cluster::Manager& manager);                                                      // the profile of the code mode (a popup)                              // what runs in the background (a popup)

_cold std::string jobs_kill_(cluster::Manager& manager, const std::string& which);   // stop one of them by its id

_cold std::string model_warn_text_(const std::string& model, const std::pair<std::int64_t, int>& reload); // a model change asked first: why

_cold cluster::Json sched_rule_(const std::string& kind, const std::string& value);                           // a schedule made by its steps: its rule

_cold cluster::Json sched_options_(const std::string& target, const cluster::Json& rule, const std::string& prompt); // ... and its options

_cold std::string export_file_(const std::string& name);

_cold std::string model_warn_text_(const std::string& model, const std::pair<std::int64_t, int>& reload);

_cold std::string session_name_(cluster::Manager& manager, const std::string& session);

// a schedule made by its steps: its rule from the kind picked (in, at, every, daily, weekdays, weekly, cron) and the value typed
_cold cluster::Json sched_rule_(const std::string& kind, const std::string& value);

// its options: a prompt to a session (g: the global one), or a new session started then (new=<folder>) with the prompt
_cold cluster::Json sched_options_(const std::string& target, const cluster::Json& rule, const std::string& prompt);

_cold std::string path_target_(const cluster::PathLink& link);

_cold std::vector<std::filesystem::path> recent_pictures_(void);

_cold std::string cell_(const std::string& text);

_cold std::string row_(const std::vector<std::string>& cells);

_cold std::string agent_line_(const cluster::SubAgent& a, const std::string& where = "");

_cold std::string jobs_text_(cluster::Manager& manager);

_cold std::string jobs_kill_(cluster::Manager& manager, const std::string& which);

_cold std::string session_info_(cluster::Manager& manager, const std::string& id);

_cold std::string autonome_run_(cluster::Manager& manager, const std::string& session, const std::string& arg);

_cold cluster::Json autonome_options_(const std::string& arg);

_cold std::string code_mode_text_(cluster::Manager& manager);

_cold std::string tokens_text_(cluster::Manager& manager, const std::string& args);

_cold std::string gauge_(const double used, const int cells);

_cold std::string share_(const std::int64_t part, const std::int64_t whole);

_cold std::string context_text_(cluster::Manager& manager, const std::string& session, const std::string& args);

} // namespace end
#endif /* ACTIONSSHARED_H */
