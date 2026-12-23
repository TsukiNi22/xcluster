/**************************************************************\
Edition:
##  @date 15/12/2026 by @author Tsukini

File Name:
##  @file Paths.cpp

File Description:
##  The files and folders a text of a model names: found, checked
##  on the disk, opened from a link (see Paths.hpp)
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/base/Paths.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/app/Name.hpp"
#include <filesystem>
#include <functional>
#include <algorithm>
#include <unistd.h>
#include <fstream>
#include <cctype>
#include <ctime>
#include <mutex>
#include <set>
#include <map>

#define PATH_TRIES 400      // the words of a text looked for on the disk, at most
#define PATH_KNOWN 10       // seconds an answer of the disk is kept (a transcript is drawn many times a second)

/* the disk */
_cold static bool there_(const std::string& path)
{
    static std::mutex lock;
    static std::map<std::string, std::pair<bool, std::int64_t>> known;
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    {
        const std::lock_guard<std::mutex> guard(lock);
        const auto it = known.find(path);
        if (it != known.end() && now - it->second.second < PATH_KNOWN) return it->second.first;
    }
    std::error_code error;
    const bool there = std::filesystem::exists(path, error);
    const std::lock_guard<std::mutex> guard(lock);
    if (known.size() > 8000) known.clear();
    known[path] = {there, now};
    return there;
}

_cold static std::string extension_(const std::string& path)
{
    return cluster::lower(std::filesystem::path(path).extension().string());
}

/* a word */
_cold static std::string unescaped_(const std::string& url)
{
    // %20 of a file:// address
    std::string out;
    for (std::size_t i = 0; i < url.size(); ++i) {
        if (url[i] == '%' && i + 2 < url.size() && std::isxdigit(static_cast<unsigned char>(url[i + 1])) && std::isxdigit(static_cast<unsigned char>(url[i + 2]))) {
            out += static_cast<char>(std::stoi(url.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else out += url[i];
    }
    return out;
}

_cold static std::size_t line_suffix_(const std::string& word, int& line)
{
    // "src/a.cpp:12", "a.cpp:12:5", "a.cpp:12-20", "a.cpp#L12": where the path ends, its line
    line = 0;
    std::size_t at = word.find("#L");
    std::size_t digits = at == std::string::npos ? 0 : at + 2;
    if (at == std::string::npos) {
        at = word.find(':', word.starts_with("file://") ? 7 : 0);
        digits = at == std::string::npos ? 0 : at + 1;
    }
    if (at == std::string::npos || at == 0 || digits >= word.size() || !std::isdigit(static_cast<unsigned char>(word[digits]))) return word.size();
    if (word.find_first_not_of("0123456789:-L", digits) != std::string::npos) return word.size();
    for (std::size_t i = digits; i < word.size() && std::isdigit(static_cast<unsigned char>(word[i])) && line < 10000000; ++i)
        line = line * 10 + (word[i] - '0');
    return at;
}

_cold static std::string resolved_(const std::string& word, const std::string& cwd)
{
    // the absolute path a word may be, empty: not the look of a path
    if (word.empty() || word.size() > 1024 || word.find('\n') != std::string::npos || word.find('\0') != std::string::npos) return "";
    if (word.starts_with("file://")) {
        const std::string path = unescaped_(word.substr(word.starts_with("file://localhost/") ? 16 : 7));
        return path.starts_with("/") && path.find('\0') == std::string::npos ? path : "";
    }
    if (word.find("://") != std::string::npos) return "";
    if (word.starts_with("~/") || word == "~") return word == "~" ? "" : cluster::expand_home(word).string();
    if (word[0] == '/') return word.find_first_not_of("/.") == std::string::npos ? "" : word;
    if (cwd.empty() || word[0] == '-' || word.find_first_not_of("./") == std::string::npos) return "";
    if (word.find('/') == std::string::npos) { // a name alone: with an extension (a letter in it: never 3.14)
        const std::size_t dot = word.rfind('.');
        if (dot == std::string::npos || dot + 1 >= word.size() || word.size() - dot > 12) return "";
        if (std::none_of(word.begin() + static_cast<std::ptrdiff_t>(dot), word.end(), [](const unsigned char c) {return std::isalpha(c);})) return "";
    }
    return (cluster::expand_home(cwd) / word).lexically_normal().string();
}

_cold std::optional<cluster::PathLink> cluster::path_link(const std::string& word, const std::string& cwd)
{
    cluster::PathLink link;
    const std::string whole = resolved_(word, cwd);
    if (whole.empty() && !word.starts_with("file://")) return std::nullopt;
    if (!whole.empty() && there_(whole)) { // a name holding a ":" or a "#" as it is first
        link.path = whole;
    } else {
        const std::size_t end = line_suffix_(word, link.line);
        if (end == word.size()) return std::nullopt;
        link.path = resolved_(word.substr(0, end), cwd);
        if (link.path.empty() || !there_(link.path)) return std::nullopt;
    }
    while (link.path.size() > 1 && link.path.back() == '/')
        link.path.pop_back();
    link.end = word.size();
    link.label = word;
    return link;
}

/* a text */
_cold std::vector<cluster::PathLink> cluster::path_links(const std::string& text, const std::string& cwd)
{
    std::vector<cluster::PathLink> out;
    if (text.find_first_of("/.") == std::string::npos) return out;
    static const std::string before = " \t\n\r([\"'`=:<>|*,";      // what a path may follow
    static const std::string after = " \t\n\r()[]\"'`,<>|*;";       // what ends it
    int tries = 0;
    const std::function<bool(const std::string&, const std::size_t, const std::size_t, const std::string&)> take = [&](const std::string& word, const std::size_t from,
        const std::size_t to, const std::string& label) {
        if (++tries > PATH_TRIES) return false;
        std::optional<cluster::PathLink> link = cluster::path_link(word, cwd);
        if (!link) return false;
        link->start = from;
        link->end = to;
        link->label = label;
        out.push_back(std::move(*link));
        return true;
    };
    for (std::size_t at = 0; at < text.size() && tries <= PATH_TRIES;) {
        const char c = text[at];
        if (c == '[') {
            if (text.compare(at, 8, "[Image: ") == 0) { // the mark of a picture: its path with its spaces
                const std::size_t end = text.find(']', at);
                if (end != std::string::npos && take(text.substr(at + 8, end - at - 8), at + 8, end, text.substr(at + 8, end - at - 8))) {
                    at = end + 1;
                    continue;
                }
            }
            // [label](path): its whole, one line; an address of the web: not here
            const std::size_t mid = text.find_first_of("[]\n", at + 1);
            if (mid != std::string::npos && mid > at + 1 && text.compare(mid, 2, "](") == 0) {
                const std::size_t end = text.find_first_of(")\n", mid + 2);
                if (end != std::string::npos && text[end] == ')') {
                    std::string target = text.substr(mid + 2, end - mid - 2);
                    if (target.size() > 2 && target.front() == '<' && target.back() == '>') target = target.substr(1, target.size() - 2);
                    if (take(target, at, end + 1, text.substr(at + 1, mid - at - 1)) || (target.find('%') != std::string::npos && take(unescaped_(target), at, end + 1, text.substr(at + 1, mid - at - 1)))) {
                        at = end + 1;
                        continue;
                    }
                }
            }
        }
        if ((c == '"' || c == '\'' || c == '`') && (at == 0 || before.find(text[at - 1]) != std::string::npos)) { // "a path with spaces"
            const std::size_t end = text.find_first_of(std::string(1, c) + "\n", at + 1);
            if (end != std::string::npos && text[end] == c && end > at + 1 && end - at < 600 && text.find(' ', at) < end
                && take(text.substr(at + 1, end - at - 1), at + 1, end, text.substr(at + 1, end - at - 1))) {
                at = end + 1;
                continue;
            }
        }
        if (after.find(c) != std::string::npos || (at > 0 && before.find(text[at - 1]) == std::string::npos)) {
            ++at;
            continue;
        }
        std::size_t end = text.find_first_of(after, at);
        end = end == std::string::npos ? text.size() : end;
        const std::size_t next = end;
        while (end > at && std::string(".:;!?").find(text[end - 1]) != std::string::npos) // the end of a sentence
            --end;
        const std::string word = text.substr(at, end - at);
        if (word.find_first_of("/.") != std::string::npos && take(word, at, end, word)) {
            if (end == next && text.compare(end, 1, "(") == 0) { // "a.cpp(12)", "a.cpp(12,5)": its line in the same link
                std::size_t close = end + 1;
                int line = 0;
                while (close < text.size() && std::isdigit(static_cast<unsigned char>(text[close])) && close - end < 9)
                    line = line * 10 + (text[close++] - '0');
                if (close > end + 1 && close < text.size() && text[close] == ',')
                    for (++close; close < text.size() && std::isdigit(static_cast<unsigned char>(text[close])) && close - end < 16;)
                        ++close;
                if (close > end + 1 && close < text.size() && text[close] == ')') {
                    end = close + 1;
                    out.back().end = end;
                    out.back().label = text.substr(at, end - at);
                    if (out.back().line == 0) out.back().line = line;
                }
            }
            at = end;
            continue;
        }
        const std::size_t inner = text.find_first_of(":=", at); // key=/a/path, key:/a/path: looked for after the mark
        at = inner != std::string::npos && inner < next && word.find("://") == std::string::npos ? inner + 1 : next;
    }
    return out;
}

/* the names under a folder named above */
_cold static const std::map<std::string, std::string>& entries_(const std::string& folder)
{
    // its entries by name and by stem (a stem of one entry only): read again after PATH_KNOWN seconds, 2000 at most
    static std::mutex lock;
    static std::map<std::string, std::pair<std::map<std::string, std::string>, std::int64_t>> known;
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    const std::lock_guard<std::mutex> guard(lock);
    auto it = known.find(folder);
    if (it != known.end() && now - it->second.second < PATH_KNOWN) return it->second.first;
    if (known.size() > 200) known.clear();
    std::map<std::string, std::string> names;
    std::map<std::string, int> stems;
    std::error_code error;
    int count = 0;
    for (std::filesystem::directory_iterator entry(folder, error), end; !error && entry != end && count < 2000; entry.increment(error), ++count) {
        const std::string name = entry->path().filename().string();
        if (name.starts_with(".")) continue;
        names[name] = entry->path().string();
        const std::string stem = entry->path().stem().string();
        if (stem != name && ++stems[stem] == 1) names.emplace("\x01" + stem, entry->path().string());
    }
    std::map<std::string, std::string> out;
    for (const auto &[key, path]: names) {
        if (!key.starts_with("\x01")) out[key] = path;
        else if (stems[key.substr(1)] == 1) out.emplace(key.substr(1), path); // a name of its own wins over a stem
    }
    it = known.insert_or_assign(folder, std::make_pair(std::move(out), now)).first;
    return it->second.first;
}

_cold std::vector<std::string> cluster::path_folders(const std::string& text, const std::string& cwd)
{
    std::vector<std::string> out;
    std::error_code error;
    for (const cluster::PathLink& link: cluster::path_links(text, cwd))
        if (out.size() < 8 && std::filesystem::is_directory(link.path, error) && std::find(out.begin(), out.end(), link.path) == out.end()) out.push_back(link.path);
    return out;
}

_cold std::vector<cluster::PathLink> cluster::path_links(const std::string& text, const std::string& cwd, const std::vector<std::string>& folders)
{
    // the paths of the text, then its bare names (00-original, a cell of a table, a line of a block) that are an entry of a folder it names
    std::vector<cluster::PathLink> out = cluster::path_links(text, cwd);
    if (folders.empty()) return out;
    std::vector<cluster::PathLink> named;
    const std::function<bool(const char)> part = [](const char c) {return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.' || c == '+';};
    for (std::size_t at = 0; at < text.size();) {
        if (!part(text[at]) || (at > 0 && (part(text[at - 1]) || text[at - 1] == '/' || text[at - 1] == '~'))) {
            ++at;
            continue;
        }
        std::size_t end = at;
        while (end < text.size() && part(text[end]))
            ++end;
        std::size_t stop = end;
        while (stop > at && text[stop - 1] == '.') // the end of a sentence
            --stop;
        const std::string word = text.substr(at, stop - at);
        const bool covered = std::any_of(out.begin(), out.end(), [at](const cluster::PathLink& l) {return at >= l.start && at < l.end;});
        if (!covered && word.size() >= 3 && (end >= text.size() || text[end] != '/')) {
            for (const std::string& folder: folders) {
                const std::map<std::string, std::string>& names = entries_(folder);
                const auto found = names.find(word);
                if (found == names.end()) continue;
                cluster::PathLink link;
                link.start = at;
                link.end = stop;
                link.label = word;
                link.path = found->second;
                named.push_back(std::move(link));
                break;
            }
        }
        at = end;
    }
    out.insert(out.end(), named.begin(), named.end());
    std::sort(out.begin(), out.end(), [](const cluster::PathLink& a, const cluster::PathLink& b) {return a.start < b.start;});
    return out;
}

_cold std::string cluster::path_url(const std::string& path)
{
    // file://<host><path>, its bytes escaped (an OSC 8 link of the terminal; the host: a terminal of another computer opens nothing)
    static const std::string host = []() {
        char name[256] = {};
        return ::gethostname(name, sizeof(name) - 1) == 0 ? std::string(name) : std::string();
    }();
    std::string out = "file://" + host;
    static const char* hex = "0123456789ABCDEF";
    for (const unsigned char c: path) {
        if (std::isalnum(c) || std::string("/-._~").find(static_cast<char>(c)) != std::string::npos) out += static_cast<char>(c);
        else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

/* opened */
_cold bool cluster::path_picture(const std::string& path)
{
    static const std::set<std::string> kinds = {".png", ".jpg", ".jpeg", ".gif", ".webp", ".bmp", ".svg"};
    return kinds.contains(extension_(path));
}

_cold cluster::PathOpen cluster::path_open(const std::string& path)
{
    static const std::set<std::string> apps = {".pdf", ".mp4", ".mkv", ".webm", ".mov", ".avi", ".mp3", ".wav", ".ogg", ".opus", ".flac", ".m4a", ".odt", ".ods", ".odp",
        ".docx", ".xlsx", ".pptx", ".epub", ".html", ".htm", ".avif", ".tif", ".tiff", ".ico", ".heic", ".xcf", ".kra", ".blend", ".psd"};
    std::error_code error;
    if (std::filesystem::is_directory(path, error)) return cluster::PathOpen::Folder;
    if (!std::filesystem::is_regular_file(path, error)) return cluster::PathOpen::Reveal; // a socket, a device: never read
    if (cluster::path_picture(path)) return cluster::PathOpen::Picture;
    if (apps.contains(extension_(path))) return cluster::PathOpen::App;
    std::ifstream in(path, std::ios::binary);
    std::string head(4096, '\0');
    in.read(head.data(), static_cast<std::streamsize>(head.size()));
    head.resize(static_cast<std::size_t>(std::max<std::streamsize>(0, in.gcount())));
    return head.find('\0') == std::string::npos ? cluster::PathOpen::Editor : cluster::PathOpen::Reveal;
}

_cold std::vector<std::string> cluster::path_editor(std::vector<std::string> editor, const cluster::PathLink& link)
{
    static const std::set<std::string> lines = {"nvim", "vim", "vi", "nano", "emacs", "micro", "kak"};
    if (link.line > 0 && !editor.empty() && lines.contains(std::filesystem::path(editor.front()).filename().string())) editor.push_back("+" + std::to_string(link.line));
    editor.push_back(link.path);
    return editor;
}

_cold std::string cluster::path_desktop(const std::string& path, const std::string& viewer)
{
    const std::string shown = cluster::short_path(path);
    const std::filesystem::path folder = std::filesystem::path(path).parent_path();
    std::error_code error;
    switch (cluster::path_open(path)) {
        case cluster::PathOpen::Folder:
            cluster::open_folder(path);
            return "folder opened: " + shown;
        case cluster::PathOpen::Picture: {
            std::vector<std::string> command = cluster::trim(viewer).empty() ? std::vector<std::string>{"xdg-open"} : cluster::split(cluster::trim(viewer), ' ');
            command.push_back(path);
            cluster::detach(command);
            return "opened " + shown;
        }
        case cluster::PathOpen::Editor:
            // a launcher, a script: the desktop could start it instead of showing it
            if (extension_(path) == ".desktop" || (std::filesystem::status(path, error).permissions() & std::filesystem::perms::owner_exec) != std::filesystem::perms::none) break;
            _fallthrough;
        case cluster::PathOpen::App:
            cluster::detach({"xdg-open", path});
            return "opened " + shown;
        case cluster::PathOpen::Reveal: break;
    }
    cluster::open_folder(folder);
    return "never started from a link, its folder opened: " + shown;
}

/* the page, the popups */
_cold cluster::Json cluster::path_refs_json(const std::vector<std::string>& texts, const std::string& cwd)
{
    cluster::Json out = cluster::Json::object();
    std::string all;    // the folders any of them names: the bare names of the others under them
    for (const std::string& text: texts)
        if (all.size() < 200000) all += text + "\n";
    const std::vector<std::string> folders = cluster::path_folders(all, cwd);
    for (const std::string& text: texts)
        for (const cluster::PathLink& link: cluster::path_links(text, cwd, folders)) {
            // as written: the path, or the target of a [label](path)
            std::string key = text.substr(link.start, link.end - link.start);
            if (key.starts_with("[") && key.ends_with(")") && key.find("](") != std::string::npos) key = key.substr(key.find("](") + 2, key.size() - key.find("](") - 3);
            if (out.contains(key) || out.size() >= 500) continue;
            std::error_code error;
            out[key] = {{"path", cluster::short_path(link.path)}, {"picture", cluster::path_picture(link.path) && extension_(link.path) != ".svg" && extension_(link.path) != ".bmp"
                && !cluster::hidden_path(link.path)}, {"folder", std::filesystem::is_directory(link.path, error)}};
        }
    return out;
}

_cold void cluster::path_previews(cluster::Json& question, const std::string& cwd)
{
    const std::function<std::string(const std::string&)> picture = [&cwd](const std::string& text) {
        for (const cluster::PathLink& link: cluster::path_links(text, cwd))
            if (cluster::path_picture(link.path)) return link.path;
        return std::string();
    };
    if (!question.is_object() || !question.contains("options") || !question["options"].is_array()) return;
    const std::function<std::string(const cluster::Json&, const char*)> text = [](const cluster::Json& from, const char* key) {
        return from.is_object() && from.contains(key) && from[key].is_string() ? from[key].get<std::string>() : std::string();
    };
    const std::string asked = picture(text(question, "question"));
    const bool compared = std::any_of(question["options"].begin(), question["options"].end(), [&text](const cluster::Json& o) {return !text(o, "preview").empty();});
    for (cluster::Json& option: question["options"]) {
        if (!option.is_object() || (option.contains("preview") && !(option["preview"].is_string() && option["preview"].get<std::string>().empty()))) continue;
        std::string found = picture(text(option, "label") + "\n" + text(option, "description"));
        if (found.empty() && !compared) found = asked; // the options have previews of their own: the picture of the question stays a link
        if (!found.empty()) option["preview"] = cluster::Json{{"type", "image"}, {"path", found}}.dump(-1, ' ', false, cluster::JSON_LENIENT);
    }
}
