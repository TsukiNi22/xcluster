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
##  @file AskLayout.cpp

File Description:
##  The layout of the question popup in the terminal (see AskLayout.hpp)
\**************************************************************/

#include "cluster/ask/AskLayout.hpp"
#include <algorithm>

//----------------------------------------------------------------//
/* FUNCTION */

_cold int cluster::ask_box_width(const int screen, const bool previews)
{
    const int wanted = previews ? std::clamp(screen - 4, 96, 150) : 96;
    return std::max(20, std::min(wanted, screen - 2)); // its frame inside the screen: the right side never cut
}

_cold int cluster::flow_rows(const std::vector<int>& widths, const int room)
{
    int rows = 0;
    int used = 0;
    for (const int width: widths) {
        if (rows == 0 || used + width > room) {
            ++rows;
            used = 0;
        }
        used += width;
    }
    return std::max(1, rows);
}

_cold cluster::AskRooms cluster::ask_rooms(const int free, const int listLines, const int focusLines, const int chatLines, const bool chat)
{
    if (!chat) return {std::max(3, free), 0};
    const int needed = std::min(listLines, focusLines + 2); // the option under the cursor whole, its marks
    const int least = std::min(3, chatLines);
    const int chatRoom = std::clamp(std::min(chatLines, free - needed), least, 16);
    return {std::max(3, free - chatRoom), chatRoom};
}

_cold cluster::AskWindow cluster::ask_window(const std::vector<int>& heights, const std::size_t focus, const int room)
{
    cluster::AskWindow window;
    if (heights.empty()) return window;
    const std::size_t at = std::min(focus, heights.size() - 1);
    int total = 0;
    for (const int height: heights)
        total += height;
    window.last = heights.size() - 1;
    if (total <= room) return window;
    const int list = std::max(1, room - 2); // a line for the mark of the options above, one for the ones below
    window.first = at;
    window.last = at;
    if (heights[at] > list) { // alone, and a part of its lines: a mark of its lines above and one of the ones below
        window.clipped = true;
        window.lines = std::max(1, list - 2);
        return window;
    }
    int used = heights[at];
    for (bool grew = true; grew;) {
        grew = false;
        if (window.last + 1 < heights.size() && used + heights[window.last + 1] <= list) {
            used += heights[++window.last];
            grew = true;
        }
        if (window.first > 0 && used + heights[window.first - 1] <= list) {
            used += heights[--window.first];
            grew = true;
        }
    }
    return window;
}
