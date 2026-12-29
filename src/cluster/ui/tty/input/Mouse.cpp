/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Mouse.cpp

File Description:
##  Terminal front-end: what the mouse points, clicks, hovers and selects
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"

bool cluster::tty_ui::TtyUi::copy_(const std::string& text) const
{
    // the clipboard of the desktop; the terminal page: the one of its device (OSC 52), the computer's is not its own (the next paste of the user in a shell)
    if (!this->_webTty) return cluster::copy_text(text);
    if (text.size() <= OSC_COPY_MAX) osc_copy_(text);
    return false;
}

std::string cluster::tty_ui::TtyUi::selectedText_(void) const
{
    // the cells selected in a transcript, its lines joined back as they were (wrapped or not)
    if (!this->_selection || !this->_views.contains(this->_selection->session)) return "";
    const View& view = this->_views.at(this->_selection->session);
    const Selection& sel = *this->_selection;
    const bool forward = sel.y0 < sel.y1 || (sel.y0 == sel.y1 && sel.x0 <= sel.x1);
    const int ya = forward ? sel.y0 : sel.y1;
    const int xa = forward ? sel.x0 : sel.x1;
    const int yb = forward ? sel.y1 : sel.y0;
    const int xb = forward ? sel.x1 : sel.x0;
    std::string text;
    bool started = false;    // something copied: the next row is joined to it
    for (int y = std::max(ya, 0); y <= yb && y < static_cast<int>(view.lines.size()); ++y) {
        const CodeRow& code = view.code[static_cast<std::size_t>(y)];
        if (code.block >= 0) {
            // a code block: its code as written, without the box, its padding or its header
            if (!code.text) continue;
            const int a = std::max(code.from, y == ya ? xa : 0);
            const int b = std::min(code.to, y == yb ? xb + 1 : code.to);
            if (started) text += view.joins[static_cast<std::size_t>(y)];
            started = true;
            if (b > a) text += code_slice_(code.raw, a - code.from, b - code.from);
            continue;
        }
        const std::string& line = view.lines[static_cast<std::size_t>(y)];
        const std::size_t from = y == ya ? byte_at_(line, xa) : 0;
        const std::size_t to = y == yb ? byte_at_(line, xb + 1) : line.size();
        if (started) text += view.joins[static_cast<std::size_t>(y)];
        started = true;
        if (to > from) text += line.substr(from, to - from);
    }
    return text;
}

/* mouse clicks */
ftxui::Element cluster::tty_ui::TtyUi::click_(ftxui::Element element, const int layer, const std::function<bool(void)>& act, const int clip)
{
    // drawn: its box kept, a click in it runs act (the last drawn first: what is over the rest); under the mouse: its
    // background lit, bold (hover)
    const bool hovered = static_cast<int>(this->_clicks.size()) == this->_hover;
    this->_clicks.push_back({ftxui::Box{-1, -1, -1, -1}, layer, clip, act});
    return (hovered ? element | ftxui::bold | ftxui::bgcolor(this->_theme.border) : element) | ftxui::reflect(this->_clicks.back().box);
}

ftxui::Element cluster::tty_ui::TtyUi::tap_(ftxui::Element element, const int layer, const std::function<void(void)>& act, const int clip)
{
    return this->click_(std::move(element), layer, [act]() {
        act();
        return true;
    }, clip);
}

int cluster::tty_ui::TtyUi::clip_(void)
{
    // the box of a list that scrolls: its lines clicked inside it only
    this->_clicks.push_back({ftxui::Box{-1, -1, -1, -1}, -1, -1, nullptr});
    return static_cast<int>(this->_clicks.size()) - 1;
}

void cluster::tty_ui::TtyUi::hitHover_(const ftxui::Mouse& mouse)
{
    // the clickable part of a display under the mouse (a transcript of the main layer, nothing over it)
    this->_hitView.clear();
    this->_hitY = -1;
    if ((this->_mode != Mode::Normal && !this->behindAsk_(mouse)) || this->_hover >= 0) return;
    for (const auto &[id, view]: this->_views) {
        if (!view.box.Contain(mouse.x, mouse.y)) continue;
        const std::size_t y = static_cast<std::size_t>(mouse.y - view.box.y_min);
        const int x = mouse.x - view.box.x_min;
        if (y >= view.hits.size()) return;
        for (const auto &[from, to, act]: view.hits[y])
            if (x >= from && x <= to) {
                this->_hitView = id;
                this->_hitY = static_cast<int>(y);
                this->_hitFrom = from;
            }
        return;
    }
}

int cluster::tty_ui::TtyUi::hoverAt_(const ftxui::Mouse& mouse) const
{
    // the target a click would hit (the layer shown, inside its list; outside the question popup: the screen behind), -1: none
    const int layer = this->_mode == Mode::Settings ? 2 : this->_mode == Mode::Normal || this->behindAsk_(mouse) ? 0 : 1;
    for (std::size_t i = this->_clicks.size(); i-- > 0;) {
        const Click& c = this->_clicks[i];
        if (c.layer != layer || !c.act || !c.box.Contain(mouse.x, mouse.y)) continue;
        if (c.clip >= 0 && !this->_clicks[static_cast<std::size_t>(c.clip)].box.Contain(mouse.x, mouse.y)) continue;
        return static_cast<int>(i);
    }
    return -1;
}

bool cluster::tty_ui::TtyUi::clickAt_(const ftxui::Mouse& mouse)
{
    // a left click: the target under it on the layer shown (a dialog: its own targets only, outside it closes the lists)
    if (this->_mode == Mode::Message) {
        this->event_(ftxui::Event::Escape);
        return true;
    }
    const int layer = this->_mode == Mode::Settings ? 2 : this->_mode == Mode::Normal ? 0 : 1;
    this->_clickMouse = mouse;
    for (std::size_t i = this->_clicks.size(); i-- > 0;) {
        const Click& c = this->_clicks[i];
        if (c.layer != layer || !c.act || !c.box.Contain(mouse.x, mouse.y)) continue;
        if (c.clip >= 0 && !this->_clicks[static_cast<std::size_t>(c.clip)].box.Contain(mouse.x, mouse.y)) continue;
        const std::function<bool(void)> act = c.act;
        if (act()) return true;
    }
    if (layer == 0) {
        // a display of a transcript: its line, its cells
        for (const auto &[id, view]: this->_views) {
            if (!view.box.Contain(mouse.x, mouse.y)) continue;
            const std::size_t y = static_cast<std::size_t>(mouse.y - view.box.y_min);
            const int x = mouse.x - view.box.x_min;
            if (y >= view.hits.size()) return false;
            for (const auto &[from, to, act]: view.hits[y])
                if (x >= from && x <= to) {
                    this->_pressView = id;
                    this->_pressY = static_cast<int>(y);
                    this->_pressFrom = from;
                    this->_pressAt = now_ms_();
                    const std::function<void(void)> run = act;
                    run();
                    return true;
                }
            return false;
        }
        return false;
    }
    for (const Click& c: this->_clicks)
        if (c.layer == layer && !c.act && c.box.Contain(mouse.x, mouse.y)) return true; // in the dialog: nothing there
    if (this->_mode == Mode::Question) { // outside the question: its popup out of the way (back while its session is shown), the click where it fell
        this->_askChat = false;
        this->_mode = Mode::Normal;
        return this->clickAt_(mouse);
    }
    if (this->_mode == Mode::Palette || this->_mode == Mode::History || this->_mode == Mode::Rewind || this->_mode == Mode::Stash || this->_mode == Mode::Helper
        || this->_mode == Mode::Improve) {
        if (this->_mode == Mode::Helper) this->_mode = Mode::Normal; // closed only: Esc would stop its answer
        else this->event_(ftxui::Event::Escape); // outside: closed
    }
    return true;
}

ftxui::Element cluster::tty_ui::TtyUi::block_(ftxui::Element element, const int layer)
{
    // a dialog: a click in it that hits nothing stops there
    this->_clicks.push_back({ftxui::Box{-1, -1, -1, -1}, layer, -1, nullptr});
    return element | ftxui::reflect(this->_clicks.back().box);
}

void cluster::tty_ui::TtyUi::mouseSelect_(const ftxui::Mouse& mouse)
{
    // drag in the prompt: its selection; in a transcript: cells; released: copied to the clipboard (like Claude Code)
    if (mouse.motion == ftxui::Mouse::Pressed && mouse.button == ftxui::Mouse::Left) {
        this->_drag.clear();
        this->_selection.reset();
        if (this->_promptBox.Contain(mouse.x, mouse.y)) {
            const std::optional<std::size_t> at = this->promptAt_(mouse.x, mouse.y);
            if (at) {
                this->_editor.place(*at, false);
                this->_drag = "prompt";
            }
            return;
        }
        for (const auto &[id, view]: this->_views) {
            if (!view.box.Contain(mouse.x, mouse.y)) continue;
            const int x = mouse.x - view.box.x_min;
            const int y = mouse.y - view.box.y_min;
            const CodeSpan span = this->codeSpan_(view, y);
            this->_selection = Selection{id, x, y, x, y};
            if (span.first >= 0) {
                // started in a code block: it stays in its text
                this->_selection->block = view.code[static_cast<std::size_t>(y)].block;
                this->_selection->y0 = this->_selection->y1 = std::clamp(y, span.first, span.last);
                this->_selection->x0 = this->_selection->x1 = std::clamp(x, span.xMin, std::max(span.xMin, span.xMax - 1));
            }
            this->_drag = id;
            return;
        }
        return;
    }
    if (this->_drag.empty()) return;
    if (mouse.motion == ftxui::Mouse::Moved) {
        if (this->_drag == "prompt") {
            const std::optional<std::size_t> at = this->promptAt_(mouse.x, mouse.y);
            if (at) this->_editor.place(*at, true);
        } else if (this->_selection && this->_views.contains(this->_drag)) {
            const ftxui::Box& box = this->_views.at(this->_drag).box;
            this->_selection->x1 = std::clamp(mouse.x, box.x_min, box.x_max) - box.x_min;
            this->_selection->y1 = std::clamp(mouse.y, box.y_min, box.y_max) - box.y_min;
            if (this->_selection->block >= 0) {
                const CodeSpan span = this->codeSpan_(this->_views.at(this->_drag), this->_selection->y0);
                if (span.first >= 0) {
                    this->_selection->y1 = std::clamp(this->_selection->y1, span.first, span.last);
                    this->_selection->x1 = std::clamp(this->_selection->x1, span.xMin, std::max(span.xMin, span.xMax - 1));
                }
            }
        }
        return;
    }
    if (mouse.motion == ftxui::Mouse::Released) {
        const std::string text = this->_drag == "prompt" ? this->_editor.expand(this->_editor.selected()) : this->selectedText_();
        const bool click = this->_drag != "prompt" && this->_selection && this->_selection->x0 == this->_selection->x1 && this->_selection->y0 == this->_selection->y1;
        this->_drag.clear();
        if (click) this->_selection.reset();
        if (!text.empty() && !click) {
            (void)this->copy_(text);
            this->status_("copied (" + std::to_string(text.size()) + " characters)");
        }
    }
}
