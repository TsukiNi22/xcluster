/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Aliases.hpp

File Description:
##  The aliases of the shell and what an agent does with each:
##  kept, bypassed (command <name>) or refused. The decisions are
##  in <config>/aliases.json, read by the command hook too
\**************************************************************/

#ifndef ALIASES_H
    #define ALIASES_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>        // _cold, _nodiscard
    #include "../base/Tools.hpp"      // cluster::config_dir
    #include <filesystem>             // std::filesystem::path
    #include <string>                 // std::string
    #include <vector>                 // std::vector
    #include <map>                    // std::map

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

struct Alias {
    std::string name;
    std::string value;          // as the shell has it now, else as decided
    std::string category;       // dangerous | replaces | shortcut
    std::string standard;       // what applies without a decision: keep | bypass | refuse
    std::string decision;       // keep | bypass | refuse | undecided
    std::string by;             // user | session:<name>, empty: nothing recorded
    std::string note;
    std::string decided;        // yyyy-mm-dd
};

//----------------------------------------------------------------//
/* FUNCTION */

_cold _nodiscard inline std::filesystem::path aliases_path(void) {return cluster::config_dir() / "aliases.json";};

// the output of `alias` (zsh, bash): name -> value
_cold _nodiscard std::map<std::string, std::string> alias_parse(const std::string& listing);
_cold _nodiscard std::string alias_category(const std::string& name, const std::map<std::string, std::string>& shell);
_cold _nodiscard std::string alias_standard(const std::string& name, const std::string& category);

// every alias, the ones to decide first (proposals, then dangerous, replaces, shortcut)
// wait: the shell is read now when it never was (else in the background, once)
_cold _nodiscard std::vector<cluster::Alias> alias_list(const bool wait = false);
// the decision which counts: undecided when the value changed since it was taken
_cold _nodiscard std::string alias_decision(const std::string& name);

// by: "user", else "session:<name>" held to rights ([agent] alias_rights: undecided | ask | off); what was done
_cold std::string alias_decide(const std::string& name, const std::string& decision, const std::string& by, const std::string& note = "",
    const std::string& rights = "undecided");

} // namespace end

#endif /* ALIASES_H */
