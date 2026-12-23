/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 17/12/2026 by @author Tsukini

File Name:
##  @file Vision.hpp

File Description:
##  The vision view: every project at a glance - a common time axis (one row per project) and a card per project
\**************************************************************/

#ifndef VISION_H
    #define VISION_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>                // _cold, _nodiscard

    /* cluster */
    #include "../base/Types.hpp"              // cluster::Json

    /* type */
    #include <string>                         // std::string

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* DEFINE */

class Manager;

//----------------------------------------------------------------//
/* FUNCTION */

// The projects of the sessions (their git root, else their folder), from the code only (no model): {now, from, projects: [{name, root, first,
// last, working, done, total, percent (-1: unknown), summary, sessions: [{id, name, state}]}]}, the most recent first
_cold _nodiscard cluster::Json vision_data(const cluster::Manager& manager);

// The view as text, width columns: the time axis (✓ done ─ worked ▶ running ··· ○ to come) then a card per project
_cold _nodiscard std::string vision_text(const cluster::Json& data, const int width);

// The time axis drawn (the window, the web page): an SVG of the rows of vision_text
_cold _nodiscard std::string vision_svg(const cluster::Json& data);

// The gist of each project by a small model (A.a "Hybride"): the cached one put in data (gist, gist_pending); open: the view shown - the
// projects changed since asked again in the background (a daily cap), never when the view is closed
_cold void vision_gists(cluster::Manager& manager, cluster::Json& data, const bool open);

} // namespace end

#endif /* VISION_H */
