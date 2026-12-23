/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file TtyCells.hpp

File Description:
##  A page placed in cells (cluster::VisionPage) drawn in the terminal with the theme
\**************************************************************/

#ifndef TTY_CELLS_H
    #define TTY_CELLS_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>                  // _cold, _nodiscard

    /* cluster */
    #include "cluster/ui/tty/TtyGraph.hpp"      // cluster::GraphColors
    #include "../Cells.hpp"                     // cluster::VisionLine, cluster::VisionTone

    /* type */
    #include <ftxui/dom/elements.hpp>           // ftxui::Element

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* PROTOTYPE */

_cold _nodiscard ftxui::Color tone_color(const cluster::VisionTone tone, const cluster::GraphColors& colors);

// One line of a page, a space before it
_cold _nodiscard ftxui::Element cells_row(const cluster::VisionLine& line, const cluster::GraphColors& colors);

} // namespace end

#endif /* TTY_CELLS_H */
