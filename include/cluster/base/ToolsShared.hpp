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
    #include <utils/utils.hpp>
    #include "cluster/base/Tools.hpp"
    #include <ftxui/screen/string.hpp>
    #include <sys/utsname.h>
    #include <sys/socket.h>
    #include <sys/epoll.h>
    #include <sys/wait.h>
    #include <sys/mman.h>
    #include <sys/stat.h>
    #include <algorithm>
    #include <string_view>
    #include <sys/un.h>
    #include <unistd.h>
    #include <csignal>
    #include <cerrno>
    #include <fcntl.h>
    #include <iomanip>
    #include <fstream>
    #include <sstream>
    #include <cstdlib>
    #include <cctype>
    #include <atomic>
    #include <thread>
    #include <chrono>
    #include <mutex>
    #include <array>
    #include <ctime>
    #include <set>
    #include <map>
    #include <regex>
    #include <functional>

namespace cluster::tools_detail { // namespace start

// the model asked serves the one that runs: "sonnet" claude-sonnet-5-6, opus[1m] claude-opus-5-6 (another shape of name: never told apart)
_cold bool served_(const std::string& asked, const std::string& used);

_cold void detach_(const std::vector<std::string>& args, const int input);

_cold bool detach_fed_(const std::vector<std::string>& args, const std::string& text);

} // namespace end
#endif /* TOOLSSHARED_H */
