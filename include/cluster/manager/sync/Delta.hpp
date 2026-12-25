/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Delta.hpp

File Description:
##  What the core last told a front-end, so the next answer of
##  the sync only says what changed: the entries added to a
##  transcript, the heavy fields that moved
\**************************************************************/

#ifndef CLUSTER_SYNC_DELTA_H
    #define CLUSTER_SYNC_DELTA_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>          // _cold, _nodiscard
    #include "../../base/Types.hpp"     // cluster::Entry, cluster::Snapshot, cluster::Json
    #include <cstdint>                  // std::uint64_t
    #include <string>                   // std::string
    #include <vector>                   // std::vector
    #include <mutex>                    // std::mutex
    #include <span>                     // std::span
    #include <map>                      // std::map

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

// what a front-end keeps of the entries it holds: the new ones follow them
struct Delta {
    std::size_t from = 0;   // dropped from its front (trimmed by the memory of the core)
    std::size_t keep = 0;   // kept after them: what follows is sent
};

// what a front-end was told of one session
struct SyncSession {
    std::vector<std::uint64_t> entries;             // the hash of each entry it holds
    std::map<std::string, std::size_t> fields;      // its heavy fields: their hash
};

// what a front-end was told (the last answer): one per front-end, under its mutex
struct SyncMemo {
    std::mutex mutex;
    std::uint64_t serial = 0;       // of that answer: given back by the front-end (another one: everything again)
    std::int64_t answered = 0;      // unix ms
    bool whole = false;             // a front-end of before (it sends no memo): the display blocks with their bytes
    std::map<std::string, cluster::SyncSession> sessions;
    std::map<std::string, std::size_t> fields; // the fields of the state
};

//----------------------------------------------------------------//
/* PROTOTYPE */

_nodiscard std::uint64_t entry_hash(const cluster::Entry& entry);
_nodiscard cluster::Delta entries_delta(const std::vector<std::uint64_t>& held, const std::vector<std::uint64_t>& now);
_nodiscard bool entries_apply(std::vector<cluster::Entry>& held, std::vector<cluster::Entry>&& sent, const cluster::Delta& delta); // false: not the ones held

// the fields of json not changed since told: taken off it, named in its "kept"
_cold void fields_omit(cluster::Json& json, std::span<const char* const> names, std::map<std::string, std::size_t>& told);
_cold void state_omit(cluster::Json& state, std::map<std::string, std::size_t>& told);       // the answer of the sync
_cold void snapshot_omit(cluster::Json& snapshot, std::map<std::string, std::size_t>& told); // a session of it

// the fields named by kept taken back from what was held
_cold void state_keep(cluster::Json& state, cluster::Json& held);
_cold void snapshot_keep(cluster::Snapshot& sent, cluster::Snapshot& held, const cluster::Json& kept);

} // namespace end

#endif /* CLUSTER_SYNC_DELTA_H */
