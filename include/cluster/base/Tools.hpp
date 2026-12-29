/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Tools.hpp

File Description:
##  Small helpers: paths, time, formatting, sub-processes, json
##  files, language detection
\**************************************************************/

#ifndef CLUSTER_TOOLS_H
    #define CLUSTER_TOOLS_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>      // _cold, _nodiscard
    #include "Types.hpp"            // cluster::Json
    #include <filesystem>           // std::filesystem::path
    #include <functional>           // std::invoke
    #include <algorithm>            // std::min
    #include <exception>            // std::exception
    #include <optional>             // std::optional
    #include <csignal>              // std::signal, SIGHUP, SIG_IGN
    #include <cstdint>              // std::int64_t
    #include <utility>              // std::pair
    #include <iosfwd>               // std::istream
    #include <thread>               // std::thread
    #include <atomic>               // std::atomic
    #include <chrono>               // std::chrono
    #include <string>               // std::string
    #include <vector>               // std::vector
    #include <set>                  // std::set

namespace utils::encapsulation { // namespace start
class Pipe;
} // namespace end

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

struct Captured {
    int code = -1;
    std::string out;
};

// A command run by a thread, stopped from another one (a model call the user cancelled): its process group, TERM
struct Abort {
    std::atomic<int> pid{0};          // 0: not started, or over
    std::atomic<bool> stopped{false};

    _cold void started(const int running); // stopped at once when the stop came first
    _cold void stop(void);
};

//----------------------------------------------------------------//
/* FUNCTION */

/* paths */
_cold _nodiscard std::filesystem::path expand_home(const std::string& path);
_cold _nodiscard std::filesystem::path config_dir(void);     // ~/.config/xcluster
_cold _nodiscard std::filesystem::path data_dir(void);       // ~/.local/share/xcluster
_cold _nodiscard std::filesystem::path runtime_dir(void);    // $XDG_RUNTIME_DIR/xcluster (or /tmp)
_cold _nodiscard std::filesystem::path socket_path(void);
_cold _nodiscard std::filesystem::path private_temp(const std::string& name); // a temporary file in a folder of this user alone
_cold void private_dir(const std::filesystem::path& dir);     // made, this user only (0700): the config, the data, the runtime folder
_cold _nodiscard bool hidden_path(const std::string& path);    // a hidden file / folder (~/.ssh, ~/.config...), the folders of xcluster: never given to an agent by the global session
// the MCP config of the global session, next to the socket: an instance of its own (XCLUSTER_SOCKET) never
// overwrites the one of another
_cold _nodiscard inline std::filesystem::path mcp_config_path(void) {return cluster::socket_path().parent_path() / "mcp.json";};
_cold _nodiscard std::filesystem::path self_exe(void);
_cold _nodiscard std::filesystem::path mcp_exe(void); // xcluster-mcp beside the binary, else the binary (both take "mcp")
_cold _nodiscard std::string build_id(void);    // its version + the date of its binary when it started ("1.3.0+1791467670")
_cold _nodiscard std::string short_path(const std::string& path); // ~ for the home

/* text */
_nodiscard std::vector<std::string> split(const std::string& text, const char sep);
_nodiscard std::vector<std::string> table_cells(const std::string& row);   // the cells of a markdown table row, an empty one kept, \| as text
_nodiscard bool table_rule(const std::vector<std::string>& cells, const std::size_t dashes = 1); // the rule under a header (---, :-:)
// a table of a text, read once for every front-end
struct Table {
    std::vector<std::vector<std::string>> grid; // its rows, the header first when it has one; the rules left out
    std::vector<char> align;                    // one per column of the header rule: 'l', 'c', 'r', 0: none asked
    bool header = false;
    std::size_t foot = std::string::npos;       // the rows from there are under a second rule (a total)
    std::size_t end = 0;                        // the first line after it
};
_nodiscard std::optional<cluster::Table> table_at(const std::vector<std::string>& lines, const std::size_t at); // the one that starts there
_nodiscard std::optional<std::string> keep_tables(const std::string& original, const std::string& translated); // a translation: tables as written
_nodiscard bool numeric_cell(const std::string& cell);                     // a number with its unit (3.3M, $5.70, ~0.3%, 12 s, 1,024)
_nodiscard std::vector<bool> numeric_columns(const std::vector<std::vector<std::string>>& grid, const bool header); // its columns of numbers (aligned right)
_nodiscard std::string trim(const std::string& text);
_nodiscard std::string lower(std::string text);
_nodiscard std::string one_line(const std::string& text, const std::size_t max);
_nodiscard std::string cell_cut(const std::string& text, const std::size_t width); // at most width terminal cells, ended by "…" when cut
// a label / value in a column of width cells, never past it: one row when both fit with a space between, else the label then the value
// on its own row(s) (cut at its spaces, a word too long ended by an ellipsis)
_cold _nodiscard std::vector<std::pair<std::string, std::string>> fit_rows(const std::string& key, const std::string& value, const std::size_t width);
// The first line of a row of a session list in width cells: lead (its mark and icon), its name, its task count, its token label,
// its badge (the one of this row, 0 cells: none), 2 blanks between them. Not enough room, in this order: the percentage of the label narrower,
// the tasks to the second line, the name cut with an ellipsis (the widest label leaving it 14 cells), the percentage gone; a number is never cut
struct RowFit {
    std::string name;
    std::string tokens;
    bool below = false;     // its tasks on the second line
};
_nodiscard cluster::RowFit row_fit(const std::size_t width, const std::size_t lead, const std::string& name, const std::string& tasks,
    const std::string& tokens, const std::size_t badge);
// A session of a list in its real lines: what is over it (bar of its group, category heads) and its own
struct ListRow {
    int lead = 0;       // the heads over it when the row before it is drawn too
    int top = 0;        // the heads over it when it is the first one drawn (every level of its path)
    int full = 2;       // its own lines
    bool idle = false;  // nothing runs nor waits: compacted first
};
struct ListFit {
    std::size_t first = 0;
    std::size_t last = 0;   // one past the last one drawn
    int level = 0;          // 0: every row whole, 1: the idle ones on one line, 2: every one but the shown, 3: every one (tiny room)
    bool bare = false;      // the first one drawn without its heads: no room for them
    _nodiscard inline int lines(const cluster::ListRow& row, const bool shown) const {return this->level == 3 || (!shown && (this->level == 2 || (this->level == 1 && row.idle))) ? 1 : row.full;};
};
// The rows of a list drawn in height lines from first: compacted before anything is left out, the "↑ N more" / "↓ N more" lines counted;
// follow: first moved for the shown one (shown >= rows: none) to be whole in it
_nodiscard cluster::ListFit list_fit(const std::vector<cluster::ListRow>& rows, const std::size_t shown, const std::size_t first, const int height,
    const bool follow);
_cold _nodiscard bool in_code(const std::string& text, const std::size_t at);  // `at` in a ``` fence or in `code` of its line
// "$name" (a session category) at `at`: the end of the name; 0: not one ($5, ${x}, $(cmd), $HOME, $dir/x, in a ``` fence)
_cold _nodiscard std::size_t category_word(const std::string& text, const std::size_t at);
_nodiscard std::string slash_tag(const std::string& id);    // an id written in invisible tag characters (U+E0020-E007E, U+E007F at its end)
_nodiscard std::string slash_untag(const std::string& text, std::string* first = nullptr); // without them; first: the id after the first /word
_nodiscard std::string paste_keep(const std::string& text);    // every hidden id dropped but the marks of the pastes
_nodiscard std::string paste_reveal(const std::string& text);
struct Shredded {
    std::size_t files = 0;
    std::uintmax_t bytes = 0;
};
_cold void shred(const std::filesystem::path& path, cluster::Shredded& done, const bool remove = true); // a file overwritten with zeros (synced), then removed (remove false: emptied, kept: a file still written); a folder: all of it; a link: only the link
_cold _nodiscard std::string context_color(const std::string& part);   // #rrggbb of a part of the context (as /context colours it), empty: unknown
_cold _nodiscard std::vector<std::pair<std::size_t, std::size_t>> text_paths(const std::string& text);   // the paths of a text that exist: [Image: <path>], /path, ~/path ([start, end) in bytes)
_nodiscard std::string paste_strip(const std::string& kept, std::string* ranges);   // the marks of paste_keep() taken out, "paste:a-b,c-d" the bytes they held  // for the agent: each paste between <pasted> and </pasted>, nothing hidden left
struct PasteSettled {
    std::string text;
    std::size_t caret = 0;      // in bytes of text
};
_nodiscard PasteSettled paste_settle(const std::string& before, const std::string& after, const std::size_t caret);  // an edit of a prompt (caret: in after): what was typed out of the pastes, the marks of a paste never lost with a letter
_nodiscard std::string language_of(const std::string& text);      // "fr" | "en" | "es" | "it" | "de" | "pt" | "nl"
_nodiscard std::string summary_of(const std::string& text, const std::size_t max);
_nodiscard std::string clean_label(const std::string& text);                    // a category / a tag: lower case, one word (- and _ kept), 24 characters at most
_nodiscard std::vector<std::string> clean_tags(const std::vector<std::string>& tags);   // each cleaned, no duplicate, 8 at most
_nodiscard std::vector<std::string> split_tags(const std::string& text);        // "a, #b c": the words (commas and spaces), cleaned
_nodiscard std::string auto_category(const std::string& prompt);    // a category from the words of a prompt (bugfix, docs, tests, refactor, research, ops, feature), "" none
_nodiscard std::string content_hash(const std::string& bytes);   // FNV-1a 64, hexadecimal (same content, same name)

/* format */
_nodiscard inline std::int64_t now(void) {return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();};
// a paste between its two invisible marks (tag characters): told to the agent only, the user sees the text alone
_nodiscard bool pasted_first(const std::string& text);    // it starts by what was pasted: a prompt, never a !command, a :command, a /command (a block hides what it starts with)
_nodiscard inline std::string paste_mark(const std::string& text) {return text.empty() ? text : slash_tag("paste{") + text + slash_tag("}paste");};
_nodiscard inline std::int64_t now_ms(void)                       {return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();};
// seconds this computer was awake (a monotonic clock: a sleep / suspend never counts, unlike now())
_nodiscard inline std::int64_t awake_s(void) {return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();};
// a program run, each line of its output (and its errors) given as it comes; its exit code (-1: not run)
_cold int run_logged(const std::vector<std::string>& args, const std::function<void(const std::string&)>& line);
// the operation running in this thread (a Busy): its step now (the one before done), where this step is (its text, its percent), a line of its log; none: nothing
_cold void busy_step(const std::string& text);
_cold void busy_update(const std::string& text, const int percent = -1);
_cold void busy_log(const std::string& line);
// what fails in this thread: a popup of failure (an interface acting: true; a request of the control socket: its answer
// tells it, unless an interface sent it: "ui": true)
_cold _nodiscard bool& failure_popups(void);

class Manager;
// A user action taking time: its progress popup (shown after 0.4 s) while it runs in this thread, its steps told by
// busy_step; inside another one: a step of it
class Busy {
    private:
        cluster::Manager& _manager;
        std::uint64_t _id = 0;
        bool _nested = false;
        bool _closed = false;

    public:
        Busy(cluster::Manager& manager, const std::string& title, const std::string& session = "");
        ~Busy();
        Busy(const Busy&) = delete;
        Busy& operator=(const Busy&) = delete;
        void end(const bool ok, const std::string& text = "");    // done (its result a moment) / failed (its failure popup instead)
        void drop(void);
};
_nodiscard std::string tail_utf8(const std::string& text, const std::size_t max); // its last max bytes (whole characters, "…" before)
_nodiscard std::string size_text(const std::uint64_t bytes);                      // 812 B, 34 KB, 3.2 MB
_nodiscard std::string head_utf8(const std::string& text, const std::size_t max); // its first max bytes (whole characters, "[...]" after)
_nodiscard std::string clean_utf8(const std::string& text);    // valid UTF-8 only (a broken byte: U+FFFD), C0 / C1 control characters out (\n \t kept)
_nodiscard std::string read_small(const std::string& path);    // a small file (/proc/<pid>/stat...), empty on any error (a process gone meanwhile)
_nodiscard std::string read_end(const std::string& path, const std::size_t size);   // the last bytes of a regular file of any size; empty on any error or for anything else
_nodiscard std::string model_label(const std::string& backend, const std::string& modelUsed);   // provider/model loaded, '(default)' when none was chosen
_nodiscard std::string effort_label(const std::string& effort, const std::string& configured, const std::string& backend, const std::string& modelUsed);   // think <level>, '(default)' when it is the default one
void keep_awake(bool want);
void stay_awake(bool want);                                           // run while asleep (3.5.0): idle, the sleep menu and the lid blocked (renewed while wanted)
_cold _nodiscard std::string battery_low(int below = 20);             // on battery under below %: "on battery, N %", else ""                                           // want: a systemd idle inhibitor kept alive (renewed before it ends); not: it ends by itself
_nodiscard std::string claude_default_model(void);                    // the model Claude Code starts on (its settings.json, an alias resolved by the models used before)
_nodiscard std::string claude_default_effort(const std::string& model);   // its thinking level for a model (settings.json modelSettings), empty: unknown
_nodiscard std::string human_tokens(const std::int64_t tokens);   // 12.3k, 1.2M
_nodiscard std::string human_cost(const double usd);              // $0.0123
_nodiscard std::string human_age(const std::int64_t time);        // 3m, 2h, 5d
_nodiscard std::string left_time(const std::int64_t at);          // what is left until then, its two biggest units: 3d5h, 4h40m, 40m12s, 12s; "" past or not known
_nodiscard std::string clock_time(const std::int64_t time);       // 14:03
_cold _nodiscard std::int64_t next_clock(const std::string& hhmm); // the next time it is HH:MM here (seconds), 0: not one

/* processes */
_cold _nodiscard bool has_command(const std::string& name);
// close-on-exec from its making: a program another thread starts meanwhile never holds an end (its reader would never see it closed)
_cold void open_pipe(utils::encapsulation::Pipe& pipe);
_cold _nodiscard cluster::Captured capture(const std::vector<std::string>& args, const std::string& cwd = "", const int timeout = 10, std::atomic<int>* pidOut = nullptr);
// a big output read whole (a clipboard): its size told as it comes (10 times a second at most), stopped past limit bytes (its program killed, code -2)
_cold _nodiscard cluster::Captured capture_big(const std::vector<std::string>& args, const int timeout, const std::size_t limit, const std::function<void(std::size_t)>& told);
_cold _nodiscard cluster::Captured capture_env(const std::vector<std::string>& args, const std::vector<std::pair<std::string, std::string>>& env, const std::string& cwd = "", const int timeout = 10, cluster::Abort* abort = nullptr); // with these variables, never on its command line
/* command triggers (task on_event command, schedule if.command) */
enum class CommandVerdict {Met, NotYet, Failed, GaveUp};
_cold _nodiscard cluster::CommandMatch command_match(const cluster::Json& options);          // stdout / contains / regex / code / every / fail_after (throws on a bad one)
_cold _nodiscard cluster::CommandVerdict command_check(const std::string& command, cluster::CommandMatch& match); // run once: met, not yet, failed, given up
_cold _nodiscard cluster::Json command_match_json(const cluster::CommandMatch& match);    // its options as given, and its state (failures, last)
_cold _nodiscard std::string command_label(const std::string& text);  // dangerous (it changes things outside: push, deploy, remove, sudo...) | safe
// a regex built from what someone typed or sent (:s, the output wanted from a command): 512 characters and 64 levels of parentheses at most (a utils exception),
// a wrong one or too much work on this text: std::regex_error; never a stack gone in its compiler, never a search that does not end
_cold void regex_check(const std::string& pattern);
_cold _nodiscard bool regex_found(const std::string& pattern, const std::string& text);
_cold _nodiscard std::string regex_changed(const std::string& pattern, const std::string& text, const std::string& format, const bool icase, const bool all);
_cold void stop_group(const int pid, const bool force);             // a command and everything it started (its process group): TERM, KILL (force)

/* process tree (the force stop of an agent) */
struct ProcessInfo {
    int pid = 0;
    int ppid = 0;
    int sid = 0;                // its session (setsid)
    char state = '?';
    std::uint64_t start = 0;    // start time (/proc/<pid>/stat): the same process later, never one that took its number
    std::string command;
};
_cold _nodiscard std::vector<cluster::ProcessInfo> process_table(const std::filesystem::path& proc = "/proc");
// root, what descends from it and what is in its session; never pid 1, never one of `keep` nor what is under it, never one of `spared` (alone)
_cold _nodiscard std::vector<cluster::ProcessInfo> process_tree(const std::vector<cluster::ProcessInfo>& table, const int root,
    const std::set<int>& keep = {}, const std::set<int>& spared = {});
_cold _nodiscard std::set<int> process_ancestors(const std::vector<cluster::ProcessInfo>& table, const int pid); // pid and everything above it
_cold _nodiscard std::uint64_t process_start(const int pid);                                // its start time now (0: no such process)
_cold _nodiscard bool process_alive(const cluster::ProcessInfo& process);                  // that one still runs (a zombie: ended)
_cold bool process_signal(const cluster::ProcessInfo& process, const int sig);             // that one still (its start time), else nothing sent
// SIGTERM to each, graceMs at most, then SIGKILL to what is left (and what it started meanwhile); exactly those pids
_cold void process_end(std::vector<cluster::ProcessInfo>& tree, const std::set<int>& keep, const std::set<int>& spared, const int graceMs);
// the processes holding NAME=value in their environment (started by an agent marked with it, wherever they went)
_cold _nodiscard std::vector<cluster::ProcessInfo> process_marked(const std::vector<cluster::ProcessInfo>& table, const std::string& variable);
_cold _nodiscard std::string interactive_program(const std::string& command);   // vim, less, top, ssh, a REPL...: the program that needs a terminal in a shell command ("" none)
_cold _nodiscard std::string open_terminal_command(const std::filesystem::path& folder, const std::string& command); // an emulator running it there: its name ("" none found)
_cold void detach(const std::vector<std::string>& args);            // run without waiting (notify-send...)
_cold bool copy_text(const std::string& text);                      // the clipboard: wl-copy, else xclip / xsel; false: none of them
_cold void end_captures(const int ms);                              // the quit: the commands still running stopped, waited for (ms at most)
_cold _nodiscard std::string host_name(void);                          // the name of this computer
_cold _nodiscard std::string git_branch(const std::filesystem::path& folder); // its branch (.git/HEAD up the tree), "" none
_cold void open_folder(const std::filesystem::path& folder);           // the file manager of the desktop on it
_cold _nodiscard std::string open_terminal(const std::filesystem::path& folder); // a terminal there: the one opened ("" none found)
inline std::atomic<bool> quit_signal{false}; // set by catch_quit_signals
_cold void complete_path(void);         // PATH + the folders of the user's tools (~/.local/bin...) it lacks
// A JSONL file kept to its newest lines: at most maxLines (0: any) and maxBytes (0: any); true when it was cut
_cold bool keep_newest(const std::filesystem::path& path, const std::size_t maxLines, const std::uintmax_t maxBytes);
// Debug mode ([debug] enabled / topics): lines of <data>/debug.log, the process named (core, terminal, window, web terminal)
_cold void debug_configure(const bool on, const std::vector<std::string>& topics); // set by the config (its reload too)
_cold void debug_role(const std::string& role);                                     // what this process is (core, terminal...)
_cold _nodiscard bool debug_on(const std::string& topic);                           // core, interfaces, render, voice, service, web, platform
// where a value is between two others, from 0 to 1: the numbers of a display are anything (1e308 - -1e308 is inf, inf / inf no number at all, an index out of it or a bar without end)
_nodiscard inline double between(const double value, const double low, const double high)
{
    const double at = (value / 2.0 - low / 2.0) / (high / 2.0 - low / 2.0);
    return at >= 0.0 ? std::min(at, 1.0) : 0.0;
}
// Json::parse with a limit of depth: nlohmann parses any depth, its copies and its dumps recurse (a line of 200 000 [, from an agent, a device, a file: the stack gone, the core ended by a
// SIGSEGV); too deep: its parse error, or discarded when exceptions are off, like any malformed text
_nodiscard cluster::Json json_parse(const std::string& text, std::nullptr_t callback = nullptr, const bool exceptions = true);
_nodiscard cluster::Json json_parse(std::istream& in, std::nullptr_t callback = nullptr, const bool exceptions = true);
_cold void thread_failed(const char* why);                                          // what ended a thread (guarded): in the debug log
// a thread whose exception is told and ends it alone (out of a std::thread: std::terminate, the core and its sessions gone)
template <typename F, typename... A>
_nodiscard std::thread guarded(F&& work, A&&... args)
{
    return std::thread([work = std::forward<F>(work), ...args = std::forward<A>(args)]() mutable {
        try {
            std::invoke(std::move(work), std::move(args)...);
        } catch (const std::exception& e) {
            cluster::thread_failed(e.what());
        } catch (...) {
            cluster::thread_failed("an unknown exception");
        }
    });
}
_cold void debug(const std::string& topic, const std::string& text);                // one line, only when its topic is on
_cold _nodiscard std::string platform_summary(void);                                // OS, session (wayland / x11), desktop, terminal
_cold _nodiscard inline std::filesystem::path debug_log_path(void) {return cluster::data_dir() / "debug.log";};
_cold inline void ignore_hangup(void)                              {(void)std::signal(SIGHUP, SIG_IGN);}; // the terminal closed leaves the process running (the core kept in background)
_cold void catch_quit_signals(void);    // SIGINT, SIGTERM, SIGHUP (terminal closed), SIGQUIT: quit_requested() (reset by exec)
_cold void set_program_args(const int argc, char** argv);   // the arguments of this run (an update runs them again)
_cold void upgrade_request(const bool restore);             // after the quit: the binary on disk run again, its arguments (+ --restore)
_cold _nodiscard bool upgrade_requested(void);
_cold void upgrade_exec(void);                              // the exec of it (main, after the quit); back only when it failed
_cold void restart_exec(const std::string& crashes);        // the watcher again from the binary on disk after a crash of its core (back: failed)
_cold _nodiscard int version_compare(const std::string& a, const std::string& b);    // "1.4.18" vs "1.4.17": > 0
_cold _nodiscard std::string upgrade_selftest(const std::filesystem::path& binary);   // the binary started alone (own folders, no global session): empty when it runs, else why not
_cold _nodiscard std::string binary_version(const std::filesystem::path& binary);   // its --version ("1.4.18"); empty: not one
_nodiscard inline bool quit_requested(void) {return quit_signal;}; // a signal asked to quit: the interface closes as with its quit key

/* json files */
_cold _nodiscard std::optional<cluster::Json> read_json(const std::filesystem::path& path);
_cold void write_json(const std::filesystem::path& path, const cluster::Json& data); // atomic (tmp + rename), this user only
_cold void write_text(const std::filesystem::path& path, const std::string& text);   // atomic too, the mode of the file it replaces kept

} // namespace end

#endif /* CLUSTER_TOOLS_H */
