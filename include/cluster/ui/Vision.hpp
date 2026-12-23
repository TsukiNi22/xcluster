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
##  @file Vision.hpp

File Description:
##  The vision view: every project at a glance - its data (grouped by what needs the user), its page of cards and its time axis
\**************************************************************/

#ifndef VISION_H
    #define VISION_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>                // _cold, _nodiscard

    /* cluster */
    #include "../base/Types.hpp"              // cluster::Json, cluster::Snapshot, cluster::Task

    /* type */
    #include <cstddef>                        // std::size_t
    #include <cstdint>                        // std::int64_t
    #include <string>                         // std::string
    #include <vector>                         // std::vector

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* TYPEDEF */

enum class VisionTone {Text, Muted, Accent, Ok, Warn, Error, Busy}; // the colours of the theme a span is drawn with

//----------------------------------------------------------------//
/* STRUCT */

class Manager;

struct VisionSpan {
    std::string text;
    cluster::VisionTone tone = cluster::VisionTone::Text;
    bool bold = false;
};

using VisionLine = std::vector<cluster::VisionSpan>;

struct VisionCard {             // where something selectable is drawn, in cells of the page
    std::size_t index = 0;      // the project (the page), the session (the details of a project)
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

struct VisionPage {
    std::vector<cluster::VisionLine> lines;
    std::vector<cluster::VisionCard> cards;   // in reading order
};

struct VisionMark {             // a state as shown: the meaning never told by its colour alone
    const char* mark;
    const char* word;
    cluster::VisionTone tone;
};

struct VisionGroup {
    const char* id;
    const char* title;
    const char* state;          // whose mark its title takes
};

inline constexpr cluster::VisionGroup VISION_GROUPS[] = {{"needs", "NEEDS YOU", "waiting"}, {"working", "WORKING", "working"}, {"todo", "STEPS LEFT", "todo"},
    {"idle", "IDLE", "idle"}, {"done", "DONE", "done"}}; // in the order of what matters

//----------------------------------------------------------------//
/* PROTOTYPE */

// The mark of a state: waiting, error, working, background, todo (steps left), done, else idle
_cold _nodiscard cluster::VisionMark vision_mark(const std::string& state);

// The projects of the sessions (their git root, else their folder), from the code only (no model): {now, from, counts: {sessions, working,
// waiting, error, idle, done, stepsDone, stepsTotal}, projects: [{name, root, path, group (needs | working | todo | idle | done), state, first,
// last, working, done, total, percent (-1: no step), current, next, request, steps, summary, sessions, files, image, sig}]}, ordered by group,
// then the most recent first; a project and a session also carry mark, word, tone (their state as shown), groups: [{id, title, mark, tone}]; images: the last picture of each project looked for (a scan of its folders: not at a live refresh)
_cold _nodiscard cluster::Json vision_collect(const std::vector<cluster::Snapshot>& sessions, const std::vector<cluster::Task>& tasks,
    const std::int64_t now, const bool images);

_cold _nodiscard cluster::Json vision_data(const cluster::Manager& manager, const bool images = true);

// The page of cards, width columns: the counts, then the groups (a card per project: 1 to 3 columns; idle and done: one line each);
// selected: the project marked (-1: none)
_cold _nodiscard cluster::VisionPage vision_layout(const cluster::Json& data, const int width, const int selected);

// Everything of one project (its steps, summaries, sessions, files); selected: the session marked
_cold _nodiscard cluster::VisionPage vision_details(const cluster::Json& data, const std::size_t project, const int width, const int selected);

// The time axis: one row per project (✓ done ─ worked ▶ running ··· ○ to come)
_cold _nodiscard cluster::VisionPage vision_timeline(const cluster::Json& data, const int width);

// The view as text (the local /vision, where no page is drawn): the page of cards then the time axis
_cold _nodiscard std::string vision_text(const cluster::Json& data, const int width);

// The time axis drawn (the window, the web page): an SVG of the rows of vision_timeline
_cold _nodiscard std::string vision_svg(const cluster::Json& data);

// The gist of each project by a small model (A.a "Hybride"): the cached one put in data (gist, gist_pending); open: the view shown - the
// projects changed since asked again in the background (a daily cap), never when the view is closed
_cold void vision_gists(cluster::Manager& manager, cluster::Json& data, const bool open);

// The summaries and steps in the language of the translated view (when it is on for the titles)
_cold void vision_translate(cluster::Manager& manager, cluster::Json& data);

} // namespace end

#endif /* VISION_H */
