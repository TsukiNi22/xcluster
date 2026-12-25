/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file main.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/base/Memory.hpp"
#include "cluster/app/Name.hpp"
#include "cluster/app/Core.hpp"
#include "cluster/app/Demo.hpp"
#include <algorithm>
#include <exception>
#include <iostream>
#include <csignal>
#include <cstdlib>
#include <cstdio>
#include <string>

_cold static bool rtk_mode(const int argc, char* argv[])
{
    // --rtk / XCLUSTER_RTK=1: errors on one plain line too (the parser may fail before the options exist)
    const char* env = std::getenv("XCLUSTER_RTK");
    return std::any_of(argv, argv + argc, [](const char* arg) {return std::string(arg) == "--rtk";}) || (env && std::string(env) != "0" && std::string(env) != "");
}

_cold int main(int argc, char* argv[])
{
    // Init core class ...
    cluster::memory_setup(); // before any thread
    cluster::Core core;
    std::signal(SIGPIPE, SIG_IGN); // a dead agent must not kill the cluster

    try {
        // Call to the main endpoint
        cluster::set_program_args(argc, argv);
        cluster::name_load(); // its name on this computer, for what it says from the start (the help, the errors)
        core.init(argc, argv);
        core.run();
        if (cluster::upgrade_requested()) cluster::upgrade_exec(); // updated: the new binary in place of this one (back here: it failed)
    } catch (const utils::exception::IException& e) { // Custom error
        if (e.isNone() && e.getCode() == utils::exception::InternalCode::Exit) return OK; // Exit - no error
        if (rtk_mode(argc, argv)) std::cerr << cluster::display_name() << ": error: " << e.what() << ": " << cluster::display_named(e.info()) << std::endl; // one plain line
        else std::cerr << cluster::display_name() << ": " << e.what() << ": " << cluster::display_named(e.info()) << std::endl;
        return KO;
    } catch (const std::exception& e) { // Standard error
        std::cerr << cluster::display_name() << ": " << cluster::display_named(e.what()) << std::endl;
        return KO;
    }

    // everything is saved and stopped: the end at once, never the destructors of the statics under the threads still ending (a request, a notification); the
    // demo removes its folder at its exit
    const int code = core.exit();
    if (cluster::demo_enabled()) return code;
    std::cout.flush();
    std::cerr.flush();
    (void)std::fflush(stdout);
    (void)std::fflush(stderr);
    std::_Exit(code);
}
