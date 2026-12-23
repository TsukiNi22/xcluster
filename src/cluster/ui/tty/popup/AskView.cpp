/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file AskView.cpp

File Description:
##  Terminal front-end: the preview of an option, its links
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/app/TtyUi.hpp"

ftxui::Element cluster::tty_ui::TtyUi::askScrolled_(ftxui::Elements rows, const int maxRows)
{
    // the rows of a preview within maxRows, scrolled (Ctrl+↑ / ↓, the wheel over it): a mark of the lines above and of the ones below
    const int total = static_cast<int>(rows.size());
    if (total <= maxRows) {
        this->_askPreviewScroll = 0;
        this->_askPreviewMore = 0;
        return ftxui::vbox(std::move(rows));
    }
    const int room = std::max(2, maxRows - 2);
    this->_askPreviewScroll = std::clamp(this->_askPreviewScroll, 0, total - room);
    const int first = this->_askPreviewScroll;
    const int below = total - first - room;
    ftxui::Elements out;
    if (first > 0) out.push_back(ftxui::text("▲ " + std::to_string(first) + " line(s) above (Ctrl+↑)") | ftxui::color(this->_theme.muted) | ftxui::dim);
    for (int i = first; i < first + room; ++i)
        out.push_back(std::move(rows[static_cast<std::size_t>(i)]));
    if (below > 0) out.push_back(ftxui::text("… " + std::to_string(below) + " more line(s) (Ctrl+↓ or the wheel)") | ftxui::color(this->_theme.muted) | ftxui::dim);
    this->_askPreviewMore = below;
    return ftxui::vbox(std::move(out));
}

bool cluster::tty_ui::TtyUi::onLink_(void) const
{
    // the click being given is on a link of a text (an option clicked there: the link opened, the option not chosen)
    return std::any_of(this->_clicks.begin(), this->_clicks.end(), [this](const Click& c) {return c.link && c.box.Contain(this->_clickMouse.x, this->_clickMouse.y);});
}

void cluster::tty_ui::TtyUi::openPath_(const cluster::PathLink& link)
{
    // a file or a folder a text names: a text in the editor (at its line), the rest by the desktop; never started (a script, a launcher)
    if (const std::string why = this->programRefused_(); !why.empty()) {
        this->status_(cluster::short_path(link.path) + " · " + why, true);
        return;
    }
    std::error_code error;
    if (!std::filesystem::exists(link.path, error)) this->status_("gone: " + cluster::short_path(link.path), true);
    else if (cluster::path_open(link.path) == cluster::PathOpen::Editor) {
        this->editorRun_(cluster::path_editor(this->editorCommand_(), link));
        this->status_("closed: " + cluster::short_path(link.path));
    } else this->status_(cluster::path_desktop(link.path, this->_manager.config().imageViewer));
}

std::vector<cluster::tty_ui::TtyUi::LinkShown> cluster::tty_ui::TtyUi::linksShown_(void) const
{
    // the links on the screen: those of the question popup when it is open, else of the transcript shown, from the top
    std::vector<LinkShown> out;
    if (this->_mode == Mode::Question) {
        for (std::size_t i = 0; i < this->_clicks.size(); ++i) {
            const Click& c = this->_clicks[i];
            if (c.link && c.layer == 1 && c.act && c.box.x_max >= c.box.x_min && c.box.x_min >= 0) out.push_back({static_cast<int>(i), "", 0, 0, c.label});
        }
        return out;
    }
    const std::map<std::string, View>::const_iterator view = this->_views.find(this->_active);
    if (view == this->_views.end()) return out;
    for (const auto &[y, from, label]: view->second.links)
        out.push_back({-1, view->first, y, from, label});
    return out;
}

void cluster::tty_ui::TtyUi::linkLight_(const LinkShown& link)
{
    // lit as under the mouse
    this->_hover = link.click;
    this->_hitView = link.view;
    this->_hitY = link.click >= 0 ? -1 : link.y;
    this->_hitFrom = link.from;
}

bool cluster::tty_ui::TtyUi::linkKey_(const ftxui::Event& event, const std::string& key)
{
    // the key of the links: the next one shown lit, its target told; Enter opens it, Esc leaves; any other key: as usual
    if (this->_mode != Mode::Normal && this->_mode != Mode::Question) {
        this->_linkAt = -1;
        return false;
    }
    const bool next = cluster::key_action(this->_manager.config(), key) == "links";
    if (!next && this->_linkAt < 0) return false;
    const std::vector<LinkShown> links = this->linksShown_();
    if (next) {
        if (links.empty()) {
            this->_linkAt = -1;
            this->status_("no link shown");
            return true;
        }
        // from the bottom of a transcript (the newest first), from the top of a popup
        const int count = static_cast<int>(links.size());
        const bool popup = this->_mode == Mode::Question;
        this->_linkAt = this->_linkAt < 0 || this->_linkAt >= count ? (popup ? 0 : count - 1) : (this->_linkAt + (popup ? 1 : count - 1)) % count;
        const LinkShown& link = links[static_cast<std::size_t>(this->_linkAt)];
        this->linkLight_(link);
        this->status_("link " + std::to_string(popup ? this->_linkAt + 1 : count - this->_linkAt) + "/" + std::to_string(count) + ": " + link.label
            + " · Enter open · " + this->firstKey_("links") + " next · Esc");
        return true;
    }
    const int at = this->_linkAt;
    this->_linkAt = -1;
    this->_hover = -1;
    this->_hitView.clear();
    this->_hitY = -1;
    if (event == ftxui::Event::Escape) {
        this->status_("");
        return true;
    }
    if (event != ftxui::Event::Return || at >= static_cast<int>(links.size())) return false;
    const LinkShown& link = links[static_cast<std::size_t>(at)];
    if (link.click >= 0) {
        const std::function<bool(void)> act = this->_clicks[static_cast<std::size_t>(link.click)].act;
        (void)act();
        return true;
    }
    const View& view = this->_views[link.view];
    if (static_cast<std::size_t>(link.y) >= view.hits.size()) return true;
    for (const auto &[from, to, act]: view.hits[static_cast<std::size_t>(link.y)])
        if (from == link.from) {
            const std::function<void(void)> run = act;
            run();
            break;
        }
    return true;
}

void cluster::tty_ui::TtyUi::openUrl_(const std::string& url)
{
    // a link of a question clicked: the browser of the desktop (the terminal page: its address told, nothing started on the computer)
    if (this->_webTty) {
        this->status_("link: " + url);
        return;
    }
    cluster::detach({"xdg-open", url});
    this->status_("opened " + url);
}

ftxui::Elements cluster::tty_ui::TtyUi::askPreviewRows_(const std::string& source, const int width, const int maxRows)
{
    // the preview of an option of a question (Claude Desktop): markdown with its code blocks, tables and diffs, an image (a path or ![](path)), a
    // display block ({"type": "image" | "table" | "chart", ...}), a plain mock-up; the colours of the theme. Every row: askPreview_ shows a part
    const Theme& t = this->_theme;
    ftxui::Elements out;
    const std::function<void(ftxui::Element)> add = [&out](ftxui::Element element) {out.push_back(std::move(element));};
    const std::set<std::string> pictures = {".png", ".jpg", ".jpeg", ".gif", ".webp", ".bmp", ".svg"};
    const std::function<bool(const std::string&)> image = [&](const std::string& raw) {
        const std::filesystem::path path = cluster::expand_home(cluster::trim(raw));
        std::error_code error;
        std::string extension = path.extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
        if (!pictures.contains(extension) || !std::filesystem::is_regular_file(path, error)) return false;
        const bool chafa = this->_manager.config().imagePreview == "chafa";
        const int cols = std::clamp(width - 2, 12, 100);
        const int rows = std::clamp(maxRows - 1, 6, 22);
        const Preview& shown = chafa ? preview_(path.string(), cols, rows, true) : preview_(path.string(), cols, rows, false);
        if (!shown.cells.empty()) {
            for (const std::vector<Cell>& cells: shown.cells) {
                ftxui::Elements parts;
                for (const Cell& cell: cells) {
                    ftxui::Element part = ftxui::text(cell.glyph);
                    if (cell.fg) part = part | ftxui::color(*cell.fg);
                    if (cell.bg) part = part | ftxui::bgcolor(*cell.bg);
                    parts.push_back(part);
                }
                add(ftxui::hbox(std::move(parts)));
            }
        } else if (shown.width > 0) {
            for (int y = 0; y + 1 < shown.height + 1; y += 2) {
                ftxui::Elements parts;
                for (int x = 0; x < shown.width; ++x) {
                    const std::size_t top = static_cast<std::size_t>((y * shown.width + x) * 3);
                    const std::size_t bottom = static_cast<std::size_t>((std::min(y + 1, shown.height - 1) * shown.width + x) * 3);
                    parts.push_back(ftxui::text("▀") | ftxui::color(ftxui::Color::RGB(shown.rgb[top], shown.rgb[top + 1], shown.rgb[top + 2]))
                        | ftxui::bgcolor(ftxui::Color::RGB(shown.rgb[bottom], shown.rgb[bottom + 1], shown.rgb[bottom + 2])));
                }
                add(ftxui::hbox(std::move(parts)));
            }
        } else {
            add(ftxui::text("(no preview of " + path.filename().string() + ": chafa or magick needed)") | ftxui::color(t.muted) | ftxui::dim);
        }
        return true;
    };
    const std::string text = cluster::trim(source);
    const cluster::Json block = text.starts_with("{") ? cluster::json_parse(text, nullptr, false) : cluster::Json();
    if (block.is_object() && block.contains("type")) {
        const std::string type = block.value("type", std::string());
        if (type == "image" && image(block.value("path", std::string()))) return out;
        if (type == "table" && block.contains("rows") && block["rows"].is_array()) { // a table: its columns padded to the widest cell
            std::vector<std::vector<std::string>> grid;
            if (block.contains("columns") && block["columns"].is_array()) {
                std::vector<std::string> head;
                for (const cluster::Json& c: block["columns"]) head.push_back(c.is_string() ? c.get<std::string>() : c.dump());
                grid.push_back(head);
            }
            for (const cluster::Json& r: block["rows"]) {
                std::vector<std::string> cells;
                if (r.is_array()) for (const cluster::Json& c: r) cells.push_back(c.is_string() ? c.get<std::string>() : c.dump());
                grid.push_back(cells);
            }
            for (ftxui::Element& row: this->tableRows_(grid, block.contains("columns"), width))
                add(std::move(row));
            return out;
        }
        if (type == "chart" && block.contains("series") && block["series"].is_array() && !block["series"].empty() && block["series"][0].is_object()) { // bars of the first series
            const cluster::Json& values = block["series"][0].value("values", cluster::Json::array());
            const cluster::Json labels = block.value("labels", cluster::Json::array());
            double biggest = 0.0;
            for (const cluster::Json& v: values) biggest = std::max(biggest, v.is_number() ? v.get<double>() : 0.0);
            if (block.contains("title")) add(ftxui::text(block.value("title", std::string())) | ftxui::bold | ftxui::color(t.accent));
            for (std::size_t i = 0; i < values.size(); ++i) {
                const double v = values[i].is_number() ? values[i].get<double>() : 0.0;
                const int bar = biggest > 0 ? static_cast<int>(std::round(cluster::between(v, 0.0, biggest) * std::max(6, width - 22))) : 0;
                const std::string label = i < labels.size() && labels[i].is_string() ? labels[i].get<std::string>() : std::to_string(i + 1);
                add(ftxui::hbox({ftxui::text(label.substr(0, 10) + std::string(11 - std::min<std::size_t>(10, width_(label)), ' ')) | ftxui::color(t.muted),
                    ftxui::text(std::string(static_cast<std::size_t>(std::max(0, bar)), '#')) | ftxui::color(t.accent), ftxui::text(" " + cluster::human_tokens(static_cast<std::int64_t>(v)))}));
            }
            return out;
        }
    }
    // markdown: fenced blocks (diff coloured, the others in the code colours), tables, headings, bullets, pictures, text wrapped
    std::vector<std::string> lines;
    std::vector<ftxui::Element> tables; // the rows of the tables, built apart: a line "\x02<n>" stands for the row n
    {
        // the markdown tables (consecutive | lines): every cell kept (an empty one too: the columns stay in place), the
        // separator row dropped (it marks the first row as the header), fitted to the width
        std::vector<std::string> raw;
        {
            std::istringstream stream(text);
            for (std::string line; std::getline(stream, line);)
                raw.push_back(line.ends_with("\r") ? line.substr(0, line.size() - 1) : line);
        }
        bool fence = false;
        for (std::size_t i = 0; i < raw.size();) {
            const std::string row = cluster::trim(raw[i]);
            if (row.starts_with("```")) fence = !fence;
            if (fence || !row.starts_with("|")) {
                lines.push_back(raw[i++]);
                continue;
            }
            std::vector<std::vector<std::string>> grid;
            bool header = false;
            for (; i < raw.size() && cluster::trim(raw[i]).starts_with("|"); ++i) {
                std::vector<std::string> cells = cluster::table_cells(raw[i]);
                const bool separator = std::all_of(cells.begin(), cells.end(), [](const std::string& c) {return !c.empty() && c.find_first_not_of("-: ") == std::string::npos;});
                if (separator) {
                    header = header || grid.size() == 1;
                    continue;
                }
                for (std::string& c: cells) // the bold / code marks of a cell: its text alone
                    for (const char* mark: {"**", "`"})
                        for (std::size_t at = c.find(mark); at != std::string::npos; at = c.find(mark, at))
                            c.erase(at, std::string(mark).size());
                grid.push_back(cells);
            }
            for (ftxui::Element& built: this->tableRows_(grid, header, width)) {
                lines.push_back("\x02" + std::to_string(tables.size()));
                tables.push_back(std::move(built));
            }
        }
    }
    std::size_t signs = 0; // a whole text of + / - lines: a diff
    std::size_t counted = 0;
    for (const std::string& line: lines) {
        if (cluster::trim(line).empty()) continue;
        ++counted;
        signs += (line.starts_with("+") || line.starts_with("-") || line.starts_with("@@") || line.starts_with("diff ") || line.starts_with(" ")) && !line.starts_with("- ") ? 1 : 0;
    }
    const bool wholeDiff = counted >= 2 && signs * 10 >= counted * 8 && text.find("```") == std::string::npos;
    const std::function<ftxui::Element(const std::string&)> diffLine = [&t](const std::string& line) {
        if (line.starts_with("+++") || line.starts_with("---") || line.starts_with("diff ") || line.starts_with("index ")) return ftxui::text(line) | ftxui::bold | ftxui::color(t.muted);
        if (line.starts_with("@@")) return ftxui::text(line) | ftxui::color(t.accent);
        if (line.starts_with("+")) return ftxui::text(line) | ftxui::color(t.ok) | ftxui::bgcolor(ftxui::Color::RGB(0x14, 0x2b, 0x1d));
        if (line.starts_with("-")) return ftxui::text(line) | ftxui::color(t.error) | ftxui::bgcolor(ftxui::Color::RGB(0x33, 0x18, 0x1d));
        return ftxui::text(line) | ftxui::color(t.text);
    };
    // a text that names a file, a folder or a link: drawn as the texts of the question (clicked, the key of the links); any other: as it is
    const std::function<bool(const std::string&, const std::string&, ftxui::Decorator)> linked = [&](const std::string& text_, const std::string& head, const ftxui::Decorator look) {
        if (cluster::path_links(text_, this->_linkCwd).empty() && text_.find("](") == std::string::npos && text_.find("://") == std::string::npos) return false;
        for (ftxui::Element& row: this->mdRows_(text_, std::max(10, width), look, head, std::string(static_cast<std::size_t>(width_(head)), ' ')))
            add(std::move(row));
        return true;
    };
    bool fenced = false;
    std::string language;
    bool comment = false;
    for (const std::string& raw: lines) {
        const std::string line = raw;
        if (line.starts_with("```")) {
            fenced = !fenced;
            language = fenced ? cluster::trim(line.substr(3)) : std::string();
            comment = false;
            continue;
        }
        if (wholeDiff || (fenced && (language == "diff" || language == "patch"))) {
            add(diffLine(line));
        } else if (fenced) {
            ftxui::Elements parts = {ftxui::text(" ")};
            for (const cluster::Cell& cell: highlight_(line, language, this->_code, comment)) {
                ftxui::Element part = ftxui::text(cell.text);
                if (cell.hasFg) part = part | ftxui::color(ftxui::Color::RGB((cell.fg >> 16) & 0xff, (cell.fg >> 8) & 0xff, cell.fg & 0xff));
                parts.push_back(part);
            }
            add(ftxui::hbox(std::move(parts)) | ftxui::bgcolor(t.surface));
        } else if (line.starts_with("![") && line.find("](") != std::string::npos && image(line.substr(line.find("](") + 2, line.rfind(')') - line.find("](") - 2))) {
            continue;
        } else if (image(line)) {
            continue;
        } else if (line.starts_with("\x02")) {
            add(tables[static_cast<std::size_t>(std::stoul(line.substr(1)))]); // a row of a table
        } else if (line.starts_with("#") && line.find_first_not_of('#') != std::string::npos) { // a line of # only: ordinary text
            const std::string title = cluster::trim(line.substr(line.find_first_not_of('#')));
            if (!linked(title, "", ftxui::bold | ftxui::color(t.accent))) add(ftxui::text(title) | ftxui::bold | ftxui::color(t.accent));
        } else if (line.starts_with("- ") || line.starts_with("* ")) {
            if (linked(line.substr(2), "• ", ftxui::color(t.text))) continue;
            std::vector<std::string> wrapped = wrap_(line.substr(2), static_cast<std::size_t>(std::max(10, width - 2)));
            for (std::size_t k = 0; k < wrapped.size(); ++k)
                add(ftxui::text((k == 0 ? "• " : "  ") + wrapped[k]) | ftxui::color(t.text));
        } else if (cluster::trim(line).empty()) {
            add(ftxui::text(""));
        } else if (line.starts_with("    ") || line.starts_with("\t") || line.find("  ") != std::string::npos) {
            add(ftxui::text(line) | ftxui::color(t.text)); // a mock-up: its spaces kept
        } else if (!linked(line, "", ftxui::color(t.text))) {
            for (const std::string& part: wrap_(line, static_cast<std::size_t>(std::max(10, width))))
                add(ftxui::text(part) | ftxui::color(t.text));
        }
    }
    return out;
}
