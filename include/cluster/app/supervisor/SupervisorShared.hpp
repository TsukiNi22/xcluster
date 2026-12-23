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
    #include <utils/utils.hpp>                          // _cold, utils::exception::*, utils::smanip::*
    #include "cluster/session/External.hpp"             // cluster::Conversation, cluster::external_conversations
    #include "cluster/config/Settings.hpp"              // cluster::Setting, cluster::SettingKind, cluster::SettingsPage, cluster::settings_pages, ...
    #include "cluster/manager/Manager.hpp"              // GLOBAL_ID
    #include "cluster/control/Control.hpp"              // cluster::Control
    #include "cluster/app/Supervisor.hpp"               // cluster::SupInstance, cluster::SupAgent, SUPERVISOR_INSTANCE, cluster::supervisor_installed, ...
    #include "cluster/app/StartMenu.hpp"                // cluster::start_instance
    #include "cluster/base/Tools.hpp"                   // cluster::one_line, cluster::expand_home, cluster::trim, cluster::version_compare, ...
    #include "cluster/app/Name.hpp"                     // cluster::display_named
    #include <ftxui/component/screen_interactive.hpp>   // ftxui::ScreenInteractive, ftxui::Loop
    #include <ftxui/component/component.hpp>            // ftxui::Menu, ftxui::Component, ftxui::CatchEvent, ftxui::Renderer
    #include <ftxui/component/event.hpp>                // ftxui::Event
    #include <ftxui/screen/terminal.hpp>                // ftxui::Terminal
    #include <ftxui/screen/screen.hpp>                  // ftxui::Box, ftxui::Screen
    #include <ftxui/dom/elements.hpp>                   // ftxui::text, ftxui::color, ftxui::bold, ftxui::hbox, ...
    #include <ftxui/dom/node.hpp>                       // ftxui::Node, ftxui::Render
    #include <sys/stat.h>                               // stat
    #include <functional>                               // std::function
    #include <algorithm>                                // std::max, std::sort, std::clamp, std::find, ...
    #include <unistd.h>                                 // access, read, close, write, ...
    #include <fstream>                                  // std::ifstream, std::ofstream
    #include <sstream>                                  // std::ostringstream, std::istringstream
    #include <csignal>                                  // kill, SIGTERM, SIGKILL
    #include <cstdlib>                                  // getenv, setenv, unsetenv, std::atoi
    #include <atomic>                                   // std::atomic
    #include <memory>                                   // std::make_shared, std::shared_ptr
    #include <thread>                                   // std::this_thread, std::thread
    #include <chrono>                                   // std::chrono
    #include <mutex>                                    // std::mutex, std::lock_guard, std::unique_lock
    #include <set>                                      // std::set
    #include <map>                                      // std::map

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
