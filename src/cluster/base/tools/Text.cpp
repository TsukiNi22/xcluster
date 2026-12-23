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
#include "cluster/base/Tools.hpp"
#include <ftxui/screen/string.hpp>
#include <sys/utsname.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <algorithm>
#include <string_view>
#include <sys/un.h>
#include <unistd.h>
#include <csignal>
#include <cerrno>
#include <fcntl.h>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cctype>
#include <atomic>
#include <thread>
#include <chrono>
#include <mutex>
#include <array>
#include <ctime>
#include <set>
#include <map>
#include <regex>
#include <functional>
#include "cluster/base/ToolsShared.hpp"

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
    // "| a |  | b |": a, "", b (split() drops the empty parts: the columns of the rows after would shift)
    std::string body = cluster::trim(row);
    if (body.starts_with("|")) body.erase(0, 1);
    if (body.ends_with("|") && !body.ends_with("\\|")) body.pop_back();
    std::vector<std::string> cells = {""};
    for (std::size_t k = 0; k < body.size(); ++k) {
        if (body[k] == '\\' && k + 1 < body.size() && body[k + 1] == '|') { // an escaped | is text
            cells.back() += '|';
            ++k;
        } else if (body[k] == '|') {
            cells.emplace_back();
        } else {
            cells.back() += body[k];
        }
    }
    for (std::string& cell: cells)
        cell = cluster::trim(cell);
    return cells;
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
