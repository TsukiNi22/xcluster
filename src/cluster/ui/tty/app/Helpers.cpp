/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Helpers.cpp

File Description:
##  Terminal front-end: its free helpers (colours, code highlight, the texts of a question, the terminal modes)
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/app/TtyUi.hpp"

//----------------------------------------------------------------//
/* TOOLS */
ftxui::Color cluster::tty_ui::hex_(const std::string& hex)
{
    if (hex.size() != 7 || hex[0] != '#') return ftxui::Color::Default;
    const std::function<std::uint8_t(const std::size_t)> byte = [&](const std::size_t i) {return static_cast<std::uint8_t>(std::stoi(hex.substr(i, 2), nullptr, 16));};
    return ftxui::Color::RGB(byte(1), byte(3), byte(5));
}

std::uint32_t cluster::tty_ui::rgb_(const std::string& hex, const std::uint32_t fallback)
{
    if (hex.size() != 7 || hex[0] != '#') return fallback;
    try {
        return static_cast<std::uint32_t>(std::stoul(hex.substr(1), nullptr, 16));
    } catch (const std::exception&) {
        return fallback;
    }
}

std::vector<cluster::Cell> cluster::tty_ui::highlight_(const std::string& line, const std::string& language, const CodePalette& p, bool& inComment)
{
    // a light tokenizer: comments, strings, numbers, keywords, types (C-like: capitalized), calls; by family of language
    static const std::set<std::string> clike = {"if", "else", "for", "while", "do", "switch", "case", "default", "break", "continue", "return", "goto",
        "class", "struct", "enum", "union", "namespace", "using", "typedef", "template", "typename", "public", "private", "protected", "virtual", "override",
        "final", "static", "const", "constexpr", "consteval", "inline", "extern", "volatile", "mutable", "explicit", "friend", "operator", "new", "delete",
        "try", "catch", "throw", "noexcept", "auto", "void", "bool", "char", "int", "long", "short", "float", "double", "unsigned", "signed", "true", "false",
        "nullptr", "this", "sizeof", "static_cast", "dynamic_cast", "reinterpret_cast", "const_cast", "co_await", "co_return", "co_yield", "concept",
        "requires", "import", "export", "package", "interface", "implements", "extends", "function", "var", "let", "fn", "pub", "impl", "trait", "mod",
        "use", "match", "mut", "ref", "self", "Self", "loop", "where", "async", "await", "yield", "func", "go", "defer", "chan", "select", "type", "null",
        "undefined", "instanceof", "typeof", "in", "of", "from", "as", "is", "super", "#include", "#define", "#ifndef", "#ifdef", "#endif", "#pragma", "#if", "#else"};
    static const std::set<std::string> python = {"def", "class", "if", "elif", "else", "for", "while", "return", "import", "from", "as", "with", "try", "except",
        "finally", "raise", "pass", "break", "continue", "lambda", "yield", "global", "nonlocal", "in", "is", "not", "and", "or", "None", "True", "False",
        "async", "await", "assert", "del", "match", "case", "self"};
    static const std::set<std::string> shell = {"if", "then", "else", "elif", "fi", "for", "while", "until", "do", "done", "case", "esac", "in", "function",
        "return", "local", "export", "readonly", "declare", "set", "unset", "source", "echo", "cd", "exit", "shift", "true", "false"};
    std::string lang = language;
    std::transform(lang.begin(), lang.end(), lang.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
    const bool py = lang == "python" || lang == "py";
    const bool sh = lang == "sh" || lang == "bash" || lang == "zsh" || lang == "shell" || lang == "console" || lang == "fish";
    const bool data = lang == "json" || lang == "yaml" || lang == "yml" || lang == "toml" || lang == "ini";
    const bool hashComment = py || sh || lang == "yaml" || lang == "yml" || lang == "toml" || lang == "ini" || lang == "cmake" || lang == "make" || lang == "ruby";
    const bool plain = lang.empty() || lang == "text" || lang == "txt" || lang == "md" || lang == "markdown" || lang == "diff" || lang == "log";
    const std::set<std::string>& keywords = py ? python : sh ? shell : clike;
    std::vector<cluster::Cell> out;
    const std::function<void(const std::string&, std::uint32_t)> put = [&out](const std::string& text, const std::uint32_t color) {
        if (text.empty()) return;
        if (!out.empty() && out.back().fg == color) out.back().text += text;
        else out.push_back({text, color, 0, true, false});
    };
    if (plain) {
        const std::uint32_t color = lang == "diff" && line.starts_with("+") ? p.string : lang == "diff" && line.starts_with("-") ? 0xf7768e
            : lang == "diff" && line.starts_with("@@") ? p.keyword : p.text;
        put(line, color);
        return out;
    }
    std::size_t i = 0;
    while (i < line.size()) {
        if (inComment) { // inside /* ... */
            const std::size_t end = line.find("*/", i);
            put(line.substr(i, end == std::string::npos ? std::string::npos : end + 2 - i), p.comment);
            if (end == std::string::npos) return out;
            inComment = false;
            i = end + 2;
            continue;
        }
        const char c = line[i];
        if (!hashComment && !data && line.compare(i, 2, "/*") == 0) {
            inComment = true;
            continue;
        }
        if ((!hashComment && !data && line.compare(i, 2, "//") == 0) || (hashComment && c == '#' && !(sh && i > 0 && line[i - 1] == '$'))) {
            put(line.substr(i), p.comment);
            return out;
        }
        if (c == '"' || c == '\'' || c == '`') {
            std::size_t end = i + 1;
            while (end < line.size() && line[end] != c) end += line[end] == '\\' ? 2 : 1;
            end = std::min(line.size(), end + 1);
            put(line.substr(i, end - i), data && line.find(':', end) != std::string::npos && c == '"' ? p.keyword : p.string);
            i = end;
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(c)) && (i == 0 || !std::isalnum(static_cast<unsigned char>(line[i - 1])))) {
            std::size_t end = i;
            while (end < line.size() && (std::isalnum(static_cast<unsigned char>(line[end])) || line[end] == '.' || line[end] == '_')) ++end;
            put(line.substr(i, end - i), p.number);
            i = end;
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_' || (c == '#' && !hashComment) || (c == '$' && sh)) {
            std::size_t end = i + 1;
            while (end < line.size() && (std::isalnum(static_cast<unsigned char>(line[end])) || line[end] == '_' || (sh && line[end] == '-'))) ++end;
            const std::string word = line.substr(i, end - i);
            std::size_t after = end;
            while (after < line.size() && line[after] == ' ') ++after;
            const std::uint32_t color = keywords.contains(word) ? p.keyword : c == '$' ? p.number
                : (data && (word == "true" || word == "false" || word == "null")) ? p.number
                : after < line.size() && line[after] == '(' ? p.function
                : !py && !sh && std::isupper(static_cast<unsigned char>(c)) ? p.type : p.text;
            put(word, color);
            i = end;
            continue;
        }
        put(std::string(1, c), p.text);
        ++i;
    }
    return out;
}

double cluster::tty_ui::luminance_(const std::string& hex)
{
    // WCAG relative luminance of "#rrggbb"
    if (hex.size() != 7 || hex[0] != '#') return 0.0;
    double sum = 0.0;
    const double weight[3] = {0.2126, 0.7152, 0.0722};
    for (int k = 0; k < 3; ++k) {
        const double v = std::stoi(hex.substr(1 + 2 * static_cast<std::size_t>(k), 2), nullptr, 16) / 255.0;
        sum += weight[k] * (v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4));
    }
    return sum;
}

double cluster::tty_ui::contrast_(const std::string& a, const std::string& b)
{
    const double la = luminance_(a);
    const double lb = luminance_(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

std::string cluster::tty_ui::blend_(const std::string& a, const std::string& b, const double part)
{
    // a over b, part of a (0..1): "#rrggbb"
    if (a.size() != 7 || b.size() != 7) return b;
    std::string out = "#";
    for (std::size_t i = 1; i < 7; i += 2) {
        const int x = std::stoi(a.substr(i, 2), nullptr, 16);
        const int y = std::stoi(b.substr(i, 2), nullptr, 16);
        const int mixed = static_cast<int>(x * part + y * (1.0 - part) + 0.5);
        const char digits[] = "0123456789abcdef";
        out += digits[mixed / 16];
        out += digits[mixed % 16];
    }
    return out;
}

cluster::tty_ui::Theme cluster::tty_ui::make_theme_(const cluster::Style& style)
{
    return {hex_(style.bg), hex_(style.surface), hex_(style.text), hex_(style.muted), hex_(style.accent), hex_(style.border),
        hex_(style.ok), hex_(style.warn), hex_(style.error), style.dark,
        hex_(contrast_(style.ok, style.bg) >= contrast_(style.ok, style.text) ? style.bg : style.text), hex_(style.dark ? "#bb8cf2" : "#8a3fb5"),
        hex_(blend_(style.accent, style.surface, 0.24))};
}

std::size_t cluster::tty_ui::width_(const std::string& text)
{
    // display width: ASCII counted at once, else the cells of the terminal (a CJK letter or an emoji takes two, a mark none)
    if (std::all_of(text.begin(), text.end(), [](const char c) {return (static_cast<unsigned char>(c) & 0x80) == 0;})) return text.size();
    return static_cast<std::size_t>(std::max(0, ftxui::string_width(text)));
}

std::vector<std::string> cluster::tty_ui::wrap_(const std::string& text, const std::size_t width, std::vector<std::string>* joins,
    const std::vector<std::uint8_t>* marks, std::vector<std::vector<std::uint8_t>>* lineMarks)
{
    // joins: what was between a line and the previous one ("\n", " " for a break on a space, "" else): copy back; marks: a value per byte
    // of the text, lineMarks gets them per byte of each line (a tab: its 4 spaces)
    std::vector<std::string> lines;
    const std::size_t max = std::max<std::size_t>(width, 10);
    const bool marked = marks != nullptr && lineMarks != nullptr && marks->size() == text.size();
    std::string line;
    std::vector<std::uint8_t> lineMark;
    std::size_t size = 0;
    std::string join = "\n";
    const std::function<void(std::string, const std::string&)> push = [&](std::string done, const std::string& next) {
        if (marked) lineMarks->emplace_back(lineMark.begin(), lineMark.begin() + static_cast<std::ptrdiff_t>(std::min(done.size(), lineMark.size())));
        lines.push_back(std::move(done));
        if (joins) joins->push_back(join);
        join = next;
    };

    for (std::size_t i = 0; i <= text.size(); ++i) {
        if (i == text.size() || text[i] == '\n') {
            push(line, "\n");
            line.clear();
            lineMark.clear();
            size = 0;
            continue;
        }
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == '\t') {
            line += "    ";
            if (marked) lineMark.insert(lineMark.end(), 4, (*marks)[i]);
            size += 4;
            continue;
        }
        if ((c & 0xC0) != 0x80 && size >= max) {
            // break on the last space when there is one
            const std::size_t space = line.rfind(' ');
            if (space != std::string::npos && space > line.size() / 2) {
                const std::vector<std::uint8_t> rest = marked ? std::vector<std::uint8_t>(lineMark.begin() + static_cast<std::ptrdiff_t>(space + 1), lineMark.end()) : std::vector<std::uint8_t>();
                push(line.substr(0, space), " ");
                line = line.substr(space + 1);
                lineMark = rest;
                size = width_(line);
            } else {
                push(line, "");
                line.clear();
                lineMark.clear();
                size = 0;
            }
        }
        line += text[i];
        if (marked) lineMark.push_back((*marks)[i]);
        if ((c & 0xC0) != 0x80) ++size;
    }
    return lines;
}

char cluster::tty_ui::home_end_(const ftxui::Event& event)
{
    // Home / End as the terminals send them (xterm, VT220, tmux, application mode), Shift+: selection; 0: neither
    static const std::map<std::string, char> keys = {{"\x1b[H", 'H'}, {"\x1bOH", 'H'}, {"\x1b[1~", 'H'}, {"\x1b[7~", 'H'}, {"\x1b[1;2H", 'H'}, // xstyle: ignore LU-ANSI (read)
        {"\x1b[F", 'F'}, {"\x1bOF", 'F'}, {"\x1b[4~", 'F'}, {"\x1b[8~", 'F'}, {"\x1b[1;2F", 'F'}}; // xstyle: ignore LU-ANSI (read)
    auto it = keys.find(event.input());
    return it == keys.end() ? 0 : it->second;
}

std::vector<std::string> cluster::tty_ui::lines_(const std::string& text, const std::size_t most)
{
    std::vector<std::string> lines;
    std::size_t start = 0;
    for (std::size_t nl = text.find('\n'); nl != std::string::npos && lines.size() < most; nl = text.find('\n', start)) {
        lines.push_back(text.substr(start, nl - start));
        start = nl + 1;
    }
    if (lines.size() < most) lines.push_back(text.substr(start));
    return lines;
}

std::size_t cluster::tty_ui::hidden_lines_(const std::string& text)
{
    // the lines past the first TEXT_LINES of a text (megabytes of line breaks: each one a row of the transcript, at every frame)
    const std::size_t all = static_cast<std::size_t>(std::count(text.begin(), text.end(), '\n')) + 1;
    return all > TEXT_LINES ? all - TEXT_LINES : 0;
}

// The output of the interface: every frame of ftxui (and its other writes) sent in one write, inside a synchronized
// update (DEC 2026: the terminal shows it at once) with the cursor hidden while it is drawn (shown again by the frame
// at its place): no flicker, no cursor running over the screen. A frame identical to the one before is not written at
// all: the refresh timers redraw it every second (or every 40 ms while animated), and the hide / show of the cursor
// around each of them restarted its blink
// a turn running with nothing answered yet (sending): no text, thinking, tool or display after its prompt
bool cluster::tty_ui::unanswered_(const cluster::Snapshot& snap)
{
    if (snap.state != cluster::State::Working) return false;
    for (auto it = snap.entries.rbegin(); it != snap.entries.rend(); ++it) {
        if (it->kind == cluster::EntryKind::User) return true;
        if (it->kind != cluster::EntryKind::System && it->kind != cluster::EntryKind::Error) return false;
    }
    return false;
}

// the terminal page: the desktop of the computer is not the device's; the tools of its clipboard (wl-copy, xclip, xsel) and of its windows look at these, in any code of this
// process. Before main: never under the threads that read the environment
_ctor void cluster::tty_ui::web_tty_no_desktop_(void)
{
    if (std::getenv("XCLUSTER_WEB_TTY") == nullptr) return;
    ::unsetenv("WAYLAND_DISPLAY");
    ::unsetenv("DISPLAY");
}

void cluster::tty_ui::osc_copy_(const std::string& text)
{
    // the clipboard of the terminal (over ssh too)
    const std::string osc = "\x1b]52;c;" + utils::smanip::codec::Base64Codec().encode(text) + "\a";
    (void)!::write(STDOUT_FILENO, osc.data(), osc.size());
}

bool cluster::tty_ui::paste_key_(const ftxui::Event& event)
{
    // the keys that read the clipboard of the computer in any text (the Paste of cluster::editing_key): Ctrl+V, Ctrl+Shift+V as the terminals send them
    static const std::set<std::string> keys = {"\x16", "\x1b[118;6u", "\x1b[86;6u", "\x1b[27;6;118~", "\x1b[27;6;86~"}; // xstyle: ignore LU-ANSI (read, not written)
    return keys.contains(event.input());
}

std::string cluster::tty_ui::pasted_field_(const std::string& text, const bool lines)
{
    // what a text field takes of a paste: a line (or its line breaks kept), no control character (these are keys: a field never replays them), C1 ones too
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == '\n' || c == '\t') out += c == '\n' && lines ? '\n' : ' ';
        else if (c == 0xC2 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) < 0xA0) ++i;
        else if (c >= 0x20 && c != 0x7F) out += text[i];
    }
    return out;
}

std::size_t cluster::tty_ui::byte_at_(const std::string& line, const int column)
{
    std::size_t at = 0;
    for (int c = 0; at < line.size() && c < column; ++c) {
        ++at;
        while (at < line.size() && (static_cast<unsigned char>(line[at]) & 0xC0) == 0x80)
            ++at;
    }
    return at;
}

std::string cluster::tty_ui::code_slice_(const std::string& raw, const int from, const int to)
{
    // the part of a code line (tabs kept) drawn on the cells [from, to) (a tab is drawn as 4 cells, a character as 1)
    std::string out;
    int column = 0;
    for (std::size_t at = 0; at < raw.size() && column < to;) {
        std::size_t end = at + 1;
        while (end < raw.size() && (static_cast<unsigned char>(raw[end]) & 0xC0) == 0x80)
            ++end;
        const int size = raw[at] == '\t' ? 4 : 1;
        if (column + size > from) out += raw.substr(at, end - at);
        column += size;
        at = end;
    }
    return out;
}

// a markdown line in plain text: its **, __ and ` out, [text](url) -> text (url); no regex (drawn at every frame, every line)
std::string cluster::tty_ui::plain_md_(const std::string& line)
{
    if (line.find_first_of("*_`[") == std::string::npos) return line;
    std::string out;
    out.reserve(line.size());
    std::size_t close = 0; // the next ] and the next ) kept from one [ to the other: 800000 [ on a line are one search, not one per [ at every frame
    std::size_t end = 0;
    bool bold = false;  // inside __x__
    bool name = false;  // inside a name that holds __
    for (std::size_t i = 0; i < line.size(); ++i) {
        if (line.compare(i, 2, "__") == 0 && !bold && i > 0 && (std::isalnum(static_cast<unsigned char>(line[i - 1])) || line[i - 1] == '/' || line[i - 1] == '_')) { // a name: src/__init__.py
            out += "__";
            ++i;
            name = true;
            continue;
        }
        if (line.compare(i, 2, "__") == 0 && name) {
            out += "__";
            ++i;
            name = false;
            continue;
        }
        if (line.compare(i, 2, "**") == 0 || line.compare(i, 2, "__") == 0) {
            if (line[i] == '_') bold = !bold;
            ++i;
            continue;
        }
        if (std::isspace(static_cast<unsigned char>(line[i]))) name = false;
        if (line[i] == '`') continue;
        if (line[i] == '[') {
            if (close <= i) close = line.find(']', i + 1);
            const bool link = close != std::string::npos && close + 1 < line.size() && line[close + 1] == '(';
            if (link && end < close + 2) end = line.find(')', close + 2);
            if (link && end != std::string::npos && close > i + 1 && end > close + 2) {
                out += plain_md_(line.substr(i + 1, close - i - 1)) + " (" + line.substr(close + 2, end - close - 2) + ")";
                i = end;
                continue;
            }
        }
        out.push_back(line[i]);
    }
    return out;
}

std::string cluster::tty_ui::cut_(const std::string& line, const std::size_t columns)
{
    // a line cut to its first columns, its spaces kept (an indentation, an alignment), … when cut
    if (width_(line) <= columns || columns == 0) return line;
    return line.substr(0, byte_at_(line, static_cast<int>(columns) - 1)) + "…";
}

std::string cluster::tty_ui::key_name_(const ftxui::Event& event)
{
    // ftxui::Event -> "Ctrl+K", "Alt+X", "F5", "Escape", "Tab"
    static const std::vector<std::pair<ftxui::Event, std::string>> specials = {
        {ftxui::Event::F1, "F1"}, {ftxui::Event::F2, "F2"}, {ftxui::Event::F3, "F3"}, {ftxui::Event::F4, "F4"}, {ftxui::Event::F5, "F5"}, {ftxui::Event::F6, "F6"},
        {ftxui::Event::F7, "F7"}, {ftxui::Event::F8, "F8"}, {ftxui::Event::F9, "F9"}, {ftxui::Event::F10, "F10"}, {ftxui::Event::F11, "F11"}, {ftxui::Event::F12, "F12"},
        {ftxui::Event::Escape, "Escape"}, {ftxui::Event::Tab, "Tab"}, {ftxui::Event::TabReverse, "Shift+Tab"},
    };
    for (const auto &[special, name]: specials)
        if (event == special) return name;
    const std::string& input = event.input();
    static const std::map<std::string, std::string> pages = {{"\x1b[5;2~", "Shift+PageUp"}, {"\x1b[6;2~", "Shift+PageDown"}, {"\x1b[1;5H", "Ctrl+Home"}, {"\x1b[1;5F", "Ctrl+End"}, // xstyle: ignore LU-ANSI (read)
        {"\x1b[7;5~", "Ctrl+Home"}, {"\x1b[8;5~", "Ctrl+End"}, // xstyle: ignore LU-ANSI (read)
        {"\x1b[13;2u", "Shift+Enter"}, {"\x1b[27;2;13~", "Shift+Enter"}, // xstyle: ignore LU-ANSI (read)
        {"\x1b[1;3A", "Alt+Up"}, {"\x1b[1;3B", "Alt+Down"}, {"\x1b[1;3C", "Alt+Right"}, {"\x1b[1;3D", "Alt+Left"}, {"\x1b\x1b[A", "Alt+Up"}, {"\x1b\x1b[B", "Alt+Down"}, // xstyle: ignore LU-ANSI (read)
        {"\x1b\x1b[C", "Alt+Right"}, {"\x1b\x1b[D", "Alt+Left"}, {"\x1b[5;3~", "Alt+PageUp"}, {"\x1b[6;3~", "Alt+PageDown"}, {"\x1b\x1b[5~", "Alt+PageUp"}, // xstyle: ignore LU-ANSI (read)
        {"\x1b\x1b[6~", "Alt+PageDown"}, {"\x1b[1;3H", "Alt+Home"}, {"\x1b[1;3F", "Alt+End"}, {"\x1b[7;3~", "Alt+Home"}, {"\x1b[8;3~", "Alt+End"}, // xstyle: ignore LU-ANSI (read)
        {"\x1b\x1b[H", "Alt+Home"}, {"\x1b\x1b[F", "Alt+End"}}; // xstyle: ignore LU-ANSI (read)
    if (pages.contains(input)) return pages.at(input);
    if (input.size() == 1 && input[0] >= 1 && input[0] <= 26 && input[0] != 9 && input[0] != 10 && input[0] != 13)
        return std::string("Ctrl+") + static_cast<char>('A' + input[0] - 1);
    if (input.size() == 2 && input[0] == 27 && std::isalnum(static_cast<unsigned char>(input[1])))
        return std::string("Alt+") + static_cast<char>(std::toupper(static_cast<unsigned char>(input[1])));

    // the function keys with modifiers: "ESC[21;3~" (Alt+F10), "ESC[1;5P" (Ctrl+F1), and Alt sent as a leading ESC ("ESC ESC[21~")
    {
        static const std::map<int, int> tilde = {{11, 1}, {12, 2}, {13, 3}, {14, 4}, {15, 5}, {17, 6}, {18, 7}, {19, 8}, {20, 9}, {21, 10}, {23, 11}, {24, 12}};
        static const std::regex modTilde("^\x1b\\[(\\d+);(\\d+)~$");
        static const std::regex modSs3("^\x1b\\[1;(\\d+)([PQRS])$");
        static const std::regex altTilde("^\x1b\x1b\\[(\\d+)~$");
        static const std::regex altSs3("^\x1b\x1bO([PQRS])$");
        std::smatch found;
        int number = 0;
        int modifier = 1;
        if (std::regex_match(input, found, modTilde) && tilde.contains(std::stoi(found[1].str()))) {
            number = tilde.at(std::stoi(found[1].str()));
            modifier = std::stoi(found[2].str());
        } else if (std::regex_match(input, found, modSs3)) {
            number = 1 + (found[2].str()[0] - 'P');
            modifier = std::stoi(found[1].str());
        } else if (std::regex_match(input, found, altTilde) && tilde.contains(std::stoi(found[1].str()))) {
            number = tilde.at(std::stoi(found[1].str()));
            modifier = 3;
        } else if (std::regex_match(input, found, altSs3)) {
            number = 1 + (found[1].str()[0] - 'P');
            modifier = 3;
        }
        if (number > 0 && modifier >= 2) {
            const int bits = modifier - 1;
            return std::string(bits & 4 ? "Ctrl+" : "") + (bits & 1 ? "Shift+" : "") + (bits & 2 ? "Alt+" : "") + "F" + std::to_string(number);
        }
    }

    // Extended sequences (terminals that tell the modifiers apart): CSI u "ESC[<code>;<mods>u" and xterm
    // modifyOtherKeys "ESC[27;<mods>;<code>~" -> "Ctrl+Shift+T", "Alt+X"...
    static const std::regex csiU("^\x1b\\[(\\d+);(\\d+)u$");
    static const std::regex otherKeys("^\x1b\\[27;(\\d+);(\\d+)~$");
    std::smatch match;
    int code = 0;
    int mods = 0;
    if (std::regex_match(input, match, csiU)) {
        code = std::stoi(match[1].str());
        mods = std::stoi(match[2].str());
    } else if (std::regex_match(input, match, otherKeys)) {
        mods = std::stoi(match[1].str());
        code = std::stoi(match[2].str());
    }
    if (code <= 32 || code >= 127 || mods < 2) return "";
    const int bits = mods - 1;
    return std::string(bits & 4 ? "Ctrl+" : "") + (bits & 1 ? "Shift+" : "") + (bits & 2 ? "Alt+" : "")
        + static_cast<char>(std::toupper(static_cast<unsigned char>(code)));
}

std::optional<cluster::tty_ui::Arrow> cluster::tty_ui::arrow_(const ftxui::Event& event)
{
    // plain arrows, and "ESC[1;<mods><A-D>" (2 Shift, 5 Ctrl, 6 Ctrl+Shift)
    if (event == ftxui::Event::ArrowLeft) return Arrow{-1, 0, false, false};
    if (event == ftxui::Event::ArrowRight) return Arrow{1, 0, false, false};
    if (event == ftxui::Event::ArrowUp) return Arrow{0, -1, false, false};
    if (event == ftxui::Event::ArrowDown) return Arrow{0, 1, false, false};
    const std::string& input = event.input();
    if (input.size() != 6 || !input.starts_with("\x1b[1;")) return std::nullopt; // xstyle: ignore LU-ANSI (read, not written)
    const int mods = input[4] - '1';
    const char key = input[5];
    Arrow arrow{key == 'D' ? -1 : key == 'C' ? 1 : 0, key == 'A' ? -1 : key == 'B' ? 1 : 0, (mods & 1) != 0, (mods & 4) != 0};
    if (arrow.dx == 0 && arrow.dy == 0) return std::nullopt;
    return arrow;
}

std::vector<std::vector<cluster::tty_ui::Cell>> cluster::tty_ui::chafa_(const std::string& path, const int columns, const int rows)
{
    // chafa: block / border / sextant symbols in true colors (a far finer preview than half blocks)
    const cluster::Captured out = cluster::capture({"chafa", "--format", "symbols", "--colors", "full", "--animate", "off", "--polite", "on", "--work", "9",
        "--size", std::to_string(columns) + "x" + std::to_string(rows), path}, "", 10);
    std::vector<std::vector<Cell>> lines;
    if (out.code != 0) return lines;
    std::optional<ftxui::Color> fg;
    std::optional<ftxui::Color> bg;
    bool inverse = false;
    std::vector<Cell> line;
    const std::string& text = out.out;
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] == '\x1b' && i + 1 < text.size() && text[i + 1] == '[') { // xstyle: ignore LU-ANSI (read, not written)
            std::size_t end = i + 2;
            while (end < text.size() && !(text[end] >= '@' && text[end] <= '~'))
                ++end;
            if (end < text.size() && text[end] == 'm') {
                const std::vector<std::string> params = cluster::split(text.substr(i + 2, end - i - 2), ';');
                for (std::size_t p = 0; p < params.size(); ++p) {
                    const int code = params[p].empty() ? 0 : std::atoi(params[p].c_str());
                    if (code == 0) {
                        fg.reset();
                        bg.reset();
                        inverse = false;
                    } else if ((code == 38 || code == 48) && p + 4 < params.size() && params[p + 1] == "2") {
                        const ftxui::Color color = ftxui::Color::RGB(static_cast<std::uint8_t>(std::atoi(params[p + 2].c_str())),
                            static_cast<std::uint8_t>(std::atoi(params[p + 3].c_str())), static_cast<std::uint8_t>(std::atoi(params[p + 4].c_str())));
                        (code == 38 ? fg : bg) = color;
                        p += 4;
                    } else if (code == 39) fg.reset();
                    else if (code == 49) bg.reset();
                    else if (code == 7) inverse = true;
                    else if (code == 27) inverse = false;
                }
            }
            i = end + 1;
            continue;
        }
        if (text[i] == '\n') {
            lines.push_back(std::move(line));
            line.clear();
            ++i;
            continue;
        }
        std::size_t next = i + 1;
        while (next < text.size() && (static_cast<unsigned char>(text[next]) & 0xC0) == 0x80)
            ++next;
        line.push_back({text.substr(i, next - i), inverse ? bg : fg, inverse ? fg : bg});
        i = next;
    }
    if (!line.empty()) lines.push_back(std::move(line));
    return lines;
}

const cluster::tty_ui::Preview& cluster::tty_ui::preview_(const std::string& path, const int columns, const int rows, const bool chafa)
{
    // image -> columns x rows characters: the pixels (magick) drawn with half blocks, or the symbols of chafa
    static std::map<std::string, Preview> cache;
    const std::string key = path + "@" + std::to_string(columns) + "x" + std::to_string(rows) + (chafa ? "c" : "b");
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    Preview preview;
    // a file: its name given to these tools can be a command for them (magick reads "|cmd", "ephemeral:..."), and the name of an image can come from a prompt taken back
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) return cache.emplace(key, preview).first->second;
    if (chafa) preview.cells = chafa_(path, columns, rows);
    if (!preview.cells.empty()) return cache.emplace(key, preview).first->second;
    const cluster::Captured out = cluster::capture({"magick", path, "-resize", std::to_string(columns) + "x" + std::to_string(rows * 2), "-depth", "8", "ppm:-"}, "", 10);
    std::istringstream in(out.out);
    std::string magic;
    int max = 0;
    in >> magic >> preview.width >> preview.height >> max;
    in.get();
    if (magic == "P6" && preview.width > 0 && preview.height > 0) {
        preview.rgb.resize(static_cast<std::size_t>(preview.width * preview.height * 3));
        in.read(reinterpret_cast<char*>(preview.rgb.data()), static_cast<std::streamsize>(preview.rgb.size()));
    } else {
        preview.width = 0;
    }
    return cache.emplace(key, preview).first->second;
}

ftxui::Elements cluster::tty_ui::preview_rows_(const Preview& image)
{
    // the rows of a picture: the symbols of chafa, else the pixels in half blocks (none: no row)
    ftxui::Elements rows;
    for (const std::vector<Cell>& cells: image.cells) {
        ftxui::Elements parts;
        for (const Cell& cell: cells) {
            ftxui::Element part = ftxui::text(cell.glyph);
            if (cell.fg) part = part | ftxui::color(*cell.fg);
            if (cell.bg) part = part | ftxui::bgcolor(*cell.bg);
            parts.push_back(part);
        }
        rows.push_back(ftxui::hbox(std::move(parts)));
    }
    if (!image.cells.empty()) return rows;
    for (int y = 0; y < image.height; y += 2) {
        ftxui::Elements parts;
        for (int x = 0; x < image.width; ++x) {
            const std::size_t top = static_cast<std::size_t>((y * image.width + x) * 3);
            const std::size_t bottom = static_cast<std::size_t>((std::min(y + 1, image.height - 1) * image.width + x) * 3);
            parts.push_back(ftxui::text("▀") | ftxui::color(ftxui::Color::RGB(image.rgb[top], image.rgb[top + 1], image.rgb[top + 2]))
                | ftxui::bgcolor(ftxui::Color::RGB(image.rgb[bottom], image.rgb[bottom + 1], image.rgb[bottom + 2])));
        }
        rows.push_back(ftxui::hbox(std::move(parts)));
    }
    return rows;
}

ftxui::Color cluster::tty_ui::context_color_(const std::string& id, const Theme& theme)
{
    // the colour of a part of the context (the one of every interface)
    const std::string hex = cluster::context_color(id);
    return hex.empty() ? theme.text : hex_(hex);
}

std::string cluster::tty_ui::state_mark_(const cluster::State state)
{
    switch (state) {
        case cluster::State::Working: return "●";
        case cluster::State::Waiting: return "!";
        case cluster::State::Error: return "x";
        case cluster::State::Remote: return "R";
        case cluster::State::Stopped: return "-";
        case cluster::State::Starting: return "○";
        case cluster::State::Idle: return "○";
    }
    return "?";
}

void cluster::tty_ui::terminal_fatal_(const int signal)
{
    terminal_reset_();
    (void)std::signal(signal, SIG_DFL);
    (void)::raise(signal);
}

void cluster::tty_ui::terminal_fatal_install_(void)
{
    for (const int signal: {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL})
        (void)std::signal(signal, terminal_fatal_);
}

cluster::Json cluster::tty_ui::ask_question_(const cluster::Json& given)
{
    // a question as an agent wrote it (questions: [1], options as strings, a number for its text), in the one shape drawn and read here: its texts are strings, as many
    // options as the core counts (a primitive counts as one, its members for an object), each one an object; never the whole screen lost, its Esc always reached
    cluster::Json q = {{"options", cluster::Json::array()}, {"multiSelect", false}};
    if (!given.is_object()) {
        q["question"] = ask_text_(given);
        return q;
    }
    for (const char* key: {"question", "header", "category", "category_about"}) // its category: the tool ask sorted them in categories (their menu)
        if (given.contains(key)) q[key] = ask_text_(given[key]);
    q["multiSelect"] = given.contains("multiSelect") && given["multiSelect"].is_boolean() && given["multiSelect"].get<bool>();
    if (!given.contains("options")) return q;
    for (const cluster::Json& option: given["options"]) {
        cluster::Json shown = {{"label", option.is_object() ? std::string() : ask_text_(option)}};
        if (option.is_object())
            for (const char* key: {"label", "description", "preview"})
                if (option.contains(key)) shown[key] = ask_text_(option[key]);
        q["options"].push_back(std::move(shown));
    }
    return q;
}
