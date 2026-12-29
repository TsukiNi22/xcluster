/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Sessions.cpp

File Description:
##  Terminal front-end: the list and the grid of the sessions, their cards, moving between them
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"

// the bar over the first session of a tree (the name of its global) or of the annexes, as wide as given
ftxui::Element cluster::tty_ui::TtyUi::groupBar_(const std::string& head, const int width) const
{
    const std::string name = cluster::one_line(head, std::max(4, width - 6));
    std::string rule;
    for (int i = static_cast<int>(width_(name)) + 4; i < width; ++i)
        rule += "━";
    return ftxui::hbox({ftxui::text(" ━ ") | ftxui::color(this->_theme.border), ftxui::text(name) | ftxui::bold | ftxui::color(head == "Annexes" ? this->_theme.muted : this->_theme.accent),
        ftxui::text(" " + rule) | ftxui::color(this->_theme.border)});
}

// the sessions in the order of the lists: copied from the core's state once per version (not at each call: their
// transcripts are big), refreshed at the start of a frame or of a key only (never under a loop walking them)
const std::vector<cluster::Snapshot>& cluster::tty_ui::TtyUi::sessions_(void) const
{
    if (!this->_shownSet) this->shownRefresh_();
    return this->_shown;
}

void cluster::tty_ui::TtyUi::shownRefresh_(void) const
{
    if (this->_shownDepth > 0) return;
    const std::string grouped = this->_manager.ui("group_by_category", "");
    if (this->_shownSet && this->_manager.version() == this->_shownVersion && grouped == this->_shownGrouped) return;
    this->_shownVersion = this->_manager.version(); // read first: a change made while the list is copied draws it again
    this->_shown = this->_manager.shown();
    this->_shownHeads = this->_manager.shownHeads(this->_shown);
    this->_shownGrouped = grouped;
    this->_shownSet = true;
}

// a chip of a label: a color made from its text (the same label, the same color everywhere)
ftxui::Color cluster::tty_ui::TtyUi::chip_color_(const std::string& label)
{
    std::uint32_t hash = 2166136261U;
    for (const char c: label)
        hash = (hash ^ static_cast<unsigned char>(c)) * 16777619U;
    return ftxui::Color::HSV(static_cast<std::uint8_t>(hash % 256), 140, 235);
}

const cluster::SessionNames& cluster::tty_ui::TtyUi::sessionNames_(void)
{
    // the ids and names (former ones too) of every session, kept 2 s like the cards
    const std::int64_t now = now_ms_();
    if (now - this->_namesAt >= 2000) {
        this->_namesAt = now;
        try {
            this->_names = cluster::session_names(this->_manager);
            std::size_t stamp = this->_names.size();
            for (const auto &[id, named]: this->_names)
                stamp = stamp * 1099511628211ULL ^ std::hash<std::string>{}(id + '\n' + named.first + '\n' + named.second);
            this->_namesStamp = stamp;
        } catch (const std::exception&) {} // the core gone: the last ones kept
    }
    return this->_names;
}

std::optional<cluster::SessionCard> cluster::tty_ui::TtyUi::sessionCard_(const std::string& name)
{
    // the card of the session a ::name points at (none: not a link), kept 2 s: a transcript drawn at each frame never reads them all again
    const std::string key = cluster::lower(name);
    const std::int64_t now = now_ms_();
    const auto found = this->_refCards.find(key);
    if (found != this->_refCards.end() && now - found->second.first < 2000) return found->second.second;
    if (this->_refCards.size() > 200) this->_refCards.clear();
    std::optional<cluster::SessionCard> card;
    try {
        card = cluster::session_card(this->_manager, name);
    } catch (const std::exception&) {} // the core gone: not a link this time
    this->_refCards[key] = {now, card};
    return card;
}

void cluster::tty_ui::TtyUi::status_(const std::string& given, const bool error)
{
    const std::string text = cluster::display_named(given); // the name of xcluster on this computer
    if (text.find('\n') != std::string::npos) {
        this->messageOpen_(text, error);
        return;
    }
    this->_status = text;
    this->_statusError = error;
    this->_statusTime = cluster::now();
}

std::vector<std::string> cluster::tty_ui::TtyUi::ring_(void) const
{
    // what next / previous go through: the Tasks session first, then the sessions in their order
    std::vector<std::string> ids = {TASKS_ID};
    for (const cluster::Snapshot& s: this->sessions_())
        ids.push_back(s.spec.id);
    return ids;
}

void cluster::tty_ui::TtyUi::move_(const int delta)
{
    const std::vector<std::string> ids = this->ring_();
    auto it = std::find(ids.begin(), ids.end(), this->_active);
    int index = it == ids.end() ? 0 : static_cast<int>(it - ids.begin());
    index = (index + delta + static_cast<int>(ids.size())) % static_cast<int>(ids.size());
    this->_active = ids[static_cast<std::size_t>(index)];
}

void cluster::tty_ui::TtyUi::moveDir_(const int dx, const int dy)
{
    // Session on the left / right / above / below in the current layout (grid: rows and columns; list: previous / next)
    const std::vector<cluster::Snapshot>& list = this->sessions_();
    const int count = static_cast<int>(list.size());
    const std::string layout = this->_manager.ui("layout", this->_manager.config().layout);
    const int columns = layout == "grid" && count >= 1 ? this->_gridColumns : 1;
    if (count == 0 || columns == 1) {
        this->move_(dx != 0 ? dx : dy);
        return;
    }
    // the grid: the sessions, then the Tasks as the last cell; left / right turn inside the row (the last one has fewer cells), up / down inside
    // the column, from the top to the bottom and back; under a shorter last row, its last cell
    const int cellCount = count + 1;
    auto it = std::find_if(list.begin(), list.end(), [&](const cluster::Snapshot& s) {return s.spec.id == this->_active;});
    const int index = this->_active == TASKS_ID ? count : it == list.end() ? 0 : static_cast<int>(it - list.begin());
    const int target = cluster::grid_step(index, cellCount, columns, dx, dy);
    this->_active = target == count ? std::string(TASKS_ID) : list[static_cast<std::size_t>(target)].spec.id;
}

bool cluster::tty_ui::TtyUi::gridArrow_(const Arrow& arrow)
{
    // grid, empty prompt: the arrows move between the cells (a prompt being written: they edit it as ever; Alt + arrows always move)
    if (arrow.shift || arrow.ctrl || !this->_editor.text().empty() || this->_editor.completing()) return false;
    if (this->_manager.ui("layout", this->_manager.config().layout) != "grid" || this->sessions_().empty()) return false;
    this->moveDir_(arrow.dx, arrow.dy);
    return true;
}

void cluster::tty_ui::TtyUi::sessionMove_(const std::string& action)
{
    // Alt+arrows: the session around; Alt+PageUp / PageDown: a page of the list / the grid; Alt+Home / End: the first / the last
    if (action == "session_up" || action == "session_down" || action == "session_left" || action == "session_right") {
        this->moveDir_(action == "session_left" ? -1 : action == "session_right" ? 1 : 0, action == "session_up" ? -1 : action == "session_down" ? 1 : 0);
        return;
    }
    const std::vector<cluster::Snapshot>& list = this->sessions_();
    if (list.empty()) return;
    const int count = static_cast<int>(list.size());
    const bool grid = this->_manager.ui("layout", this->_manager.config().layout) == "grid" && count >= 1;
    const int page = grid ? this->_gridVisible * this->_gridColumns : static_cast<int>(this->_listRoom);
    auto it = std::find_if(list.begin(), list.end(), [&](const cluster::Snapshot& s) {return s.spec.id == this->_active;});
    const int at = it == list.end() ? 0 : static_cast<int>(it - list.begin());
    const int target = action == "session_first" ? 0 : action == "session_last" ? count - 1 : action == "session_page_up" ? std::max(0, at - page) : std::min(count - 1, at + page);
    this->_active = list[static_cast<std::size_t>(target)].spec.id;
}

void cluster::tty_ui::TtyUi::pick_(const std::string& prefix)
{
    // a command typed alone (/model, /mode, /effort): the palette on its choices, the current one marked
    this->_filter = prefix;
    this->_selected = 0;
    this->filter_();
    for (std::size_t i = 0; i < this->_actions.size(); ++i)
        if (this->_actions[i].title.find("(current)") != std::string::npos) this->_selected = static_cast<int>(i);
    this->_paletteShift = 0;
    this->_mode = Mode::Palette;
}

void cluster::tty_ui::TtyUi::openRestore_(void)
{
    if (this->_manager.trash().empty()) {
        this->status_("the trash is empty: no closed session to reopen");
        return;
    }
    this->_filter = "trash:"; // the archived sessions: their list (restore / delete for good)
    this->_selected = 0;
    this->filter_();
    this->_paletteShift = 0;
    this->_mode = Mode::Palette;
}

void cluster::tty_ui::TtyUi::searchUpdate_(void)
{
    this->_matches.clear();
    const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(this->_active);
    const std::string wanted = cluster::lower(this->_search);
    if (!snap || wanted.empty()) return;
    for (std::size_t i = 0; i < snap->entries.size(); ++i)
        if (cluster::lower(snap->entries[i].text).find(wanted) != std::string::npos) this->_matches.push_back(i);
    this->_hit = this->_matches.empty() ? 0 : static_cast<int>(this->_matches.size()) - 1; // the newest first
}

void cluster::tty_ui::TtyUi::filter_(void)
{
    const std::string wanted = cluster::lower(this->_filter);
    // the list of every action (the models, the trash, the projects...) is long to make (the core builds it): made once, then
    // only filtered at each letter; past 8 s or for another session, made again in the background (the old one shown meanwhile)
    if (this->_actionBase.empty()) {
        this->_actionBase = cluster::actions(this->_manager, this->_active);
        this->_actionBaseFor = this->_active;
        this->_actionBaseAt = now_ms_();
        this->_actionBaseVersion = this->_manager.version();
    } else if ((this->_actionBaseFor != this->_active || now_ms_() - this->_actionBaseAt > 8000 || this->_manager.version() != this->_actionBaseVersion)
        && !this->_actionFetching) {
        this->_actionFetching = true;
        const std::string session = this->_active;
        const std::uint64_t version = this->_manager.version();
        this->_worker.push([this, session, version]() {
            std::vector<cluster::Action> made;
            try {
                made = cluster::actions(this->_manager, session);
            } catch (const std::exception&) {}
            this->post_([this, session, version, made]() {
                this->_actionFetching = false;
                if (made.empty()) return;
                this->_actionBase = made;
                this->_actionBaseFor = session;
                this->_actionBaseAt = now_ms_();
                this->_actionBaseVersion = version;
                if (this->_mode == Mode::Palette) this->filter_(); // the new list under the same search
            });
            this->_screen.PostEvent(ftxui::Event::Custom);
        });
    }
    this->_actions = cluster::filter_actions(this->_actionBase, wanted, &this->_manager); // the closest first
    std::erase_if(this->_actions, [](const cluster::Action& action) {return action.id == "layout:tabs";}); // no tabs in the terminal
    this->_selected = std::clamp(this->_selected, 0, std::max(0, static_cast<int>(this->_actions.size()) - 1));
}

ftxui::Color cluster::tty_ui::TtyUi::hiddenColor_(const std::vector<cluster::Snapshot>& list, const std::size_t from, const std::size_t to, const ftxui::Color fallback) const
{
    bool failed = false;
    bool working = false;
    for (std::size_t i = from; i < to && i < list.size(); ++i) {
        if (list[i].state == cluster::State::Waiting || !list[i].permissions.empty()) return this->_theme.warn;
        failed |= list[i].state == cluster::State::Error;
        working |= list[i].state == cluster::State::Working;
    }
    return failed ? this->_theme.error : working ? this->_theme.ok : fallback;
}

// the list layout: the Tasks row, then the sessions under their heads, in the lines really there (list_fit)
ftxui::Element cluster::tty_ui::TtyUi::sessionList_(const std::vector<cluster::Snapshot>& list, const int height)
{
    const bool tasksShown = this->_active == TASKS_ID;
    const int clip = this->clip_();
    ftxui::Elements rows = {ftxui::text(" Sessions") | ftxui::bold | ftxui::color(this->_theme.accent), ftxui::text(""), this->tasksRow_(tasksShown, clip)};
    const bool grouped = this->grouped_();
    const cluster::Taxonomy taxonomy = this->_manager.taxonomy();
    // the lines over a session: the bar of its tree / of the annexes, then (grouped) the levels of its path the one before did not have
    // (top: the first one drawn, all its levels), nested ("no category": none)
    const std::function<ftxui::Elements(const std::size_t, const bool)> heads = [&](const std::size_t i, const bool top) {
        ftxui::Elements out;
        const std::string head = i < this->_shownHeads.size() ? this->_shownHeads[i] : std::string();
        if (!head.empty()) out.push_back(this->groupBar_(head, LIST_WIDTH - 1));
        if (!grouped || cluster::kind_of(list[i].spec) == cluster::SessionKind::Global) return out;
        const std::vector<std::string> path = taxonomy.group(list[i].spec);
        const std::vector<std::string> before = top || i == 0 || !head.empty() || cluster::kind_of(list[i - 1].spec) == cluster::SessionKind::Global
            ? std::vector<std::string>{"\x01"} : taxonomy.group(list[i - 1].spec);
        if (path == before) return out;
        for (std::size_t depth = path.empty() ? 0: cluster::Taxonomy::common_prefix(before, path); depth < std::max<std::size_t>(path.size(), 1); ++depth) {
            const std::string node = depth < path.size() ? path[depth] : std::string();
            out.push_back(ftxui::text(std::string(1 + 2 * depth, ' ') + "▾ " + (node.empty() ? std::string("no category") : cluster::one_line(node, 20))) | ftxui::bold
                | ftxui::color(node.empty() ? this->_theme.muted : this->chip_color_(node)));
        }
        return out;
    };
    std::vector<cluster::ListRow> lines;
    std::size_t shown = list.size(); // none: the Tasks session
    for (std::size_t i = 0; i < list.size(); ++i) {
        const cluster::Snapshot& s = list[i];
        if (s.spec.id == this->_active) shown = i;
        const bool idle = s.state != cluster::State::Working && s.state != cluster::State::Waiting && s.state != cluster::State::Error && s.asked() == 0
            && !cluster::background_busy(s);
        lines.push_back({static_cast<int>(heads(i, false).size()), static_cast<int>(heads(i, true).size()), this->chipped_(s.spec) ? 3 : 2, idle});
    }
    const int room = std::max(1, height - 4); // the title, the blank, the Tasks row
    // scrolled away by hand: left there; back on the shown one when it changes, or the room does
    if (this->_listSeen != this->_active || this->_listHeight != room) this->_listFree = false;
    this->_listSeen = this->_active;
    this->_listHeight = room;
    if (this->_listFirst > 0 && !this->_listAnchor.empty()) { // the same one first after a refresh (sessions added or moved above it)
        const auto held = std::find_if(list.begin(), list.end(), [&](const cluster::Snapshot& s) {return s.spec.id == this->_listAnchor;});
        if (held != list.end()) this->_listFirst = static_cast<std::size_t>(held - list.begin());
    }
    const cluster::ListFit fit = cluster::list_fit(lines, shown, this->_listFirst, room, !this->_listFree);
    this->_listFirst = fit.first;
    this->_listAnchor = list[fit.first].spec.id;
    this->_listFree = this->_listFree && shown < list.size() && (shown < fit.first || shown >= fit.last);
    this->_listRoom = std::max<std::size_t>(1, fit.last - fit.first);
    // a mark of the sessions hidden at an edge: clicked, a page that way
    const std::function<ftxui::Element(const std::string&, const std::size_t, const std::size_t, const int)> more = [&](const std::string& arrow, const std::size_t from,
        const std::size_t to, const int step) {
        const ftxui::Color color = this->hiddenColor_(list, from, to, this->_theme.muted);
        return this->tap_(ftxui::text(" " + arrow + " " + std::to_string(to - from) + " more") | ftxui::color(color) | (color == this->_theme.muted ? ftxui::dim : ftxui::bold),
            0, [this, step]() {this->listScroll_(step * static_cast<int>(this->_listRoom));}, clip);
    };
    if (fit.first > 0) rows.push_back(more("↑", 0, fit.first, -1));
    for (std::size_t i = fit.first; i < fit.last; ++i) {
        if (i != fit.first || !fit.bare)
            for (ftxui::Element& head: heads(i, i == fit.first))
                rows.push_back(std::move(head));
        rows.push_back(this->sessionRow_(list[i], i == shown, clip, fit.lines(lines[i], i == shown) < lines[i].full));
    }
    if (fit.last < list.size()) rows.push_back(more("↓", fit.last, list.size(), 1));
    return ftxui::vbox(std::move(rows)) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, LIST_WIDTH) | ftxui::yframe | this->clipBox_(clip) | ftxui::reflect(this->_listBox);
}

ftxui::Element cluster::tty_ui::TtyUi::sessionRow_(const cluster::Snapshot& s, const bool active, const int clip, const bool compact)
{
    const bool busy = cluster::background_busy(s); // its turn over, what it runs in the background not yet: purple until it all ends
    const cluster::TodoCount todo = cluster::todo_count(s);
    const ftxui::Color mark = s.state == cluster::State::Waiting ? this->_theme.warn : s.state == cluster::State::Error ? this->_theme.error
        : s.state == cluster::State::Working ? this->_theme.ok : busy ? this->_theme.busy : this->_theme.muted;
    const cluster::KindStyle kind = cluster::kind_style(s.spec); // its kind: an icon before its name (root, global, sub-global, sub-session, annex)
    ftxui::Elements row = {
        ftxui::text((busy ? std::string("~") : state_mark_(s.state)) + " ") | ftxui::color(mark),
        ftxui::text(kind.icon + " ") | ftxui::color(ftxui::Color::RGB(static_cast<std::uint8_t>(kind.r), static_cast<std::uint8_t>(kind.g), static_cast<std::uint8_t>(kind.b))),
    };
    // its name, task list, tokens and badge never glued nor cut in a number: what gives way when the list is too narrow (row_fit)
    const bool warm = cluster::keep_warm_on(this->_manager.config(), s);
    const std::string tasks = todo.total > 0 ? "✓" + std::to_string(todo.done) + "/" + std::to_string(todo.total) : std::string();
    const ftxui::Color tasksColor = todo.stale ? this->_theme.warn : this->_theme.accent;
    const std::string waits = s.asked() == 0 ? std::string() : "[" + std::to_string(s.asked()) + "]";
    const cluster::RowFit fit = cluster::row_fit(LIST_WIDTH - 1, 4 + (warm ? 2 : 0), cluster::one_line(s.spec.name, std::string::npos), tasks,
        this->_manager.tokensLabel(s, true), waits.size()); // the badge of this row only: the others use the whole width
    row.push_back(ftxui::text(fit.name) | (active ? ftxui::bold : ftxui::nothing) | ftxui::color(this->_theme.text));
    if (warm) row.push_back(ftxui::text(" ♨") | ftxui::color(this->_theme.warn)); // kept warm
    if (!tasks.empty() && !fit.below) row.push_back(ftxui::text("  " + tasks) | ftxui::color(tasksColor)); // its task list (stale: warn)
    row.push_back(ftxui::filler());
    row.push_back(ftxui::text("  " + fit.tokens) | ftxui::color(this->_theme.muted)); // A.k: (% of a window)
    if (!waits.empty()) row.push_back(ftxui::text("  " + waits) | ftxui::color(this->_theme.warn) | ftxui::bold);
    row.push_back(ftxui::text(" "));
    ftxui::Element line = ftxui::hbox(std::move(row));
    const std::string backend = s.spec.backend.substr(0, s.spec.backend.find('/'));
    const std::optional<std::string> summaryShown = s.spec.summary.empty() || !this->_manager.config().languageTerminal ? std::nullopt
        : this->_manager.translator().get(s.spec.summary, "titles"); // translated view
    const std::size_t taken = fit.below ? width_(tasks) + 2 : 0;
    // the whole width as the first line: 2 blanks before it, 1 after
    ftxui::Element sub = ftxui::text("  " + cluster::cell_cut(cluster::one_line(s.spec.summary.empty() ? backend + " · " + cluster::short_path(s.spec.cwd)
        : summaryShown ? "≈ " + *summaryShown : s.spec.summary, std::string::npos), static_cast<std::size_t>(LIST_WIDTH - 3) - std::min<std::size_t>(taken, 16)))
        | ftxui::color(this->_theme.muted) | ftxui::dim;
    if (fit.below) sub = ftxui::hbox({ftxui::text("  " + tasks) | ftxui::color(tasksColor), std::move(sub)});
    const std::string id = s.spec.id;
    this->_rowSessions[static_cast<int>(this->_clicks.size())] = id; // a right click: its menu
    ftxui::Elements lines = {line, sub};
    if (compact) lines.resize(1); // no room: its name line alone
    else if (this->chipped_(s.spec)) {
        // its category (a filled chip), its role in a team of providers (role·provider, muted) and its tags (colored #words) on a line of their own, as many as fit
        ftxui::Elements chips = {ftxui::text(" ")};
        std::size_t used = 1;
        if (!s.spec.category.empty()) {
            const std::string category = cluster::cell_cut(s.spec.category, 14);
            chips.push_back(ftxui::text(" " + category + " ") | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->chip_color_(s.spec.category)));
            used += width_(category) + 2;
        }
        if (!s.spec.role.empty()) {
            const std::string badge = cluster::cell_cut(s.spec.role + "·" + backend, 16);
            chips.push_back(ftxui::text(" " + badge) | ftxui::color(this->_theme.muted));
            used += width_(badge) + 1;
        }
        for (const std::string& tag: s.spec.tags) {
            const std::string text = "#" + cluster::cell_cut(tag, 12);
            if (used + width_(text) + 1 > static_cast<std::size_t>(LIST_WIDTH - 1)) break;
            chips.push_back(ftxui::text(" " + text) | ftxui::color(this->chip_color_(tag)));
            used += width_(text) + 1;
        }
        lines.push_back(ftxui::hbox(std::move(chips)));
    }
    ftxui::Element block = this->tap_(ftxui::vbox(std::move(lines)), 0, [this, id]() {this->_active = id;}, clip); // clicked: shown
    return active ? block | ftxui::bgcolor(this->_theme.surface) : block; // no focus: it would take the cursor of the prompt
}
