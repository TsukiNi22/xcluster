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
##  @file TtyBackground.cpp

File Description:
##  The background work of a session in the terminal: its page by kind, the choice, the folded ones, the stop asked
\**************************************************************/

#include "cluster/ui/tty/TtyBackground.hpp"
#include "cluster/ui/tty/TtyCells.hpp"
#include "cluster/base/Field.hpp"
#include <algorithm>

//----------------------------------------------------------------//
/* DEFINE */

constexpr int PAGE_ROWS = 5;   // PgUp / PgDn

//----------------------------------------------------------------//
/* FUNCTION */

// the question of a stop: only what the backend can stop has one
_cold static std::string stop_ask_(const cluster::Json& item)
{
    const std::string how = item.value("stop", std::string());
    if (how == "schedule") return "Cancel this wake-up?   [y] cancel it · [n] no";
    if (how == "job") return "Stop this heavy job? its command is killed   [y] stop · [n] no";
    const std::string kind = item.value("kind", std::string());
    return "Stop this " + (kind == "shell" || kind == "monitor" || kind == "workflow" ? kind : std::string("agent")) + "? its session goes on   [y] stop · [n] no";
}

const cluster::Json* cluster::BackgroundView::row_(const std::string& key) const
{
    for (const cluster::Json& row: this->_rows)
        if (row.value("key", std::string()) == key) return &row;
    return nullptr;
}

void cluster::BackgroundView::rows_(void)
{
    this->_rows = cluster::background_rows(this->_data, this->_open);
    std::size_t at = 0;
    while (at < this->_rows.size() && this->_rows[at].value("key", std::string()) != this->_chosen)
        ++at;
    // gone (over and folded): its place kept
    this->_selected = at < this->_rows.size() ? at : std::min(this->_selected, this->_rows.empty() ? 0 : this->_rows.size() - 1);
    this->_chosen = this->_selected < this->_rows.size() ? this->_rows[this->_selected].value("key", std::string()) : std::string();
    if (!this->_stop.empty() && this->row_(this->_stop) == nullptr) this->_stop.clear();
    if (!this->_detail.empty() && this->row_(this->_detail) == nullptr) this->_detail.clear();
}

void cluster::BackgroundView::setData(cluster::Json data)
{
    this->_data = data.is_object() ? cluster::json_clean(std::move(data)) : cluster::Json::object(); // never a null in it
    this->rows_();
}

void cluster::BackgroundView::open(void)
{
    this->_open.clear();
    this->_chosen.clear();
    this->_detail.clear();
    this->_stop.clear();
    this->_selected = 0;
    this->_scroll = 0;
    this->_follow = true;
    this->rows_();
}

ftxui::Element cluster::BackgroundView::render(const int width, const int height, const cluster::GraphColors& colors)
{
    const int inner = std::max(24, width - 2);
    const cluster::Json* detail = this->_detail.empty() ? nullptr : this->row_(this->_detail);
    const cluster::VisionPage page = detail != nullptr ? cluster::background_details(*detail, inner)
        : cluster::background_layout(this->_data, this->_open, inner, static_cast<int>(this->_selected));
    this->_cards = detail != nullptr ? std::vector<cluster::VisionCard>() : page.cards;
    this->_body = std::max(1, height - 3);
    if (this->_follow) cluster::cells_follow(this->_cards, this->_selected, this->_body, this->_scroll);
    this->_follow = false;
    const int lines = static_cast<int>(page.lines.size());
    this->_scroll = std::clamp(this->_scroll, 0, std::max(0, lines - this->_body));

    ftxui::Elements body;
    for (int i = this->_scroll; i < lines && i < this->_scroll + this->_body; ++i)
        body.push_back(ftxui::hbox({ftxui::text(" "), cluster::cells_row(page.lines[static_cast<std::size_t>(i)], colors)}));
    const std::string below = lines > this->_scroll + this->_body ? "↓ " + std::to_string(lines - this->_scroll - this->_body) + " more " : std::string();
    const cluster::Json* chosen = this->row_(detail != nullptr ? this->_detail : this->_chosen);
    std::string keys = detail != nullptr ? "↑↓ scroll" : "↑↓ choose · Enter details";
    if (chosen != nullptr && !chosen->value("stop", std::string()).empty()) keys += " · s stop it";
    if (chosen != nullptr && chosen->value("kind", std::string()) == "shell") keys += " · e / o its script / log";
    keys += detail != nullptr ? " · Esc back" : " · b size · Esc close";
    ftxui::Elements out = {
        ftxui::hbox({ftxui::text(" Background work of " + this->_data.value("owner", std::string())) | ftxui::bold | ftxui::color(colors.accent),
            ftxui::filler(), ftxui::text(below) | ftxui::color(colors.muted)}),
        ftxui::vbox(std::move(body)) | ftxui::reflect(this->_box),
    };
    const cluster::Json* asked = this->_stop.empty() ? nullptr : this->row_(this->_stop);
    if (asked != nullptr) out.push_back(ftxui::text(" " + stop_ask_(*asked)) | ftxui::bold | ftxui::color(colors.warn));
    out.push_back(ftxui::text(" " + keys) | ftxui::color(colors.muted));
    return ftxui::vbox(std::move(out));
}

void cluster::BackgroundView::choose_(const int way)
{
    if (this->_rows.empty()) return;
    const int last = static_cast<int>(this->_rows.size()) - 1;
    this->_selected = static_cast<std::size_t>(std::clamp(static_cast<int>(this->_selected) + way, 0, last));
    this->_chosen = this->_rows[this->_selected].value("key", std::string());
    this->_follow = true;
}

void cluster::BackgroundView::enter_(void)
{
    const cluster::Json* found = this->row_(this->_chosen);
    if (found == nullptr) return;
    const cluster::Json row = *found; // a callback may read the work again
    if (row.contains("fold")) {
        const std::string id = row.value("fold", std::string());
        if (std::erase(this->_open, id) == 0) this->_open.push_back(id);
        this->rows_();
        this->_follow = true;
    } else if (row.value("kind", std::string()) == "wakeup") {
        this->_detail = this->_chosen;
        this->_scroll = 0;
    } else if (this->onOpen) {
        this->onOpen(row);
    }
}

void cluster::BackgroundView::askStop_(void)
{
    const cluster::Json* row = this->row_(this->_detail.empty() ? this->_chosen : this->_detail);
    if (row == nullptr || row->contains("fold")) return;
    if (!row->value("stop", std::string()).empty()) this->_stop = row->value("key", std::string());
    else if (this->onSay) this->onSay("nothing to stop here: already ended, or claude did not tell its task yet (then stop the turn of the session)");
}

cluster::BackgroundView::Result cluster::BackgroundView::key(const ftxui::Event& event)
{
    if (!this->_stop.empty()) { // asked: y stops, n / Esc do not
        if (event == ftxui::Event::Character('y') || event == ftxui::Event::Character('Y')) {
            const cluster::Json* found = this->row_(this->_stop);
            const cluster::Json row = found != nullptr ? *found : cluster::Json();
            this->_stop.clear();
            if (row.is_object() && this->onStop) this->onStop(row);
        } else if (event == ftxui::Event::Character('n') || event == ftxui::Event::Character('N') || event == ftxui::Event::Escape) {
            this->_stop.clear();
        }
        return cluster::BackgroundView::Result::Handled;
    }
    const bool detail = !this->_detail.empty();
    if (event == ftxui::Event::Escape) {
        if (!detail) return cluster::BackgroundView::Result::Close;
        this->_detail.clear();
        this->_follow = true;
    } else if (event == ftxui::Event::Character('s') || event == ftxui::Event::Character('S') || event == ftxui::Event::Delete) {
        this->askStop_();
    } else if (event == ftxui::Event::ArrowUp || event == ftxui::Event::ArrowDown) {
        const int way = event == ftxui::Event::ArrowUp ? -1 : 1;
        if (detail) this->_scroll += way;
        else this->choose_(way);
    } else if (event == ftxui::Event::PageUp || event == ftxui::Event::PageDown) {
        const int way = event == ftxui::Event::PageUp ? -1 : 1;
        if (detail) this->_scroll += way * std::max(1, this->_body - 1);
        else this->choose_(way * PAGE_ROWS);
    } else if (event == ftxui::Event::Home || event == ftxui::Event::End) {
        if (detail) this->_scroll = event == ftxui::Event::Home ? 0 : 1 << 20; // held to the page at the drawing
        else this->choose_(event == ftxui::Event::Home ? -(1 << 20) : 1 << 20);
    } else if (event == ftxui::Event::Return) {
        if (!detail) this->enter_();
    } else {
        return cluster::BackgroundView::Result::Ignored;
    }
    return cluster::BackgroundView::Result::Handled;
}

cluster::BackgroundView::Result cluster::BackgroundView::mouse(const ftxui::Mouse& mouse)
{
    if (mouse.button == ftxui::Mouse::WheelUp) this->_scroll -= 3;
    else if (mouse.button == ftxui::Mouse::WheelDown) this->_scroll += 3;
    if (mouse.motion != ftxui::Mouse::Pressed) return cluster::BackgroundView::Result::Handled;
    if (mouse.button == ftxui::Mouse::Right) return this->key(ftxui::Event::Escape);
    if (mouse.button != ftxui::Mouse::Left || !this->_box.Contain(mouse.x, mouse.y)) return cluster::BackgroundView::Result::Handled;
    const cluster::VisionCard* card = cluster::cells_at(this->_cards, mouse.x - this->_box.x_min - 1, mouse.y - this->_box.y_min + this->_scroll);
    if (card == nullptr) return cluster::BackgroundView::Result::Handled;
    if (card->index == this->_selected) this->enter_();
    else this->choose_(static_cast<int>(card->index) - static_cast<int>(this->_selected));
    return cluster::BackgroundView::Result::Handled;
}
