/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Text.cpp

File Description:
##  Common tools: texts split, cut, labelled
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#include <utils/utils.hpp>
#include "cluster/base/ToolsShared.hpp"
#include "cluster/base/Tools.hpp"
#include <ftxui/screen/string.hpp>
#include <sys/utsname.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <string_view>
#include <sys/wait.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <functional>
#include <algorithm>
#include <sys/un.h>
#include <unistd.h>
#include <csignal>
#include <fcntl.h>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cerrno>
#include <cctype>
#include <atomic>
#include <thread>
#include <chrono>
#include <mutex>
#include <array>
#include <ctime>
#include <regex>
#include <set>
#include <map>

/* text */
std::vector<std::string> cluster::split(const std::string& text, const char sep)
{
    std::vector<std::string> parts;
    std::string part;
    std::istringstream stream(text);

    while (std::getline(stream, part, sep))
        if (!cluster::trim(part).empty()) parts.push_back(cluster::trim(part));
    return parts;
}

std::vector<std::string> cluster::table_cells(const std::string& row)
{
    // the one splitter of a table row, for every front-end (the page has its twin, tableCells): "| a |  | b |": a, "", b - an empty cell
    // kept at any place (split() drops the empty parts: the columns would shift); \| and a | between backticks are text; <br>: a new line
    std::string body = cluster::trim(row);
    if (body.starts_with("|")) body.erase(0, 1);
    std::vector<std::string> cells = {""};
    bool closed = false; // its last character was the | that closes the row
    for (std::size_t k = 0; k < body.size(); ++k) {
        closed = false;
        if (body[k] == '\\' && k + 1 < body.size() && body[k + 1] == '|') { // an escaped | is text
            cells.back() += '|';
            ++k;
        } else if (body[k] == '`') { // a code span: whole, when its closing run of backticks is on the line
            std::size_t run = 1;
            while (k + run < body.size() && body[k + run] == '`') ++run;
            std::size_t close = std::string::npos;
            for (std::size_t at = body.find('`', k + run); at != std::string::npos && close == std::string::npos; ) {
                std::size_t length = 1;
                while (at + length < body.size() && body[at + length] == '`') ++length;
                if (length == run) close = at;
                else at = body.find('`', at + length);
            }
            std::string code = body.substr(k, close == std::string::npos ? run : close + run - k);
            for (std::size_t at = code.find("\\|"); at != std::string::npos; at = code.find("\\|", at + 1))
                code.erase(at, 1);
            cells.back() += code;
            k = (close == std::string::npos ? k + run : close + run) - 1;
        } else if (body[k] == '<' && k + 2 < body.size() && std::tolower(static_cast<unsigned char>(body[k + 1])) == 'b'
            && std::tolower(static_cast<unsigned char>(body[k + 2])) == 'r') {
            std::size_t at = k + 3;
            while (at < body.size() && (body[at] == ' ' || body[at] == '/')) ++at;
            if (at < body.size() && body[at] == '>') {
                cells.back() += '\n';
                k = at;
            } else cells.back() += body[k];
        } else if (body[k] == '|') {
            cells.emplace_back();
            closed = true;
        } else {
            cells.back() += body[k];
        }
    }
    if (closed) cells.pop_back();
    for (std::string& cell: cells)
        cell = cluster::trim(cell);
    return cells;
}

bool cluster::table_rule(const std::vector<std::string>& cells, const std::size_t dashes)
{
    // the line under a header (or above a total): only dashes in every cell, with the colons of an alignment
    return !cells.empty() && std::all_of(cells.begin(), cells.end(), [dashes](const std::string& c) {
        return c.find_first_not_of("-: ") == std::string::npos && static_cast<std::size_t>(std::count(c.begin(), c.end(), '-')) >= dashes;});
}

std::optional<cluster::Table> cluster::table_at(const std::vector<std::string>& lines, const std::size_t at)
{
    // the table that starts at a line (the page has its twin, tableAt): its lines begin with | (a rule under the first: its header; without
    // one: rows of name | value), or a header without outer pipes followed by a rule of as many cells; in a quote: its > taken off
    std::size_t quote = 0;
    const std::function<std::optional<std::string>(const std::size_t)> line = [&lines, &quote](const std::size_t k) -> std::optional<std::string> {
        std::string text = cluster::trim(lines[k]);
        for (std::size_t q = 0; q < quote; ++q) {
            if (!text.starts_with(">")) return std::nullopt;
            text = cluster::trim(text.substr(1));
        }
        return text;
    };
    if (at >= lines.size()) return std::nullopt;
    std::string first = cluster::trim(lines[at]);
    while (first.starts_with(">")) {
        first = cluster::trim(first.substr(1));
        ++quote;
    }
    const bool piped = first.starts_with("|");
    if (!piped) {
        if (first.find('|') == std::string::npos || first.starts_with("#") || first.starts_with("```") || at + 1 >= lines.size()) return std::nullopt;
        const std::optional<std::string> under = line(at + 1);
        const std::size_t columns = cluster::table_cells(first).size();
        if (!under || under->find('|') == std::string::npos || columns < 2) return std::nullopt;
        const std::vector<std::string> rule = cluster::table_cells(*under);
        if (rule.size() != columns || !cluster::table_rule(rule)) return std::nullopt;
    }
    cluster::Table table;
    std::size_t k = at;
    for (; k < lines.size(); ++k) {
        const std::optional<std::string> text = line(k);
        if (!text || (piped && !text->starts_with("|"))) break;
        if (!piped && (text->empty() || text->starts_with("```") || text->find('|') == std::string::npos)) break;
        const std::vector<std::string> cells = cluster::table_cells(*text);
        if (cluster::table_rule(cells, table.grid.size() == 1 && !table.header ? 1 : 3)) {
            if (table.grid.size() == 1 && !table.header) {
                table.header = true;
                for (const std::string& c: cells)
                    table.align.push_back(c.ends_with(":") ? (c.starts_with(":") ? 'c' : 'r') : c.starts_with(":") ? 'l' : 0);
            } else if (table.grid.size() > 1 && table.foot == std::string::npos) table.foot = table.grid.size();
            continue;
        }
        table.grid.push_back(cells);
    }
    if (table.grid.empty()) return std::nullopt;
    table.end = k;
    return table;
}

std::optional<std::string> cluster::keep_tables(const std::string& original, const std::string& translated)
{
    // a translated text with every table of the original put back as written (cells, numbers and code never translated);
    // nullopt: its tables do not match those of the original (count, rows or cells): the translation is not shown
    const std::function<std::vector<std::string>(const std::string&)> cut = [](const std::string& text) {
        std::vector<std::string> lines;
        std::size_t from = 0;
        for (std::size_t at = text.find('\n'); at != std::string::npos; from = at + 1, at = text.find('\n', from))
            lines.push_back(text.substr(from, at - from));
        lines.push_back(text.substr(from));
        return lines;
    };
    const std::function<std::vector<std::pair<std::size_t, cluster::Table>>(const std::vector<std::string>&)> tables = [](const std::vector<std::string>& lines) {
        std::vector<std::pair<std::size_t, cluster::Table>> found;
        bool fence = false;
        for (std::size_t k = 0; k < lines.size(); ++k) {
            if (cluster::trim(lines[k]).starts_with("```")) fence = !fence;
            if (fence || lines[k].find('|') == std::string::npos) continue;
            if (std::optional<cluster::Table> table = cluster::table_at(lines, k)) {
                const std::size_t end = table->end;
                found.emplace_back(k, std::move(*table));
                k = end - 1;
            }
        }
        return found;
    };
    if (original.find('|') == std::string::npos) return translated;
    const std::vector<std::string> source = cut(original);
    const std::vector<std::string> target = cut(translated);
    const std::vector<std::pair<std::size_t, cluster::Table>> wanted = tables(source);
    const std::vector<std::pair<std::size_t, cluster::Table>> got = tables(target);
    if (wanted.size() != got.size()) return std::nullopt;
    std::string out;
    std::size_t at = 0; // the next line of the translation
    const std::function<void(const std::string&)> add = [&out](const std::string& text) {out += text + '\n';};
    for (std::size_t t = 0; t < wanted.size(); ++t) {
        const cluster::Table& a = wanted[t].second;
        const cluster::Table& b = got[t].second;
        if (a.grid.size() != b.grid.size() || a.header != b.header) return std::nullopt;
        for (std::size_t r = 0; r < a.grid.size(); ++r)
            if (a.grid[r].size() != b.grid[r].size()) return std::nullopt;
        for (; at < got[t].first; ++at)
            add(target[at]);
        for (std::size_t k = wanted[t].first; k < a.end; ++k)
            add(source[k]);
        at = b.end;
    }
    for (; at < target.size(); ++at)
        add(target[at]);
    if (!out.empty()) out.pop_back();
    return out;
}

bool cluster::numeric_cell(const std::string& raw)
{
    // a number: its sign, currency or "about" before (~ ≈ < > + - $ € £), its unit after (%, k M G, s ms h d, B KB MB GB, x, tokens...)
    std::string cell = cluster::trim(raw);
    for (bool cut = true; cut;) {
        cut = false;
        for (const char* lead: {"~", "≈", "<", ">", "+", "-", "$", "€", "£"})
            if (cell.starts_with(lead)) {
                cell = cluster::trim(cell.substr(std::string(lead).size()));
                cut = true;
            }
    }
    if (cell.empty() || std::isdigit(static_cast<unsigned char>(cell[0])) == 0) return false;
    std::size_t k = 0;
    while (k < cell.size() && (std::isdigit(static_cast<unsigned char>(cell[k])) != 0 || cell[k] == '.' || cell[k] == ','
        || (cell[k] == ' ' && k + 1 < cell.size() && std::isdigit(static_cast<unsigned char>(cell[k + 1])) != 0)))
        ++k;
    static const std::set<std::string> units = {"", "%", "k", "K", "M", "G", "T", "B", "KB", "MB", "GB", "TB", "KiB", "MiB", "GiB", "ms", "s", "min", "h", "d", "x",
        "€", "tok", "tokens", "token", "turns", "turn(s)", "calls", "lines", "files"};
    return units.contains(cluster::trim(cell.substr(k)));
}

std::vector<bool> cluster::numeric_columns(const std::vector<std::vector<std::string>>& grid, const bool header)
{
    // a column of numbers: one at least below the header, and nothing else (an empty cell, ?, -, none left aside)
    std::size_t columns = 0;
    for (const std::vector<std::string>& r: grid)
        columns = std::max(columns, r.size());
    std::vector<bool> out(columns, false);
    for (std::size_t c = 0; c < columns; ++c) {
        bool any = false;
        bool all = true;
        const std::size_t first = header ? 1 : 0; // the header row left aside
        for (std::size_t r = first; r < grid.size() && all; ++r) {
            const std::string cell = c < grid[r].size() ? cluster::trim(grid[r][c]) : std::string();
            if (cell.empty() || cell == "?" || cell == "-" || cell == "—" || cell == "none" || cell == "n/a") continue;
            any = any || cluster::numeric_cell(cell);
            all = cluster::numeric_cell(cell);
        }
        out[c] = any && all;
    }
    return out;
}

std::string cluster::trim(const std::string& text)
{
    const std::size_t start = text.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    return text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

std::string cluster::lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {return std::tolower(c);});
    return text;
}

std::string cluster::slash_tag(const std::string& id)
{
    // the id of the /entry picked among several of the same name, kept in the prompt for the core only: tag characters (one grapheme
    // with the letter before them: never shown, the cursor and a deletion take them with it), each one an ASCII character of the id
    std::string tag;
    const std::function<void(const unsigned)> put = [&tag](const unsigned code) {
        tag += static_cast<char>(0xF0 | (code >> 18));
        tag += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
        tag += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
        tag += static_cast<char>(0x80 | (code & 0x3F));
    };
    for (const char c: id)
        if (c > 0x20 && c < 0x7F) put(0xE0000U + static_cast<unsigned>(c));
    put(0xE007FU);
    return tag;
}

std::string cluster::slash_untag(const std::string& text, std::string* first)
{
    // every tag character dropped (U+E0000-E007F: F3 A0 80|81 xx); first: the id that follows the /word at the start of the prompt
    std::string out;
    std::string id;
    bool head = true;    // still in the first word
    const bool opening = cluster::trim(text).starts_with("/");
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == 0xF3 && i + 3 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0xA0 && (static_cast<unsigned char>(text[i + 2]) & 0xFE) == 0x80) {
            const unsigned code = ((static_cast<unsigned char>(text[i + 2]) & 0x3FU) << 6) | (static_cast<unsigned char>(text[i + 3]) & 0x3FU);
            if (opening && head && code > 0x20 && code < 0x7F) id += static_cast<char>(code);
            i += 3;
            continue;
        }
        if (c == ' ' || c == '\n') head = out.find_first_not_of(" \n") == std::string::npos;
        if (c == 0xF0 && text.compare(i, 4, "\xF0\x9F\x8F\xB4") == 0) { // the flag of a region: its tag letters and end tag are the emoji
            std::size_t end = i + 4;
            while (end + 3 < text.size() && static_cast<unsigned char>(text[end]) == 0xF3 && static_cast<unsigned char>(text[end + 1]) == 0xA0
                    && (static_cast<unsigned char>(text[end + 2]) & 0xFE) == 0x80) {
                end += 4;
                if (text.compare(end - 4, 4, "\xF3\xA0\x81\xBF") == 0) break;
            }
            out += text.substr(i, end - i);
            i = end - 1;
            continue;
        }
        out += text[i];
    }
    if (first) *first = opening ? id : std::string();
    return out;
}

_cold void cluster::shred(const std::filesystem::path& path, cluster::Shredded& done, const bool remove)
{
    // its bytes overwritten with zeros on the disk before it goes (a file system that copies on write - btrfs - may keep old blocks: the
    // best a program can do without root), never through a link (only the link removed)
    std::error_code error;
    const std::filesystem::file_status status = std::filesystem::symlink_status(path, error);
    if (error || !std::filesystem::exists(status)) return;
    if (std::filesystem::is_directory(status)) {
        std::vector<std::filesystem::path> inside;
        for (std::filesystem::directory_iterator it(path, error), end; !error && it != end; it.increment(error))
            inside.push_back(it->path());
        for (const std::filesystem::path& each: inside)
            cluster::shred(each, done, true);
        if (remove) std::filesystem::remove(path, error);
        return;
    }
    if (std::filesystem::is_regular_file(status)) {
        const int fd = ::open(path.c_str(), O_WRONLY | O_CLOEXEC | O_NOFOLLOW);
        if (fd >= 0) {
            const std::uintmax_t size = std::filesystem::file_size(path, error);
            static const std::array<char, 65536> zeros{};
            std::uintmax_t written = 0;
            while (!error && written < size) {
                const ssize_t n = ::pwrite(fd, zeros.data(), static_cast<std::size_t>(std::min<std::uintmax_t>(zeros.size(), size - written)), static_cast<off_t>(written));
                if (n <= 0) break;
                written += static_cast<std::uintmax_t>(n);
            }
            (void)::fsync(fd);
            if (!remove) (void)::ftruncate(fd, 0);
            ::close(fd);
            done.bytes += written;
        }
        ++done.files;
    }
    if (remove || !std::filesystem::is_regular_file(status)) std::filesystem::remove(path, error);
}

std::string cluster::one_line(const std::string& text, const std::size_t max)
{
    std::string line;
    for (const char c: text) {
        if (c == '\n' || c == '\r' || c == '\t') {
            if (!line.empty() && line.back() != ' ') line += ' ';
        } else {
            line += c;
        }
    }
    line = cluster::trim(line);
    if (line.size() <= max) return line;
    std::size_t cut = max > 3 ? max - 3 : max;
    while (cut > 0 && (static_cast<unsigned char>(line[cut]) & 0xC0) == 0x80) --cut; // never cut an UTF-8 character
    return line.substr(0, cut) + "...";
}

std::string cluster::language_of(const std::string& text)
{
    // Count of frequent words + accents: enough to pick the voice of an answer; French unless another one is clear (its
    // own words only: "de", "la", "que"... shared by the Romance languages are not counted for the others)
    struct Language {
        const char* code;
        std::vector<std::string> words;
        std::vector<std::string> marks;
    };
    static const std::vector<Language> languages = {
        {"fr", {"le", "la", "les", "des", "est", "une", "un", "et", "pour", "pas", "que", "qui", "dans", "sur", "avec", "je", "tu", "vous",
            "nous", "ce", "c'est", "du", "au", "mais"}, {"é", "è", "à", "ç", "ê", "ù"}},
        {"en", {"the", "is", "are", "and", "for", "not", "that", "which", "in", "on", "with", "i", "you", "we", "this", "it's", "of", "to",
            "a", "an", "but", "was", "be", "has"}, {}},
        {"es", {"el", "los", "las", "es", "está", "pero", "por", "para", "y", "muy", "también", "como", "qué", "hay", "son", "del"}, {"ñ", "¿", "¡"}},
        {"it", {"il", "gli", "è", "che", "non", "sono", "della", "per", "anche", "questo", "perché", "ho", "hai", "molto", "sei"}, {"ò", "ì"}},
        {"de", {"der", "die", "das", "und", "ist", "nicht", "ich", "sie", "mit", "auf", "ein", "eine", "auch", "es", "wir", "zu"}, {"ß", "ü", "ö", "ä"}},
        {"pt", {"não", "você", "os", "uma", "com", "também", "muito", "são", "isso", "está", "mas", "em"}, {"ã", "õ", "ção"}},
        {"nl", {"het", "een", "niet", "van", "zijn", "dat", "ik", "je", "wel", "ook", "naar", "maar", "wij"}, {"ij"}},
    };
    std::vector<int> scores(languages.size(), 0);

    for (const std::string& word: cluster::split(cluster::lower(text), ' ')) {
        std::string w = word;
        w.erase(std::remove_if(w.begin(), w.end(), [](char c) {return c == ',' || c == '.' || c == '!' || c == '?' || c == ':';}), w.end());
        for (std::size_t i = 0; i < languages.size(); ++i)
            scores[i] += std::find(languages[i].words.begin(), languages[i].words.end(), w) != languages[i].words.end();
    }
    for (std::size_t i = 0; i < languages.size(); ++i)
        for (const std::string& mark: languages[i].marks)
            if (text.find(mark) != std::string::npos) scores[i] += 2;
    // English against French as before; another language: clearly ahead of both (3 hits at least)
    std::size_t best = scores[1] > scores[0] ? 1 : 0;
    for (std::size_t i = 2; i < languages.size(); ++i)
        if (scores[i] >= 3 && scores[i] > scores[best] && scores[i] > scores[0] && scores[i] > scores[1]) best = i;
    return languages[best].code;
}

std::string cluster::summary_of(const std::string& text, const std::size_t max)
{
    // Spoken summary: no code blocks, no markdown marks, the first sentences up to max characters
    std::string clean;
    bool code = false;

    for (const std::string& line: cluster::split(text, '\n')) {
        if (line.starts_with("```")) {
            code = !code;
            continue;
        }
        if (code || line.starts_with("|")) continue;
        std::string l = line;
        l.erase(std::remove_if(l.begin(), l.end(), [](char c) {return c == '*' || c == '`' || c == '#' || c == '>' || c == '_';}), l.end());
        clean += cluster::trim(l) + " ";
    }
    clean = cluster::trim(clean);
    if (clean.size() <= max) return clean;
    std::size_t cut = clean.rfind(". ", max);
    if (cut == std::string::npos || cut < max / 3) return cluster::one_line(clean, max);
    return clean.substr(0, cut + 1);
}

std::string cluster::clean_label(const std::string& text)
{
    // a label: lower case, letters / digits / - / _ / . only (a space becomes -), a leading # dropped
    std::string out;
    for (const char c: cluster::lower(cluster::trim(text))) {
        if (std::isalnum(static_cast<unsigned char>(c)) || (static_cast<unsigned char>(c) >= 0x80) || c == '-' || c == '_' || c == '.') out += c;
        else if ((c == ' ' || c == '/') && !out.empty() && out.back() != '-') out += '-';
    }
    while (!out.empty() && (out.back() == '-' || out.back() == '.')) out.pop_back();
    while (!out.empty() && out.front() == '-') out.erase(0, 1);
    return out.substr(0, 24);
}

std::vector<std::string> cluster::clean_tags(const std::vector<std::string>& tags)
{
    std::vector<std::string> out;
    for (const std::string& tag: tags) {
        const std::string clean = cluster::clean_label(tag);
        if (!clean.empty() && std::find(out.begin(), out.end(), clean) == out.end() && out.size() < 8) out.push_back(clean);
    }
    return out;
}

std::vector<std::string> cluster::split_tags(const std::string& text)
{
    std::string spaced = text;
    std::replace(spaced.begin(), spaced.end(), ',', ' ');
    std::vector<std::string> words;
    for (const std::string& word: cluster::split(spaced, ' '))
        if (!cluster::trim(word).empty()) words.push_back(word);
    return cluster::clean_tags(words);
}

std::string cluster::auto_category(const std::string& prompt)
{
    // the words of the prompt (English, French) counted per category; a tie: the first of the list; "*": a prefix
    static const std::vector<std::pair<std::string, std::vector<std::string>>> rules = {
        {"bugfix", {"fix*", "bug*", "crash*", "broken", "error*", "fail*", "regression*", "corrige*", "repare*", "bogue*", "plante*"}},
        {"docs", {"doc", "docs", "documentation", "document*", "readme*", "changelog*", "wiki*", "manpage*"}},
        {"tests", {"test", "tests", "testing", "coverage", "ctest", "pytest", "gtest", "teste*"}},
        {"refactor", {"refactor*", "cleanup", "simplify*", "simplifie*", "restructure*", "rename*", "renomme*", "nettoie*"}},
        {"research", {"research*", "study*", "compare*", "investigate*", "analyse*", "analyze*", "audit*", "explain*", "explique*", "etudie*", "cherche*", "why", "pourquoi"}},
        {"ops", {"deploy*", "install*", "release*", "ci", "package*", "docker*", "setup", "upgrade*", "publish*", "deploie*"}},
        {"feature", {"add", "adds", "adding", "implement*", "create*", "feature*", "new", "ajoute*", "cree*", "implemente*", "nouvelle*", "nouveau*"}},
    };
    std::string text;
    for (const char c: cluster::lower(prompt)) // the accents of French dropped by hand: é è ê -> e (the bytes of UTF-8 taken out, the letter kept)
        text += std::isalnum(static_cast<unsigned char>(c)) ? c : (static_cast<unsigned char>(c) == 0xA9 || static_cast<unsigned char>(c) == 0xA8 || static_cast<unsigned char>(c) == 0xAA) ? 'e' : (static_cast<unsigned char>(c) >= 0x80 ? '\0' : ' ');
    std::erase(text, '\0');
    std::size_t best = 0;
    std::string found;
    for (const std::pair<std::string, std::vector<std::string>>& rule: rules) {
        std::size_t hits = 0;
        for (const std::string& word: cluster::split(text, ' '))
            for (const std::string& key: rule.second)
                if (key.ends_with('*') ? word.starts_with(key.substr(0, key.size() - 1)) : word == key) {
                    ++hits;
                    break;
                }
        if (hits > best) {
            best = hits;
            found = rule.first;
        }
    }
    return found;
}

std::string cluster::content_hash(const std::string& bytes)
{
    std::uint64_t hash = 14695981039346656037ULL;
    for (const char c: bytes) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 1099511628211ULL;
    }
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << hash;
    return out.str();
}
