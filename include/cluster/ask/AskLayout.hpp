/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 08/12/2026 by @author Tsukini

File Name:
##  @file AskLayout.hpp

File Description:
##  The layout of the question popup in the terminal: its width from
##  the screen, the rows of a flowed line, the room of the options and
##  of the chat about them, the options shown around the cursor
\**************************************************************/

#ifndef ASKLAYOUT_H
    #define ASKLAYOUT_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>              // _cold, _nodiscard

    /* type */
    #include <functional>                   // std::function
    #include <algorithm>                    // std::max
    #include <optional>                     // std::optional
    #include <cstddef>                      // std::size_t
    #include <string>                       // std::string
    #include <vector>                       // std::vector
    #include <map>                          // std::map

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* TYPE */

struct AskRooms {
    int list = 0;   // lines of the options (their marks counted)
    int chat = 0;   // lines of the chat about them (its marks counted, its frame not)
};

struct AskWindow {
    std::size_t first = 0;  // the first option shown
    std::size_t last = 0;   // the last one shown
    bool clipped = false;   // the option under the cursor taller than the room: a part of its lines, scrolled
    int lines = 0;          // its lines shown when clipped (a mark above and one below counted out of the room)
};

//----------------------------------------------------------------//
/* DEFINE */

// the width inside the frame of the popup: the one wanted (96, wider with previews up to 150), never more than the screen leaves
_cold _nodiscard int ask_box_width(const int screen, const bool previews);
// the pieces of a line flowed in `room` columns: those of each row (a piece wider than the room: alone on its row)
_cold _nodiscard std::vector<std::vector<std::size_t>> flow_lines(const std::vector<int>& widths, const int room);
// the texts of a popup in the translated view: all of them or none (never a question and its options in two languages); `translate`: called on
// each (the missing ones asked), `wanted`: the ones a translation is due for
_cold _nodiscard std::map<std::string, std::string> translated_together(const std::vector<std::string>& texts,
    const std::function<std::optional<std::string>(const std::string&)>& translate, const std::function<bool(const std::string&)>& wanted);
// the rows a line of pieces takes once flowed in `room` columns (a piece wider than the room: alone on its row)
_cold _nodiscard inline int flow_rows(const std::vector<int>& widths, const int room) {return std::max(1, static_cast<int>(cluster::flow_lines(widths, room).size()));};
// the lines left to the options and to the chat: the option under the cursor whole first, then the chat (3 to 16 lines), then the rest
_cold _nodiscard cluster::AskRooms ask_rooms(const int free, const int listLines, const int focusLines, const int chatLines, const bool chat);
// the options shown around the one under the cursor within `room` lines (the marks of the ones above / below counted)
_cold _nodiscard cluster::AskWindow ask_window(const std::vector<int>& heights, const std::size_t focus, const int room);

//----------------------------------------------------------------//
/* FUNCTION */

// the preview beside the options (else under them): the options on 54 columns, the preview on 50 at least
_cold _nodiscard inline bool ask_side_by_side(const int box) {return box >= 110;};

} // namespace end
#endif /* ASKLAYOUT_H */
