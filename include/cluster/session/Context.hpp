/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Context.hpp

File Description:
##  The context of a session at most ("compacted past it"): the
##  rule winning for it - set on the session, its category / tag,
##  its project, its model, its type - and why
\**************************************************************/

#ifndef CLUSTER_CONTEXT_H
    #define CLUSTER_CONTEXT_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>           // _cold, _nodiscard
    #include "../config/Config.hpp"      // cluster::Config
    #include "../base/Types.hpp"         // cluster::SessionSpec
    #include <optional>                  // std::optional
    #include <cstdint>                   // std::int64_t
    #include <utility>                   // std::pair
    #include <string>                    // std::string
    #include <vector>                    // std::vector

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

struct ContextCap {
    std::string size = "auto";      // auto (the window of the model) | "<n>k" | "1M"
    std::string from = "default";   // the rule that gave it: "this session", "category docs", "project x", "model opus", a type
};

//----------------------------------------------------------------//
/* FUNCTION */

_cold _nodiscard const std::vector<std::string>& context_types(void);    // root | global | sub-global | sub-session | one-shot | annex
_cold _nodiscard std::string context_type(const cluster::SessionSpec& spec);
_cold _nodiscard std::vector<std::string> context_sizes(void);           // the sizes offered (any other within Config::contextBounds typed)
_cold _nodiscard inline std::string context_expected(void) {return cluster::Config::contextBounds() + " tokens (180k, 500000, 0.5M)";}; // what a refused size should be
// the size of one session as typed: "" (default | auto: the settings) or "<n>k" / "1M"; nullopt: refused
_cold _nodiscard std::optional<std::string> context_session_choice(const std::string& value);
// a value of a type: a size, or "same as <type>"; nullopt: neither
_cold _nodiscard std::optional<std::string> context_choice(const std::string& value);
// an override "name=size" (category / tag, project folder, provider or model); nullopt: not one
_cold _nodiscard std::optional<std::pair<std::string, std::string>> context_override(const std::string& entry);
_cold _nodiscard cluster::ContextCap context_type_cap(const cluster::Config& config, const std::string& type); // its "same as" followed
_cold _nodiscard cluster::ContextCap context_cap(const cluster::Config& config, const cluster::SessionSpec& spec);
_cold _nodiscard std::int64_t context_tokens(const std::string& size);   // 0: auto
_cold _nodiscard inline std::string context_text(const cluster::ContextCap& cap) {return cap.size + ", from: " + cap.from;}; // "200k, from: sub-session"
// the last 7 days of the sessions of a type in the usage ledger: average context, compactions; "" nothing known
_cold _nodiscard std::string context_measured(const std::string& type);

} // namespace end

#endif /* CLUSTER_CONTEXT_H */
