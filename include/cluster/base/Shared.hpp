/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Shared.hpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#ifndef CLUSTER_SHARED_H
    #define CLUSTER_SHARED_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    #define _Attribute
    #include <utils/utils.hpp> // _cold, _nodiscard
    #include "Types.hpp"       // cluster::Json
    #include <functional>      // std::function
    #include <filesystem>      // std::filesystem::path
    #include <string>          // std::string
    #include <vector>          // std::vector

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* FUNCTION */

// A slow outside fact (a login, the models of a local server) shared by every instance and process of the user, in the cache
// folder (this user only, never a secret): one asks it, the others read its answer, for `life` seconds and while `stamp` (what
// it depends on) is the same. The one asking holds a lock the kernel frees with it: a dead one never blocks the others. An
// answer telling "failed": true (a helper stopped by its time) is asked again after twice as long each time, 8 lives at most
_cold _nodiscard cluster::Json shared_fact(const std::string& name, const std::string& stamp, const int life, const std::function<cluster::Json(void)>& ask);
_cold void shared_fact_drop(const std::string& prefix);                                             // asked again (a login, a logout, a refusal)
_cold _nodiscard std::string file_stamps(const std::vector<std::filesystem::path>& files);          // their times and sizes, a missing one told
_cold _nodiscard std::string shared_stamp(const std::string& prefix);                               // moves once a fact is written or dropped
_cold _nodiscard std::string shared_name(const std::string& kind, const std::string& setup);        // one fact per way of asking it
_cold _nodiscard cluster::Json shared_run(const std::string& kind, const std::vector<std::string>& args, const std::string& stamp, const int life,
    const int timeout); // what a command answered ({"code", "out"}), shared

} // namespace end
#endif /* CLUSTER_SHARED_H */
