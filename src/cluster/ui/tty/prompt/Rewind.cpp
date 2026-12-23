/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Rewind.cpp

File Description:
##  Terminal front-end: taking back a prompt, the rewind chooser, the stash
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/app/TtyUi.hpp"

void cluster::tty_ui::TtyUi::rewind_(const int back)
{
    // the last `back` prompts leave the conversation (claude started again: in the worker), the oldest of them comes back
    const std::string session = this->_active;
    this->status_("going back in the conversation…");
    this->_worker.push([this, session, back]() {
        std::optional<cluster::Queued> prompt;
        std::string error;
        try {
            prompt = this->_manager.rewind(session, back);
        } catch (const utils::exception::IException& e) {
            error = e.info();
        }
        this->_screen.Post([this, prompt, error, session]() {
            if (!prompt) {
                this->status_(error, true);
                return;
            }
            if (!cluster::trim(this->_editor.text()).empty()) (void)this->_manager.stashPush(this->_editor.draft(), session); // typed meanwhile: kept
            this->_editor.load({prompt->text, prompt->images, {}});
            this->historyReset_();
            this->status_("back in the conversation: the prompt is here to edit (Esc on an empty prompt: an earlier point)");
        });
        this->_screen.PostEvent(ftxui::Event::Custom);
    });
}

void cluster::tty_ui::TtyUi::takeBackRunning_(const bool sent)
{
    // the turn runs: it is interrupted and its prompt comes back in the editor, the conversation goes on from before it
    // (rewind); a session that cannot rewind (not Claude Code, not in its transcript yet): interrupted, its text back
    const std::string session = this->_active;
    std::string last;
    if (const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(session)) {
        const auto user = std::find_if(snap->entries.rbegin(), snap->entries.rend(), [](const cluster::Entry& e) {return e.kind == cluster::EntryKind::User;});
        if (user != snap->entries.rend()) last = user->text;
    }
    this->status_("taking the prompt back…");
    this->_worker.push([this, session, last, sent]() {
        std::optional<cluster::Queued> prompt;
        std::string error;
        for (int attempt = 0; !prompt && attempt < (sent ? 2 : 1); ++attempt) {
            // just sent: claude writes it in its transcript a moment after (asked again once)
            if (attempt > 0) std::this_thread::sleep_for(std::chrono::milliseconds(800));
            try {
                prompt = this->_manager.rewind(session, 1);
            } catch (const utils::exception::IException& e) {
                error = e.info();
            }
        }
        if (!prompt) this->_manager.interrupt(session);
        this->_screen.Post([this, prompt, error, last, session]() {
            if (!prompt && last.empty()) {
                this->status_(error, true);
                return;
            }
            if (!cluster::trim(this->_editor.text()).empty()) (void)this->_manager.stashPush(this->_editor.draft(), session);
            if (prompt) this->_editor.load({prompt->text, prompt->images, {}});
            else this->_editor.setText(last);
            this->historyReset_();
            this->status_(prompt ? "prompt taken back" : "prompt taken back (interrupted; it stays in the conversation)");
        });
        this->_screen.PostEvent(ftxui::Event::Custom);
    });
}

bool cluster::tty_ui::TtyUi::armed_(const std::string& key, const std::string& hint)
{
    // a prompt already given to the agent: its take back needs a second press (never one by mistake), the first one says so
    const std::int64_t now = now_ms_();
    if (this->_armedKey == key && now - this->_armedAt < 800) {
        this->_armedKey.clear();
        return true;
    }
    this->_armedKey = key;
    this->_armedAt = now;
    this->status_(hint);
    return false;
}

bool cluster::tty_ui::TtyUi::queuedBack_(void)
{
    // ↑ on the first row of the prompt: the last prompt waiting in the queue (not given to the agent yet) back in it, the one
    // being written stashed first (never lost: a full stash keeps everything as it was); none queued: the history (a prompt
    // already given to the agent is taken back by Esc Esc only)
    if (this->_historyAt != -1) return false;
    const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(this->_active);
    if (!snap || !snap->takeable()) return false; // none of yours waiting: the history
    bool stashed = false;
    if (!cluster::trim(this->_editor.text()).empty()) {
        if (this->_manager.stashPush(this->_editor.draft(), this->_active) != cluster::StashAdd::Added) {
            this->status_("a prompt waits in the queue, but the stash is full: the one written stays (" + this->_manager.config().keys.at("stashes") + ": the stash)", true);
            return true;
        }
        stashed = true;
    }
    const std::optional<cluster::Queued> queued = this->_manager.unqueue(this->_active);
    if (!queued) {
        if (stashed) { // taken by the agent meanwhile: the prompt written put back
            if (const std::optional<cluster::Draft> back = this->_manager.stashPop()) this->_editor.load(*back);
        }
        return false;
    }
    this->_editor.load({queued->text, queued->images, {}});
    this->status_(std::string("prompt taken back from the queue (Enter: queue it again)") + (stashed ? " · the one written is stashed (" + this->_manager.config().keys.at("unstash") + ")" : ""));
    return true;
}

void cluster::tty_ui::TtyUi::takeBack_(void)
{
    // Esc. A queued prompt: back in the editor. A turn running: interrupted, its prompt back in the editor. Nothing running and
    // the editor empty: the chooser of the point of the conversation to go back to. Nothing running and a prompt being
    // written: Esc Esc clears it (the first one tells so)
    const std::int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(this->_active);
    const std::optional<cluster::Queued> queued = snap ? this->_manager.unqueue(this->_active) : std::nullopt;
    const bool empty = cluster::trim(this->_editor.text()).empty();
    if (queued) {
        if (!empty) (void)this->_manager.stashPush(this->_editor.draft(), this->_active);
        this->_editor.load({queued->text, queued->images, {}});
        this->status_("prompt taken back (Enter: queue it again)");
    } else if (snap && (snap->state == cluster::State::Working || snap->state == cluster::State::Waiting)) {
        if (this->armed_("esc", "Esc again: take back the prompt of the turn running (it stops)")) this->takeBackRunning_(unanswered_(*snap));
    } else if (!empty) {
        if (now - this->_lastEscapeAt < 600) {
            this->_lastEscapeAt = 0;
            this->_editor.clear();
            this->historyReset_();
        } else {
            this->_lastEscapeAt = now;
            this->status_("Esc again: clear the prompt (" + this->_manager.config().keys.at("stash") + ": stash it instead)");
        }
        return;
    } else if (snap) {
        this->openRewind_();
    }
    this->_lastEscapeAt = 0;
}

void cluster::tty_ui::TtyUi::openRewind_(void)
{
    // the chooser of the points of the conversation (its prompts, newest first) to go back to
    const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(this->_active);
    if (snap && this->_rewind.open(snap->entries)) this->_mode = Mode::Rewind;
    else this->status_("no earlier prompt to go back to");
}

bool cluster::tty_ui::TtyUi::rewindKey_(const ftxui::Event& event)
{
    const cluster::RewindResult result = this->_rewind.key(event);
    if (!result.status.empty()) this->status_(result.status);
    if (!this->_rewind.active() && this->_mode == Mode::Rewind) this->_mode = Mode::Normal;
    if (result.back > 0) this->rewind_(result.back);
    return true;
}

bool cluster::tty_ui::TtyUi::stashKey_(const ftxui::Event& event)
{
    const cluster::StashResult result = this->_stash.key(event, cluster::trim(this->_editor.text()).empty());
    if (!result.status.empty()) this->status_(result.status, result.error);
    if (result.load) {
        if (result.stashCurrent && !cluster::trim(this->_editor.text()).empty()) (void)this->_manager.stashPush(this->_editor.draft(), this->_active);
        if (result.append) cluster::append_draft(this->_editor, *result.load);
        else this->_editor.load(*result.load);
        this->historyReset_();
    }
    if (!this->_stash.active() && this->_mode == Mode::Stash) this->_mode = Mode::Normal;
    return true;
}
