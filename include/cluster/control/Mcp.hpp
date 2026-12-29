/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Mcp.hpp

File Description:
##  MCP server (stdio, JSON-RPC 2.0) started by the global session:
##  its tools are forwarded to the control socket of xcluster
\**************************************************************/

#ifndef CLUSTER_MCP_H
    #define CLUSTER_MCP_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>        // _cold, _nodiscard
    #include "../base/Types.hpp"      // cluster::Json
    #include <atomic>                 // std::atomic
    #include <string>                 // std::string

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* FUNCTION */

_cold _nodiscard cluster::Json mcp_tools(void);                             // tools/list
// tools/list of a sub-session (XCLUSTER_SESSION): its own tasks / schedules; names: the tools the core opens to it, empty when not told
_cold _nodiscard cluster::Json mcp_sub_tools(const std::string& session, std::string* names = nullptr);
// a call which cannot work as made (no model): the tools meant by an unknown name; the arguments of a tool, a misspelled one named
_cold _nodiscard std::string mcp_unknown_help(const std::string& asked, const cluster::Json& tools);                    // tools: the ones of the caller
_cold _nodiscard std::string mcp_arguments_help(const cluster::Json& tool, const cluster::Json& arguments, const bool failed); // empty: nothing to say
_cold _nodiscard cluster::Json mcp_call(const std::string& name, const cluster::Json& arguments, const std::atomic<bool>* cancelled = nullptr); // tools/call -> control request
_cold int mcp_serve(void);
_cold int mcp_call_cli(const std::string& tool);  // xcluster mcp-call <tool>: a call of a script of execute (arguments on stdin, the whole answer out)
_cold int mcp_run(const std::string& name);       // xcluster mcp-run <name>: a local server of [mcp] servers run in place of it (the shared connectors of codex)
// the custom servers of [mcp] servers as entries of an mcpServers object ("name: command args" -> stdio, "name: https://..." -> http)
_cold _nodiscard cluster::Json mcp_servers(const std::vector<std::string>& servers);                                                  // loop on stdin / stdout until the end of stdin

} // namespace end

#endif /* CLUSTER_MCP_H */
