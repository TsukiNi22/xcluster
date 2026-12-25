/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Prompt.cpp

File Description:
##  Terminal front-end: the prompt drawn, sent, completed
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"

void cluster::tty_ui::TtyUi::sendQueued_(const int at)
{
    // a click on a queued line: that one sent now, the others keep their order
    try {
        this->_manager.sendNext(this->_active, at);
        this->status_("that queued prompt sent now");
    } catch (const utils::exception::IException& e) {
        this->status_(std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info()), true);
    }
}

void cluster::tty_ui::TtyUi::enter_(void)
{
    // sent when no key follows it (Custom event); a key right after it (a paste without brackets): a new line. Never
    // judged by the keys before it: typed keys handled in a burst (the interface busy a moment) look like a paste
    this->_sendAt = now_ms_();
    this->_sendPending = true;
}

void cluster::tty_ui::TtyUi::submit_(void)
{
    // the prompt leaves at once (feedback), the send / the local command runs in the worker (it may start or stop
    // a claude: seconds), its result comes back here; an error: the prompt back, nothing lost. An image or a text of
    // the clipboard still being read: never sent without it
    if (this->_attaching > 0) {
        this->_sendWaiting = true;
        this->status_("sending… (waiting for the attachment) · Esc: cancel");
        return;
    }
    std::string text = cluster::trim(this->_editor.plain());
    if (const std::optional<std::string> question = cluster::helper_prefix(text)) { // ?question: the helper chat, never the session
        const cluster::Draft asked = this->_editor.draft();
        const std::string session = this->_active;
        this->_editor.clear();
        this->historyReset_();
        this->_worker.push([this, asked, session]() {this->_manager.addHistory(asked, session);});
        this->openHelper_(*question);
        return;
    }
    if (const std::string typed = cluster::trim(cluster::paste_keep(this->_editor.text())); typed == "/improve" || typed.starts_with("/improve ")) {
        const std::string rest = cluster::trim(typed.substr(8)); // handled here: its pictures and pasted blocks kept
        this->_editor.setText(rest == "revert" || rest == "show" || rest == "en" || rest.starts_with("en ") ? std::string() : rest);
        this->historyReset_();
        this->improveStart_(rest == "revert" || rest == "show" || rest == "en" || rest.starts_with("en ") ? rest : std::string());
        return;
    }
    text = cluster::helper_unescape(text); // \?...: a prompt of the session starting with ?
    if (text.empty()) { // an empty prompt: the voice prompt waiting sent now
        const std::vector<cluster::Pending> voiced = this->_app.voice->pending();
        if (std::any_of(voiced.begin(), voiced.end(), [](const cluster::Pending& p) {return !p.target.empty();})) {
            this->run_({"voice_confirm", "", "", "", false}, "");
            this->status_("voice prompt sent");
        }
        return;
    }
    if (this->_active == TASKS_ID) return; // the Tasks session: no prompt
    if (this->_webTty) { // the same gate as a prompt of the page
        if (const std::string why = cluster::prompt_refused(this->_manager.config(), text, true, false); !why.empty()) {
            this->status_(why, true);
            return;
        }
    }
    const cluster::Draft draft = this->_editor.draft();
    const std::vector<std::string> images = this->_editor.images();
    const std::string session = this->_active;
    this->_editor.clear();
    this->historyReset_();
    this->_scroll[session] = 0;
    this->status_(text.starts_with("/") ? cluster::split(text, ' ')[0] + "…" : "sent");
    this->_worker.push([this, text, draft, images, session]() {
        std::optional<cluster::ActionResult> local;
        std::string error;
        try {
            local = cluster::run_slash(this->_manager, session, text);
            if (!local && session == TASKS_ID) local = cluster::tasks_prompt(this->_manager, text); // a new task / reminder
            else if (!local) this->_manager.send(session, text, false, images);
            this->_manager.addHistory(draft, session); // typed here: in the history (not the ones of the global session / MCP)
        } catch (const utils::exception::IException& e) {
            error = std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info());
            const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(session);
            (void)this->_manager.fail(text.starts_with("/") ? cluster::one_line(text, 70) : "Send the prompt \"" + cluster::one_line(text, 50) + "\"",
                snap ? snap->spec.name + " (" + session + ")" : session, error, [this, session, text, images]() {this->_manager.send(session, text, false, images);});
        }
        this->_screen.Post([this, local, error, draft]() {
            if (!error.empty()) {
                this->status_(error, true);
                if (cluster::trim(this->_editor.text()).empty()) this->_editor.load(draft);
                return;
            }
            if (!local) return;
            if (!local->focus.empty()) this->_active = local->focus;
            if (local->ui == "fill") this->_editor.load({local->fill, {}, {}}); // a :s of the last prompt, a :r: in the prompt
            else if (local->ui == "quit") this->quit_();
            else if (local->ui.starts_with("instance:")) this->switchInstance_(local->ui.substr(9));
            else if (local->ui.starts_with("search:")) {
                this->_search = local->ui.substr(7);
                this->_matches.clear();
                this->_hit = 0;
                this->_mode = Mode::Search;
                this->searchUpdate_();
            }
            if (local->ui == "settings") this->openSettings_();
            else if (local->ui == "plugins") this->openPlugins_();
            else if (local->ui == "agents") this->openAgents_();
            else if (local->ui == "graph") this->openGraph_(false);
            else if (local->ui == "helper") this->openHelper_(local->message);
            else if (local->ui == "improve") this->improveStart_(local->message);
            else if (local->ui == "vision") {
                this->openVision_(local->data);
                return;
            } else if (local->ui.starts_with("term:")) {
                this->handOver_(local->ui.substr(5));
                return;
            } else if (local->ui == "message") { // a local command shown (/usage, /skills...): never in the conversation
                this->_message = local->message;
                this->_messageError = local->error;
                this->_messageTitle.clear();
                this->_mode = Mode::Message;
                return;
            } else if (local->ui == "restore_menu") this->openRestore_();
            else if (local->ui == "rewind") this->openRewind_();
            else if (local->ui.starts_with("pick:")) this->pick_(local->ui.substr(5));
            if (!local->message.empty() && local->ui != "improve") this->status_(local->message, local->error);
            else if (local->ui.empty()) this->status_("done");
        });
        this->_screen.PostEvent(ftxui::Event::Custom);
    });
}

std::string cluster::tty_ui::TtyUi::editSession_(void) const // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    // the session of what the editor of the prompt holds: the one asking when it holds a field of a question, else the one shown
    return this->_askEdit.empty() || this->_askEditSession.empty() ? this->_active : this->_askEditSession;
}

const std::set<std::string>& cluster::tty_ui::TtyUi::slashKnown_(const std::string& text, const std::string& session)
{
    // the /words and #labels that exist for a session, read again when the sessions changed (never for a text with no / or #)
    static const std::set<std::string> none;
    if (text.find_first_of("/#$") == std::string::npos) return none;
    if (this->_known.size() > 4 && !this->_known.contains(session)) this->_known.clear(); // the sessions read before: gone
    const auto [kept, fresh] = this->_known.try_emplace(session);
    auto &[version, at, known] = kept->second;
    // read again after a change only, at most every 2 s (a turn changes the sessions many times a second, this reads files)
    if (fresh || (version != this->_manager.version() && now_ms_() - at >= 2000)) {
        version = this->_manager.version();
        at = now_ms_();
        known = cluster::slash_known(this->_manager, session);
    }
    return known;
}

const cluster::PromptCommands& cluster::tty_ui::TtyUi::promptCommands_(const std::string& text)
{
    // the /commands read only at the start, for the mode of the prompt; read again when the sessions changed (never for a text with no /)
    static const cluster::PromptCommands none;
    if (!text.starts_with("/")) return none;
    const std::pair<std::string, std::uint64_t> key{this->_active, this->_manager.version()};
    if (key != this->_commandsKey) {
        this->_commandsKey = key;
        this->_commands = cluster::prompt_commands(this->_manager, this->_active);
    }
    return this->_commands;
}

ftxui::Element cluster::tty_ui::TtyUi::prompt_(const int width, const bool field)
{
    // the prompt (several lines: Alt+Enter / Shift+Enter): selection inverted, cursor, 8 lines around the cursor. field: the answer on Other / the
    // chat of a question in its popup (no mode, no target, 6 lines)
    this->_promptRows.clear();
    this->_visualRows.clear();
    if (this->_mode == Mode::Search && !field) {
        return ftxui::hbox({ftxui::text(" find › ") | ftxui::color(this->_theme.warn) | ftxui::bold, this->fieldView_(this->_search, std::max(10, width - 60)),
            ftxui::text("  " + (this->_matches.empty() ? std::string("no match") : std::to_string(this->_hit + 1) + "/" + std::to_string(this->_matches.size()))
            + "  Enter / ↑ older · ↓ newer · Esc close") | ftxui::color(this->_theme.muted), ftxui::filler()});
    }
    if (this->_active == TASKS_ID && !field) // the Tasks session: no prompt, what to do instead
        return ftxui::hbox({ftxui::text(" ≡ ") | ftxui::color(this->_theme.accent) | ftxui::bold,
            ftxui::text("Tasks: no prompt here · a click on a row: its actions · " + this->_manager.config().keys.at("next_session") + " / "
                + this->_manager.config().keys.at("prev_session") + ", Ctrl+B + an arrow: another session") | ftxui::color(this->_theme.muted), ftxui::filler()});
    const std::string& text = this->_editor.text();
    const std::pair<std::size_t, std::size_t> sel = this->_editor.selection();
    const std::size_t cursor = this->_editor.cursor();
    // its mode (cluster::prompt_mode): ! a command of the shell (in the folder of the session), : a command of xcluster (like vim),
    // / a command read only at the start
    const cluster::PromptMode mode = field ? cluster::PromptMode{} : cluster::prompt_mode(text, this->promptCommands_(text));
    const bool command = mode.kind == cluster::PromptModeKind::Command;
    const ftxui::Color ink = mode.ink == cluster::PromptInk::Warn ? this->_theme.warn : mode.ink == cluster::PromptInk::Ok ? this->_theme.ok : this->_theme.accent;
    std::string target = this->_active == GLOBAL_ID ? "to the global session " : this->_active == TASKS_ID ? "a new task · +30m <text>: a reminder "
        : "to " + this->_active + " ";
    if (mode.kind == cluster::PromptModeKind::Shell) {
        const std::optional<cluster::Snapshot> here = cluster::light_session(this->_manager, this->_active);
        target = mode.label + " in " + (here ? cluster::short_path(here->spec.cwd) : std::string("~")) + " ";
    } else if (mode.kind == cluster::PromptModeKind::Ex) {
        target = mode.label + " (:help) ";
    }
    if (field) target.clear();
    const bool cursorShown = this->_mode == Mode::Normal || field;
    const std::size_t shownRows = field ? 6 : 8;
    // its rows: a line longer than the room wrapped (at a space when one is near, never an atom or a character cut),
    // never scrolled sideways: the text stays where it is while typing
    const int labelled = command ? ftxui::string_width(mode.label) + 2 : 0; // the label of a /command, before the target
    const std::size_t room = static_cast<std::size_t>(std::max(10, width - (field ? 1 : 4) - static_cast<int>(target.size()) - labelled - (this->_editor.vim() != cluster::VimMode::Off && !field ? 16 : 0)));
    struct Row {
        std::size_t start;
        std::size_t end;
        bool last;          // the last row of its line (the cursor at its end is on it)
    };
    std::vector<Row> lines;
    std::size_t count = 1;  // its lines
    for (std::size_t start = 0;;) {
        const std::size_t nl = text.find('\n', start);
        const std::size_t end = nl == std::string::npos ? text.size() : nl;
        std::size_t from = start;
        do {
            std::size_t at = from;
            std::size_t used = 0;
            std::size_t space = std::string::npos;
            while (at < end) {
                const std::optional<std::size_t> atom = this->_editor.atomAt(text, at);
                std::size_t next = atom ? at + 4 : at + 1;
                while (next < end && (static_cast<unsigned char>(text[next]) & 0xC0) == 0x80)
                    ++next;
                const std::size_t cells = atom ? this->_editor.atom(*atom).label.size()
                    : static_cast<std::size_t>(std::max(0, ftxui::string_width(this->_editor.shown(text.substr(at, next - at)))));
                if (used + cells > room && at > from) break;
                if (text[at] == ' ') space = next;
                used += cells;
                at = next;
            }
            if (at < end && space != std::string::npos && space > from + room / 2) at = space; // at the last space, when not too far back
            lines.push_back({from, at, at >= end});
            from = at;
        } while (from < end);
        if (nl == std::string::npos) break;
        start = nl + 1;
        ++count;
    }
    for (const Row& row: lines)
        this->_visualRows.push_back({row.start, row.end, row.last});
    std::size_t current = 0;
    for (std::size_t i = 0; i < lines.size(); ++i)
        if (cursor >= lines[i].start && (cursor < lines[i].end || (cursor == lines[i].end && lines[i].last))) current = i;
    const std::size_t first = current >= shownRows - 1 ? current - (shownRows - 1) : 0;
    const std::vector<cluster::PromptMark> marks = cluster::prompt_marks(text, this->slashKnown_(text, field ? this->editSession_() : this->_active));
    ftxui::Elements rows;
    for (std::size_t i = first; i < lines.size() && i < first + shownRows; ++i) {
        const std::size_t ls = lines[i].start;
        const std::size_t le = lines[i].end;
        ftxui::Elements parts = {ftxui::text(field ? "" : i != 0 ? "   " : mode.kind != cluster::PromptModeKind::None ? " " + mode.sign + " " : std::string(" › "))
            | ftxui::color(ink) | ftxui::bold};
        this->_promptRows.push_back({ls, le, field ? 0 : 3});
        const std::function<void(std::size_t, std::size_t, bool)> piece = [&](std::size_t x, std::size_t y, bool selected) {
            x = std::max(x, ls);
            y = std::min(y, le);
            // the atoms ([Image #N], [Pasted text #N]): their label, one block
            for (std::size_t at = x; x < y; at = x) {
                while (at < y && !this->_editor.atomAt(text, at))
                    ++at;
                // the text: the @files, ::sessions and the /commands / skills that exist in the accent colour, like the atoms; the #labels
                // in green, the `code` in yellow; a first /word that does not exist in the colour of the errors
                for (std::size_t k = x; k < at;) {
                    const bool named = k < mode.name; // the /command of the mode, in its colour (never "unknown" while it is written)
                    const cluster::PromptMark* mark = nullptr;
                    std::size_t end = at;
                    for (const cluster::PromptMark& m: marks) {
                        if (m.start <= k && k < m.end) mark = &m;
                        else if (m.start > k) end = std::min(end, m.start);
                    }
                    if (mark != nullptr) end = std::min(mark->end, at);
                    if (named) end = std::min(mode.name, at);
                    if (end == k) ++end;
                    ftxui::Element element = ftxui::text(text.substr(k, end - k));
                    if (named) element = element | ftxui::color(ink) | ftxui::bold;
                    else if (mark == nullptr) element = element | ftxui::color(this->_theme.text);
                    else if (mark->kind == cluster::MarkKind::Unknown) element = element | ftxui::color(this->_theme.error) | ftxui::bold | ftxui::underlined;
                    else if (mark->kind == cluster::MarkKind::Code) element = element | ftxui::color(this->_theme.warn) | ftxui::bgcolor(this->_theme.surface);
                    else if (mark->kind == cluster::MarkKind::Tag) element = element | ftxui::color(this->_theme.ok) | ftxui::bold;
                    else element = element | ftxui::color(this->_theme.accent) | ftxui::bold | ftxui::bgcolor(this->_theme.surface);
                    parts.push_back(selected ? element | ftxui::inverted : element);
                    k = end;
                }
                if (at >= y) break;
                ftxui::Element atom = ftxui::text(this->_editor.atom(*this->_editor.atomAt(text, at)).label) | ftxui::color(this->_theme.accent) | ftxui::bold;
                parts.push_back(selected ? atom | ftxui::inverted : atom | ftxui::bgcolor(this->_theme.surface));
                x = at + 4;
            }
        };
        if (sel.first != sel.second) {
            piece(ls, sel.first, false);
            piece(sel.first, sel.second, true);
            piece(sel.second, le, false);
        } else if (i == current) {
            piece(ls, cursor, false);
            const cluster::VimMode vim = this->_editor.vim();
            if (this->_mode == Mode::Normal && !field && vim != cluster::VimMode::Off && vim != cluster::VimMode::Insert) {
                // vim Normal: block cursor on the character
                std::size_t next = cursor < le ? cursor + 1 : cursor;
                while (next < le && (static_cast<unsigned char>(text[next]) & 0xC0) == 0x80) ++next;
                parts.push_back(ftxui::text(cursor < le ? this->_editor.shown(text.substr(cursor, next - cursor)) : " ") | ftxui::color(this->_theme.accent) | ftxui::inverted);
                piece(next, le, false);
            } else if (cursorShown) {
                // the cursor of the terminal (a bar) on the character: no cell added in the text (its end: one cell)
                std::size_t next = cursor;
                if (next < le) next = this->_editor.atomAt(text, next) ? next + 4 : next + 1;
                while (next < le && (static_cast<unsigned char>(text[next]) & 0xC0) == 0x80) ++next;
                const std::optional<std::size_t> atom = cursor < le ? this->_editor.atomAt(text, cursor) : std::nullopt;
                if (atom) {
                    // a block ([Image #N], [Pasted text #N]): the cursor on its first cell (the terminal puts it at
                    // the end of the element it is on: on its "]" before)
                    const std::string label = this->_editor.atom(*atom).label;
                    parts.push_back(ftxui::text(label.substr(0, 1)) | ftxui::color(this->_theme.accent) | ftxui::bold | ftxui::bgcolor(this->_theme.surface)
                        | ftxui::focusCursorBarBlinking);
                    parts.push_back(ftxui::text(label.substr(1)) | ftxui::color(this->_theme.accent) | ftxui::bold | ftxui::bgcolor(this->_theme.surface));
                } else {
                    parts.push_back(ftxui::text(cursor < le ? this->_editor.shown(text.substr(cursor, next - cursor)) : " ") | ftxui::color(this->_theme.text)
                        | ftxui::focusCursorBarBlinking);
                }
                piece(next, le, false);
            } else {
                piece(cursor, le, false);
            }
        } else {
            piece(ls, le, false);
        }
        if (text.empty() && field)
            parts.push_back(ftxui::text(this->fieldHint_(width - 2)) | ftxui::color(this->_theme.muted) | ftxui::dim);
        else if (text.empty() && this->_mode == Mode::Normal && cluster::simple_on(this->_manager))
            parts.push_back(ftxui::text(" " + this->sw_(this->_simplePanel ? "tell_it" : "prompt_hint") + "   (" + this->sw_("prompt_modes") + ")")
                | ftxui::color(this->_theme.muted) | ftxui::dim);
        else if (text.empty() && this->_mode == Mode::Normal)
            parts.push_back(ftxui::text(" @ file · / command · ! shell · : command · " + this->_manager.config().keys.at("history") + " history · Esc back · " + this->_manager.config().keys.at("stashes") + " stash · " + this->_manager.config().keys.at("help") + " keys")
                | ftxui::color(this->_theme.muted) | ftxui::dim);
        if (i == first && !mode.hint.empty() && lines.size() == 1) { // its arguments, dimmed after it (the room left only)
            const bool cell = cursorShown && cursor == text.size(); // the cursor past the end: a cell already
            const int left = static_cast<int>(room) - ftxui::string_width(this->_editor.shown(text)) - 1;
            if (left > 3) parts.push_back(ftxui::text((cell ? "" : " ") + cluster::one_line(mode.hint, static_cast<std::size_t>(left))) | ftxui::color(this->_theme.muted) | ftxui::dim);
        }
        parts.push_back(ftxui::filler());
        if (i == first && this->_editor.vim() != cluster::VimMode::Off && !field) {
            static const std::map<cluster::VimMode, std::string> names = {{cluster::VimMode::Insert, "INSERT"}, {cluster::VimMode::Normal, "NORMAL"},
                {cluster::VimMode::Visual, "VISUAL"}, {cluster::VimMode::VisualLine, "V-LINE"}};
            const bool insert = this->_editor.vim() == cluster::VimMode::Insert;
            parts.push_back(ftxui::text(" -- " + names.at(this->_editor.vim()) + " -- " + this->_editor.vimPending() + " ")
                | ftxui::color(insert ? this->_theme.muted : this->_theme.warn) | ftxui::bold);
        }
        if (i == first && command) parts.push_back(ftxui::text(" " + mode.label + " ") | ftxui::color(ink) | ftxui::bold);
        if (i == first) parts.push_back(mode.kind != cluster::PromptModeKind::None && !command ? ftxui::text(" " + target) | ftxui::color(ink) | ftxui::bold
            : ftxui::text((command ? " " : "") + target) | ftxui::color(this->_theme.muted) | ftxui::dim);
        rows.push_back(ftxui::hbox(std::move(parts)));
    }
    if (lines.size() > shownRows)
        rows.push_back(ftxui::text(std::string(field ? "" : "   ") + std::to_string(count) + " lines, " + std::to_string(lines.size()) + " rows (row " + std::to_string(current + 1) + ")")
            | ftxui::color(this->_theme.muted) | ftxui::dim);
    return ftxui::vbox(std::move(rows)) | ftxui::reflect(this->_promptBox);
}

std::optional<std::size_t> cluster::tty_ui::TtyUi::promptAt_(const int x, const int y) const
{
    // a cell of the prompt -> its byte in the text (an atom is one block: its label)
    if (this->_promptRows.empty()) return std::nullopt;
    const PromptRow& row = this->_promptRows[static_cast<std::size_t>(std::clamp(y - this->_promptBox.y_min, 0, static_cast<int>(this->_promptRows.size()) - 1))];
    const std::string& text = this->_editor.text();
    int column = x - this->_promptBox.x_min - row.offset;
    std::size_t at = row.from;
    while (at < row.end && column > 0) {
        const std::optional<std::size_t> atom = this->_editor.atomAt(text, at);
        const int width = atom ? static_cast<int>(this->_editor.atom(*atom).label.size()) : 1;
        if (column < width) {
            if (column * 2 >= width) at += 4; // the half after: after the block
            break;
        }
        column -= width;
        at += atom ? 4 : 1;
        while (at < row.end && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80) ++at;
    }
    return std::min(at, row.end);
}

cluster::tty_ui::TtyUi::CodeSpan cluster::tty_ui::TtyUi::codeSpan_(const View& view, const int y)
{
    // the block drawn on the row y: its first / last row of code and its widest text (none: first < 0)
    CodeSpan span;
    if (y < 0 || y >= static_cast<int>(view.code.size()) || view.code[static_cast<std::size_t>(y)].block < 0) return span;
    const int block = view.code[static_cast<std::size_t>(y)].block;
    int top = y;
    int bottom = y;
    while (top > 0 && view.code[static_cast<std::size_t>(top - 1)].block == block)
        --top;
    while (bottom + 1 < static_cast<int>(view.code.size()) && view.code[static_cast<std::size_t>(bottom + 1)].block == block)
        ++bottom;
    for (int k = top; k <= bottom; ++k) {
        const CodeRow& row = view.code[static_cast<std::size_t>(k)];
        if (!row.text) continue;
        if (span.first < 0) {
            span.first = k;
            span.xMin = row.from;
        }
        span.last = k;
        span.xMax = std::max(span.xMax, row.to);
    }
    return span;
}

ftxui::Element cluster::tty_ui::TtyUi::completion_(const bool field) const
{
    // the list of the completion under the prompt, or under the answer on Other / the chat of a question (field)
    if (!this->_editor.completing() || (field ? this->_askEdit.empty() : this->_mode != Mode::Normal || !this->_askEdit.empty())) return ftxui::emptyElement();
    const std::vector<cluster::Candidate>& items = this->_editor.items();
    const int selected = this->_editor.selectedItem();
    const int start = std::max(0, std::min(selected - 4, static_cast<int>(items.size()) - 8));
    ftxui::Elements rows;
    const std::string prefix = this->_editor.kind() == cluster::CompletionKind::Session ? "::" : this->_editor.kind() == cluster::CompletionKind::Tag ? "#" : this->_editor.kind() == cluster::CompletionKind::Category ? "$" : this->_editor.kind() == cluster::CompletionKind::File ? "@" : this->_editor.kind() == cluster::CompletionKind::Command || this->_editor.kind() == cluster::CompletionKind::Skill ? "/" : "";
    int labelWidth = 0; // the columns (name, cost, source, description) aligned over the rows shown
    int sourceWidth = 0;
    int costWidth = 0;
    for (int i = start; i < static_cast<int>(items.size()) && i < start + 8; ++i) {
        labelWidth = std::max(labelWidth, ftxui::string_width(prefix + items[static_cast<std::size_t>(i)].label));
        sourceWidth = std::max(sourceWidth, ftxui::string_width(items[static_cast<std::size_t>(i)].source));
        costWidth = std::max(costWidth, ftxui::string_width(cluster::slash_cost_label(items[static_cast<std::size_t>(i)].cost)));
    }
    for (int i = start; i < static_cast<int>(items.size()) && i < start + 8; ++i) {
        const cluster::Candidate& c = items[static_cast<std::size_t>(i)];
        ftxui::Elements cells = {ftxui::text("  " + prefix + c.label) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, labelWidth + 4)};
        if (costWidth > 0) { // what picking it costs: 0 tokens in bold green (local) or the accent (the agent alone), a turn of the model in orange
            const ftxui::Decorator ink = i == selected ? ftxui::bold : c.cost == "local" ? ftxui::color(this->_theme.ok) | ftxui::bold
                : c.cost == "agent" ? ftxui::color(this->_theme.accent) : ftxui::color(this->_theme.warn);
            cells.push_back(ftxui::text(cluster::slash_cost_label(c.cost)) | ink | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, costWidth + 2));
        }
        if (sourceWidth > 0) // a /command or a skill: where it comes from (the colour of its source, no background)
            cells.push_back((c.source.empty() ? ftxui::text("") : i == selected ? ftxui::text(c.source) : ftxui::text(c.source) | ftxui::color(hex_(cluster::source_color(c.source)))) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, sourceWidth + 2));
        cells.push_back(ftxui::text(cluster::one_line(c.description, 70)) | ftxui::dim);
        cells.push_back(ftxui::filler());
        ftxui::Element row = ftxui::hbox(std::move(cells));
        rows.push_back(i == selected ? row | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.accent)
            : c.startOnly ? row | ftxui::color(this->_theme.muted) | ftxui::dim : row | ftxui::color(this->_theme.text));
    }
    rows.push_back(ftxui::text("  Tab complete · Enter accept · ↑↓ choose · Space / Esc close (\\ + Space: a space in the name)") | ftxui::color(this->_theme.muted) | ftxui::dim);
    if (costWidth > 0) rows.push_back(ftxui::text("  " + cluster::slash_cost_legend()) | ftxui::color(this->_theme.muted) | ftxui::dim);
    return ftxui::vbox(std::move(rows)) | ftxui::bgcolor(this->_theme.surface);
}

ftxui::Element cluster::tty_ui::TtyUi::images_(void)
{
    // the atoms of the prompt (images, pasted texts): one chip each, dim when out of the text; mouse over: the
    // image (chafa) or the text, click: back in the prompt, right click: the image in the viewer of the desktop
    this->_chips = this->_editor.promptAtoms();
    this->_chipBoxes.resize(this->_chips.size());
    if (this->_chips.empty()) return ftxui::emptyElement();
    ftxui::Elements chips = {ftxui::text(" ")};
    for (std::size_t i = 0; i < this->_chips.size(); ++i) {
        const cluster::Atom& atom = this->_editor.atom(this->_chips[i]);
        const bool in = this->_editor.contains(this->_chips[i]);
        ftxui::Element chip = ftxui::text(" " + atom.label + (atom.image.empty() ? "" : " " + std::filesystem::path(atom.image).filename().string()) + " ")
            | ftxui::color(in ? this->_theme.text : this->_theme.muted) | ftxui::bgcolor(static_cast<int>(i) == this->_hoverChip ? this->_theme.accent : this->_theme.surface);
        chips.push_back((in ? chip : chip | ftxui::dim) | ftxui::reflect(this->_chipBoxes[i]));
        chips.push_back(ftxui::text(" "));
    }
    chips.push_back(ftxui::text("(mouse over: preview · click: in the prompt · right click: open)") | ftxui::color(this->_theme.muted) | ftxui::dim);
    ftxui::Element line = ftxui::hbox(std::move(chips));
    if (this->_hoverChip < 0 || this->_hoverChip >= static_cast<int>(this->_chips.size())) return line;
    const cluster::Atom& atom = this->_editor.atom(this->_chips[static_cast<std::size_t>(this->_hoverChip)]);
    const ftxui::Dimensions size = ftxui::Terminal::Size();
    ftxui::Elements rows;
    if (atom.image.empty()) {
        // a pasted text: its first lines
        const std::vector<std::string> lines = wrap_(atom.content, static_cast<std::size_t>(std::max(20, size.dimx - 6)));
        const std::size_t shown = std::min<std::size_t>(lines.size(), static_cast<std::size_t>(std::clamp(size.dimy / 2, 6, 30)));
        for (std::size_t i = 0; i < shown; ++i)
            rows.push_back(ftxui::text("  " + lines[i]) | ftxui::color(this->_theme.text));
        if (lines.size() > shown)
            rows.push_back(ftxui::text("  … " + std::to_string(lines.size() - shown) + " more line(s) (" + this->_manager.config().keys.at("edit") + ": the whole text)")
                | ftxui::color(this->_theme.muted) | ftxui::dim);
        return ftxui::vbox({ftxui::vbox(std::move(rows)) | ftxui::bgcolor(this->_theme.surface), line});
    }
    const bool chafa = this->_manager.config().imagePreview == "chafa";
    const Preview& image = chafa ? preview_(atom.image, std::clamp(size.dimx - 6, 20, 120), std::clamp(size.dimy / 2, 8, 30), true)
        : preview_(atom.image, std::clamp(size.dimx - 6, 20, 96), std::clamp(size.dimy / 2, 8, 24), false);
    if (!image.cells.empty()) {
        for (const std::vector<Cell>& cells: image.cells) {
            ftxui::Elements parts = {ftxui::text("  ")};
            for (const Cell& cell: cells) {
                ftxui::Element part = ftxui::text(cell.glyph);
                if (cell.fg) part = part | ftxui::color(*cell.fg);
                if (cell.bg) part = part | ftxui::bgcolor(*cell.bg);
                parts.push_back(part);
            }
            rows.push_back(ftxui::hbox(std::move(parts)));
        }
        rows.push_back(line);
        return ftxui::vbox(std::move(rows));
    }
    if (image.width == 0) return ftxui::vbox({ftxui::text(" (no preview: chafa or magick needed; right click: open it)") | ftxui::dim, line});
    for (int y = 0; y + 1 < image.height + 1; y += 2) {
        ftxui::Elements cells = {ftxui::text("  ")};
        for (int x = 0; x < image.width; ++x) {
            const std::size_t top = static_cast<std::size_t>((y * image.width + x) * 3);
            const std::size_t bottom = static_cast<std::size_t>((std::min(y + 1, image.height - 1) * image.width + x) * 3);
            cells.push_back(ftxui::text("▀") | ftxui::color(ftxui::Color::RGB(image.rgb[top], image.rgb[top + 1], image.rgb[top + 2]))
                | ftxui::bgcolor(ftxui::Color::RGB(image.rgb[bottom], image.rgb[bottom + 1], image.rgb[bottom + 2])));
        }
        rows.push_back(ftxui::hbox(std::move(cells)));
    }
    rows.push_back(line);
    return ftxui::vbox(std::move(rows));
}
