/**************************************************************\
Edition:
##  @date 08/12/2026 by @author Tsukini

File Name:
##  @file ask_layout.cpp

File Description:
##  Unit test of the layout of the question popup in the terminal
##  (cluster::ask_*: its width from the screen, the rows of a flowed
##  line, the room of the options and of the chat, the options shown
##  around the cursor). No framework: exit code 0 = ok.
\**************************************************************/

#define _Attribute

#include <utils/utils.hpp>
#include "cluster/ask/AskLayout.hpp"
#include <iostream>
#include <numeric>
#include <string>
#include <vector>

static int failures = 0;

static void check(const bool ok, const std::string& what, const int line)
{
    if (ok) return;
    ++failures;
    std::cerr << "FAIL line " << line << ": " << what << std::endl;
}

#define CHECK(condition) check((condition), #condition, __LINE__)

static int shown(const std::vector<int>& heights, const cluster::AskWindow& window)
{
    // the lines the options shown take, their marks with them
    int used = window.first > 0 ? 1 : 0;
    if (window.last + 1 < heights.size()) ++used;
    if (window.clipped) return used + window.lines + 2;
    for (std::size_t i = window.first; i <= window.last; ++i)
        used += heights[i];
    return used;
}

int main(void)
{
    { // the width: the one wanted, never more than the screen leaves (its frame of 2 columns inside it)
        CHECK(cluster::ask_box_width(200, false) == 96);
        CHECK(cluster::ask_box_width(200, true) == 150);
        CHECK(cluster::ask_box_width(130, true) == 126);
        for (const int screen: {24, 40, 60, 80, 97, 98, 99, 100, 120, 160, 300})
            for (const bool previews: {false, true})
                CHECK(cluster::ask_box_width(screen, previews) + 2 <= std::max(22, screen));
        CHECK(cluster::ask_box_width(80, true) == 78);
        CHECK(!cluster::ask_side_by_side(cluster::ask_box_width(100, true)) && cluster::ask_side_by_side(cluster::ask_box_width(140, true)));
    }
    { // a line of pieces flowed: a new row when the next piece does not fit, a piece wider than the room alone on its row
        CHECK(cluster::flow_rows({}, 80) == 1);
        CHECK(cluster::flow_rows({10, 10, 10}, 30) == 1);
        CHECK(cluster::flow_rows({10, 10, 11}, 30) == 2);
        CHECK(cluster::flow_rows({40, 5}, 30) == 2);
        CHECK(cluster::flow_rows({12, 18, 22, 15, 20, 12}, 40) == 3);
    }
    { // the rooms: the option under the cursor whole first, then the chat (3 to 16 lines), then the other options
        const cluster::AskRooms none = cluster::ask_rooms(30, 50, 8, 0, false);
        CHECK(none.list == 30 && none.chat == 0);
        const cluster::AskRooms both = cluster::ask_rooms(30, 50, 8, 40, true);
        CHECK(both.list + both.chat == 30 && both.list >= 10 && both.chat == 16);
        const cluster::AskRooms tight = cluster::ask_rooms(14, 50, 12, 40, true);
        CHECK(tight.list >= 11 && tight.chat == 3);
        const cluster::AskRooms shortChat = cluster::ask_rooms(30, 20, 5, 2, true);
        CHECK(shortChat.chat == 2 && shortChat.list == 28);
        const cluster::AskRooms tiny = cluster::ask_rooms(2, 10, 4, 10, true);
        CHECK(tiny.list >= 3 && tiny.chat == 3);
    }
    { // the options: all of them when they fit; else around the cursor within the room, the marks counted
        const std::vector<int> few = {2, 3, 2};
        const cluster::AskWindow all = cluster::ask_window(few, 1, 10);
        CHECK(all.first == 0 && all.last == 2 && !all.clipped);
        const std::vector<int> many = {3, 3, 6, 9, 9, 3, 1};
        for (std::size_t focus = 0; focus < many.size(); ++focus)
            for (const int room: {8, 12, 16, 20, 30}) {
                const cluster::AskWindow window = cluster::ask_window(many, focus, room);
                CHECK(window.first <= focus && focus <= window.last);
                CHECK(shown(many, window) <= std::max(room, 5));
                CHECK(window.clipped == (many[focus] > room - 2));
            }
        const cluster::AskWindow tall = cluster::ask_window(many, 3, 8);
        CHECK(tall.clipped && tall.first == 3 && tall.last == 3 && tall.lines == 4);
        const cluster::AskWindow last = cluster::ask_window(many, 6, 12);
        CHECK(last.last == 6 && !last.clipped && last.first >= 4);
        CHECK(cluster::ask_window({}, 0, 10).last == 0);
        CHECK(cluster::ask_window({4, 4}, 9, 20).last == 1); // a cursor past the end: the last option
    }
    if (failures == 0) std::cout << "ask_layout: ok" << std::endl;
    return failures == 0 ? 0 : 1;
}
