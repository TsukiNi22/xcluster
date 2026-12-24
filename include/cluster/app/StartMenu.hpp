/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 22/10/2026 by @author Tsukini

File Name:
##  @file StartMenu.hpp

File Description:
##  The menu of the start of a terminal (always shown): open the running xcluster, an independent instance (its own sessions,
##  its own core), restore the previous run, start new, quit
\**************************************************************/

#ifndef STARTMENU_H
    #define STARTMENU_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>              // _cold, _nodiscard

    /* type */
    #include <functional>           // std::function
    #include <utility>              // std::pair
    #include <string>               // std::string
    #include <vector>               // std::vector

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

struct StartChoice {
    enum class Kind {Open, Restore, New, Independent, Supervisor, Quit};
    Kind kind = Kind::Open;
    std::string instance;       // Independent: its name (a new one when empty, else the one opened)
};

//----------------------------------------------------------------//
/* FUNCTION */

// The menu in the terminal, over what is there (the core running, its sessions, the independent instances, the previous run to restore); the choice.
// The one of 3.22.1, changed only on the word of the user
_cold _nodiscard cluster::StartChoice start_menu(const std::string& version);
// The same choices asked by buttons (the window: choose(title, text, buttons) -> the index, -1 closed)
_cold _nodiscard cluster::StartChoice start_menu_buttons(const std::string& version,
    const std::function<int(const std::string&, const std::string&, const std::vector<std::string>&)>& choose);
// The instance opened last ("main" or a name; kept in the data of the main one), and this one recorded as such
_cold _nodiscard std::string last_instance(void);
_cold void record_instance(void);
// The other xclusters of this computer (the palette's switch): <name, what it is doing>; no environment touched (safe with threads)
_cold _nodiscard std::vector<std::pair<std::string, std::string>> other_instances(void);
// An interface asked to go to another one: its name, taken once its front-end returned
inline std::string g_requestedInstance{}; // the instance the interface asked to go to
_cold inline void request_instance(const std::string& name)  {g_requestedInstance = name;};
_cold _nodiscard inline std::string requested_instance(void) {return g_requestedInstance;};
// The environment of an independent instance: its data folder under the instances of this install, its socket, no web access
_cold void start_instance(const std::string& name);

} // namespace end
#endif /* STARTMENU_H */
