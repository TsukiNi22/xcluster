/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file TtyVision.cpp

File Description:
##  The vision view in the terminal: the page of the projects drawn with the theme, its choice, its details, its keys and mouse
\**************************************************************/

#include "cluster/ui/tty/TtyVision.hpp"
#include <algorithm>
#include <cstdlib>

//----------------------------------------------------------------//
/* FUNCTION */

_cold static ftxui::Color color_(const cluster::VisionTone tone, const cluster::GraphColors& colors)
{
    switch (tone) {
        case cluster::VisionTone::Muted: return colors.muted;
        case cluster::VisionTone::Accent: return colors.accent;
        case cluster::VisionTone::Ok: return colors.ok;
        case cluster::VisionTone::Warn: return colors.warn;
        case cluster::VisionTone::Error: return colors.error;
        case cluster::VisionTone::Busy: return colors.busy;
        case cluster::VisionTone::Text: break;
    }
    return colors.text;
}

_cold static ftxui::Element line_(const cluster::VisionLine& line, const cluster::GraphColors& colors)
{
    ftxui::Elements spans = {ftxui::text(" ")};
    for (const cluster::VisionSpan& span: line) {
        ftxui::Element shown = ftxui::text(span.text) | ftxui::color(color_(span.tone, colors));
        spans.push_back(span.bold ? shown | ftxui::bold : shown);
    }
    return ftxui::hbox(std::move(spans));
}

std::size_t cluster::VisionView::projects_(void) const
{
    return this->_data.contains("projects") ? this->_data["projects"].size() : 0;
}

std::size_t cluster::VisionView::sessions_(void) const
{
    return this->_project < this->projects_() ? this->_data["projects"][this->_project].value("sessions", cluster::Json::array()).size() : 0;
}

void cluster::VisionView::setData(cluster::Json data)
{
    const std::string root = this->_project < this->projects_() ? this->_data["projects"][this->_project].value("root", std::string()) : std::string();
    this->_data = std::move(data);
    for (std::size_t i = 0; i < this->projects_(); ++i) {
        if (root.empty() || this->_data["projects"][i].value("root", std::string()) != root) continue;
        this->_project = i; // its order changed: the same project still chosen
        return;
    }
    // gone: its details with it
    this->_project = std::min(this->_project, this->projects_() > 0 ? this->projects_() - 1 : 0);
    if (this->_shown == cluster::VisionView::Shown::Details) this->_shown = cluster::VisionView::Shown::Cards;
}

void cluster::VisionView::open(void)
{
    this->_shown = cluster::VisionView::Shown::Cards;
    this->_project = 0;
    this->_session = 0;
    this->_scroll = 0;
    this->_follow = true;
}

ftxui::Element cluster::VisionView::render(const int width, const int height, const cluster::GraphColors& colors)
{
    const int inner = std::max(24, width - 2);
    const bool details = this->_shown == cluster::VisionView::Shown::Details;
    const bool timeline = this->_shown == cluster::VisionView::Shown::Timeline;
    this->_session = std::min(this->_session, this->sessions_() > 0 ? this->sessions_() - 1 : 0);
    const cluster::VisionPage page = details ? cluster::vision_details(this->_data, this->_project, inner, static_cast<int>(this->_session))
        : timeline ? cluster::vision_timeline(this->_data, inner) : cluster::vision_layout(this->_data, inner, static_cast<int>(this->_project));
    this->_cards = page.cards;
    this->_body = std::max(1, height - 2);

    // the choice brought in view, the first one with what is above it (the counts, its group)
    const std::size_t chosen = details ? this->_session : this->_project;
    if (this->_follow) {
        for (const cluster::VisionCard& card: this->_cards) {
            if (card.index != chosen) continue;
            if (card.y < this->_scroll) this->_scroll = card.index == 0 ? 0 : std::max(0, card.y - 1);
            if (card.y + card.height > this->_scroll + this->_body) this->_scroll = std::min(card.y, card.y + card.height - this->_body);
        }
        this->_follow = false;
    }
    const int lines = static_cast<int>(page.lines.size());
    this->_scroll = std::clamp(this->_scroll, 0, std::max(0, lines - this->_body));

    ftxui::Elements body;
    for (int i = this->_scroll; i < lines && i < this->_scroll + this->_body; ++i)
        body.push_back(line_(page.lines[static_cast<std::size_t>(i)], colors));
    const std::string where = details && this->_project < this->projects_() ? " › " + this->_data["projects"][this->_project].value("name", std::string())
        : timeline ? std::string(" › timeline") : std::string();
    const std::string below = lines > this->_scroll + this->_body ? "  ↓ " + std::to_string(lines - this->_scroll - this->_body) + " more" : std::string();
    const std::string keys = details ? "↑↓ session · Enter go to it · PgUp PgDn scroll · Esc back"
        : timeline ? "t or Esc back to the cards" : "←↑↓→ choose · Enter details · t timeline · PgUp PgDn scroll · Esc close";
    return ftxui::vbox({
        ftxui::hbox({ftxui::text(" Vision") | ftxui::bold | ftxui::color(colors.accent), ftxui::text(where) | ftxui::color(colors.text), ftxui::filler(),
            ftxui::text(below + " ") | ftxui::color(colors.muted)}),
        ftxui::vbox(std::move(body)) | ftxui::flex | ftxui::reflect(this->_box),
        ftxui::text(" " + keys) | ftxui::color(colors.muted),
    });
}

void cluster::VisionView::choose_(const std::size_t index)
{
    if (this->_shown == cluster::VisionView::Shown::Details) this->_session = index;
    else this->_project = index;
    this->_follow = true;
}

void cluster::VisionView::vertical_(const int way)
{
    // the nearest row that way, in it the card the most under (or above) the chosen one
    const std::size_t chosen = this->_shown == cluster::VisionView::Shown::Details ? this->_session : this->_project;
    const cluster::VisionCard* from = nullptr;
    for (const cluster::VisionCard& card: this->_cards)
        if (card.index == chosen) from = &card;
    const cluster::VisionCard* best = nullptr;
    for (const cluster::VisionCard& card: this->_cards) {
        if (from == nullptr || (card.y - from->y) * way <= 0) continue;
        const bool nearer = best == nullptr || (card.y - best->y) * way < 0;
        const bool closer = best != nullptr && card.y == best->y
            && std::abs(2 * card.x + card.width - 2 * from->x - from->width) < std::abs(2 * best->x + best->width - 2 * from->x - from->width);
        if (nearer || closer) best = &card;
    }
    if (best != nullptr) this->choose_(best->index);
    else this->_scroll += way; // no card that way: the page goes on
}

cluster::VisionView::Result cluster::VisionView::enter_(void)
{
    if (this->_shown == cluster::VisionView::Shown::Cards && this->_project < this->projects_()) {
        this->_shown = cluster::VisionView::Shown::Details;
        this->_session = 0;
        this->_scroll = 0;
        this->_follow = false; // opened at its top
        return cluster::VisionView::Result::Handled;
    }
    if (this->_shown != cluster::VisionView::Shown::Details || this->_session >= this->sessions_()) return cluster::VisionView::Result::Handled;
    const std::string id = this->_data["projects"][this->_project]["sessions"][this->_session].value("id", std::string());
    if (this->onOpen) this->onOpen(id);
    return cluster::VisionView::Result::Close;
}

cluster::VisionView::Result cluster::VisionView::back_(void)
{
    if (this->_shown == cluster::VisionView::Shown::Cards) return cluster::VisionView::Result::Close;
    this->_shown = cluster::VisionView::Shown::Cards;
    this->_scroll = 0;
    this->_follow = true;
    return cluster::VisionView::Result::Handled;
}

cluster::VisionView::Result cluster::VisionView::key(const ftxui::Event& event)
{
    const bool details = this->_shown == cluster::VisionView::Shown::Details;
    const bool timeline = this->_shown == cluster::VisionView::Shown::Timeline;
    const std::size_t chosen = details ? this->_session : this->_project;
    const std::size_t count = details ? this->sessions_() : this->projects_();
    if (event == ftxui::Event::Escape) return this->back_();
    if (event == ftxui::Event::Return) return timeline ? this->back_() : this->enter_();
    if (event == ftxui::Event::Character("t") && !details) {
        this->_shown = timeline ? cluster::VisionView::Shown::Cards : cluster::VisionView::Shown::Timeline;
        this->_scroll = 0;
        this->_follow = true;
    } else if (event == ftxui::Event::ArrowLeft && !timeline) {
        if (chosen > 0) this->choose_(chosen - 1);
    } else if (event == ftxui::Event::ArrowRight && !timeline) {
        if (chosen + 1 < count) this->choose_(chosen + 1);
    } else if (event == ftxui::Event::ArrowUp || event == ftxui::Event::ArrowDown) {
        const int way = event == ftxui::Event::ArrowUp ? -1 : 1;
        if (timeline) this->_scroll += way;
        else this->vertical_(way);
    } else if (event == ftxui::Event::PageUp) {
        this->_scroll -= std::max(1, this->_body - 1);
    } else if (event == ftxui::Event::PageDown) {
        this->_scroll += std::max(1, this->_body - 1);
    } else if (event == ftxui::Event::Home || event == ftxui::Event::End) {
        const bool first = event == ftxui::Event::Home;
        if (!timeline && count > 0) this->choose_(first ? 0 : count - 1);
        this->_scroll = first ? 0 : 1 << 20; // held to the page at the drawing
        this->_follow = false;
    } else {
        return cluster::VisionView::Result::Ignored;
    }
    return cluster::VisionView::Result::Handled;
}

cluster::VisionView::Result cluster::VisionView::mouse(const ftxui::Mouse& mouse)
{
    if (mouse.button == ftxui::Mouse::WheelUp) this->_scroll -= 3;
    else if (mouse.button == ftxui::Mouse::WheelDown) this->_scroll += 3;
    if (mouse.motion != ftxui::Mouse::Pressed) return cluster::VisionView::Result::Handled;
    if (mouse.button == ftxui::Mouse::Right) return this->back_();
    if (mouse.button != ftxui::Mouse::Left || !this->_box.Contain(mouse.x, mouse.y)) return cluster::VisionView::Result::Handled;
    const int x = mouse.x - this->_box.x_min - 1;
    const int y = mouse.y - this->_box.y_min + this->_scroll;
    for (const cluster::VisionCard& card: this->_cards) {
        if (x < card.x || x >= card.x + card.width || y < card.y || y >= card.y + card.height) continue;
        const bool details = this->_shown == cluster::VisionView::Shown::Details;
        if (card.index == (details ? this->_session : this->_project)) return this->enter_();
        this->choose_(card.index);
        break;
    }
    return cluster::VisionView::Result::Handled;
}
