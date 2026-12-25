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
##  The page of the background work placed in cells: a section per kind, an agent a card, the rest a line
\**************************************************************/

#include "cluster/ui/Background.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Field.hpp"
#include <algorithm>

//----------------------------------------------------------------//
/* DEFINE */

constexpr std::size_t INDENT = 3;       // cells per level of the tree of agents
constexpr std::size_t INDENT_MAX = 4;   // levels set in: deeper ones keep the last one

//----------------------------------------------------------------//
/* FUNCTION */

// the first line of an item: its mark, its word, its title, then its time at the right
_cold static cluster::VisionLine head_(const cluster::Json& item, const std::size_t width, const cluster::VisionLine& lead)
{
    const cluster::VisionTone tone = cluster::tone_of(item.value("tone", std::string()));
    cluster::VisionLine line = lead;
    line.push_back({item.value("mark", std::string()) + " " + item.value("word", std::string()) + "  ", tone, true});
    const std::string time = item.value("time", std::string());
    const std::string exit = item.value("exit", std::string());
    const std::string right = (exit.empty() ? std::string() : exit + (time.empty() ? "" : " · ")) + time;
    const std::size_t used = cluster::line_cells(line) + (right.empty() ? 0 : cluster::text_cells(right) + 2);
    line.push_back({cluster::cell_cut(cluster::one_line(item.value("title", std::string()), 300), width > used + 8 ? width - used : 8), cluster::VisionTone::Text, true});
    if (right.empty()) return cluster::line_fit(line, width, false);
    const std::size_t left = cluster::line_cells(line);
    if (left + 2 + cluster::text_cells(right) <= width) {
        line.push_back({std::string(width - left - cluster::text_cells(right), ' ')});
        line.push_back({right, exit.empty() || exit == "exit 0" ? cluster::VisionTone::Muted : cluster::VisionTone::Error});
    }
    return cluster::line_fit(line, width, false);
}

// an agent: what it is, what it does now or gave, why it failed
_cold static std::vector<cluster::VisionLine> agent_(const cluster::Json& item, const std::size_t width, const bool selected)
{
    const std::size_t inner = width - 2;
    std::vector<cluster::VisionLine> body = {head_(item, inner, {})};
    std::string meta = item.value("meta", std::string());
    const std::string stats = item.value("stats", std::string());
    if (!stats.empty()) meta += (meta.empty() ? "" : " · ") + stats;
    for (const std::string& line: cluster::line_wrap(meta, inner, 2))
        body.push_back({{line, cluster::VisionTone::Muted}});
    const std::string action = item.value("action", std::string());
    const std::string reason = item.value("reason", std::string());
    const std::string result = item.value("result", std::string());
    if (!reason.empty())
        for (const std::string& line: cluster::line_wrap(reason, inner, 3))
            body.push_back({{line, cluster::tone_of(item.value("tone", std::string()))}});
    else if (!action.empty()) body.push_back({{"→ ", cluster::VisionTone::Accent}, {cluster::cell_cut(action, inner - 2)}});
    for (const std::string& line: cluster::line_wrap(result, inner, 2))
        body.push_back({{line}});
    cluster::card_side(body, inner, selected ? cluster::VisionTone::Accent : cluster::tone_of(item.value("tone", std::string())), selected);
    return body;
}

// a shell, a monitor, a wake-up, a job: one line (its command dim, cut first), its last output under
_cold static std::vector<cluster::VisionLine> line_(const cluster::Json& item, const std::size_t width, const bool selected, const std::string& icon)
{
    const std::string kind = item.value("kind", std::string());
    cluster::VisionLine head = head_(item, width, {{selected ? "❯ " : "  ", cluster::VisionTone::Accent, true}, {kind == "wakeup" ? std::string() : icon + " ", cluster::VisionTone::Muted}}); // a wake-up: its mark says it
    std::vector<cluster::VisionLine> out = {head};
    const std::string meta = item.value("meta", std::string());
    const std::string command = item.value("command", std::string());
    const std::size_t room = width > 6 ? width - 6 : 1;
    cluster::VisionLine second = {{"      "}, {meta, cluster::VisionTone::Muted}};
    if (!command.empty() && kind != "wakeup") second.push_back({(meta.empty() ? "$ " : "  $ ") + cluster::one_line(command, 300), cluster::VisionTone::Muted});
    if (!meta.empty() || !command.empty()) out.push_back(cluster::line_fit(second, width, false));
    const std::string reason = item.value("reason", std::string());
    const std::string last = reason.empty() ? item.value("last", std::string()) : reason;
    if (!last.empty())
        out.push_back({{"      "}, {cluster::cell_cut(last, room), reason.empty() ? cluster::VisionTone::Text : cluster::tone_of(item.value("tone", std::string()))}});
    return out;
}

_cold static cluster::VisionLine title_(const cluster::Json& section, const std::size_t width)
{
    cluster::VisionLine line = {{section.value("icon", std::string()) + " " + section.value("title", std::string()), cluster::VisionTone::Accent, true}};
    for (const cluster::Json& said: cluster::json_field(section, "tally", cluster::Json::array()))
        line.push_back({"  " + said.value("text", std::string()), cluster::tone_of(said.value("tone", std::string()))});
    return cluster::line_fit(line, width, false);
}

_cold cluster::VisionPage cluster::background_layout(const cluster::Json& data, const std::vector<std::string>& open, const int width, const int selected)
{
    const std::size_t cells = static_cast<std::size_t>(std::max(24, width));
    cluster::VisionPage page;
    const cluster::Json sections = cluster::json_field(data, "sections", cluster::Json::array());
    const cluster::Json rows = cluster::background_rows(data, open);
    if (rows.empty()) {
        cluster::page_say(page, "nothing in the background: no agent, shell, monitor, wake-up or heavy job of this session", cells, cluster::VisionTone::Muted);
        return page;
    }
    std::string current;
    std::string icon;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const cluster::Json& row = rows[i];
        const std::string id = row.value("section", std::string());
        const bool on = static_cast<int>(i) == selected;
        if (id != current) {
            current = id;
            for (const cluster::Json& section: sections) {
                if (section.value("id", std::string()) != id) continue;
                if (!page.lines.empty()) page.lines.push_back({});
                page.lines.push_back(title_(section, cells));
                icon = section.value("icon", std::string());
            }
        }
        std::vector<cluster::VisionLine> drawn;
        std::size_t indent = 0;
        if (row.contains("fold")) {
            drawn = {{{on ? "❯ " : "  ", cluster::VisionTone::Accent, true}, {"✓ " + std::to_string(row.value("count", 0)) + " done " + (row.value("open", false) ? "▾" : "▸"),
                cluster::VisionTone::Muted, on}}};
        } else if (id == "agents") {
            indent = INDENT * std::min<std::size_t>(row.value("depth", 0U), INDENT_MAX);
            drawn = agent_(row, cells - indent, on);
            for (cluster::VisionLine& line: drawn)
                if (indent > 0) line.insert(line.begin(), {std::string(indent - INDENT, ' ') + (&line == &drawn.front() ? "└─ " : "   "), cluster::VisionTone::Muted});
        } else {
            drawn = line_(row, cells, on, icon);
        }
        page.cards.push_back({i, static_cast<int>(indent), static_cast<int>(page.lines.size()), static_cast<int>(cells - indent), static_cast<int>(drawn.size())});
        page.lines.insert(page.lines.end(), drawn.begin(), drawn.end());
    }
    return page;
}

_cold cluster::VisionPage cluster::background_details(const cluster::Json& item, const int width)
{
    const std::size_t cells = static_cast<std::size_t>(std::max(24, width));
    cluster::VisionPage page;
    page.lines.push_back(head_(item, cells, {}));
    const std::pair<const char*, const char*> fields[] = {{"meta", ""}, {"stats", ""}, {"command", "» "}, {"action", "→ "}, {"reason", "why "}, {"result", "⤷ "}, {"last", "last "}};
    for (const auto &[key, lead]: fields) {
        const std::string text = item.value(key, std::string());
        if (!text.empty()) cluster::page_say(page, text, cells, std::string(key) == "meta" ? cluster::VisionTone::Muted : cluster::VisionTone::Text, lead);
    }
    return page;
}
