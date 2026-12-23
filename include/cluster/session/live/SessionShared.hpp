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
    #include <utils/utils.hpp>
    #include "cluster/app/Showcase.hpp"
    #include "cluster/tools/ToolManager.hpp"
    #include "cluster/tools/Plugins.hpp"
    #include "cluster/session/Session.hpp"
    #include "cluster/session/Display.hpp"
    #include "cluster/agent/Models.hpp"
    #include "cluster/usage/Usage.hpp"
    #include "cluster/base/Tools.hpp"
    #include "cluster/base/Wire.hpp"
    #include <sys/epoll.h>
    #include <filesystem>
    #include <chrono>
    #include <functional>
    #include <algorithm>
    #include <unistd.h>
    #include <signal.h>
    #include <fstream>
    #include <sstream>
    #include <fcntl.h>
    #include <poll.h>
    #include <cstdio>
    #include <cstring>
    #include <cctype>
    #include <random>
    #include <regex>
    #include <tuple>
    #include <array>
    #include <set>
    #include <cmath>
    #include <map>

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

_cold Prepared prepare_(const cluster::Queued& queued, const bool blocks);

_nodiscard bool asked_(const cluster::Queued& prompt);

_cold std::filesystem::path transcript_of_(const std::string& claudeId);

} // namespace end
#endif /* SESSIONSHARED_H */
