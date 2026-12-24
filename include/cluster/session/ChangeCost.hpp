/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file ChangeCost.hpp

File Description:
##  What a change of settings costs an open session now: the one
##  rule telling what is applied at once and what waits
\**************************************************************/

#ifndef CLUSTER_CHANGECOST_H
    #define CLUSTER_CHANGECOST_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>           // _cold, _nodiscard
    #include <cstdint>                   // std::int64_t

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

struct ChangeCost {
    std::int64_t tokens = 0;    // about what it makes the session read again, 0: free
    const char* why = "";       // "" free
};

//----------------------------------------------------------------//
/* FUNCTION */

// as Claude Code does it (measured): a new agent on the same conversation (--resume) keeps its cached prefix and its system prompt (a new one
// taken after a compaction only); a change of its tools writes the whole context again; past its new size, it compacts at its next turn
// held: the tokens of its context | warm: its prompt cache not expired | size: its new compaction size (0: auto / unchanged) | tools: they change
_cold _nodiscard inline cluster::ChangeCost change_cost(const std::int64_t held, const bool warm, const std::int64_t size, const bool tools)
{
    if (held <= 0) return {};
    if (size > 0 && held > size) return {held, "over its new size: compacted at its next turn"};
    if (tools && warm) return {held, "its tools change: its cached context written again"};
    return {};
}

} // namespace end

#endif /* CLUSTER_CHANGECOST_H */
