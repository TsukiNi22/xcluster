/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Paste.cpp

File Description:
##  Terminal front-end: what is pasted, in the prompt or a field
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/app/TtyUi.hpp"

void cluster::tty_ui::TtyUi::paste_(void)
{
    // clipboard: read in the worker (a big image, a big text: the popup of a long operation, the screen goes on); an image is saved and put
    // as [Image #N], else its text is inserted. The terminal page: never the clipboard of the computer (a password just copied), the page pastes its own
    if (this->_webTty) {
        this->status_(WEB_PASTE);
        return;
    }
    // where it goes: the field of a question (its pictures stored with the session asking), else the prompt of the session shown; the chat of a
    // question: a small model reading no file, text only
    const bool field = !this->_askEdit.empty();
    const std::string session = field ? this->_askEditSession : this->_active;
    const std::string key = this->_askEditKey;
    const bool textOnly = this->_askEdit == "chat";
    ++this->_attaching; // a prompt sent meanwhile waits for it (attached_)
    this->_worker.push([this, session, key, textOnly]() {
        const std::function<bool(void)> import = [this, &session, &key, textOnly]() {
            cluster::Busy busy(this->_manager, "Importing from the clipboard", session);
            const cluster::Config& config = this->_manager.config();
            cluster::busy_step("Reading the clipboard");
            const std::size_t cap = static_cast<std::size_t>(std::max(1, config.attach.maxMb)) * 1024U * 1024U;
            const cluster::Clipboard clip = cluster::clipboard_read(cap, PASTE_MAX, [](const std::string& what, const std::size_t size) {
                if (size == 0) cluster::busy_step("Reading " + what + " of the clipboard");
                else cluster::busy_update("Reading " + what + " of the clipboard: " + cluster::size_text(size));
            });
            std::string text = clip.text;
            std::string note = clip.why;
            std::vector<cluster::Attachment> items;
            // stored with the attachments of the session (caps, EXIF, purge): the same model as the window and the page
            const std::function<void(const std::function<cluster::Attachment(void)>&)> attach = [&items, &note](const std::function<cluster::Attachment(void)>& make) {
                try {
                    items.push_back(make());
                } catch (const utils::exception::IException& e) {
                    note = std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info());
                }
            };
            if (!clip.picture.empty() && textOnly)
                note = "this chat takes text only: the picture is not attached (Other, a note and Alt+R take it)";
            else if (!clip.picture.empty())
                attach([&config, &session, &clip]() {return cluster::attach_store(config, session, "clipboard", clip.picture);});
            for (const std::string& file: clip.files) {
                if (textOnly) text += (text.empty() ? "" : "\n") + file;
                else attach([&config, &session, &file]() {return cluster::attach_file(config, session, file);});
            }
            const bool done = !items.empty() || !text.empty();
            if (!done && note.empty()) note = "nothing to paste";
            busy.end(done, done ? std::string("imported") : note);
            this->_screen.Post([this, items, text, note, key]() {
                if (key != this->_askEditKey) { // the popup opened, moved or closed meanwhile: never pasted elsewhere
                    this->status_("the field changed while the clipboard was read: nothing pasted", true);
                    return;
                }
                for (const cluster::Attachment& item: items) {
                    if (!item.image) this->_editor.insert("@" + item.path + " ");
                    else if (!this->_editor.addImage(item.path)) this->status_("the same image: one more reference to it (sent once)");
                }
                if (!text.empty()) this->_editor.paste(text);
                if (!note.empty()) this->status_(note, true);
                this->askFieldPush_(); // the answer on Other being typed: its path in it
            });
            return done;
        };
        const bool ok = import();
        this->_screen.Post([this, ok]() {this->attached_(ok);});
    });
}

void cluster::tty_ui::TtyUi::attached_(const bool ok)
{
    // a clipboard import over: a prompt waiting for it goes now, with it; failed: kept, not sent
    this->_attaching = std::max(0, this->_attaching - 1);
    if (this->_attaching > 0 || !this->_sendWaiting) return;
    this->_sendWaiting = false;
    if (ok) this->submit_();
    else this->status_("not sent: the attachment failed (the prompt kept)", true);
}

/* events */
bool cluster::tty_ui::TtyUi::pasteTyped_(void) const
{
    // a text field open: what is pasted is typed in it
    switch (this->_mode) {
        case Mode::Palette:
        case Mode::Prompt:
        case Mode::Search:
        case Mode::History:
        case Mode::Profile:
        case Mode::Question:
            return true;
        case Mode::Settings:
            return this->_finding || this->_editing || !this->_svcAskName.empty();
        case Mode::Form: {
            if (this->_formFocus >= this->_form.size()) return false;
            const std::string& type = this->_form[this->_formFocus].type;
            return type == "text" || type == "number" || type == "date";
        }
        case Mode::Plugins:
            return this->_plugAdd || (this->plugOpened_().is_null() && !this->_plugTree); // the list of the sources: what is dropped on it is a source
        default:
            return false;
    }
}

bool cluster::tty_ui::TtyUi::popupOver_(void) const
{
    // a popup of keys over whatever is open: the core lost, an update offered, a failure to answer (shown after a progress popup)
    if (this->_manager.link().lost || this->upgradeShown_()) return true;
    if (this->_manager.failures().empty()) return false;
    const std::optional<cluster::Progress> running = this->_manager.progress();
    return !running || running->id == this->_progressHidden;
}

void cluster::tty_ui::TtyUi::fieldPaste_(std::string& value, const std::string& text)
{
    cluster::LineEditor& editor = this->field_(value);
    editor.insert(text);
    value = editor.text();
}

void cluster::tty_ui::TtyUi::pasted_(std::string text)
{
    // a paste whole, in what is open. A popup of keys, over it or open itself: never its keys (a letter of the text would allow a device, ban it, quit, retry, start
    // again without the sessions...), nothing done behind it either
    if (this->popupOver_() || (this->_mode != Mode::Normal && !this->pasteTyped_())) {
        this->pasteRefused_();
        return;
    }
    if (this->_mode == Mode::Normal) {
        if (this->_active == TASKS_ID) { // no prompt here: never in the one of the next session, unseen
            this->pasteRefused_();
            return;
        }
        this->vimSync_();
        this->_editor.paste(text);
        return;
    }
    std::optional<cluster::Ask> ask;
    if (this->_mode == Mode::Question) {
        ask = this->askNow_();
        if (!ask) return;
        if (ask->review || (ask->menu && !this->_askChat)) { // its answers are recorded, the menu of the categories: no text to take
            this->pasteRefused_();
            return;
        }
        // a paste is a typed answer (Other) or the chat: in its field, the editor of the prompt (a long text: a block, its text whole in the answer)
        const int options = static_cast<int>(ask->questions[ask->index]["options"].size());
        if (!this->_askChat && ask->cursor != options) this->_manager.asking().choose(options);
        this->askFieldSync_();
        if (this->_askEdit.empty()) {
            this->pasteRefused_();
            return;
        }
        this->_editor.paste(text);
        this->askFieldPush_();
        return;
    }
    // the other inputs: one line, at once in the field and its filter run once (never character by character: a frame only after all of them, the filter of a
    // palette or of a transcript run for each); one request to the core
    if (text.size() > PASTE_FIELD_MAX) {
        text = cluster::head_utf8(text, PASTE_FIELD_MAX);
        this->status_("pasted text cut to " + std::to_string(PASTE_FIELD_MAX) + " characters", false);
    }
    text = pasted_field_(text, false);
    switch (this->_mode) {
        case Mode::Palette:
            this->fieldPaste_(this->_filter, text);
            this->_selected = 0;
            this->_paletteShift = 0;
            this->filter_();
            break;
        case Mode::Prompt:
            if (this->_password) this->_prompt += text; // blind: as typed
            else this->fieldPaste_(this->_prompt, text);
            break;
        case Mode::Search:
            this->fieldPaste_(this->_search, text);
            this->searchUpdate_();
            break;
        case Mode::History:
            this->fieldPaste_(this->_filter, text);
            this->_selected = 0;
            this->historyFilter_();
            break;
        case Mode::Profile:
            this->fieldPaste_(this->_answer, text);
            break;
        case Mode::Settings:
            if (this->_finding) {
                this->fieldPaste_(this->_find, text);
                this->_hits = cluster::settings_search(this->_pages, this->_find);
                this->_findHit = 0;
            } else if (this->_editing) {
                this->fieldPaste_(this->_edit, text);
                this->_suggest = 0;
                this->_suggestOpen = false;
            } else {
                this->_svcAskInput.insert(text);
            }
            break;
        case Mode::Form: {
            FormField& field = this->_form[this->_formFocus];
            if (field.type == "number") std::erase_if(text, [](const char c) {return std::string("0123456789.-+eE").find(c) == std::string::npos;}); // digits only, as typed
            this->fieldPaste_(field.value, text);
            break;
        }
        case Mode::Plugins:
            if (!this->_plugAdd) { // on the list of the sources: a file or a folder dropped on the terminal, a link
                this->_plugAdd = true;
                this->_plugInput.clear();
            }
            this->_plugInput.insert(text);
            this->_plugHints.clear();
            break;
        default:
            break;
    }
}

void cluster::tty_ui::TtyUi::pasteEnd_(void)
{
    std::string text = cluster::clean_utf8(std::move(*this->_pasting)); // binary (an image pasted as text): never broken UTF-8
    const bool cut = this->_pasteTold >= PASTE_MAX;
    this->_pasting.reset();
    if (this->_pasteBusy != 0) this->_manager.progressEnd(this->_pasteBusy, true, "imported (" + cluster::size_text(text.size()) + ")", false);
    this->_pasteBusy = 0;
    if (cut) this->status_("pasted text cut at " + cluster::size_text(PASTE_MAX), true);
    this->pasted_(std::move(text));
}

void cluster::tty_ui::TtyUi::pasteShow_(void)
{
    // FTXUI draws once its events are read: never while a big paste comes faster than they are (the screen frozen, this popup never seen). Its popup written
    // here, over the screen, where it is drawn; the next frame draws everything again
    const std::int64_t now = now_ms_();
    if (now - this->_pasteShown < 150) return;
    const std::optional<cluster::Progress> running = this->_manager.progress();
    if (!running || running->id != this->_pasteBusy || running->id == this->_progressHidden) return;
    this->_pasteShown = now;
    ftxui::Element box = this->progressBox_(*running);
    const int width = std::min(88, this->_screen.dimx());
    ftxui::Screen mini = ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fit(box));
    ftxui::Render(mini, box);
    const int left = (this->_screen.dimx() - width) / 2 + 1;
    const int top = std::max(1, (this->_screen.dimy() - mini.dimy()) / 2 + 1);
    const std::string rows = mini.ToString();
    std::string out = "\x1b" "7"; // xstyle: ignore LU-ANSI (the cursor of the frame kept)
    int row = 0;
    for (std::size_t at = 0; at <= rows.size();) {
        const std::size_t end = std::min(rows.find("\r\n", at), rows.size());
        out += "\x1b[" + std::to_string(top + row++) + ";" + std::to_string(left) + "H" + rows.substr(at, end - at); // xstyle: ignore LU-ANSI (the place of the popup)
        at = end + 2;
    }
    std::cout << out << "\x1b" "8" << std::flush; // xstyle: ignore LU-ANSI (the cursor of the frame back)
}

bool cluster::tty_ui::TtyUi::pasteEvent_(const ftxui::Event& event)
{
    // terminal paste (bracketed): one piece in the prompt, Enter of the text is not a send. First of all: its letters are never the keys of a
    // popup over the screen (an update offered, the core lost: q quits), and nothing else is looked at for each of its characters (a terminal
    // gives it character by character: a big one takes seconds, not minutes); a big one: its popup, its size
    if (!this->_pasting) {
        if (event.input() != "\x1b[200~") return false; // xstyle: ignore LU-ANSI (read, not written)
        this->_pasting = std::string();
        this->_pasteTold = 0;
        this->_pasteAt = now_ms_();
        return true;
    }
    if (event == ftxui::Event::Custom) { // the screen goes on; its end never came (a terminal gone wrong): the keys are keys again
        if (now_ms_() - this->_pasteAt >= PASTE_LOST_MS) this->pasteEnd_();
        return false;
    }
    if (event.is_mouse()) return false;
    if (event.input() == "\x1b[201~") { // xstyle: ignore LU-ANSI (read, not written)
        this->pasteEnd_();
        return true;
    }
    this->_pasteAt = now_ms_();
    if (this->_pasting->size() >= PASTE_MAX) { // the rest dropped (told at its end)
        this->_pasteTold = PASTE_MAX;
        return true;
    }
    *this->_pasting += event.input() == "\r" ? std::string("\n") : event.input();
    if (this->_pasting->size() >= this->_pasteTold + PASTE_TOLD) {
        this->_pasteTold = this->_pasting->size();
        if (this->_pasteBusy == 0) this->_pasteBusy = this->_manager.progressBegin("Importing the pasted text", this->_active);
        this->_manager.progressStep(this->_pasteBusy, cluster::size_text(this->_pasteTold) + " so far");
        this->pasteShow_();
    }
    return true;
}
