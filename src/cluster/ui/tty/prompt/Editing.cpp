/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Editing.cpp

File Description:
##  Terminal front-end: the editing of the prompt and of the fields, the history, the external editor
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/app/TtyUi.hpp"

bool cluster::tty_ui::TtyUi::historyStep_(const int delta)
{
    // +1 older, -1 newer, never looped; the text left (changed or not) is kept for when it comes back; the prompts
    // of the session shown only (Ctrl+R: every session), from the newest again when it changed
    if (this->_historySession != this->_active) {
        this->_historyAt = -1;
        this->_historyEdits.clear();
    }
    if (this->_historyAt == -1 && delta > 0) {
        this->_historyList = this->_manager.drafts(500, this->_active);
        this->_historySession = this->_active;
    }
    const int to = this->_historyAt + delta;
    if (to < -1 || to >= static_cast<int>(this->_historyList.size())) return false;
    // each prompt with its own blocks: the images and pastes of the others are never its chips (nor sent with it)
    this->_historyEdits[this->_historyAt] = this->_editor.draft();
    this->_historyAt = to;
    const auto edited = this->_historyEdits.find(to);
    this->_editor.load(edited != this->_historyEdits.end() ? edited->second : this->_historyList[static_cast<std::size_t>(to)]);
    this->status_(to == -1 ? "back to the prompt being written" : "history " + std::to_string(to + 1) + "/" + std::to_string(this->_historyList.size()) + " (↓ newer)");
    return true;
}

bool cluster::tty_ui::TtyUi::visualStep_(const int dy, const bool select)
{
    // Up / Down: the cursor to the row above / below as the prompt is wrapped on the screen, the column kept; false: not
    // possible (first / last row: the history takes it, or the rows of the last frame do not match the text)
    if (!this->rowsKnown_()) return false;
    const std::optional<std::size_t> to = cluster::visual_move(this->_editor, this->_visualRows, dy, this->_visualGoal);
    if (!to) return false;
    this->_editor.place(*to, select);
    return true;
}

void cluster::tty_ui::TtyUi::historyReset_(void)
{
    // a prompt sent: the browsing and its changes are forgotten
    this->_historyAt = -1;
    this->_historyEdits.clear();
    this->_historyList.clear();
}

void cluster::tty_ui::TtyUi::vimSync_(void)
{
    // [ui] vim of the config, or /vim (kept in the state)
    const bool on = this->_manager.ui("vim", this->_manager.config().vim ? "true" : "false") == "true";
    this->_editor.setVim(on);
    this->_editor.setPasteLimits(this->_manager.config().pasteLines, this->_manager.config().pasteChars);
}

void cluster::tty_ui::TtyUi::draftKeep_(const bool now)
{
    // the prompt not sent yet: saved a moment after its last change (and at the quit), so a quit or a crash never loses it; a save still in the queue of the
    // worker at the quit never ran (the queue is dropped by its stop): not saved yet whatever _draftSaved says
    const std::string text = this->_editor.text();
    if (text == this->_draftSaved && !(now && this->_draftQueued > 0)) return;
    if (!now && text != this->_draftSeen) {
        this->_draftSeen = text;
        this->_draftAt = now_ms_();
        return;
    }
    if (!now && now_ms_() - this->_draftAt < 700) return;
    this->_draftSaved = text;
    if (now) {
        this->_manager.draftSave(this->draftKey_(), this->_editor.draft());
        return;
    }
    ++this->_draftQueued;
    this->_worker.push([this, key = this->draftKey_(), draft = this->_editor.draft()]() { // a big paste in it: never the screen waiting
        this->_manager.draftSave(key, draft);
        --this->_draftQueued;
    });
}

void cluster::tty_ui::TtyUi::externalEdit_(void)
{
    // the prompt in $VISUAL / $EDITOR (the interface comes back after)
    if (const std::string why = this->programRefused_(); !why.empty()) {
        this->status_(why, true);
        return;
    }
    const std::filesystem::path path = cluster::data_dir() / "prompt-edit.md";
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    std::ofstream(path) << this->_editor.plain(); // the pasted texts in full
    std::vector<std::string> command = this->editorCommand_();
    command.push_back(path.string());
    this->_screen.WithRestoredIO([&]() {
        utils::encapsulation::Process process;
        try {
            (void)process.spawn(command[0], std::vector<std::string>(command.begin() + 1, command.end()));
            (void)process.wait();
        } catch (const utils::exception::IException& e) {
            std::cerr << e.info() << std::endl;
        }
    })();
    this->terminalModes_();
    std::ifstream in(path);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
    this->_editor.setText(this->_editor.collapse(text)); // a pasted text left unchanged: its block again
}

void cluster::tty_ui::TtyUi::editFile_(const std::string& path)
{
    // a file opened in the editor of the terminal ([ui] editor), the screen given back after it (a script, a log of a shell)
    if (path.empty()) return;
    if (const std::string why = this->programRefused_(); !why.empty()) {
        this->status_(why, true);
        return;
    }
    std::vector<std::string> command = this->editorCommand_();
    command.push_back(path);
    this->editorRun_(command);
}

void cluster::tty_ui::TtyUi::editorRun_(const std::vector<std::string>& command)
{
    // the screen given to the editor, taken back after it
    if (command.empty()) return;
    this->_screen.WithRestoredIO([&]() {
        utils::encapsulation::Process process;
        try {
            (void)process.spawn(command[0], std::vector<std::string>(command.begin() + 1, command.end()));
            (void)process.wait();
        } catch (const utils::exception::IException& e) {
            std::cerr << e.info() << std::endl;
        }
    })();
    this->terminalModes_();
}

std::vector<std::string> cluster::tty_ui::TtyUi::editorCommand_(void) const
{
    // [ui] editor, else the first installed: nvim, vim, vi, $VISUAL, $EDITOR, emacs -nw, nano
    const std::string& chosen = this->_manager.config().editor;
    if (!cluster::trim(chosen).empty()) return cluster::split(cluster::trim(chosen), ' ');
    const std::string& main = this->_manager.config().user.editor; // the main editor of the user ([user])
    if (!cluster::trim(main).empty() && cluster::has_command(cluster::split(cluster::trim(main), ' ')[0])) return cluster::split(cluster::trim(main), ' ');
    for (const char* name: {"nvim", "vim", "vi"})
        if (cluster::has_command(name)) return {name};
    for (const char* variable: {"VISUAL", "EDITOR"}) {
        const char* value = std::getenv(variable);
        if (value && *value) return cluster::split(value, ' ');
    }
    if (cluster::has_command("emacs")) return {"emacs", "-nw"};
    return {"nano"};
}

void cluster::tty_ui::TtyUi::historyFilter_(void)
{
    const std::string wanted = cluster::lower(this->_filter);
    this->_historyItems.clear();
    for (const std::string& text: this->_manager.history(500, this->_historyAll ? "" : this->_active))
        if (wanted.empty() || cluster::lower(text).find(wanted) != std::string::npos) this->_historyItems.push_back(text);
    this->_selected = std::clamp(this->_selected, 0, std::max(0, static_cast<int>(this->_historyItems.size()) - 1));
}

cluster::LineEditor& cluster::tty_ui::TtyUi::field_(const std::string& value) const
{
    // the editor of a string field: kept while it is the same field and nobody else changed it, else loaded with it (the cursor at its end)
    if (this->_fieldOf != &value || this->_field.text() != value) {
        this->_field.set(value);
        this->_fieldOf = &value;
    }
    return this->_field;
}

bool cluster::tty_ui::TtyUi::fieldKey_(std::string& value, const ftxui::Event& event)
{
    // an editing key on a string field (cursor, words, kill ring, undo, selection, clipboard, characters): true when it was one
    cluster::LineEditor& editor = this->field_(value);
    if (!editor.key(event)) return false;
    value = editor.text();
    return true;
}

ftxui::Element cluster::tty_ui::TtyUi::lineView_(cluster::LineEditor& editor, const int width, const int rows, const bool focused) const
{
    // drawn in the frame (the cursor is a cell, never the one of the terminal); focused: the mouse can place the cursor in it
    if (focused) this->_fieldsDrawn.push_back(&editor);
    return editor.render(width, rows, this->lineColors_(), focused);
}

std::string cluster::tty_ui::TtyUi::fieldHint_(const int width) const
{
    // the hint of an empty field of a question: whole segments only, the ones fitting its room (never one cut by the keys beside it);
    // no picture in the chat (a small model reading no file)
    struct Segment {
        std::string text;
        int rank; // kept first: the lowest
    };
    std::vector<Segment> segments = {{"@ file", 2}, {"/ skill", 3}, {"::session", 4}, {"Ctrl+V picture", 0}, {"Alt+Enter new line", 1}};
    if (this->_askEdit == "chat") { // its /words are its own commands
        segments[1].text = "/ command";
        std::erase_if(segments, [](const Segment& s) {return s.rank == 0;});
    }
    std::vector<std::size_t> order(segments.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::sort(order.begin(), order.end(), [&segments](const std::size_t a, const std::size_t b) {return segments[a].rank < segments[b].rank;});
    std::vector<bool> kept(segments.size(), false);
    int used = 0;
    for (const std::size_t i: order) {
        const int cost = static_cast<int>(width_(segments[i].text)) + (used == 0 ? 1 : 3); // " " before the first, " · " before the next ones
        if (used + cost > width) continue;
        used += cost;
        kept[i] = true;
    }
    std::string out;
    for (std::size_t i = 0; i < segments.size(); ++i)
        if (kept[i]) out += (out.empty() ? " " : " · ") + segments[i].text;
    return out;
}

bool cluster::tty_ui::TtyUi::vimKey_(const ftxui::Event& event, const std::string& key)
{
    // vim: Esc of Insert -> Normal; in Normal / Visual the characters are commands, Enter sends, the other keys
    // (Ctrl / Alt / F) stay the shortcuts
    const cluster::VimMode vim = this->_editor.vim();
    if (vim == cluster::VimMode::Off) return false;
    if (vim == cluster::VimMode::Insert) return event == ftxui::Event::Escape && !this->_editor.completing() && this->_editor.vimKey("Escape");
    if (event == ftxui::Event::Escape) return this->_editor.vimKey("Escape"); // false: nothing waiting, Esc of the prompt
    if (event == ftxui::Event::Return) {
        (void)this->_editor.vimKey("Escape");
        this->submit_();
        return true;
    }
    // k / j (or the arrows) on the first / last line: the history, like the plain prompt
    const bool up = key == "ArrowUp" || (key == "k" && this->_editor.vimPending().empty());
    const bool down = key == "ArrowDown" || (key == "j" && this->_editor.vimPending().empty());
    if (vim == cluster::VimMode::Normal && (up || down) && this->visualStep_(up ? -1 : 1, false)) return true;
    if (vim == cluster::VimMode::Normal && ((up && this->onFirstRow_() && this->historyStep_(1)) || (down && this->onLastRow_() && this->historyStep_(-1))))
        return true;
    static const std::map<std::string, std::string> keys = {{"ArrowLeft", "h"}, {"ArrowRight", "l"}, {"ArrowUp", "k"}, {"ArrowDown", "j"},
        {"Backspace", "h"}, {"Home", "0"}, {"End", "$"}, {"Delete", "x"}};
    if (key == "Ctrl+R") return this->_editor.vimKey("Ctrl+R");
    if (keys.contains(key)) return this->_editor.vimKey(keys.at(key));
    if (event.is_character() && key.find('+') == std::string::npos) return this->_editor.vimKey(event.character());
    if (event.is_character() && key == "+") return this->_editor.vimKey("+");
    return false;
}
