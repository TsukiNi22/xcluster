/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file TtyUi.hpp

File Description:
##  The terminal front-end (FTXUI), private to src/cluster/ui/tty: its types, its helpers and the class
##  TtyUi, defined in the .cpp of this folder (one by part of the interface)
\**************************************************************/

#ifndef TTYUI_H
    #define TTYUI_H
    #define _Exception
    #define _Attribute
    #define _Encapsulation
    #define _SManip
    #include <utils/utils.hpp>                          // _cold, _nodiscard, utils::exception::*, utils::encapsulation::*, utils::smanip::*
    #include "cluster/ui/tty/RewindChooser.hpp"         // cluster::RewindResult, cluster::RewindChooser
    #include "cluster/ui/tty/TtyBackground.hpp"         // cluster::BackgroundView
    #include "cluster/session/Attachments.hpp"          // cluster::json, cluster::Attachment, cluster::attach_store, cluster::attach_file
    #include "cluster/ui/tty/LineEditor.hpp"            // cluster::Row, cluster::LineEditor, cluster::editing_key, cluster::LineColors
    #include "cluster/ui/tty/StashPopup.hpp"            // cluster::StashResult, cluster::StashPopup, cluster::append_draft
    #include "cluster/session/PromptNav.hpp"            // cluster::visual_row_of, cluster::VisualRow, cluster::VisualGoal, cluster::visual_move
    #include "cluster/desktop/Clipboard.hpp"            // cluster::Clipboard, cluster::clipboard_read
    #include "cluster/manager/Services.hpp"             // cluster::services, cluster::ServiceLine, cluster::service_act, cluster::service_summary, ...
    #include "cluster/ui/tty/TtyVision.hpp"             // cluster::VisionView
    #include "cluster/config/Settings.hpp"              // cluster::Setting, cluster::SettingKind, cluster::SettingsPage, cluster::settings_pages, ...
    #include "cluster/ui/tty/TtyGraph.hpp"              // cluster::GraphKind, cluster::GraphNode, cluster::Hit, cluster::GraphTone, ...
    #include "cluster/session/Display.hpp"              // cluster::Cell, cluster::took, cluster::resumable, cluster::display_bytes, ...
    #include "cluster/session/Context.hpp"              // cluster::context_cap
    #include "cluster/session/Session.hpp"              // cluster::Event, cluster::Session, cluster::Queued, cluster::Kind, ...
    #include "cluster/desktop/Machine.hpp"              // cluster::MachineProgress, cluster::ProfileQuestion, cluster::machine_days_old, cluster::projects, ...
    #include "cluster/session/Origin.hpp"               // cluster::origin_colors, cluster::prompt_origin, cluster::origin_color
    #include "cluster/session/Reveal.hpp"               // cluster::State, cluster::Frame, cluster::Reveal
    #include "cluster/app/StartMenu.hpp"                // cluster::Kind
    #include "cluster/ask/AskLayout.hpp"                // cluster::flow_rows, cluster::ask_rooms, cluster::AskRooms, cluster::AskWindow, ...
    #include "cluster/tools/Plugins.hpp"                // cluster::plugin_kind
    #include "cluster/desktop/Icons.hpp"                // cluster::Face, cluster::AppFace, cluster::dock_badge
    #include "cluster/app/Showcase.hpp"                 // cluster::showcase
    #include "cluster/usage/Usage.hpp"                  // cluster::File, cluster::live_total, cluster::running_cost, cluster::percent_label
    #include "cluster/usage/Stats.hpp"                  // cluster::stats_note
    #include "cluster/base/Worker.hpp"                  // cluster::Worker
    #include "cluster/ui/Actions.hpp"                   // cluster::key_action, cluster::Action, cluster::actions, cluster::SessionCard, ...
    #include "cluster/base/Tools.hpp"                   // cluster::one_line, cluster::trim, cluster::split, cluster::short_path, ...
    #include "cluster/base/Paths.hpp"                   // cluster::PathLink, cluster::path_links, cluster::path_url, cluster::PathOpen, ...
    #include "cluster/ui/Simple.hpp"                    // cluster::simple_on, cluster::simple_lang, cluster::simple_word, cluster::simple_fill, ...
    #include "cluster/ui/Editor.hpp"                    // cluster::VimMode, cluster::CompletionKind, cluster::Candidate, cluster::Atom, ...
    #include "cluster/base/Cron.hpp"                    // cluster::schedule_rule, cluster::planned_schedules, cluster::task_traits
    #include "cluster/app/Name.hpp"                     // cluster::display_name, cluster::display_named, cluster::display_version
    #include "cluster/app/Docs.hpp"                     // cluster::DocOpened, cluster::docs_open
    #include "cluster/app/Demo.hpp"                     // cluster::demo_enabled
    #include "cluster/app/Core.hpp"                     // cluster::start, cluster::stop, cluster::Command, cluster::App, ...
    #include "cluster/base/Git.hpp"                     // cluster::Git, cluster::GitInfo
    #include <ftxui/component/screen_interactive.hpp>   // ftxui::ScreenInteractive, ftxui::Loop
    #include <ftxui/component/component.hpp>            // ftxui::Button, ftxui::Component, ftxui::CatchEvent, ftxui::Renderer
    #include <ftxui/component/event.hpp>                // ftxui::Event
    #include <ftxui/component/mouse.hpp>                // ftxui::Mouse
    #include <ftxui/screen/terminal.hpp>                // ftxui::Terminal, ftxui::Dimensions
    #include <ftxui/screen/string.hpp>                  // ftxui::to_string, ftxui::string_width
    #include <ftxui/dom/elements.hpp>                   // ftxui::text, ftxui::color, ftxui::bold, ftxui::Element, ...
    #include <functional>                               // std::function, std::hash
    #include <termios.h>                                // termios, tcsetattr, tcgetattr
    #include <algorithm>                                // std::max, std::min, std::clamp, std::find_if, ...
    #include <unistd.h>                                 // read, close, write, access
    #include <optional>                                 // std::optional, std::nullopt
    #include <iostream>                                 // std::cout, std::cerr, std::cin
    #include <csignal>                                  // signal, kill, raise, sigaction
    #include <fstream>                                  // std::ifstream, std::ofstream
    #include <sstream>                                  // std::istringstream, std::ostringstream
    #include <numeric>                                  // std::accumulate, std::iota
    #include <memory>                                   // std::shared_ptr, std::make_shared
    #include <thread>                                   // std::this_thread, std::thread
    #include <cerrno>                                   // errno
    #include <atomic>                                   // std::atomic
    #include <chrono>                                   // std::chrono
    #include <limits>                                   // std::numeric_limits
    #include <deque>                                    // std::deque
    #include <regex>                                    // std::regex, std::regex_match, std::smatch
    #include <cmath>                                    // std::round, std::floor, std::ceil, std::abs, ...
    #include <set>                                      // std::set
    #include <map>                                      // std::map

namespace cluster::tty_ui { // namespace start
//----------------------------------------------------------------//
/* TYPES */

enum class Mode {Normal, Improve, Palette, Prompt, Message, Restore, Settings, History, Search, Machine, Profile, Question, WebApprove, WebDevices, QuitAsk, Form, Plugins, Graph, Rewind, Stash,
    Tree, Agents, Simple, Job, Helper, Vision};

// A row of the settings of the simple mode: a choice (←→), a switch (Space), a line to read, or one opening the full settings (Enter)
struct SimpleRow {
    std::string title;
    std::string help;
    std::string section;
    std::string key;
    std::vector<std::pair<std::string, std::string>> options;  // <value, label>; a switch: false / true
    std::string kind;                                           // choice | switch | info | full | docs
};

struct FormField {                     // a field of the form of a display, filled in its popup
    std::string name;
    std::string label;
    std::string type;                  // text | number | choice | bool | date
    std::vector<std::string> options;
    std::string value;
    std::set<std::string> off;          // a choice: its options not available here (greyed, skipped)
    std::map<std::string, std::string> about;   // a choice: a line under it for the option chosen
};

struct Theme {
    ftxui::Color bg;
    ftxui::Color surface;
    ftxui::Color text;
    ftxui::Color muted;
    ftxui::Color accent;
    ftxui::Color border;
    ftxui::Color ok;
    ftxui::Color warn;
    ftxui::Color error;
    bool dark = true;
    ftxui::Color okInk = ftxui::Color::Default;     // the text on a plate of the ok colour (bg or text: the more contrasted)
    ftxui::Color busy = ftxui::Color::Default;      // a session waiting on its background (its shells, tasks, agents): purple
    ftxui::Color pick = ftxui::Color::Default;      // the row chosen in a list: the accent faded into the surface
};

//----------------------------------------------------------------//
/* TOOLS */

_cold ftxui::Color hex_(const std::string& hex);

struct CodePalette {                  // the colours of the code boxes (from the theme)
    std::uint32_t text = 0xe6e7ea;
    std::uint32_t comment = 0x7f848e;
    std::uint32_t keyword = 0x7aa2f7;
    std::uint32_t string = 0x9ece6a;
    std::uint32_t number = 0xe0af68;
    std::uint32_t type = 0xe0af68;
    std::uint32_t function = 0x7dcfff;
    std::uint32_t surface = 0x24283b;   // the slots of a form
    std::uint32_t border = 0x3b4261;    // the box: its sides like its top and bottom
};

_cold std::uint32_t rgb_(const std::string& hex, const std::uint32_t fallback);

_cold std::vector<cluster::Cell> highlight_(const std::string& line, const std::string& language, const CodePalette& p, bool& inComment);

_nodiscard double luminance_(const std::string& hex);

_nodiscard double contrast_(const std::string& a, const std::string& b);

_cold std::string blend_(const std::string& a, const std::string& b, const double part);

_cold Theme make_theme_(const cluster::Style& style);

_cold std::size_t width_(const std::string& text);

_cold std::vector<std::string> wrap_(const std::string& text, const std::size_t width, std::vector<std::string>* joins = nullptr,
    const std::vector<std::uint8_t>* marks = nullptr, std::vector<std::vector<std::uint8_t>>* lineMarks = nullptr);

_cold char home_end_(const ftxui::Event& event);

inline constexpr std::size_t TEXT_LINES = 20000; // what a frame draws of a text (an answer, a code, a diff), rebuilt at each of them: far more than any real one

_cold std::vector<std::string> lines_(const std::string& text, const std::size_t most = std::string::npos);

_cold std::size_t hidden_lines_(const std::string& text);

// The output of the interface: every frame of ftxui (and its other writes) sent in one write, inside a synchronized
// update (DEC 2026: the terminal shows it at once) with the cursor hidden while it is drawn (shown again by the frame
// at its place): no flicker, no cursor running over the screen. A frame identical to the one before is not written at
// all: the refresh timers redraw it every second (or every 40 ms while animated), and the hide / show of the cursor
// around each of them restarted its blink
// a turn running with nothing answered yet (sending): no text, thinking, tool or display after its prompt
bool unanswered_(const cluster::Snapshot& snap);

class FrameOut: public std::streambuf {
    private:
        static constexpr std::size_t FRAME_MIN = 64; // under this size: a control sequence, always written

        std::string _buffer;
        std::string _last;                  // the last frame written
        std::atomic<bool> _same{false};     // the last frame came out as the one before: nothing written

    protected:
        int overflow(const int c) override;

        std::streamsize xsputn(const char* data, const std::streamsize size) override;

        int sync(void) override;

    public:
        _nodiscard bool same(void) const {return this->_same;};
};

inline constexpr int GRID_MIN_WIDTH = 38;   // a cell of the grid: its smallest size, the rows that do not fit scroll
inline constexpr int GRID_MIN_HEIGHT = 8;
inline constexpr int LIST_WIDTH = 30;       // the list of the sessions at the left
inline constexpr int PANELS_WIDTH = 37;     // the side panels of a session, their separator counted
inline constexpr int TRANSCRIPT_WIDTH = 40; // under this room left to the transcript, the side panels are not drawn
inline constexpr std::int64_t PASTE_GAP_MS = 30; // keys closer than this after an Enter: a paste, not typing
inline constexpr std::size_t PASTE_MAX = 64 * 1024 * 1024;  // a pasted text past this: cut (far more than any model reads, and never the memory of the computer)
inline constexpr std::size_t PASTE_TOLD = 64 * 1024;        // its popup told its size at each of these
inline constexpr std::int64_t PASTE_LOST_MS = 10000;        // its end never came (nothing of it for so long): it ends here, the keys are keys again
inline constexpr std::size_t PASTE_FIELD_MAX = 2000;        // a paste in a field of one line, in the chat of a question: what is kept of it
inline constexpr const char* NEW_FORM = "@new_session";     // the form of Ctrl+T (a form of no display): a new session, its kind and parent
inline constexpr std::size_t OSC_COPY_MAX = 256 * 1024;     // a text given to the clipboard of the terminal (OSC 52): what terminals take
inline constexpr std::size_t DISPLAY_ROWS = 400;            // what a frame draws of a display, rebuilt at each of them whatever its JSON holds (Ctrl+O: DISPLAY_ROWS_FULL): a few KB must never cost rows x columns
inline constexpr std::size_t DISPLAY_ROWS_FULL = 4000;
inline constexpr std::size_t TERMINAL_TAIL = 1024 * 1024;   // the output of a terminal display: its end
inline constexpr std::size_t DISPLAY_COLUMNS = 72;          // more than the widest terminal shows (500 cells, a cell of 4 and its borders)
inline constexpr const char* WEB_PASTE = "the clipboard of this computer is not read from the page: paste from your device (Ctrl+Shift+V, its menu)";

_nodiscard inline std::int64_t now_ms_(void) {return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();};

// the terminal page: the desktop of the computer is not the device's; the tools of its clipboard (wl-copy, xclip, xsel) and of its windows look at these, in any code of this
// process. Before main: never under the threads that read the environment
_ctor void web_tty_no_desktop_(void);

_cold void osc_copy_(const std::string& text);

_nodiscard bool paste_key_(const ftxui::Event& event);

_nodiscard std::string pasted_field_(const std::string& text, const bool lines);

_cold std::size_t byte_at_(const std::string& line, const int column);

_cold std::string code_slice_(const std::string& raw, const int from, const int to);

// a markdown line in plain text: its **, __ and ` out, [text](url) -> text (url); no regex (drawn at every frame, every line)
_cold std::string plain_md_(const std::string& line);

constexpr std::size_t PALETTE_TEXT = 74; // the columns of a title inside Ctrl+K (its box of 80, borders and margins out)

_cold std::string cut_(const std::string& line, const std::size_t columns);

_cold std::string key_name_(const ftxui::Event& event);

struct Arrow {
    int dx = 0;
    int dy = 0;
    bool shift = false;
    bool ctrl = false;
};

_cold std::optional<Arrow> arrow_(const ftxui::Event& event);

struct Cell {
    std::string glyph;
    std::optional<ftxui::Color> fg;
    std::optional<ftxui::Color> bg;
};

struct AskHelp {                       // a key of the question popup under its options: its line, its short form (a short screen)
    std::string said;
    std::string brief;                  // empty: left out of the short form
    ftxui::Decorator style;
    std::function<void(void)> act;      // empty: a text only
};

struct Preview {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgb;          // magick: pixels drawn with half blocks
    std::vector<std::vector<Cell>> cells;   // chafa: its symbols and colors
};

_cold std::vector<std::vector<Cell>> chafa_(const std::string& path, const int columns, const int rows);

_cold const Preview& preview_(const std::string& path, const int columns, const int rows, const bool chafa);

_cold ftxui::Elements preview_rows_(const Preview& image);

_cold ftxui::Color context_color_(const std::string& id, const Theme& theme);

_cold std::string state_mark_(const cluster::State state);

//----------------------------------------------------------------//
/* CLASS */

// what the terminal gets back when the interface ends abnormally (a crash, an abort): no mouse reports, the main screen,
// the cursor, no bracketed paste / focus events (async signal safe: one write)
// xstyle: ignore-next LU-ANSI (one write, async signal safe: no libutils call in a signal handler)
constexpr const char TERMINAL_RESET[] = "\x1b[>4;0m\x1b[?1000l\x1b[?1002l\x1b[?1003l\x1b[?1006l\x1b[?1015l\x1b[?2004l\x1b[?1004l\x1b[?1049l\x1b[?25h\x1b[0m";

inline void terminal_reset_(void)
{
    (void)!::write(STDOUT_FILENO, TERMINAL_RESET, sizeof(TERMINAL_RESET) - 1);
}

void terminal_fatal_(const int signal);

void terminal_fatal_install_(void);

_nodiscard inline bool cards_page_(const std::string& section) {return section == "services" || section == "profiles";}; // a settings page of cards

_cold inline std::string ask_text_(const cluster::Json& value)
{
    return value.is_string() ? value.get<std::string>() : value.is_null() ? std::string() : value.dump(-1, ' ', false, cluster::JSON_LENIENT);
}

_cold cluster::Json ask_question_(const cluster::Json& given);

class TtyUi {

    private:
        cluster::App& _app;
        const bool _webTty = std::getenv("XCLUSTER_WEB_TTY") != nullptr; // run for the terminal page: its rules (the shell, the settings, the services, the keys)
        cluster::Manager& _manager;
        ftxui::ScreenInteractive _screen = ftxui::ScreenInteractive::Fullscreen();
        std::map<std::string, std::tuple<std::uint64_t, std::int64_t, std::set<std::string>>> _known; // (version, when) the /words and #labels of a session (coloured in the prompt, a field of a
                                                                        // question, the transcript), with the version of the sessions they were read at
        std::pair<std::string, std::uint64_t> _commandsKey;     // the session and version of _commands
        cluster::PromptCommands _commands;                      // its /commands read only at the start (the mode of the prompt)
        Theme _theme{};
        Mode _mode = Mode::Normal;
        cluster::GraphView _graph;                  // the graph view (Mode::Graph): the sessions around global
        bool _graphHub = false;                     // Mode::Graph as the hub: every session around global (else the graph: the taxonomy between)
        cluster::VisionView _vision;                // the vision view (Mode::Vision): every project at a glance
        std::int64_t _visionAt = 0;                 // Mode::Vision: its projects read at (s)
        int _autonomeStep = 0;                      // the autonomous mode: 1 = its second confirmation asked
        int _treeSel = 0;                           // Mode::Tree: the session under the cursor (the sessions by folder)
        std::vector<std::string> _treeIds;          // its rows that are sessions, in their order
        std::string _active = GLOBAL_ID;
        cluster::Editor _editor;                    // the prompt
        std::vector<std::string> _historyItems;     // Mode::History, filtered
        bool _historyAll = false;                   // Mode::History: every session (Tab), else the one shown
        std::vector<std::size_t> _chips;            // atoms of the prompt shown as chips (images, pasted texts)
        std::vector<ftxui::Box> _chipBoxes;
        int _hoverChip = -1;
        int _hover = -1;                            // the click target under the mouse (its index in _clicks), lit
        std::string _hitView;                       // the part of a display under the mouse: its transcript, line, first cell
        int _hitY = -1;
        int _hitFrom = -1;
        std::string _pressView;                     // the part of a display clicked last: flashed a moment
        int _pressY = -1;
        int _pressFrom = -1;
        std::int64_t _pressAt = 0;
        std::string _formSession;                   // the form of a display in its popup: where, its fields, the one focused
        std::string _formDisplay;
        std::string _formTitle;
        std::vector<FormField> _form;
        std::size_t _formFocus = 0;                 // a field, then Submit (size), Cancel (size + 1)
        std::map<std::string, std::int64_t> _audioStart; // an audio playing here: when it started (its display id)
        std::string _upgradeLater;                  // the newer version put off (Esc): not asked again in this run
        cluster::Json _plug = cluster::Json::object(); // the plugins page: the sources of the core (their settings, counts, items)
        std::string _plugSource;                    // the source opened (its items listed), empty: the sources
        bool _plugFromSettings = false;             // opened from Settings > Plugins: Esc goes back there (not to the sessions)
        std::size_t _plugSrcSel = 0;                // the row of the source opened (back to it)
        std::set<std::string> _plugMarked;          // the items ticked (a bulk action)
        std::string _plugConfirm;                   // a removal / a drop asked once: the same key again does it
        std::int64_t _plugRead = 0;
        std::size_t _plugSel = 0;                   // its row (a source, an item)
        bool _plugTree = false;                     // the focus in the tree of the files of the item
        std::set<std::string> _plugOpen;            // the folders opened in the tree
        std::size_t _plugNode = 0;
        std::string _plugFile;                      // the file previewed
        int _plugScroll = 0;
        bool _plugAdd = false;                      // a source typed (a path completed, a link)
        std::vector<std::string> _plugHints;
        std::map<int, std::string> _rowSessions;    // the click targets that are sessions (a right click: their menu)
        struct PromptRow {
            std::size_t from = 0;                   // first byte shown
            std::size_t end = 0;
            int offset = 3;                         // cells before the text (" › ", "…")
        };
        std::vector<PromptRow> _promptRows;         // the rows of the prompt drawn (mouse -> position)
        std::vector<cluster::VisualRow> _visualRows;    // every row of the prompt as wrapped at the last frame (Up / Down by row)
        cluster::VisualGoal _visualGoal;            // the column kept by Up / Down from one row to the other
        ftxui::Box _promptBox;
        ftxui::Box _panelBox;                       // the side panels of the session shown (the wheel over them scrolls them)
        int _panelScroll = 0;                       // lines hidden at their top
        ftxui::Box _listBox{0, -1, 0, -1};          // the list of sessions (list layout): the wheel over it scrolls it
        std::size_t _listFirst = 0;                 // its first session shown
        std::size_t _listRoom = 1;                  // the sessions it shows (a page)
        std::string _listAnchor;                    // the first one drawn: still first after a refresh
        bool _listFree = false;                     // scrolled by hand away from the session shown: not brought back to it
        int _listHeight = 0;                        // the lines of the sessions when it was drawn last
        int _gridSeenRow = 0;                       // the grid: the row of the session shown, the rows visible, when it last followed it
        int _gridSeenVisible = 0;
        ftxui::Box _gridBox{0, -1, 0, -1};          // the grid of sessions: the wheel over it scrolls its rows when they do not all fit
        int _gridFirst = 0;                         // its first row shown
        int _gridColumns = 1;                       // its columns, rows shown (a page), rows in all, as drawn last
        int _gridVisible = 1;
        int _gridRows = 1;
        std::string _listSeen;                      // the session shown when the list / the grid last followed it (it moved: its row is kept in view)
        std::string _gridSeen;
        CodePalette _code;                          // the colours of the code boxes (from the theme)
        ftxui::Box _askChatBox;                     // the chat of a question popup (the wheel over it scrolls it)
        ftxui::Box _askPreviewBox;                  // the preview of its option (the wheel over it scrolls it)
        int _askPreviewScroll = 0;                  // its lines scrolled past (Ctrl+↑ / ↓, the wheel), back to 0 on another option
        int _askPreviewMore = 0;                    // its lines left below when drawn last (0: all shown)
        ftxui::Box _askListBox;                     // the options of the question (the wheel over it scrolls the one under the cursor, when cut)
        int _askOptionScroll = 0;                   // the lines of the option under the cursor scrolled past (taller than the room of the list)
        int _askOptionMore = 0;                     // its lines left below when drawn last (0: all shown)
        std::string _askOptionOn;                   // the option they are of (another one: from its top)
        ftxui::Box _askReviewBox;                   // the answers of the review (the wheel over them scrolls them)
        int _askReviewScroll = 0;                   // their lines scrolled past (↑ / ↓, PgUp / PgDn, the wheel), back to 0 out of the review
        int _askReviewMore = 0;                     // their lines left below when drawn last (0: all shown)
        int _askReviewRoom = 0;                     // the lines they had
        std::string _askPreviewOn;                  // the option it is of (request:question:option)
        int _askChatScroll = 0;                     // its lines hidden below (0: the newest shown)
        std::size_t _askChatSeen = 0;               // its messages when drawn last (a new one: back to the newest)
        int _panelHidden = 0;                       // lines below the room at the last drawing
        using Hit = std::tuple<int, int, std::function<void(void)>>;   // the cells [from, to] of a line clicked: what it does
        struct CodeRow {
            // a row of a fenced code block: what the selection copies from it (the box and its padding are not text)
            int block = -1;                         // the block (-1: not a row of a block)
            bool text = false;                      // a line of code (false: the border / header of the box)
            bool button = false;                    // the header with the copy button
            int from = 0;                           // the cells of the code text [from, to)
            int to = 0;
            std::string raw;                        // the code of this row as written (tabs kept; a wrapped line: its part)
        };
        struct View {
            ftxui::Box box;
            std::vector<std::string> lines;         // transcript lines shown (mouse selection)
            std::vector<std::string> joins;
            std::vector<CodeRow> code;              // per line: the code block it belongs to
            std::vector<std::vector<Hit>> hits;     // per line: its parts clicked (a display: tick, a button, play...)
            std::vector<std::tuple<int, int, std::string>> links;   // its hits that open a file or a session (line, the cell they start at, what): the key of the links
            std::vector<std::size_t> entries;       // per line: its entry of the transcript (npos: none), for the right click (Pin)
        };
        std::map<std::string, View> _views;         // per session
        struct TranscriptRow {
            // a wrapped line of the transcript: its text, how it is drawn, its parts clicked
            std::string text;
            ftxui::Decorator style;
            std::string join;   // before it when copied
            std::vector<cluster::Cell> cells{};     // a line of a picture: its runs of colors (text: what is copied)
            std::vector<Hit> hits{};                // its parts clicked
            CodeRow code{};                         // a row of a code block: its text as written, its cells
            std::vector<std::tuple<std::size_t, std::size_t, ftxui::Decorator>> spans{}; // bytes of its text drawn a little apart (a prompt: a skill, a paste)
            std::vector<std::pair<int, std::string>> links{};      // its hits that open something a text names (the cell they start at, what): the key of the links
            std::vector<std::pair<int, std::string>> pictures{};   // its hits that are pictures (the cell they start at, the path): previewed on hover
            std::vector<std::tuple<int, std::string, std::string>> pastes{}; // its hits that are pastes of a prompt (the cell, the label, the text): the same
            std::vector<std::pair<int, std::string>> cards{};      // its hits that are ::names of sessions (the cell, the name): their card read on hover
        };
        struct CachedEntry {
            // the rows of one entry, kept while nothing they are made from changed (a frame builds the new and changed entries only)
            std::uint64_t stamp = 0;        // what they were made from (content, width, settings); 0: made again
            std::int64_t at = 0;            // when (ms): the last entries are made again now and then (a file they name may appear)
            std::vector<int> blocks;        // its code blocks (their copy button says "copied" for a while)
            std::vector<TranscriptRow> rows;
        };
        struct TranscriptCache {
            std::int64_t used = 0;          // ms: the cache of a session not drawn for a while is dropped
            std::vector<CachedEntry> entries;
        };
        std::map<std::string, TranscriptCache> _rowCache;   // per session drawn
        std::uint64_t _themeGen = 0;                // another theme: every row made again
        std::size_t _transcriptLines = 0;           // the lines of the transcript made last (the height the pinned item needs)
        struct Selection {
            std::string session;
            int x0 = 0;                             // cells, from the top left of the transcript
            int y0 = 0;
            int x1 = 0;
            int y1 = 0;
            int block = -1;                         // started in a code block: stays inside its code text
        };
        std::string _copiedBlock;                   // the code block just copied (its button says copied for a while)
        std::int64_t _copiedAt = 0;
        std::optional<Selection> _selection;        // mouse selection in a transcript (copied when released)
        std::string _drag;                          // "prompt", a session id, or empty
        struct Click {
            ftxui::Box box{-1, -1, -1, -1};
            int layer = 0;                          // 0: the screen, 1: a dialog over it, 2: the settings page
            int clip = -1;                          // the box it must be in too (a list that scrolls): its index
            std::function<bool(void)> act{};        // false: not for it (the mouse selection goes on); none: a dialog that stops the click
            bool link = false;                      // a link in a text (a question, an option): the row under it never takes the click
            std::string label{};                    // what it opens (the key of the links tells it)
        };
        int _linkAt = -1;                           // the link lit by its key (which one of those shown), -1: none
        std::string _linkAsk;                       // the question _linkCwd is of
        std::string _linkCwd;                       // the folder of the session asking: where the relative paths of its popup start
        ftxui::Mouse _clickMouse{};                 // where the click being given is (a row asks if a link of it is under)
        std::deque<Click> _clicks;                  // what the mouse clicks, made again by each drawing
        std::string _title;                         // the title of the terminal set (its face)
        bool _askChat = false;                      // a question: its chat being typed ("Chat about this")
        bool _askTell = false;                      // that field writes to the session asking instead (Alt+R): it rewrites the questions
        int _askNote = -1;                          // the option whose note is written (n), -1: none
        std::size_t _askNoteAt = 0;                 // on that question
        std::string _askLater;                      // the question put aside (the question key): its popup back on that key, or once its session is left and shown again
        std::string _askLaterOn;                    // the session shown when it was put aside
        bool _askLaterWork = false;                 // put aside while a session was at it: its popup back once that work ends
        std::string _askEdit;                       // the editor of the prompt holds the answer on Other ("other") or the chat ("chat") of the question, drawn in its popup
        std::string _askEditKey;                    // that field (request:index, request:chat)
        std::string _askEditSession;                // the session asking: its files, skills and commands completed in that field
        cluster::Draft _askEditSaved;               // the prompt typed before, back once the field is left
        std::map<std::string, std::pair<cluster::Draft, std::string>> _askFields;  // a field left: its draft (its blocks) and the text it gave, back with it
        // a line typed in a popup, edited like the prompt (cursor, selection, words, kill ring, undo, mouse)
        using Line = cluster::LineEditor;
        // the text fields that are plain strings (filters, names, settings, forms...): one editor follows the field being typed in
        mutable cluster::LineEditor _field;
        mutable const void* _fieldOf = nullptr;
        mutable std::vector<cluster::LineEditor*> _fieldsDrawn;     // the fields drawn focused by this frame (the mouse)
        Line _plugInput;                // the source typed in the plugins browser
        std::string _host = cluster::host_name();   // where the sessions run
        std::map<std::string, std::string> _branches;   // their git branch, read again every 5 s
        std::map<std::string, std::int64_t> _branchAt;
        std::uint64_t _raiseSeen = 0;               // the last notification clicked
        std::string _webAsk;                        // the device asking to connect shown (its popup)
        std::set<std::string> _webLater;            // the ones put off (Esc): asked again from the palette
        std::set<std::string> _webPicked;           // the web devices ticked ("d:<id>" connected / waiting, "t:<id>" trusted)
        int _webCursor = 0;
        std::string _webConfirm;                    // a dangerous action of the devices waiting for its y (ban, kick_all)
        std::int64_t _lastEscapeAt = 0;             // takeBack_: ms of the Esc that asked for a second one
        int _lostChoice = 0;                        // the Reconnecting popup: 0 Retry now, 1 Quit
        std::int64_t _armedAt = 0;                  // a prompt already sent: taken back by a second ↑ / Esc within 0.8 s
        std::string _armedKey;
        struct Button {
            std::string label;
            ftxui::Event key;
            ftxui::Color color;
        };
        std::string _rowId;                         // the row of buttons of the popup shown (drawn last): ←/→ / Tab choose, Enter does it
        std::vector<ftxui::Event> _rowKeys;
        std::map<std::string, int> _rowAt;          // the button chosen, by popup
        cluster::RewindChooser _rewind;             // Mode::Rewind: the chooser of the point of the conversation to go back to (Esc)
        cluster::StashPopup _stash;                 // Mode::Stash: the list of the stashed prompts (Ctrl+L)
        std::string _helperText;                    // Mode::Helper: the helper chat (?), its field
        int _helperScroll = 0;                      // its lines below the ones shown (0: the newest)
        int _helperLines = 0;                       // its lines when drawn last (scrolled up: the view stays on what is read)
        std::string _improveId;                     // Mode::Improve: the rewrite of the prompt asked ("": not started yet)
        std::string _improveSent;                   // the text it rewrites
        std::string _improveOriginal;               // the field as it was before the first rewrite: revert gives it back
        std::string _improveSession;                // whose prompt it is
        std::string _improveError;                  // why it could not start
        bool _improveTranslate = false;
        bool _improveWaiting = false;               // its doubt asked in a question popup: the panel back once it is done
        int _improveScroll = 0;
        cluster::InterruptMemory _interrupt;        // Ctrl+C / Esc: the voice prompt just dropped, "again to quit" asked
        std::uint64_t _machineSeen = 0;             // the map of this computer asked by the global session (its question shown)
        std::atomic<bool> _sendPending{false};      // Enter waits a few ms: a key right after it is a pasted line break
        std::atomic<bool> _unfocused{false};        // the terminal not looked at (focus reporting): drawn less often
        std::string _notedActive;                   // the session shown last told to the core
        std::string _draftSeen;                     // the prompt as last seen by the draft keeper, and when it changed
        std::int64_t _draftAt = 0;
        std::string _draftSaved;                    // the prompt as saved in drafts.json (a quit / crash gives it back)
        std::atomic<int> _draftQueued{0};           // its saves given to the worker, not done yet
        std::atomic<bool> _draftDue{false};         // a text not saved yet: its save comes with a redraw of the next second
        std::int64_t _sendAt = 0;                   // ms of that Enter
        int _attaching = 0;                         // clipboard imports running (paste_): a prompt sent meanwhile waits for them
        bool _sendWaiting = false;                  // Enter pressed while one ran: sent once it is in (Esc: cancelled)
        std::optional<std::string> _pasting;        // bracketed paste of the terminal: its text until ESC[201~
        std::uint64_t _pasteBusy = 0;               // its popup (a big one), 0: none
        std::size_t _pasteTold = 0;                 // its size last told
        std::int64_t _pasteAt = 0;                  // when the last of it came
        std::int64_t _pasteShown = 0;               // when its popup was last written
        cluster::Worker _worker;                    // the sends / commands, in their order, out of the drawing thread
        cluster::Reveal _reveal;                    // the answers typed as they come
        std::atomic<bool> _animating{false};        // typing / text reveal: drawn at 25 images / s
        std::atomic<bool> _spinning{false};         // spinners / popups: drawn at their pace (8 images / s)
        bool _expanded = false;                     // Ctrl+O: thinking and tool results in full
        std::uint64_t _focusSeen = 0;               // last ui_focus applied
        bool _machineStartup = false;               // the map of this computer asked at start (no: never asked again)
        bool _restoreAsked = false;                 // the previous run asked by this interface (once)
        std::string _agentsSession;                 // Mode::Agents: the session whose agents are listed
        // the simple mode (--simple / --ipad-kid, [ui] mode = simple)
        int _simpleSel = 0;                         // the item chosen on the home: the asks, the cards, the new task
        int _simpleCols = 1;                        // the columns of its cards (↑↓ jump a row of them)
        int _simpleAsks = 0;                        // how many items are asks (above the cards)
        bool _simplePanel = false;                  // a session opened on the right
        std::string _simpleFilter;                  // a chip clicked: the cards of that state only
        std::vector<std::function<void(void)>> _simpleItems;    // what each item of the home does (Enter, a click)
        std::vector<std::pair<std::string, std::string>> _simpleAskIds; // <session, request>: the asks of the home, in order
        std::string _simpleWin;                     // Mode::Simple: settings | stats
        std::string _jobOpen;                       // Mode::Job: the heavy job shown (its details, its output live)
        cluster::Json _jobData = cluster::Json::object(); // its status (job_status), read again every second
        std::int64_t _jobRead = 0;
        std::string _simplePage = "general";        // the page of its settings (reopened there)
        int _simpleRow = 0;                         // the row of that page
        std::map<std::pair<std::string, std::string>, std::string> _simpleChanges;  // <section, key>: its value, saved by Enter
        bool _simpleConfirm = false;                // a dangerous value: Enter once more saves it
        cluster::BackgroundView _background;        // Mode::Agents: the list of its background work, by kind
        cluster::Json _jobsNow = cluster::Json::object(); // the heavy jobs as last read (header, list)
        std::int64_t _jobsAt = 0;                   // read at (ms)
        std::string _agentShown;                    // the agent whose activity is shown (its task / call id), empty: the list
        std::string _agentStopAsk;                  // its stop asked (y / n)
        int _agentScroll = 0;                       // entries scrolled back from the end of its activity
        bool _agentBig = false;                     // the popup over the whole screen (b), else a small window
        bool _agentFull = false;                    // its activity with nothing folded (f), else the very long blocks folded
        int _machineKind = 0;                       // 1 no map yet, 2 an old one (its sync proposed)
        std::vector<cluster::ProfileQuestion> _questions;   // about the user, before a scan
        std::size_t _question = 0;
        std::string _answer;
        std::uint64_t _scanHidden = 0;              // the scan whose box was closed (Esc: it goes on)
        std::uint64_t _scanReported = 0;            // the scan whose end was told in the status line
        int _upgradeFocus = 0;                      // the choice of the update popup under the cursor: 0 Update, 1 Ignore, 2 Quit (arrows, Tab, Enter)
        std::uint64_t _progressHidden = 0;          // the popup of a long operation hidden (Esc)

        Mode _machineReturn = Mode::Normal;         // where its question goes back to
        std::string _styleSeen;                     // style of the theme
        int _historyAt = -1;                        // Up / Down: -1 the prompt being written, else an index of the history
        std::vector<cluster::Draft> _historyList;   // the history when the browsing started (newest first)
        std::string _historySession;                // the session of that list
        std::map<int, cluster::Draft> _historyEdits;    // the prompts left while browsing, their images and pastes (forgotten when a prompt is sent)
        std::string _search;                        // Ctrl+F in the transcript of the active session
        std::vector<std::size_t> _matches;          // entries matching
        int _hit = 0;                               // the current one (index in _matches)
        std::string _filter;
        std::string _prompt;
        cluster::ActionPopup _popup{};  // the words of the popup asking a text for _pending
        std::string _message;
        bool _messageError = false;
        std::string _messageTitle;                  // a text shown as it is (a paste of a prompt sent): its title, else the message is styled
        Mode _messageReturn = Mode::Normal;         // where a message closes to (the settings: a popup opened from them)
        Mode _promptReturn = Mode::Normal;          // where a field asked closes to (the settings: the key of a provider)
        std::int64_t _restartAsked = 0;             // Settings > Overview > Restart: asked (s), Enter again within 5 s starts them
        std::string _messageShown;                  // the message drawn last (another one: its scroll back to the top)
        int _messageScroll = 0;                     // its first row shown (a message taller than the screen)
        int _machineScroll = 0;                     // the first row shown of what "Map this computer?" reads
        int _messageTableScroll = 0;                // its table with a total, taller than the room: the first row of its body shown
        int _messageTableRows = 0;                  // that body: its rows (0: no such table, or it fits)
        int _messageTableShown = 0;                 // and how many are shown
        bool _messageFits = true;                   // the message fits the screen (↑↓ then scroll the rows of its table)
        int _selected = 0;
        int _paletteShift = 0;                  // Ctrl+K: the columns the selected title is scrolled by (← / →)
        mutable std::vector<cluster::Snapshot> _shown;  // the sessions of the lists (sessions_): their copy of this version
        mutable std::vector<std::string> _shownHeads;   // the header bar over each of them (its tree, the annexes; "": none)
        mutable std::uint64_t _shownVersion = 0;
        mutable std::string _shownGrouped;
        mutable bool _shownSet = false;
        int _shownDepth = 0;                    // a frame / a key running: never refreshed under it
        std::int64_t _prefixUntil = 0;              // Ctrl+B pressed: unix ms until which an arrow moves between sessions
        int _taskSel = 0;                           // the Tasks session: its item chosen by the keys
        cluster::Json _services;                    // the Services tab of the settings: its state (read by the worker)
        struct Anchor {
            bool valid = false;
            int scroll = 0;                         // the scroll kept at the last drawing (another value: the user moved, the anchor is dropped)
            std::size_t entry = 0;                  // the entry of the first line shown (npos: the live tail after the entries)
            int offset = 0;                         // its line inside that entry
            int fresh = 0;                          // lines added below the view since it left the end
        };
        std::map<std::string, Anchor> _anchors;     // per session: the first line shown stays where it is when text is added or resized
        std::map<std::string, std::pair<std::int64_t, std::optional<cluster::SessionCard>>> _refCards;  // the cards of the ::names drawn (by name), read again after 2 s
        cluster::SessionNames _names;           // the ids and names of the sessions (s4 written: its current name shown), read again after 2 s
        std::uint64_t _namesStamp = 0;          // of its content: the rows naming a session made again when it changes
        std::int64_t _namesAt = -10000;
        std::pair<std::string, std::int64_t> _refRestore;       // a closed session's ::name clicked once (its id, when): a second click restores it
        std::map<std::string, std::size_t> _window; // per session: the newest entries drawn (300 more each time its top is reached)
        std::map<std::string, std::size_t> _olderSeen;  // per session: its entries left in the log at the last drawing (the anchor follows a load / a trim)
        std::map<std::string, std::int64_t> _olderAsked; // per session: when its older entries were last asked to the core (ms)
        std::int64_t _servicesAt = 0;               // ms of its last read (0: read again)
        std::uint64_t _servicesSeen = 0;            // the version of the core it was read at (live: read again when it changes)
        std::atomic<bool> _servicesReading{false};
        int _svcButton = 0;                         // the button of the service chosen (←→)
        std::string _svcConfirm;                    // "service|action" waiting for its y / n
        std::string _svcAskName;                    // a button asked a text first (a profile's name): its card, its action, its label, its question
        std::string _svcAskAction;
        std::string _svcAskLabel;
        std::string _svcAskQuestion;
        mutable Line _svcAskInput;                  // the text typed for it
        std::vector<std::pair<int, std::function<void(void)>>> _taskItems; // its items drawn (their part, what Enter does)
        std::vector<cluster::SettingsPage> _pages;  // settings page
        int _page = 0;
        int _item = 0;
        bool _finding = false;                      // the search of the settings page (/)
        bool _dangerOk = false;                     // the dangerous changes confirmed (their popup at the save)
        cluster::Requirement _need;                 // what the setting chosen needs and is missing (its help, [i] install)
        bool _saveExit = true;                      // the save waiting for that popup: the page closed after
        std::string _find;
        std::vector<cluster::SettingHit> _hits;
        int _findHit = 0;
        bool _editing = false;
        std::vector<cluster::Action> _actionBase;       // the palette: every action, made once per opening
        std::string _actionBaseFor;                     // the session it was made for
        std::int64_t _actionBaseAt = 0;                 // when (ms)
        std::uint64_t _actionBaseVersion = 0;           // the core's version then (changed: made again in the background)
        bool _actionFetching = false;                   // being made again in the background
        bool _suggestOpen = false;                      // the settings: the suggestions of the value typed, one chosen with the arrows
        int _suggest = 0;                               // the one chosen
        std::string _edit;
        std::string _note;
        std::map<std::pair<std::string, std::string>, std::pair<cluster::Setting, std::string>> _changes;
        cluster::Action _pending;                   // action waiting for its input
        std::vector<cluster::Action> _actions;      // palette, filtered
        std::map<std::string, int> _scroll;         // lines scrolled up, per session
        std::map<std::string, std::vector<std::vector<cluster::Cell>>> _pictures;   // the pictures of the displays (chafa), per entry and width
        bool _password = false;
        std::string _status;
        bool _statusError = false;
        std::int64_t _statusTime = 0;
        struct SlowLog { // a frame / a key over 30 ms: its time in the debug log (topic render), to find what is slow
            const char* what;
            std::string detail;
            std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();
            SlowLog(const char* w, std::string d): what(w), detail(std::move(d)) {};
            ~SlowLog()
            {
                const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - this->began).count();
                if (ms > 30 && cluster::debug_on("render")) cluster::debug("render", std::string(this->what) + this->detail + " " + std::to_string(ms) + " ms");
            };
            SlowLog(const SlowLog&) = delete;
            SlowLog& operator=(const SlowLog&) = delete;
        };
        struct ShownHold { // a frame / a key running: the list stays the same under it
            int& depth;
            explicit ShownHold(int& d): depth(d) {++this->depth;};
            ~ShownHold()                         {--this->depth;};
            ShownHold(const ShownHold&) = delete;
            ShownHold& operator=(const ShownHold&) = delete;
        };

        struct CodeSpan {
            int first = -1;     // the rows of code of a block around a row, the cells of its text
            int last = -1;
            int xMin = 0;
            int xMax = 0;
        };

        struct LinkShown {
            int click = -1;         // its index in _clicks (a popup)
            std::string view;       // else the transcript it is in: its line, the cell it starts at
            int y = 0;
            int from = 0;
            std::string label;
        };
        std::pair<std::string, std::string> _voiceWords;   // the words said to send / drop (shown in the voice bar)
        std::int64_t _voiceWordsAt = 0;

        // ---------- Pre-Function -------- //
        void profileNext_(const bool save);

        _nodiscard std::optional<cluster::MachineProgress> scanShown_(void) const;

        _nodiscard ftxui::Element scanBox_(const cluster::MachineProgress& p) const;

        ftxui::Element failureBox_(const std::vector<cluster::Failure>& failed);

        _nodiscard ftxui::Element progressBox_(const cluster::Progress& p) const;

        void terminalModes_(void);
        void post_(std::function<void(void)> task); // run by the loop; what it throws is told, never out of the loop

        void settingsAction_(const std::string& key);

        bool historyStep_(const int delta);

        void rewind_(const int back = 1);

        void takeBackRunning_(const bool sent = false);

        bool armed_(const std::string& key, const std::string& hint);

        bool queuedBack_(void);

        void takeBack_(void);

        void openRewind_(void);

        bool rewindKey_(const ftxui::Event& event);

        bool stashKey_(const ftxui::Event& event);

        bool visualStep_(const int dy, const bool select);

        void historyReset_(void);

        void vimSync_(void);
        // the bar over the first session of a tree (the name of its global) or of the annexes, as wide as given
        _nodiscard ftxui::Element groupBar_(const std::string& head, const int width) const;
        // the sessions in the order of the lists: copied from the core's state once per version (not at each call: their
        // transcripts are big), refreshed at the start of a frame or of a key only (never under a loop walking them)
        _nodiscard const std::vector<cluster::Snapshot>& sessions_(void) const;
        void shownRefresh_(void) const;

        // a chip of a label: a color made from its text (the same label, the same color everywhere)
        _nodiscard static ftxui::Color chip_color_(const std::string& label);

        void draftKeep_(const bool now);

        void quit_(void);

        void switchInstance_(const std::string& name);

        _nodiscard std::string programRefused_(void) const;

        _nodiscard const cluster::SessionNames& sessionNames_(void);

        _nodiscard std::optional<cluster::SessionCard> sessionCard_(const std::string& name);

        void openRef_(const std::string& id, const bool closed, const std::string& name);

        void openPicture_(const std::string& path);

        void messageOpen_(const std::string& text, const bool error);

        void openHelper_(const std::string& question);

        // ---------- improve the prompt: rewritten by the helper model, never sent ----------
        void openImprove_(const std::string& text, const bool translate);

        // the shortcut, the palette, /improve: of the text given, else of the field
        void improveStart_(const std::string& given);

        void improveRevert_(void);

        // its doubt asked in a question popup: the panel steps aside for it, and comes back with the rewrite
        void improveTick_(void);

        bool improveKey_(const ftxui::Event& event);

        _nodiscard ftxui::Element improveView_(const int width, const int height);

        void askHelper_(const std::string& text);

        bool helperKey_(const ftxui::Event& event);

        _nodiscard ftxui::Element helperView_(const int width, const int height);

        void textOpen_(const std::string& title, const std::string& text);

        void settingsBack_(void);

        _nodiscard bool overSettings_(void) const;

        void sendQueued_(const int at);

        void status_(const std::string& given, const bool error = false);

        _nodiscard std::vector<std::string> ring_(void) const;

        void move_(const int delta);

        void moveDir_(const int dx, const int dy);

        bool gridArrow_(const Arrow& arrow);

        void sessionMove_(const std::string& action);

        void pick_(const std::string& prefix);

        void openRestore_(void);

        void searchUpdate_(void);

        void externalEdit_(void);

        void editFile_(const std::string& path);

        void editorRun_(const std::vector<std::string>& command);

        _nodiscard std::vector<std::string> editorCommand_(void) const;

        void historyFilter_(void);

        cluster::LineEditor& field_(const std::string& value) const;

        bool fieldKey_(std::string& value, const ftxui::Event& event);

        _nodiscard ftxui::Element lineView_(cluster::LineEditor& editor, const int width, const int rows, const bool focused = true) const;

        bool copy_(const std::string& text) const;

        void paste_(void);

        void enter_(void);

        void attached_(const bool ok);

        void submit_(void);

        _nodiscard std::string editSession_(void) const;

        _nodiscard const std::set<std::string>& slashKnown_(const std::string& text, const std::string& session);
        _nodiscard const cluster::PromptCommands& promptCommands_(const std::string& text);

        _nodiscard std::string fieldHint_(const int width) const;

        _nodiscard ftxui::Element prompt_(const int width, const bool field = false);

        _nodiscard std::optional<std::size_t> promptAt_(const int x, const int y) const;

        _nodiscard static CodeSpan codeSpan_(const View& view, const int y);

        _nodiscard std::string selectedText_(void) const;

        /* mouse clicks */
        ftxui::Element click_(ftxui::Element element, const int layer, const std::function<bool(void)>& act, const int clip = -1);

        ftxui::Element tap_(ftxui::Element element, const int layer, const std::function<void(void)>& act, const int clip = -1);

        _nodiscard int clip_(void);

        bool plugEvent_(const ftxui::Event& event);

        _nodiscard ftxui::Elements plugPreview_(const std::string& file, const int height, const int width);

        void openForm_(const std::string& session, const std::string& display, const std::string& title, const cluster::Json& fields, const cluster::Json& values,
            const std::size_t focus);

        void newSessionForm_(void);

        _nodiscard bool formHidden_(const std::size_t i) const;

        void formSubmit_(void);

        bool formEvent_(const ftxui::Event& event);

        _nodiscard bool behindAsk_(const ftxui::Mouse& mouse) const;

        void hitHover_(const ftxui::Mouse& mouse);

        _nodiscard int hoverAt_(const ftxui::Mouse& mouse) const;

        bool clickAt_(const ftxui::Mouse& mouse);

        ftxui::Element block_(ftxui::Element element, const int layer);

        void mouseSelect_(const ftxui::Mouse& mouse);

        _nodiscard ftxui::Element completion_(const bool field = false) const;

        _nodiscard ftxui::Element images_(void);

        void filter_(void);

        void run_(const cluster::Action& action, const std::string& input);

        void choose_(void);

        void scrollEdge_(const bool top);

        void simpleOpen_(const std::string& id);

        void simpleAnswer_(const std::string& behavior);

        _nodiscard ftxui::Element simpleBody_(const int width, const int height, const std::vector<cluster::Snapshot>& list);

        /* a heavy job opened */
        void openJob_(const std::string& id);

        _nodiscard ftxui::Element jobView_(void);

        bool jobKey_(const ftxui::Event& event);

        bool simpleKey_(const ftxui::Event& event);

        _nodiscard std::vector<SimpleRow> simpleRows_(void) const;

        _nodiscard std::string simpleValue_(const std::string& section, const std::string& key) const;

        _nodiscard bool webReadOnly_(const std::string& section, const std::string& key) const;

        void simpleSave_(void);

        _nodiscard ftxui::Element simpleWindow_(void);

        bool simpleWinKey_(const ftxui::Event& event);

        bool shortcut_(const std::string& action);

        void theme_(void);

        /* settings page */
        void openSettingsAt_(const std::string& where);

        void openGraph_(const bool hub);

        _nodiscard ftxui::Element graph_(const ftxui::Dimensions& size);

        void openVision_(const cluster::Json& data);

        _nodiscard ftxui::Element vision_(const ftxui::Dimensions& size);

        void openTree_(void);

        _nodiscard ftxui::Element tree_(const ftxui::Dimensions& size);

        void plugLoad_(void);

        _nodiscard cluster::Json plugOpened_(void) const;

        void openPlugins_(void);

        void plugSet_(const cluster::Json& changes, const std::string& done);

        void plugItems_(const cluster::Json& source, const std::vector<cluster::Json>& targets, const std::string& action);
        _nodiscard std::vector<std::tuple<int, std::filesystem::path, bool>> plugNodes_(const std::filesystem::path& root) const;

        void plugAddSource_(std::string source);

        void plugComplete_(void);

        void handOver_(const std::string& command);

        void openSettings_(void);

        _nodiscard std::string servicesSetting_(const std::string& key) const;

        void servicesRead_(const bool force = false);

        void svcRun_(const std::string& name, const std::string& action, const std::string& label);

        _nodiscard ftxui::Elements svcCard_(const std::string& name, const bool selected, const int index, const int clip);

        _nodiscard std::string settingValue_(const cluster::Setting& setting) const;

        _nodiscard bool setSetting_(const cluster::Setting& setting, const std::string& value); // false: refused (told in the note)

        _nodiscard std::vector<std::pair<std::pair<cluster::Setting, std::string>, cluster::Requirement>> missing_(void);

        void install_(const std::string& package);

        _nodiscard std::vector<std::pair<cluster::Setting, std::string>> dangerous_(void) const;

        void saveSettings_(const bool exit = true);

        bool settingsEvent_(ftxui::Event event);

        _nodiscard std::map<std::string, std::string> keysNow_(void) const;

        _nodiscard ftxui::Element keysValue_(const cluster::Setting& setting, const std::string& value, const bool typed, const bool selected) const;

        _nodiscard ftxui::Element barText_(const std::string& text, const ftxui::Color base) const;

        void contextSwitch_(void);

        _nodiscard bool barIn_(const std::string& text) const;

        _nodiscard ftxui::Elements tableRows_(const std::vector<std::vector<std::string>>& grid, const bool header, const int width, const bool keys = false, const std::size_t foot = std::string::npos, const std::size_t first = 0, const std::size_t shown = 0, const std::vector<char>& align = {}) const;

        _nodiscard ftxui::Elements infoLines_(const std::string& text, const int width, const std::size_t shown = 0, const std::size_t first = 0, std::size_t* body = nullptr) const;

        _nodiscard ftxui::Element askScrolled_(ftxui::Elements rows, const int maxRows);

        _nodiscard bool onLink_(void) const;

        void openPath_(const cluster::PathLink& link);

        _nodiscard std::vector<LinkShown> linksShown_(void) const;

        void linkLight_(const LinkShown& link);

        bool linkKey_(const ftxui::Event& event, const std::string& key);

        void openUrl_(const std::string& url);

        _nodiscard ftxui::Element mdPiece_(const std::string& text, const cluster::MdSpan* span, const ftxui::Decorator& base, const int layer);

        _nodiscard ftxui::Elements mdRows_(const std::string& source, const int width, const ftxui::Decorator& base, const std::string& lead, const std::string& indent, const int layer = 1);

        _nodiscard ftxui::Elements askPreviewRows_(const std::string& source, const int width, const int maxRows);

        _nodiscard ftxui::Element settings_(const ftxui::Dimensions& size);

        /* rendering */
        _nodiscard ftxui::Element tasksRow_(const bool active, const int clip);

        bool tasksKey_(const ftxui::Event& event);

        _nodiscard ftxui::Element tasksView_(const int width, const int height, const bool cell = false);

        _nodiscard ftxui::Element sessionRow_(const cluster::Snapshot& s, const bool active, const int clip, const bool compact);

        _nodiscard ftxui::Element sessionList_(const std::vector<cluster::Snapshot>& list, const int height); // the list layout: Tasks, then the sessions

        // the color of a mark of hidden sessions [from, to): one waiting on you, failed, working; else the one given
        _nodiscard ftxui::Color hiddenColor_(const std::vector<cluster::Snapshot>& list, const std::size_t from, const std::size_t to, const ftxui::Color fallback) const;

        _nodiscard ftxui::Element transcript_(const cluster::Snapshot& s, const int width, const int height, const bool compact, const std::string& owner = "");

        _nodiscard ftxui::Element panels_(const cluster::Snapshot& s, const int height);

        _nodiscard static std::string fit_path_(const std::string& path, const int room);

        _nodiscard static std::string short_mode_(const std::string& mode);

        _nodiscard std::string whereOf_(const cluster::Snapshot& s);

        // the heavy jobs, read again at most every second
        _nodiscard const cluster::Json& jobsNow_(void);

        // its background work as data (cluster::background_collect)
        _nodiscard cluster::Json backgroundOf_(const cluster::Snapshot& s);

        void stopBackground_(const cluster::Json& item);

        _nodiscard static std::string agent_time_(const cluster::SubAgent& a);

        _nodiscard std::vector<cluster::SubAgent> agentsOf_(void) const;

        void openAgents_(void);

        _nodiscard ftxui::Element agentsView_(void);

        bool agentsKey_(const ftxui::Event& event);

        _nodiscard ftxui::Element header_(const cluster::Snapshot& s, const bool compact, const int width);

        _nodiscard ftxui::Element permission_(const cluster::Snapshot& s);

        _nodiscard ftxui::Element session_(const cluster::Snapshot& s, const int width, const int height, const bool compact);

        _nodiscard std::pair<ftxui::Element, int> pin_(const cluster::Snapshot& s, const int width, const int room);

        _nodiscard const std::pair<std::string, std::string>& voiceWords_(void);

        _nodiscard int voiceLines_(void) const;

        _nodiscard ftxui::Element voice_(void);

        // One part of the screen: it cannot be drawn (a value of an unexpected shape), its short error in its place and the rest drawn
        _nodiscard ftxui::Element part_(const char* what, const std::function<ftxui::Element(void)>& draw);
        _nodiscard ftxui::Element body_(const int width, const int height);

        _nodiscard ftxui::Element modal_(void);

        _nodiscard std::optional<cluster::Ask> askNow_(void) const;

        _nodiscard bool askShown_(const cluster::Ask& ask) const;

        _nodiscard static bool askAside_(const std::string& action, const std::string& key, const bool typing);

        _nodiscard std::string firstKey_(const std::string& action) const;

        void askSession_(void);

        void askToggle_(void);

        _nodiscard ftxui::Element askChip_(void);

        _nodiscard std::string askFieldText_(void) const;

        void askTell_(const bool tell, const cluster::Ask& ask);

        void askCancel_(const std::string& what); // the request under way of the popup cancelled, what was typed back in its input line
        void askFieldSync_(void);

        void askFieldPush_(void);

        bool askFieldKey_(const ftxui::Event& event, const std::string& key, const cluster::Ask& ask, const int count, const bool multi);

        void askCheck_(void);

        _nodiscard std::vector<std::pair<std::string, cluster::WebDevice>> webRows_(void) const;

        void webDo_(const std::string& what);

        _nodiscard ftxui::Elements askMenu_(const cluster::Ask& a, const std::size_t inner);

        void askNext_(void);

        _nodiscard ftxui::Element render_(void);

        _nodiscard ftxui::Element updateMark_(void);

        _nodiscard bool upgradeShown_(void) const;

        void upgrade_(const std::string& action);

        /* events */
        _nodiscard bool pasteTyped_(void) const;

        _nodiscard bool popupOver_(void) const;

        void fieldPaste_(std::string& value, const std::string& text);

        void pasted_(std::string text);

        void pasteEnd_(void);

        void pasteShow_(void);

        bool pasteEvent_(const ftxui::Event& event);

        bool event_(ftxui::Event event);

        bool vimKey_(const ftxui::Event& event, const std::string& key);

        // ------------ Function ---------- //
        _nodiscard bool rowsKnown_(void) const {return cluster::visual_rows_valid(this->_visualRows, this->_editor.text());};

        _nodiscard bool onFirstRow_(void) const {return this->rowsKnown_() ? cluster::visual_row_of(this->_visualRows, this->_editor.cursor()) == 0 : this->_editor.onFirstLine();};

        _nodiscard bool onLastRow_(void) const {return this->rowsKnown_() ? cluster::visual_row_of(this->_visualRows, this->_editor.cursor()) + 1 >= this->_visualRows.size() : this->_editor.onLastLine();};

        _nodiscard bool grouped_(void) const                            {return this->_manager.ui("group_by_category", this->_manager.config().groupByCategory ? "true" : "false") == "true";};
        // the list of the sessions scrolled by hand (rows; clamped at the drawing)
        inline void listScroll_(const int delta)
        {
            this->_listFirst = static_cast<std::size_t>(std::max(0, static_cast<int>(this->_listFirst) + delta));
            this->_listAnchor.clear();
            this->_listFree = true;
        };
        _nodiscard static inline bool chipped_(const cluster::SessionSpec& spec) {return !spec.category.empty() || !spec.tags.empty() || !spec.role.empty();}; // a chips line in the list

        std::string draftKey_(void) const {return this->_webTty ? "tty-web" : "tty";};

        _nodiscard cluster::LineColors lineColors_(void) const {return {this->_theme.text, this->_theme.accent, this->_theme.bg, this->_theme.muted};};

        _nodiscard ftxui::Element fieldView_(const std::string& value, const int width, const bool focused = true) const {return this->lineView_(this->field_(value), width, 1, focused);};

        _nodiscard ftxui::Decorator clipBox_(const int clip) {return ftxui::reflect(this->_clicks[static_cast<std::size_t>(clip)].box);};

        /* the simple mode */
        _nodiscard std::string sw_(const std::string& key, const std::map<std::string, std::string>& values = {}) const
        {
            return cluster::simple_fill(cluster::simple_word(key, cluster::simple_lang(this->_manager)), values);
        }

        _nodiscard cluster::Json plugSources_(void) const {return this->_plug.value("sources", cluster::Json::array());};

        _nodiscard std::vector<std::pair<std::string, std::string>> svcButtons_(const std::string& name) const
        {
            return cluster::service_buttons(name, this->_services); // its buttons: <label, action>
        }

        _nodiscard ftxui::Element askPreview_(const std::string& source, const int width, const int maxRows) {return this->askScrolled_(this->askPreviewRows_(source, width, maxRows), maxRows);};

        void pasteRefused_(void)
        {
            this->status_("a paste is not taken here (this popup waits for a key)", false);
        }

    public:
        // ---------- Pre-Function -------- //
        int run(void);

        // ---------- Constructor --------- //
        TtyUi(cluster::App& app): _app(app), _manager(*app.manager) { /* Nothing */ };
};

} // namespace end
#endif /* TTYUI_H */
