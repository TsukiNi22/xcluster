/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file SessionShared.hpp

File Description:
##  A live session: what its .cpp files share (private)
\**************************************************************/

#ifndef SESSIONSHARED_H
    #define SESSIONSHARED_H
    #define _Exception
    #define _Attribute
    #define _Encapsulation
    #define _SManip
    #include <utils/utils.hpp>                 // _cold, _nodiscard, utils::exception::*, utils::encapsulation::*, utils::smanip::*
    #include "cluster/tools/ToolManager.hpp"   // cluster::tools_catalog_note, cluster::tools_stat_name
    #include "cluster/session/Session.hpp"     // cluster::Session, cluster::Queued, cluster::Event, cluster::Kind, ...
    #include "cluster/session/Display.hpp"     // cluster::took, cluster::display_prepare, cluster::resume_line
    #include "cluster/tools/Plugins.hpp"       // cluster::unprefix_skill
    #include "cluster/app/Showcase.hpp"        // cluster::showcase
    #include "cluster/agent/Models.hpp"        // cluster::models_learn, cluster::effort_args
    #include "cluster/usage/Usage.hpp"         // cluster::File, cluster::CodexReport, cluster::codex_rollout, cluster::codex_report, ...
    #include "cluster/base/Tools.hpp"          // cluster::one_line, cluster::split, cluster::expand_home, cluster::trim, ...
    #include "cluster/base/Wire.hpp"           // Wire.hpp
    #include <sys/epoll.h>                     // epoll
    #include <filesystem>                      // std::filesystem
    #include <functional>                      // std::function
    #include <algorithm>                       // std::max, std::find_if, std::any_of, std::none_of, ...
    #include <unistd.h>                        // read, close, write, fork, ...
    #include <signal.h>                        // signal
    #include <fstream>                         // std::ifstream, std::ofstream
    #include <sstream>                         // std::istringstream
    #include <fcntl.h>                         // open, fcntl, O_NONBLOCK
    #include <cstring>                         // std::strlen
    #include <chrono>                          // std::chrono
    #include <poll.h>                          // poll, pollfd
    #include <cstdio>                          // std::snprintf
    #include <cctype>                          // isalnum, tolower
    #include <random>                          // std::random_device, std::mt19937_64
    #include <regex>                           // std::regex, std::regex_search, std::smatch, std::sregex_iterator
    #include <tuple>                           // std::tuple
    #include <array>                           // std::array
    #include <cmath>                           // std::isfinite
    #include <set>                             // std::set
    #include <map>                             // std::map

namespace cluster::session_detail { // namespace start

/* tools */
inline thread_local std::vector<cluster::Event> pending_events_; // events found while the lock is held, sent after

_cold cluster::Usage usage_of_(const cluster::Json& usage);

_cold cluster::Usage sent_apart_(cluster::Usage usage);

_cold void fit_window_(cluster::Metrics& metrics);

_cold void add_(cluster::Usage& to, const cluster::Usage& from);

_cold std::string tool_summary_(const std::string& name, const cluster::Json& input);

_cold bool is_picture_(const std::string& path);

_cold std::string clip_(const std::string& text, const std::size_t max);

struct Prepared {
    std::string shown;          // transcript: [Image: path]
    std::string prompt;         // per-turn agents: @path
    cluster::Json content;      // claude: text + image blocks (empty: the text alone)
    std::string pastes{};       // the bytes of shown that were pasted ("paste:a-b,c-d", the tool of its entry: drawn a little apart)
};

_cold std::string script_of_(const std::string& command, const std::string& cwd);

// `attached`: the driver takes the pictures as files of its command line, the prompt keeps its "[Image #N]"
_cold Prepared prepare_(const cluster::Queued& queued, const bool blocks, const bool attached = false);

_nodiscard bool asked_(const cluster::Queued& prompt);

_cold std::filesystem::path transcript_of_(const std::string& claudeId);

} // namespace end
#endif /* SESSIONSHARED_H */
