/**************************************************************\
Edition:
##  @date 02/12/2026 by @author Tsukini

File Name:
##  @file Name.hpp

File Description:
##  The name of xcluster on this computer (ui.name): shown by every
##  interface (window, terminal, web page, app, notifications) and
##  a command of its own (a link to xcluster in ~/.local/bin, its
##  completions), the one made for a previous name removed
\**************************************************************/

#ifndef CLUSTER_NAME_H
    #define CLUSTER_NAME_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>      // _cold, _nodiscard
    #include <string>               // std::string
    #include <vector>               // std::vector

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

struct NameApplied {
    std::vector<std::string> lines; // what was done or is missing, one line each
    bool ok = true;                 // false: the name refused or its command not made
};

//----------------------------------------------------------------//
/* FUNCTION */

_cold _nodiscard std::string display_name(void);                   // the name shown: ui.name, else "xcluster"
_cold _nodiscard std::string display_named(const std::string& text); // the word xcluster of a text shown as that name (its paths, files, xcluster-run kept)
_cold _nodiscard std::string display_version(const std::string& version); // "<name> 2.0.0", "(xcluster)" added when renamed
_cold void set_display_name(const std::string& name);               // read with the config (every process, its reloads)
_cold void name_load(void);                                         // [ui] name of config.toml read alone (the command line, before anything)
_cold _nodiscard bool name_valid(const std::string& name);          // letters, digits, - _ . (32 at most, a letter or a digit first); "" valid
_cold _nodiscard std::string name_check(const std::string& name);   // why a name is refused (the characters, a command that exists), "": valid
_cold _nodiscard std::string name_installed(void);                  // the command made last by xcluster name (<data>/name), "": none
_cold cluster::NameApplied name_apply(const std::string& name);     // its command and completions made, the previous ones removed; "": none

} // namespace end
#endif /* CLUSTER_NAME_H */
