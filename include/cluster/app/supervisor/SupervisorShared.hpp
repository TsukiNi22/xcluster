/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 25/10/2026 by @author Tsukini

File Name:
##  @file SupervisorShared.hpp

File Description:
##  The supervisor of the instances: what its .cpp files share (private)
\**************************************************************/

#ifndef SUPERVISORSHARED_H
    #define SUPERVISORSHARED_H
    #define _Exception
    #define _Attribute
    #define _SManip
    #include <utils/utils.hpp>
    #include "cluster/session/External.hpp"
    #include "cluster/config/Settings.hpp"
    #include "cluster/manager/Manager.hpp"
    #include "cluster/control/Control.hpp"
    #include "cluster/app/Supervisor.hpp"
    #include "cluster/app/StartMenu.hpp"
    #include "cluster/base/Tools.hpp"
    #include "cluster/app/Name.hpp"
    #include <ftxui/component/screen_interactive.hpp>
    #include <ftxui/component/component.hpp>
    #include <ftxui/component/event.hpp>
    #include <ftxui/screen/terminal.hpp>
    #include <ftxui/screen/screen.hpp>
    #include <ftxui/dom/elements.hpp>
    #include <ftxui/dom/node.hpp>
    #include <sys/stat.h>
    #include <functional>
    #include <algorithm>
    #include <unistd.h>
    #include <fstream>
    #include <sstream>
    #include <csignal>
    #include <cstdlib>
    #include <atomic>
    #include <memory>
    #include <thread>
    #include <chrono>
    #include <mutex>
    #include <set>
    #include <map>

namespace cluster::supervisor_detail { // namespace start

    // the settings as config.toml has them (a Config made bare holds the defaults only)
    cluster::Config loaded_(void);

    // the socket and the data of the main xcluster: the ones of this process when it is not an instance; the core of the web access
    // of the supervisor (an instance of its own) is given them at its start
    const std::filesystem::path& main_socket_(void);

    // a request to the core on that socket; never throws: {"ok": false} when it does not answer
    cluster::Json ask_(const std::filesystem::path& socket, const cluster::Json& request);

} // namespace end
#endif /* SUPERVISORSHARED_H */
