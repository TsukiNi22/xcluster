/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file ToolsShared.hpp

File Description:
##  Common tools: what its .cpp files share (private)
\**************************************************************/

#ifndef TOOLSSHARED_H
    #define TOOLSSHARED_H
    #define _Exception
    #define _Attribute
    #define _Encapsulation
    #include <utils/utils.hpp>           // _cold, _nodiscard, utils::exception::*, utils::encapsulation::*
    #include "cluster/base/Tools.hpp"    // cluster::trim, cluster::split, cluster::debug, cluster::Captured, ...
    #include <ftxui/screen/string.hpp>   // ftxui::to_string, ftxui::string_width, ftxui::Utf8ToGlyphs
    #include <sys/utsname.h>             // utsname
    #include <sys/socket.h>              // socket, connect, send, shutdown
    #include <sys/epoll.h>               // epoll
    #include <string_view>               // std::string_view
    #include <sys/wait.h>                // waitpid, wait, WEXITSTATUS
    #include <sys/mman.h>                // mman
    #include <sys/stat.h>                // stat, chmod, fstat
    #include <functional>                // std::function
    #include <algorithm>                 // std::min, std::max, std::find, std::any_of, ...
    #include <sys/un.h>                  // sockaddr_un
    #include <unistd.h>                  // close, read, fork, dup2, ...
    #include <csignal>                   // kill, signal, SIGTERM, SIGKILL, ...
    #include <fcntl.h>                   // open, O_CLOEXEC, fcntl, O_RDONLY, ...
    #include <iomanip>                   // std::setprecision, std::setw, std::setfill, std::put_time
    #include <fstream>                   // std::ifstream, std::ofstream
    #include <sstream>                   // std::ostringstream, std::istringstream
    #include <cstdlib>                   // getenv, setenv, unsetenv, std::strtol, ...
    #include <cerrno>                    // errno
    #include <cctype>                    // isdigit, isalnum, isalpha, tolower
    #include <atomic>                    // std::atomic
    #include <thread>                    // std::this_thread
    #include <chrono>                    // std::chrono
    #include <mutex>                     // std::mutex, std::lock_guard
    #include <array>                     // std::array
    #include <ctime>                     // localtime_r, std::time_t, std::tm, std::mktime, ...
    #include <regex>                     // std::regex, std::regex_search, std::regex_replace
    #include <set>                       // std::set
    #include <map>                       // std::map

namespace cluster::tools_detail { // namespace start

// the model asked serves the one that runs: "sonnet" claude-sonnet-5-6, opus[1m] claude-opus-5-6 (another shape of name: never told apart)
_cold bool served_(const std::string& asked, const std::string& used);

_cold void detach_(const std::vector<std::string>& args, const int input);

_cold bool detach_fed_(const std::vector<std::string>& args, const std::string& text);

} // namespace end
#endif /* TOOLSSHARED_H */
