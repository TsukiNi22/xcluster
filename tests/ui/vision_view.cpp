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
##  @file vision_view.cpp

File Description:
##  The vision view: its projects from the sessions, the page placed at several widths, and the terminal view drawn
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyVision.hpp"
#include "cluster/ui/Vision.hpp"
#include <ftxui/screen/screen.hpp>
#include <ftxui/screen/string.hpp>
#include <ftxui/dom/node.hpp>
#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

//----------------------------------------------------------------//
/* FUNCTION */

static int failed = 0;

static void expect(const bool ok, const std::string& what)
{
    if (ok) return;
    std::cerr << "vision: " << what << std::endl;
    ++failed;
}

static cluster::Snapshot session_(const std::string& id, const std::string& name, const std::string& folder, const std::vector<std::string>& todos)
{
    cluster::Snapshot s;
    s.spec.id = id;
    s.spec.name = name;
    s.spec.cwd = "/nonexistent/vision/" + folder;
    s.spec.created = 1000;
    s.spec.usedAt = 2000;
    s.state = cluster::State::Idle;
    for (const std::string& status: todos) {
        cluster::Todo todo;
        todo.content = status + " step of " + name;
        todo.status = status;
        s.todos.push_back(todo);
    }
    return s;
}

static int widest_(const cluster::VisionPage& page)
{
    int most = 0;
    for (const cluster::VisionLine& line: page.lines) {
        int cells = 0;
        for (const cluster::VisionSpan& span: line)
            cells += ftxui::string_width(span.text);
        most = std::max(most, cells);
    }
    return most;
}

static std::string drawn_(cluster::VisionView& view, const int width, const int height)
{
    ftxui::Screen screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, view.render(width, height, cluster::GraphColors{}));
    return screen.ToString();
}

int vision_checks(void)
{
    std::vector<cluster::Snapshot> sessions = {
        session_("s1", "writer", "alpha", {"completed", "pending"}),
        session_("s2", "asker", "beta", {}),
        session_("s3", "builder", "gamma", {"completed", "in_progress", "pending"}),
        session_("s4", "closer", "delta", {"completed"}),
        session_("s5", "s5", "漢字プロジェクト", {}),
    };
    cluster::Permission asked;
    asked.tool = "Bash";
    asked.description = "run the tests";
    sessions[1].permissions.push_back(asked);
    sessions[2].state = cluster::State::Working;

    const cluster::Json data = cluster::vision_collect(sessions, {}, 3000, false);
    const cluster::Json& projects = data["projects"];
    expect(projects.size() == 5, "a project per folder");
    expect(projects[0].value("name", "") == "beta" && projects[0].value("group", "") == "needs", "the one waiting for the user first");
    expect(projects[1].value("name", "") == "gamma" && projects[1].value("group", "") == "working", "then the working one");
    expect(projects[2].value("name", "") == "alpha" && projects[2].value("group", "") == "todo", "then the one with steps left");
    expect(projects[3].value("group", "") == "idle" && projects[4].value("name", "") == "delta", "then idle, then done");
    expect(projects[0].value("request", "") == "Bash: run the tests", "what is asked");
    expect(projects[0].value("word", "") == "waiting for you" && projects[0].value("tone", "") == "warn", "the state told by a word and a tone");
    expect(projects[3]["sessions"][0].value("name", "") == "unnamed session", "never a bare id");
    expect(data["counts"].value("waiting", 0) == 1 && data["counts"].value("stepsTotal", 0) == 6, "the counts");

    const cluster::VisionPage narrow = cluster::vision_layout(data, 40, 0);
    const cluster::VisionPage wide = cluster::vision_layout(data, 160, 0);
    expect(widest_(narrow) <= 40 && widest_(wide) <= 160, "the lines fit their width, wide characters included");
    expect(narrow.cards.size() == 5 && wide.cards.size() == 5, "a card per project");
    bool beside = false;
    for (const cluster::VisionCard& card: narrow.cards)
        expect(card.x == 0, "one column when narrow");
    const std::vector<cluster::Snapshot> two = {session_("a", "one", "a", {"pending"}), session_("b", "two", "b", {"pending"})};
    const cluster::VisionPage pair = cluster::vision_layout(cluster::vision_collect(two, {}, 3000, false), 160, -1);
    for (const cluster::VisionCard& card: pair.cards)
        beside = beside || card.x > 0;
    expect(beside, "columns side by side when wide");
    const std::string text = cluster::vision_text(data, 100);
    expect(text.find("NEEDS YOU (1)") != std::string::npos && text.find("? Bash: run the tests") != std::string::npos, "the request under its group");
    expect(text.find("Timeline") != std::string::npos && text.find("no list") == std::string::npos, "the time axis, nothing said of an empty list");

    expect(cluster::vision_text(cluster::vision_collect({}, {}, 3000, false), 80).starts_with("No project yet"), "no project");
    std::vector<cluster::Snapshot> many;
    for (int i = 0; i < 25; ++i)
        many.push_back(session_("m" + std::to_string(i), "many" + std::to_string(i), "p" + std::to_string(i), {"pending"}));
    const cluster::VisionPage long_page = cluster::vision_layout(cluster::vision_collect(many, {}, 3000, false), 100, 24);
    expect(long_page.cards.size() == 25 && widest_(long_page) <= 100, "25 projects");

    // the view of the terminal drawn, its keys
    cluster::VisionView view;
    std::string opened;
    view.setData(data);
    view.open();
    view.onOpen = [&opened](const std::string& id) {opened = id;};
    std::string screen = drawn_(view, 120, 40);
    for (const char* shown: {"Vision", "NEEDS YOU", "beta", "gamma", "alpha", "delta", "Enter details"})
        expect(screen.find(shown) != std::string::npos, std::string("drawn: ") + shown);
    expect(view.key(ftxui::Event::ArrowRight) == cluster::VisionView::Result::Handled && view.selected() == 1, "the next card");
    (void)view.key(ftxui::Event::Home);
    (void)view.key(ftxui::Event::ArrowDown);
    expect(view.selected() == 1, "the card under");
    (void)view.key(ftxui::Event::Home);
    expect(view.key(ftxui::Event::Return) == cluster::VisionView::Result::Handled && view.shown() == cluster::VisionView::Shown::Details, "Enter: the details");
    screen = drawn_(view, 120, 40);
    expect(screen.find("Sessions") != std::string::npos && screen.find("asker") != std::string::npos, "the details drawn");
    expect(view.key(ftxui::Event::Return) == cluster::VisionView::Result::Close && opened == "s2", "Enter again: its session");
    (void)view.key(ftxui::Event::Escape);
    expect(view.shown() == cluster::VisionView::Shown::Cards, "Esc: back to the cards");
    (void)view.key(ftxui::Event::Character("t"));
    expect(drawn_(view, 80, 20).find("Timeline") != std::string::npos, "t: the time axis");
    (void)view.key(ftxui::Event::Escape);
    expect(view.key(ftxui::Event::Escape) == cluster::VisionView::Result::Close, "Esc closes");
    expect(drawn_(view, 40, 10).find("Vision") != std::string::npos, "a small terminal");
    return failed;
}
