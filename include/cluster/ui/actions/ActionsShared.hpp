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
    #include <utils/utils.hpp>                // _cold, _nodiscard, utils::exception::*
    #include "cluster/session/External.hpp"   // cluster::Conversation, cluster::external_conversations, cluster::external_conversation
    #include "cluster/usage/TokenStats.hpp"   // cluster::token_stats, cluster::token_stats_text, cluster::token_stats_export
    #include "cluster/config/Settings.hpp"    // cluster::Setting, cluster::SettingsPage, cluster::settings_pages, cluster::settings_search, ...
    #include "cluster/session/Display.hpp"    // cluster::resumable, cluster::took
    #include "cluster/session/Context.hpp"    // cluster::context_cap, context_text
    #include "cluster/desktop/Machine.hpp"    // cluster::projects, cluster::Project, cluster::resolve_folder
    #include "cluster/app/StartMenu.hpp"      // StartMenu.hpp
    #include "cluster/tools/Plugins.hpp"      // Plugins.hpp
    #include "cluster/agent/Models.hpp"       // cluster::effort_levels_of
    #include "cluster/usage/Stats.hpp"        // cluster::stats_open, cluster::stats_note
    #include "cluster/usage/Usage.hpp"        // cluster::File, cluster::live_total, cluster::turn_cost, cluster::running_cost, ...
    #include "cluster/ui/Actions.hpp"         // cluster::Action, cluster::MdSpanKind, cluster::ActionResult, cluster::MdBlockKind, ...
    #include "cluster/base/Match.hpp"         // cluster::match_score, cluster::match_words
    #include "cluster/base/Paths.hpp"         // cluster::PathLink, cluster::path_links, cluster::path_link
    #include "cluster/base/Tools.hpp"         // cluster::trim, cluster::lower, cluster::human_tokens, cluster::one_line, ...
    #include "cluster/ui/Vision.hpp"          // cluster::vision_data, cluster::vision_text, cluster::vision_svg, cluster::vision_gists, ...
    #include "cluster/base/Cron.hpp"          // cluster::schedule_rule
    #include "cluster/app/Docs.hpp"           // cluster::DocOpened, cluster::url_encode, cluster::docs_search, cluster::docs_page, ...
    #include "cluster/web/Web.hpp"            // cluster::Web, cluster::WebDevice, cluster::WebStatus
    #include <filesystem>                     // std::filesystem
    #include <algorithm>                      // std::min, std::max, std::sort, std::find, ...
    #include <fstream>                        // std::ofstream, std::ifstream
    #include <sstream>                        // std::stringstream, std::ostringstream, std::istringstream
    #include <cstdlib>                        // std::atoi, std::atoll, std::strtoul
    #include <cctype>                         // isalnum, isdigit, toupper
    #include <chrono>                         // std::chrono
    #include <ctime>                          // localtime_r, std::time_t, std::mktime, std::tm
    #include <regex>                          // std::regex, std::regex_match, std::smatch
    #include <mutex>                          // std::mutex, std::lock_guard
    #include <set>                            // std::set

namespace cluster::actions_detail { // namespace start

_cold cluster::Json autonome_options_(const std::string& arg); // /autonome key=value...: its options

_cold std::string autonome_run_(cluster::Manager& manager, const std::string& session, const std::string& arg); // /autonome [...]

// the share of a window as of now, ~ when tokens were spent since the account told it
_cold std::string account_share_(const cluster::UsageWindow& w);

// the cost of a session as of now, ~ while a turn runs (its part guessed until the agent tells it)
_cold std::string cost_now_(const cluster::Config& config, const cluster::Snapshot& snap);

_cold std::string session_info_(cluster::Manager& manager, const std::string& id); // everything about a session (a popup)

_cold std::string jobs_text_(cluster::Manager& manager);

_cold std::string tokens_text_(cluster::Manager& manager, const std::string& args);

_cold std::string context_text_(cluster::Manager& manager, const std::string& session, const std::string& args); // /context [all|<session>] (a popup)

_cold std::string gauge_(const double used, const int cells);                                                     // █████░░░░░ 50%: coloured by its level

_cold std::string limit_gauge_(const double used, const int cells);                                               // a limit of a plan: eighths of a cell, up to 0.01%

_cold std::string code_mode_text_(cluster::Manager& manager);                                                      // the profile of the code mode (a popup)                              // what runs in the background (a popup)

_cold std::string jobs_kill_(cluster::Manager& manager, const std::string& which);   // stop one of them by its id

_cold std::string model_warn_text_(const std::string& model, const std::pair<std::int64_t, int>& reload); // a model change asked first: why

_cold cluster::Json sched_rule_(const std::string& kind, const std::string& value);                           // a schedule made by its steps: its rule

_cold cluster::Json sched_options_(const std::string& target, const cluster::Json& rule, const std::string& prompt); // ... and its options

_cold std::string export_file_(const std::string& name);

_cold std::string model_warn_text_(const std::string& model, const std::pair<std::int64_t, int>& reload);

_cold std::string session_name_(cluster::Manager& manager, const std::string& session);

_cold void vision_result_(cluster::Manager& manager, cluster::ActionResult& result); // the vision view: its data, its text, its drawn axis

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
