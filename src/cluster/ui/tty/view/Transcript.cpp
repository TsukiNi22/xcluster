/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Transcript.cpp

File Description:
##  Terminal front-end: the transcript of a session
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"
#include "cluster/base/Field.hpp"

// one value more in the stamp of what rows are made from
_hot static void mix_(std::uint64_t& stamp, const std::uint64_t value)
{
    stamp = (stamp ^ value) * 1099511628211ULL;
}

ftxui::Element cluster::tty_ui::TtyUi::transcript_(const cluster::Snapshot& s, const int width, const int height, const bool compact, const std::string& owner)
{
    // Wrapped lines of the transcript, the last ones (minus the scroll); kept as text for the mouse selection
    using Row = TranscriptRow;
    std::vector<Row> lines;
    const bool searching = this->_mode == Mode::Search && s.spec.id == this->_active && !this->_matches.empty();
    const std::size_t hitEntry = searching ? this->_matches[static_cast<std::size_t>(this->_hit)] : std::string::npos;
    int hitLine = -1;
    std::string hoverPicture;   // a picture of a line under the mouse: previewed over the transcript
    std::string hoverLabel;     // a paste of a prompt under the mouse ([Pasted text #N]): its first lines, the same way
    std::string hoverText;
    bool hoverCard = false;     // a ::name under the mouse: the card of its session (hoverLabel its footer)
    int hoverY = 0;
    std::size_t& window = this->_window.try_emplace(s.spec.id, 300).first->second;
    const std::size_t start = s.entries.size() > window && !searching ? s.entries.size() - window : 0;
    const cluster::Config& config = this->_manager.config();
    const cluster::Frame frame = this->_reveal.step(s, config.typewriter, config.typewriterSpeed);
    const std::size_t room = static_cast<std::size_t>(std::max(14, width - 2));
    const std::string more = " (" + (config.keys.contains("expand") ? config.keys.at("expand") : std::string("Ctrl+O")) + " to expand)";
    // a text on its lines: the first one after `first`, the next ones after `next` (its indent)
    const std::function<void(const std::string&, const std::string&, const std::string&, const ftxui::Decorator&)> add =
        [&](const std::string& text, const std::string& first, const std::string& next, const ftxui::Decorator& style) {
            std::vector<std::string> joins;
            const std::vector<std::string> wrapped = wrap_(text, room - std::min(room - 10, width_(first)), &joins);
            for (std::size_t k = 0; k < wrapped.size(); ++k)
                lines.push_back({(k == 0 ? first : next) + wrapped[k], style, joins[k]});
        };
    // a row of a part folded (… +12 lines (Ctrl+O to expand), ∴ Thinking...): its words clicked like the key (lit under the mouse), every part
    // shown in full / folded again
    const std::function<void(const std::string&, const ftxui::Decorator&)> foldRow = [&](const std::string& text, const ftxui::Decorator& style) {
        lines.push_back({text, style, "\n"});
        const std::size_t indent = std::min(text.find_first_not_of(' '), text.size());
        lines.back().hits.emplace_back(static_cast<int>(indent), static_cast<int>(width_(text)) - 1, [this]() {(void)this->shortcut_("expand");});
    };
    // the same, its bytes marked (cluster::sent_marks): the parts of a mark drawn with their own decorator over the style of the text; a
    // mark from 3 on is a label of a prompt sent (parts[mark - 3], drawn as a token): a click opens it, the mouse on it previews it
    const std::function<void(const std::string&, const std::string&, const std::string&, const ftxui::Decorator&, const std::vector<std::uint8_t>&,
        const std::vector<ftxui::Decorator>&, const std::vector<cluster::SentPart>&)> addMarked = [&](const std::string& text, const std::string& first,
        const std::string& next, const ftxui::Decorator& style, const std::vector<std::uint8_t>& marks, const std::vector<ftxui::Decorator>& looks,
        const std::vector<cluster::SentPart>& parts) {
            std::vector<std::string> joins;
            std::vector<std::vector<std::uint8_t>> marked;
            const std::vector<std::string> wrapped = wrap_(text, room - std::min(room - 10, width_(first)), &joins, &marks, &marked);
            for (std::size_t k = 0; k < wrapped.size(); ++k) {
                const std::string& head = k == 0 ? first : next;
                Row row{head + wrapped[k], style, joins[k]};
                const std::vector<std::uint8_t> none;
                const std::vector<std::uint8_t>& bytes = k < marked.size() ? marked[k] : none;
                for (std::size_t b = 0; b < bytes.size();) {
                    std::size_t e = b;
                    while (e < bytes.size() && bytes[e] == bytes[b])
                        ++e;
                    const std::size_t look = bytes[b] >= 3 ? 1 : bytes[b];
                    if (bytes[b] != 0 && look < looks.size()) row.spans.emplace_back(head.size() + b, head.size() + e, looks[look]);
                    if (bytes[b] >= 3 && static_cast<std::size_t>(bytes[b] - 3) < parts.size()) {
                        const cluster::SentPart& part = parts[static_cast<std::size_t>(bytes[b] - 3)];
                        const int x0 = static_cast<int>(width_(row.text.substr(0, head.size() + b)));
                        const int x1 = static_cast<int>(width_(row.text.substr(0, head.size() + e))) - 1;
                        if (part.path.empty()) {
                            row.pastes.emplace_back(x0, part.label, part.text);
                            row.hits.emplace_back(x0, x1, [this, label = part.label, pasted = part.text]() {this->textOpen_(label, pasted);});
                        } else {
                            row.pictures.emplace_back(x0, part.path);
                            row.hits.emplace_back(x0, x1, [this, path = part.path]() {
                                std::error_code error;
                                if (!std::filesystem::is_regular_file(path, error)) this->status_("the picture is gone: " + cluster::short_path(path), true);
                                else this->openPicture_(path);
                            });
                        }
                    }
                    b = e;
                }
                lines.push_back(std::move(row));
            }
        };
    // the paths that exist in the rows from `from` (a tool, its result): underlined, a click opens them (a picture: the viewer), a
    // picture is previewed while the mouse is on it
    // a path cut by the width of the view goes on over its rows: each part is the same link
    // the names under a folder the entry names (a table of its files): links too
    const std::function<void(std::size_t, const std::string&)> linkPaths = [&](const std::size_t from, const std::string& source) {
        const std::vector<std::string> folders = cluster::path_folders(source, s.spec.cwd);
        for (std::size_t r = from; r < lines.size();) {
            std::string whole;
            std::vector<std::tuple<std::size_t, std::size_t, std::size_t>> parts; // a row: where its text starts in whole, the bytes of its indent, the row
            std::size_t last = r;
            do {
                const std::string& text = lines[last].text;
                const std::size_t indent = last == r ? 0 : std::min(text.size(), text.find_first_not_of(' '));
                if (last > r) whole += lines[last].join;
                parts.emplace_back(whole.size(), indent, last);
                whole += text.substr(indent);
                ++last;
            } while (last < lines.size() && lines[last].join.find('\n') == std::string::npos && !lines[last].code.text && !lines[last].code.button && whole.size() < 8000);
            if (!lines[r].code.button) for (const cluster::PathLink& link: cluster::path_links(whole, s.spec.cwd, folders)) {
                const bool picture = cluster::path_picture(link.path);
                for (const auto &[start, indent, at]: parts) {
                    Row& row = lines[at];
                    const std::size_t size = row.text.size() - indent;
                    if (link.end <= start || link.start >= start + size) continue;
                    const std::size_t a = indent + (link.start > start ? link.start - start : 0);
                    const std::size_t b = indent + std::min(size, link.end - start);
                    const int x0 = static_cast<int>(width_(row.text.substr(0, a)));
                    const int x1 = static_cast<int>(width_(row.text.substr(0, b))) - 1;
                    // OSC 8: the terminal's own click; inside a span already there (a cell of a table, its colour): that span cut around it
                    const ftxui::Decorator underline = ftxui::underlined | ftxui::hyperlink(cluster::path_url(link.path));
                    const auto outer = std::find_if(row.spans.begin(), row.spans.end(), [a, b](const std::tuple<std::size_t, std::size_t, ftxui::Decorator>& span) {
                        return std::get<0>(span) <= a && b <= std::get<1>(span);
                    });
                    if (outer == row.spans.end()) row.spans.emplace_back(a, b, underline);
                    else {
                        const auto [from, to, look] = *outer;
                        row.spans.erase(outer);
                        if (from < a) row.spans.emplace_back(from, a, look);
                        row.spans.emplace_back(a, b, underline | look);
                        if (b < to) row.spans.emplace_back(b, to, look);
                    }
                    if (picture) row.pictures.emplace_back(x0, link.path);
                    if (link.start >= start) row.links.emplace_back(x0, cluster::short_path(link.path) + (link.line > 0 ? ":" + std::to_string(link.line) : ""));
                    row.hits.emplace_back(x0, x1, [this, link]() {this->openPath_(link);});
                    std::sort(row.spans.begin(), row.spans.end(), [](const std::tuple<std::size_t, std::size_t, ftxui::Decorator>& x,
                        const std::tuple<std::size_t, std::size_t, ftxui::Decorator>& y) {return std::get<0>(x) < std::get<0>(y);});
                }
            }
            r = last;
        }
    };
    // the ::names of a prompt or an answer that point at a session (rows from `from`): underlined, a click shows it (a closed one: a second
    // click restores it), the mouse on one: its card (what the core knows of it, never its agent asked)
    const std::function<void(std::size_t)> linkSessions = [&](const std::size_t from) {
        for (std::size_t r = from; r < lines.size(); ++r) {
            Row& row = lines[r];
            if (row.text.find("::") == std::string::npos) continue;
            for (const cluster::SessionRef& ref: cluster::session_refs(row.text)) {
                const std::optional<cluster::SessionCard> card = this->sessionCard_(ref.name);
                if (!card) continue; // an unknown name: no link
                const int x0 = static_cast<int>(width_(row.text.substr(0, ref.start)));
                const int x1 = static_cast<int>(width_(row.text.substr(0, ref.end))) - 1;
                const bool free = row.cells.empty() && std::none_of(row.spans.begin(), row.spans.end(), [&](const std::tuple<std::size_t, std::size_t, ftxui::Decorator>& span) {
                    return std::get<0>(span) < ref.end && ref.start < std::get<1>(span);
                });
                if (free) row.spans.emplace_back(ref.start, ref.end, ftxui::underlined);
                row.cards.emplace_back(x0, ref.name);
                row.hits.emplace_back(x0, x1, [this, name = ref.name]() {
                    if (const std::optional<cluster::SessionCard> now = this->sessionCard_(name)) this->openRef_(now->id, now->closed, name);
                });
                row.links.emplace_back(x0, "::" + ref.name);
            }
            std::sort(row.spans.begin(), row.spans.end(), [](const std::tuple<std::size_t, std::size_t, ftxui::Decorator>& x,
                const std::tuple<std::size_t, std::size_t, ftxui::Decorator>& y) {return std::get<0>(x) < std::get<0>(y);});
        }
    };
    // a rich display (MCP session_display): text, boxed tables, bars, sparklines, pictures in colored blocks (chafa)
    const std::string sid = owner.empty() ? s.spec.id : owner;   // the pinned item: the session it is pinned on
    // a display acted on (ticked, clicked, played): what it did in the status line
    const std::function<std::function<void(void)>(const std::string&, const cluster::Json&)> act = [this, sid](const std::string& displayId, const cluster::Json& what) {
        return [this, sid, displayId, what]() {
            try {
                this->status_(this->_manager.displayAct(sid, displayId, what));
            } catch (const utils::exception::IException& e) {
                this->status_(e.info(), true);
            }
        };
    };
    // a fenced code block: boxed, its language and the ⧉ copy button (a click) on its top line, its lines coloured; each
    // row keeps its block, its cells of text and its code as written (the selection copies that, not the box)
    const std::function<void(const std::string&, const std::vector<std::string>&, const std::string&)> codeBox =
        [&](const std::string& language, const std::vector<std::string>& code, const std::string& indent) {
            const std::size_t inner = room > width_(indent) + 6 ? room - width_(indent) - 4 : 20;
            const std::string label = language.empty() ? std::string("code") : language;
            const std::string copy = "  ⧉ copy  ";     // 10 cells, like " ✓ copied "
            std::string all;
            for (const std::string& line: code)
                all += (all.empty() ? "" : "\n") + line;
            const std::string id = std::to_string(std::hash<std::string>{}(language + "\n" + all) & 0x7fffffff);
            const int block = static_cast<int>(std::stoll(id));
            const bool copied = this->_copiedBlock == id && now_ms_() - this->_copiedAt < 1500;
            if (copied) this->_animating = true; // drawn again when "copied" goes
            const std::string shown = copied ? " ✓ copied " : copy;
            const int textFrom = static_cast<int>(width_(indent)) + 2;
            std::string top = indent + "╭─ " + label + " ";
            const std::size_t used = width_(top) - width_(indent);
            for (std::size_t k = used + width_(shown) + 1; k < inner + 4; ++k)
                top += "─";
            const int copyAt = static_cast<int>(width_(top));
            top += shown + "╮";
            lines.push_back({top, ftxui::color(this->_theme.border), "\n"});
            lines.back().code = {block, false, true, copyAt, copyAt + static_cast<int>(width_(shown)), ""};
            lines.back().hits.emplace_back(copyAt, copyAt + static_cast<int>(width_(shown)) - 1, [this, all, id]() {
                (void)this->copy_(all);
                this->_copiedBlock = id;
                this->_copiedAt = now_ms_();
                this->status_("code copied (" + std::to_string(all.size()) + " characters)");
            });
            bool comment = false;
            for (const std::string& raw: code) {
                // a line longer than the box goes on the next rows (a part of the raw line each, joined back when copied)
                std::vector<std::string> parts;
                std::string part;
                std::size_t size = 0;
                for (std::size_t at = 0; at < raw.size();) {
                    std::size_t end = at + 1;
                    while (end < raw.size() && (static_cast<unsigned char>(raw[end]) & 0xC0) == 0x80)
                        ++end;
                    const std::size_t cells = raw[at] == '\t' ? 4 : 1;
                    if (size + cells > inner && !part.empty()) {
                        parts.push_back(part);
                        part.clear();
                        size = 0;
                    }
                    part += raw.substr(at, end - at);
                    size += cells;
                    at = end;
                }
                parts.push_back(part);
                for (std::size_t n = 0; n < parts.size(); ++n) {
                    std::string line = parts[n];
                    for (std::size_t tab = line.find('\t'); tab != std::string::npos; tab = line.find('\t'))
                        line.replace(tab, 1, "    ");
                    std::vector<cluster::Cell> cells = {{indent + "│ ", this->_code.border, 0, true, false}}; // the colour of its top and bottom
                    for (const cluster::Cell& cell: highlight_(line, language, this->_code, comment))
                        cells.push_back(cell);
                    const std::size_t drawn = width_(line);
                    cells.push_back({std::string(inner > drawn ? inner - drawn : 0, ' ') + " │", this->_code.border, 0, true, false});
                    lines.push_back({indent + "│ " + line, ftxui::color(this->_theme.text), n == 0 ? "\n" : "", cells});
                    lines.back().code = {block, true, false, textFrom, textFrom + static_cast<int>(drawn), parts[n]};
                }
            }
            std::string bottom = indent + "╰";
            for (std::size_t k = 0; k < inner + 2; ++k)
                bottom += "─";
            lines.push_back({bottom + "╯", ftxui::color(this->_theme.border), "\n"});
            lines.back().code = {block, false, false, 0, 0, ""};
        };
    const std::function<void(std::size_t, const std::function<void(void)>&)> clickable = [&](const std::size_t from, const std::function<void(void)>& run) {
        for (std::size_t k = from; k < lines.size(); ++k)
            lines[k].hits.emplace_back(0, 100000, run);
    };
    // Markdown (an answer, a markdown display): its first line after `head`, the next ones indented by 2
    std::function<void(const std::string&, const std::string&, const ftxui::Decorator&, const std::string&)> markdown;
    const std::function<void(const cluster::Json&, const std::string&)> display = [&](const cluster::Json& d, const std::string& key) {
        const Theme& th = this->_theme;
        const std::string displayId = d.value("id", std::string());
        const std::string type = d.value("type", std::string());
        const std::string title = d.value("title", std::string());
        const std::vector<ftxui::Color> palette = {th.accent, th.ok, th.warn, th.error, th.text};
        const std::function<std::string(const cluster::Json&)> cell = [](const cluster::Json& v) {return v.is_string() ? v.get<std::string>() : v.dump(-1, ' ', false, cluster::JSON_LENIENT);};
        const std::function<std::string(const std::string&, const std::size_t)> pad = [](const std::string& raw, const std::size_t size) {
            const std::string text = raw.size() > size * 4 ? cluster::head_utf8(raw, size * 4) : raw; // megabytes in a cell: what it can show only is looked at
            const std::string cut = width_(text) > size ? cluster::one_line(text, size) : text;
            return cut + std::string(size > width_(cut) ? size - width_(cut) : 0, ' ');
        };
        // what a frame draws of it (rebuilt at each of them): the first rows, its size told
        const std::size_t rowsMost = this->_expanded ? DISPLAY_ROWS_FULL : DISPLAY_ROWS;
        const std::function<void(const std::size_t, const std::string&)> cutNote = [&](const std::size_t hidden, const std::string& what) {
            if (hidden > 0) lines.push_back({"  … " + std::to_string(hidden) + " more " + what + (this->_expanded ? "" : more), ftxui::color(th.muted) | ftxui::dim, "\n"});
        };
        if (!title.empty()) lines.push_back({"▣ " + title, ftxui::color(th.accent) | ftxui::bold, "\n"});
        if (type == "code") {
            const std::string code = d.value("code", std::string());
            codeBox(d.value("language", std::string()), lines_(code, TEXT_LINES), "  ");
            cutNote(hidden_lines_(code), "lines");
        } else if (type == "markdown") {
            markdown(d.value("text", std::string()), "  ", ftxui::nothing, key + ":md");
        } else if (type == "callout") {
            const std::string level = d.value("level", std::string("info"));
            const ftxui::Color color = level == "success" ? th.ok : level == "warning" ? th.warn : level == "error" ? th.error : th.accent;
            const std::string icon = level == "success" ? "✔ " : level == "warning" ? "⚠ " : level == "error" ? "✗ " : "ℹ ";
            add(d.value("text", std::string()), "  " + icon, "    ", ftxui::color(color));
        } else if (type == "progress") {
            const double max = std::max(1e-9, d.value("max", 100.0));
            const double ratio = std::clamp(d.value("value", 0.0) / max, 0.0, 1.0);
            const std::size_t size = std::min<std::size_t>(40, room > 20 ? room - 20 : 10);
            const std::size_t full = static_cast<std::size_t>(ratio * static_cast<double>(size) + 0.5);
            std::string bar;
            for (std::size_t k = 0; k < size; ++k)
                bar += k < full ? "█" : "░";
            lines.push_back({"  " + bar + " " + std::to_string(static_cast<int>(ratio * 100 + 0.5)) + "%  " + d.value("label", std::string()),
                ftxui::color(ratio >= 1.0 ? th.ok : th.accent), "\n"});
        } else if (type == "table") {
            // boxed, its columns as wide as their texts (the widest ones cut to the room); DISPLAY_COLUMNS and its first rows at most: every row is padded to the widest
            std::vector<std::vector<std::string>> rows;
            std::size_t widest_given = 0;
            const std::function<void(const cluster::Json&)> addRow = [&](const cluster::Json& r) {
                rows.emplace_back();
                widest_given = std::max(widest_given, r.is_array() ? r.size() : std::size_t{1});
                if (!r.is_array()) rows.back().push_back(cell(r));
                else for (std::size_t c = 0; c < r.size() && c < DISPLAY_COLUMNS; ++c)
                    rows.back().push_back(cell(r[c]));
                for (std::string& text: rows.back())
                    if (text.size() > room * 4) text = cluster::head_utf8(text, room * 4); // megabytes in a cell: what it can show only
            };
            if (d.contains("columns") && d["columns"].is_array()) addRow(d["columns"]);
            const std::size_t headers = rows.size();
            for (const cluster::Json& r: d["rows"]) {
                if (rows.size() >= rowsMost + headers) break;
                addRow(r);
            }
            std::size_t columns = 0;
            for (const std::vector<std::string>& r: rows)
                columns = std::max(columns, r.size());
            std::vector<std::size_t> widths(columns, 1);
            for (const std::vector<std::string>& r: rows)
                for (std::size_t c = 0; c < r.size(); ++c)
                    for (std::size_t from = 0, to = 0; from <= r[c].size(); from = to + 1) { // each line of a cell
                        to = std::min(r[c].find('\n', from), r[c].size());
                        widths[c] = std::max(widths[c], std::min(room, width_(r[c].substr(from, to - from))));
                    }
            while (columns > 0 && std::accumulate(widths.begin(), widths.end(), std::size_t{0}) + 3 * columns + 3 > room) {
                std::size_t& widest = *std::max_element(widths.begin(), widths.end());
                if (widest <= 4) break;
                --widest;
            }
            while (columns > 1 && std::accumulate(widths.begin(), widths.end(), std::size_t{0}) + 3 * columns + 3 > room)
                widths.resize(--columns); // too narrow even at 4 cells each: the last ones left out, and told below
            const std::function<std::string(const char*, const char*, const char*)> rule = [&](const char* left, const char* middle, const char* right) {
                std::string line = std::string("  ") + left;
                for (std::size_t c = 0; c < columns; ++c) {
                    for (std::size_t k = 0; k < widths[c] + 2; ++k)
                        line += "─";
                    line += c + 1 < columns ? middle : right;
                }
                return line;
            };
            const bool header = d.contains("columns");
            const std::vector<bool> numeric = cluster::numeric_columns(rows, header); // a column of numbers: to the right
            std::vector<std::string> aligns; // asked per column ("l", "c", "r"; empty: by its content)
            if (d.contains("align") && d["align"].is_array())
                for (const cluster::Json& side: d["align"])
                    aligns.push_back(side.is_string() ? side.get<std::string>() : std::string());
            lines.push_back({rule("╭", "┬", "╮"), ftxui::color(th.border), "\n"});
            for (std::size_t r = 0; r < rows.size(); ++r) {
                // its │ the colour of its top and bottom, its cells the text (the header: the accent); a cell of several lines (<br>): as many rows
                const ftxui::Decorator look = header && r == 0 ? ftxui::color(th.accent) | ftxui::bold : ftxui::color(th.text);
                std::vector<std::vector<std::string>> parts(columns);
                std::size_t height = 1;
                for (std::size_t c = 0; c < columns; ++c) {
                    const std::string text = c < rows[r].size() ? rows[r][c] : "";
                    for (std::size_t from = 0, to = 0; from <= text.size(); from = to + 1) {
                        to = std::min(text.find('\n', from), text.size());
                        parts[c].push_back(text.substr(from, to - from));
                    }
                    height = std::max(height, parts[c].size());
                }
                for (std::size_t at = 0; at < height; ++at) {
                    std::string line = "  │";
                    std::vector<std::tuple<std::size_t, std::size_t, ftxui::Decorator>> spans;
                    for (std::size_t c = 0; c < columns; ++c) {
                        const std::string piece = at < parts[c].size() ? pad(parts[c][at], widths[c]) : std::string(widths[c], ' ');
                        const char side = c < aligns.size() && !aligns[c].empty() ? aligns[c][0] : numeric[c] ? 'r' : 'l';
                        const std::string text = side == 'l' ? piece : cluster::trim(piece); // to the left: its indentation kept
                        const std::size_t space = widths[c] - std::min(widths[c], width_(text));
                        const std::size_t left = side == 'r' ? space : side == 'c' ? space / 2 : 0;
                        const std::string shown = " " + std::string(left, ' ') + text + std::string(space - left, ' ') + " ";
                        spans.emplace_back(line.size(), line.size() + shown.size(), look);
                        line += shown + "│";
                    }
                    lines.push_back({line, ftxui::color(th.border), "\n"});
                    lines.back().spans = std::move(spans);
                }
                if (header && r == 0) lines.push_back({rule("├", "┼", "┤"), ftxui::color(th.border), "\n"});
            }
            lines.push_back({rule("╰", "┴", "╯"), ftxui::color(th.border), "\n"});
            cutNote(d["rows"].size() - (rows.size() - headers) + d.value("more_rows", std::size_t{0}), "rows");
            cutNote(widest_given - columns, "columns");
        } else if (type == "chart") {
            const std::string kind = d.value("kind", std::string("bar"));
            const cluster::Json labels = cluster::json_field(d, "labels", cluster::Json::array());
            const cluster::Json& series = d["series"];
            double low = 0.0;
            double high = 0.0;
            for (const cluster::Json& s: series)
                for (const cluster::Json& v: s["values"])
                    if (v.is_number()) {
                        low = std::min(low, v.get<double>());
                        high = std::max(high, v.get<double>());
                    }
            const std::function<std::string(double)> number = [](const double v) {
                std::ostringstream out;
                out << std::setprecision(4) << v;
                return out.str();
            };
            if (kind == "line") {
                // a sparkline per series
                static const std::array<const char*, 8> levels = {"▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
                for (std::size_t k = 0; k < series.size() && k < rowsMost; ++k) {
                    const cluster::Json& values = series[k]["values"];
                    double a = 1e300;
                    double b = -1e300;
                    for (const cluster::Json& v: values)
                        if (v.is_number()) {
                            a = std::min(a, v.get<double>());
                            b = std::max(b, v.get<double>());
                        }
                    std::string spark;
                    const std::size_t step = std::max<std::size_t>(1, (values.size() + room - 30) / std::max<std::size_t>(1, room > 30 ? room - 30 : 10));
                    for (std::size_t v = 0; v < values.size(); v += step)
                        spark += levels[values[v].is_number() && b > a ? static_cast<std::size_t>(cluster::between(values[v].get<double>(), a, b) * 7.0 + 0.5) : 0];
                    lines.push_back({"  " + pad(series[k].value("name", std::string("series")), 12) + " " + spark + "  " + number(a) + " .. " + number(b),
                        ftxui::color(palette[k % palette.size()]), "\n"});
                }
                cutNote(series.size() - std::min(series.size(), rowsMost), "series");
            } else {
                // bars (pie: the shares of the first series)
                double total = 0.0;
                if (kind == "pie")
                    for (const cluster::Json& v: series[0]["values"])
                        total += v.is_number() ? v.get<double>() : 0.0;
                std::size_t labelWidth = 4;
                for (std::size_t i = 0; i < labels.size() && i < rowsMost && labelWidth < 24; ++i)
                    labelWidth = std::min<std::size_t>(24, std::max(labelWidth, width_(cell(labels[i]))));
                const std::size_t size = room > labelWidth + 24 ? room - labelWidth - 24 : 10;
                const std::size_t count = series[0]["values"].size();
                const std::size_t each = kind == "pie" ? 1 : series.size();
                const std::size_t drawn = std::min(count * each, rowsMost); // count x series lines: its first ones
                for (std::size_t bars = 0; bars < drawn; ++bars) {
                    const std::size_t i = bars / each;
                    const std::size_t k = bars % each;
                    const cluster::Json& v = series[k]["values"].size() > i ? series[k]["values"][i] : cluster::Json(0);
                    const double value = v.is_number() ? v.get<double>() : 0.0;
                    const double ratio = kind == "pie" ? (total > 0 ? cluster::between(value, 0.0, total) : 0.0) : (high > 0 ? cluster::between(value, 0.0, high) : 0.0); // [1e300, -1e300, 1]: a bar without end, the memory of the computer gone
                    std::string bar;
                    for (std::size_t n = 0; n < static_cast<std::size_t>(ratio * static_cast<double>(size) + 0.5); ++n)
                        bar += "█";
                    const std::string label = k == 0 ? (i < labels.size() ? cell(labels[i]) : std::to_string(i + 1)) : "";
                    lines.push_back({"  " + pad(label, labelWidth) + " " + bar + " " + (kind == "pie" ? std::to_string(static_cast<int>(ratio * 100 + 0.5)) + "%"
                        : number(value)) + (series.size() > 1 && kind != "pie" ? "  " + series[k].value("name", std::string()) : ""),
                        ftxui::color(palette[(kind == "pie" ? i : k) % palette.size()]), "\n"});
                }
                cutNote(count * each - drawn, "bars");
            }
        } else if (type == "diff") {
            const std::string diff = d.value("diff", std::string());
            for (const std::string& line: lines_(diff, TEXT_LINES)) {
                const ftxui::Decorator style = line.starts_with("+++") || line.starts_with("---") ? ftxui::color(th.muted) | ftxui::bold
                    : line.starts_with("+") ? ftxui::color(th.ok) : line.starts_with("-") ? ftxui::color(th.error) : line.starts_with("@@") ? ftxui::color(th.accent)
                    : ftxui::color(th.text);
                add(line, "  ", "  ", style);
            }
            cutNote(hidden_lines_(diff), "lines");
        } else if (type == "json") {
            const int depth = this->_expanded ? 12 : 4;
            const std::size_t most = this->_expanded ? 2000 : 80;
            for (const auto &[line, kind]: cluster::display_json_lines(d["data"], depth, most))
                lines.push_back({"  " + line.substr(0, line.find_first_not_of(' ')) + cluster::one_line(line, room - 2), ftxui::color(kind == 's' ? th.ok : kind == 'n' ? th.warn : kind == 'k' ? th.accent : th.text), "\n"});
        } else if (type == "tree") {
            for (const auto &[line, kind]: cluster::display_tree_lines(d["root"]))
                lines.push_back({"  " + cluster::one_line(line, room - 2), kind == 'd' ? ftxui::color(th.accent) | ftxui::bold : kind == 'm' ? ftxui::color(th.warn)
                    : kind == 'n' ? ftxui::color(th.ok) : ftxui::color(th.text), "\n"});
            if (d.value("cut", false)) lines.push_back({"  … (400 entries shown)", ftxui::color(th.muted), "\n"});
        } else if (type == "terminal") {
            // its own colors; the last lines (Ctrl+O: all)
            if (!d.value("command", std::string()).empty()) lines.push_back({"  $ " + d.value("command", std::string()), ftxui::color(th.accent), "\n"});
            const std::vector<std::vector<cluster::Cell>> output = cluster::ansi_cells(cluster::tail_utf8(d.value("output", std::string()), TERMINAL_TAIL)); // its end: read at every frame
            const std::size_t from = this->_expanded || output.size() <= 30 ? 0 : output.size() - 30;
            if (from > 0) foldRow("  … " + std::to_string(from) + " lines before" + more, ftxui::color(th.muted) | ftxui::dim);
            for (std::size_t k = from; k < output.size(); ++k) {
                std::string text = "  ";
                std::vector<cluster::Cell> cells = {{"  ", 0, 0, false, false}};
                for (const cluster::Cell& c: output[k]) {
                    text += c.text;
                    cells.push_back(c);
                }
                lines.push_back({text, ftxui::color(th.text), "\n", output[k].empty() ? std::vector<cluster::Cell>{} : cells});
            }
        } else if (type == "checklist") {
            std::size_t ticked = 0;
            for (std::size_t k = 0; k < d["items"].size(); ++k) {
                const cluster::Json& item = d["items"][k];
                const bool done = item.value("done", false);
                ticked += done ? 1 : 0;
                if (k >= rowsMost) continue; // counted, not drawn
                const std::size_t from = lines.size();
                add(item.value("text", std::string()), done ? "  ☑ " : "  ☐ ", "    ", done ? ftxui::color(th.muted) | ftxui::dim : ftxui::color(th.text));
                clickable(from, act(displayId, {{"item", k}}));
            }
            cutNote(d["items"].size() - std::min(d["items"].size(), rowsMost), "items");
            lines.push_back({"  " + std::to_string(ticked) + "/" + std::to_string(d["items"].size()) + " done · a click or the palette: Tick", ftxui::color(th.muted) | ftxui::dim, "\n"});
        } else if (type == "steps") {
            std::size_t shownSteps = 0;
            for (const cluster::Json& step: d["steps"]) {
                if (++shownSteps > rowsMost) break;
                const std::string state = step.value("state", std::string("todo"));
                add(step.value("text", std::string()), state == "done" ? "  ✔ " : state == "current" ? "  ● " : state == "error" ? "  ✗ " : state == "cancelled" ? "  ⊘ "
                    : state == "stopped" ? "  ⏸ " : "  ○ ", "    ",
                    state == "done" ? ftxui::color(th.ok) : state == "current" ? ftxui::color(th.accent) | ftxui::bold : state == "error" ? ftxui::color(th.error)
                    : ftxui::color(th.muted));
            }
            cutNote(d["steps"].size() - std::min(d["steps"].size(), rowsMost), "steps");
        } else if (type == "timeline") {
            // a Gantt: a bar per task on the span of all of them
            double low = 1e18;
            double high = -1e18;
            std::size_t name = 4;
            std::size_t seen = 0;
            for (const cluster::Json& task: d["tasks"]) {
                low = std::min(low, task.value("from", 0.0));
                high = std::max(high, task.value("to", 0.0));
                if (seen++ < rowsMost) name = std::min<std::size_t>(20, std::max(name, width_(task.value("name", std::string())))); // the rows drawn: a width costs at each frame
            }
            const std::size_t size = room > name + 30 ? room - name - 30 : 10;
            for (std::size_t k = 0; k < d["tasks"].size() && k < rowsMost; ++k) {
                const cluster::Json& task = d["tasks"][k];
                const std::size_t a = static_cast<std::size_t>(cluster::between(task.value("from", 0.0), low, high) * static_cast<double>(size));
                const std::size_t b = std::max(a + 1, static_cast<std::size_t>(cluster::between(task.value("to", 0.0), low, high) * static_cast<double>(size) + 0.5));
                std::string bar;
                for (std::size_t n = 0; n < size; ++n)
                    bar += n >= a && n < b ? "█" : "·";
                lines.push_back({"  " + pad(task.value("name", std::string()), name) + " " + bar + "  " + cell(task["start"]) + " → " + cell(task["end"]),
                    ftxui::color(palette[k % palette.size()]), "\n"});
            }
            cutNote(d["tasks"].size() - std::min(d["tasks"].size(), rowsMost), "tasks");
        } else if (type == "kanban") {
            // its columns side by side, their cards one per line: DISPLAY_COLUMNS and its first rows at most (each row goes through every column)
            const cluster::Json& columns = d["columns"];
            const std::size_t count = std::clamp<std::size_t>(columns.size(), 1, DISPLAY_COLUMNS);
            const std::size_t size = std::max<std::size_t>(8, (room > 4 ? room - 4 : 20) / count - 1);
            std::size_t tallest = 0;
            std::string head = "  ";
            for (std::size_t c = 0; c < columns.size() && c < count; ++c) {
                const cluster::Json& column = columns[c];
                head += pad(column.value("name", std::string()) + " (" + std::to_string(column["cards"].size()) + ")", size) + " ";
                tallest = std::max(tallest, column["cards"].size());
            }
            lines.push_back({head, ftxui::color(th.accent) | ftxui::bold, "\n"});
            for (std::size_t r = 0; r < tallest && r < rowsMost; ++r) {
                std::string row = "  ";
                for (std::size_t c = 0; c < columns.size() && c < count; ++c) {
                    const cluster::Json& cards = columns[c]["cards"];
                    row += pad(r < cards.size() ? "▪ " + cell(cards[r]) : "", size) + " ";
                }
                lines.push_back({row, ftxui::color(th.text), "\n"});
            }
            cutNote(tallest - std::min(tallest, rowsMost), "rows of cards");
            cutNote(columns.size() - std::min(columns.size(), count), "columns");
        } else if (type == "actions") {
            // the buttons on one line, each one its cells clicked; its width kept as it grows (measured again for each button: quadratic)
            Row row{"  ", ftxui::color(th.accent) | ftxui::bold, "\n"};
            std::size_t used = width_(row.text);
            for (std::size_t k = 0; k < d["buttons"].size() && k < rowsMost; ++k) {
                const std::string button = (d["buttons"][k].contains("clicked") ? "[✓ " : "[ ") + d["buttons"][k].value("label", std::string()) + " ]";
                const std::size_t size = width_(button);
                row.text += button;
                row.hits.emplace_back(static_cast<int>(used), static_cast<int>(used + size) - 1, act(displayId, {{"item", k}}));
                row.text += "  ";
                used += size + 2;
            }
            lines.push_back(row);
            cutNote(d["buttons"].size() - std::min(d["buttons"].size(), rowsMost), "buttons");
            lines.push_back({"  a click, the palette: Action" + std::string(this->_manager.config().voice.enabled ? " · voice: say its label" : ""), ftxui::color(th.muted) | ftxui::dim, "\n"});
        } else if (type == "form") {
            // a form: a line per field (its label, a slot / its choices / a yes-no), a click opens it in its popup there
            // one copy for the clicks of all its fields (a copy per click: fields x fields at every frame)
            const std::shared_ptr<const cluster::Json> valuesKept = std::make_shared<const cluster::Json>(cluster::json_field(d, "values", cluster::Json::object()));
            const std::shared_ptr<const cluster::Json> fieldsKept = std::make_shared<const cluster::Json>(cluster::json_field(d, "fields", cluster::Json::array()));
            const cluster::Json& values = *valuesKept;
            const cluster::Json& fields = *fieldsKept;
            const bool sent = d.value("submitted", false);
            const std::string name = title.empty() ? std::string("the form") : title;
            std::size_t labelWidth = 4;
            for (std::size_t k = 0; k < fields.size() && k < rowsMost && labelWidth < 24; ++k)
                labelWidth = std::min<std::size_t>(24, std::max(labelWidth, width_(fields[k].value("label", fields[k].value("name", std::string())))));
            const std::size_t slot = room > labelWidth + 12 ? std::min<std::size_t>(48, room - labelWidth - 8) : 16;
            for (std::size_t k = 0; k < fields.size() && k < rowsMost; ++k) {
                const cluster::Json& field = fields[k];
                const std::string fieldName = field.value("name", std::string());
                const std::string kind = field.value("type", std::string(field.contains("options") ? "choice" : "text"));
                const cluster::Json given = values.contains(fieldName) ? values[fieldName] : field.value("value", cluster::Json(""));
                const std::string value = given.is_string() ? given.get<std::string>() : given.is_boolean() ? (given.get<bool>() ? "yes" : "no") : given.dump(-1, ' ', false, cluster::JSON_LENIENT);
                Row row{"", ftxui::color(th.text), "\n"};
                const std::string label = "  " + pad(field.value("label", fieldName), labelWidth) + "  ";
                row.cells.push_back({label, this->_code.text, 0, true, false});
                row.text = label;
                if (kind == "choice") {
                    for (const cluster::Json& o: cluster::json_field(field, "options", cluster::Json::array())) {
                        const std::string option = o.is_string() ? o.get<std::string>() : o.dump(-1, ' ', false, cluster::JSON_LENIENT);
                        const bool on = option == value || (value.empty() && option == cell(field["options"][0]));
                        const std::string chip = std::string(on ? "(•) " : "( ) ") + option;
                        const int from = static_cast<int>(width_(row.text));
                        row.cells.push_back({chip, on ? this->_code.keyword : this->_code.text, 0, true, false});
                        row.text += chip;
                        if (!sent)
                            row.hits.emplace_back(from, static_cast<int>(width_(row.text)) - 1, [this, sid, displayId, name, fieldsKept, valuesKept, k, option]() {
                                this->openForm_(sid, displayId, name, *fieldsKept, *valuesKept, k);
                                this->_form[k].value = option;
                            });
                        row.cells.push_back({"   ", 0, 0, false, false});
                        row.text += "   ";
                    }
                } else if (kind == "bool") {
                    const bool yes = value == "yes" || value == "true";
                    const std::string box = yes ? "☑ yes" : "☐ no";
                    const int from = static_cast<int>(width_(row.text));
                    row.cells.push_back({box, yes ? this->_code.string : this->_code.text, 0, true, false});
                    row.text += box;
                    if (!sent)
                        row.hits.emplace_back(from, static_cast<int>(width_(row.text)) - 1, [this, sid, displayId, name, fieldsKept, valuesKept, k, yes]() {
                            this->openForm_(sid, displayId, name, *fieldsKept, *valuesKept, k);
                            this->_form[k].value = yes ? "no" : "yes";
                        });
                } else {
                    const std::string hint = value.empty() ? (kind == "number" ? "a number" : kind == "date" ? "YYYY-MM-DD" : "click to type") : "";
                    std::string shown = " " + cut_(value.empty() ? hint : value, slot - 2);
                    shown += std::string(slot > width_(shown) ? slot - width_(shown) : 0, ' ');
                    const int from = static_cast<int>(width_(row.text));
                    row.cells.push_back({shown, value.empty() ? this->_code.comment : this->_code.text, this->_code.surface, true, true});
                    row.text += shown;
                    if (!sent)
                        row.hits.emplace_back(from, static_cast<int>(width_(row.text)) - 1, [this, sid, displayId, name, fieldsKept, valuesKept, k]() {
                            this->openForm_(sid, displayId, name, *fieldsKept, *valuesKept, k);
                        });
                }
                lines.push_back(row);
            }
            cutNote(fields.size() - std::min(fields.size(), rowsMost), "fields");
            if (sent) {
                lines.push_back({"  ✓ sent", ftxui::color(th.ok) | ftxui::dim, "\n"});
            } else {
                Row buttons{"  [ ▶ Fill the form ]  [ ✓ Submit ]   a click on a field: there · the palette too", ftxui::color(th.accent) | ftxui::bold, "\n"};
                buttons.hits.emplace_back(2, 20, [this, sid, displayId, name, fieldsKept, valuesKept]() {this->openForm_(sid, displayId, name, *fieldsKept, *valuesKept, 0);});
                buttons.hits.emplace_back(23, 36, [this, sid, displayId, name, fieldsKept, valuesKept]() {
                    this->openForm_(sid, displayId, name, *fieldsKept, *valuesKept, 0);
                    this->formSubmit_(); // the values shown sent as they are
                });
                lines.push_back(buttons);
            }
        } else if (type == "details") {
            const std::size_t from = lines.size();
            add(d.value("summary", std::string()), this->_expanded ? "  ▾ " : "  ▸ ", "    ", ftxui::color(th.text) | ftxui::bold);
            clickable(from, [this]() {this->_expanded = !this->_expanded;}); // clicked: opened / folded (every one, like Ctrl+O)
            if (this->_expanded) {
                const std::string text = d.value("text", std::string());
                for (const std::string& line: lines_(text, TEXT_LINES))
                    add(line, "    ", "    ", ftxui::color(th.text));
                cutNote(hidden_lines_(text), "lines");
            } else foldRow("    " + more.substr(1), ftxui::color(th.muted) | ftxui::dim);
        } else if (type == "compare") {
            // two columns, the lines that differ colored
            const std::size_t half = std::max<std::size_t>(10, (room > 6 ? room - 6 : 20) / 2);
            const std::vector<std::string> left = lines_(d["left"].value("text", std::string()), TEXT_LINES);
            const std::vector<std::string> right = lines_(d["right"].value("text", std::string()), TEXT_LINES);
            lines.push_back({"  " + pad(d["left"].value("title", std::string("A")), half) + " │ " + d["right"].value("title", std::string("B")),
                ftxui::color(th.accent) | ftxui::bold, "\n"});
            for (std::size_t k = 0; k < std::max(left.size(), right.size()); ++k) {
                const std::string a = k < left.size() ? left[k] : "";
                const std::string b = k < right.size() ? right[k] : "";
                lines.push_back({"  " + pad(a, half) + " │ " + cluster::one_line(b, half), a == b ? ftxui::color(th.text) : ftxui::color(th.warn), "\n"});
            }
        } else if (type == "metrics") {
            std::size_t shownItems = 0;
            for (const cluster::Json& m: d["items"]) {
                if (++shownItems > rowsMost) break;
                const std::string delta = m.contains("delta") ? cell(m["delta"]) : "";
                const bool down = delta.starts_with("-");
                add(pad(m.value("label", std::string()), 18) + "  " + cell(m.value("value", cluster::Json(""))) + m.value("unit", std::string())
                    + (delta.empty() ? "" : (down ? "  ▼ " : "  ▲ ") + delta) + (m.contains("trend") ? "  " + cluster::display_spark(m["trend"], 24) : ""),
                    "  ", "  ", ftxui::color(delta.empty() ? th.text : down ? th.error : th.ok));
            }
            cutNote(d["items"].size() - std::min(d["items"].size(), rowsMost), "items");
        } else if (type == "heatmap") {
            // a cell per value, its color from the surface to the accent
            double high = 0.0;
            for (const cluster::Json& row: d["rows"])
                for (const cluster::Json& v: row)
                    if (v.is_number()) high = std::max(high, v.get<double>());
            const cluster::Json ylabels = cluster::json_field(d, "ylabels", cluster::Json::array());
            for (std::size_t r = 0; r < d["rows"].size() && r < rowsMost; ++r) {
                const std::string label = pad(r < ylabels.size() ? cell(ylabels[r]) : "", 4);
                std::vector<cluster::Cell> cells = {{"  " + label + " ", 0x888888, 0, true, false}};
                std::string text = "  " + label + " ";
                for (const cluster::Json& v: d["rows"][r]) {
                    if (text.size() > room * 4) break; // 3 bytes and 2 cells each: past the width of the screen
                    const double ratio = v.is_number() && high > 0 ? cluster::between(v.get<double>(), 0.0, high) : -1.0;
                    const std::uint32_t level = ratio < 0 ? 0x303030 : static_cast<std::uint32_t>(40 + ratio * 200);
                    cells.push_back({"■ ", ratio < 0 ? 0x303030u : (level << 16) | (static_cast<std::uint32_t>(level * 0.5) << 8) | 0x30u, 0, true, false});
                    text += "■ ";
                }
                lines.push_back({text, ftxui::nothing, "\n", cells});
            }
            cutNote(d["rows"].size() - std::min(d["rows"].size(), rowsMost), "rows");
        } else if (type == "audio") {
            // ▶ / ⏸, its name, the time played and its length, a bar of its progress (its length unknown: a dot going to and fro); a click
            // plays / stops it here
            const double length = d.contains("seconds") && d["seconds"].is_number() ? d["seconds"].get<double>() : cluster::audio_seconds(cluster::display_bytes(d));
            const auto it = this->_audioStart.find(displayId);
            const double played = it == this->_audioStart.end() ? -1.0 : static_cast<double>(now_ms_() - it->second) / 1000.0;
            const bool playing = played >= 0 && played < (length > 0 ? length + 0.3 : 30.0);
            if (!playing && it != this->_audioStart.end()) this->_audioStart.erase(it);
            if (playing) this->_animating = true;
            const std::function<std::string(double)> clock = [](const double s) {
                const int t = static_cast<int>(std::max(0.0, s));
                return std::to_string(t / 60) + ":" + (t % 60 < 10 ? "0" : "") + std::to_string(t % 60);
            };
            std::string bar;
            const int size = 24;
            const int swing = static_cast<int>(played * 6.0) % (2 * (size - 1)); // 6 cells a second, back and forth
            const int done = !playing ? 0 : length > 0 ? static_cast<int>(std::min(1.0, played / length) * size) : swing < size ? swing : 2 * (size - 1) - swing;
            for (int k = 0; k < size; ++k)
                bar += k < done && length > 0 ? "━" : k == done && playing ? "●" : "─";
            const std::string name = d.value("alt", d.value("text", std::string("audio")));
            const std::string line = std::string("  ") + (playing ? "⏸" : "▶") + " ♪ " + cut_(name, std::min<std::size_t>(40, room / 3)) + "  " + clock(playing ? played : 0)
                + " " + bar + " " + (length > 0 ? clock(length) : std::string("?:??")) + "  (a click: " + (playing ? "stop" : "play") + ")";
            lines.push_back({line, playing ? ftxui::color(th.ok) : ftxui::color(th.accent), "\n"});
            lines.back().hits.emplace_back(0, 100000, [this, sid, displayId, playing]() {
                try {
                    if (playing) this->_audioStart.erase(displayId);
                    else this->_audioStart[displayId] = now_ms_();
                    this->status_(this->_manager.displayAct(sid, displayId, playing ? cluster::Json{{"stop", true}} : cluster::Json::object()));
                } catch (const utils::exception::IException& e) {
                    this->_audioStart.erase(displayId);
                    this->status_(e.info(), true);
                }
            });
        } else if (type == "math") {
            add(d.value("unicode", std::string()), "  ", "  ", ftxui::color(th.text) | ftxui::bold);
        } else if (type == "file") {
            // its files: a click opens it (the application of the desktop)
            for (const cluster::Json& f: cluster::json_field(d, "files", cluster::Json::array())) {
                const std::string path = f.value("path", std::string());
                const std::uintmax_t size = f.value("size", static_cast<std::uintmax_t>(0));
                const std::string human = size >= 1048576 ? std::to_string(size / 1048576) + " MB" : std::to_string(std::max<std::uintmax_t>(1, size / 1024)) + " KB";
                lines.push_back({"  ▤ " + f.value("name", std::string()) + "   " + human + " · " + f.value("mime", std::string()) + "   (a click: open)",
                    ftxui::color(th.accent), "\n"});
                lines.back().hits.emplace_back(0, 100000, [this, path]() {
                    if (const std::string why = this->programRefused_(); !why.empty()) {
                        this->status_(why, true);
                        return;
                    }
                    cluster::detach({"xdg-open", path});
                    this->status_("opened " + std::filesystem::path(path).filename().string());
                });
                lines.push_back({"    " + cluster::one_line(cluster::short_path(std::filesystem::path(path).parent_path().string()), room - 4), ftxui::color(th.muted) | ftxui::dim, "\n"});
                const std::optional<std::string> translated = this->_manager.config().languageTerminal ? this->_manager.translator().report(path) : std::nullopt;
                if (!translated) continue;
                // a report (.md): its translation to open too ([language] translate_reports)
                lines.push_back({"    ≈ " + cluster::translated_tag(this->_manager.config().languageTarget, "") + "   (a click: open)", ftxui::color(th.accent) | ftxui::dim, "\n"});
                lines.back().hits.emplace_back(0, 100000, [this, out = *translated]() {
                    if (const std::string why = this->programRefused_(); !why.empty()) {
                        this->status_(why, true);
                        return;
                    }
                    cluster::detach({"xdg-open", out});
                    this->status_("opened the translation");
                });
            }
        } else {
            // image, diagram, svg: in blocks of colors (chafa), made once for a width
            const std::string at = key + ":" + std::to_string(room);
            if (!this->_pictures.contains(at)) {
                if (this->_pictures.size() > 40) this->_pictures.clear();
                this->_pictures[at] = cluster::display_cells(cluster::display_bytes(d), static_cast<int>(std::min<std::size_t>(room > 4 ? room - 4 : 10, 100)),
                    std::clamp(height * 2 / 3, 8, 30));
            }
            const std::vector<std::vector<cluster::Cell>>& picture = this->_pictures[at];
            if (picture.empty()) lines.push_back({"  [" + type + "] " + d.value("alt", std::string()) + " (chafa not installed: the window or the web page shows it)",
                ftxui::color(th.muted), "\n"});
            for (const std::vector<cluster::Cell>& row: picture) {
                std::string text = "  ";
                for (const cluster::Cell& c: row)
                    text += c.text;
                std::vector<cluster::Cell> cells = {{"  ", 0, 0, false, false}};
                cells.insert(cells.end(), row.begin(), row.end());
                lines.push_back({text, ftxui::nothing, "\n", cells});
            }
            const std::string caption = d.value("alt", d.value("caption", std::string()));
            if (!caption.empty()) add(caption, "  ", "  ", ftxui::color(th.muted) | ftxui::italic);
        }
    };
    markdown = [&](const std::string& source, const std::string& head, const ftxui::Decorator& mark, const std::string& key) {
        // code blocks boxed and coloured (⧉ copy), tables boxed, headings, bullets, rules, the marks out
        const std::vector<std::string> all = lines_(source, TEXT_LINES);
        bool first = true;
        const std::function<std::string(void)> lead = [&first, head]() {
            const std::string out = first ? head : "  ";
            first = false;
            return out;
        };
        for (std::size_t k = 0; k < all.size(); ++k) {
            const std::string trimmed = cluster::trim(all[k]);
            if (trimmed.starts_with("```")) {
                const std::string language = cluster::trim(trimmed.substr(3));
                std::vector<std::string> fenced;
                std::size_t j = k + 1;
                while (j < all.size() && !cluster::trim(all[j]).starts_with("```")) fenced.push_back(all[j++]);
                if (first && head != "  ") lines.push_back({lead(), ftxui::color(this->_theme.text) | mark, "\n"});
                first = false;
                codeBox(language, fenced, "  ");
                k = j;
                continue;
            }
            if (const std::optional<cluster::Table> found = trimmed.find('|') == std::string::npos ? std::nullopt : cluster::table_at(all, k);
                found && found->header) {
                const std::function<cluster::Json(const std::vector<std::string>&)> cells = [](const std::vector<std::string>& row) {
                    cluster::Json out = cluster::Json::array();
                    for (const std::string& c: row)
                        out.push_back(plain_md_(c));
                    return out;
                };
                cluster::Json table = {{"type", "table"}, {"columns", cells(found->grid.front())}, {"rows", cluster::Json::array()}};
                std::size_t hidden = 0; // the rows the frame will not draw: counted, never read
                for (std::size_t r = 1; r < found->grid.size(); ++r) {
                    if (table["rows"].size() < (this->_expanded ? DISPLAY_ROWS_FULL : DISPLAY_ROWS)) table["rows"].push_back(cells(found->grid[r]));
                    else ++hidden;
                }
                for (const char side: found->align)
                    table["align"].push_back(side == 0 ? std::string() : std::string(1, side));
                table["more_rows"] = hidden;
                if (first && head != "  ") lines.push_back({lead(), ftxui::color(this->_theme.text) | mark, "\n"});
                first = false;
                (void)display(table, key + ":" + std::to_string(k));
                k = found->end - 1;
                continue;
            }
            const std::string plain = plain_md_(all[k]);
            const std::string p = cluster::trim(plain);
            if (p.starts_with("#") && p.find_first_not_of('#') != std::string::npos && p[p.find_first_not_of('#')] == ' ') {
                add(cluster::trim(p.substr(p.find_first_not_of('#'))), lead(), "  ", ftxui::color(this->_theme.accent) | ftxui::bold | mark);
            } else if ((p.starts_with("- ") || p.starts_with("* ")) && plain.find_first_not_of(' ') < 8) {
                const std::string indent(2 + plain.find_first_not_of(' '), ' ');
                const std::string lead1 = lead();
                add(p.substr(2), (lead1 != "  " ? lead1 : indent) + "• ", indent + "  ", ftxui::color(this->_theme.text) | mark);
            } else if (p == "---" || p == "***") {
                lines.push_back({lead() + std::string(std::min<std::size_t>(room - 4, 60), '-'), ftxui::color(this->_theme.border), "\n"});
            } else {
                add(plain, lead(), "  ", ftxui::color(this->_theme.text) | mark);
            }
        }
        if (first && head != "  ") add("", head, "  ", ftxui::color(this->_theme.text) | mark);
        if (const std::size_t hidden = hidden_lines_(source); hidden > 0) lines.push_back({"  … " + std::to_string(hidden) + " more lines", ftxui::color(this->_theme.muted) | ftxui::dim, "\n"});
    };
    std::vector<std::pair<std::size_t, std::size_t>> starts;   // the first line of each entry
    std::vector<const Row*> all;    // the rows of the view: the kept ones of the entries, the ones of this frame (in own)
    std::deque<Row> own;
    const std::function<void(Row)> keep = [&](Row row) {
        own.push_back(std::move(row));
        all.push_back(&own.back());
    };
    const std::function<bool(void)> blank = [&]() {return all.empty() || all.back()->text.empty();};
    const std::function<void(void)> gap = [&]() {keep({"", ftxui::nothing, "\n"});};
    if (start > 0 || s.older > 0) { // more above: drawn once the top is reached, else read again from the log of the core
        const std::size_t above = start + s.older;
        const bool asked = cluster::now_ms() - this->_olderAsked[s.spec.id] < 3000;
        keep({"  ↑ " + std::to_string(above) + " older entr" + (above == 1 ? "y" : "ies") + (asked ? " - loading…" : " - scroll up to see them"),
            ftxui::color(this->_theme.muted) | ftxui::italic, "\n"});
    }
    // what every entry is drawn from, besides itself: another one, its rows made again
    const std::hash<std::string> hashed;
    std::uint64_t shared = 14695981039346656037ULL;
    for (const std::uint64_t value: {static_cast<std::uint64_t>(room), static_cast<std::uint64_t>(compact), static_cast<std::uint64_t>(this->_expanded), this->_themeGen,
            static_cast<std::uint64_t>(hashed(s.spec.cwd)), static_cast<std::uint64_t>(hashed(sid)), static_cast<std::uint64_t>(hashed(more)),
            static_cast<std::uint64_t>(config.languageTerminal), static_cast<std::uint64_t>(hashed(config.languageTarget)), static_cast<std::uint64_t>(config.voice.enabled),
            static_cast<std::uint64_t>(cluster::origin_colors().enabled), static_cast<std::uint64_t>(config.pasteLines), static_cast<std::uint64_t>(config.pasteChars),
            static_cast<std::uint64_t>(this->_theme.dark)})
        mix_(shared, value);
    (void)this->sessionNames_();
    mix_(shared, this->_namesStamp);
    for (const std::string& word: this->slashKnown_("/", this->_active))
        mix_(shared, hashed(word));
    const std::int64_t clock = cluster::now_ms();
    for (auto it = this->_rowCache.begin(); it != this->_rowCache.end();) {
        if (it->first != s.spec.id && clock - it->second.used > 120000) it = this->_rowCache.erase(it); // not drawn for long: its memory back
        else ++it;
    }
    TranscriptCache& cache = this->_rowCache[s.spec.id];
    cache.used = clock;
    cache.entries.resize(s.entries.size());
    const bool copying = !this->_copiedBlock.empty() && now_ms_() - this->_copiedAt < 1700;
    const int copiedBlock = copying ? static_cast<int>(std::stoll(this->_copiedBlock)) : -1;
    for (std::size_t i = start; i < frame.visible && i < s.entries.size(); ++i) {
        const cluster::Entry& e = s.entries[i];
        const bool matched = searching && std::find(this->_matches.begin(), this->_matches.end(), i) != this->_matches.end();
        const bool warm = e.origin == "warm" || (e.kind == cluster::EntryKind::User && e.text == KEEP_WARM_PROMPT);
        if (warm && e.kind != cluster::EntryKind::User) continue; // a keep-warm wake-up: one dim line, its answer not drawn
        const std::string resume = !warm && e.kind == cluster::EntryKind::User ? cluster::resume_line(e.text) : std::string();
        // the lines before it (on the view, not kept with it: they depend on the entry before)
        if (warm || !resume.empty()) {
            starts.emplace_back(all.size(), i);
            if (!blank()) gap();
        } else {
            starts.emplace_back(all.size(), i);
            const bool block = e.kind != cluster::EntryKind::ToolResult && e.kind != cluster::EntryKind::User && !(compact && e.kind == cluster::EntryKind::Thinking);
            if (block && !blank()) gap();
            if (e.kind == cluster::EntryKind::User && !all.empty()) gap();
        }
        if (i == hitEntry) hitLine = static_cast<int>(all.size());
        const std::optional<std::string> translated = e.kind != cluster::EntryKind::Assistant || i == frame.typed || !config.languageTerminal ? std::nullopt
            : this->_manager.translator().get(e.text, "answers");
        std::uint64_t stamp = shared;
        for (const std::uint64_t value: {static_cast<std::uint64_t>(hashed(e.text)), static_cast<std::uint64_t>(hashed(e.tool)), static_cast<std::uint64_t>(hashed(e.origin)),
                static_cast<std::uint64_t>(e.kind), static_cast<std::uint64_t>(e.time), static_cast<std::uint64_t>(i),
                static_cast<std::uint64_t>(i == hitEntry ? 2 : matched ? 1 : 0), static_cast<std::uint64_t>(translated ? hashed(*translated) : 0)})
            mix_(stamp, value);
        CachedEntry& kept = cache.entries[i];
        // a file it names may have appeared since: read again, a big one (a card holding its pictures) more rarely, its size read
        const bool recent = i + 20 >= frame.visible && clock - kept.at > 3000 + static_cast<std::int64_t>(e.text.size() / 8);
        const bool copied = copying && std::find(kept.blocks.begin(), kept.blocks.end(), copiedBlock) != kept.blocks.end();
        if (kept.stamp == stamp && !recent && !copied) {
            for (const Row& row: kept.rows)
                all.push_back(&row);
            continue;
        }
        lines.clear();
        const bool animating = this->_animating;
        this->_animating = false;
        const ftxui::Decorator mark = i == hitEntry ? ftxui::inverted : matched ? ftxui::bgcolor(this->_theme.surface) : ftxui::nothing;
        std::string text = i == frame.typed ? e.text.substr(0, frame.typedBytes) : e.text;
        // its sessions by id (s4) or by an old name: "::current-name (s4)", linked below (a prompt with pastes: its marks are bytes of its text, kept)
        if (e.kind == cluster::EntryKind::Assistant || (e.kind == cluster::EntryKind::User && e.tool.empty())) text = cluster::session_names_text(text, this->sessionNames_());
        try { // an entry of an unexpected shape: said in its place, the others drawn
            if (warm) {
                lines.push_back({"  ♨ kept warm", ftxui::color(this->_theme.muted) | ftxui::dim | mark, "\n"});
            } else if (!resume.empty()) {
                // Retry / Continue: one line like a notice, its whole text in the details (Ctrl+O), never a prompt of the user
                add(resume, "", "  ", ftxui::color(this->_theme.muted) | mark);
                if (this->_expanded) add(e.text, "  ", "  ", ftxui::color(this->_theme.muted) | ftxui::dim | mark);
            } else {
            switch (e.kind) {
                case cluster::EntryKind::User:
                    {
                        // coloured by its origin (mcp / task), with its label; the user: the accent, as before
                        ftxui::Color ink = this->_theme.accent;
                        std::string head = "› ";
                        if (cluster::origin_colors().enabled) {
                            const std::string origin = cluster::prompt_origin(e.origin, e.text);
                            const std::string color = cluster::origin_color(origin, this->_theme.dark);
                            if (!color.empty()) ink = hex_(color);
                            if (const std::string label = cluster::origin_label(origin); !label.empty()) head += label + " · ";
                        }
                        // its skills, files, pictures and pastes a little apart: a shade of its colour, the tokens underlined; its pictures and long
                        // pastes as they were in the prompt ([Image #N], [Pasted text #N +L lines]): a click opens one, the mouse on it previews it
                        cluster::SentShown sent = cluster::sent_shown(text, e.tool, this->slashKnown_(text, this->_active), config.pasteLines, config.pasteChars);
                        for (std::size_t p = 0; p < sent.parts.size() && p < 250; ++p)
                            std::fill(sent.marks.begin() + static_cast<std::ptrdiff_t>(sent.parts[p].start), sent.marks.begin() + static_cast<std::ptrdiff_t>(sent.parts[p].end),
                                static_cast<std::uint8_t>(3 + p));
                        const ftxui::Color shade = ftxui::Color::Interpolate(0.35F, ink, this->_theme.text);
                        if (std::find_if(sent.marks.begin(), sent.marks.end(), [](const std::uint8_t m) {return m != 0;}) == sent.marks.end())
                            add(sent.text, head, "  ", ftxui::color(ink) | ftxui::bold | mark);
                        else addMarked(sent.text, head, "  ", ftxui::color(ink) | ftxui::bold | mark, sent.marks, {ftxui::nothing, ftxui::color(shade) | ftxui::underlined,
                            ftxui::color(shade)}, sent.parts);
                    }
                    break;
                case cluster::EntryKind::Assistant:
                    // the translated view ([language]): its translation once known (display only), tagged; Ctrl+K > Original: the originals
                    if (translated) {
                        markdown(cluster::session_names_text(*translated, this->sessionNames_()), "⏺ ", mark, s.spec.id + ":tr" + std::to_string(i));
                        add(cluster::translated_tag(this->_manager.config().languageTarget, this->_manager.translator().engineOf(e.text)) + " · Ctrl+K > Original",
                            "  ", "  ", ftxui::color(this->_theme.muted) | ftxui::dim | mark);
                        break;
                    }
                    markdown(text, "⏺ ", mark, s.spec.id + ":md" + std::to_string(i));
                    break;
                case cluster::EntryKind::Thinking:
                    // like Claude Code: folded, Ctrl+O shows it
                    if (compact) break;
                    if (!this->_expanded) {
                        foldRow("∴ Thinking" + more, ftxui::color(this->_theme.muted) | ftxui::dim | ftxui::italic | mark);
                        break;
                    }
                    foldRow("∴ Thinking…", ftxui::color(this->_theme.muted) | ftxui::italic | mark); // clicked: folded again
                    add(text, "  ", "  ", ftxui::color(this->_theme.muted) | ftxui::dim | ftxui::italic | mark);
                    break;
                case cluster::EntryKind::Tool:
                    if (e.tool == "TodoWrite") {
                        lines.push_back({"⏺ Update Todos", ftxui::color(this->_theme.ok) | ftxui::bold | mark, "\n"});
                        add(text, "  ⎿  ", "     ", ftxui::color(this->_theme.text) | mark);
                    } else {
                        const std::size_t from = lines.size();
                        add(e.tool + "(" + text + ")", "⏺ ", "  ", ftxui::color(this->_theme.ok) | ftxui::bold | mark);
                        linkPaths(from, text);
                    }
                    break;
                case cluster::EntryKind::ToolResult: {
                    // the first lines (Ctrl+O: all)
                    if (compact) break;
                    const std::vector<std::string> parts = lines_(text);
                    const std::size_t keep = this->_expanded ? parts.size() : std::min<std::size_t>(parts.size(), 3);
                    std::string shown;
                    for (std::size_t k = 0; k < keep; ++k)
                        shown += (k ? "\n" : "") + parts[k];
                    const std::size_t from = lines.size();
                    if (cluster::answers_result(shown)) { // the answers of a question: like a prompt sent (its tokens, its ::sessions links)
                        const std::vector<std::uint8_t> marks = cluster::answer_marks(shown, this->slashKnown_(shown, this->_active));
                        addMarked(shown, "  ⎿  ", "     ", ftxui::color(this->_theme.text) | mark, marks,
                            {ftxui::nothing, ftxui::color(this->_theme.accent) | ftxui::underlined, ftxui::color(this->_theme.accent)}, {});
                        linkSessions(from);
                    } else add(cluster::trim(shown).empty() ? "(no output)" : shown, "  ⎿  ", "     ", ftxui::color(this->_theme.muted) | mark);
                    linkPaths(from, shown);
                    if (parts.size() > keep)
                        foldRow("     … +" + std::to_string(parts.size() - keep) + " lines" + more, ftxui::color(this->_theme.muted) | ftxui::dim);
                    break;
                }
                case cluster::EntryKind::System:
                    add(text, "· ", "  ", ftxui::color(this->_theme.muted) | ftxui::dim | mark);
                    break;
                case cluster::EntryKind::Error:
                    add(text, "✗ ", "  ", ftxui::color(this->_theme.error) | mark);
                    break;
                case cluster::EntryKind::Display: {
                    const cluster::Json d = cluster::json_parse(e.text, nullptr, false);
                    // of an unexpected shape (an agent wrote it, it stays in the log): said in its place, never the end of this terminal at each drawing
                    try {
                        if (d.is_object()) display(d, s.spec.id + ":" + std::to_string(e.time) + ":" + std::to_string(i));
                    } catch (const std::exception&) {
                        add("(a display of an unexpected shape)", "· ", "  ", ftxui::color(this->_theme.muted) | ftxui::dim);
                    }
                    break;
                }
            }
            if (e.kind == cluster::EntryKind::User || e.kind == cluster::EntryKind::Assistant) linkSessions(0); // its ::names
            if (e.kind == cluster::EntryKind::Assistant || e.kind == cluster::EntryKind::System || e.kind == cluster::EntryKind::Error
                || e.kind == cluster::EntryKind::Display) linkPaths(0, e.text); // the files and folders it names
            }
        } catch (const std::exception& failure) {
            lines.clear();
            add("(this entry could not be drawn: " + cluster::one_line(failure.what(), 120) + ")", "· ", "  ", ftxui::color(this->_theme.error));
        }
        // kept, except while it moves (audio played, "copied") or a display whose state is not in its text
        const bool moving = this->_animating || (e.kind == cluster::EntryKind::Display
            && (!this->_audioStart.empty() || (config.languageTerminal && e.text.find(".md") != std::string::npos))); // .md: a report translated later
        this->_animating = this->_animating || animating;
        kept.stamp = moving || i == frame.typed ? 0 : stamp;
        kept.at = clock;
        kept.blocks.clear();
        for (const Row& row: lines)
            if (row.code.block >= 0 && (kept.blocks.empty() || kept.blocks.back() != row.code.block)) kept.blocks.push_back(row.code.block);
        kept.rows = std::move(lines);
        lines.clear();
        for (const Row& row: kept.rows)
            all.push_back(&row);
    }
    // the text streamed (typed), the live thinking, the state of the turn (like Claude Code)
    if (!all.empty() && !all.back()->text.empty() && ((frame.typed == static_cast<std::size_t>(-1) && frame.partialBytes > 0) || !s.thinking.empty()
        || s.state == cluster::State::Working))
        gap();
    const std::size_t entriesEnd = all.size();
    lines.clear();
    if (frame.typed == static_cast<std::size_t>(-1) && frame.partialBytes > 0) add(s.partial.substr(0, frame.partialBytes), "⏺ ", "  ", ftxui::color(this->_theme.text));
    const std::size_t partialRows = lines.size();
    const std::size_t liveStart = all.size() + partialRows; // the live block (the thinking, the turn going on, the prompts queued): at the bottom of the view
    if (!s.thinking.empty() && !compact) {
        if (this->_expanded) {
            add(s.thinking, "∴ ", "  ", ftxui::color(this->_theme.muted) | ftxui::dim | ftxui::italic);
        } else {
            const std::vector<std::string> thought = lines_(cluster::trim(s.thinking));
            lines.push_back({"∴ " + cluster::one_line(thought.back(), room - 4), ftxui::color(this->_theme.muted) | ftxui::dim | ftxui::italic, "\n"});
        }
    }
    if (s.state == cluster::State::Working) {
        static const std::vector<std::string> spinner = {"·", "✢", "✳", "✶", "✻", "✽", "✻", "✶", "✳", "✢"};
        const std::int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        std::int64_t since = 0;
        for (auto it = s.entries.rbegin(); it != s.entries.rend() && since == 0; ++it)
            if (it->kind == cluster::EntryKind::User) since = it->time;
        // its step (thinking, writing, a tool written, the tools running, the model awaited), the tokens as they come
        const cluster::Json turn = cluster::turn_state(s);
        const std::string tokens = turn.value("tokens", std::string());
        const std::string expand = config.keys.contains("expand") ? config.keys.at("expand") : std::string("Ctrl+O");
        lines.push_back({spinner[static_cast<std::size_t>(ms / 120) % spinner.size()] + " " + turn.value("verb", std::string()) + "… "
            + cluster::took(turn.value("step_ms", 0LL)) + "  (turn " + cluster::took(turn.value("turn_ms", since > 0 ? (cluster::now() - since) * 1000 : 0LL))
            + (tokens.empty() ? "" : " · ↓ " + tokens) + " · " + config.keys.at("interrupt") + " to interrupt" + (this->_expanded ? "" : " · " + expand + " details") + ")"
            + (s.queued > 0 ? "  " + std::to_string(s.queued) + " queued" : std::string()), ftxui::color(this->_theme.accent), "\n"});
        if (!turn.value("detail", std::string()).empty()) // what it waits on (its context, the error retried, the thinking estimated)
            lines.push_back({"  ⎿ " + cluster::one_line(turn.value("detail", std::string()), room - 22)
                + (cluster::resumable(s) == "retry" ? " · " + config.keys.at("resume") + " retry now" : std::string()), ftxui::color(this->_theme.muted), "\n"});
        // the tools running: their input, how long
        const cluster::Json& tools = turn["tools"];
        const std::size_t most = this->_expanded ? 20 : 4;
        for (std::size_t k = 0; k < tools.size() && k < most; ++k) {
            const std::string head = "  ⎿ " + tools[k].value("name", std::string()) + "  ";
            const std::string age = "  " + cluster::took(tools[k].value("ms", 0LL));
            const std::size_t left = room > width_(head) + width_(age) + 4 ? room - width_(head) - width_(age) : 10;
            lines.push_back({head + cluster::one_line(tools[k].value("summary", std::string()), left) + age, ftxui::color(this->_theme.muted), "\n"});
        }
        if (tools.size() > most) lines.push_back({"  ⎿ … " + std::to_string(tools.size() - most) + " more", ftxui::color(this->_theme.muted) | ftxui::dim, "\n"});
        if (this->_expanded) {
            // the rounds of the turn: one request to the model a line (its wait, its thinking, the tools it called)
            for (const cluster::Json& round: turn["rounds"]) {
                lines.push_back({"  │ " + cluster::one_line(round.value("text", std::string()), room - 6), round.value("current", false)
                    ? ftxui::color(this->_theme.accent) : ftxui::color(this->_theme.muted) | ftxui::dim, "\n"});
                // what it does (its thinking in a line, like Claude Desktop), what it did; a picture read or made: a click opens it
                if (const std::string about = round.value("about", std::string()); !about.empty())
                    lines.push_back({"  │    ✻ " + cluster::one_line(about, room - 9), ftxui::color(this->_theme.text), "\n"});
                if (const std::string did = round.value("did", std::string()); !did.empty())
                    lines.push_back({"  │    ↳ " + cluster::one_line(did, room - 9), ftxui::color(this->_theme.muted) | ftxui::dim, "\n"});
                for (const cluster::Json& picture: cluster::json_field(round, "pictures", cluster::Json::array())) {
                    const std::string path = picture.get<std::string>();
                    lines.push_back({"  │    📷 " + cluster::one_line(cluster::short_path(path), room - 28) + "  (a click: open)", ftxui::color(this->_theme.accent), "\n"});
                    lines.back().hits.emplace_back(0, 100000, [this, path]() {this->openPicture_(path);});
                }
            }
            if (turn.value("hidden_thinking", false))
                lines.push_back({"  (the text of its thinking is not sent by the model: its tokens only)", ftxui::color(this->_theme.muted) | ftxui::dim, "\n"});
        }
        this->_spinning = true;
    }
    for (std::size_t q = 0; q < s.queue.size(); ++q) {
        // the first one: clicked (or F8), sent now; given to claude already: taken at its next step
        const bool given = static_cast<int>(q) < s.queueGiven;
        const std::string from = q < s.queueFrom.size() ? s.queueFrom[q] : std::string(); // not yours: never back to the prompt line
        const std::string now = given ? (compact ? "" : "  (given to claude: taken at its next step)") : compact ? (from.empty() ? "" : "  (" + from + ")")
            : "  (" + (q == 0 ? config.keys.at("send_next") + " / a click" : std::string("a click")) + ": send it now · " + (from.empty() ? "Esc: edit" : from) + ")";
        Row row{std::string(given ? "↳ given: " : "⧗ queued: ") + cluster::one_line(s.queue[q], static_cast<std::size_t>(std::max(10, width - 60))) + now,
            ftxui::color(given ? this->_theme.muted : this->_theme.warn), "\n"};
        if (q == 0) row.hits.emplace_back(0, std::max(10, width), [this]() {(void)this->shortcut_("send_next");});
        else if (!given) row.hits.emplace_back(0, std::max(10, width), [this, q]() {this->sendQueued_(static_cast<int>(q));});
        lines.push_back(row);
    }
    for (Row& row: lines)
        keep(std::move(row));
    lines.clear();
    // a transcript shorter than its view: blank rows above the live block, pinned just above the prompt instead of under the last entry
    if (all.size() > liveStart && static_cast<int>(all.size()) < height) {
        own.push_back({"", ftxui::nothing, "\n"});
        all.insert(all.begin() + static_cast<std::ptrdiff_t>(liveStart), static_cast<std::size_t>(height) - all.size(), &own.back());
    }

    int& scroll = this->_scroll[s.spec.id];
    Anchor& anchor = this->_anchors[s.spec.id];
    const int total = static_cast<int>(all.size());
    {
        // entries put back in front (older loaded) or dropped from it (the memory budget): the anchor moves with its entry
        const auto seen = this->_olderSeen.find(s.spec.id);
        if (seen != this->_olderSeen.end() && seen->second != s.older && anchor.valid && anchor.entry != std::string::npos) {
            const long moved = static_cast<long>(anchor.entry) + static_cast<long>(seen->second) - static_cast<long>(s.older);
            if (moved < 0) anchor.valid = false;
            else anchor.entry = static_cast<std::size_t>(moved);
        }
        if (seen != this->_olderSeen.end() && seen->second > s.older) this->_olderAsked[s.spec.id] = 0; // loaded: asked again at the top
        this->_olderSeen[s.spec.id] = s.older;
    }
    if (hitLine >= 0) {
        scroll = std::max(0, total - hitLine - height / 2);
        anchor.valid = false;
    } else if (anchor.valid && scroll > 0 && scroll == anchor.scroll) {
        // scrolled up and not moved by the user: the first line shown stays on its entry (text added below, an entry above that grew or folded)
        int top = -1;
        if (anchor.entry == std::string::npos) {
            top = static_cast<int>(entriesEnd) + anchor.offset;
        } else {
            const auto found = std::find_if(starts.begin(), starts.end(), [&](const std::pair<std::size_t, std::size_t>& p) {return p.second == anchor.entry;});
            if (found != starts.end()) {
                const std::size_t next = std::next(found) != starts.end() ? std::next(found)->first : entriesEnd;
                top = static_cast<int>(std::min(found->first + static_cast<std::size_t>(anchor.offset), std::max(found->first, next) - (next > found->first ? 1 : 0)));
            }
        }
        if (top >= 0) {
            const int before = scroll;
            scroll = std::max(0, total - top - height);
            anchor.fresh += std::max(0, scroll - before); // the lines added below the view
        }
    }
    scroll = std::clamp(scroll, 0, std::max(0, total - height));
    // its top reached, or a transcript too short to fill its view (its older entries not in memory): more drawn, or more read from the
    // log, never a screen almost empty until it is scrolled
    if (((scroll > 0 && total > height && scroll == total - height) || total <= height) && !searching) {
        if (start > 0) {
            window += 300;
        } else if (s.older > 0 && cluster::now_ms() - this->_olderAsked[s.spec.id] >= 3000) {
            this->_olderAsked[s.spec.id] = cluster::now_ms();
            window += 300;
            cluster::guarded([manager = &this->_manager, id = s.spec.id]() {
                try {
                    (void)manager->loadOlder(id, 300);
                } catch (const std::exception&) {} // the core gone: asked again at the top
            }).detach();
        }
    }
    if (scroll == 0) {
        anchor = Anchor{}; // at the end: followed again
    } else {
        const std::size_t top = static_cast<std::size_t>(std::max(0, total - scroll - height));
        const auto owned = std::upper_bound(starts.begin(), starts.end(), std::make_pair(top, std::numeric_limits<std::size_t>::max()));
        anchor.valid = true;
        anchor.scroll = scroll;
        if (top >= entriesEnd || owned == starts.begin()) {
            anchor.entry = std::string::npos;
            anchor.offset = static_cast<int>(top) - static_cast<int>(std::min(top, entriesEnd));
        } else {
            anchor.entry = std::prev(owned)->second;
            anchor.offset = static_cast<int>(top - std::prev(owned)->first);
        }
    }
    const int end = total - scroll;
    this->_transcriptLines = all.size();
    const int begin = std::max(0, end - height);
    View& view = this->_views[s.spec.id];
    view.lines.clear();
    view.joins.clear();
    view.code.clear();
    view.hits.clear();
    view.links.clear();
    // the mouse selection of this transcript: from (xa, ya) to (xb, yb), cells
    const bool selecting = this->_selection && this->_selection->session == s.spec.id;
    const Selection sel = selecting ? *this->_selection : Selection{};
    const bool forward = sel.y0 < sel.y1 || (sel.y0 == sel.y1 && sel.x0 <= sel.x1);
    view.entries.clear();
    const int ya = forward ? sel.y0 : sel.y1;
    const int xa = forward ? sel.x0 : sel.x1;
    const int yb = forward ? sel.y1 : sel.y0;
    const int xb = forward ? sel.x1 : sel.x0;
    ftxui::Elements shown;
    const bool flash = now_ms_() - this->_pressAt < 300;
    if (flash) this->_animating = true; // drawn again when the flash ends
    for (int k = begin; k < end; ++k) {
        const Row& row = *all[static_cast<std::size_t>(k)];
        const int y = k - begin;
        view.lines.push_back(row.text);
        view.joins.push_back(row.join);
        view.code.push_back(row.code);
        view.hits.push_back(row.hits);
        for (const auto &[at, label]: row.links)
            view.links.emplace_back(y, at, label);
        // a clickable part under the mouse: lit like a button; just clicked: flashed
        const bool pressed = flash && this->_pressView == s.spec.id && this->_pressY == y;
        const bool hovered = this->_hitView == s.spec.id && this->_hitY == y;
        if (hovered) {
            for (const auto &[at, path]: row.pictures)
                if (at == this->_hitFrom) {
                    hoverPicture = path;
                    hoverY = y;
                }
            for (const auto &[at, label, pasted]: row.pastes)
                if (at == this->_hitFrom) {
                    hoverLabel = label;
                    hoverText = pasted;
                    hoverY = y;
                }
            for (const auto &[at, name]: row.cards)
                if (at == this->_hitFrom)
                    if (const std::optional<cluster::SessionCard> card = this->sessionCard_(name)) {
                        hoverLabel = "::" + name + (card->closed ? " · closed: a click, then another, restores it " : " · a click: show it ");
                        hoverText = cluster::session_card_text(*card);
                        hoverY = y;
                        hoverCard = true;
                    }
        }
        const Hit* lit = nullptr;
        const auto owned = std::upper_bound(starts.begin(), starts.end(), std::make_pair(static_cast<std::size_t>(k), std::numeric_limits<std::size_t>::max()));
        view.entries.push_back(static_cast<std::size_t>(k) >= entriesEnd || owned == starts.begin() ? std::string::npos : std::prev(owned)->second);
        for (const Hit& hit: row.hits)
            if (std::get<0>(hit) == (pressed ? this->_pressFrom : this->_hitFrom) && (pressed || hovered)) lit = &hit;
        if (row.code.button) {
            // the copy button: a soft pill (the accent on the surface), filled with the accent under the mouse, inverted when pressed, green once copied
            const bool copied = this->_copiedBlock == std::to_string(row.code.block) && now_ms_() - this->_copiedAt < 1500;
            ftxui::Decorator plate = copied ? ftxui::color(this->_theme.okInk) | ftxui::bgcolor(this->_theme.ok) | ftxui::bold
                : ftxui::color(this->_theme.accent) | ftxui::bgcolor(this->_theme.surface);
            if (lit && pressed) plate = ftxui::color(this->_theme.accent) | ftxui::bgcolor(this->_theme.bg) | ftxui::bold;
            else if (lit && !copied) plate = ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.accent) | ftxui::bold;
            const std::size_t x0 = byte_at_(row.text, row.code.from);
            const std::size_t x1 = byte_at_(row.text, row.code.to);
            shown.push_back(ftxui::hbox({ftxui::text(row.text.substr(0, x0)) | row.style, ftxui::text(row.text.substr(x0, x1 - x0)) | plate,
                ftxui::text(row.text.substr(x1)) | row.style}));
            continue;
        }
        if (row.code.text && selecting && y >= ya && y <= yb && !(ya == yb && xa == xb)) {
            // a line of code: only its text cells are lit (not the box, not the padding)
            const int a = std::max(row.code.from, y == ya ? xa : 0);
            const int b = std::min(row.code.to, y == yb ? xb + 1 : row.code.to);
            ftxui::Elements parts;
            int column = 0;
            for (const cluster::Cell& c: row.cells) {
                const ftxui::Decorator style = (c.hasFg ? ftxui::color(ftxui::Color::RGB((c.fg >> 16) & 255, (c.fg >> 8) & 255, c.fg & 255)) : ftxui::nothing)
                    | (c.hasBg ? ftxui::bgcolor(ftxui::Color::RGB((c.bg >> 16) & 255, (c.bg >> 8) & 255, c.bg & 255)) : ftxui::nothing);
                const int size = static_cast<int>(width_(c.text));
                const std::size_t p0 = byte_at_(c.text, std::clamp(a - column, 0, size));
                const std::size_t p1 = std::max(p0, byte_at_(c.text, std::clamp(b - column, 0, size)));
                if (p0 > 0) parts.push_back(ftxui::text(c.text.substr(0, p0)) | style);
                if (p1 > p0) parts.push_back(ftxui::text(c.text.substr(p0, p1 - p0)) | style | ftxui::inverted);
                if (p1 < c.text.size()) parts.push_back(ftxui::text(c.text.substr(p1)) | style);
                column += size;
            }
            shown.push_back(ftxui::hbox(std::move(parts)));
            continue;
        }
        if (lit && !selecting) {
            // its runs (colours of the cells, or the style of the line) cut at the cells of the part
            std::vector<std::pair<std::string, ftxui::Decorator>> runs;
            if (row.cells.empty()) runs.emplace_back(row.text, row.style);
            for (const cluster::Cell& c: row.cells)
                runs.emplace_back(c.text, (c.hasFg ? ftxui::color(ftxui::Color::RGB((c.fg >> 16) & 255, (c.fg >> 8) & 255, c.fg & 255)) : ftxui::nothing)
                    | (c.hasBg ? ftxui::bgcolor(ftxui::Color::RGB((c.bg >> 16) & 255, (c.bg >> 8) & 255, c.bg & 255)) : ftxui::nothing));
            const int rowWidth = static_cast<int>(width_(row.text));
            const int a = std::get<0>(*lit);
            const int b = std::min(std::get<1>(*lit), rowWidth - 1);
            const ftxui::Decorator mark = pressed ? ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.accent) | ftxui::bold
                : ftxui::bgcolor(this->_theme.border) | ftxui::bold;
            ftxui::Elements parts;
            int column = 0;
            for (const auto &[part, style]: runs) {
                const int size = static_cast<int>(width_(part));
                const int from = std::clamp(a - column, 0, size);
                const int to = std::clamp(b + 1 - column, 0, size);
                const std::size_t x0 = byte_at_(part, from);
                const std::size_t x1 = byte_at_(part, to);
                if (x0 > 0) parts.push_back(ftxui::text(part.substr(0, x0)) | style);
                if (x1 > x0) parts.push_back(ftxui::text(part.substr(x0, x1 - x0)) | style | mark);
                if (x1 < part.size()) parts.push_back(ftxui::text(part.substr(x1)) | style);
                column += size;
            }
            shown.push_back(ftxui::hbox(std::move(parts)));
            continue;
        }
        if (!row.cells.empty()) { // a line of a picture, a table: its colors; its links (a name in a cell) underlined over them
            ftxui::Elements runs;
            std::size_t at = 0; // the bytes of the row before this cell (its text: the cells one after the other)
            for (const cluster::Cell& c: row.cells) {
                const ftxui::Decorator style = (c.hasFg ? ftxui::color(ftxui::Color::RGB((c.fg >> 16) & 255, (c.fg >> 8) & 255, c.fg & 255)) : ftxui::nothing)
                    | (c.hasBg ? ftxui::bgcolor(ftxui::Color::RGB((c.bg >> 16) & 255, (c.bg >> 8) & 255, c.bg & 255)) : ftxui::nothing);
                std::size_t done = 0;
                for (const auto &[start, to, look]: row.spans) {
                    if (to <= at + done || start >= at + c.text.size()) continue;
                    const std::size_t a = std::max(start, at + done) - at;
                    const std::size_t b = std::min(to, at + c.text.size()) - at;
                    if (a > done) runs.push_back(ftxui::text(c.text.substr(done, a - done)) | style);
                    runs.push_back(ftxui::text(c.text.substr(a, b - a)) | look | style);
                    done = b;
                }
                if (done < c.text.size()) runs.push_back(ftxui::text(c.text.substr(done)) | style);
                at += c.text.size();
            }
            shown.push_back(ftxui::hbox(std::move(runs)));
            continue;
        }
        if ((!selecting || y < ya || y > yb || (ya == yb && xa == xb)) && !row.spans.empty()) {
            ftxui::Elements parts;
            std::size_t at = 0;
            for (const auto &[start, to, look]: row.spans) {
                if (to <= at || start >= row.text.size()) continue; // a span over one drawn already (a name linked twice): never drawn twice
                const std::size_t from = std::max(start, at);
                if (from > at) parts.push_back(ftxui::text(row.text.substr(at, from - at)) | row.style);
                parts.push_back(ftxui::text(row.text.substr(from, std::min(to, row.text.size()) - from)) | look | row.style); // the inner colour wins: the mark first
                at = std::min(to, row.text.size());
            }
            if (at < row.text.size()) parts.push_back(ftxui::text(row.text.substr(at)) | row.style);
            shown.push_back(ftxui::hbox(std::move(parts)));
            continue;
        }
        if (!selecting || y < ya || y > yb || (ya == yb && xa == xb)) {
            shown.push_back(ftxui::text(row.text) | row.style);
            continue;
        }
        const std::size_t from = y == ya ? byte_at_(row.text, xa) : 0;
        const std::size_t to = std::max(from, y == yb ? byte_at_(row.text, xb + 1) : row.text.size());
        shown.push_back(ftxui::hbox({ftxui::text(row.text.substr(0, from)) | row.style, ftxui::text(row.text.substr(from, to - from)) | row.style | ftxui::inverted,
            ftxui::text(row.text.substr(to)) | row.style}));
    }
    if (scroll > 0) {
        // the bottom edge: what is below, and new output that came while scrolled up; a click (or Shift+PageDown) jumps to the end
        const std::string endKey = config.keys.contains("transcript_bottom") ? config.keys.at("transcript_bottom") : std::string("Shift+PageDown");
        const std::string cue = anchor.fresh > 0 ? "↓ " + std::to_string(anchor.fresh) + " new line(s) · " + std::to_string(scroll) + " below (click / " + endKey + ": end)"
            : "↓ " + std::to_string(scroll) + " more line(s) (click / " + endKey + ": end)";
        const bool lit = anchor.fresh > 0;
        shown.push_back(ftxui::text(cue) | ftxui::color(this->_theme.accent) | (lit ? ftxui::bold : ftxui::dim));
        view.lines.push_back(cue);
        view.joins.push_back("\n");
        view.code.emplace_back();
        view.hits.push_back({Hit(0, 100000, [this, id = s.spec.id]() {this->_scroll[id] = 0;})});
        view.entries.push_back(std::string::npos);
    }
    ftxui::Element body = ftxui::vbox(std::move(shown)) | ftxui::yflex | ftxui::reflect(view.box);
    if (!hoverLabel.empty()) {
        // a paste of a prompt sent, the mouse on its label: its first lines in a corner of the transcript (away from the mouse)
        const int inner = std::clamp(width / 2, 24, 90);
        const std::vector<std::string> wrapped = wrap_(hoverText, static_cast<std::size_t>(inner));
        const std::size_t room = static_cast<std::size_t>(std::clamp(height / 2, 4, 24));
        ftxui::Elements card;
        for (std::size_t k = 0; k < wrapped.size() && k < room; ++k)
            card.push_back(ftxui::text(" " + wrapped[k] + " ") | ftxui::color(this->_theme.text));
        if (wrapped.size() > room) card.push_back(ftxui::text(" … " + std::to_string(wrapped.size() - room) + " more line(s) ") | ftxui::color(this->_theme.muted) | ftxui::dim);
        card.push_back(ftxui::text(" " + hoverLabel + (hoverCard ? std::string() : " · a click: the whole text ")) | ftxui::color(this->_theme.muted));
        ftxui::Element framed = ftxui::vbox(std::move(card)) | ftxui::borderStyled(ftxui::ROUNDED, this->_theme.border) | ftxui::bgcolor(this->_theme.bg)
        | ftxui::clear_under; // the transcript behind it cleared (else its text shows after the short lines)
        const bool low = hoverY < height / 2;
        return ftxui::dbox({body, ftxui::vbox({low ? ftxui::filler() : ftxui::emptyElement(), ftxui::hbox({ftxui::filler(), framed}),
            low ? ftxui::emptyElement() : ftxui::filler()})});
    }
    if (hoverPicture.empty()) return body;
    // a picture named in a line, the mouse on it: its preview in a corner of the transcript (away from the mouse)
    const Preview& image = preview_(hoverPicture, std::clamp(width / 2, 20, 80), std::clamp(height / 2, 6, 24), config.imagePreview == "chafa");
    ftxui::Elements card = preview_rows_(image);
    if (card.empty()) card.push_back(ftxui::text(" (no preview: chafa or magick needed) ") | ftxui::color(this->_theme.muted));
    card.push_back(ftxui::text(" " + cluster::one_line(std::filesystem::path(hoverPicture).filename().string(), 60) + " · a click: open ") | ftxui::color(this->_theme.muted));
    ftxui::Element framed = ftxui::vbox(std::move(card)) | ftxui::borderStyled(ftxui::ROUNDED, this->_theme.border) | ftxui::bgcolor(this->_theme.bg)
        | ftxui::clear_under; // the transcript behind it cleared (else its text shows after the short lines)
    const bool low = hoverY < height / 2; // the mouse in the upper half: the preview at the bottom
    return ftxui::dbox({body, ftxui::vbox({low ? ftxui::filler() : ftxui::emptyElement(), ftxui::hbox({ftxui::filler(), framed}),
        low ? ftxui::emptyElement() : ftxui::filler()})});
}
