/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file xcluster-mcp.cpp

File Description:
##  xcluster-mcp [mcp | mcp-run <name>]
##  The MCP server of a session in a small binary of its own: one
##  runs for every agent, so only what MCP needs is linked (no
##  window toolkit, no web server). Started in place of
##  "xcluster mcp" when it is installed beside xcluster.
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/control/Mcp.hpp"
#include "cluster/base/Memory.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/app/Name.hpp"
#include <exception>
#include <iostream>
#include <csignal>
#include <string>

_cold int main(int argc, char* argv[])
{
    cluster::memory_setup(); // before any thread
    std::signal(SIGPIPE, SIG_IGN); // a client gone must not kill it silently

    try {
        cluster::set_program_args(argc, argv);
        cluster::name_load();
        cluster::complete_path(); // the tools of the user found whoever started it
        // two internal forms written by the core, no flag nor help: nothing for a parser to do
        if (argc > 1 && std::string(argv[1]) == "mcp-run") return cluster::mcp_run(argc > 2 ? argv[2] : ""); // xstyle: ignore LU-ARGS (two internal forms)
        return cluster::mcp_serve();
    } catch (const utils::exception::IException& e) {
        std::cerr << cluster::display_name() << "-mcp: " << e.what() << ": " << e.info() << std::endl;
    } catch (const std::exception& e) {
        std::cerr << cluster::display_name() << "-mcp: " << e.what() << std::endl;
    }
    return 1;
}
