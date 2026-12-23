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
##  @file background_view.cpp

File Description:
##  The background work of a session: its kinds, their order and tree, the page placed at several widths, and the terminal view drawn
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyBackground.hpp"
#include "cluster/ui/Background.hpp"
#include <ftxui/screen/screen.hpp>
#include <ftxui/screen/string.hpp>
#include <ftxui/dom/node.hpp>
#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

//----------------------------------------------------------------//
/* DEFINE */

constexpr std::int64_t NOW = 10'000'000; // ms

//----------------------------------------------------------------//
/* FUNCTION */

static int failed = 0;

static void expect(const bool ok, const std::string& what)
{
    if (ok) return;
    std::cerr << "background: " << what << std::endl;
    ++failed;
}

static cluster::SubAgent task_(const std::string& id, const std::string& status, const std::int64_t age)
{
    cluster::SubAgent a;
    a.taskId = id;
    a.toolUseId = "call-" + id;
    a.description = "work of " + id;
    a.type = "Explore";
    a.status = status;
    a.started = NOW - age;
    a.ended = status == "running" ? 0 : NOW - 1000;
    return a;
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

static std::string text_(const cluster::VisionPage& page)
{
    std::string out;
    for (const cluster::VisionLine& line: page.lines) {
        for (const cluster::VisionSpan& span: line)
            out += span.text;
        out += '\n';
    }
    return out;
}

static cluster::Json collect_(const cluster::Snapshot& s, const cluster::Json& jobs = cluster::Json::object(), const std::vector<cluster::Schedule>& schedules = {})
{
    return cluster::background_collect(s, jobs, schedules, NOW, [](const std::string&) {return std::string("older\nlast line of its output\n");});
}

static const cluster::Json& section_(const cluster::Json& data, const std::size_t i)
{
    return data["sections"][i];
}

static std::string drawn_(cluster::BackgroundView& view, const int width, const int height)
{
    ftxui::Screen screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, view.render(width, height, cluster::GraphColors{}));
    return screen.ToString();
}

static cluster::Snapshot mixed_(void)
{
    cluster::Snapshot s;
    s.spec.id = "s1";
    s.spec.name = "worker";
    cluster::SubAgent agent = task_("a1", "running", 30'000);
    agent.tokens = 12'300;
    agent.toolUses = 8;
    agent.lastTool = "Read";
    cluster::SubAgent done = task_("a2", "done", 50'000);
    done.summary = "found the two places";
    cluster::SubAgent shell = task_("sh", "failed", 20'000);
    shell.kind = "shell";
    shell.description = "npm test";
    shell.prompt = "npm test --silent";
    shell.error = "Command failed with exit code 1";
    cluster::SubAgent monitor = task_("mo", "running", 10'000);
    monitor.kind = "shell";
    monitor.group = "monitor";
    monitor.description = "watch the log";
    monitor.outputFile = "/nonexistent/monitor.log";
    s.agents = {agent, done, shell, monitor};
    return s;
}

static void kinds_(void)
{
    cluster::Snapshot empty;
    empty.spec.id = "s9";
    const cluster::Json nothing = collect_(empty);
    expect(nothing["sections"].empty(), "0 item: no section");
    expect(text_(cluster::background_layout(nothing, {}, 80, 0)).find("nothing in the background") != std::string::npos, "0 item: said");
    expect(cluster::background_badge(empty, cluster::Json::object(), true).empty(), "0 item: no badge");

    const cluster::Snapshot s = mixed_();
    const cluster::Json jobs = {{"jobs", cluster::Json::array({
        {{"id", "j1"}, {"session", "s1"}, {"state", "running"}, {"name", "build"}, {"command", "make -j2"}, {"started", NOW / 1000 - 65}},
        {{"id", "j2"}, {"session", "s2"}, {"state", "running"}, {"name", "not ours"}},
    })}};
    cluster::Schedule wake;
    wake.id = "w1";
    wake.session = "s1";
    wake.text = "look at the run again";
    wake.at = NOW / 1000 + 3600;
    const cluster::Json data = collect_(s, jobs, {wake});
    expect(data["sections"].size() == 4, "4 kinds");
    if (data["sections"].size() != 4) return;
    expect(section_(data, 0)["id"] == "agents" && section_(data, 1)["id"] == "shells" && section_(data, 2)["id"] == "watch" && section_(data, 3)["id"] == "jobs",
        "their order: agents first");
    expect(section_(data, 0)["items"].size() == 1 && section_(data, 0)["folded"].size() == 1, "the done agent folded");
    expect(section_(data, 1)["items"][0]["exit"] == "exit 1" && section_(data, 1)["counts"]["failed"] == 1, "the shell: its exit code");
    expect(section_(data, 2)["items"].size() == 2 && section_(data, 2)["items"][0]["last"] == "last line of its output", "the monitor and the wake-up");
    expect(section_(data, 3)["items"].size() == 1 && section_(data, 3)["items"][0]["time"] == "1m 05s", "its own job only");
    expect(cluster::background_badge(s, jobs, true) == "⧉ 2 agents (1 running) · $ 1 shell · ◷ 1 monitor (1 running) · ▤ 1 job (1 running)",
        "badge: " + cluster::background_badge(s, jobs, true));
    expect(cluster::background_badge(s, jobs, false) == "⧉1 ◷1 ▤1", "short badge: " + cluster::background_badge(s, jobs, false));
    const std::string page = text_(cluster::background_layout(data, {}, 100, 0));
    for (const char* shown: {"Agents", "work of a1", "Explore", "12k tok · 8 tools","→ Read", "✓ 1 done ▸", "Shells", "exit 1", "Monitors + wake-ups", "Heavy jobs", "make -j2"})
        expect(page.find(shown) != std::string::npos, std::string("page: ") + shown);
    expect(page.find("work of a2") == std::string::npos, "folded: not shown");
    expect(text_(cluster::background_layout(data, {"agents"}, 100, 0)).find("found the two places") != std::string::npos, "opened: its result");
}

static void order_(void)
{
    cluster::Snapshot s;
    s.spec.id = "s1";
    cluster::SubAgent child = task_("c", "running", 5'000);
    child.parent = "call-p";
    cluster::SubAgent bad = task_("bad", "failed", 40'000);
    bad.error = "the model refused";
    s.agents = {task_("p", "running", 60'000), child, task_("ask", "running", 90'000), bad};
    cluster::Permission permission;
    permission.requestId = "r1";
    permission.tool = "Bash";
    permission.description = "rm the build folder";
    permission.agent = "ask";
    s.permissions = {permission};
    const cluster::Json data = collect_(s);
    const cluster::Json items = section_(data, 0)["items"];
    expect(items.size() == 4, "4 agents listed");
    if (items.size() != 4) return;
    expect(items[0]["id"] == "bad" && items[1]["id"] == "ask", "failed and waiting first");
    expect(items[1]["word"] == "waiting for permission" && items[1]["reason"] == "Bash · rm the build folder", "what it asks");
    expect(items[2]["id"] == "p" && items[3]["id"] == "c" && items[3]["depth"] == 1, "a child under its parent");
    const cluster::VisionPage page = cluster::background_layout(data, {}, 80, 0);
    expect(page.cards.size() == 4 && page.cards[3].x == 3 && widest_(page) <= 80, "nested: set in");
    expect(text_(page).find("the model refused") != std::string::npos, "the reason of a failure");
}

static void sizes_(void)
{
    cluster::Snapshot s;
    s.spec.id = "s1";
    for (int i = 0; i < 30; ++i) {
        s.agents.push_back(task_("n" + std::to_string(i), "running", 100'000 - i * 1000));
        s.agents.back().description = "漢字のとても長い説明 " + std::to_string(i) + " and a tail long enough to be cut on any narrow screen";
        if (i % 3 != 0) s.agents.back().parent = "n" + std::to_string(i - 1);
    }
    const cluster::Json data = collect_(s);
    for (const int width: {24, 40, 80, 160}) {
        const cluster::VisionPage page = cluster::background_layout(data, {}, width, 0);
        expect(page.cards.size() == 30 && widest_(page) <= width, "30 agents at " + std::to_string(width) + " cells: " + std::to_string(widest_(page)));
    }
    cluster::BackgroundView view;
    view.setData(data);
    view.open();
    expect(drawn_(view, 80, 20).find("more") != std::string::npos, "a long list says what is below");
    const std::string first = view.chosen();
    expect(view.key(ftxui::Event::End) == cluster::BackgroundView::Result::Handled && view.chosen() != first, "End: the last");
    expect(drawn_(view, 80, 20).find("❯") != std::string::npos, "scrolled to the choice");
}

static void view_(void)
{
    const cluster::Snapshot s = mixed_();
    cluster::Schedule wake;
    wake.id = "w1";
    wake.session = "s1";
    wake.text = "look at the run again";
    wake.at = NOW / 1000 + 3600;
    const cluster::Json data = collect_(s, cluster::Json::object(), {wake});
    cluster::BackgroundView view;
    std::string opened, stopped, said;
    view.onOpen = [&opened](const cluster::Json& item) {opened = item.value("id", std::string());};
    view.onStop = [&stopped](const cluster::Json& item) {stopped = item.value("id", std::string());};
    view.onSay = [&said](const std::string& text) {said = text;};
    view.setData(data);
    view.open();
    std::string screen = drawn_(view, 100, 30);
    for (const char* shown: {"Background work of worker", "Agents", "Shells", "Monitors + wake-ups", "work of a1", "npm test", "s stop it", "Esc close"})
        expect(screen.find(shown) != std::string::npos, std::string("drawn: ") + shown);
    expect(view.chosen() == "a:a1", "the first row chosen");

    expect(view.key(ftxui::Event::Character("s")) == cluster::BackgroundView::Result::Handled && view.asking(), "s: asked");
    expect(drawn_(view, 100, 30).find("[y] stop") != std::string::npos, "the question drawn");
    expect(view.key(ftxui::Event::Escape) == cluster::BackgroundView::Result::Handled && !view.asking() && stopped.empty(), "Esc: not stopped");
    (void)view.key(ftxui::Event::Character("s"));
    (void)view.key(ftxui::Event::Character("y"));
    expect(stopped == "a1", "y: stopped");
    expect(view.key(ftxui::Event::Return) == cluster::BackgroundView::Result::Handled && opened == "a1", "Enter: its page");

    (void)view.key(ftxui::Event::ArrowDown);
    expect(view.chosen() == "f:agents", "down: the done line");
    (void)view.key(ftxui::Event::Return);
    expect(drawn_(view, 100, 30).find("work of a2") != std::string::npos, "Enter: the done ones shown");
    (void)view.key(ftxui::Event::ArrowDown);
    (void)view.key(ftxui::Event::ArrowDown);
    expect(view.chosen() == "a:sh", "then the shell: " + view.chosen());
    (void)view.key(ftxui::Event::Character("s"));
    expect(!view.asking() && !said.empty(), "an ended one: nothing to stop");

    (void)view.key(ftxui::Event::End);
    expect(view.chosen() == "s:w1", "End: the wake-up: " + view.chosen());
    (void)view.key(ftxui::Event::Return);
    screen = drawn_(view, 100, 30);
    expect(screen.find("look at the run again") != std::string::npos && screen.find("Esc back") != std::string::npos, "the wake-up: its page");
    expect(view.key(ftxui::Event::Escape) == cluster::BackgroundView::Result::Handled, "Esc: back to the list");
    expect(view.key(ftxui::Event::Escape) == cluster::BackgroundView::Result::Close, "Esc: closed");

    // a click on the chosen card opens it
    view.open();
    opened.clear();
    (void)drawn_(view, 100, 30);
    ftxui::Mouse click;
    click.button = ftxui::Mouse::Left;
    click.motion = ftxui::Mouse::Pressed;
    click.x = 6;
    click.y = 2;
    (void)view.mouse(click);
    expect(opened == "a1", "a click on the chosen card: " + opened);
    expect(drawn_(view, 40, 10).find("Background") != std::string::npos, "a small terminal");
}

int background_checks(void)
{
    kinds_();
    order_();
    sizes_();
    view_();
    return failed;
}
