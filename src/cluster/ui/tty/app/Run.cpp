/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Run.cpp

File Description:
##  Terminal front-end: start, the loop, the frames, the theme, the sessions shown
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"
#include "cluster/base/Field.hpp"

int cluster::tty_ui::FrameOut::overflow(const int c)
{
    if (c != traits_type::eof()) this->_buffer.push_back(static_cast<char>(c));
    return c;
}

std::streamsize cluster::tty_ui::FrameOut::xsputn(const char* data, const std::streamsize size)
{
    this->_buffer.append(data, static_cast<std::size_t>(size));
    return size;
}

int cluster::tty_ui::FrameOut::sync(void)
{
    if (this->_buffer.empty()) return 0;
    if (this->_buffer.size() >= FRAME_MIN && this->_buffer == this->_last) {
        this->_buffer.clear();
        this->_same = true;
        return 0;
    }
    if (this->_buffer.size() >= FRAME_MIN) this->_same = false;
    this->_last = this->_buffer.size() >= FRAME_MIN ? this->_buffer : std::string();
    const std::string out = "\x1b[?2026h\x1b[?25l" + this->_buffer + "\x1b[?2026l"; // xstyle: ignore LU-ANSI (modes, no color)
    this->_buffer.clear();
    for (std::size_t sent = 0; sent < out.size();) {
        const ssize_t n = ::write(STDOUT_FILENO, out.data() + sent, out.size() - sent);
        if (n <= 0) return n < 0 && errno == EINTR ? 0 : -1;
        sent += static_cast<std::size_t>(n);
    }
    return 0;
}

void cluster::tty_ui::TtyUi::terminalModes_(void) // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    // bracketed paste, focus reporting: at start and after a program in the foreground (an editor turns them off)
    std::cout << "\x1b[?2004h\x1b[?1004h\x1b[>4;1m" << std::flush; // + Shift+Enter told apart from Enter (modifyOtherKeys level 1: only the keys that would be ambiguous) // xstyle: ignore LU-ANSI (modes of the terminal, no color)
}

void cluster::tty_ui::TtyUi::post_(std::function<void(void)> task)
{
    // a result of a thread brought back on the screen: what it does with it can ask the core, which can refuse
    this->_screen.Post([this, task = std::move(task)]() {
        try {
            task();
        } catch (const utils::exception::IException& e) {
            cluster::debug("loop", std::string("a posted task failed: ") + e.info());
            this->status_(cluster::one_line(e.info(), 160), true);
        } catch (const std::exception& e) {
            cluster::debug("loop", std::string("a posted task failed: ") + e.what());
            this->status_(cluster::one_line(e.what(), 160), true);
        }
    });
}

void cluster::tty_ui::TtyUi::quit_(void)
{
    // sessions running (a turn, prompts queued): asked what to do with them ([ui] quit_background), else the quit
    const std::string& mode = this->_manager.config().quitBackground;
    if (mode != "never" && this->_manager.busy()) {
        if (mode == "ask") {
            this->_mode = Mode::QuitAsk;
            return;
        }
        this->_manager.requestBackground();
    }
    this->_screen.Exit();
}

void cluster::tty_ui::TtyUi::switchInstance_(const std::string& name)
{
    // another xcluster: this terminal becomes its interface; what runs here goes on in background
    if (this->_webTty) {
        this->status_("switch instance: from the terminal or the window of the computer", true);
    } else if (!this->_manager.replica() && this->_manager.busy()) {
        this->status_("not switched: sessions are working and this interface runs them ([ui] shared_core off)", true);
    } else {
        if (this->_manager.busy()) this->_manager.requestBackground();
        cluster::request_instance(name);
        this->_screen.Exit();
    }
}

void cluster::tty_ui::TtyUi::run_(const cluster::Action& action, const std::string& input)
{
    const std::string base = action.id.substr(0, action.id.find(':'));
    if (action.ui) cluster::stats_note(this->_manager, "palette", base); // the Features page of the stats (the others: counted by the core)
    // run from the settings (an action of a page, the key of a provider typed): they stay under it, its popup over them, back to them after
    const bool settings = this->_mode == Mode::Settings || (this->_mode == Mode::Prompt && this->_promptReturn == Mode::Settings);
    this->_promptReturn = Mode::Normal;
    if (this->_webTty && (base.starts_with("auth_") || base == "web_trust_ca" || base == "quit_all" || base == "docs")) { // the keys and the computer: from it only
        this->status_("from the computer only", true);
        this->_mode = settings ? Mode::Settings : Mode::Normal;
        if (settings) this->_note = "from the computer only";
        return;
    }
    if (base == "where_folder" || base == "where_terminal") { // a file manager, a terminal on the desktop of the computer
        if (const std::string why = this->programRefused_(); !why.empty()) {
            this->status_(why, true);
            this->_mode = Mode::Normal;
            return;
        }
    }
    const std::string arg = action.id.find(':') == std::string::npos ? "" : action.id.substr(action.id.find(':') + 1);
    this->_mode = Mode::Normal;

    // Actions of the front-end
    if (base == "transcript_top" || base == "transcript_bottom") {
        this->scrollEdge_(base == "transcript_top");
    } else if (base == "layout") {
        this->_manager.setUi("layout", arg);
    } else if (base == "style") {
        this->_manager.setUi("style", arg);
        this->theme_();
    } else if (base == "new_project") {
        this->pick_("new:"); // the projects of this computer, its name typed
    } else if (base == "setting") {
        this->openSettingsAt_(arg);
    } else if (base == "settings_search") {
        this->openSettings_();
        this->_finding = true;
        this->_find.clear();
        this->_hits.clear();
    } else if (base == "settings") {
        this->openSettings_();
    } else if (base == "plugins") {
        this->openPlugins_();
    } else if (base == "agents") {
        this->openAgents_();
    } else if (base == "graph") {
        this->openGraph_(false);
    } else if (base == "machine_sync" || base == "edit_global_prompt" || base == "edit_sessions_prompt" || base == "edit_vocabulary" || base == "edit_words") {
        this->settingsAction_(base == "edit_global_prompt" ? "edit_prompt" : base);
        if (!this->_note.empty() && this->_mode == Mode::Normal) this->status_(this->_note);
    } else if (base == "restore_menu") {
        this->openRestore_();
    } else if (base == "web_devices") {
        this->_webPicked.clear();
        this->_webCursor = 0;
        this->_webConfirm.clear();
        this->_mode = Mode::WebDevices;
    } else if (base == "quit") {
        this->quit_();
    } else if (base == "auth_login" || base == "auth_logout") {
        // the login of an agent is interactive: run in the terminal, the interface comes back after
        this->_screen.WithRestoredIO([&]() {
            try {
                if (base == "auth_login") this->_manager.auth().login(arg);
                else this->_manager.auth().logout(arg);
            } catch (const utils::exception::IException& e) {
                std::cerr << e.info() << std::endl;
            }
            std::cout << "\n[Enter] back to " << cluster::display_name() << std::flush;
            std::string line;
            std::getline(std::cin, line);
        })();
        this->terminalModes_();
        if (settings) this->settingsBack_(); // the page of the accounts read again
    } else {
        // run in the worker: the screen goes on (its progress popup when it takes time), its result back here
        const std::string session = this->_active;
        const std::string running = cluster::one_line(action.title, 60) + "…";
        this->status_(running);
        if (settings) { // the settings open meanwhile
            this->_mode = Mode::Settings;
            this->_note = running;
        }
        this->_worker.push([this, action, input, session, running, settings]() {
            const cluster::ActionResult result = cluster::run_action(this->_manager, *this->_app.voice, action.id, session, input);
            this->post_([this, result, running, settings]() {
                const bool over = settings && this->_mode == Mode::Settings; // still open: its answer told there, they read again (an account)
                if (over && this->_note == running) this->_note.clear();
                if (over && result.ui != "message") this->settingsBack_();
                if (!result.focus.empty()) this->_active = result.focus;
                if (result.ui == "helper") this->openHelper_(result.message);
                if (result.ui == "improve") this->improveStart_(result.message);
                if (result.ui == "vision") { // every project at a glance: its own page
                    this->openVision_(result.data);
                } else if (result.ui == "message" && !result.message.empty()) { // a popup (/info...): never in the conversation
                    this->messageOpen_(result.message, result.error);
                } else if (!result.message.empty() && result.ui != "improve") {
                    this->status_(result.message, result.error);
                    if (over && this->_note.empty() && result.message.find('\n') == std::string::npos) this->_note = result.message;
                }
                if (result.ui.starts_with("term:")) this->handOver_(result.ui.substr(5));
                if (result.ui.starts_with("pick:")) this->pick_(result.ui.substr(5)); // a next step to pick (where it applies)
                if (result.ui.starts_with("instance:")) this->switchInstance_(result.ui.substr(9));
            });
            this->_screen.PostEvent(ftxui::Event::Custom);
        });
    }
}

void cluster::tty_ui::TtyUi::choose_(void)
{
    if (this->_actions.empty()) return;
    const cluster::Action action = this->_actions[static_cast<std::size_t>(this->_selected)];
    if (action.input.empty()) {
        this->run_(action, "");
        return;
    }
    this->_pending = action;
    this->_popup = cluster::action_popup(this->_manager, action);
    this->_prompt = action.fill;
    this->_password = action.id.starts_with("auth_key:");
    this->_promptReturn = Mode::Normal;
    this->_mode = Mode::Prompt;
}

void cluster::tty_ui::TtyUi::scrollEdge_(const bool top)
{
    // the first message (clamped at the drawing: the whole transcript is kept), or the end, followed again
    this->_scroll[this->_active] = top ? std::numeric_limits<int>::max() / 2 : 0;
    this->status_(top ? "start of the transcript" : "end of the transcript");
}

void cluster::tty_ui::TtyUi::theme_(void)
{
    cluster::Config& config = this->_manager.config();
    const std::string name = this->_manager.ui("style", config.style);
    auto it = config.styles.find(name);
    const cluster::Style& style = it != config.styles.end() ? it->second : config.currentStyle();
    this->_theme = make_theme_(style);
    ++this->_themeGen;
    this->_code = {rgb_(style.text, 0xe6e7ea), rgb_(style.muted, 0x7f848e), rgb_(style.accent, 0x7aa2f7), rgb_(style.ok, 0x9ece6a),
        rgb_(style.warn, 0xe0af68), rgb_(style.warn, 0xe0af68), rgb_(style.accent, 0x7dcfff), rgb_(style.surface, 0x24283b), rgb_(style.border, 0x3b4261)};
}

int cluster::tty_ui::TtyUi::run(void)
{
    this->theme_();
    this->vimSync_();
    if (this->_manager.ui("layout", this->_manager.config().layout) == "grid") this->_manager.setUi("layout", "list"); // every start on the list (F2: the grid, the graph)
    if (const std::string start = this->_app.options.layout; start == "graph" || start == "hub" || start == "tree") { // asked on the command line: that view
        this->_manager.setUi("layout", "list");
        if (start == "tree") this->openTree_();
        else this->openGraph_(start == "hub");
    }
    this->_machineStartup = this->_app.askMachine != 0 && !this->_webTty; // the terminal page never maps the computer
    this->_machineKind = this->_app.askMachine;
    this->_restoreAsked = this->_app.askRestore;
    if (this->_app.askRestore) this->_mode = Mode::Restore;
    else if (this->_machineStartup) this->_mode = Mode::Machine;
    this->_editor.setProvider([this, prompt = cluster::completion_provider(this->_manager, [this]() {return this->editSession_();})](const cluster::CompletionKind kind,
        const std::string& query) {
        // a field of a question (Other, a note, its chat, a message to its session: Alt+R): the completion of the prompt (@files, ::sessions, #labels),
        // a /word: the skills and the commands of the agent (never the local ones: never run from there); the chat first its own (/clear, /model, /help),
        // the line told to the session its /clear (the view only) before them
        if (this->_askEdit.empty() || (kind != cluster::CompletionKind::Command && kind != cluster::CompletionKind::Skill)) return prompt(kind, query);
        std::vector<cluster::Candidate> items;
        if (this->_askEdit != "chat" || kind != cluster::CompletionKind::Command) {
            items = prompt(cluster::CompletionKind::Skill, query);
            std::erase_if(items, [](const cluster::Candidate& c) {return c.startOnly;}); // never run from a field
            if (this->_askEdit == "tell" && kind == cluster::CompletionKind::Command && cluster::TELL_CLEAR.first.starts_with(query))
                items.insert(items.begin(), {cluster::TELL_CLEAR.first, cluster::TELL_CLEAR.first, cluster::TELL_CLEAR.second, false, "this view"});
            return items;
        }
        for (const auto &[name, what]: cluster::CHAT_COMMANDS)
            if (name.starts_with(query)) items.push_back({name, name, what, false, "this chat"});
        return items;
    });
    termios original{};
    const bool tty = ::tcgetattr(STDIN_FILENO, &original) == 0;
    if (tty) {
        termios raw = original;
        raw.c_iflag &= ~static_cast<tcflag_t>(IXON);
        (void)::tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    }
    FrameOut frames;
    std::streambuf* const previous = std::cout.rdbuf(&frames);
    this->terminalModes_();
    this->_screen.ForceHandleCtrlC(false);
    this->_screen.ForceHandleCtrlZ(false);
    // not stopped by a signal either (kill -TSTP, a terminal sending it): it stays in the foreground
    const sighandler_t stop = std::signal(SIGTSTP, SIG_IGN);

    // Redraw when something changed (sessions, voice, git), at least once a second (timers)
    std::atomic<bool> alive{true};
    std::thread refresher = cluster::guarded([&]() {
        std::uint64_t last = 0;
        int ticks = 0;
        int spins = 0;
        int polls = 0;
        int held = 0; // turns since the last drawing asked
        while (alive) {
            // the typing effect (25 images / s), the spinners (8 images / s: they turn every 120 ms), a change told by the core (at most 8
            // a second: a key draws by itself), else once a second (timers), every 2 s while the screen comes out unchanged (an idle
            // frame still costs its whole layout); not looked at: 2 a second at most; a quit signal: out
            const bool away = this->_unfocused;
            std::this_thread::sleep_for(std::chrono::milliseconds(away ? 500 : 40));
            if (cluster::quit_requested()) {
                this->_screen.Exit();
                break;
            }
            if (++polls >= 25) { // an interface of the core: a setting changed elsewhere followed, like in the window
                polls = 0;
                if (this->_manager.replica() && this->_manager.config().reload()) last = 0;
            }
            const std::uint64_t version = this->_manager.version() + this->_app.voice->version();
            const bool spin = !away && this->_spinning && ++spins >= 3;
            const bool changed = ++held >= (away ? 1 : 3) && version != last;
            if (changed || (!away && this->_animating) || this->_sendPending || spin || ++ticks >= (away ? 4 : frames.same() && !this->_draftDue ? 50 : 25)) {
                last = version;
                held = 0;
                ticks = 0;
                spins = 0;
                this->_screen.PostEvent(ftxui::Event::Custom);
            }
        }
    });
    if (cluster::trim(this->_editor.text()).empty()) // the prompt left unsent at the last quit / crash: back in the prompt
        if (const std::optional<cluster::Draft> kept = this->_manager.draftLoad(this->draftKey_())) {
            this->_editor.load(*kept);
            this->_draftSaved = this->_draftSeen = this->_editor.text();
            this->status_("your unsent prompt is back");
        }
    // a frame that fails (a value of the core of a shape not expected): told in its place, the interface goes on (out of here: the terminal gone, its prompt lost)
    ftxui::Component root = ftxui::Renderer([this]() -> ftxui::Element {
        // these signals again: the loop of FTXUI takes them when it starts (again after a program in the foreground), its handler only records them and a fault
        // runs again for ever: no exit, no terminal given back, a core of the computer busy
        struct sigaction now{};
        if (::sigaction(SIGSEGV, nullptr, &now) == 0 && now.sa_handler != terminal_fatal_) terminal_fatal_install_();
        try {
            // the autonomous mode: its dashboard instead of everything (nothing behind it reached), q then y quits it
            if (const cluster::Json a = this->_manager.autonome(); a.value("on", false)) {
                const cluster::Json o = cluster::json_field(a, "options", cluster::Json::object());
                const cluster::Json c = cluster::json_field(a, "counts", cluster::Json::object());
                const std::int64_t since = (cluster::now() - a.value("since", cluster::now())) / 60;
                ftxui::Elements rows;
                rows.push_back(ftxui::text(std::string(a.value("over", false) ? " Autonomous mode - window over" : a.value("finished", false) ? " Autonomous mode - all done"
                    : " Autonomous mode") + " · " + (since >= 60 ? std::to_string(since / 60) + " h " : std::string()) + std::to_string(since % 60) + " min") | ftxui::bold
                    | ftxui::color(this->_theme.accent));
                rows.push_back(ftxui::paragraph(" permissions " + o.value("permissions", std::string()) + " · models " + o.value("models", std::string()) + " · questions "
                    + o.value("questions", std::string()) + " · global's questions " + o.value("global_questions", std::string()) + " · retries "
                    + (o.value("retries", 0) > 0 ? std::to_string(o.value("retries", 0)) : std::string("no limit")) + " · on by " + a.value("by", std::string("user")))
                    | ftxui::color(this->_theme.muted));
                ftxui::Elements tiles;
                for (const char* key: {"allowed", "denied", "answered", "global", "waiting", "retried"})
                    tiles.push_back(ftxui::vbox({ftxui::text(std::to_string(c.value(key, 0))) | ftxui::bold, ftxui::text(key) | ftxui::color(this->_theme.muted)}) | ftxui::border);
                rows.push_back(ftxui::hbox(std::move(tiles)));
                for (const cluster::Snapshot& s: this->_manager.listLight(true))
                    if (s.state != cluster::State::Stopped)
                        rows.push_back(ftxui::hbox({ftxui::text(" " + s.spec.name + " ") | ftxui::bold, ftxui::text(std::string(cluster::state_label(s))
                            + (s.spec.summary.empty() ? "" : " · " + cluster::one_line(s.spec.summary, 60))) | ftxui::color(this->_theme.muted) | ftxui::flex,
                            ftxui::text("  " + this->_manager.tokensLabel(s, true) + " ") | ftxui::color(this->_theme.muted)}));
                const cluster::Json log = cluster::json_field(a, "log", cluster::Json::array());
                rows.push_back(ftxui::separator());
                for (std::size_t i = log.size() > 6 ? log.size() - 6 : 0; i < log.size(); ++i)
                    rows.push_back(ftxui::text(" " + cluster::clock_time(log[i].value("at", static_cast<std::int64_t>(0))) + " " + log[i].value("name", std::string("xcluster")) + ": "
                        + log[i].value("decision", std::string()) + " - " + cluster::one_line(log[i].value("what", std::string()), 100)) | ftxui::color(this->_theme.muted));
                rows.push_back(ftxui::filler());
                rows.push_back(this->_autonomeStep == 1 ? ftxui::text(" Quit the autonomous mode? Nothing is decided for you any more.  y: yes, quit   n: stay")
                    | ftxui::bold | ftxui::color(this->_theme.error) : ftxui::text(" q: quit the mode (asked again)") | ftxui::color(this->_theme.muted));
                return ftxui::vbox(std::move(rows)) | ftxui::border;
            }
            return this->render_();
        } catch (const std::exception& e) {
            cluster::debug("render", std::string("a frame failed: ") + e.what());
            return ftxui::vbox({ftxui::text(" this screen could not be drawn: " + cluster::one_line(e.what(), 200)) | ftxui::color(this->_theme.error), ftxui::filler()});
        }
    });
    // Ctrl+Z: its action (undo) or nothing, never the interface stopped in the background
    root = ftxui::CatchEvent(root, [this](ftxui::Event event) {
        // an action that fails (the core refused it, a session not loaded yet, a value it cannot take): told, never a crash
        try {
            if (this->_manager.autonome().value("on", false)) { // the autonomous mode: q, then y quits; every other key / click kept from what is behind
                if (this->_autonomeStep == 0 && (event == ftxui::Event::Character('q') || event == ftxui::Event::Character('Q'))) this->_autonomeStep = 1;
                else if (this->_autonomeStep == 1 && (event == ftxui::Event::Character('n') || event == ftxui::Event::Escape)) this->_autonomeStep = 0;
                else if (this->_autonomeStep == 1 && (event == ftxui::Event::Character('y') || event == ftxui::Event::Character('Y'))) {
                    this->_autonomeStep = 0;
                    const cluster::Json done = this->_manager.autonomeStop(true);
                    this->messageOpen_("# Back: what happened\n\n" + done.value("recap", std::string("autonomous mode off")), false);
                }
                return true;
            }
            return this->event_(event) || event.input() == "\x1a";
        } catch (const utils::exception::IException& e) {
            this->status_(cluster::one_line(e.info(), 160), true);
        } catch (const std::exception& e) {
            this->status_(cluster::one_line(e.what(), 160), true);
        }
        return true;
    });
    cluster::debug("render", "terminal " + std::to_string(this->_screen.dimx()) + "x" + std::to_string(this->_screen.dimy()) + " (" + cluster::platform_summary() + ")");
    // what still gets out of the loop (the terminal library itself): told, the loop started again, the interface kept; 5 times
    // in 10 s: out by the normal way below (draft kept, terminal given back)
    for (int failed = 0, since = 0;;) {
        try {
            this->_screen.Loop(root);
            break;
        } catch (const std::exception& e) {
            cluster::debug("loop", std::string("the loop failed: ") + e.what());
            const int now = static_cast<int>(cluster::now());
            if (now - since > 10) {
                since = now;
                failed = 0;
            }
            if (++failed >= 5) break;
            this->status_(cluster::one_line(e.what(), 160), true);
            this->terminalModes_();
        }
    }
    this->_worker.stop(); // the running job ends before the screen goes
    this->draftKeep_(true); // what is typed and not sent: kept for the next start (after it: its last word)
    // the terminal as it was: the frames buffer out first (it hides the cursor), then the modes off, the cursor
    // shown, the synchronized update closed
    std::cout << std::flush;
    std::cout.rdbuf(previous);
    std::cout << "\x1b[?2026l\x1b[?1004l\x1b[?2004l\x1b[>4;0m\x1b[?25h" << std::flush; // xstyle: ignore LU-ANSI (modes of the terminal, no color)
    if (tty) ::tcsetattr(STDIN_FILENO, TCSANOW, &original);
    alive = false;
    refresher.join();
    (void)std::signal(SIGTSTP, stop);
    return 0;
}
