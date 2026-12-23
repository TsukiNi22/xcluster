/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Shortcuts.cpp

File Description:
##  Terminal front-end: the shortcuts
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"

bool cluster::tty_ui::TtyUi::shortcut_(const std::string& action)
{
    if (action.empty()) return false;
    if (cluster::simple_on(this->_manager) && this->_mode == Mode::Normal) {
        if (action == "settings" || action == "stats") {
            this->_simpleWin = action;
            this->_simpleChanges.clear();
            this->_simpleConfirm = false;
            this->_mode = Mode::Simple;
            return true;
        }
        if ((action == "allow" || action == "always" || action == "deny") && !this->_simplePanel && !this->_simpleAskIds.empty()) {
            this->simpleAnswer_(action);
            return true;
        }
        if (action == "layout" || action == "graph" || action == "grid_open") return true; // one view only
    }
    if (action == "send_next") { // the next queued prompt now
        this->run_({"send_next", "", "", "", false}, "");
        return true;
    }
    if (action == "resume") { // retry now / continue the session shown
        this->run_({"resume", "", "", "", false}, "");
    } else if (action == "expand") {
        this->_expanded = !this->_expanded;
        this->status_(this->_expanded ? "thinking and tool results in full" : "thinking and tool results folded");
    } else if (action == "undo") {
        this->_editor.undo();
    } else if (action == "redo") {
        this->_editor.redo();
    } else if (action == "select_all") {
        this->_editor.selectAll();
    } else if (action == "stash") {
        if (cluster::trim(this->_editor.text()).empty()) {
            this->status_("nothing to stash");
        } else {
            const std::size_t before = this->_manager.stashSize();
            const cluster::StashAdd added = this->_manager.stashPush(this->_editor.draft(), this->_active, false);
            if (added == cluster::StashAdd::Full) {
                this->status_("the stash is full (" + std::to_string(before) + "): load or remove one (" + this->_manager.config().keys.at("stashes")
                    + ") or raise [ui] stash_max; the prompt stays here", true);
            } else if (added == cluster::StashAdd::TooBig) {
                this->status_("that prompt is too big for the stash; it stays here", true);
            } else {
                this->_editor.clear();
                this->historyReset_();
                this->status_("prompt stashed (" + std::to_string(this->_manager.stashSize()) + "/" + std::to_string(this->_manager.config().stashMax) + (before >= static_cast<std::size_t>(this->_manager.config().stashMax) ? ", the oldest one dropped" : "")
                    + "), " + this->_manager.config().keys.at("stashes") + ": the list, " + this->_manager.config().keys.at("unstash") + ": the last one back");
            }
        }
    } else if (action == "agents") {
        this->openAgents_();
    } else if (action == "stashes") {
        std::map<std::string, std::string> names; // each stashed prompt told by the name of its session
        for (const cluster::Snapshot& s: this->_manager.list(true))
            names[s.spec.id] = s.spec.name;
        this->_stash.open(this->_active, this->_manager.config().stashMax, names);
        this->_mode = Mode::Stash;
    } else if (action == "unstash") {
        const std::optional<cluster::Draft> text = this->_manager.stashPop(this->_active);
        if (!text) {
            this->status_("the stash is empty");
        } else {
            if (!cluster::trim(this->_editor.text()).empty()) this->_manager.stashPush(this->_editor.draft()); // swapped, not lost
            this->_editor.load(*text);
        }
    } else if (action == "history") {
        this->_filter.clear();
        this->_selected = 0;
        this->_historyAll = false; // the prompts of this session first (Tab: every session)
        this->historyFilter_();
        this->_mode = Mode::History;
    } else if (action == "paste") {
        this->paste_();
    } else if (action == "cut") {
        const std::string text = this->_editor.expand(this->_editor.cut());
        if (!text.empty()) (void)this->copy_(text);
    } else if (action == "interrupt") {
        // cluster::interrupt_step: a voice prompt dropped (once, never twice in a row), else a selection copied, a prompt cleared
        // (the turn goes on), an answer read stopped, the turn stopped, else twice quits
        const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(this->_active);
        const bool working = snap && (snap->state == cluster::State::Working || snap->state == cluster::State::Waiting);
        const std::string key = this->_manager.config().keys.at("interrupt");
        const cluster::InterruptState state{this->_app.voice->waiting(), !this->_editor.selected().empty(), !this->_editor.text().empty(),
            this->_app.voice->speaking(), working};
        switch (cluster::interrupt_step(state, this->_interrupt, cluster::now_ms())) {
            case cluster::InterruptStep::DropVoice:
                this->_app.voice->cancel();
                this->status_(working ? "voice prompts dropped (" + key + " again: stop the turn)" : std::string("voice prompts dropped"));
                break;
            case cluster::InterruptStep::Copy:
                (void)this->copy_(this->_editor.expand(this->_editor.selected()));
                this->status_("copied");
                break;
            case cluster::InterruptStep::Clear:
                this->_editor.clear();
                this->historyReset_();
                if (working) this->status_("prompt cleared (" + key + " again: stop the turn)");
                break;
            case cluster::InterruptStep::StopReading: // an answer read after its turn: stopped like a running one
                this->_app.voice->mute();
                this->status_("reading stopped");
                break;
            case cluster::InterruptStep::StopTurn:
                this->run_({"interrupt", "", "", "", false}, "");
                break;
            case cluster::InterruptStep::AskQuit: // like Claude Code
                this->status_(key + " again to quit");
                break;
            case cluster::InterruptStep::Quit:
                this->_screen.Exit();
                break;
        }
    } else if (action == "mode_cycle") {
        const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(this->_active);
        if (snap) this->run_({"mode:" + cluster::next_mode(snap->spec.mode), "", "", "", false}, "");
    } else if (action == "help") {
        this->status_(cluster::help_text(this->_manager.config()));
    } else if (action == "search") {
        this->_search.clear();
        this->_matches.clear();
        this->_hit = 0;
        this->_mode = Mode::Search;
    } else if (action == "edit") {
        this->externalEdit_();
    } else if (action == "always") {
        this->run_({"always", "", "", "", false}, "");
    } else if (action == "restore") {
        this->openRestore_();
    } else if (action == "prefix") {
        this->_prefixUntil = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count() + 2000;
        this->status_(this->_manager.config().keys.at("prefix") + ": ← → ↑ ↓ to change of session, PageUp / PageDown / Home / End: a page / the first / the last");
    } else if (action == "palette") {
        this->_filter.clear();
        this->_selected = 0;
        this->filter_();
        this->_paletteShift = 0;
        this->_mode = Mode::Palette;
    } else if (action.starts_with("session_")) {
        this->sessionMove_(action);
    } else if (action == "next_session") {
        this->move_(1);
    } else if (action == "prev_session") {
        this->move_(-1);
    } else if (action == "global") {
        this->_active = GLOBAL_ID;
    } else if (action == "question") {
        this->askToggle_();
    } else if (action == "new_session") {
        this->newSessionForm_();
    } else if (action == "close_session") {
        this->run_({"close_session", "", "", "", false}, "");
    } else if (action == "allow" || action == "deny" || action == "interrupt" || action == "mute") {
        this->run_({action, "", "", "", false}, "");
    } else if (action == "graph") {
        this->openGraph_(false);
    } else if (action == "vision") {
        this->run_({"vision", "", "", "", false}, "");
    } else if (action == "helper") {
        this->openHelper_("");
    } else if (action == "improve") {
        this->improveStart_("");
    } else if (action == "stats") {
        this->run_({"stats", "", "", "", false}, "");
    } else if (action == "push_to_talk") {
        this->run_({"voice_toggle", "", "", "", false}, "");
    } else if (action == "grid_open") { // the session of the focused cell: opened in the list
        if (this->_manager.ui("layout", this->_manager.config().layout) != "grid") return false; // else Shift+Enter stays a new line
        this->_manager.setUi("layout", "list");
        this->status_("opened in the list: " + this->_active);
    } else if (action == "layout") {
        const std::string layout = this->_manager.ui("layout", this->_manager.config().layout);
        // list -> grid -> graph -> hub -> tree -> list (the last three are views of their own, closed back on the list); a stored tabs: the list here
        if (layout == "grid") {
            this->_manager.setUi("layout", "list");
            this->openGraph_(false);
        } else {
            this->_manager.setUi("layout", layout == "list" ? "grid" : "list");
        }
    } else if (action == "settings") {
        this->openSettings_();
    } else if (action == "quit") {
        this->quit_();
    } else if (action == "transcript_top" || action == "transcript_bottom") {
        this->scrollEdge_(action == "transcript_top");
    } else {
        return false;
    }
    return true;
}
