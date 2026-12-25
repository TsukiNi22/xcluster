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
##  @file Layout.cpp

File Description:
##  The page of the vision view, placed in cells with no interface: the counts, the groups, the cards, the details and the time axis
\**************************************************************/

#include "cluster/base/Tools.hpp"
#include "cluster/base/Field.hpp"
#include "cluster/ui/Vision.hpp"
#include <ftxui/screen/string.hpp>
#include <functional>
#include <algorithm>
#include <sstream>
#include <utility>

//----------------------------------------------------------------//
/* DEFINE */

constexpr std::size_t VISION_GAP = 2;        // cells between two columns of cards

//----------------------------------------------------------------//
/* FUNCTION */

_cold static std::string said_(const cluster::Json& project)
{
    const std::string gist = project.value("gist", std::string());
    return gist.empty() ? project.value("summary", std::string()) : gist;
}

// the first line of a project: its state, its name, the word of the state, its progress at the right when it fits (else under)
_cold static std::vector<cluster::VisionLine> head_(const cluster::Json& p, const std::size_t width)
{
    const cluster::VisionMark m = cluster::vision_mark(p.value("state", std::string()));
    const long done = p.value("done", 0L);
    const long total = p.value("total", 0L);
    const std::size_t word = cluster::text_cells(m.word) + 2;
    const std::size_t room = width > word + 10 ? width - word - 2 : 8;
    std::vector<cluster::VisionLine> out = {{{std::string(m.mark) + " ", m.tone, true}, {cluster::cell_cut(p.value("name", std::string()), room), cluster::VisionTone::Text, true},
        {std::string("  ") + m.word, m.tone}}};
    if (total <= 0) return out;
    const std::string count = " " + std::to_string(done) + "/" + std::to_string(total) + " " + std::to_string(p.value("percent", 0)) + "%";
    const std::size_t cells = width >= 60 ? 16 : width >= 40 ? 10 : 6;
    cluster::VisionLine progress = cluster::line_bar(done, total, cells);
    progress.push_back({count, cluster::VisionTone::Text});
    const std::size_t right = cells + cluster::text_cells(count);
    const std::size_t left = cluster::line_cells(out.front());
    if (left + 2 + right <= width) {
        out.front().push_back({std::string(width - left - right, ' ')});
        out.front().insert(out.front().end(), progress.begin(), progress.end());
    } else {
        out.push_back(progress);
    }
    return out;
}

_cold static std::vector<cluster::VisionLine> card_(const cluster::Json& p, const std::size_t width, const bool selected)
{
    const std::size_t inner = width - 2;
    std::vector<cluster::VisionLine> body = head_(p, inner);
    const std::string request = p.value("request", std::string());
    if (!request.empty()) {
        const std::vector<std::string> asked = cluster::line_wrap("? " + request, inner, 2);
        for (const std::string& line: asked)
            body.push_back({{line, cluster::VisionTone::Warn}});
    }
    const std::string current = p.value("current", std::string());
    const std::string next = p.value("next", std::string());
    if (!current.empty()) body.push_back({{"now  ", cluster::VisionTone::Accent}, {cluster::cell_cut(current, inner - 5)}});
    if (!next.empty()) body.push_back({{"next ", cluster::VisionTone::Muted}, {cluster::cell_cut(next, inner - 5), cluster::VisionTone::Muted}});
    for (const std::string& line: cluster::line_wrap(said_(p), inner, 2))
        body.push_back({{line}});
    if (p.value("gist_pending", false) && p.value("gist", std::string()).empty()) body.push_back({{"(summary coming…)", cluster::VisionTone::Muted}});
    std::vector<cluster::VisionSpan> sessions;
    for (const cluster::Json& s: cluster::json_field(p, "sessions", cluster::Json::array())) {
        const cluster::VisionMark m = cluster::vision_mark(s.value("state", std::string()));
        const std::size_t word = cluster::text_cells(m.word) + 3;
        sessions.push_back({std::string(m.mark) + " " + cluster::cell_cut(s.value("name", std::string()), inner > word + 4 ? inner - word : 4) + " " + m.word, m.tone});
    }
    const std::vector<cluster::VisionLine> packed = cluster::line_packed(sessions, inner, 3);
    body.insert(body.end(), packed.begin(), packed.end());
    body.push_back({{cluster::path_tail(p.value("path", std::string()), inner), cluster::VisionTone::Muted}});

    cluster::card_side(body, inner, selected ? cluster::VisionTone::Accent : cluster::vision_mark(p.value("state", std::string())).tone, selected);
    return body;
}

// an idle or done project on one line
_cold static cluster::VisionLine compact_(const cluster::Json& p, const std::size_t width, const bool selected)
{
    const cluster::VisionMark m = cluster::vision_mark(p.value("state", std::string()));
    const long total = p.value("total", 0L);
    cluster::VisionLine line = {{selected ? "❯ " : "  ", cluster::VisionTone::Accent, true}, {std::string(m.mark) + " ", m.tone, true},
        {cluster::cell_cut(p.value("name", std::string()), 24), cluster::VisionTone::Text, true}, {std::string("  ") + m.word, m.tone}};
    if (total > 0) line.push_back({"  " + std::to_string(p.value("done", 0L)) + "/" + std::to_string(total), cluster::VisionTone::Text});
    std::string names;
    for (const cluster::Json& s: cluster::json_field(p, "sessions", cluster::Json::array()))
        names += (names.empty() ? "" : ", ") + s.value("name", std::string());
    line.push_back({"  " + cluster::cell_cut(names, 32), cluster::VisionTone::Muted});
    const std::string path = p.value("path", std::string());
    const std::size_t used = cluster::line_cells(line);
    const bool coming = p.value("gist_pending", false) && p.value("gist", std::string()).empty();
    const std::string said = coming ? cluster::trim("(summary coming…) " + said_(p)) : said_(p);
    const std::size_t room = width > used + 2 ? width - used - 2 : 0;
    const std::size_t taken = !said.empty() && room > 8 ? std::min(cluster::text_cells(said), room) + 2 : 0;
    if (taken > 0) line.push_back({"  " + cluster::cell_cut(said, room)});
    if (width > used + taken + 12) line.push_back({"  " + cluster::path_tail(path, width - used - taken - 2), cluster::VisionTone::Muted});
    return cluster::line_fit(line, width, false);
}

_cold static void grid_(cluster::VisionPage& page, const cluster::Json& projects, const std::vector<std::size_t>& group, const std::size_t width, const int selected)
{
    // rows of 1 to 3 cards, a row with fewer of them sharing the whole width: nothing cut while room is free
    const std::size_t columns = width >= 150 ? 3 : width >= 96 ? 2 : 1;
    for (std::size_t first = 0; first < group.size(); first += columns) {
        const std::size_t count = std::min(columns, group.size() - first);
        const std::size_t each = (width - VISION_GAP * (count - 1)) / count;
        std::vector<std::vector<cluster::VisionLine>> cards;
        std::size_t height = 0;
        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t index = group[first + i];
            cards.push_back(card_(projects[index], each, static_cast<int>(index) == selected));
            height = std::max(height, cards.back().size());
            page.cards.push_back({index, static_cast<int>(i * (each + VISION_GAP)), static_cast<int>(page.lines.size()), static_cast<int>(each),
                static_cast<int>(cards.back().size())});
        }
        for (std::size_t y = 0; y < height; ++y) {
            cluster::VisionLine row;
            for (std::size_t i = 0; i < count; ++i) {
                if (i > 0) row.push_back({std::string(VISION_GAP, ' ')});
                if (y < cards[i].size()) row.insert(row.end(), cards[i][y].begin(), cards[i][y].end());
                else row.push_back({std::string(each, ' ')});
            }
            page.lines.push_back(row);
        }
        page.lines.push_back({});
    }
}

_cold static void counts_(cluster::VisionPage& page, const cluster::Json& data, const std::size_t width)
{
    const cluster::Json counts = cluster::json_field(data, "counts", cluster::Json::object());
    const std::size_t projects = cluster::json_field(data, "projects", cluster::Json::array()).size();
    const long sessions = counts.value("sessions", 0L);
    std::vector<cluster::VisionSpan> items = {{std::to_string(projects) + (projects == 1 ? " project" : " projects") + " · " + std::to_string(sessions)
        + (sessions == 1 ? " session" : " sessions"), cluster::VisionTone::Text, true}};
    for (const char* state: {"working", "waiting", "error", "idle", "done"}) {
        const long count = counts.value(state, 0L);
        const cluster::VisionMark m = cluster::vision_mark(state);
        if (count > 0) items.push_back({std::string(m.mark) + " " + std::to_string(count) + " " + m.word, m.tone});
    }
    const std::vector<cluster::VisionLine> packed = cluster::line_packed(items, width, 0);
    page.lines.insert(page.lines.end(), packed.begin(), packed.end());
    const long done = counts.value("stepsDone", 0L);
    const long total = counts.value("stepsTotal", 0L);
    if (total > 0) {
        cluster::VisionLine line = {{"overall ", cluster::VisionTone::Muted}};
        const cluster::VisionLine bar = cluster::line_bar(done, total, std::clamp<std::size_t>(width / 3, 10, 40));
        line.insert(line.end(), bar.begin(), bar.end());
        line.push_back({" " + std::to_string(done) + "/" + std::to_string(total) + " steps " + std::to_string(done * 100 / total) + "%"});
        page.lines.push_back(cluster::line_fit(line, width, false));
    }
    page.lines.push_back({});
}

_cold cluster::VisionPage cluster::vision_layout(const cluster::Json& data, const int width, const int selected)
{
    const std::size_t wide = static_cast<std::size_t>(std::max(width, 24));
    const cluster::Json projects = cluster::json_field(data, "projects", cluster::Json::array());
    cluster::VisionPage page;
    if (projects.empty()) {
        cluster::page_say(page, "No project yet: the sessions you start appear here, one card per project.", wide, cluster::VisionTone::Muted);
        return page;
    }
    counts_(page, data, wide);
    for (const cluster::VisionGroup& group: cluster::VISION_GROUPS) {
        const std::string id = group.id;
        std::vector<std::size_t> members;
        for (std::size_t i = 0; i < projects.size(); ++i)
            if (projects[i].value("group", std::string()) == id) members.push_back(i);
        if (members.empty()) continue;
        const cluster::VisionMark m = cluster::vision_mark(group.state);
        const std::string head = std::string(m.mark) + " " + group.title + " (" + std::to_string(members.size()) + ") ";
        page.lines.push_back({{head, m.tone, true}, {cluster::repeated("─", wide > cluster::text_cells(head) ? wide - cluster::text_cells(head) : 0), cluster::VisionTone::Muted}});
        if (id != "idle" && id != "done") {
            grid_(page, projects, members, wide, selected);
            continue;
        }
        for (const std::size_t index: members) {
            page.cards.push_back({index, 0, static_cast<int>(page.lines.size()), static_cast<int>(wide), 1});
            page.lines.push_back(compact_(projects[index], wide, static_cast<int>(index) == selected));
        }
        page.lines.push_back({});
    }
    while (!page.lines.empty() && page.lines.back().empty())
        page.lines.pop_back();
    return page;
}

_cold cluster::VisionPage cluster::vision_details(const cluster::Json& data, const std::size_t project, const int width, const int selected)
{
    const std::size_t wide = static_cast<std::size_t>(std::max(width, 24));
    const cluster::Json projects = cluster::json_field(data, "projects", cluster::Json::array());
    cluster::VisionPage page;
    if (project >= projects.size()) return page;
    const cluster::Json& p = projects[project];
    const cluster::Json sessions = cluster::json_field(p, "sessions", cluster::Json::array());
    const cluster::Json steps = cluster::json_field(p, "steps", cluster::Json::array());
    const cluster::Json files = cluster::json_field(p, "files", cluster::Json::array());
    const std::function<void(const std::string&)> title = [&page](const std::string& text) {
        page.lines.push_back({});
        page.lines.push_back({{text, cluster::VisionTone::Accent, true}});
    };
    page.lines = head_(p, wide);
    page.lines.push_back({{cluster::path_tail(p.value("path", std::string()), wide), cluster::VisionTone::Muted}});
    cluster::page_say(page, p.value("request", std::string()), wide, cluster::VisionTone::Warn, "? ");

    if (!steps.empty()) title("Steps (" + std::to_string(p.value("done", 0L)) + " of " + std::to_string(p.value("total", 0L)) + " done)");
    for (const cluster::Json& step: steps) {
        const std::string status = step.value("status", std::string());
        const std::string session = sessions.size() > 1 ? "  (" + step.value("session", std::string()) + ")" : std::string();
        cluster::page_say(page, step.value("text", std::string()) + session, wide, status == "completed" ? cluster::VisionTone::Ok : status == "in_progress"
            ? cluster::VisionTone::Text : cluster::VisionTone::Muted, status == "completed" ? " ✓ " : status == "in_progress" ? " ▶ " : " ○ ");
    }

    const std::string gist = p.value("gist", std::string());
    const bool told = !gist.empty() || std::any_of(sessions.begin(), sessions.end(), [](const cluster::Json& s) {return !s.value("summary", std::string()).empty();});
    if (told) title("Summary");
    cluster::page_say(page, gist, wide, cluster::VisionTone::Text);
    for (const cluster::Json& s: sessions) {
        const std::string said = s.value("summary", std::string());
        if (!said.empty()) cluster::page_say(page, s.value("name", std::string()) + ": " + said, wide, cluster::VisionTone::Text, "· ");
    }

    title("Sessions");
    for (std::size_t i = 0; i < sessions.size(); ++i) {
        const cluster::VisionMark m = cluster::vision_mark(sessions[i].value("state", std::string()));
        const bool here = static_cast<int>(i) == selected;
        page.cards.push_back({i, 0, static_cast<int>(page.lines.size()), static_cast<int>(wide), 1});
        page.lines.push_back(cluster::line_fit({{here ? "❯ " : "  ", cluster::VisionTone::Accent, true}, {std::string(m.mark) + " ", m.tone, true},
            {sessions[i].value("name", std::string()), cluster::VisionTone::Text, here}, {std::string("  ") + m.word, m.tone}}, wide, false));
    }

    if (!files.empty()) title("Files changed (the last " + std::to_string(files.size()) + ")");
    for (const cluster::Json& file: files)
        page.lines.push_back({{" " + cluster::path_tail(cluster::short_path(file.get<std::string>()), wide - 1), cluster::VisionTone::Muted}});
    return page;
}

_cold cluster::VisionPage cluster::vision_timeline(const cluster::Json& data, const int width)
{
    const cluster::Json projects = cluster::json_field(data, "projects", cluster::Json::array());
    const std::int64_t now = data.value("now", cluster::now());
    const std::int64_t from = std::min(data.value("from", now), now - 3600);
    const int name = 14;
    const int axis = std::max(20, width - name - 12);
    const int future = axis / 6;             // the right part: what is still to come
    const int past = axis - future;
    cluster::VisionPage page;
    page.lines.push_back({{"Timeline  ✓ done  ─ worked  ▶ running  ○ to come", cluster::VisionTone::Muted}});
    for (const cluster::Json& p: projects) {
        const std::int64_t first = p.value("first", std::int64_t{0}) > 0 ? p.value("first", std::int64_t{0}) : from;
        const std::int64_t last = std::max(p.value("last", std::int64_t{0}), first);
        const int start = static_cast<int>((first - from) * (past - 1) / std::max<std::int64_t>(1, now - from));
        const int end = std::max(start, static_cast<int>((last - from) * (past - 1) / std::max<std::int64_t>(1, now - from)));
        const long done = p.value("done", 0L);
        const long total = p.value("total", 0L);
        const bool working = p.value("working", false);
        std::string row;
        for (int x = 0; x < past; ++x)
            row += x < start ? " " : x < end ? "─" : x == end ? (working ? "▶" : total > 0 && done >= total ? "✓" : "●") : " ";
        if (total > done) row += " ···○" + std::string(std::max(0, future - 5), ' ');
        else row += std::string(static_cast<std::size_t>(future), ' ');
        const std::string kept = cluster::cell_cut(p.value("name", std::string()), name);
        page.lines.push_back({{kept + std::string(name > cluster::text_cells(kept) ? name - cluster::text_cells(kept) : 0, ' ') + " "}, {row, cluster::vision_mark(p.value("state", std::string())).tone}});
    }
    return page;
}

_cold std::string cluster::vision_text(const cluster::Json& data, const int width)
{
    cluster::VisionPage page = cluster::vision_layout(data, width, -1);
    if (!cluster::json_field(data, "projects", cluster::Json::array()).empty()) {
        const cluster::VisionPage timeline = cluster::vision_timeline(data, width);
        page.lines.push_back({});
        page.lines.insert(page.lines.end(), timeline.lines.begin(), timeline.lines.end());
    }
    std::string out;
    for (const cluster::VisionLine& line: page.lines) {
        std::string text;
        for (const cluster::VisionSpan& span: line)
            text += span.text;
        text.erase(text.find_last_not_of(' ') + 1);
        out += text + "\n";
    }
    return out;
}
