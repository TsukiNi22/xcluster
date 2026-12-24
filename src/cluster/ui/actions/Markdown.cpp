/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Markdown.cpp

File Description:
##  Actions of the front-ends: markdown read into blocks, spans, HTML
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/actions/ActionsShared.hpp"
#include "cluster/session/External.hpp"
#include "cluster/usage/TokenStats.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/session/Context.hpp"      // cluster::context_cap, context_text
#include "cluster/desktop/Machine.hpp"
#include "cluster/app/StartMenu.hpp"
#include "cluster/tools/Plugins.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/usage/Stats.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/base/Match.hpp"
#include "cluster/base/Paths.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/ui/Vision.hpp"
#include "cluster/base/Cron.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/web/Web.hpp"
#include <filesystem>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cctype>
#include <chrono>
#include <ctime>
#include <regex>
#include <mutex>
#include <set>

_cold std::string cluster::source_color(const std::string& source)
{
    // the same in the browser (web.html, sourceColor): keep both in step
    static const std::vector<std::string> palette = {"#c2703d", "#5b8def", "#b062d0", "#d0a23a", "#3aa6b9", "#d05a7a"};
    if (source == "local") return "#4c9f70";
    if (source == "built-in") return "#7d8594";
    std::uint32_t hash = 0;
    for (const char c: source)
        hash = hash * 31 + static_cast<unsigned char>(c);
    return palette[hash % palette.size()];
}

namespace {

    // the next place of a mark from a place, each mark searched once over the line (a line of marks never closed: never read again for each)
    class MarkFinder {
        private:
            const std::string& _line;
            std::map<std::string, std::size_t> _found;

        public:
            explicit MarkFinder(const std::string& line): _line(line) {}
            _nodiscard std::size_t find(const std::string& mark, const std::size_t from)
            {
                auto known = this->_found.find(mark);
                if (known != this->_found.end() && (known->second == std::string::npos || known->second >= from)) return known->second;
                const std::size_t at = this->_line.find(mark, from);
                this->_found[mark] = at;
                return at;
            }
    };

} // namespace

_cold static bool md_word_(const char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80;
}

_cold std::vector<cluster::MdSpan> cluster::md_spans(const std::string& line, const std::string& cwd)
{
    std::vector<cluster::MdSpan> out;
    std::string text;
    const std::function<void(cluster::MdSpanKind, const std::string&, const std::string&)> push = [&out, &text](const cluster::MdSpanKind kind, const std::string& shown,
        const std::string& target) {
        if (!text.empty()) out.push_back({cluster::MdSpanKind::Text, std::exchange(text, std::string()), ""});
        out.push_back({kind, shown, target});
    };
    const std::vector<cluster::SessionRef> refs = cluster::session_refs(line);
    const std::vector<cluster::PathLink> paths = cwd.empty() ? std::vector<cluster::PathLink>() : cluster::path_links(line, cwd);
    std::size_t ref = 0;
    std::size_t path = 0;
    MarkFinder marks(line);
    for (std::size_t i = 0; i < line.size();) {
        while (ref < refs.size() && refs[ref].start < i)
            ++ref;
        while (path < paths.size() && paths[path].start < i)
            ++path;
        const char c = line[i];
        if (path < paths.size() && paths[path].start == i) { // a file, a folder: its whole (the marks of Markdown in a name: __init__.py)
            push(cluster::MdSpanKind::Path, paths[path].label, cluster::actions_detail::path_target_(paths[path]));
            i = paths[path].end;
            continue;
        }
        if (c == '`') { // code: nothing else read inside; a path alone in it: its link
            const std::size_t end = marks.find("`", i + 1);
            if (end != std::string::npos && end > i + 1) {
                const std::string code = line.substr(i + 1, end - i - 1);
                const std::optional<cluster::PathLink> link = cwd.empty() ? std::nullopt : cluster::path_link(code, cwd);
                push(link ? cluster::MdSpanKind::Path : cluster::MdSpanKind::Code, code, link ? cluster::actions_detail::path_target_(*link) : "");
                i = end + 1;
                continue;
            }
        } else if (c == '[') { // [text](http...): a text without [ ], an address without spaces
            const std::size_t mid = marks.find("](", i + 1);
            if (mid != std::string::npos && line.find_first_of("[]", i + 1) == mid) {
                const std::size_t close = line.find(')', mid + 2);
                const std::string url = close == std::string::npos ? std::string() : line.substr(mid + 2, close - mid - 2);
                if ((url.starts_with("http://") || url.starts_with("https://")) && url.find_first_of(" \t\"'<>") == std::string::npos && mid > i + 1) {
                    push(cluster::MdSpanKind::Link, line.substr(i + 1, mid - i - 1), url);
                    i = close + 1;
                    continue;
                }
            }
        } else if ((c == 'h') && (line.compare(i, 7, "http://") == 0 || line.compare(i, 8, "https://") == 0) && (i == 0 || !md_word_(line[i - 1]))) { // a bare address
            std::size_t end = line.find_first_of(" \t<>\"'", i);
            if (end == std::string::npos) end = line.size();
            while (end > i && std::string(".,;:!?)]").find(line[end - 1]) != std::string::npos) // the end of a sentence, a bracket around it
                --end;
            push(cluster::MdSpanKind::Link, line.substr(i, end - i), line.substr(i, end - i));
            i = end;
            continue;
        } else if (c == ':' && ref < refs.size() && refs[ref].start == i) {
            push(cluster::MdSpanKind::Session, line.substr(i, refs[ref].end - i), refs[ref].name);
            i = refs[ref].end;
            continue;
        } else if ((c == '*' || c == '_') && i + 1 < line.size() && line[i + 1] == c) { // **bold**, __bold__ (not inside a word: snake__case)
            const std::string mark(2, c);
            const std::size_t end = marks.find(mark, i + 2);
            const bool open = c == '*' || i == 0 || !md_word_(line[i - 1]);
            if (open && end != std::string::npos && end > i + 2 && line[i + 2] != ' ' && line[end - 1] != ' ') {
                push(cluster::MdSpanKind::Bold, line.substr(i + 2, end - i - 2), "");
                i = end + 2;
                continue;
            }
        } else if (c == '*' || c == '_') { // *italic*, _italic_ (not a * between spaces: a product; not inside a word for _)
            const std::size_t end = marks.find(std::string(1, c), i + 1);
            const bool open = i + 1 < line.size() && line[i + 1] != ' ' && (c == '*' || i == 0 || !md_word_(line[i - 1]));
            const bool closed = end != std::string::npos && end > i + 1 && line[end - 1] != ' ' && (c == '*' || end + 1 >= line.size() || !md_word_(line[end + 1]));
            if (open && closed && line[end - 1] != c) {
                push(cluster::MdSpanKind::Italic, line.substr(i + 1, end - i - 1), "");
                i = end + 1;
                continue;
            }
        }
        text += c;
        ++i;
    }
    if (!text.empty()) out.push_back({cluster::MdSpanKind::Text, text, ""});
    return out;
}

_cold std::vector<cluster::MdBlock> cluster::md_blocks(const std::string& text, const std::size_t maxRows, const std::string& cwd)
{
    // the lines as they are (split() trims them and drops the empty ones: the indent of a bullet and the blank lines count here)
    std::vector<std::string> lines;
    std::istringstream stream(text);
    for (std::string line; std::getline(stream, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    std::vector<cluster::MdBlock> out;
    for (std::size_t k = 0; k < lines.size(); ++k) {
        const std::string trimmed = cluster::trim(lines[k]);
        cluster::MdBlock block;
        if (trimmed.starts_with("```")) {
            block.kind = cluster::MdBlockKind::Code;
            block.language = cluster::trim(trimmed.substr(3));
            std::size_t j = k + 1;
            for (; j < lines.size() && !cluster::trim(lines[j]).starts_with("```"); ++j)
                block.lines.push_back(lines[j]);
            k = j;
        } else if (const std::optional<cluster::Table> table = trimmed.find('|') == std::string::npos ? std::nullopt : cluster::table_at(lines, k);
            table && table->header) {
            block.kind = cluster::MdBlockKind::Table;
            block.align = table->align;
            for (std::size_t r = 0; r < table->grid.size(); ++r) {
                if (block.rows.size() > maxRows) {
                    ++block.more;
                    continue;
                }
                block.rows.emplace_back();
                for (const std::string& cell: table->grid[r])
                    block.rows.back().push_back(cluster::md_spans(cell, cwd));
            }
            k = table->end - 1;
        } else if (trimmed.starts_with("#") && trimmed.find_first_not_of('#') != std::string::npos && trimmed.find_first_not_of('#') <= 6
            && trimmed[trimmed.find_first_not_of('#')] == ' ') {
            block.kind = cluster::MdBlockKind::Heading;
            block.spans = cluster::md_spans(cluster::trim(trimmed.substr(trimmed.find_first_not_of('#'))), cwd);
        } else if (trimmed.size() >= 3 && (trimmed.find_first_not_of('-') == std::string::npos || trimmed.find_first_not_of('*') == std::string::npos
            || trimmed.find_first_not_of('_') == std::string::npos)) {
            block.kind = cluster::MdBlockKind::Rule;
        } else {
            const std::size_t indent = lines[k].find_first_not_of(' ');
            std::size_t digits = 0;
            while (digits < trimmed.size() && digits < 4 && std::isdigit(static_cast<unsigned char>(trimmed[digits])))
                ++digits;
            if (trimmed.size() > 2 && (trimmed[0] == '-' || trimmed[0] == '*' || trimmed[0] == '+') && trimmed[1] == ' ') {
                block.kind = cluster::MdBlockKind::Bullet;
                block.marker = "•";
                block.spans = cluster::md_spans(cluster::trim(trimmed.substr(2)), cwd);
            } else if (digits > 0 && digits + 1 < trimmed.size() && (trimmed[digits] == '.' || trimmed[digits] == ')') && trimmed[digits + 1] == ' ') {
                block.kind = cluster::MdBlockKind::Bullet;
                block.marker = trimmed.substr(0, digits) + ".";
                block.spans = cluster::md_spans(cluster::trim(trimmed.substr(digits + 2)), cwd);
            } else {
                block.spans = cluster::md_spans(trimmed, cwd);
            }
            if (block.kind == cluster::MdBlockKind::Bullet) block.depth = std::min(4, static_cast<int>(indent == std::string::npos ? 0 : indent / 2));
            // blank lines: one at most, none at the start or the end
            if (block.kind == cluster::MdBlockKind::Paragraph && block.spans.empty()
                && (out.empty() || (out.back().kind == cluster::MdBlockKind::Paragraph && out.back().spans.empty()))) continue;
        }
        out.push_back(std::move(block));
    }
    while (!out.empty() && out.back().kind == cluster::MdBlockKind::Paragraph && out.back().spans.empty())
        out.pop_back();
    return out;
}

_cold std::string cluster::md_plain(const std::vector<cluster::MdSpan>& spans)
{
    std::string out;
    for (const cluster::MdSpan& span: spans)
        out += span.text;
    return out;
}

_cold std::string cluster::md_html(const std::string& text, const std::set<std::string>& sessions, const std::string& codeInk, const std::string& codeBg,
    const std::string& linkInk, const std::string& cwd)
{
    const std::function<std::string(const std::string&)> escape = [](const std::string& raw) {
        std::string out;
        for (const char c: raw)
            out += c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '"' ? "&quot;" : std::string(1, c);
        return out;
    };
    const std::string linkStyle = linkInk.empty() ? std::string() : " style=\"color:" + linkInk + "\"";
    const std::string codeStyle = codeInk.empty() && codeBg.empty() ? std::string()
        : " style=\"" + (codeInk.empty() ? std::string() : "color:" + codeInk + ";") + (codeBg.empty() ? std::string() : "background-color:" + codeBg + ";") + "\"";
    const std::function<std::string(const std::vector<cluster::MdSpan>&)> inline_ = [&](const std::vector<cluster::MdSpan>& spans) {
        std::string out;
        for (const cluster::MdSpan& span: spans)
            switch (span.kind) {
                case cluster::MdSpanKind::Bold: out += "<b>" + escape(span.text) + "</b>"; break;
                case cluster::MdSpanKind::Italic: out += "<i>" + escape(span.text) + "</i>"; break;
                case cluster::MdSpanKind::Code: out += "<code" + codeStyle + ">" + escape(span.text) + "</code>"; break;
                case cluster::MdSpanKind::Link: out += "<a href=\"" + escape(span.target) + "\"" + linkStyle + ">" + escape(span.text) + "</a>"; break;
                case cluster::MdSpanKind::Path: out += "<a href=\"cluster-path:" + escape(cluster::url_encode(span.target)) + "\"" + linkStyle + ">" + escape(span.text) + "</a>"; break;
                case cluster::MdSpanKind::Session:
                    out += sessions.contains(cluster::lower(span.target)) ? "<a href=\"cluster-session:" + escape(span.target) + "\"" + linkStyle + ">" + escape(span.text) + "</a>"
                        : escape(span.text);
                    break;
                default: out += escape(span.text); break;
            }
        return out;
    };
    std::string html;
    for (const cluster::MdBlock& block: cluster::md_blocks(text, 12, cwd))
        switch (block.kind) {
            case cluster::MdBlockKind::Heading: html += "<b>" + inline_(block.spans) + "</b><br>"; break;
            case cluster::MdBlockKind::Bullet:
                for (int d = 0; d < block.depth; ++d)
                    html += "&nbsp;&nbsp;&nbsp;&nbsp;"; // an item one level in (spaces: collapsed by the HTML)
                html += escape(block.marker) + " " + inline_(block.spans) + "<br>";
                break;
            case cluster::MdBlockKind::Rule: html += "<hr>"; break;
            case cluster::MdBlockKind::Code: {
                std::string body;
                for (const std::string& line: block.lines)
                    body += (body.empty() ? "" : "\n") + escape(line);
                html += "<pre" + codeStyle + ">" + body + "</pre>";
                break;
            }
            case cluster::MdBlockKind::Table: {
                html += "<table border=\"1\" cellspacing=\"0\" cellpadding=\"3\">";
                for (std::size_t r = 0; r < block.rows.size(); ++r) {
                    html += "<tr>";
                    for (std::size_t c = 0; c < block.rows[r].size(); ++c) {
                        const char side = c < block.align.size() ? block.align[c] : 0;
                        const std::string at = side == 'r' ? " align=\"right\"" : side == 'c' ? " align=\"center\"" : side == 'l' ? " align=\"left\"" : "";
                        std::string cell = inline_(block.rows[r][c]);
                        for (std::size_t line = cell.find('\n'); line != std::string::npos; line = cell.find('\n', line))
                            cell.replace(line, 1, "<br>");
                        html += (r == 0 ? "<th" : "<td") + at + ">" + cell + (r == 0 ? "</th>" : "</td>");
                    }
                    html += "</tr>";
                }
                html += "</table>";
                if (block.more > 0) html += "<i>… " + std::to_string(block.more) + " more rows</i><br>";
                break;
            }
            default: html += inline_(block.spans) + "<br>"; break;
        }
    while (html.ends_with("<br>"))
        html.resize(html.size() - 4);
    return html;
}
