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
##  @file Background.hpp

File Description:
##  What a session has in the background, by kind (agents, shells, monitors and wake-ups, heavy jobs): its data, its order and its page
\**************************************************************/

#ifndef BACKGROUND_H
    #define BACKGROUND_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>                // _cold, _nodiscard

    /* cluster */
    #include "../base/Types.hpp"              // cluster::Json, cluster::Snapshot, cluster::Schedule
    #include "Cells.hpp"                      // cluster::VisionPage

    /* type */
    #include <functional>                     // std::function
    #include <cstdint>                        // std::int64_t
    #include <string>                         // std::string
    #include <vector>                         // std::vector

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* TYPEDEF */

using BackgroundTail = std::function<std::string(const std::string&)>; // the end of the output file of a shell

//----------------------------------------------------------------//
/* PROTOTYPE */

// The end of the output file of a shell, as every front-end reads it
_cold _nodiscard std::string background_tail(const std::string& path);

// The background work of a session: {session, owner, sections: [{id (agents | shells | watch | jobs), title, icon, counts: {running, waiting, failed,
// queued, done}, items, folded (the ones over)}]}, an empty kind left out. Items: {key, id, kind, state, mark, word, tone, title, meta, time, stats, action,
// result, reason, command, last, depth, stop (agent | job | schedule | "")}, ordered failed / waiting, then running, then over; agents as their tree
_cold _nodiscard cluster::Json background_collect(const cluster::Snapshot& s, const cluster::Json& jobs, const std::vector<cluster::Schedule>& schedules,
    const std::int64_t now_ms, const cluster::BackgroundTail& tail);

// What can be chosen, in the order drawn: the items of each section, its fold line ({fold: id, count, open}), then the folded ones of an open section
_cold _nodiscard cluster::Json background_rows(const cluster::Json& data, const std::vector<std::string>& open);

// The page, width columns: a section per kind, an agent a card, the rest a line; selected: the row chosen (-1: none)
_cold _nodiscard cluster::VisionPage background_layout(const cluster::Json& data, const std::vector<std::string>& open, const int width, const int selected);

// Everything of one item, its texts whole and wrapped
_cold _nodiscard cluster::VisionPage background_details(const cluster::Json& item, const int width);

// One counter per kind, words: "⧉ 2 agents (1 running) · $ 1 shell", else what runs only: "⧉1 $1"; empty: nothing
_cold _nodiscard std::string background_badge(const cluster::Snapshot& s, const cluster::Json& jobs, const bool words);

} // namespace end

#endif /* BACKGROUND_H */
