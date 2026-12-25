/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Shortcuts.cpp

File Description:
##  Window front-end: the shortcuts, moving between the sessions, sending
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

void cluster::gui_ui::Window::pasted(const std::string& label, const std::string& text)
{
    // what was pasted in a prompt sent ([Pasted text #N] of the transcript clicked): the text as it is, copied by a button
    QDialog dialog(this);
    dialog.setWindowTitle(q_(label));
    QVBoxLayout* layout = new QVBoxLayout(&dialog);
    QPlainTextEdit* view = new QPlainTextEdit(q_(text), &dialog);
    view->setReadOnly(true);
    view->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    layout->addWidget(view);
    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QPushButton* copy = buttons->addButton("Copy", QDialogButtonBox::ActionRole);
    QObject::connect(copy, &QPushButton::clicked, &dialog, [text, copy]() {
        QGuiApplication::clipboard()->setText(q_(text));
        copy->setText("Copied");
    });
    layout->addWidget(buttons);
    const QRect room = this->screen() != nullptr ? this->screen()->availableGeometry() : QRect(0, 0, 1280, 800);
    dialog.resize(std::min(900, room.width() * 8 / 10), std::min(640, room.height() * 8 / 10));
    dialog.exec();
}

void cluster::gui_ui::Window::moveDir(const int dx, const int dy)
{
    // grid: rows and columns (as the terminal); list, tabs: previous / next
    const std::vector<cluster::Snapshot> sessions = this->manager.shown();
    const int count = static_cast<int>(sessions.size());
    if (count == 0) return;
    const bool grid = this->manager.ui("layout", this->manager.config().layout) == "grid";
    const int columns = grid ? this->gridColumns : 1;
    if (!grid || columns == 1) {
        this->move(dx != 0 ? dx : dy);
        return;
    }
    // the sessions, then the Tasks as the last cell; left / right turn inside the row (the last one has fewer cells), up / down inside the
    // column, from the top to the bottom and back; under a shorter last row, its last cell
    const int cellCount = count + 1;
    const auto it = std::find_if(sessions.begin(), sessions.end(), [&](const cluster::Snapshot& s) {return s.spec.id == this->active;});
    const int index = this->active == TASKS_ID ? count : it == sessions.end() ? 0 : static_cast<int>(it - sessions.begin());
    const int chosen = cluster::grid_step(index, cellCount, columns, dx, dy);
    this->active = chosen == count ? std::string(TASKS_ID) : sessions[static_cast<std::size_t>(chosen)].spec.id;
    this->refresh(true);
    QWidget* shown = this->active == TASKS_ID ? static_cast<QWidget*>(this->tasksView) : this->views.contains(this->active) ? this->views[this->active] : nullptr;
    if (this->gridArea && shown) this->gridArea->ensureWidgetVisible(shown, 0, 0);
}

bool cluster::gui_ui::Window::gridKey(const QKeyEvent* event)
{
    // the grid, the prompt empty: the arrows move between the cells, Shift+Enter opens the cell in the list (a prompt being written: they
    // edit it as ever)
    if (this->manager.ui("layout", this->manager.config().layout) != "grid") return false;
    const Qt::KeyboardModifiers held = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && held == Qt::ShiftModifier) return this->gridOpen();
    if (held != Qt::NoModifier) return false;
    if (event->key() == Qt::Key_Left) this->moveDir(-1, 0);
    else if (event->key() == Qt::Key_Right) this->moveDir(1, 0);
    else if (event->key() == Qt::Key_Up) this->moveDir(0, -1);
    else if (event->key() == Qt::Key_Down) this->moveDir(0, 1);
    else return false;
    return true;
}

bool cluster::gui_ui::Window::gridOpen(void)
{
    // the cell chosen in the grid: opened in the list
    if (this->manager.ui("layout", this->manager.config().layout) != "grid") return false;
    this->manager.setUi("layout", "list");
    this->refresh(true);
    this->message("opened in the list", false);
    return true;
}

void cluster::gui_ui::Window::move(const int delta)
{
    // next / previous: the Tasks session first, then the sessions
    std::vector<std::string> ids = {TASKS_ID};
    for (const cluster::Snapshot& s: this->manager.shown())
        ids.push_back(s.spec.id);
    if (ids.empty()) return;
    auto it = std::find(ids.begin(), ids.end(), this->active);
    int index = it == ids.end() ? 0 : static_cast<int>(it - ids.begin());
    index = (index + delta + static_cast<int>(ids.size())) % static_cast<int>(ids.size());
    this->active = ids[static_cast<std::size_t>(index)];
    this->refresh(true);
}

void cluster::gui_ui::Window::shortcut(const std::string& action)
{
    if (action == "palette") this->palette();
    else if (action == "next_session") this->move(1);
    else if (action == "session_left") this->moveDir(-1, 0);
    else if (action == "session_right") this->moveDir(1, 0);
    else if (action == "session_up") this->moveDir(0, -1);
    else if (action == "session_down") this->moveDir(0, 1);
    else if (action == "grid_open") (void)this->gridOpen();
    else if (action == "prev_session") this->move(-1);
    else if (action == "global") {
        this->active = GLOBAL_ID;
        this->refresh(true);
    } else if (action == "new_session") this->newSession();
    else if (action == "close_session") this->run({"close_session", "", "", "", false}, "");
    else if (action == "allow" || action == "deny" || action == "mute") this->run({action, "", "", "", false}, "");
    else if (action == "stats") this->run({"stats", "", "", "", false}, "");
    else if (action == "vision") this->run({"vision", "", "", "", false}, "");
    else if (action == "helper") this->openHelper("");
    else if (action == "improve") {
        if (!this->improveTyped()) this->improveStart("");
    } else if (action == "push_to_talk") this->run({"voice_toggle", "", "", "", false}, "");
    else if (action == "resume") this->run({"resume", "", "", "", false}, "");
    else if (action == "send_next") this->run({"send_next", "", "", "", false}, "");
    else if (action == "question") this->askBack();
    else if (action == "layout") {
        const std::string layout = this->manager.ui("layout", this->manager.config().layout);
        this->manager.setUi("layout", layout == "list" ? "grid" : layout == "grid" ? "graph" : layout == "graph" ? "hub" : layout == "hub" ? "tree" : "list");
        this->signature.clear();
    } else if (action == "settings") this->settings();
    else if (action == "restore") this->openRestore();
    else if (action == "interrupt") {
        // cluster::interrupt_step: a voice prompt dropped (once, never twice in a row), else a prompt cleared (the turn goes on),
        // an answer read stopped, the turn stopped, else twice quits
        const std::optional<cluster::Snapshot> snap = this->manager.snapshot(this->active);
        const bool working = snap && (snap->state == cluster::State::Working || snap->state == cluster::State::Waiting);
        const std::string key = this->manager.config().keys.at("interrupt");
        const cluster::InterruptState state{this->app.voice->waiting(), false, !this->input->text().isEmpty(), this->app.voice->speaking(), working};
        switch (cluster::interrupt_step(state, this->interruptMemory, cluster::now_ms())) {
            case cluster::InterruptStep::DropVoice:
                this->app.voice->cancel();
                this->message(working ? "voice prompts dropped (" + key + " again: stop the turn)" : std::string("voice prompts dropped"), false);
                break;
            case cluster::InterruptStep::Copy: break; // a selection: copied by the prompt itself
            case cluster::InterruptStep::Clear:
                this->input->reset();
                this->historyReset();
                if (working) this->message("prompt cleared (" + key + " again: stop the turn)", false);
                break;
            case cluster::InterruptStep::StopReading: // an answer read after its turn: stopped like a running one
                this->app.voice->mute();
                this->message("reading stopped", false);
                break;
            case cluster::InterruptStep::StopTurn:
                this->run({"interrupt", "", "", "", false}, "");
                break;
            case cluster::InterruptStep::AskQuit: // like Claude Code
                this->message(key + " again to quit", false);
                break;
            case cluster::InterruptStep::Quit:
                this->close();
                break;
        }
    } else if (action == "mode_cycle") {
        const std::optional<cluster::Snapshot> snap = this->manager.snapshot(this->active);
        if (snap) this->run({"mode:" + cluster::next_mode(snap->spec.mode), "", "", "", false}, "");
    } else if (action == "help") {
        QMessageBox box(QMessageBox::Information, q_(cluster::display_name() + " keys"), q_(cluster::help_text(this->manager.config())), QMessageBox::Ok, this);
        box.setStyleSheet("QLabel{font-family:monospace;}");
        box.exec();
    } else if (action == "expand") {
        this->expanded = !this->expanded;
        for (const auto &[id, view]: this->views)
            view->lastKey.clear();
        this->message(this->expanded ? "thinking and tool results in full" : "thinking and tool results folded", false);
        this->refresh(true);
    } else if (action == "search") {
        this->findBar->setVisible(true);
        this->findInput->setFocus();
        this->findInput->selectAll();
    } else if (action == "edit") {
        bool ok = false;
        const QString text = QInputDialog::getMultiLineText(this, "Edit the prompt", "Prompt (Ok: back in the prompt)", q_(this->input->plain()), &ok);
        if (ok) this->input->setText(q_(this->input->completion.shown(this->input->completion.collapse(text.toStdString())))); // unchanged pastes: blocks again
    } else if (action == "stash") {
        if (cluster::trim(this->input->text().toStdString()).empty()) {
            this->message("nothing to stash", false);
        } else {
            this->manager.stashPush(this->input->draft());
            this->input->reset();
            this->historyReset();
            this->message("prompt stashed (" + std::to_string(this->manager.stashSize()) + ")", false);
        }
    } else if (action == "unstash") {
        const std::optional<cluster::Draft> text = this->manager.stashPop(this->active);
        if (!text) {
            this->message("the stash is empty", false);
        } else {
            if (!cluster::trim(this->input->text().toStdString()).empty()) this->manager.stashPush(this->input->draft());
            this->input->loadDraft(*text);
        }
    } else if (action == "history") {
        // the prompts of the session shown; its last entry: every session
        static const QString every = "[every session…]";
        QStringList items;
        for (const std::string& text: this->manager.history(500, this->active))
            items << q_(text);
        items << every;
        bool ok = false;
        QString item = QInputDialog::getItem(this, "History", q_("Prompt of " + this->active + " (type to filter)"), items, 0, true, &ok);
        if (ok && item == every) {
            items.clear();
            for (const std::string& text: this->manager.history())
                items << q_(text);
            item = items.isEmpty() ? QString() : QInputDialog::getItem(this, "History", "Prompt of every session (type to filter)", items, 0, true, &ok);
        }
        if (items.isEmpty()) {
            this->message("no prompt yet", false);
        } else {
            if (ok && !item.isEmpty()) {
                const std::vector<cluster::Draft> drafts = this->manager.drafts();
                auto it = std::find_if(drafts.begin(), drafts.end(), [&](const cluster::Draft& d) {return d.text == item.toStdString();});
                this->input->loadDraft(it != drafts.end() ? *it : cluster::Draft{item.toStdString(), {}, {}});
                this->historyReset();
            }
        }
    } else if (action == "always") this->run({"always", "", "", "", false}, "");
    else if (action == "quit") this->close();
}

void cluster::gui_ui::Window::escape(void)
{
    if (this->sendWaiting) { // a prompt waiting for its attachment: not sent, kept
        this->sendWaiting = false;
        this->input->setReadOnly(false);
        this->message("not sent: cancelled (the prompt kept)", false);
        return;
    }
    if (this->app.voice->speaking()) {
        this->app.voice->mute();
        this->message("reading stopped", false);
        return;
    }
    if (this->app.voice->waiting() && cluster::voice_droppable(this->interruptMemory, cluster::now_ms())) {
        this->interruptMemory.dropped = cluster::now_ms(); // the next Esc goes on: never two eaten in a row
        this->app.voice->cancelLast(); // the last voice prompt waiting (Ctrl+C: all of them)
        this->message("voice prompt dropped", false);
        return;
    }
    // a queued prompt of the session: back in the prompt to edit it (removed from the queue); else Esc Esc clears
    const std::int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    const std::optional<cluster::Queued> queued = this->manager.snapshot(this->active) ? this->manager.unqueue(this->active) : std::nullopt;
    if (queued) {
        if (!cluster::trim(this->input->text().toStdString()).empty()) this->manager.stashPush(this->input->draft());
        this->input->reset();
        this->historyReset();
        for (const std::string& image: queued->images) // its [Image #N] are in the text: atoms again, no new label
            this->input->addImage(image, false);
        this->input->setText(q_(queued->text));
        this->message("queued prompt back to edit (Enter: queue it again)", false);
        this->lastEscape = 0;
    } else if (now - this->lastEscape < 600 && cluster::trim(this->input->text().toStdString()).empty()) {
        // Esc Esc on an empty prompt (like Claude Code): the last turn leaves the conversation, its prompt comes back
        this->lastEscape = 0;
        this->rewind();
    } else if (now - this->lastEscape < 600) {
        this->input->reset();
        this->historyReset();
        this->lastEscape = 0;
    } else {
        this->lastEscape = now;
    }
}

bool cluster::gui_ui::Window::takeBackUp(void)
{
    // ↑ on the first line of the prompt (not in the history): the queued prompt back to edit (out of the queue), else the
    // prompt sent but not answered yet (sending, like Claude Code): its turn stopped, the prompt back; the one written stashed
    if (this->historyAt != -1) return false;
    const std::optional<cluster::Snapshot> snap = this->manager.snapshot(this->active);
    if (!snap) return false;
    if (snap->takeable()) {
        if (const std::optional<cluster::Queued> queued = this->manager.unqueue(this->active)) {
            if (!cluster::trim(this->input->text().toStdString()).empty()) this->manager.stashPush(this->input->draft());
            this->input->reset();
            for (const std::string& image: queued->images)
                this->input->addImage(image, false);
            this->input->setText(q_(queued->text));
            this->message("queued prompt back to edit (Enter: queue it again)", false);
            return true;
        }
    }
    return false; // a prompt already given to the agent: Esc Esc only, ↑ is the history
}

void cluster::gui_ui::Window::find(const bool older)
{
    // Ctrl+F: the text in the transcript of the active session (Enter: older, Shift+Enter: newer)
    SessionView* view = this->views.contains("") ? this->views[""] : this->views.contains(this->active) ? this->views[this->active] : nullptr;
    if (!view || this->findInput->text().isEmpty()) return;
    const QTextDocument::FindFlags flags = older ? QTextDocument::FindBackward : QTextDocument::FindFlags();
    if (!view->log->find(this->findInput->text(), flags)) {
        view->log->moveCursor(older ? QTextCursor::End : QTextCursor::Start);
        view->log->find(this->findInput->text(), flags);
    }
}

void cluster::gui_ui::Window::rewind(const bool sent)
{
    // the last turn leaves the conversation (claude started again: in the worker), its prompt comes back; sent: a prompt not
    // answered yet (its turn stopped by it), claude writes it in its transcript a moment after (asked again once)
    const std::string session = this->active;
    this->message("taking the last prompt back…", false);
    this->worker.push([this, session, sent]() {
        std::optional<cluster::Queued> prompt;
        std::string error;
        for (int attempt = 0; !prompt && attempt < (sent ? 2 : 1); ++attempt) {
            if (attempt > 0) std::this_thread::sleep_for(std::chrono::milliseconds(800));
            try {
                prompt = this->manager.rewind(session);
            } catch (const utils::exception::IException& e) {
                error = e.info();
            }
        }
        QMetaObject::invokeMethod(this, [this, prompt, error]() {
            if (!prompt) {
                this->message(error, true);
                return;
            }
            if (!cluster::trim(this->input->text().toStdString()).empty()) this->manager.stashPush(this->input->draft());
            this->input->loadDraft({prompt->text, prompt->images, {}});
            this->historyReset();
            this->message("the last prompt left the conversation: back here to edit (Esc Esc on an empty prompt: the one before)", false);
            this->refresh(true);
        }, Qt::QueuedConnection);
    });
}

void cluster::gui_ui::Window::modeTarget(void)
{
    // its mode shown by its target (cluster::prompt_mode): ! a command of the shell (in the folder of the session), : a command of
    // xcluster, / a command read only at the start
    const cluster::PromptMode mode = this->input->modeOf(this->input->plain());
    const cluster::Style& st = this->theme();
    const std::string ink = mode.ink == cluster::PromptInk::Warn ? st.warn : mode.ink == cluster::PromptInk::Ok ? st.ok : st.accent;
    const std::string shown = mode.sign + " " + mode.label;
    // called at each keystroke: the style applied only when it changes (Qt polishes it again each time)
    const std::function<void(const QString&)> style = [this](const QString& sheet) {
        if (this->target->styleSheet() != sheet) this->target->setStyleSheet(sheet);
    };
    if (mode.kind == cluster::PromptModeKind::Shell) {
        std::string here = "~"; // without its transcript copied
        for (const cluster::Snapshot& s: this->manager.listLight(true))
            if (s.spec.id == this->active) here = cluster::short_path(s.spec.cwd);
        this->target->setText(q_(shown + " · " + here));
        style("color:" + q_(ink) + ";font-weight:600;");
    } else if (mode.kind == cluster::PromptModeKind::Ex) {
        this->target->setText(q_(shown + " (:help)"));
        style("color:" + q_(ink) + ";font-weight:600;");
    } else if (mode.kind == cluster::PromptModeKind::Command && this->active != TASKS_ID) {
        this->target->setText("<span style=\"color:" + q_(ink) + ";font-weight:600\">" + q_(shown) + "</span>&nbsp;&nbsp;"
            + q_(this->active == GLOBAL_ID ? "→ global" : "→ " + this->active));
        style("");
    } else if (this->active == TASKS_ID) {
        this->target->setText("☰ Tasks: no prompt");
        style("color:" + q_(st.muted) + ";");
    } else {
        this->target->setText(q_(this->active == GLOBAL_ID ? "→ global" : "→ " + this->active));
        style("");
    }
}

void cluster::gui_ui::Window::attached(const bool ok)
{
    // an attachment imported (or failed): a prompt waiting for it goes now, with it; one failed: kept, not sent
    this->attaching = std::max(0, this->attaching - 1);
    if (this->attaching > 0 || !this->sendWaiting) return;
    this->sendWaiting = false;
    this->input->setReadOnly(false);
    if (ok) this->send();
    else this->message("not sent: an attachment failed (the prompt kept)", true);
}

void cluster::gui_ui::Window::send(void)
{
    // the prompt leaves at once (feedback), the send / the local command runs in the worker, its result comes back
    // here; an error: the prompt back, nothing lost. An attachment still being imported: never sent without it
    if (this->attaching > 0) {
        this->sendWaiting = true;
        this->input->setReadOnly(true);
        this->message("sending… (waiting for the attachment) · Esc: cancel", false);
        return;
    }
    if (this->improveTyped()) return; // /improve: the prompt rewritten, never sent
    std::string text = cluster::trim(this->input->plain());
    if (const std::optional<std::string> question = cluster::helper_prefix(text)) { // ?question: the helper chat, never the session
        const cluster::Draft kept = this->input->draft();
        const std::string session = this->active;
        this->input->reset();
        this->historyReset();
        this->worker.push([this, kept, session]() {this->manager.addHistory(kept, session);});
        this->openHelper(*question);
        return;
    }
    text = cluster::helper_unescape(text); // \?...: a prompt of the session starting with ?
    if (text.empty() || this->active == TASKS_ID) return; // the Tasks session: no prompt
    const cluster::Draft draft = this->input->draft();
    std::vector<std::string> images;
    for (const auto &[label, path]: this->input->completion.imagesIn(this->input->raw()))
        images.push_back(path);
    const std::string session = this->active;
    this->input->reset();
    this->historyReset();
    this->message(text.starts_with("/") ? cluster::split(text, ' ')[0] + "…" : "sent", false);
    this->worker.push([this, text, draft, images, session]() {
        std::optional<cluster::ActionResult> local;
        std::string error;
        try {
            local = cluster::run_slash(this->manager, session, text);
            if (!local && session == TASKS_ID) local = cluster::tasks_prompt(this->manager, text); // a new task / reminder
            else if (!local) this->manager.send(session, text, false, images);
            this->manager.addHistory(draft, session); // typed here: in the history (not the ones of the global session / MCP)
        } catch (const utils::exception::IException& e) {
            error = std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info());
            const std::optional<cluster::Snapshot> snap = this->manager.snapshot(session);
            (void)this->manager.fail(text.starts_with("/") ? cluster::one_line(text, 70) : "Send the prompt \"" + cluster::one_line(text, 50) + "\"",
                snap ? snap->spec.name + " (" + session + ")" : session, error, [this, session, text, images]() {this->manager.send(session, text, false, images);});
        }
        QMetaObject::invokeMethod(this, [this, local, error, draft]() {
            if (!error.empty()) {
                this->message(error, true);
                if (cluster::trim(this->input->text().toStdString()).empty()) this->input->loadDraft(draft);
                return;
            }
            if (local) {
                if (!local->focus.empty()) this->active = local->focus;
                if (local->ui == "fill") this->input->loadDraft({local->fill, {}, {}}); // a :s of the last prompt, a :r: in the prompt
                else if (local->ui == "quit") this->close();
                else if (local->ui.starts_with("instance:")) this->switchInstance(local->ui.substr(9));
                else if (local->ui.starts_with("search:")) this->message("search: " + local->ui.substr(7) + " (Ctrl+F in the transcript)", false);
                if (local->focus == TASKS_ID) QTimer::singleShot(0, this, [this]() {this->showTasks();});
                if (local->ui.starts_with("term:")) this->openProgram(local->ui.substr(5));
                else if (local->ui == "message") this->info(local->message);
                else if (local->ui == "vision") this->vision(*local);
                else if (local->ui == "helper") this->openHelper(local->message);
                else if (local->ui == "improve") this->improveStart(local->message);
                else if (local->ui == "settings") this->settings();
                else if (local->ui == "plugins") QTimer::singleShot(0, this, [this]() {this->pluginsDialog();});
                else if (local->ui == "restore_menu") this->openRestore();
                else if (local->ui == "rewind") this->rewind();
                else if (local->ui.starts_with("pick:delete:")) this->confirmDelete(local->ui.substr(12)); // asked here
                else if (local->ui.starts_with("pick:")) this->palette(q_(local->ui.substr(5))); // its choices to pick from
                if (!local->message.empty() && local->ui != "improve") this->message(local->message, local->error);
            }
            this->refresh(true);
        }, Qt::QueuedConnection);
    });
}
