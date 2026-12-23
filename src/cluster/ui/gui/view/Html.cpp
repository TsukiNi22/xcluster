/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Html.cpp

File Description:
##  Window front-end: the HTML of what the views show (bars, tables, previews, paths)
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

QString cluster::gui_ui::bars_html_(const std::string& text, const cluster::Style& st)
{
    // a text of a popup holding a bar (/context, /usage), escaped: a gauge (█ filled, ░ the rest) coloured by the percent after it - ok, warn past
    // 60%, error past 85% -, a share (■ / □) in the accent
    static const std::array<std::string, 4> glyphs = {"█", "░", "■", "□"};
    const std::function<int(std::size_t)> glyph = [&text](const std::size_t at) {
        for (std::size_t g = 0; g < glyphs.size(); ++g)
            if (text.compare(at, glyphs[g].size(), glyphs[g]) == 0) return static_cast<int>(g);
        return -1;
    };
    std::size_t from = std::string::npos;
    for (std::size_t at = 0; at < text.size() && from == std::string::npos; ++at)
        if (glyph(at) >= 0) from = at;
    if (from == std::string::npos) return QString::fromStdString(text).toHtmlEscaped();
    std::string filled;
    std::string rest;
    bool share = false;
    std::size_t to = from;
    for (int g = glyph(to); g >= 0; g = glyph(to)) {
        share = share || g >= 2;
        (g % 2 == 0 ? filled : rest) += glyphs[static_cast<std::size_t>(g)];
        to += glyphs[static_cast<std::size_t>(g)].size();
    }
    const std::size_t digit = text.find_first_of("0123456789", to);
    const int percent = digit != std::string::npos && digit <= to + 2 ? std::atoi(text.c_str() + digit) : 0;
    const std::string fill = share ? st.accent : percent >= 85 ? st.error : percent >= 60 ? st.warn : st.ok;
    return QString::fromStdString(text.substr(0, from)).toHtmlEscaped() + "<span style=\"color:" + q_(fill) + "\">" + q_(filled) + "</span><span style=\"color:"
        + q_(st.border) + "\">" + q_(rest) + "</span>" + QString::fromStdString(text.substr(to)).toHtmlEscaped();
}

QString cluster::gui_ui::table_html_(const std::vector<std::vector<std::string>>& grid, const bool header, const cluster::Style& st, const bool keys,
    const std::size_t foot)
{
    // a table of the window: bordered in the colour of the borders, its header on the surface in the accent, a column of numbers to the right;
    // keys: its first column in the muted colour (a table of "name | value"); foot: its rows from there (a total) on the surface, in bold
    const std::vector<bool> numeric = cluster::numeric_columns(grid, header);
    QString html = "<table cellspacing=\"0\" cellpadding=\"5\" border=\"1\" style=\"border-collapse:collapse; border-style:solid; border-color:" + q_(st.border) + ";\">";
    for (std::size_t r = 0; r < grid.size(); ++r) {
        const bool head = header && r == 0;
        html += "<tr>";
        for (std::size_t c = 0; c < numeric.size(); ++c) {
            const QString text = head ? QString::fromStdString(c < grid[r].size() ? grid[r][c] : std::string()).toHtmlEscaped()
                : bars_html_(c < grid[r].size() ? grid[r][c] : std::string(), st); // a gauge, a share: coloured
            const QString align = numeric[c] ? "right" : "left";
            if (head) html += "<th align=\"" + align + "\" bgcolor=\"" + q_(st.surface) + "\" style=\"color:" + q_(st.accent) + "\">" + text + "</th>";
            else if (r >= foot) html += "<td align=\"" + align + "\" bgcolor=\"" + q_(st.surface) + "\" style=\"font-weight:700\">" + text + "</td>";
            else if (keys && c == 0) html += "<td style=\"color:" + q_(st.muted) + "; font-weight:600\">" + text + "</td>";
            else html += "<td align=\"" + align + "\"" + (c == 0 && header ? QString(" style=\"font-weight:600\"") : QString()) + ">" + text + "</td>";
        }
        html += "</tr>";
    }
    return html + "</table>";
}

QString cluster::gui_ui::info_html_(const std::string& text, const cluster::Style& st)
{
    // an information of a popup (/info, /usage, /jobs, /tokens...): # titles, tables (|...|, a rule under a header row; without one: name | value),
    // > notes, - bullets, "key: value" lines (the key coloured), ``` blocks; the rest as it is (its spaces kept when it lines things up)
    const std::function<QString(const std::string&)> escape = [](const std::string& s) {return QString::fromStdString(s).toHtmlEscaped();};
    const std::vector<std::string> lines = cluster::split(text, '\n');
    QString html = "<div style=\"color:" + q_(st.text) + "\">";
    bool fenced = false;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string line = lines[i];
        const std::string trimmed = cluster::trim(line);
        if (trimmed.starts_with("```")) {
            fenced = !fenced;
            continue;
        }
        if (fenced) {
            html += "<div style=\"white-space:pre;font-family:monospace;background:" + q_(st.surface) + "\">&nbsp;" + escape(line) + "</div>";
            continue;
        }
        if (trimmed.starts_with("|")) {
            std::vector<std::vector<std::string>> grid;
            bool header = false;
            std::size_t foot = std::string::npos; // a rule after the body: the rows under it (a total)
            for (; i < lines.size() && cluster::trim(lines[i]).starts_with("|"); ++i) {
                const std::vector<std::string> cells = cluster::table_cells(lines[i]);
                if (!cells.empty() && std::all_of(cells.begin(), cells.end(), [](const std::string& c) {return !c.empty() && c.find_first_not_of("-: ") == std::string::npos;})) {
                    if (grid.size() == 1) header = true;
                    else if (grid.size() > 1) foot = grid.size();
                    continue;
                }
                grid.push_back(cells);
            }
            --i;
            html += "<p>" + table_html_(grid, header, st, !header, foot) + "</p>";
            continue;
        }
        const std::size_t hashes = trimmed.find_first_not_of('#');
        if (hashes != std::string::npos && hashes > 0 && hashes <= 4 && trimmed[hashes] == ' ') {
            html += QString(hashes == 1 ? "<h3" : "<h4") + " style=\"color:" + q_(st.accent) + "\">" + escape(cluster::trim(trimmed.substr(hashes))) + (hashes == 1 ? "</h3>" : "</h4>");
            continue;
        }
        if (trimmed.starts_with(">")) {
            html += "<p style=\"color:" + q_(st.muted) + "; font-style:italic\">" + escape(cluster::trim(trimmed.substr(1))) + "</p>";
            continue;
        }
        if (trimmed.starts_with("- ") || trimmed.starts_with("* ")) {
            html += "<div><span style=\"color:" + q_(st.accent) + "\">&bull;</span> " + escape(trimmed.substr(2)) + "</div>";
            continue;
        }
        if (trimmed.empty()) {
            if (!html.endsWith("<div>&nbsp;</div>") && !html.endsWith("\">")) html += "<div>&nbsp;</div>"; // never two blank rows in a row, none first
            continue;
        }
        const std::size_t colon = line.find(": ");
        const std::string key = colon == std::string::npos ? std::string() : line.substr(0, colon);
        if (!key.empty() && key.size() <= 28 && key.find_first_not_of(' ') == 0 && key.find("://") == std::string::npos) {
            html += "<div><b style=\"color:" + q_(st.muted) + "\">" + escape(key) + ":</b> " + bars_html_(line.substr(colon + 2), st) + "</div>";
            continue;
        }
        if (line.starts_with("  ") || line.find("   ") != std::string::npos) html += "<div style=\"white-space:pre;font-family:monospace\">" + escape(line) + "</div>";
        else html += "<div>" + escape(line) + "</div>";
    }
    return html + "</div>";
}

QString cluster::gui_ui::preview_html_(const std::string& source, const cluster::Style& st, const std::string& cwd)
{
    // the preview of an option of a question: markdown (headings, bullets, tables, fenced code, a diff in green / red), a picture (a path, ![](path)),
    // a display block ({"type": "image" | "table" | "chart"}), a mock-up in a fixed font
    const std::string text = cluster::trim(source);
    const std::function<QString(const std::string&)> escape = [](const std::string& s) {return QString::fromStdString(s).toHtmlEscaped();};
    const std::function<bool(const std::string&)> isPicture = [](const std::string& raw) {
        const std::filesystem::path path = cluster::expand_home(cluster::trim(raw));
        std::error_code error;
        std::string extension = path.extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
        static const std::set<std::string> kinds = {".png", ".jpg", ".jpeg", ".gif", ".webp", ".bmp", ".svg"};
        return kinds.contains(extension) && std::filesystem::is_regular_file(path, error);
    };
    const std::function<QString(const std::string&)> picture = [&](const std::string& raw) {
        return "<p><img src=\"" + QString::fromStdString(cluster::expand_home(cluster::trim(raw)).string()).toHtmlEscaped() + "\" width=\"420\"></p>";
    };
    const cluster::Json block = text.starts_with("{") ? cluster::json_parse(text, nullptr, false) : cluster::Json();
    if (block.is_object() && block.contains("type")) {
        const std::string type = block.value("type", std::string());
        if (type == "image" && isPicture(block.value("path", std::string()))) return picture(block.value("path", std::string()));
        if (type == "table" && block.contains("rows") && block["rows"].is_array()) {
            std::vector<std::vector<std::string>> grid;
            const bool header = block.contains("columns") && block["columns"].is_array();
            const std::function<void(const cluster::Json&)> add = [&grid](const cluster::Json& row) {
                grid.emplace_back();
                if (row.is_array())
                    for (const cluster::Json& c: row)
                        grid.back().push_back(c.is_string() ? c.get<std::string>() : c.dump());
            };
            if (header) add(block["columns"]);
            for (const cluster::Json& r: block["rows"])
                add(r);
            return table_html_(grid, header, st);
        }
        if (type == "chart" && block.contains("series") && block["series"].is_array() && !block["series"].empty()) {
            const cluster::Json values = block["series"][0].value("values", cluster::Json::array());
            const cluster::Json labels = block.value("labels", cluster::Json::array());
            double biggest = 0.0;
            for (const cluster::Json& v: values) biggest = std::max(biggest, v.is_number() ? v.get<double>() : 0.0);
            QString html = block.contains("title") ? "<p><b>" + escape(block.value("title", std::string())) + "</b></p>" : QString();
            html += "<table cellspacing=\"2\">";
            for (std::size_t i = 0; i < values.size(); ++i) {
                const double v = values[i].is_number() ? values[i].get<double>() : 0.0;
                const int bar = biggest > 0 ? static_cast<int>(cluster::between(v, 0.0, biggest) * 260) : 0;
                html += "<tr><td>" + escape(i < labels.size() && labels[i].is_string() ? labels[i].get<std::string>() : std::to_string(i + 1)) + "</td><td><table cellspacing=\"0\"><tr><td width=\""
                    + QString::number(std::max(1, bar)) + "\" bgcolor=\"" + q_(st.accent) + "\">&nbsp;</td></tr></table></td><td>" + QString::number(v) + "</td></tr>";
            }
            return html + "</table>";
        }
    }
    const std::vector<std::string> lines = cluster::split(text, '\n');
    std::size_t counted = 0;
    std::size_t signs = 0;
    for (const std::string& line: lines) {
        if (cluster::trim(line).empty()) continue;
        ++counted;
        signs += (line.starts_with("+") || line.starts_with("-") || line.starts_with("@@") || line.starts_with("diff ") || line.starts_with(" ")) && !line.starts_with("- ") ? 1 : 0;
    }
    const bool wholeDiff = counted >= 2 && signs * 10 >= counted * 8 && text.find("```") == std::string::npos;
    const std::function<QString(const std::string&)> diffLine = [&](const std::string& line) {
        QString style = "color:" + q_(st.text);
        if (line.starts_with("+++") || line.starts_with("---") || line.starts_with("diff ")) style = "color:" + q_(st.muted) + ";font-weight:bold";
        else if (line.starts_with("@@")) style = "color:" + q_(st.accent);
        else if (line.starts_with("+")) style = "color:" + q_(st.ok) + ";background:rgba(60,200,100,0.14)";
        else if (line.starts_with("-")) style = "color:" + q_(st.error) + ";background:rgba(230,70,80,0.16)";
        return "<div style=\"white-space:pre;font-family:monospace;" + style + "\">" + escape(line.empty() ? " " : line) + "</div>";
    };
    QString html;
    bool fenced = false;
    std::string language;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        if (line.starts_with("```")) {
            fenced = !fenced;
            language = fenced ? cluster::trim(line.substr(3)) : std::string();
            continue;
        }
        if (wholeDiff || (fenced && (language == "diff" || language == "patch"))) {
            html += diffLine(line);
        } else if (fenced) {
            html += "<div style=\"white-space:pre;font-family:monospace;background:" + q_(st.surface) + ";\">&nbsp;" + escape(line) + "</div>";
        } else if (line.starts_with("![") && line.find("](") != std::string::npos && isPicture(line.substr(line.find("](") + 2, line.rfind(')') - line.find("](") - 2))) {
            html += picture(line.substr(line.find("](") + 2, line.rfind(')') - line.find("](") - 2));
        } else if (isPicture(line)) {
            html += picture(line);
        } else if (line.starts_with("|")) { // a table: its consecutive lines, the separator dropped
            std::vector<std::vector<std::string>> grid;
            for (; i < lines.size() && lines[i].starts_with("|"); ++i) {
                const std::vector<std::string> cells = cluster::table_cells(lines[i]); // an empty cell kept: the columns stay in place
                const bool separator = !cells.empty() && std::all_of(cells.begin(), cells.end(), [](const std::string& c) {return !c.empty() && c.find_first_not_of("-: ") == std::string::npos;});
                if (!separator) grid.push_back(cells);
            }
            --i;
            html += table_html_(grid, true, st);
        } else if (line.starts_with("#")) {
            html += "<p><b style=\"color:" + q_(st.accent) + "\">" + paths_html_(cluster::trim(line.substr(line.find_first_not_of('#'))), cwd) + "</b></p>";
        } else if (line.starts_with("- ") || line.starts_with("* ")) {
            html += "<div>&bull; " + paths_html_(line.substr(2), cwd) + "</div>";
        } else if (cluster::trim(line).empty()) {
            html += "<div>&nbsp;</div>";
        } else if (line.starts_with("    ") || line.starts_with("\t") || line.find("  ") != std::string::npos) {
            html += "<div style=\"white-space:pre;font-family:monospace\">" + escape(line) + "</div>"; // a mock-up: its spaces kept
        } else {
            html += "<div>" + paths_html_(line, cwd) + "</div>";
        }
    }
    return html;
}

QString cluster::gui_ui::paths_html_(const std::string& text, const std::string& cwd, const std::vector<std::string>& folders)
{
    // a text escaped, the files and folders it names that exist: links (cluster-path:<line>:<path>, opened by the desktop)
    QString out;
    std::size_t at = 0;
    for (const cluster::PathLink& link: cluster::path_links(text, cwd, folders)) {
        if (link.start < at) continue;
        out += esc_(text.substr(at, link.start - at)) + "<a href=\"cluster-path:" + q_(cluster::url_encode(std::to_string(link.line) + ":" + link.path)) + "\">"
            + esc_(link.label) + "</a>";
        at = link.end;
    }
    return out + esc_(text.substr(at));
}

std::string cluster::gui_ui::path_target_(const QUrl& url)
{
    // cluster-path:<line>:<path>: the path (its line dropped)
    const std::string target = QUrl::fromPercentEncoding(url.path().toUtf8()).toStdString();
    const std::size_t colon = target.find(':');
    return colon == std::string::npos ? target : target.substr(colon + 1);
}

QString cluster::gui_ui::breakable_(const QString& text)
{
    // a long word (a path, an address, a hash) given places to break (zero width spaces) in its text, never inside a tag or an entity:
    // a label wrapped on its width never pushes the popup wider than the window
    QString out;
    int run = 0;
    bool tag = false;
    bool entity = false;
    for (const QChar c: text) {
        if (c == '<') tag = true;
        if (c == '&' && !tag) entity = true;
        if (!tag && !entity && !c.isSpace()) {
            if (run >= 16) {
                out += QChar(0x200B);
                run = 0;
            }
            ++run;
        } else if (c.isSpace()) run = 0;
        out += c;
        if (c == '>') tag = false;
        if (c == ';') entity = false;
    }
    return out;
}

QString cluster::gui_ui::engine_html_(const std::string& help)
{
    // the help of an engine: its name in bold, its links clickable
    std::string html;
    for (const std::string& line: cluster::split(help, '\n')) {
        const std::string text = std::regex_replace(esc_(line).toStdString(), std::regex(R"((https?://[^\s<]+))"), "<a href=\"$1\">$1</a>");
        html += html.empty() ? "<b>" + text + "</b>" : "<br>" + text;
    }
    return QString::fromStdString("<small>" + html + "</small>");
}
