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
##  @file Cells.cpp

File Description:
##  The lines of a page placed in cells: cut, wrapped, packed, framed
\**************************************************************/

#include "cluster/base/Tools.hpp"
#include "cluster/ui/Cells.hpp"
#include <ftxui/screen/string.hpp>
#include <algorithm>
#include <sstream>
#include <array>

//----------------------------------------------------------------//
/* DEFINE */

static constexpr std::array<const char*, 7> TONES = {"text", "muted", "accent", "ok", "warn", "error", "busy"}; // the order of cluster::VisionTone

//----------------------------------------------------------------//
/* FUNCTION */

_cold const char* cluster::tone_name(const cluster::VisionTone tone) // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    return TONES[static_cast<std::size_t>(tone)];
}

_cold cluster::VisionTone cluster::tone_of(const std::string& name)
{
    for (std::size_t i = 0; i < TONES.size(); ++i)
        if (name == TONES[i]) return static_cast<cluster::VisionTone>(i);
    return cluster::VisionTone::Text;
}

_cold std::size_t cluster::text_cells(const std::string& text) // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    return static_cast<std::size_t>(std::max(0, ftxui::string_width(text)));
}

_cold std::string cluster::repeated(const std::string& glyph, const std::size_t count)
{
    std::string out;
    for (std::size_t i = 0; i < count; ++i)
        out += glyph;
    return out;
}

_cold cluster::VisionMark cluster::vision_mark(const std::string& state)
{
    if (state == "waiting") return {"!", "waiting for you", cluster::VisionTone::Warn};
    if (state == "error") return {"x", "error", cluster::VisionTone::Error};
    if (state == "working") return {"●", "working", cluster::VisionTone::Ok};
    if (state == "background") return {"●", "background", cluster::VisionTone::Busy};
    if (state == "todo") return {"◐", "steps left", cluster::VisionTone::Accent};
    if (state == "done") return {"✓", "done", cluster::VisionTone::Ok};
    return {"○", "idle", cluster::VisionTone::Muted};
}

_cold std::size_t cluster::line_cells(const cluster::VisionLine& line)
{
    std::size_t out = 0;
    for (const cluster::VisionSpan& span: line)
        out += cluster::text_cells(span.text);
    return out;
}

_cold cluster::VisionLine cluster::line_fit(const cluster::VisionLine& line, const std::size_t width, const bool padded)
{
    cluster::VisionLine out;
    std::size_t used = 0;
    for (const cluster::VisionSpan& span: line) {
        const std::size_t cells = cluster::text_cells(span.text);
        if (used + cells <= width) {
            out.push_back(span);
            used += cells;
            continue;
        }
        if (used < width) {
            out.push_back({cluster::cell_cut(span.text, width - used), span.tone, span.bold});
            used += cluster::text_cells(out.back().text);
        }
        break;
    }
    if (padded && used < width) out.push_back({std::string(width - used, ' ')});
    return out;
}

_cold std::vector<std::string> cluster::line_wrap(const std::string& text, const std::size_t width, const std::size_t most)
{
    std::vector<std::string> lines;
    std::istringstream words(text);
    std::string line;
    std::string word;
    while (words >> word) {
        if (!line.empty() && cluster::text_cells(line) + 1 + cluster::text_cells(word) <= width) {
            line += " " + word;
            continue;
        }
        if (!line.empty()) lines.push_back(line);
        while (cluster::text_cells(word) > width) { // a word larger than a line: in pieces
            std::string piece;
            for (const std::string& glyph: ftxui::Utf8ToGlyphs(word)) {
                if (cluster::text_cells(piece + glyph) > width) break;
                piece += glyph;
            }
            if (piece.empty()) break;
            lines.push_back(piece);
            word.erase(0, piece.size());
        }
        line = word;
    }
    if (!line.empty()) lines.push_back(line);
    if (most > 0 && lines.size() > most) {
        const std::string last = lines[most - 1] + " " + lines[most];
        lines.resize(most);
        lines.back() = cluster::cell_cut(last, width);
    }
    return lines;
}

_cold std::string cluster::path_tail(const std::string& path, const std::size_t width)
{
    if (cluster::text_cells(path) <= width) return path;
    const std::vector<std::string> glyphs = ftxui::Utf8ToGlyphs(path);
    std::string out;
    for (auto it = glyphs.rbegin(); it != glyphs.rend() && cluster::text_cells(*it + out) + 1 <= width; ++it)
        out = *it + out;
    return "…" + out;
}

_cold std::vector<cluster::VisionLine> cluster::line_packed(const std::vector<cluster::VisionSpan>& items, const std::size_t width, const std::size_t most)
{
    std::vector<cluster::VisionLine> lines;
    std::size_t used = 0;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const std::size_t cells = cluster::text_cells(items[i].text);
        if (!lines.empty() && used + 3 + cells <= width) {
            lines.back().push_back({" · ", cluster::VisionTone::Muted});
            lines.back().push_back(items[i]);
            used += 3 + cells;
            continue;
        }
        if (most > 0 && lines.size() == most) {
            lines.back().push_back({" +" + std::to_string(items.size() - i) + " more", cluster::VisionTone::Muted});
            break;
        }
        lines.push_back({items[i]});
        used = cells;
    }
    return lines;
}

_cold cluster::VisionLine cluster::line_bar(const long done, const long total, const std::size_t cells)
{
    const std::size_t full = total > 0 ? static_cast<std::size_t>(std::clamp(done, 0L, total)) * cells / static_cast<std::size_t>(total) : 0;
    return {{cluster::repeated("█", full), done >= total ? cluster::VisionTone::Ok : cluster::VisionTone::Accent}, {cluster::repeated("░", cells - full), cluster::VisionTone::Muted}};
}

_cold void cluster::page_say(cluster::VisionPage& page, const std::string& text, const std::size_t width, const cluster::VisionTone tone, const std::string& lead,
    const std::size_t most)
{
    const std::size_t set = cluster::text_cells(lead);
    const std::vector<std::string> lines = cluster::line_wrap(text, width > set + 8 ? width - set : 8, most);
    for (std::size_t i = 0; i < lines.size(); ++i)
        page.lines.push_back({{i == 0 ? lead : std::string(set, ' '), tone}, {lines[i], tone}});
}

_cold void cluster::card_side(std::vector<cluster::VisionLine>& body, const std::size_t inner, const cluster::VisionTone tone, const bool selected)
{
    for (std::size_t i = 0; i < body.size(); ++i) {
        const std::string side = selected ? i == 0 ? "┏❯" : "┃ " : i == 0 ? "┌ " : "│ ";
        body[i] = cluster::line_fit(body[i], inner, true);
        body[i].insert(body[i].begin(), {side, tone, selected});
    }
}

_cold void cluster::cells_follow(const std::vector<cluster::VisionCard>& cards, const std::size_t chosen, const int body, int& scroll)
{
    for (const cluster::VisionCard& card: cards) {
        if (card.index != chosen) continue;
        if (card.y < scroll) scroll = card.index == 0 ? 0 : std::max(0, card.y - 1);
        if (card.y + card.height > scroll + body) scroll = std::min(card.y, card.y + card.height - body);
    }
}

_cold const cluster::VisionCard* cluster::cells_at(const std::vector<cluster::VisionCard>& cards, const int x, const int y)
{
    for (const cluster::VisionCard& card: cards)
        if (x >= card.x && x < card.x + card.width && y >= card.y && y < card.y + card.height) return &card;
    return nullptr;
}
