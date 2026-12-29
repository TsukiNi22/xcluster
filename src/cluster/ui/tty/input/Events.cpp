/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Events.cpp

File Description:
##  Terminal front-end: the keys and the clicks of a frame, dispatched to what is open
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"
#include "cluster/base/Field.hpp"

bool cluster::tty_ui::TtyUi::event_(ftxui::Event event)
{
    if (this->pasteEvent_(event)) return true;
    if (this->_sendWaiting && event == ftxui::Event::Escape) { // a prompt waiting for its attachment: not sent, kept
        this->_sendWaiting = false;
        this->status_("not sent: cancelled (the prompt kept)");
        return true;
    }
    this->askFieldSync_(); // the answer on Other / the chat of the question shown in the editor of the prompt, the prompt typed aside
    if (this->_webTty && paste_key_(event)) { // every text of the terminal page (the Paste of its fields reads the clipboard by itself): the page pastes its own
        this->status_(WEB_PASTE);
        return true;
    }
    const SlowLog slow("key", event == ftxui::Event::Custom ? " (refresh)" : this->_mode == Mode::Palette ? " (palette)" : "");
    this->shownRefresh_();
    const ShownHold hold(this->_shownDepth);
    if (event != ftxui::Event::Custom && !event.is_mouse() && this->upgradeShown_()) {
        // a newer xcluster installed: u / Enter update, i ignore it, q quit everything, Esc later
        static const std::array<const char*, 3> choices = {"update", "ignore", "quit"};
        if (event == ftxui::Event::ArrowRight || event == ftxui::Event::Tab) this->_upgradeFocus = (this->_upgradeFocus + 1) % 3;
        else if (event == ftxui::Event::ArrowLeft || event == ftxui::Event::TabReverse) this->_upgradeFocus = (this->_upgradeFocus + 2) % 3;
        else if (event == ftxui::Event::Return) this->upgrade_(choices[static_cast<std::size_t>(this->_upgradeFocus)]);
        else if (event == ftxui::Event::Character('u')) this->upgrade_("update");
        else if (event == ftxui::Event::Character('i')) this->upgrade_("ignore");
        else if (event == ftxui::Event::Character('q')) this->upgrade_("quit");
        else if (event == ftxui::Event::Escape) this->_upgradeLater = this->_manager.upgradeOffer().version;
        return true;
    }
    if (event != ftxui::Event::Custom && !event.is_mouse() && !this->_rowKeys.empty() && !this->_manager.link().lost) {
        // a popup of a choice drawn: its buttons with ←/→ / Tab, Enter the one chosen (its own key otherwise, as before)
        const int count = static_cast<int>(this->_rowKeys.size());
        int& at = this->_rowAt[this->_rowId];
        if (event == ftxui::Event::ArrowRight || event == ftxui::Event::Tab) {
            at = (at % count + 1) % count;
            return true;
        }
        if (event == ftxui::Event::ArrowLeft || event == ftxui::Event::TabReverse) {
            at = (at % count + count - 1) % count;
            return true;
        }
        if (event == ftxui::Event::Return) {
            const ftxui::Event key = this->_rowKeys[static_cast<std::size_t>(at % count)];
            at = 0;
            this->_rowKeys.clear();
            return this->event_(key);
        }
    }
    if (event != ftxui::Event::Custom && !event.is_mouse() && this->_manager.link().lost) {
        // the core lost: its popup only (←/→ / Tab: choose, Enter: the one chosen; r: retry now, q / the quit key: quit)
        if (event == ftxui::Event::ArrowLeft || event == ftxui::Event::ArrowRight || event == ftxui::Event::Tab || event == ftxui::Event::TabReverse)
            this->_lostChoice = 1 - this->_lostChoice;
        else if (event == ftxui::Event::Character('r') || event == ftxui::Event::Character('R') || (event == ftxui::Event::Return && this->_lostChoice == 0))
            this->_manager.retryNow();
        else if (event == ftxui::Event::Character('q') || event == ftxui::Event::Character('Q') || event.input() == std::string(1, '\x11') || event == ftxui::Event::Return)
            this->_screen.Exit();
        return true;
    }
    if (event == ftxui::Event::Custom) {
        // an Enter with no key right after: a real one, sent
        if (this->_sendPending && now_ms_() - this->_sendAt >= PASTE_GAP_MS) {
            this->_sendPending = false;
            this->submit_();
        }
        this->draftKeep_(false);
        return true;
    }
    // a key or a click: this front-end is the one the user is on (the target of the voice)
    if (event.input() != "\x1b[I" && event.input() != "\x1b[O" && (!event.is_mouse() || (event.mouse().motion == ftxui::Mouse::Pressed && event.mouse().button != ftxui::Mouse::None))) // xstyle: ignore LU-ANSI (focus in / out)
        this->_worker.push([this]() {this->_manager.noteInput();}); // told to the core: never a key waiting for its answer
    // a failure shown: answered first (Enter / Esc / o: OK, r: Retry); the mouse: its buttons
    if (!event.is_mouse() && event.input() != "\x1b[I" && event.input() != "\x1b[O") // xstyle: ignore LU-ANSI (focus in / out)
        if (const std::vector<cluster::Failure> failed = this->_manager.failures();
            !failed.empty() && !(this->_manager.progress() && this->_manager.progress()->id != this->_progressHidden)) { // shown: after the progress one
            if (cluster::key_action(this->_manager.config(), key_name_(event)) == "quit") { // the quit key never stuck behind it
                this->quit_();
                return true;
            }
            if (event == ftxui::Event::Return || event == ftxui::Event::Escape || event == ftxui::Event::Character('o') || event == ftxui::Event::Character(' '))
                this->_manager.failureAnswer(failed.front().id, false);
            else if ((event == ftxui::Event::Character('r') || event == ftxui::Event::Character('R')) && failed.front().retry)
                this->_manager.failureAnswer(failed.front().id, true);
            else if ((event == ftxui::Event::Character('u') || event == ftxui::Event::Character('U')) && !failed.front().other.empty())
                this->_manager.failureAnswer(failed.front().id, std::string("other"));
            return true;
        }
    // focus reporting of the terminal (?1004): in / out
    if (event.input() == "\x1b[I" || event.input() == "\x1b[O") { // xstyle: ignore LU-ANSI (input of the terminal, no color)
        const bool in = event.input() == "\x1b[I"; // xstyle: ignore LU-ANSI (focus in)
        this->_unfocused = !in;
        this->_worker.push([this, in]() {this->_manager.setFocused(in);});
        return true;
    }
    if (event == ftxui::Event::Escape) // a long operation: its popup hidden (it goes on)
        if (const std::optional<cluster::Progress> running = this->_manager.progress(); running && running->id != this->_progressHidden) {
            this->_progressHidden = running->id;
            return true;
        }
    if (event == ftxui::Event::Escape && this->_mode != Mode::Machine && this->_mode != Mode::Profile && this->scanShown_()) {
        this->_scanHidden = this->scanShown_()->id; // the box of the scan closed (it goes on), on any screen
        return true;
    }
    if (event.is_character() || event == ftxui::Event::Return) {
        // a paste without its brackets (the mode lost): keys closer than any typing, the Enter waiting is a line
        const std::int64_t now = now_ms_();
        if (this->_sendPending) {
            this->_sendPending = false;
            if (now - this->_sendAt < PASTE_GAP_MS) this->_editor.insert("\n");
            else this->submit_();
        }
    }
    if (event.is_mouse()) {
        const ftxui::Mouse& mouse = event.mouse();
        if (this->_mode == Mode::Graph) { // its own: drag, wheel, click
            (void)this->_graph.mouse(mouse);
            return true;
        }
        if (this->_mode == Mode::Vision) { // its own: wheel, click
            if (this->_vision.mouse(mouse) == cluster::VisionView::Result::Close) this->_mode = Mode::Normal;
            return true;
        }
        if (this->_mode == Mode::Agents && this->_agentShown.empty()) { // its list: wheel, click
            if (this->_background.mouse(mouse) == cluster::BackgroundView::Result::Close) this->_mode = Mode::Normal;
            return true;
        }
        this->_hover = this->hoverAt_(mouse);
        this->hitHover_(mouse);
        this->_hoverChip = -1;
        for (std::size_t i = 0; i < this->_chipBoxes.size(); ++i)
            if (this->_chipBoxes[i].Contain(mouse.x, mouse.y)) this->_hoverChip = static_cast<int>(i);
        const bool behind = this->behindAsk_(mouse); // outside the question popup: the screen behind, as without it
        const bool plain = this->_mode == Mode::Normal || behind;
        const bool list = this->_mode == Mode::Settings || this->_mode == Mode::Palette || this->_mode == Mode::History || (this->_mode == Mode::Question && !behind)
            || this->_mode == Mode::Rewind || this->_mode == Mode::Stash || this->_mode == Mode::Helper || this->_mode == Mode::Improve;
        const bool onPanels = plain && this->_panelBox.Contain(mouse.x, mouse.y);
        for (cluster::LineEditor* drawn: this->_fieldsDrawn) // a text field of a popup: its cursor placed, a drag selects, a double click takes a word
            if (drawn->mouse(mouse)) return true;
        if (this->_mode == Mode::Question && this->_askListBox.Contain(mouse.x, mouse.y) && (this->_askOptionMore > 0 || this->_askOptionScroll > 0)
            && (mouse.button == ftxui::Mouse::WheelUp || mouse.button == ftxui::Mouse::WheelDown)) { // the option under the cursor, cut by the room of the list
            this->_askOptionScroll = mouse.button == ftxui::Mouse::WheelUp ? std::max(0, this->_askOptionScroll - 2) : this->_askOptionScroll + 2; // clamped at the drawing
            return true;
        }
        if (this->_mode == Mode::Question && this->_askPreviewBox.Contain(mouse.x, mouse.y) && (this->_askPreviewMore > 0 || this->_askPreviewScroll > 0)
            && (mouse.button == ftxui::Mouse::WheelUp || mouse.button == ftxui::Mouse::WheelDown)) { // the preview of its option, taller than its pane
            this->_askPreviewScroll = mouse.button == ftxui::Mouse::WheelUp ? std::max(0, this->_askPreviewScroll - 3) : this->_askPreviewScroll + 3; // clamped at the drawing
            return true;
        }
        if (this->_mode == Mode::Question && this->_askReviewBox.Contain(mouse.x, mouse.y) && (this->_askReviewMore > 0 || this->_askReviewScroll > 0)
            && (mouse.button == ftxui::Mouse::WheelUp || mouse.button == ftxui::Mouse::WheelDown)) { // the answers of the review, taller than their room
            this->_askReviewScroll = mouse.button == ftxui::Mouse::WheelUp ? std::max(0, this->_askReviewScroll - 3) : this->_askReviewScroll + 3; // clamped at the drawing
            return true;
        }
        if (this->_mode == Mode::Question && this->_askChatBox.Contain(mouse.x, mouse.y)
            && (mouse.button == ftxui::Mouse::WheelUp || mouse.button == ftxui::Mouse::WheelDown)) { // the chat of the popup
            this->_askChatScroll = mouse.button == ftxui::Mouse::WheelUp ? this->_askChatScroll + 3 : std::max(0, this->_askChatScroll - 3);
            return true;
        }
        const bool wheel = mouse.button == ftxui::Mouse::WheelUp || mouse.button == ftxui::Mouse::WheelDown;
        const int step = mouse.button == ftxui::Mouse::WheelUp ? -1 : 1;
        if (wheel && this->_mode == Mode::Machine) {
            this->_machineScroll = std::max(0, this->_machineScroll + step);
            return true;
        }
        if (wheel && this->_mode == Mode::Message) { // a long message: scrolled; one that fits with a table too tall: the rows of that table
            if (this->_messageTableRows > 0 && this->_messageFits) this->_messageTableScroll = std::max(0, this->_messageTableScroll + step);
            else this->_messageScroll = std::max(0, this->_messageScroll + 3 * step);
            return true;
        }
        if (wheel && plain && this->_listBox.Contain(mouse.x, mouse.y)) { // the list of sessions: scrolled, the selection kept
            this->listScroll_(step);
            return true;
        std::string onPin;   // the pinned item under the mouse (its own scroll)
        if (plain)
            for (const auto &[id, view]: this->_views)
                if (id.starts_with("pin:") && view.box.Contain(mouse.x, mouse.y)) onPin = id;
        if (!onPin.empty() && (mouse.button == ftxui::Mouse::WheelUp || mouse.button == ftxui::Mouse::WheelDown)) {
            this->_scroll[onPin] = std::max(0, this->_scroll[onPin] + (mouse.button == ftxui::Mouse::WheelUp ? 3 : -3));
            return true;
        }
        }
        if (wheel && plain && this->_gridRows > this->_gridVisible && this->_gridBox.Contain(mouse.x, mouse.y) && !mouse.control && !mouse.shift) {
            this->_gridFirst += step; // the rows of the grid (Ctrl / Shift + wheel: the transcript as before)
            return true;
        }
        if (mouse.button == ftxui::Mouse::WheelUp) {
            if (list) return this->event_(ftxui::Event::ArrowUp);   // the item above
            if (onPanels) this->_panelScroll = std::max(0, this->_panelScroll - 3);
            else this->_scroll[this->_active] += 3;
            return true;
        }
        if (mouse.button == ftxui::Mouse::WheelDown) {
            if (list) return this->event_(ftxui::Event::ArrowDown);
            if (onPanels) this->_panelScroll += 3; // clamped at the drawing
            else this->_scroll[this->_active] = std::max(0, this->_scroll[this->_active] - 3);
            return true;
        }
        if (mouse.motion == ftxui::Mouse::Pressed && mouse.button == ftxui::Mouse::Right && plain) {
            // a session right-clicked: its menu (open, rename, archive, delete for good...)
            if (auto it = this->_rowSessions.find(this->hoverAt_(mouse)); it != this->_rowSessions.end()) {
                this->_active = it->second;
                this->pick_("menu:" + it->second);
                return true;
            }
        }
        if (mouse.motion == ftxui::Mouse::Pressed && mouse.button == ftxui::Mouse::Left && this->clickAt_(mouse)) {
            this->_selection.reset();
            return true;
        }
        if (mouse.motion == ftxui::Mouse::Pressed && mouse.button == ftxui::Mouse::Right && plain) {
            // a message or a block of a transcript right-clicked: Pin / Unpin (the pinned item itself: Unpin)
            for (const auto &[id, view]: this->_views) {
                if (!view.box.Contain(mouse.x, mouse.y)) continue;
                const std::size_t y = static_cast<std::size_t>(mouse.y - view.box.y_min);
                const bool pinView = id.starts_with("pin:");
                if (!pinView && (y >= view.entries.size() || view.entries[y] == std::string::npos)) break;
                this->_active = pinView ? id.substr(4) : id;
                this->pick_("pin_menu:" + this->_active + ":" + (pinView ? std::string("pin") : std::to_string(view.entries[y])));
                return true;
            }
        }
        if (this->_mode != Mode::Normal) return true;
        if (mouse.motion == ftxui::Mouse::Pressed && this->_hoverChip >= 0 && this->_hoverChip < static_cast<int>(this->_chips.size())) {
            // a chip: click puts it back in the prompt, right click opens the image (viewer of the desktop)
            const std::size_t index = this->_chips[static_cast<std::size_t>(this->_hoverChip)];
            const cluster::Atom& atom = this->_editor.atom(index);
            if (mouse.button == ftxui::Mouse::Right && !atom.image.empty()) {
                this->openPicture_(atom.image);
            } else if (mouse.button == ftxui::Mouse::Left) {
                this->_editor.insertAtom(index); // an image already there: one more reference (sent once)
            }
            return true;
        }
        this->mouseSelect_(mouse);
        return true;
    }
    const std::string key = key_name_(event);
    if (event != ftxui::Event::Custom && this->linkKey_(event, key)) return true;
    this->_selection.reset(); // a key: the mouse selection (already copied) goes

    // the quit key works everywhere (a dialog open too); a question at start (restore, map of this computer): q /
    // Ctrl+C / Ctrl+D / Ctrl+Z quit too, without answering (asked again at the next start)
    const bool startup = this->_mode == Mode::Restore || (this->_mode == Mode::Machine && this->_machineStartup);
    if (key == this->_manager.config().keys.at("quit") && this->_mode == Mode::Settings) {
        // the quit key in the settings: the page closed, its changes dropped (not asked, xcluster goes on)
        const std::size_t dropped = this->_changes.size();
        this->_changes.clear();
        this->_note.clear();
        this->_finding = false;
        this->_editing = false;
        this->_mode = Mode::Normal;
        this->status_(dropped > 0 ? "settings closed: " + std::to_string(dropped) + " change(s) not saved" : "settings closed");
        return true;
    }
    if (key == this->_manager.config().keys.at("quit") || (startup && (event == ftxui::Event::Character('q') || event == ftxui::Event::Character('Q')
        || key == "Ctrl+C" || key == "Ctrl+D" || key == "Ctrl+Z"))) {
        if (this->_mode == Mode::QuitAsk || startup) this->_screen.Exit(); // asked already (the quit key again: everything stopped)
        else this->quit_();
        return true;
    }
    switch (this->_mode) {
        case Mode::QuitAsk:
            if (event == ftxui::Event::Character('b') || event == ftxui::Event::Character('B') || event == ftxui::Event::Return) {
                this->_manager.requestBackground();
                this->_screen.Exit();
            } else if (event == ftxui::Event::Character('s') || event == ftxui::Event::Character('S')) {
                this->_screen.Exit();
            } else if (event == ftxui::Event::Escape) {
                this->_mode = Mode::Normal;
            }
            return true;
        case Mode::Restore:
            // Esc keeps everything (never a loss by mistake); n: a new start
            if (event == ftxui::Event::Character('r') || event == ftxui::Event::Character('R') || event == ftxui::Event::Return || event == ftxui::Event::Escape)
                this->_manager.answerRestore(true);
            else if (event == ftxui::Event::Character('n') || event == ftxui::Event::Character('N')) this->_manager.answerRestore(false);
            else return true;
            this->_mode = this->_machineStartup ? Mode::Machine : Mode::Normal;
            return true;
        case Mode::Profile: {
            if (this->_question >= this->_questions.size()) {
                this->_mode = Mode::Normal;
                return true;
            }
            const cluster::ProfileQuestion& q = this->_questions[this->_question];
            if (event == ftxui::Event::Return) {
                this->profileNext_(true);
            } else if (event == ftxui::Event::Escape) {
                this->profileNext_(false);
            } else if (event.input() == std::string(1, '\x13')) { // Ctrl+S: the rest skipped
                this->_question = this->_questions.size() - 1;
                this->profileNext_(false);
            } else if (!q.choices.empty() && (event == ftxui::Event::ArrowLeft || event == ftxui::Event::ArrowRight)) {
                auto it = std::find(q.choices.begin(), q.choices.end(), this->_answer);
                const long at = it == q.choices.end() ? 0 : it - q.choices.begin();
                const long size = static_cast<long>(q.choices.size());
                this->_answer = q.choices[static_cast<std::size_t>((at + (event == ftxui::Event::ArrowLeft ? size - 1 : 1)) % size)];
            } else {
                (void)this->fieldKey_(this->_answer, event);
            }
            return true;
        }
        case Mode::Machine:
            if (event == ftxui::Event::ArrowDown || event == ftxui::Event::PageDown) { // its text, taller than the terminal
                this->_machineScroll += event == ftxui::Event::ArrowDown ? 1 : 5; // clamped at the drawing
                return true;
            }
            if (event == ftxui::Event::ArrowUp || event == ftxui::Event::PageUp) {
                this->_machineScroll = std::max(0, this->_machineScroll - (event == ftxui::Event::ArrowUp ? 1 : 5));
                return true;
            }
            // y: scanned (in the background), n / Esc: not (at start: never asked again)
            if (event == ftxui::Event::Character('y') || event == ftxui::Event::Character('Y')) {
                // the questions about the user still empty, then the scan
                this->_questions = cluster::machine_questions(this->_manager.config());
                this->_machineStartup = false;
                if (!this->_questions.empty()) {
                    this->_question = 0;
                    this->_answer = this->_questions[0].value;
                    this->_mode = Mode::Profile;
                    return true;
                }
                this->_manager.scanMachine();
                this->status_("mapping this computer…");
                this->_note = "mapping this computer…";
            } else if (event == ftxui::Event::Character('n') || event == ftxui::Event::Character('N') || event == ftxui::Event::Escape) {
                if (this->_machineStartup && this->_machineKind == 2) this->_manager.machineLater();
                else if (this->_machineStartup && this->_machineKind == 1) this->_manager.machineDecline(); // --rescan (3): nothing kept
            } else {
                return true;
            }
            this->_machineStartup = false;
            this->_mode = this->_machineReturn == Mode::Machine ? Mode::Normal : this->_machineReturn;
            return true;
        case Mode::Message:
            if (event == ftxui::Event::Escape || event == ftxui::Event::Return) {
                this->_mode = this->_messageReturn;
                this->_messageReturn = Mode::Normal;
                this->_messageTitle.clear();
            } else if (this->_messageTableRows > 0 && this->_messageFits && (event == ftxui::Event::ArrowDown || event == ftxui::Event::ArrowUp
                || event == ftxui::Event::PageDown || event == ftxui::Event::PageUp || event == ftxui::Event::Home || event == ftxui::Event::End)) {
                // the rows of its table between its header and its total (clamped at the drawing)
                const int page = std::max(1, this->_messageTableShown - 1);
                const int step = event == ftxui::Event::ArrowDown ? 1 : event == ftxui::Event::ArrowUp ? -1 : event == ftxui::Event::PageDown ? page
                    : event == ftxui::Event::PageUp ? -page : event == ftxui::Event::Home ? -(1 << 20) : 1 << 20;
                this->_messageTableScroll = std::clamp(this->_messageTableScroll + step, 0, 1 << 20);
            } else if (event == ftxui::Event::ArrowDown) ++this->_messageScroll; // clamped at the drawing
            else if (event == ftxui::Event::ArrowUp) this->_messageScroll = std::max(0, this->_messageScroll - 1);
            else if (event == ftxui::Event::PageDown) this->_messageScroll += std::max(4, this->_screen.dimy() - 8);
            else if (event == ftxui::Event::PageUp) this->_messageScroll = std::max(0, this->_messageScroll - std::max(4, this->_screen.dimy() - 8));
            else if (event == ftxui::Event::Home) this->_messageScroll = 0;
            else if (event == ftxui::Event::End) this->_messageScroll = 1 << 20;
            else if (event == ftxui::Event::Tab && this->_message.starts_with("# Context")) this->contextSwitch_();
            return true;
        case Mode::Question: {
            cluster::Asking& asking = this->_manager.asking();
            const std::optional<cluster::Ask> ask = this->askNow_();
            if (!ask) {
                this->_mode = Mode::Normal;
                return true;
            }
            const cluster::Json& q = ask->questions[ask->index];
            const int count = static_cast<int>(cluster::json_field(q, "options", cluster::Json::array()).size());
            const bool multi = q.value("multiSelect", false);
            // Ctrl+C with a request under way: it is cancelled, the question stays (a selection of the field: copied as always)
            if (const std::string running = cluster::ask_cancellable(*ask); !running.empty() && key == this->_manager.config().keys.at("interrupt")
                && (this->_askEdit.empty() || this->_editor.selected().empty())) {
                this->askCancel_(running);
                return true;
            }
            if (cluster::key_action(this->_manager.config(), key) == "question") { // put aside: it waits, a chip in the bar
                this->askToggle_();
                return true;
            }
            if (!ask->fillSaid.empty() && (key == this->_manager.config().keys.at("allow") || key == this->_manager.config().keys.at("deny"))) {
                this->status_(asking.fill(key == this->_manager.config().keys.at("allow"))); // what the chat would fill: allowed (remembered) or ignored
                this->askFieldSync_();
                return true;
            }
            if (this->askAside_(cluster::key_action(this->_manager.config(), key), key, this->_askChat || this->_askNote >= 0 || (!ask->review && !ask->menu && ask->cursor == count))) {
                this->_askChat = false;
                this->_mode = Mode::Normal; // the question waits (its popup back on its session), the key does what it does everywhere
                return this->event_(event);
            }
            if (ask->review && (this->_askReviewMore > 0 || this->_askReviewScroll > 0)) { // the review taller than its room: its answers scrolled
                const int page = std::max(3, this->_askReviewRoom - 3);
                if (event == ftxui::Event::ArrowUp || event == ftxui::Event::ArrowUpCtrl || event == ftxui::Event::PageUp || event == ftxui::Event::Home) {
                    this->_askReviewScroll = event == ftxui::Event::Home ? 0 : std::max(0, this->_askReviewScroll - (event == ftxui::Event::PageUp ? page : 1));
                    return true;
                }
                if (event == ftxui::Event::ArrowDown || event == ftxui::Event::ArrowDownCtrl || event == ftxui::Event::PageDown || event == ftxui::Event::End) {
                    this->_askReviewScroll = event == ftxui::Event::End ? 1 << 20 : this->_askReviewScroll + (event == ftxui::Event::PageDown ? page : 1); // clamped at the drawing
                    return true;
                }
            }
            if ((event == ftxui::Event::ArrowUpCtrl || event == ftxui::Event::ArrowDownCtrl) && !ask->review && !this->_askChat
                && (this->_askOptionMore > 0 || this->_askOptionScroll > 0)) { // the option under the cursor, taller than the room of the list
                this->_askOptionScroll = event == ftxui::Event::ArrowUpCtrl ? std::max(0, this->_askOptionScroll - 2) : this->_askOptionScroll + 2; // clamped at the drawing
                return true;
            }
            if ((event == ftxui::Event::ArrowUpCtrl || event == ftxui::Event::ArrowDownCtrl) && !ask->review && !this->_askChat
                && (this->_askPreviewMore > 0 || this->_askPreviewScroll > 0)) { // the preview of the option, taller than its pane (the chat: PgUp / PgDn)
                this->_askPreviewScroll = event == ftxui::Event::ArrowUpCtrl ? std::max(0, this->_askPreviewScroll - 3) : this->_askPreviewScroll + 3; // clamped at the drawing
                return true;
            }
            if (event == ftxui::Event::PageUp || event == ftxui::Event::ArrowUpCtrl) { // the chat about it: older lines
                this->_askChatScroll += event == ftxui::Event::PageUp ? 8 : 2; // clamped at the drawing
                return true;
            }
            if (event == ftxui::Event::PageDown || event == ftxui::Event::ArrowDownCtrl) {
                this->_askChatScroll = std::max(0, this->_askChatScroll - (event == ftxui::Event::PageDown ? 8 : 2));
                return true;
            }
            const bool sorted = !cluster::ask_categories(ask->questions).empty(); // sorted in categories: Esc goes back to their menu
            if (ask->review) { // the review: Submit / Cancel / back to edit (a category: Done / the menu)
                this->_askChat = false;
                if (event == ftxui::Event::Return || event == ftxui::Event::Character('1')) {
                    this->askNext_();
                } else if (sorted && event == ftxui::Event::Escape) {
                    asking.toMenu();
                } else if (!sorted && (event == ftxui::Event::Escape || event == ftxui::Event::Character('2'))) {
                    asking.decline();
                    this->status_("question declined");
                    this->_mode = Mode::Normal;
                } else if (event == ftxui::Event::ArrowLeft || event == ftxui::Event::ArrowUp || event == ftxui::Event::Backspace || event == ftxui::Event::TabReverse) {
                    asking.back();
                }
                return true;
            }
            if (this->askFieldKey_(event, key, *ask, count, multi)) return true; // the answer on Other / the chat: the editor of the prompt
            if (this->_askChat || this->_askNote >= 0) return true; // the chat, a note typed: never the keys of the options
            if (key == "Alt+C" || key == "Alt+R") {
                this->askTell_(key == "Alt+R", *ask);
                return true;
            }
            if (key == "Alt+S") {
                if (ask->can("session")) this->askSession_();
                return true;
            }
            if (ask->menu && ask->confirm) { // the confirmation of Submit: ←→ / ↑↓ between Submit and Cancel
                if (event == ftxui::Event::Return) this->askNext_();
                else if (event == ftxui::Event::Character('1')) this->status_(asking.submit(true));
                else if (event == ftxui::Event::Escape || event == ftxui::Event::Character('2')) asking.back();
                else if (event == ftxui::Event::ArrowUp || event == ftxui::Event::ArrowLeft || event == ftxui::Event::TabReverse) asking.move(-1);
                else if (event == ftxui::Event::ArrowDown || event == ftxui::Event::ArrowRight || event == ftxui::Event::Tab) asking.move(1);
                return true;
            }
            if (ask->menu && event != ftxui::Event::Escape && key != this->_manager.config().keys.at("global")) { // the menu of the categories
                const int rows = static_cast<int>(cluster::ask_categories(ask->questions).size());
                if (event == ftxui::Event::ArrowUp || event == ftxui::Event::TabReverse) asking.move(-1);
                else if (event == ftxui::Event::ArrowDown) asking.move(1);
                else if (event == ftxui::Event::Return) this->askNext_(); // the row of the cursor: into it, Next, Submit
                else if (event == ftxui::Event::Tab || event == ftxui::Event::ArrowRight) asking.enter(-1);
                else if (event.is_character() && event.character().size() == 1 && event.character()[0] >= '1' && event.character()[0] <= '9'
                    && event.character()[0] - '1' < rows) asking.enter(event.character()[0] - '1');
                return true;
            }
            if (sorted && !ask->menu && event == ftxui::Event::Escape) { // in a category: back to the menu (Esc there declines)
                asking.toMenu();
            } else if (event == ftxui::Event::Escape) {
                asking.decline();
                this->status_("question declined");
                this->_mode = Mode::Normal;
            } else if (key == this->_manager.config().keys.at("global") && ask->can("global")) {
                const std::string done = asking.toGlobal(); // the whole set: the global session answers it, the popup showing its turn live
                this->status_(done, done != "the global session answers it" && done != "the global session chooses itself");
            } else if (key == this->_manager.config().keys.at("global")) { // no agent to answer it: who reads a free text
                if (ask->index < ask->questions.size() && cluster::ask_interpreted(ask->questions[ask->index])) asking.reader();
            } else if (event == ftxui::Event::ArrowUp) {
                asking.move(-1);
            } else if (event == ftxui::Event::ArrowDown) {
                asking.move(1);
            } else if (event == ftxui::Event::Tab) { // like Claude Code: Tab / Shift+Tab between the questions
                if (!asking.forward()) this->status_("choose an option first (Enter)", true);
            } else if (event == ftxui::Event::TabReverse) {
                asking.back();
            } else if (event == ftxui::Event::ArrowLeft && ask->cursor != count) {
                asking.back(); // ← on an option: the question before (Other: its field, on its empty text)
            } else if (event == ftxui::Event::ArrowRight && ask->cursor != count) {
                if (!asking.forward()) this->status_("choose an option first (Enter)", true); // the next question, answered or not (the review flags the ones left)
            } else if (event == ftxui::Event::Return && multi && ask->cursor == count) {
                // on Other: Enter ticks / unticks it like any option, never goes on (→ at the end of its text, ↓ to Next, Tab: on)
                if (cluster::trim(ask->other).empty() && !ask->picked.contains(count)) this->status_("type your answer on Other, then Enter ticks it", true);
                else asking.toggle();
            } else if (event == ftxui::Event::Return && multi && ask->cursor == count + 1) {
                if (!asking.forward()) this->status_("choose an option first (Enter)", true); // its Next row: the ticks kept, on
            } else if (event == ftxui::Event::Return) {
                if (multi) asking.toggle(); // several choices: Enter ticks / unticks (Tab / →, or the Next row, goes on)
                else this->askNext_();      // one choice: the option under the cursor is the answer
            } else if (event.is_character() && event.character().size() == 1 && event.character()[0] >= '0' && event.character()[0] <= '9') {
                const int pick = event.character()[0] == '0' ? 9 : event.character()[0] - '1'; // 0: the tenth (the others: the arrows, the mouse)
                if (pick <= count) {
                    asking.choose(pick);
                    if (!multi && pick < count) this->askNext_();
                }
            } else if (multi && event == ftxui::Event::Character(' ')) {
                asking.toggle();
            } else if (event == ftxui::Event::Character('n') && ask->cursor >= 0 && ask->cursor < count && ask->can("notes")) {
                this->_askNote = ask->cursor; // a note on the option under the cursor, sent with its answer
                this->_askNoteAt = ask->index;
                this->askFieldSync_();
            }
            return true;
        }
        case Mode::WebApprove: {
            // a: allow, t: allow and trust, d: deny, Esc: later (the palette asks it again)
            std::string answer;
            if (event == ftxui::Event::Character('a') || event == ftxui::Event::Return) answer = "allow";
            else if (event == ftxui::Event::Character('t')) answer = "trust";
            else if (event == ftxui::Event::Character('d')) answer = "deny";
            else if (event == ftxui::Event::Escape) {
                this->_webLater.insert(this->_webAsk);
                this->_mode = Mode::Normal;
                this->status_("web: answered later (palette: Web: allow / deny)");
                return true;
            } else {
                return true;
            }
            try {
                cluster::web_act(this->_manager, "approve", {}, this->_webAsk, answer);
                this->status_(answer == "deny" ? "web: denied" : answer == "trust" ? "web: allowed and trusted" : "web: allowed");
            } catch (const utils::exception::IException& e) {
                this->status_(e.info(), true);
            }
            this->_mode = Mode::Normal;
            return true;
        }
        case Mode::WebDevices: {
            const int count = static_cast<int>(this->webRows_().size());
            if (!this->_webConfirm.empty()) { // y: done; anything else: not
                const std::string what = this->_webConfirm;
                this->_webConfirm.clear();
                if (event == ftxui::Event::Character('y') || event == ftxui::Event::Character('Y')) this->webDo_(what);
                return true;
            }
            if (event == ftxui::Event::Escape) this->_mode = Mode::Normal;
            else if (event == ftxui::Event::ArrowDown) this->_webCursor = std::min(this->_webCursor + 1, std::max(0, count - 1));
            else if (event == ftxui::Event::ArrowUp) this->_webCursor = std::max(0, this->_webCursor - 1);
            else if ((event == ftxui::Event::Character(' ') || event == ftxui::Event::Return) && this->_webCursor < count) {
                const std::string row = this->webRows_()[static_cast<std::size_t>(this->_webCursor)].first;
                if (!this->_webPicked.erase(row)) this->_webPicked.insert(row);
            } else if (event == ftxui::Event::Character('k')) this->webDo_("kick");
            else if (event == ftxui::Event::Character('K')) this->_webConfirm = "kick_all";
            else if (event == ftxui::Event::Character('b')) this->_webConfirm = "ban";
            else if (event == ftxui::Event::Character('n')) this->webDo_("unban");
            else if (event == ftxui::Event::Character('u')) this->webDo_("untrust");
            else if (event == ftxui::Event::Character('a')) this->webDo_("allow");
            else if (event == ftxui::Event::Character('t')) this->webDo_("trust");
            else if (event == ftxui::Event::Character('d')) this->webDo_("deny");
            return true;
        }
        case Mode::Palette:
            if (event == ftxui::Event::Escape) this->_mode = Mode::Normal;
            else if (event == ftxui::Event::ArrowDown || event == ftxui::Event::ArrowUp) {
                this->_selected = event == ftxui::Event::ArrowDown ? std::min(this->_selected + 1, std::max(0, static_cast<int>(this->_actions.size()) - 1))
                    : std::max(0, this->_selected - 1);
                this->_paletteShift = 0;
            } else if ((event == ftxui::Event::ArrowRight || event == ftxui::Event::ArrowLeft) && !this->_actions.empty()) {
                // the rest of a title wider than the palette (the cursor of the search: Home / End)
                const int hidden = std::max(0, static_cast<int>(width_(this->_actions[static_cast<std::size_t>(this->_selected)].title)) - static_cast<int>(PALETTE_TEXT));
                this->_paletteShift = std::clamp(this->_paletteShift + (event == ftxui::Event::ArrowRight ? 8 : -8), 0, hidden);
            } else if (event == ftxui::Event::Return) this->choose_();
            else {
                const std::string before = this->_filter;
                if (this->fieldKey_(this->_filter, event) && this->_filter != before) {
                    this->_selected = 0;
                    this->_paletteShift = 0;
                    this->filter_();
                }
            }
            return true;
        case Mode::Prompt:
            if (event == ftxui::Event::Escape) {
                this->_mode = this->_promptReturn; // the settings when asked from them
                this->_promptReturn = Mode::Normal;
            } else if (event == ftxui::Event::Return) {
                this->_popup.error = cluster::action_refusal(this->_pending, this->_prompt); // refused: the popup stays, the value kept
                if (this->_popup.error.empty()) this->run_(this->_pending, this->_prompt);
            } else if (!this->_popup.field) return true; // a confirmation: nothing to type
            else if (this->_password) { // blind: typed and erased at the end only (no cursor moves, no clipboard)
                if (event == ftxui::Event::Backspace) {
                    while (!this->_prompt.empty() && (static_cast<unsigned char>(this->_prompt.back()) & 0xC0) == 0x80) this->_prompt.pop_back();
                    if (!this->_prompt.empty()) this->_prompt.pop_back();
                } else if (event.is_character()) {
                    this->_prompt += event.character();
                }
            } else {
                (void)this->fieldKey_(this->_prompt, event);
            }
            return true;
        case Mode::Settings:
            return this->settingsEvent_(event);
        case Mode::Form:
            return this->formEvent_(event);
        case Mode::Plugins:
            return this->plugEvent_(event);
        case Mode::Graph:
            if (cluster::key_action(this->_manager.config(), key) == "layout") { // F2: graph -> hub -> tree
                if (this->_graphHub) this->openTree_();
                else this->openGraph_(true);
                return true;
            }
            if (cluster::key_action(this->_manager.config(), key) == "graph" || this->_graph.key(event, key, this->_manager.config().keys) == cluster::GraphView::Result::Close)
                this->_mode = Mode::Normal;
            return true;
        case Mode::Vision:
            if (cluster::key_action(this->_manager.config(), key) == "vision" || this->_vision.key(event) == cluster::VisionView::Result::Close)
                this->_mode = Mode::Normal;
            return true;
        case Mode::Tree: {
            // the sessions by folder: ↑ ↓ choose, Enter opens it (the list), F2 the list again, Esc closes
            const int count = static_cast<int>(this->_treeIds.size());
            if (cluster::key_action(this->_manager.config(), key) == "layout" || event == ftxui::Event::Escape) {
                this->_manager.setUi("layout", "list");
                this->_mode = Mode::Normal;
            } else if (count > 0 && (event == ftxui::Event::ArrowDown || event == ftxui::Event::Character('j'))) {
                this->_treeSel = (this->_treeSel + 1) % count;
            } else if (count > 0 && (event == ftxui::Event::ArrowUp || event == ftxui::Event::Character('k'))) {
                this->_treeSel = (this->_treeSel + count - 1) % count;
            } else if (count > 0 && event == ftxui::Event::Return) {
                this->_active = this->_treeIds[static_cast<std::size_t>(std::clamp(this->_treeSel, 0, count - 1))];
                this->_manager.setUi("layout", "list");
                this->_mode = Mode::Normal;
            } else {
                (void)this->shortcut_(cluster::key_action(this->_manager.config(), key));
            }
            return true;
        }
        case Mode::Search:
            if (event == ftxui::Event::Escape) {
                this->_mode = Mode::Normal;
                this->_scroll[this->_active] = 0;
            } else if (event == ftxui::Event::Return || event == ftxui::Event::ArrowUp || cluster::key_action(this->_manager.config(), key) == "search") {
                if (!this->_matches.empty()) this->_hit = (this->_hit + static_cast<int>(this->_matches.size()) - 1) % static_cast<int>(this->_matches.size());
            } else if (event == ftxui::Event::ArrowDown) {
                if (!this->_matches.empty()) this->_hit = (this->_hit + 1) % static_cast<int>(this->_matches.size());
            } else {
                const std::string before = this->_search;
                if (this->fieldKey_(this->_search, event) && this->_search != before) this->searchUpdate_();
            }
            return true;
        case Mode::History:
            if (event == ftxui::Event::Escape) {
                this->_mode = Mode::Normal;
            } else if (event == ftxui::Event::Tab) {
                this->_historyAll = !this->_historyAll;
                this->_selected = 0;
                this->historyFilter_();
            } else if (event == ftxui::Event::ArrowDown) {
                this->_selected = std::min(this->_selected + 1, std::max(0, static_cast<int>(this->_historyItems.size()) - 1));
            } else if (event == ftxui::Event::ArrowUp || cluster::key_action(this->_manager.config(), key) == "history") {
                this->_selected = std::max(0, this->_selected - 1);
            } else if (event == ftxui::Event::Return) {
                if (!this->_historyItems.empty()) {
                    const std::string chosen = this->_historyItems[static_cast<std::size_t>(this->_selected)];
                    const std::vector<cluster::Draft> drafts = this->_manager.drafts();
                    auto it = std::find_if(drafts.begin(), drafts.end(), [&](const cluster::Draft& d) {return d.text == chosen;});
                    this->_editor.load(it != drafts.end() ? *it : cluster::Draft{chosen, {}, {}});
                    this->historyReset_();
                }
                this->_mode = Mode::Normal;
            } else {
                const std::string before = this->_filter;
                if (this->fieldKey_(this->_filter, event) && this->_filter != before) {
                    this->_selected = 0;
                    this->historyFilter_();
                }
            }
            return true;
        case Mode::Rewind:
            return this->rewindKey_(event);
        case Mode::Stash:
            return this->stashKey_(event);
        case Mode::Helper:
            return this->helperKey_(event);
        case Mode::Improve:
            return this->improveKey_(event);
        case Mode::Agents:
            return this->agentsKey_(event);
        case Mode::Simple:
            return this->simpleWinKey_(event);
        case Mode::Job:
            return this->jobKey_(event);
        case Mode::Normal:
            break;
    }

    // prefix (Ctrl+B) then an arrow: change of session
    if (this->_prefixUntil > 0) {
        const bool armed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count() <= this->_prefixUntil;
        this->_prefixUntil = 0;
        this->_status.clear();
        if (armed && (event == ftxui::Event::PageUp || event == ftxui::Event::PageDown || event == ftxui::Event::Home || event == ftxui::Event::End)) {
            this->sessionMove_(event == ftxui::Event::PageUp ? "session_page_up" : event == ftxui::Event::PageDown ? "session_page_down"
                : event == ftxui::Event::Home ? "session_first" : "session_last");
            return true;
        }
        if (armed && (event == ftxui::Event::ArrowLeft || event == ftxui::Event::ArrowRight || event == ftxui::Event::ArrowUp || event == ftxui::Event::ArrowDown)) {
            this->moveDir_(event == ftxui::Event::ArrowLeft ? -1 : event == ftxui::Event::ArrowRight ? 1 : 0,
                event == ftxui::Event::ArrowUp ? -1 : event == ftxui::Event::ArrowDown ? 1 : 0);
            return true;
        }
    }
    // completion list open: Tab completes, Enter accepts, arrows choose, Space / Esc close
    if (this->_editor.completing()) {
        if (event == ftxui::Event::Tab) {
            this->_editor.tab();
            return true;
        } else if (event == ftxui::Event::Return) {
            // its choice taken; nothing changed (the word already the one listed, at most its hidden id added): Enter sends the prompt
            const std::string before = this->_editor.text();
            this->_editor.accept();
            if (cluster::trim(cluster::slash_untag(this->_editor.text())) != cluster::trim(cluster::slash_untag(before))) return true;
        } else if (event == ftxui::Event::ArrowUp || event == ftxui::Event::ArrowDown) {
            this->_editor.select(event == ftxui::Event::ArrowUp ? -1 : 1);
            return true;
        } else if (event == ftxui::Event::Escape) {
            this->_editor.dismiss();
            return true;
        }
    }
    if (event == ftxui::Event::Escape && this->_app.voice->speaking()) {
        this->_app.voice->mute();
        this->status_("reading stopped");
        return true;
    }
    if (this->_mode == Mode::Normal && (event == ftxui::Event::ArrowUpCtrl || event == ftxui::Event::ArrowDownCtrl)) { // the side panels scrolled
        this->_panelScroll = std::max(0, this->_panelScroll + (event == ftxui::Event::ArrowDownCtrl ? 3 : -3));
        return true;
    }
    if (event == ftxui::Event::Escape && this->_app.voice->waiting() && cluster::voice_droppable(this->_interrupt, cluster::now_ms())) {
        this->_interrupt.dropped = cluster::now_ms(); // the next Esc goes on: never two eaten in a row
        this->_app.voice->cancelLast();
        this->status_("voice prompt dropped (Ctrl+C: all of them)");
        return true;
    }
    if (cluster::simple_on(this->_manager) && this->simpleKey_(event)) return true; // its home: the arrows on its items
    if (this->_active == TASKS_ID && this->_manager.ui("layout", this->_manager.config().layout) == "grid" && !this->sessions_().empty()) {
        // a cell of the grid like the others: focused only, ←↑↓→ between the cells, Enter (Shift+Enter, Alt+O, o) opens it in the list
        if ((event == ftxui::Event::Return || event == ftxui::Event::Character('o')) && this->shortcut_("grid_open")) return true;
        if (const std::optional<Arrow> nav = arrow_(event); nav && this->gridArrow_(*nav)) return true;
        (void)this->shortcut_(cluster::key_action(this->_manager.config(), key));
        return true;
    }
    if (this->_active == TASKS_ID) { // the Tasks session: no prompt; its items by the keys, its shortcuts still (next / previous, Ctrl+B...)
        // the grid: Shift+Enter / Alt+O (and o, a terminal sending Shift+Enter as a plain Enter) open the Tasks in the list
        if (event == ftxui::Event::Character('o') && this->shortcut_("grid_open")) return true;
        if (this->tasksKey_(event)) return true;
        (void)this->shortcut_(cluster::key_action(this->_manager.config(), key));
        return true;
    }
    if (const std::optional<Arrow> nav = arrow_(event); nav && this->gridArrow_(*nav)) return true;
    // grid, empty prompt: Enter opens the focused session in the list too (a terminal that sends Shift+Enter as a plain Enter)
    if (event == ftxui::Event::Return && this->_askEdit.empty() && this->_editor.text().empty() && !this->_editor.completing() && this->shortcut_("grid_open")) return true;
    this->vimSync_();
    if (this->vimKey_(event, key)) return true;
    if (cluster::key_action(this->_manager.config(), key) == "grid_open" && this->shortcut_("grid_open")) return true; // grid: Shift+Enter opens, not a new line
    const std::string& raw = event.input();
    if (raw == "\x1b\r" || raw == "\x1b\n" || raw == "\x1b[13;2u" || raw == "\x1b[27;2;13~") { // xstyle: ignore LU-ANSI (read)
        this->_editor.insert("\n"); // Alt+Enter / Shift+Enter: new line
        return true;
    }
    if (key.size() == 5 && key.starts_with("Alt+") && key[4] >= '1' && key[4] <= '9') {
        const std::vector<cluster::Snapshot>& list = this->sessions_();
        const std::size_t index = static_cast<std::size_t>(key[4] - '1');
        if (index < list.size()) this->_active = list[index].spec.id;
        return true;
    }
    if (cluster::key_action(this->_manager.config(), key) == "take_back") {
        this->takeBack_();
        return true;
    }
    if (this->shortcut_(cluster::key_action(this->_manager.config(), key))) return true;
    const std::optional<Arrow> arrow = arrow_(event);
    if (event == ftxui::Event::PageUp) this->_scroll[this->_active] += 10;
    else if (event == ftxui::Event::PageDown) this->_scroll[this->_active] = std::max(0, this->_scroll[this->_active] - 10);
    else if (event == ftxui::Event::Return) this->enter_();
    else if (event == ftxui::Event::Backspace) this->_editor.backspace();
    else if (event == ftxui::Event::Delete) this->_editor.erase();
    else if (home_end_(event) == 'H') this->_editor.home(event.input() == "\x1b[1;2H"); // xstyle: ignore LU-ANSI (read)
    else if (home_end_(event) == 'F') this->_editor.end(event.input() == "\x1b[1;2F"); // xstyle: ignore LU-ANSI (read)
    else if (arrow && arrow->dy != 0 && !arrow->ctrl) {
        // Up / Down: a visual row of the prompt (as wrapped on the screen); on its first / last row, the history
        if (this->visualStep_(arrow->dy, arrow->shift)) return true;
        if (arrow->dy < 0 && !arrow->shift && this->_editor.onFirstLine() && this->queuedBack_()) return true; // a prompt waiting: back first
        if (arrow->dy < 0 && !arrow->shift && this->_editor.onFirstLine()) (void)this->historyStep_(1);
        else if (arrow->dy > 0 && !arrow->shift && this->_editor.onLastLine()) (void)this->historyStep_(-1);
        else if (arrow->dy < 0) this->_editor.lineUp(arrow->shift);
        else this->_editor.lineDown(arrow->shift);
    } else if (arrow && arrow->dx != 0) {
        if (arrow->ctrl) arrow->dx < 0 ? this->_editor.wordLeft(arrow->shift) : this->_editor.wordRight(arrow->shift);
        else arrow->dx < 0 ? this->_editor.left(arrow->shift) : this->_editor.right(arrow->shift);
    } else if (event == ftxui::Event::Character(' ')) this->_editor.space();
    else if (event.is_character()) this->_editor.insert(event.character());
    else if (!cluster::editing_key(this->_editor, event, true, false)) return false; // the other editing keys (words, kill ring, Ctrl+Backspace...), the bound ones went before
    return true;
}
