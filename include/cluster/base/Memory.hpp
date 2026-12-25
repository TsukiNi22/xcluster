/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Memory.hpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#ifndef CLUSTER_MEMORY_H
    #define CLUSTER_MEMORY_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    #define _Attribute
    #include <utils/utils.hpp> // _cold

    //----------------------------------------------------------------//
    /* DEFINE */

    #define MEMORY_ARENAS 2               // the heaps of the allocator: the threads of a process share them
    #define MEMORY_MAP_FROM (256 * 1024)  // a block this large is mapped alone: given back as soon as it is freed
    #define MEMORY_TRIM_GAP 30            // seconds between two trims

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* FUNCTION */

// The memory of this process (glibc allocator), never of the agents it starts: few arenas, large blocks mapped alone, the
// freed pages given back to the system after big work
_cold void memory_setup(void); // once, before any thread
void memory_trim(void);        // any time: at most once every MEMORY_TRIM_GAP seconds

} // namespace end
#endif /* CLUSTER_MEMORY_H */
