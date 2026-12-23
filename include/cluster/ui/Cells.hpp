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
##  @file Cells.hpp

File Description:
##  Pages placed in cells with no interface (the vision view, the background work): their spans, their cards and the lines cut to fit
\**************************************************************/

#ifndef CELLS_H
    #define CELLS_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>                // _cold, _nodiscard

    /* type */
    #include <cstddef>                        // std::size_t
    #include <string>                         // std::string
    #include <vector>                         // std::vector

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* TYPEDEF */

enum class VisionTone {Text, Muted, Accent, Ok, Warn, Error, Busy}; // the colours of the theme a span is drawn with

//----------------------------------------------------------------//
/* STRUCT */

struct VisionSpan {
    std::string text;
    cluster::VisionTone tone = cluster::VisionTone::Text;
    bool bold = false;
};

using VisionLine = std::vector<cluster::VisionSpan>;

struct VisionCard {             // where something selectable is drawn, in cells of the page
    std::size_t index = 0;      // the project (vision), the session (its details), the row (the background work)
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

//----------------------------------------------------------------//
/* PROTOTYPE */

// The mark of a state: waiting, error, working, background, todo (steps left), done, else idle
_cold _nodiscard cluster::VisionMark vision_mark(const std::string& state);

// The name of a tone in the data of a page (the window, the web page), and back (unknown: the text one)
_cold _nodiscard const char* tone_name(const cluster::VisionTone tone);
_cold _nodiscard cluster::VisionTone tone_of(const std::string& name);

/* cells */
_cold _nodiscard std::size_t text_cells(const std::string& text);
_cold _nodiscard std::size_t line_cells(const cluster::VisionLine& line);
_cold _nodiscard std::string repeated(const std::string& glyph, const std::size_t count);

/* lines */
// The line held to width cells (the span passing it cut, the rest dropped); padded: filled up to width
_cold _nodiscard cluster::VisionLine line_fit(const cluster::VisionLine& line, const std::size_t width, const bool padded);

// The words of text on lines of width cells, most lines at most (0: every one), the last one ended by "…" when more was left
_cold _nodiscard std::vector<std::string> line_wrap(const std::string& text, const std::size_t width, const std::size_t most);

// A path held to width cells from its end: the folder itself is what tells it
_cold _nodiscard std::string path_tail(const std::string& path, const std::size_t width);

// Items side by side on lines of width cells ("·" between them), most lines at most: what is left told by "+N more"
_cold _nodiscard std::vector<cluster::VisionLine> line_packed(const std::vector<cluster::VisionSpan>& items, const std::size_t width, const std::size_t most);

_cold _nodiscard cluster::VisionLine line_bar(const long done, const long total, const std::size_t cells);

/* page */
// Text wrapped under its lead: the next lines set in as far as the lead is wide
_cold void page_say(cluster::VisionPage& page, const std::string& text, const std::size_t width, const cluster::VisionTone tone, const std::string& lead = "",
    const std::size_t most = 0);

// The side of a card set before its lines, each held to inner cells: its shape changes with the choice, not only its colour
// The scroll of a body of that many lines that brings the card chosen in view, the first one with what is above it
_cold void cells_follow(const std::vector<cluster::VisionCard>& cards, const std::size_t chosen, const int body, int& scroll);

// The card at a cell of the page, else nullptr
_cold _nodiscard const cluster::VisionCard* cells_at(const std::vector<cluster::VisionCard>& cards, const int x, const int y);

_cold void card_side(std::vector<cluster::VisionLine>& body, const std::size_t inner, const cluster::VisionTone tone, const bool selected);

} // namespace end

#endif /* CELLS_H */
