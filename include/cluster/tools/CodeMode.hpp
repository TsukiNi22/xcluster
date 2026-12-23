/**************************************************************\
 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 02/12/2026 by @author Tsukini

File Name:
##  @file CodeMode.hpp

File Description:
##  The code mode of the MCP of the global session: one Python script calls the tools (xcluster's own and the custom servers)
##  and only what it prints comes back. The profile of its calls (each turn of the global session a batch), the rules learned
##  from it (in auto: code mode turned on when its turns make many calls or get big answers, off again when the scripts save too
##  little; the tools kept direct; the custom servers kept direct), the script runner and the search of the tools
\**************************************************************/

#ifndef CODEMODE_H
    #define CODEMODE_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>                // _cold, _nodiscard

    /* project */
    #include "../base/Types.hpp"              // cluster::Json

    /* type */
    #include <filesystem>                     // std::filesystem::path
    #include <string>                         // std::string
    #include <mutex>                          // std::mutex

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* CLASS */

// The profile of the calls of the global session and the rules learned from it (<data>/code-mode.json)
class CodeMode {
    private:
        /* Function */
        _cold void decide_(void);
        _cold void switch_(const std::string& mode, const std::string& reason);
        _cold void save_(void) const;

        /* Variable */
        mutable std::mutex _mutex;
        std::filesystem::path _file;
        cluster::Json _data = cluster::Json::object();      // auto, reason, since, switched, window, tools, scripts, servers, saved
        cluster::Json _open = cluster::Json::object();      // the batch of the turn running

    public:
        /* Function */
        _cold void load(const std::filesystem::path& file);
        // a call of the global session: a direct one {tool, tokens} or a script {tool: "execute", calls, tokens, printed, script, servers}
        _cold void record(const cluster::Json& event);
        _cold void close(void);                             // its turn over: its calls make a batch, the rules decided again
        _cold void reset(void);                             // the profile forgotten (auto starts over, direct)
        // what the MCP of the global session lists: {mode: code | direct, execute, reason, direct: [tools], sizes: {tool: tokens}}
        _cold _nodiscard cluster::Json state(const std::string& setting, const bool bypass) const;
        _cold _nodiscard cluster::Json report(void) const;  // the profile, for a page or a model
        _cold _nodiscard std::string brief(const std::string& setting) const; // one line: the mode, why, what the scripts saved
        _cold _nodiscard bool serverDirect(const std::string& server) const;   // learned: its scripts made single small calls
};

//----------------------------------------------------------------//
/* FUNCTION */

// A script run with the helpers (xc, call, pmap, tools, ok, failed, ToolError); servers: the custom ones it reaches (name -> MCP
// spec); its output (stdout and stderr) and what it did: {output, code, calls, tokens, servers, seconds}
_cold _nodiscard cluster::Json code_execute(const std::string& script, const int timeout, const cluster::Json& servers);

// The tools of a custom server (tools/list through the helpers); an error text when it does not answer
_cold _nodiscard cluster::Json code_server_tools(const std::string& server, std::string& error);

// The tools of xcluster and of the custom servers, as lines: server.tool(args) - what it does [~N tok]; detail: their arguments
_cold _nodiscard std::string code_search(const cluster::Json& arguments, const cluster::Json& state, const cluster::Json& tools, const cluster::Json& servers);

// The definitions of execute and search_tools (MCP tools/list)
_cold _nodiscard cluster::Json code_tools(const cluster::Json& servers);

} // namespace end
#endif /* CODEMODE_H */
