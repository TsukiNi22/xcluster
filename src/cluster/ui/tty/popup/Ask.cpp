/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Ask.cpp

File Description:
##  Terminal front-end: the question of an agent (its popup, its fields, its keys)
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"
#include "cluster/base/Field.hpp"

bool cluster::tty_ui::TtyUi::behindAsk_(const ftxui::Mouse& mouse) const
{
    // the question popup shown, the mouse outside it: on the screen behind, hovered, scrolled and right-clicked as without the popup
    if (this->_mode != Mode::Question) return false;
    for (const Click& c: this->_clicks)
        if (c.layer == 1 && !c.act && c.box.Contain(mouse.x, mouse.y)) return false;
    return true;
}

std::optional<cluster::Ask> cluster::tty_ui::TtyUi::askNow_(void) const
{
    // the question waiting, in the shape drawn and read here (ask_question_)
    std::optional<cluster::Ask> ask = this->_manager.asking().current();
    if (!ask) return ask;
    cluster::Json questions = cluster::Json::array();
    if (ask->questions.is_array())
        for (const cluster::Json& given: ask->questions)
            questions.push_back(ask_question_(given));
    if (questions.empty()) questions.push_back(ask_question_(ask->questions));
    ask->questions = std::move(questions);
    ask->index = std::min(ask->index, ask->questions.size() - 1);
    return ask;
}

bool cluster::tty_ui::TtyUi::askShown_(const cluster::Ask& ask) const
{
    // the question of a sub-session: on the global session ([sessions] questions_to_global), else on its own one; one of the global session on it
    // only (another session shown: the popup out of the way, the question waiting); never over the Tasks session
    if (this->_active == TASKS_ID) return false;
    if (!ask.can("chat") && this->_active == ask.session) return true; // a popup of xcluster: where it was asked too
    if (ask.session != GLOBAL_ID && this->_manager.config().questionsToGlobal) return this->_active == GLOBAL_ID;
    return this->_active == ask.session;
}

bool cluster::tty_ui::TtyUi::askAside_(const std::string& action, const std::string& key, const bool typing)
{
    // the keys of xcluster itself in the question popup (settings, a new session, another session, the graph, the palette...): done, the question
    // left waiting on its session (its popup back when its session is shown); the keys of a field typed stay its own (Ctrl+K: cut to the end)
    static const std::set<std::string> actions = {"palette", "next_session", "prev_session", "new_session", "restore", "settings", "stats", "agents", "graph",
        "vision", "layout", "help", "search", "mute", "session_up", "session_down", "session_left", "session_right", "session_page_up", "session_page_down",
        "session_first", "session_last"};
    static const std::set<std::string> field = {"Ctrl+A", "Ctrl+E", "Ctrl+U", "Ctrl+K", "Ctrl+W"};
    return actions.contains(action) && !(typing && field.contains(key));
}

std::string cluster::tty_ui::TtyUi::firstKey_(const std::string& action) const
{
    // the first of the keys of an action ("Ctrl+N|Alt+N": Ctrl+N), to tell it
    const std::string& keys = this->_manager.config().keys.at(action);
    return keys.substr(0, keys.find('|'));
}

void cluster::tty_ui::TtyUi::askSession_(void)
{
    // Alt+S: a whole session about the question (the model of its session, tables, code, pictures, no length), shown; the question waits
    // (a chip in the bar), its popup back on its session
    std::string id;
    const std::string done = this->_manager.asking().sessionAbout(id);
    this->status_(done, id.empty());
    if (id.empty()) return;
    this->_askChat = false;
    this->_mode = Mode::Normal;
    this->_active = id;
}

void cluster::tty_ui::TtyUi::askToggle_(void)
{
    // the question key: its popup put aside (the question waits, a chip in the bar), back on it, or taken to the session where it is answered
    const std::optional<cluster::Ask> ask = this->_manager.asking().current();
    try {
        if (!ask) { // none open: the first of the pending list
            this->status_(this->_manager.askOpen("", ""));
            return;
        }
        if (this->_mode == Mode::Question) { // later: it goes to the pending list, its session goes on
            this->_askLater = ask->requestId;
            this->_askLaterOn = this->_active;
            this->_askLaterWork = !cluster::ask_work(*ask).empty();
            this->_askChat = false;
            this->_mode = Mode::Normal;
            // a session at it (the global answering, its asker rewriting): put aside only, that work goes on, seen in the question bar
            if (this->_askLaterWork) {
                this->status_(ask->name + ": put aside, still being worked on (" + this->firstKey_("question") + " to see it)");
                return;
            }
            this->status_(ask->name + ": " + this->_manager.askLater(ask->session, ask->requestId) + " (" + this->firstKey_("question") + " or the chip in the bar)");
            return;
        }
    } catch (const utils::exception::IException& e) {
        this->status_(e.info(), true);
        return;
    }
    this->_askLater.clear(); // its popup at the next drawing, on the session where it is answered
    if (!this->askShown_(*ask)) this->_active = ask->session == GLOBAL_ID || this->_manager.config().questionsToGlobal ? GLOBAL_ID : ask->session;
}

ftxui::Element cluster::tty_ui::TtyUi::askChip_(void)
{
    // a question waiting, its popup not shown (put aside, another session shown, a dialog open): a chip in the bar, a click (or the question key) to answer it
    const std::optional<cluster::Ask> ask = this->_manager.asking().current();
    if (this->_mode == Mode::Question) return ftxui::emptyElement();
    if (!ask) { // none waits: the ones put on later, counted
        std::size_t pending = 0;
        for (const cluster::Snapshot& s: this->_manager.listLight(true)) pending += s.pendingLater();
        if (pending == 0) return ftxui::emptyElement();
        return this->tap_(ftxui::text(" ? " + std::to_string(pending) + " later (" + this->firstKey_("question") + ") ") | ftxui::color(this->_theme.warn), 0,
            [this]() {this->askToggle_();});
    }
    return this->tap_(ftxui::text(" ? " + ask->name + " asks (" + this->firstKey_("question") + ") ") | ftxui::bold | ftxui::color(this->_theme.bg)
        | ftxui::bgcolor(this->_theme.warn), 0, [this]() {this->askToggle_();});
}

std::string cluster::tty_ui::TtyUi::askFieldText_(void) const
{
    // the text of the field held by the editor: its pasted texts whole, its pictures by their path, the hidden ids of its /words out
    std::string text = cluster::slash_untag(this->_editor.plain());
    for (const auto &[label, path]: this->_editor.imagesIn(this->_editor.text()))
        for (std::size_t at = text.find(label); at != std::string::npos; at = text.find(label, at + path.size()))
            text.replace(at, label.size(), path);
    return text;
}

void cluster::tty_ui::TtyUi::askTell_(const bool tell, const cluster::Ask& ask)
{
    // Alt+C: the chat about the question (a small model); Alt+R: told to the session asking (the tool ask of xcluster only)
    if (!ask.can(tell ? "tell" : "chat")) {
        if (tell && ask.can("chat")) // an agent's, asked by another tool
            this->status_("Alt+R tells the session through the tool ask of xcluster ([agent] questions = xcluster): this question came from AskUserQuestion", true);
        return;
    }
    this->_askChat = true;
    this->_askTell = tell;
    this->_askNote = -1;
    this->askFieldSync_();
}

void cluster::tty_ui::TtyUi::askCancel_(const std::string& what)
{
    const std::optional<cluster::Ask> ask = this->askNow_();
    const cluster::Json done = this->_manager.asking().cancel(what);
    const std::string which = done.value("what", std::string());
    if (const std::string said = done.value("done", std::string()); !said.empty()) this->status_(said, which.empty());
    std::string text = done.value("text", std::string());
    if (!ask || text.empty() || (which != "chat" && which != "tell")) return; // a free text read: still on Other
    this->_askChat = true;
    this->_askTell = which == "tell";
    this->_askNote = -1;
    this->askFieldSync_();
    if (this->_askEdit != which) return;
    if (const std::string typed = this->askFieldText_(); !typed.empty()) text += "\n" + typed; // what was typed meanwhile, after it
    this->_editor.load({text, {}, {}});
}

void cluster::tty_ui::TtyUi::askFieldSync_(void)
{
    // the answer on Other / the chat of the question shown: the editor of the prompt edits it right in the popup (completion of @files, /skills,
    // ::sessions, colours, pictures and long texts as blocks, $EDITOR); the prompt typed before kept aside, back once the field is left. A field
    // left keeps its blocks for when it comes back (unless its text was changed elsewhere: the web page, the window, the voice)
    std::string want;
    std::string key;
    std::optional<cluster::Ask> ask;
    if (this->_mode == Mode::Question) ask = this->askNow_();
    if (ask && !ask->review && ask->index < ask->questions.size()) {
        const int count = static_cast<int>(cluster::json_field(ask->questions[ask->index], "options", cluster::Json::array()).size());
        if (this->_askNote >= 0 && (this->_askNoteAt != ask->index || this->_askNote >= count)) this->_askNote = -1; // another question shown
        if (this->_askChat && !ask->can("chat")) this->_askChat = false; // another popup shown: one without a chat
        if (this->_askChat) {
            want = this->_askTell && ask->can("tell") ? "tell" : "chat";
            key = ask->requestId + ":" + want;
        } else if (this->_askNote >= 0) {
            want = "note";
            key = ask->requestId + ":note:" + std::to_string(ask->index) + ":" + std::to_string(this->_askNote);
        } else if (ask->cursor == count && !ask->menu) {
            want = "other";
            key = ask->requestId + ":" + std::to_string(ask->index);
        }
    } else {
        this->_askNote = -1;
    }
    if (want == this->_askEdit && key == this->_askEditKey) return;
    if (!this->_askEdit.empty()) this->_askFields[this->_askEditKey] = {this->_editor.draft(), this->askFieldText_()};
    if (want.empty()) {
        this->_editor.load(this->_askEditSaved);
        this->_askEditSaved = {};
        this->_askEdit.clear();
        this->_askEditKey.clear();
        this->_askEditSession.clear();
        this->historyReset_();
        return;
    }
    if (this->_askEdit.empty()) {
        this->_askEditSaved = this->_editor.draft();
        this->historyReset_();
        // what is written is kept, of a question put aside too; past a long run of questions, only the ones of this popup
        const std::string prefix = ask->requestId + ":";
        if (this->_askFields.size() > 64)
            std::erase_if(this->_askFields, [&prefix](const std::pair<const std::string, std::pair<cluster::Draft, std::string>>& kept) {return !kept.first.starts_with(prefix);});
    }
    this->_askEdit = want;
    this->_askEditKey = key;
    this->_askEditSession = ask->session;
    this->_editor.setPasteLimits(this->_manager.config().pasteLines, this->_manager.config().pasteChars);
    const std::map<std::string, std::pair<cluster::Draft, std::string>>::const_iterator kept = this->_askFields.find(key);
    if (kept != this->_askFields.end() && (want != "other" || kept->second.second == ask->other)) this->_editor.load(kept->second.first);
    else if (want == "other") this->_editor.load({ask->other, {}, {}});
    else if (want == "note") { // the note it has
        const auto noted = ask->notes.find(ask->index);
        const auto text = noted == ask->notes.end() ? std::map<int, std::string>::const_iterator() : noted->second.find(this->_askNote);
        this->_editor.load({noted != ask->notes.end() && text != noted->second.end() ? text->second : std::string(), {}, {}});
    } else {
        this->_editor.load({std::string(), {}, {}});
    }
}

void cluster::tty_ui::TtyUi::askFieldPush_(void)
{
    // the answer on Other told to the question at each change (the other interfaces show it, Enter gives it); the chat: kept until sent
    if (this->_askEdit != "other") return;
    const std::optional<cluster::Ask> ask = this->askNow_();
    if (!ask || ask->requestId + ":" + std::to_string(ask->index) != this->_askEditKey) return;
    const std::string text = this->askFieldText_();
    if (text != ask->other) this->_manager.asking().setOther(text);
}

bool cluster::tty_ui::TtyUi::askFieldKey_(const ftxui::Event& event, const std::string& key, const cluster::Ask& ask, const int count, const bool multi)
{
    // a key on the answer on Other / in the chat of the question (the editor of the prompt in the popup): its completion (Tab, Enter, ↑↓, Esc), the
    // clipboard (a picture, a long text: a block), $EDITOR (the edit key), the editing keys of the prompt. Enter: Other ticked / unticked (several
    // choices) or the answer given, the chat sent; ↑↓ past its first / last line: the options; ← on an empty answer, → at its end: the question
    // before / after. false: not a key of the field (the popup takes it)
    if (this->_askEdit.empty() || event.is_mouse() || event == ftxui::Event::Custom) return false;
    cluster::Asking& asking = this->_manager.asking();
    const bool chat = this->_askEdit == "chat" || this->_askEdit == "tell" || this->_askEdit == "note"; // the chat, told to the session (Alt+R), a note (n)
    if (this->_editor.completing()) {
        if (event == ftxui::Event::Tab) {
            this->_editor.tab();
            this->askFieldPush_();
            return true;
        }
        if (event == ftxui::Event::Return) { // its choice taken; nothing changed by it: Enter does what it does
            const std::string before = this->_editor.text();
            this->_editor.accept();
            this->askFieldPush_();
            if (cluster::trim(cluster::slash_untag(this->_editor.text())) != cluster::trim(cluster::slash_untag(before))) return true;
        } else if (event == ftxui::Event::ArrowUp || event == ftxui::Event::ArrowDown) {
            this->_editor.select(event == ftxui::Event::ArrowUp ? -1 : 1);
            return true;
        } else if (event == ftxui::Event::Escape) {
            this->_editor.dismiss();
            return true;
        }
    }
    const std::string& raw = event.input();
    if (raw == "\x1b\r" || raw == "\x1b\n" || raw == "\x1b[13;2u" || raw == "\x1b[27;2;13~") { // xstyle: ignore LU-ANSI (read)
        this->_editor.insert("\n"); // Alt+Enter / Shift+Enter: a new line
        this->askFieldPush_();
        return true;
    }
    if (cluster::key_action(this->_manager.config(), key) == "edit") { // the whole field in $EDITOR
        this->externalEdit_();
        this->askFieldPush_();
        return true;
    }
    if (paste_key_(event) && !this->_webTty) { // the clipboard: a picture as a block ([Image #N], its path in the answer), a long text as a block
        this->paste_();
        return true;
    }
    if (key == "Alt+C" || key == "Alt+R") {
        this->askTell_(key == "Alt+R", ask);
        return true;
    }
    if (key == "Alt+S") {
        this->askSession_();
        return true;
    }
    if (event == ftxui::Event::Escape) { // the chat: back to the options, its draft kept; Other: the question declined (the popup); a note: left as it was
        if (!chat) return false;
        if (this->_askEdit == "note") {
            this->_askFields.erase(this->_askEditKey);
            this->_askNote = -1;
            this->askFieldSync_();
            return true;
        }
        this->_askChat = false;
        return true;
    }
    if (key == this->_manager.config().keys.at("global") || (!chat && (event == ftxui::Event::Tab || event == ftxui::Event::TabReverse))) return false;
    if (event == ftxui::Event::Return) {
        if (this->_askEdit == "note") { // the note kept on its option (empty: removed), sent with its answer
            asking.note(static_cast<int>(ask.index), this->_askNote, this->askFieldText_());
            this->_askFields.erase(this->_askEditKey);
            this->_askNote = -1;
            this->askFieldSync_();
        } else if (chat) {
            const bool tell = this->_askEdit == "tell";
            if (const std::string done = tell ? asking.tell(this->askFieldText_()) : asking.chat(this->askFieldText_()); !done.empty()) {
                this->status_(done, true);
            } else {
                this->_editor.clear();
                this->_askFields.erase(this->_askEditKey);
            }
        } else if (multi) { // like any option: ticked / unticked, never on (↓ to Next, Tab / → at its end: on)
            if (cluster::trim(ask.other).empty() && !ask.picked.contains(count)) this->status_("type your answer on Other, then Enter ticks it", true);
            else asking.toggle();
        } else {
            this->askNext_(); // one choice: what is typed is the answer
        }
        return true;
    }
    if (const std::optional<Arrow> arrow = arrow_(event); arrow && arrow->dy != 0 && !arrow->ctrl) {
        // a row of the field (as wrapped), its lines; past its first / last one: the options (the chat: stays)
        if (this->visualStep_(arrow->dy, arrow->shift)) return true;
        if (arrow->dy < 0 && !this->_editor.onFirstLine()) this->_editor.lineUp(arrow->shift);
        else if (arrow->dy > 0 && !this->_editor.onLastLine()) this->_editor.lineDown(arrow->shift);
        else if (!chat && !arrow->shift) asking.move(arrow->dy);
        return true;
    } else if (arrow && arrow->dx != 0) {
        const bool plain = !chat && !arrow->ctrl && !arrow->shift;
        if (plain && arrow->dx < 0 && this->_editor.text().empty() && ask.index > 0) {
            asking.back(); // an empty answer: the question before
        } else if (plain && arrow->dx > 0 && this->_editor.cursor() >= this->_editor.text().size()) {
            if (!asking.forward()) this->status_("choose an option first (Enter)", true); // at its end: the next question
        } else if (arrow->ctrl) {
            arrow->dx < 0 ? this->_editor.wordLeft(arrow->shift) : this->_editor.wordRight(arrow->shift);
        } else {
            arrow->dx < 0 ? this->_editor.left(arrow->shift) : this->_editor.right(arrow->shift);
        }
        return true;
    }
    if (event == ftxui::Event::Backspace) this->_editor.backspace();
    else if (event == ftxui::Event::Delete) this->_editor.erase();
    else if (home_end_(event) == 'H') this->_editor.home(event.input() == "\x1b[1;2H"); // xstyle: ignore LU-ANSI (read)
    else if (home_end_(event) == 'F') this->_editor.end(event.input() == "\x1b[1;2F"); // xstyle: ignore LU-ANSI (read)
    else if (event == ftxui::Event::Character(' ')) this->_editor.space();
    else if (event.is_character()) this->_editor.insert(event.character());
    else if (!cluster::editing_key(this->_editor, event, true, false)) return false; // the other editing keys (words, kill ring, undo...)
    this->askFieldPush_();
    return true;
}

void cluster::tty_ui::TtyUi::askCheck_(void)
{
    // the question waiting (any session): its popup where it is shown; answered elsewhere (voice, MCP, web): closed
    cluster::Asking& asking = this->_manager.asking();
    (void)asking.check();
    const std::optional<cluster::Ask> ask = asking.current();
    if (!this->_askLater.empty() && (!ask || ask->requestId != this->_askLater || this->_active != this->_askLaterOn)) this->_askLater.clear(); // left: back next time
    if (this->_askLaterWork && ask && cluster::ask_work(*ask).empty()) this->_askLater.clear(); // its work over: back, to be checked or answered
    const bool show = ask && this->askShown_(*ask) && this->_askLater.empty();
    if (this->_mode == Mode::Question && !show) this->_mode = Mode::Normal;
    if (this->_mode != Mode::Normal) return;
    if (this->_manager.machineRequest() != this->_machineSeen) { // the global session asked to map this computer again (the interfaces on the computer)
        this->_machineSeen = this->_manager.machineRequest();
        if (!this->_webTty) this->settingsAction_("machine_sync");
        return;
    }
    if (show) {
        this->_mode = Mode::Question;
        return;
    }
    // a device of the web access asks to connect: its popup (once; Esc: later, the palette)
    if (const std::optional<cluster::WebStatus> web = cluster::web_status(this->_manager))
        for (const cluster::WebDevice& d: web->devices)
            if (d.state == "waiting" && !this->_webLater.contains(d.id)) {
                this->_webAsk = d.id;
                this->_mode = Mode::WebApprove;
                return;
            }
}

ftxui::Elements cluster::tty_ui::TtyUi::askMenu_(const cluster::Ask& a, const std::size_t inner)
{
    // the questions sorted in categories: the menu of them, each answered / partial / empty (↑↓ or a click, Enter or its number goes into one),
    // Next (the next one not finished; all answered: the review of all), Submit (its confirmation first: what is left told, sent as it is)
    const std::function<ftxui::Element(ftxui::Element, const ftxui::Event&)> press = [this](ftxui::Element element, const ftxui::Event& key) {
        return this->tap_(std::move(element), 1, [this, key]() {(void)this->event_(key);});
    };
    const std::vector<cluster::AskCategory> categories = cluster::ask_categories(a.questions);
    const int rows = static_cast<int>(categories.size());
    std::vector<std::size_t> given;
    std::size_t answered = 0;
    for (const cluster::AskCategory& c: categories) {
        given.push_back(cluster::ask_answered(a, c));
        answered += given.back();
    }
    const bool all = answered == a.questions.size();
    ftxui::Elements lines = {ftxui::hbox({ftxui::text(" " + a.name + " asks") | ftxui::bold,
        ftxui::text("  · " + std::to_string(rows) + " categories · " + std::to_string(answered) + "/" + std::to_string(a.questions.size()) + " answered")
        | ftxui::color(this->_theme.muted), ftxui::text(a.session != this->_active ? "  (it waits for your answer)" : "") | ftxui::color(this->_theme.warn)}), ftxui::text("")};
    for (int c = 0; c < rows; ++c) {
        const cluster::AskCategory& category = categories[static_cast<std::size_t>(c)];
        const std::size_t total = category.to - category.from;
        const std::size_t done = given[static_cast<std::size_t>(c)];
        const bool adapted = std::any_of(a.adapted.begin(), a.adapted.end(), [&category](const std::size_t i) {return i >= category.from && i < category.to;});
        const ftxui::Color ink = done == total ? this->_theme.ok : done == 0 ? this->_theme.muted : this->_theme.warn;
        const bool here = c == a.cursor && !a.confirm;
        const std::string head = std::string(" ") + (here ? "› " : "  ") + std::to_string(c + 1) + ". ";
        ftxui::Elements row = {ftxui::hbox({ftxui::text(head), ftxui::text(std::string(done == total ? "✓ " : done == 0 ? "○ " : "◐ ")) | ftxui::color(ink),
            ftxui::text(category.name) | ftxui::bold, ftxui::filler(),
            ftxui::text(std::string(adapted ? "⚠ " : "") + std::to_string(done) + "/" + std::to_string(total) + "  " + (done == total ? "answered" : done == 0 ? "empty" : "partial") + " ")
            | ftxui::color(adapted ? this->_theme.warn : ink)})};
        const std::size_t indent = static_cast<std::size_t>(width_(head)) + 2;
        const std::size_t room = inner > indent + 10 ? inner - indent : 10;
        for (const std::string& line: wrap_(category.about, room))
            row.push_back(ftxui::text(std::string(indent, ' ') + line) | ftxui::color(this->_theme.muted));
        ftxui::Element element = ftxui::vbox(std::move(row));
        lines.push_back(this->tap_(here ? element | ftxui::bgcolor(this->_theme.border) : element | ftxui::color(this->_theme.text), 1,
            [this, c]() {this->_manager.asking().enter(c);}));
    }
    lines.push_back(ftxui::text(""));
    const bool onNext = a.cursor == rows && !a.confirm;
    const bool onSubmit = a.cursor == rows + 1 && !a.confirm;
    ftxui::Element next = ftxui::text(std::string(" ") + (onNext ? "› " : "  ") + (all ? "Review all →" : "Next →  the next category not finished")) | ftxui::color(this->_theme.accent);
    ftxui::Element send = ftxui::text(std::string(" ") + (onSubmit ? "› " : "  ") + "Submit" + (all ? "" : "  (" + std::to_string(a.questions.size() - answered) + " left)"))
        | ftxui::color(all ? this->_theme.ok : this->_theme.warn);
    lines.push_back(this->tap_(onNext ? next | ftxui::bold | ftxui::bgcolor(this->_theme.border) : next, 1, [this]() {this->_manager.asking().enter(-1);}));
    lines.push_back(this->tap_(onSubmit ? send | ftxui::bold | ftxui::bgcolor(this->_theme.border) : send, 1, [this]() {this->status_(this->_manager.asking().submit(false));}));
    if (a.confirm) { // Submit: what is left told first (sent as it is: the questions left told to the agent), Submit / Cancel
        ftxui::Elements window = {ftxui::text(all ? " Submit every answer?" : " Submit with questions left?") | ftxui::bold};
        for (int c = 0; c < rows; ++c) {
            const cluster::AskCategory& category = categories[static_cast<std::size_t>(c)];
            const std::size_t done = given[static_cast<std::size_t>(c)];
            if (done < category.to - category.from)
                window.push_back(ftxui::text(std::string(done == 0 ? "   ○ " : "   ◐ ") + category.name + ": " + (done == 0 ? "empty" : std::to_string(done) + "/"
                    + std::to_string(category.to - category.from) + " answered")) | ftxui::color(done == 0 ? this->_theme.muted : this->_theme.warn));
        }
        window.push_back(ftxui::paragraph(all ? " every question answered" : " the questions left are told to " + a.name + " as not answered") | ftxui::color(this->_theme.muted));
        window.push_back(ftxui::text(""));
        ftxui::Element yes = ftxui::text(std::string(a.cursor == 0 ? "› " : "  ") + "1. Submit (Enter) ") | ftxui::color(this->_theme.ok);
        ftxui::Element no = ftxui::text(std::string(a.cursor == 1 ? "› " : "  ") + "2. Cancel (Esc) ") | ftxui::color(this->_theme.error);
        window.push_back(ftxui::hbox({ftxui::text(" "), this->tap_(a.cursor == 0 ? yes | ftxui::bold | ftxui::bgcolor(this->_theme.border) : yes, 1,
            [this]() {this->status_(this->_manager.asking().submit(true));}), ftxui::text("   "),
            this->tap_(a.cursor == 1 ? no | ftxui::bold | ftxui::bgcolor(this->_theme.border) : no, 1, [this]() {this->_manager.asking().back();})}));
        lines.push_back(ftxui::text(""));
        lines.push_back(ftxui::window(ftxui::text(" submit ") | ftxui::color(this->_theme.muted), ftxui::vbox(std::move(window))) | ftxui::color(this->_theme.border));
    }
    lines.push_back(ftxui::text(""));
    lines.push_back(ftxui::flexbox(a.confirm ? ftxui::Elements{ftxui::text(" ←→ / ↑↓ move · "), press(ftxui::text("Enter does it · "), ftxui::Event::Return),
        press(ftxui::text("Esc cancel"), ftxui::Event::Escape)} : ftxui::Elements{ftxui::text(" ↑↓ move · "), press(ftxui::text("Enter goes into it · "), ftxui::Event::Return),
        ftxui::text(rows > 9 ? "1-9 a category · " : "1-" + std::to_string(rows) + " a category · "), press(ftxui::text("→ / Tab next · "), ftxui::Event::Tab),
        press(ftxui::text("Esc decline"), ftxui::Event::Escape)}) | ftxui::color(this->_theme.muted) | ftxui::dim);
    return lines;
}

void cluster::tty_ui::TtyUi::askNext_(void)
{
    // the answer recorded: the next question, or all sent
    const std::string why = this->_manager.asking().next();
    if (!why.empty()) this->status_(why, why != "type the answer (other), or choose an option");
    else if (!this->_manager.asking().current()) this->status_("answered");
}
