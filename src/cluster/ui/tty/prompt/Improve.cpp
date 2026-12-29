/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Improve.cpp

File Description:
##  Terminal front-end: the improve popup and the helper chat
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"
#include "cluster/base/Field.hpp"

void cluster::tty_ui::TtyUi::openHelper_(const std::string& question)
{
    this->_mode = Mode::Helper;
    this->_helperScroll = 0;
    if (!question.empty()) this->askHelper_(question);
}

// ---------- improve the prompt: rewritten by the helper model, never sent ----------
void cluster::tty_ui::TtyUi::openImprove_(const std::string& text, const bool translate)
{
    // asked in the worker (a replica: the core); the field untouched until "use it"
    if (cluster::trim(text).empty()) {
        this->status_("nothing to improve: the field is empty", true);
        return;
    }
    const std::string session = this->_active;
    this->_improveSent = text;
    this->_improveId.clear();
    this->_improveError.clear();
    this->_improveTranslate = translate;
    this->_improveWaiting = false;
    this->_improveScroll = 0;
    this->_mode = Mode::Improve;
    this->_worker.push([this, text, session, translate]() {
        std::string id;
        std::string why;
        try {
            id = this->_manager.improver().start(text, session, translate);
        } catch (const utils::exception::IException& e) {
            why = e.info();
        }
        this->post_([this, id, why, text]() {
            if (text != this->_improveSent) return; // another one asked since
            this->_improveId = id;
            this->_improveError = why;
            this->_screen.PostEvent(ftxui::Event::Custom);
        });
    });
}

// the shortcut, the palette, /improve: of the text given, else of the field
void cluster::tty_ui::TtyUi::improveStart_(const std::string& given)
{
    std::string text = cluster::trim(given);
    if (text == "revert") {
        this->improveRevert_();
        return;
    }
    if (text == "show" && !this->_improveSent.empty()) {
        this->_mode = Mode::Improve;
        return;
    }
    bool translate = false;
    if (text == "en" || text.starts_with("en ")) {
        translate = true;
        text = cluster::trim(text.substr(2));
    }
    if (text.empty()) text = this->_editor.text();
    else this->_editor.setText(text);
    this->_improveOriginal = text;
    this->_improveSession = this->_active;
    this->openImprove_(text, translate);
}

void cluster::tty_ui::TtyUi::improveRevert_(void)
{
    if (this->_improveOriginal.empty() || this->_improveSession != this->_active) {
        this->status_("no rewritten prompt to give back here", true);
        return;
    }
    this->_editor.setText(this->_improveOriginal);
    this->_improveOriginal.clear();
    this->_mode = Mode::Normal;
    this->status_("your prompt is back");
}

// its doubt asked in a question popup: the panel steps aside for it, and comes back with the rewrite
void cluster::tty_ui::TtyUi::improveTick_(void)
{
    if (this->_improveId.empty() || (this->_mode != Mode::Improve && !this->_improveWaiting)) return;
    const std::string state = this->_manager.improver().json(this->_improveId).value("state", std::string());
    if (state == "asking" && this->_mode == Mode::Improve) {
        this->_improveWaiting = true;
        this->_mode = Mode::Normal;
        this->status_("a doubt about your prompt: answer the question (the rewrite comes after)");
    } else if (this->_improveWaiting && (state == "done" || state == "failed") && this->_mode == Mode::Normal) {
        this->_improveWaiting = false;
        this->_mode = Mode::Improve;
    }
}

bool cluster::tty_ui::TtyUi::improveKey_(const ftxui::Event& event)
{
    const std::string key = key_name_(event);
    const cluster::Json job = this->_improveId.empty() ? cluster::Json() : this->_manager.improver().json(this->_improveId);
    const std::string state = job.is_object() ? job.value("state", std::string()) : this->_improveError.empty() ? "working" : "failed";
    if (event == ftxui::Event::Escape) { // the field as it is: nothing replaced
        this->_mode = Mode::Normal;
        return true;
    }
    if (event == ftxui::Event::ArrowUp || event == ftxui::Event::PageUp) {
        this->_improveScroll = std::max(0, this->_improveScroll - (event == ftxui::Event::PageUp ? 10 : 1));
        return true;
    }
    if (event == ftxui::Event::ArrowDown || event == ftxui::Event::PageDown) {
        this->_improveScroll += event == ftxui::Event::PageDown ? 10 : 1;
        return true;
    }
    if (state != "done" && state != "failed") return true;
    const std::string after = job.is_object() ? job.value("after", std::string()) : std::string();
    if (state == "done" && (event == ftxui::Event::Return || key == "m" || key == "M")) {
        if (this->_improveSession != this->_active) {
            this->status_("this rewrite is of another session's prompt: go back to it", true);
            return true;
        }
        this->_editor.setText(after); // one step of undo: Ctrl+Z gives the former back
        if (key == "m" || key == "M") {
            this->openImprove_(after, this->_improveTranslate); // further, from this version
        } else {
            this->_mode = Mode::Normal;
            this->status_("prompt replaced, not sent · Ctrl+Z or /improve revert: yours back");
        }
        return true;
    }
    if (key == "r" || key == "R") this->openImprove_(this->_improveSent, this->_improveTranslate);
    else if (key == "t" || key == "T") this->openImprove_(this->_improveSent, !this->_improveTranslate);
    return true;
}

ftxui::Element cluster::tty_ui::TtyUi::improveView_(const int width, const int height)
{
    const cluster::Json job = this->_improveId.empty() ? cluster::Json() : this->_manager.improver().json(this->_improveId);
    const std::string state = job.is_object() ? job.value("state", std::string()) : this->_improveError.empty() ? "working" : "failed";
    // before / after side by side when the panel is wide enough, else one above the other
    const bool sides = width >= 80;
    const int column = sides ? (width - 5) / 2 : std::max(10, width - 4);
    const std::function<std::vector<std::string>(const std::string&)> wrapped = [&](const std::string& text) {
        std::vector<std::string> out;
        std::istringstream lines(this->_editor.shown(cluster::paste_reveal(text)));
        for (std::string line; std::getline(lines, line);)
            for (std::string& part: wrap_(line, static_cast<std::size_t>(column)))
                out.push_back(std::move(part));
        return out;
    };
    std::string title = "rewritten";
    std::vector<std::string> rewritten;
    ftxui::Color ink = this->_theme.text;
    std::string keys = " Esc: keep yours";
    if (state == "done") {
        title += job.value("translate", false) ? " (in English)" : "";
        rewritten = wrapped(job.value("after", std::string()));
        keys = " Enter: use it · M: use it and improve further · R: again · T: " + std::string(this->_improveTranslate ? "keep the language" : "in English") + " · Esc: keep yours";
    } else if (state == "failed") {
        title = "not rewritten";
        ink = this->_theme.error;
        rewritten = wrapped(job.is_object() ? job.value("note", std::string()) : this->_improveError);
        keys = " R: again · Esc: keep yours";
    } else {
        ink = this->_theme.accent;
        rewritten = wrapped("rewriting… (nothing is sent)");
    }
    const std::vector<std::string> yours = wrapped(this->_improveSent);
    ftxui::Elements rows;
    if (sides) {
        const std::function<ftxui::Element(ftxui::Element, ftxui::Element)> pair = [&](ftxui::Element left, ftxui::Element right) {
            return ftxui::hbox({ftxui::text(" "), std::move(left) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, column),
                ftxui::text(" │ ") | ftxui::color(this->_theme.border), std::move(right) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, column)});
        };
        rows.push_back(pair(ftxui::text("yours") | ftxui::bold | ftxui::color(this->_theme.muted), ftxui::text(title) | ftxui::bold | ftxui::color(this->_theme.accent)));
        for (std::size_t i = 0; i < std::max(yours.size(), rewritten.size()); ++i)
            rows.push_back(pair(ftxui::text(i < yours.size() ? yours[i] : std::string()) | ftxui::color(this->_theme.muted),
                ftxui::text(i < rewritten.size() ? rewritten[i] : std::string()) | ftxui::color(ink)));
    } else {
        rows.push_back(ftxui::text(" yours") | ftxui::bold | ftxui::color(this->_theme.muted));
        for (const std::string& line: yours)
            rows.push_back(ftxui::text("  " + line) | ftxui::color(this->_theme.muted));
        rows.push_back(ftxui::text(""));
        rows.push_back(ftxui::text(" " + title) | ftxui::bold | ftxui::color(this->_theme.accent));
        for (const std::string& line: rewritten)
            rows.push_back(ftxui::text("  " + line) | ftxui::color(ink));
    }
    const int room = std::max(3, height - 10);
    const int total = static_cast<int>(rows.size());
    this->_improveScroll = std::clamp(this->_improveScroll, 0, std::max(0, total - room));
    ftxui::Elements area;
    for (int i = this->_improveScroll; i < total && i < this->_improveScroll + room; ++i)
        area.push_back(std::move(rows[static_cast<std::size_t>(i)]));
    const std::string cost = job.is_object() ? job.value("cost", std::string()) : std::string();
    return ftxui::vbox({ftxui::hbox({ftxui::text(" ✨ Improve the prompt") | ftxui::bold | ftxui::color(this->_theme.accent), ftxui::filler(),
        ftxui::text(cost.empty() ? std::string() : cost + " ") | ftxui::color(this->_theme.muted)}), ftxui::separatorLight() | ftxui::color(this->_theme.border),
        ftxui::vbox(std::move(area)), ftxui::separatorLight() | ftxui::color(this->_theme.border), ftxui::paragraph(keys) | ftxui::color(this->_theme.muted)});
}

void cluster::tty_ui::TtyUi::askHelper_(const std::string& text)
{
    // asked in the worker (a replica: the core): the panel stays, the answer comes with the state
    const std::string session = this->_active;
    this->_worker.push([this, text, session]() {
        const std::string why = this->_manager.helper().say(text, session);
        if (why.empty()) return;
        this->post_([this, why, text]() {
            this->status_("helper: " + why, true);
            if (this->_helperText.empty()) this->_helperText = text;
        });
    });
}

bool cluster::tty_ui::TtyUi::helperKey_(const ftxui::Event& event)
{
    const std::string key = key_name_(event);
    // Esc or Ctrl+C while it answers: the answer stopped, the window stays; its own key closes it, the answer going on
    if ((event == ftxui::Event::Escape || key == this->_manager.config().keys.at("interrupt")) && this->_manager.helper().json().value("busy", false)) {
        this->_worker.push([this]() {
            if (this->_manager.helper().stop()) this->post_([this]() {this->status_("helper: answer stopped");});
        });
        return true;
    }
    if (event == ftxui::Event::Escape || cluster::key_action(this->_manager.config(), key) == "helper") {
        this->_mode = Mode::Normal; // closed: the conversation kept, an answer coming goes on
        return true;
    }
    if (event == ftxui::Event::Return) {
        const std::string text = cluster::trim(this->_helperText);
        if (text.empty()) return true;
        this->_helperText.clear();
        this->_helperScroll = 0;
        this->askHelper_(text);
        return true;
    }
    if (event == ftxui::Event::Tab) { // the /command typed completed
        for (const auto &[command, what]: cluster::HELPER_COMMANDS)
            if (this->_helperText.size() > 1 && ("/" + command).starts_with(this->_helperText)) {
                this->_helperText = "/" + command + (command == "model" ? " " : "");
                break;
            }
        return true;
    }
    if (event == ftxui::Event::PageUp || event == ftxui::Event::ArrowUp) {
        this->_helperScroll += event == ftxui::Event::PageUp ? 10 : 1;
        return true;
    }
    if (event == ftxui::Event::PageDown || event == ftxui::Event::ArrowDown) {
        this->_helperScroll = std::max(0, this->_helperScroll - (event == ftxui::Event::PageDown ? 10 : 1));
        return true;
    }
    (void)this->fieldKey_(this->_helperText, event);
    return true;
}

ftxui::Element cluster::tty_ui::TtyUi::helperView_(const int width, const int height)
{
    const cluster::Json state = this->_manager.helper().json();
    const cluster::Json messages = cluster::json_field(state, "messages", cluster::Json::array());
    ftxui::Elements lines;
    for (const cluster::Json& m: messages) {
        const std::string role = m.value("role", std::string());
        const bool user = role == "user";
        const bool local = role == "xcluster"; // a command of the chat (/model, /help)
        const ftxui::Color ink = local ? this->_theme.muted : user ? this->_theme.text : this->_theme.accent;
        if (!lines.empty()) lines.push_back(ftxui::text(""));
        const std::string head = user ? " you › " : local ? " · " : " ✻ ";
        for (ftxui::Element& line: this->mdRows_(m.value("text", std::string()), width - 4, ftxui::color(ink), head, std::string(width_(head), ' ')))
            lines.push_back(std::move(line));
        if (const std::string cost = m.value("cost", std::string()); !cost.empty())
            lines.push_back(ftxui::text("   " + cost) | ftxui::color(this->_theme.muted) | ftxui::dim);
    }
    const bool busy = state.value("busy", false);
    if (busy) {
        // the text as far as written, drawn like an answer, then what it does now and for how long
        if (const std::string partial = state.value("partial", std::string()); !partial.empty()) {
            if (!lines.empty()) lines.push_back(ftxui::text(""));
            for (ftxui::Element& line: this->mdRows_(partial, width - 4, ftxui::color(this->_theme.accent), " ✻ ", "   "))
                lines.push_back(std::move(line));
        }
        // since: the wall clock of the core (now_ms_ is a clock of this process: always 0s)
        const std::int64_t seconds = std::max<std::int64_t>(0, (cluster::now_ms() - state.value("since", std::int64_t{0})) / 1000);
        const std::int64_t tokens = state.value("tokens", std::int64_t{0});
        lines.push_back(ftxui::text(""));
        lines.push_back(ftxui::text(" ✻ " + state.value("phase", std::string("thinking")) + "… " + std::to_string(seconds) + "s"
            + (tokens > 0 ? " · " + cluster::human_tokens(tokens) + " tokens" : "")) | ftxui::color(this->_theme.accent));
        this->_spinning = true;
    }
    if (lines.empty())
        lines.push_back(ftxui::text(" Ask about your sessions, xcluster or an idea: it reads everything, it changes nothing.") | ftxui::color(this->_theme.muted));
    const int room = std::max(3, height - 10);
    const int total = static_cast<int>(lines.size());
    if (this->_helperScroll > 0 && total > this->_helperLines) this->_helperScroll += total - this->_helperLines; // scrolled up: stays on what is read
    this->_helperLines = total;
    this->_helperScroll = std::clamp(this->_helperScroll, 0, std::max(0, total - room));
    const int last = total - this->_helperScroll;
    const int first = std::max(0, last - room);
    ftxui::Elements area;
    if (first > 0) area.push_back(ftxui::text(" ▲ " + std::to_string(first) + " line(s) above (PgUp, the wheel)") | ftxui::color(this->_theme.muted) | ftxui::dim);
    for (int k = first; k < last; ++k)
        area.push_back(lines[static_cast<std::size_t>(k)]);
    if (this->_helperScroll > 0) area.push_back(ftxui::text(" ▼ " + std::to_string(this->_helperScroll) + " newer line(s) (PgDn)") | ftxui::color(this->_theme.muted) | ftxui::dim);
    const std::string model = state.value("model", std::string());
    const std::string sum = state.value("total", std::string());
    ftxui::Elements all = {ftxui::hbox({ftxui::text(" ? Helper") | ftxui::bold | ftxui::color(this->_theme.accent),
        ftxui::text((model.empty() ? std::string() : " · " + model) + " · read only") | ftxui::color(this->_theme.muted), ftxui::filler(),
        ftxui::text(sum.empty() ? std::string() : sum + " ") | ftxui::color(this->_theme.muted)}), ftxui::separatorLight() | ftxui::color(this->_theme.border),
        ftxui::vbox(std::move(area)), ftxui::separatorLight() | ftxui::color(this->_theme.border),
        ftxui::hbox({ftxui::text(" › ") | ftxui::color(this->_theme.accent) | ftxui::bold, this->fieldView_(this->_helperText, width - 6)})};
    if (this->_helperText.starts_with("/") && this->_helperText.find(' ') == std::string::npos)
        for (const auto &[command, what]: cluster::HELPER_COMMANDS)
            if (("/" + command).starts_with(this->_helperText))
                all.push_back(ftxui::text("   /" + command + "  " + what) | ftxui::color(this->_theme.muted));
    all.push_back(ftxui::paragraph(busy ? " Esc / " + this->_manager.config().keys.at("interrupt") + " stop · " + this->_manager.config().keys.at("helper")
        + " close (the answer goes on) · PgUp / PgDn scroll" : std::string(" Enter send · Tab completes · PgUp / PgDn scroll · Esc closes (kept) · /clear /model /help"))
        | ftxui::color(this->_theme.muted) | ftxui::dim);
    return ftxui::vbox(std::move(all));
}
