/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Control.hpp

File Description:
##  Control socket of a running xcluster (unix socket, one
##  JSON request / response per line): used by the headless CLI
##  and by the MCP server of the global session
\**************************************************************/

#ifndef CLUSTER_CONTROL_H
    #define CLUSTER_CONTROL_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>             // _cold, _nodiscard
    #include "../manager/Manager.hpp"      // cluster::Manager
    #include "../base/Types.hpp"           // cluster::Json
    #include <filesystem>                  // std::filesystem::path
    #include <atomic>                      // std::atomic
    #include <thread>                      // std::thread
    #include <string>                      // std::string

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* CLASS */

// a connection kept open to the core, one request per line: the sync of a front-end, never a thread of the core per request
class ControlLink {
    private:
        int _fd = -1;
        std::string _buffer;

    public:
        // ---------- Pre-Function -------- //
        _cold _nodiscard cluster::Json request(const cluster::Json& request, std::atomic<int>* current = nullptr); // throws when nothing runs
        _cold void close(void);

        // ---------- Constructor -------- //
        ControlLink(void) = default;
        ControlLink(const ControlLink&) = delete;
        ControlLink& operator=(const ControlLink&) = delete;

        // ----------- Destructor --------- //
        _cold ~ControlLink();
};

class Control {
    private:
        cluster::Manager& _manager;
        std::filesystem::path _path;
        int _fd = -1;
        std::atomic<bool> _running{false};
        std::thread _thread;

        // ---------- Pre-Function -------- //
        _cold void serve_(void);
        _cold void client_(const int fd);

    public:
        // ---------- Pre-Function -------- //
        _cold void start(void);             // throws AlreadyRunning when another instance owns the socket
        _cold void stop(void);
        _cold _nodiscard static cluster::Json handle(cluster::Manager& manager, const cluster::Json& request);
        _cold _nodiscard static cluster::Json request(const cluster::Json& request, std::atomic<int>* current = nullptr); // client side, throws when
                                                            // nothing runs; current: its socket while it runs (shut down: it stops)
        _cold _nodiscard static cluster::Json requestAt(const std::filesystem::path& socket, const cluster::Json& request, std::atomic<int>* current = nullptr);
        _cold _nodiscard static bool alive(void);
        _cold _nodiscard static int corePid(void);         // the process of the core (its socket: its credentials), -1: none

        // ---------- Constructor -------- //
        _cold Control(cluster::Manager& manager);

        // ----------- Destructor --------- //
        _cold ~Control();
};

} // namespace end

#endif /* CLUSTER_CONTROL_H */
