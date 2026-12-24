/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Markdown.cpp

File Description:
##  Terminal front-end: markdown, tables, texts and pictures opened
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"

void cluster::tty_ui::TtyUi::openRef_(const std::string& id, const bool closed, const std::string& name)
{
    // a ::name clicked: its session shown; a closed one: a second click within 5 s restores it, then shows it
    if (!closed) {
        this->_active = id;
        this->status_("::" + name + " shown");
        return;
    }
    const std::int64_t now = now_ms_();
    if (this->_refRestore.first != id || now - this->_refRestore.second > 5000) {
        this->_refRestore = {id, now};
        this->status_("::" + name + " is closed (" + id + "): click it again to restore it");
        return;
    }
    this->_refRestore = {};
    try {
        this->_active = this->_manager.restore(id);
        this->_refCards.clear();
        this->status_("::" + name + " restored");
    } catch (const std::exception& e) {
        this->status_(e.what(), true);
    }
}

void cluster::tty_ui::TtyUi::openPicture_(const std::string& path)
{
    // the viewer of the desktop (ui.image_viewer, else xdg-open)
    if (const std::string why = this->programRefused_(); !why.empty()) {
        this->status_(why, true);
        return;
    }
    const std::string viewer = cluster::trim(this->_manager.config().imageViewer);
    std::vector<std::string> command = viewer.empty() ? std::vector<std::string>{"xdg-open"} : cluster::split(viewer, ' ');
    command.push_back(path);
    cluster::detach(command);
    this->status_("opened " + std::filesystem::path(path).filename().string());
}

void cluster::tty_ui::TtyUi::messageOpen_(const std::string& text, const bool error)
{
    // a popup of text: over the settings when they are open (its Esc back to their page and their line), else over the sessions
    if (this->_mode != Mode::Message) this->_messageReturn = this->_mode == Mode::Settings ? Mode::Settings : Mode::Normal;
    this->_message = text;
    this->_messageError = error;
    this->_messageTitle.clear();
    this->_mode = Mode::Message;
}

void cluster::tty_ui::TtyUi::textOpen_(const std::string& title, const std::string& text)
{
    // a text in a popup as it is (what was pasted in a prompt sent), wrapped, never read as markdown
    this->_messageScroll = 0;
    this->messageOpen_(text, false);
    this->_messageTitle = title;
}

ftxui::Elements cluster::tty_ui::TtyUi::tableRows_(const std::vector<std::vector<std::string>>& grid, const bool header, const int width, const bool keys,
    const std::size_t foot, const std::size_t first, const std::size_t shown, const std::vector<char>& align) const
{
    // a table fitted to the width in a frame with round corners: its columns padded to their widest cell (a column of numbers to the
    // right), the widest ones narrowed (their cells wrapped on several lines) when the whole is too wide, │ between the columns, a
    // rule under the header; an empty cell kept as one; keys: its first column coloured (a table of "name | value"); foot: its rows
    // from there (a total) under a rule, in bold; shown (> 0): only that many rows of the body from first, the ones hidden told in the
    // rules around them (▲ n, ▼ n), the header and the foot always there
    const Theme& t = this->_theme;
    std::size_t columns = 0;
    for (const std::vector<std::string>& r: grid)
        columns = std::max(columns, r.size());
    if (columns == 0) return {};
    std::vector<std::size_t> widths(columns, 1);
    for (const std::vector<std::string>& r: grid)
        for (std::size_t c = 0; c < r.size(); ++c)
            for (std::size_t from = 0, to = 0; from <= r[c].size(); from = to + 1) { // each line of a cell (<br>)
                to = std::min(r[c].find('\n', from), r[c].size());
                widths[c] = std::max(widths[c], width_(r[c].substr(from, to - from)));
            }
    const std::vector<bool> numeric = cluster::numeric_columns(grid, header);
    std::size_t hidden = 0; // the columns that do not fit, even at 4 cells each: left out, and told
    for (; columns > 1 && columns * 4 + 3 * (columns - 1) + 4 > static_cast<std::size_t>(std::max(10, width)); --columns)
        ++hidden;
    widths.resize(columns);
    const std::size_t gaps = 3 * (columns - 1) + 4; // "│ " ... " │ " ... " │"
    const std::size_t room = static_cast<std::size_t>(std::max(columns * 4 + gaps, static_cast<std::size_t>(std::max(10, width))));
    for (std::size_t total = std::accumulate(widths.begin(), widths.end(), std::size_t{0}) + gaps; total > room;) {
        const auto widest = std::max_element(widths.begin(), widths.end());
        if (*widest <= 4) break;
        --*widest;
        --total;
    }
    const std::function<ftxui::Element(const char*, const char*, const char*, const std::string&)> rule = [&](const char* left, const char* middle, const char* right,
        const std::string& label) {
        std::string line = left;
        for (std::size_t c = 0; c < columns; ++c) {
            std::size_t k = 0;
            if (c == 0 && !label.empty() && width_(label) + 3 <= widths[c] + 2) { // ▲ n / ▼ n: rows of the body out of sight
                line += "─ " + label + " ";
                k = width_(label) + 3;
            }
            for (; k < widths[c] + 2; ++k)
                line += "─";
            line += c + 1 < columns ? middle : right;
        }
        return ftxui::text(line) | ftxui::color(t.border);
    };
    const std::size_t bodyStart = header ? 1 : 0;
    const std::size_t bodyEnd = std::min(foot, grid.size());
    const std::size_t body = bodyEnd > bodyStart ? bodyEnd - bodyStart : 0;
    const std::size_t from = shown > 0 && shown < body ? std::min(first, body - shown) : 0;
    const std::size_t count = shown > 0 && shown < body ? shown : body;
    const std::size_t above = from;
    const std::size_t below = body - from - count;
    ftxui::Elements rows = {rule("╭", "┬", "╮", "")};
    for (std::size_t r = 0; r < grid.size(); ++r) {
        if (r >= bodyStart && r < bodyEnd && (r - bodyStart < from || r - bodyStart >= from + count)) continue; // out of the window of the body
        if (r == foot && r > 0) rows.push_back(rule("├", "┼", "┤", below > 0 ? "▼ " + std::to_string(below) : ""));
        std::vector<std::vector<std::string>> cells(columns);
        std::size_t height = 1;
        for (std::size_t c = 0; c < columns; ++c) {
            const std::string cell = c < grid[r].size() ? grid[r][c] : std::string();
            cells[c] = width_(cell) <= widths[c] && cell.find('\n') == std::string::npos ? std::vector<std::string>{cell} : wrap_(cell, widths[c]);
            for (std::string& piece: cells[c]) // wrap_ never goes under 10 cells: a narrower column cut again
                while (width_(piece) > widths[c] && !piece.empty()) piece.erase(cluster::cell_prev(piece, piece.size()));
            height = std::max(height, cells[c].size());
        }
        const bool head = header && r == 0;
        for (std::size_t line = 0; line < height; ++line) {
            ftxui::Elements parts = {ftxui::text("│ ") | ftxui::color(t.border)};
            for (std::size_t c = 0; c < columns; ++c) {
                const std::string piece = line < cells[c].size() ? cells[c][line] : std::string();
                const std::string space(widths[c] - std::min(widths[c], width_(piece)), ' ');
                if (c > 0) parts.push_back(ftxui::text(" │ ") | ftxui::color(t.border));
                const char side = c < align.size() && align[c] != 0 ? align[c] : numeric[c] ? 'r' : 'l';
                const std::string padded = side == 'r' ? space + piece : side == 'c' ? space.substr(0, space.size() / 2) + piece + space.substr(space.size() / 2)
                    : piece + space;
                if (!head && this->barIn_(padded)) { // a gauge, a share: coloured
                    parts.push_back(this->barText_(padded, t.text));
                    continue;
                }
                ftxui::Element cell = ftxui::text(padded);
                parts.push_back(head ? cell | ftxui::bold | ftxui::color(t.accent) : keys && c == 0 ? cell | ftxui::color(t.muted) | ftxui::bold
                    : r >= foot || (c == 0 && header) ? cell | ftxui::bold | ftxui::color(t.text) : cell | ftxui::color(t.text));
            }
            parts.push_back(ftxui::text(" │") | ftxui::color(t.border));
            rows.push_back(ftxui::hbox(std::move(parts)));
        }
        if (head) rows.push_back(rule("├", "┼", "┤", above > 0 ? "▲ " + std::to_string(above) : ""));
    }
    rows.push_back(rule("╰", "┴", "╯", foot >= grid.size() && below > 0 ? "▼ " + std::to_string(below) : ""));
    if (hidden > 0) rows.push_back(ftxui::text("… " + std::to_string(hidden) + " more columns (widen the window)") | ftxui::color(t.muted));
    return rows;
}

ftxui::Element cluster::tty_ui::TtyUi::mdPiece_(const std::string& text, const cluster::MdSpan* span, const ftxui::Decorator& base, const int layer)
{
    // a piece of a line of Markdown with its look; a link or a ::name of a session: clicked, opened (never the row under it)
    const Theme& t = this->_theme;
    ftxui::Element piece = ftxui::text(text) | base;
    if (span == nullptr) return piece;
    switch (span->kind) {
        case cluster::MdSpanKind::Bold: return piece | ftxui::bold;
        case cluster::MdSpanKind::Italic: return piece | ftxui::italic;
        case cluster::MdSpanKind::Code: return ftxui::text(text) | ftxui::color(t.accent);
        case cluster::MdSpanKind::Link: {
            ftxui::Element link = this->tap_(ftxui::text(text) | ftxui::color(t.accent) | ftxui::underlined, layer, [this, url = span->target]() {this->openUrl_(url);});
            this->_clicks.back().link = true;
            this->_clicks.back().label = span->target;
            return link;
        }
        case cluster::MdSpanKind::Path: {
            const std::size_t colon = span->target.find(':');
            cluster::PathLink to;
            to.line = std::atoi(span->target.c_str());
            to.path = span->target.substr(colon + 1);
            ftxui::Element link = this->tap_(ftxui::text(text) | ftxui::color(t.accent) | ftxui::underlined | ftxui::hyperlink(cluster::path_url(to.path)), layer,
                [this, to]() {this->openPath_(to);});
            this->_clicks.back().link = true;
            this->_clicks.back().label = cluster::short_path(to.path);
            return link;
        }
        case cluster::MdSpanKind::Session: {
            const std::optional<cluster::SessionCard> card = this->sessionCard_(span->target);
            if (!card) return piece;
            ftxui::Element link = this->tap_(ftxui::text(text) | ftxui::color(t.accent) | ftxui::underlined, layer,
                [this, id = card->id, closed = card->closed, name = span->target]() {this->openRef_(id, closed, name);});
            this->_clicks.back().link = true;
            this->_clicks.back().label = "::" + span->target;
            return link;
        }
        default: return piece;
    }
}

ftxui::Elements cluster::tty_ui::TtyUi::mdRows_(const std::string& source, const int width, const ftxui::Decorator& base, const std::string& lead, const std::string& indent,
    const int layer)
{
    // the Markdown of a question, an option, a reply in the popup (cluster::md_blocks: the parser of the window and the page): bold, italic,
    // code, links and ::names (clicked: opened), bullets, headings, short tables, fenced code; wrapped on width like the transcript (lead:
    // before its first row, indent: before the others)
    const Theme& t = this->_theme;
    ftxui::Elements rows;
    bool first = true;
    const std::function<std::string(void)> head = [&first, &lead, &indent]() {
        const std::string out = first ? lead : indent;
        first = false;
        return out;
    };
    const std::function<void(const std::vector<cluster::MdSpan>&, const std::string&, const std::string&, const ftxui::Decorator&)> spansRows =
        [&](const std::vector<cluster::MdSpan>& spans, const std::string& firstLead, const std::string& nextLead, const ftxui::Decorator& look) {
            std::string text;
            std::vector<std::uint8_t> marks;
            for (std::size_t k = 0; k < spans.size(); ++k) {
                text += spans[k].text;
                marks.insert(marks.end(), spans[k].text.size(), static_cast<std::uint8_t>(k < 250 ? k + 1 : 0));
            }
            std::vector<std::vector<std::uint8_t>> lineMarks;
            const std::size_t room = static_cast<std::size_t>(std::max(10, width - static_cast<int>(width_(firstLead))));
            std::vector<std::string> lines = wrap_(text, room, nullptr, &marks, &lineMarks);
            if (lines.empty()) lines.emplace_back();
            for (std::size_t l = 0; l < lines.size(); ++l) {
                ftxui::Elements parts = {ftxui::text(l == 0 ? firstLead : nextLead) | look};
                const std::string& line = lines[l];
                const std::vector<std::uint8_t> none;
                const std::vector<std::uint8_t>& m = l < lineMarks.size() ? lineMarks[l] : none;
                for (std::size_t from = 0; from < line.size();) {
                    const std::uint8_t mark = from < m.size() ? m[from] : 0;
                    std::size_t to = from + 1;
                    while (to < line.size() && (to < m.size() ? m[to] : 0) == mark)
                        ++to;
                    parts.push_back(this->mdPiece_(line.substr(from, to - from), mark == 0 ? nullptr : &spans[mark - 1], look, layer));
                    from = to;
                }
                rows.push_back(ftxui::hbox(std::move(parts)));
            }
        };
    for (const cluster::MdBlock& block: cluster::md_blocks(source, 8, this->_linkCwd)) {
        switch (block.kind) {
            case cluster::MdBlockKind::Heading: {
                const std::string at = head();
                spansRows(block.spans, at, indent, base | ftxui::bold | ftxui::color(t.accent));
                break;
            }
            case cluster::MdBlockKind::Bullet: {
                const std::string at = head();
                const std::string pad = (at == lead ? at : indent) + std::string(static_cast<std::size_t>(block.depth) * 2, ' ');
                spansRows(block.spans, pad + block.marker + " ", pad + std::string(width_(block.marker) + 1, ' '), base);
                break;
            }
            case cluster::MdBlockKind::Rule:
                rows.push_back(ftxui::text(head() + std::string(static_cast<std::size_t>(std::clamp(width - static_cast<int>(width_(indent)), 4, 40)), '-'))
                    | ftxui::color(t.border));
                break;
            case cluster::MdBlockKind::Code: {
                const std::string at = head();
                const std::size_t room = static_cast<std::size_t>(std::max(8, width - static_cast<int>(width_(at)) - 2));
                rows.push_back(ftxui::text(at + "╭ " + (block.language.empty() ? std::string("code") : block.language)) | ftxui::color(t.border));
                for (std::size_t l = 0; l < block.lines.size() && l < 16; ++l)
                    for (const std::string& part: wrap_(block.lines[l], room))
                        rows.push_back(ftxui::hbox({ftxui::text(indent + "│ ") | ftxui::color(t.border), ftxui::text(part) | ftxui::color(t.accent)}));
                if (block.lines.size() > 16) rows.push_back(ftxui::text(indent + "│ … " + std::to_string(block.lines.size() - 16) + " more lines") | ftxui::color(t.muted));
                rows.push_back(ftxui::text(indent + "╰") | ftxui::color(t.border));
                break;
            }
            case cluster::MdBlockKind::Table: {
                // its cells as text, the columns as wide as their widest cell (shared out when the table is wider than the room)
                const std::string at = head();
                std::vector<std::size_t> widths;
                for (const std::vector<std::vector<cluster::MdSpan>>& row: block.rows)
                    for (std::size_t c = 0; c < row.size(); ++c) {
                        if (widths.size() <= c) widths.push_back(1);
                        widths[c] = std::max(widths[c], width_(cluster::md_plain(row[c])));
                    }
                const std::size_t room = static_cast<std::size_t>(std::max(10, width - static_cast<int>(width_(at))));
                std::size_t total = 0;
                for (const std::size_t w: widths)
                    total += w + 3;
                if (total > room && !widths.empty())
                    for (std::size_t& w: widths)
                        w = std::max<std::size_t>(3, w * room / total);
                for (std::size_t r = 0; r < block.rows.size(); ++r) {
                    ftxui::Elements cells = {ftxui::text(r == 0 ? at : indent)};
                    for (std::size_t c = 0; c < widths.size(); ++c) {
                        std::string cell = c < block.rows[r].size() ? cluster::md_plain(block.rows[r][c]) : std::string();
                        std::replace(cell.begin(), cell.end(), '\n', ' ');
                        cell = cut_(cell, widths[c]);
                        const std::size_t space = widths[c] - std::min(widths[c], width_(cell));
                        const char side = c < block.align.size() ? block.align[c] : 0;
                        const std::size_t left = side == 'r' ? space : side == 'c' ? space / 2 : 0;
                        cells.push_back(ftxui::text((c == 0 ? "" : " │ ") + std::string(left, ' ') + cell + std::string(space - left, ' '))
                            | (r == 0 ? base | ftxui::bold : base));
                    }
                    rows.push_back(ftxui::hbox(std::move(cells)));
                }
                if (block.more > 0) rows.push_back(ftxui::text(indent + "… " + std::to_string(block.more) + " more rows") | ftxui::color(t.muted));
                break;
            }
            default: {
                const std::string at = head();
                spansRows(block.spans, at, indent, base);
                break;
            }
        }
    }
    if (rows.empty()) rows.push_back(ftxui::text(lead) | base);
    return rows;
}
