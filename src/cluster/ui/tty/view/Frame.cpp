/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Frame.cpp

File Description:
##  Terminal front-end: the screen drawn (header, body, session, permission, pin, upgrade)
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"

ftxui::Element cluster::tty_ui::TtyUi::header_(const cluster::Snapshot& s, const bool compact, const int width)
{
    if (compact) {
        const bool busy = cluster::background_busy(s);
        const std::string running = cluster::background_badge(s, this->jobsNow_(), false);
        const ftxui::Color mark = s.state == cluster::State::Waiting ? this->_theme.warn : s.state == cluster::State::Error ? this->_theme.error : busy ? this->_theme.busy : this->_theme.muted;
        return ftxui::hbox({ftxui::text(" " + s.spec.name + " ") | ftxui::bold | ftxui::color(this->_theme.text),
            this->_manager.stayAwake() ? ftxui::text("☾ ") | ftxui::bold | ftxui::color(this->_theme.warn) : ftxui::emptyElement(), // run while asleep
            ftxui::text(busy ? std::string("~_~ background") : state_mark_(s.state) + " " + cluster::state_name(s.state)) | ftxui::color(mark),
            running.empty() ? ftxui::emptyElement() : ftxui::text(" " + running) | ftxui::color(this->_theme.accent),
            ftxui::filler(), ftxui::text("  " + s.spec.backend.substr(0, s.spec.backend.find('/')) + " ") | ftxui::color(this->_theme.muted) | ftxui::dim});
    }
    // every field whole: a line too narrow drops, in this order, the (default) marks, the long mode name, the path (its folder
    // name only), the computer and the process, the provider, then the folder - never a word cut in the middle
    const std::string auth = this->_manager.authKind(s.spec.backend) == "api" ? "api" : this->_manager.authKind(s.spec.backend) == "auth" ? "auth" : "local";
    const std::string fullModel = cluster::model_label(s.spec.backend, s.modelUsed);
    const std::string fullEffort = cluster::effort_label(s.spec.effort, this->_manager.config().effort, s.spec.backend, s.modelUsed);
    const std::string badge = cluster::background_badge(s, this->jobsNow_(), true);
    const std::string agents = badge.empty() ? std::string() : "  " + badge;
    std::string model, effort, mode, path, where;
    for (int level = 0; level <= 5; ++level) {
        const std::function<std::string(std::string)> plain = [](std::string text) {return text.ends_with(" (default)") ? text.substr(0, text.size() - 10) : text;};
        model = level >= 1 ? plain(fullModel) : fullModel;
        if (level >= 4 && model.find('/') != std::string::npos) model = model.substr(model.find('/') + 1);
        effort = level >= 1 ? plain(fullEffort) : fullEffort;
        mode = "mode " + (level >= 2 ? this->short_mode_(s.spec.mode) : s.spec.mode);
        path = level >= 5 ? std::string() : level >= 3 ? std::filesystem::path(cluster::expand_home(s.spec.cwd)).filename().string() : cluster::short_path(s.spec.cwd);
        where = this->whereOf_(s);
        if (level >= 3 && where.find(" · " + this->_host) != std::string::npos) where = where.substr(0, where.find(" · " + this->_host)); // the branch only
        const int rest = ftxui::string_width(" " + s.spec.name + " " + " " + cluster::kind_style(s.spec).icon + " " + cluster::kind_style(s.spec).label + " " + " " + std::string(cluster::background_busy(s) ? "~_~ background" : cluster::state_name(s.state)) + " " + model + "  " + auth + "  " + effort + "  "
            + mode + agents + "  " + where + " ");
        if (rest + ftxui::string_width(path) <= width) break;
        // the folder shortened first, from its start (its end is what tells it): the rest kept whole while it still says something
        if (level < 5 && width - rest >= 18) {
            path = this->fit_path_(path, width - rest);
            break;
        }
    }
    const cluster::KindStyle kind = cluster::kind_style(s.spec); // its kind: a small badge in its colour after its name
    const ftxui::Color kindColor = ftxui::Color::RGB(static_cast<std::uint8_t>(kind.r), static_cast<std::uint8_t>(kind.g), static_cast<std::uint8_t>(kind.b));
    ftxui::Elements left = {
        ftxui::text(" " + s.spec.name + " ") | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.accent),
        ftxui::text(" " + kind.icon + " " + kind.label + " ") | ftxui::color(this->_theme.bg) | ftxui::bgcolor(kindColor),
        // run while asleep (turned on by the user): always in sight while on
        this->_manager.stayAwake() ? this->tap_(ftxui::text(" ☾ awake ") | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.warn), 0,
            [this]() {this->run_({"awake", "", "", "", false}, "");}) : ftxui::emptyElement(),
        cluster::background_busy(s) ? ftxui::text(" ~_~ background ") | ftxui::color(this->_theme.busy)
            : ftxui::text(" " + std::string(cluster::state_name(s.state)) + " ") | ftxui::color(s.state == cluster::State::Error ? this->_theme.error : this->_theme.text),
        this->tap_(ftxui::text(model) | ftxui::color(this->_theme.muted), 0, [this]() {this->pick_("model:");}),
        // how it is billed: api (an API key, per token) | auth (a login, a subscription) | local; its thinking and mode; each one a click away
        this->tap_(ftxui::text("  " + auth) | ftxui::bold | ftxui::color(auth == "api" ? this->_theme.warn : this->_theme.ok), 0, [this]() {this->pick_("backend:");}),
        this->tap_(ftxui::text("  " + effort) | ftxui::color(this->_theme.muted), 0, [this]() {this->pick_("effort:");}),
        this->tap_(ftxui::text("  " + mode) | ftxui::color(s.spec.mode == "bypassPermissions" || s.spec.mode == "dontAsk" ? this->_theme.warn : this->_theme.muted), 0,
            [this]() {this->pick_("mode:");}),
        agents.empty() ? ftxui::emptyElement() : this->tap_(ftxui::text(agents) | ftxui::color(this->_theme.accent), 0, [this]() {this->openAgents_();}),
        ftxui::filler(),
        ftxui::text("  "), // the folder never glued to what is before it
        // where it runs: its folder (a click opens it), the computer, its branch, its process
        this->tap_(ftxui::text(path) | ftxui::color(this->_theme.muted), 0, [this, cwd = s.spec.cwd]() {
            if (const std::string why = this->programRefused_(); !why.empty()) {
                this->status_(why, true);
                return;
            }
            cluster::open_folder(cluster::expand_home(cwd));
            this->status_("opened " + cluster::short_path(cwd));
        }),
        ftxui::text(where + " ") | ftxui::color(this->_theme.muted) | ftxui::dim,
    };
    ftxui::Element head = ftxui::hbox(std::move(left));
    if (!s.warning.empty() && cluster::now() - s.warningAt < 60) // a problem of its interfaces (two prompts at once...)
        head = ftxui::vbox({head, ftxui::text(" ⚠ " + cluster::one_line(s.warning, 200)) | ftxui::color(this->_theme.warn)});
    if (!s.lastError.empty())
        return ftxui::vbox({head, ftxui::hbox({ftxui::text(" " + cluster::one_line(s.lastError, 180)) | ftxui::color(this->_theme.error),
            cluster::resumable(s) == "continue" || cluster::resumable(s) == "failed" ? this->tap_(ftxui::text("  " + this->_manager.config().keys.at("resume")
                + (cluster::resumable(s) == "failed" ? " retry" : " continue")) | ftxui::color(this->_theme.accent), 0,
                [this]() {(void)this->shortcut_("resume");}) : ftxui::emptyElement()})});
    if (!s.remoteUrl.empty() || !s.bridgeState.empty())
        return ftxui::vbox({head, ftxui::text(" Remote Control " + (s.bridgeState.empty() ? std::string("on") : s.bridgeState) + (s.remoteUrl.empty() ? std::string() : ": " + s.remoteUrl)
            + "  (live on claude.ai and here)") | ftxui::color(this->_theme.accent)});
    return head;
}

ftxui::Element cluster::tty_ui::TtyUi::permission_(const cluster::Snapshot& s)
{
    if (s.permissions.empty()) return ftxui::emptyElement();
    const cluster::Permission& p = s.permissions.front();
    const cluster::Config& c = this->_manager.config();
    const std::string id = s.spec.id;
    // its answers clicked (on this session, the one shown or not)
    const std::function<ftxui::Element(const std::string&, const std::string&)> answer = [&](const std::string& label, const std::string& action) {
        return this->tap_(ftxui::text(label) | ftxui::color(this->_theme.muted), 0, [this, id, action]() {
            this->_active = id;
            if (action == "global") (void)this->shortcut_("global");
            else this->run_({action, "", "", "", false}, "");
        });
    };
    const std::function<ftxui::Element(void)> dot = [this]() {return ftxui::text(" · ") | ftxui::color(this->_theme.muted);}; // new each time: drawn once
    if (p.tool == "AskUserQuestion") {
        // its popup with a session at it (the global answering, the one asking rewriting): that session's turn, live
        const std::optional<cluster::Ask> open = this->_manager.asking().current();
        const std::vector<std::string> work = open && open->requestId == p.requestId ? cluster::ask_work(*open) : std::vector<std::string>();
        if (!work.empty()) this->_spinning = true;
        return ftxui::hbox({ftxui::text(" question ") | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.accent),
            ftxui::text(" " + cluster::one_line(p.description, work.empty() ? 100 : 60) + " ") | ftxui::color(this->_theme.text), ftxui::filler(),
            work.size() > 1 ? ftxui::text((open->global ? "⟲ the global session: " : "⟲ " + open->name + " rewrites them: ") + cluster::one_line(work[1], 60))
                | ftxui::color(this->_theme.ok)
            : c.questionsToGlobal && s.spec.id != GLOBAL_ID ? answer("answer it on the global session (" + c.keys.at("global") + ")", "global")
                : ftxui::text("its popup: shown on this session") | ftxui::color(this->_theme.muted), dot(),
            answer(c.keys.at("deny") + " decline ", "deny")}) | ftxui::bgcolor(this->_theme.surface);
    }
    ftxui::Element bar = ftxui::hbox({
        ftxui::text(p.safety ? " safety check " : " permission ") | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(p.safety ? this->_theme.error : this->_theme.warn),
        ftxui::text(" " + p.tool + ": " + cluster::one_line(p.description, 80) + " ") | ftxui::color(this->_theme.text),
        ftxui::filler(),
        answer(c.keys.at("allow") + (p.safety ? " run it anyway" : " allow"), "allow"), dot(),
        answer(c.keys.at("deny") + (p.safety ? " leave it " : " deny"), "deny"),
        p.safety ? ftxui::emptyElement() : ftxui::hbox({dot(), answer("always ", "always")}),
    }) | ftxui::bgcolor(this->_theme.surface);
    if (p.reason.empty()) return bar;
    return ftxui::vbox({bar, ftxui::text("  why: " + cluster::one_line(p.reason, 200)) | ftxui::color(this->_theme.muted) | ftxui::bgcolor(this->_theme.surface)});
}

ftxui::Element cluster::tty_ui::TtyUi::session_(const cluster::Snapshot& s, const int width, const int height, const bool compact)
{
    ftxui::Element panels = compact ? ftxui::emptyElement() : this->panels_(s, height - 2);
    const int panelWidth = compact || s.spec.panels.empty() ? 0 : 37;
    // the transcript gets the rows left by its header (a warning, the error, Remote Control under it) and the bar of its question (its
    // reason under it): its last ones (the turn going on) never under them
    ftxui::Element header = this->header_(s, compact, width);
    ftxui::Element asked = this->permission_(s);
    header->ComputeRequirement();
    asked->ComputeRequirement();
    int bodyHeight = std::max(3, height - 1 - header->requirement().min_y - asked->requirement().min_y);
    // the pinned item: at most a third of the room, the transcript keeps the rest
    std::pair<ftxui::Element, int> pinned = compact ? std::pair<ftxui::Element, int>{ftxui::emptyElement(), 0} : this->pin_(s, width, std::min(bodyHeight / 3 + 3, bodyHeight - 4));
    bodyHeight = std::max(3, bodyHeight - pinned.second);
    ftxui::Element transcriptView = this->transcript_(s, width - panelWidth, bodyHeight, compact);
    if (s.spec.global && (s.state == cluster::State::Starting || s.state == cluster::State::Error) && s.warning.starts_with("global session ")) {
        // the global session is not running yet (loading, started again after a crash, waiting for the answer to the previous-run question): a popup in the
        // middle of its transcript (not of the panels beside it), never a small line in a corner
        this->_spinning = true;
        static const std::array<const char*, 10> turn = {"⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"};
        const bool failing = s.state == cluster::State::Error;
        const std::string what = s.warning.substr(15);
        ftxui::Element popup = ftxui::vbox({ftxui::text(std::string(" ") + turn[static_cast<std::size_t>(now_ms_() / 100 % 10)] + " Global session") | ftxui::bold
                | ftxui::color(failing ? this->_theme.warn : this->_theme.accent), ftxui::text(""),
            ftxui::text(" " + what + " ") | ftxui::color(this->_theme.text),
            ftxui::text(""), ftxui::text(failing ? " it is started again by itself (every few seconds) " : " the other sessions are available meanwhile ") | ftxui::color(this->_theme.muted) | ftxui::dim})
            | ftxui::borderRounded | ftxui::color(failing ? this->_theme.warn : this->_theme.accent) | ftxui::bgcolor(this->_theme.surface) | ftxui::clear_under
            | ftxui::center;
        transcriptView = ftxui::dbox({transcriptView, popup});
    }
    const ftxui::Element view = ftxui::vbox({
        header,
        ftxui::separatorLight() | ftxui::color(this->_theme.border),
        ftxui::hbox({transcriptView | ftxui::flex, panelWidth ? ftxui::separatorLight() | ftxui::color(this->_theme.border) : ftxui::emptyElement(), panels}) | ftxui::flex,
        std::move(pinned.first),
        asked,
    });
    return view;
}

std::pair<ftxui::Element, int> cluster::tty_ui::TtyUi::pin_(const cluster::Snapshot& s, const int width, const int room)
{
    // the pinned item of the session, above the prompt: its title (a click folds it) and Unpin, then the item as the transcript draws it (live:
    // a checklist ticks, a form fills), scrolled inside when it is taller than the room; the height taken
    const cluster::Json block = cluster::display_pinned(s);
    if (!block.is_object() || room < 5 || width < 20) return {ftxui::emptyElement(), 0};
    const std::string sid = s.spec.id;
    const bool folded = s.spec.pinFolded;   // the view of its kind (every session of it folds with it)
    const std::string title = s.spec.pin.value("title", std::string("pinned"));
    ftxui::Element head = ftxui::hbox({
        this->tap_(ftxui::text(std::string(folded ? "▸ " : "▾ ") + "📌 " + cut_(title, static_cast<std::size_t>(std::max(10, width - 24)))) | ftxui::bold | ftxui::color(this->_theme.accent), 0,
            [this, sid, folded]() {
                try {
                    this->_manager.pinFold(sid, !folded);
                } catch (const utils::exception::IException& e) {
                    this->status_(e.info(), true);
                }
            }),
        ftxui::filler(),
        this->tap_(ftxui::text(" Unpin ") | ftxui::color(this->_theme.muted), 0, [this, sid]() {
            try {
                this->_manager.unpin(sid);
                this->status_("unpinned");
            } catch (const utils::exception::IException& e) {
                this->status_(e.info(), true);
            }
        })});
    if (folded) return {ftxui::vbox({head}) | ftxui::borderRounded | ftxui::color(this->_theme.border), 3};
    cluster::Snapshot item;
    item.spec.id = "pin:" + sid;
    item.state = cluster::State::Idle;
    if (block.contains("role")) item.entries.push_back({block.value("role", std::string()) == "user" ? cluster::EntryKind::User : block.value("role", std::string()) == "system"
        ? cluster::EntryKind::System : cluster::EntryKind::Assistant, block.value("text", std::string()), "", 0});
    else item.entries.push_back({cluster::EntryKind::Display, block.dump(-1, ' ', false, cluster::JSON_LENIENT), "", s.spec.pin.value("at", std::int64_t{0})});
    const int inner = std::min(width - 2, 200);
    const int most = room - 3;   // the border and the title
    ftxui::Element body = this->transcript_(item, inner, most, false, sid);
    int rows = std::min(static_cast<int>(this->_transcriptLines), most);
    if (static_cast<int>(this->_transcriptLines) > most) {
        body = this->transcript_(item, inner, most - 1, false, sid);   // its "more lines" mark below
        rows = most;
    }
    rows = std::max(1, rows);
    return {ftxui::vbox({head, std::move(body) | ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, rows)}) | ftxui::borderRounded | ftxui::color(this->_theme.border), rows + 3};
}

ftxui::Element cluster::tty_ui::TtyUi::body_(const int width, const int height)
{
    this->_listBox = ftxui::Box{0, -1, 0, -1};   // drawn again below when the layout shows them
    this->_gridBox = ftxui::Box{0, -1, 0, -1};
    const std::vector<cluster::Snapshot>& list = this->sessions_();
    const bool tasksShown = this->_active == TASKS_ID; // the Tasks session: its view in place of a transcript
    if (list.empty() && tasksShown) return this->tasksView_(width, height); // no session yet: its tasks, its schedules still
    if (list.empty()) return ftxui::text("no session: " + this->_manager.config().keys.at("new_session") + " to start one") | ftxui::center | ftxui::flex;
    auto it = std::find_if(list.begin(), list.end(), [&](const cluster::Snapshot& s) {return s.spec.id == this->_active;});
    if (it == list.end()) {
        if (!tasksShown) this->_active = list.front().spec.id;
        it = list.begin();
    }
    const std::string layout = this->_manager.ui("layout", this->_manager.config().layout);
    if (cluster::simple_on(this->_manager)) return this->simpleBody_(width, height, list);

    if (layout == "grid" && !list.empty()) {
        // as many columns as the cells keep their minimum size, the rows that do not fit scroll
        const int count = static_cast<int>(list.size()) + 1; // the sessions, then the Tasks as a cell like the others
        const int maxColumns = std::max(1, width / GRID_MIN_WIDTH);
        const int maxRows = std::max(1, height / GRID_MIN_HEIGHT);
        int columns = std::min(maxColumns, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count)))));
        while ((count + columns - 1) / columns > maxRows && columns < maxColumns)
            ++columns;
        const int total = (count + columns - 1) / columns;
        const bool scrolls = total > maxRows;
        const int visible = scrolls ? std::max(1, (height - 1) / GRID_MIN_HEIGHT) : total;   // a line kept for the rows indicator
        const int cellWidth = width / columns - 2;
        const int cellHeight = (height - (scrolls ? 1 : 0)) / visible - 2;
        const int outerWidth = width / columns;     // every cell exactly its share, whatever its content
        const int outerHeight = cellHeight + 2;
        this->_gridColumns = columns;
        this->_gridVisible = visible;
        this->_gridRows = total;
        const auto at = std::find_if(list.begin(), list.end(), [&](const cluster::Snapshot& s) {return s.spec.id == this->_active;});
        const int activeRow = tasksShown ? (count - 1) / columns : at == list.end() ? 0 : static_cast<int>(at - list.begin()) / columns;
        if (this->_gridSeen != this->_active) { // the focus moved: its row in view
            if (activeRow < this->_gridFirst) this->_gridFirst = activeRow;
            else if (activeRow >= this->_gridFirst + visible) this->_gridFirst = activeRow + 1 - visible;
            this->_gridSeen = this->_active;
        }
        this->_gridFirst = std::clamp(this->_gridFirst, 0, total - visible);
        std::vector<ftxui::Elements> grid;
        for (std::size_t i = static_cast<std::size_t>(this->_gridFirst * columns); i < static_cast<std::size_t>(count) && i < static_cast<std::size_t>((this->_gridFirst + visible) * columns); ++i) {
            if (i % static_cast<std::size_t>(columns) == 0) grid.emplace_back();
            if (i == list.size()) { // the Tasks session: a cell like the sessions
                grid.back().push_back(this->click_(this->tasksView_(cellWidth, cellHeight, true) | ftxui::borderStyled(tasksShown ? ftxui::HEAVY : ftxui::ROUNDED)
                    | ftxui::color(tasksShown ? this->_theme.accent : this->_theme.border) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, outerWidth)
                    | ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, outerHeight), 0, [this]() {
                        if (this->_active == TASKS_ID) return false;
                        this->_active = TASKS_ID;
                        return true;
                    }) | ftxui::flex);
                continue;
            }
            const bool active = list[i].spec.id == this->_active;
            const std::string id = list[i].spec.id;
            // the first cell of a tree / of the annexes: its bar on its first line
            const std::string head = i < this->_shownHeads.size() ? this->_shownHeads[i] : std::string();
            ftxui::Element cell = head.empty() ? this->session_(list[i], cellWidth, cellHeight, true)
                : ftxui::vbox({this->groupBar_(head, cellWidth), this->session_(list[i], cellWidth, std::max(1, cellHeight - 1), true)});
            // clicked: shown (the one shown: its text selected as usual)
            grid.back().push_back(this->click_(std::move(cell) | ftxui::borderStyled(active ? ftxui::HEAVY : ftxui::ROUNDED)
                | ftxui::color(active ? this->_theme.accent : this->_theme.border) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, outerWidth)
                | ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, outerHeight), 0, [this, id]() {
                    if (this->_active == id) return false;
                    this->_active = id;
                    return true;
                }) | ftxui::flex);
        }
        while (grid.back().size() < static_cast<std::size_t>(columns)) grid.back().push_back(ftxui::filler());
        ftxui::Element cells = ftxui::gridbox(grid) | ftxui::flex;
        if (!scrolls) return cells;
        const int first = this->_gridFirst;
        ftxui::Elements bar = {
            this->tap_(ftxui::text(" ▲ ") | ftxui::bold | ftxui::color(first > 0 ? this->_theme.accent : this->_theme.muted), 0, [this]() {--this->_gridFirst;}),
            this->tap_(ftxui::text(" ▼ ") | ftxui::bold | ftxui::color(first + visible < total ? this->_theme.accent : this->_theme.muted), 0, [this]() {++this->_gridFirst;}),
            ftxui::text(" rows " + std::to_string(first + 1) + "-" + std::to_string(first + visible) + " of " + std::to_string(total) + " · " + std::to_string(count)
                + " sessions" + (first > 0 ? " · ↑ more" : "") + (first + visible < total ? " · ↓ more" : "")
                + " · wheel / Alt+PageUp / Alt+PageDown scroll (Ctrl+wheel: the transcript)") | ftxui::color(this->_theme.muted) | ftxui::dim,
        };
        return ftxui::vbox({cells, ftxui::hbox(std::move(bar)) | ftxui::bgcolor(this->_theme.surface)}) | ftxui::flex | ftxui::reflect(this->_gridBox);
    }
    // list + active panel
    ftxui::Elements rows = {ftxui::text(" Sessions") | ftxui::bold | ftxui::color(this->_theme.accent), ftxui::text("")};
    const int clip = this->clip_();
    rows.push_back(this->tasksRow_(tasksShown, clip)); // the Tasks session first
    // more sessions than the room: the ones around the one shown (2 lines each)
    const bool grouped = this->grouped_();
    std::set<std::string> categories;
    std::size_t labelled = 0;   // the sessions with a third line (their chips)
    for (const cluster::Snapshot& s: list) {
        categories.insert(s.spec.global ? std::string("\x01") : s.spec.category);
        labelled += s.spec.category.empty() && s.spec.tags.empty() ? 0 : 1;
    }
    const std::vector<std::string>& heads = this->_shownHeads;  // the bars of the trees and of the annexes
    const std::size_t bars = static_cast<std::size_t>(std::count_if(heads.begin(), heads.end(), [](const std::string& h) {return !h.empty();}));
    const std::size_t spare = (grouped ? categories.size() : 0) + labelled / 2 + bars;   // the lines taken by the headers and the chips, on average
    // the room really there: the height the list had in the last frame (the chrome around it taken off), else the estimate
    const int measured = this->_listBox.y_max - this->_listBox.y_min + 1;
    const int usable = measured > 6 && measured <= height ? measured - 4 : height - 6; // the title, the Tasks row and the two "more" lines
    const std::size_t room = static_cast<std::size_t>(std::max<int>(1, (usable - static_cast<int>(spare)) / 2));
    const std::size_t at = static_cast<std::size_t>(it - list.begin());
    this->_listRoom = room;
    if (this->_listSeen != this->_active) { // the selection moved: its row in view (the wheel scrolls freely until then)
        if (at < this->_listFirst) this->_listFirst = at;
        else if (at >= this->_listFirst + room) this->_listFirst = at + 1 - room;
        this->_listSeen = this->_active;
    }
    this->_listFirst = list.size() <= room ? 0 : std::min(this->_listFirst, list.size() - room);
    const std::size_t first = this->_listFirst;
    if (first > 0) rows.push_back(ftxui::text(" ↑ " + std::to_string(first) + " more") | ftxui::color(this->_theme.muted) | ftxui::dim);
    const cluster::Taxonomy taxonomy = this->_manager.taxonomy();
    for (std::size_t i = first; i < list.size() && i < first + room; ++i) {
        const std::string head = i < heads.size() ? heads[i] : std::string();
        if (!head.empty()) // a tree (its global's name), the annexes: a bar over its first session
            rows.push_back(this->groupBar_(head, 29));
        const bool root = cluster::kind_of(list[i].spec) == cluster::SessionKind::Global;
        if (grouped && !root) {
            // the heads of the taxonomy: the levels of its path the previous session did not have, one line each, nested (none: "no category")
            const std::vector<std::string> path = taxonomy.group(list[i].spec);
            const std::vector<std::string> before = i == first || !head.empty() || cluster::kind_of(list[i - 1].spec) == cluster::SessionKind::Global
                ? std::vector<std::string>{"\x01"} : taxonomy.group(list[i - 1].spec);
            if (path != before)
                for (std::size_t depth = path.empty() ? 0: cluster::Taxonomy::common_prefix(before, path); depth < std::max<std::size_t>(path.size(), 1); ++depth) {
                    const std::string node = depth < path.size() ? path[depth] : std::string();
                    rows.push_back(ftxui::text(std::string(1 + 2 * depth, ' ') + "▾ " + (node.empty() ? std::string("no category") : cluster::one_line(node, 20))) | ftxui::bold
                        | ftxui::color(node.empty() ? this->_theme.muted : this->chip_color_(node)));
                }
        }
        rows.push_back(this->sessionRow_(list[i], list[i].spec.id == this->_active, clip));
    }
    if (first + room < list.size()) rows.push_back(ftxui::text(" ↓ " + std::to_string(list.size() - first - room) + " more") | ftxui::color(this->_theme.muted) | ftxui::dim);
    return ftxui::hbox({
        ftxui::vbox(std::move(rows)) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, LIST_WIDTH) | ftxui::yframe | this->clipBox_(clip) | ftxui::reflect(this->_listBox),
        ftxui::separatorLight() | ftxui::color(this->_theme.border),
        (tasksShown ? this->tasksView_(width - LIST_WIDTH - 1, height) : this->session_(*it, width - LIST_WIDTH - 1, height, false)) | ftxui::flex,
    });
}

ftxui::Element cluster::tty_ui::TtyUi::render_(void)
{
    const SlowLog slow("frame", this->_mode == Mode::Palette ? " (palette)" : "");
    this->shownRefresh_();
    const ShownHold hold(this->_shownDepth);
    if (this->_manager.config().reload()) this->theme_();
    if (!this->_restoreAsked && this->_mode == Mode::Normal && this->_manager.replica() && this->_manager.restorable()) {
        this->_restoreAsked = true; // the core waits for this answer (asked after the first sync): never a global session loading forever
        this->_mode = Mode::Restore;
    }
    this->askCheck_();
    this->improveTick_();
    this->askFieldSync_(); // the answer on Other / the chat of the question shown: in the editor of the prompt, drawn in its popup
    this->_clicks.clear();  // made again by this drawing
    this->_rowSessions.clear();
    // the face of the app (>_< running, •_• waiting on you...): in the bar, the title of the terminal, the dock
    const cluster::AppFace face = this->_manager.appFace(this->_app.voice->listening());
    const std::string title = std::string("(") + cluster::face_text(face.face) + ") " + (face.badge > 0 ? std::to_string(face.badge) + " · " : "") + cluster::display_name();
    if (title != this->_title) {
        this->_title = title;
        std::cout << "\x1b]0;" << title << "\x07" << std::flush;
    }
    this->_fieldsDrawn.clear(); // the fields of this frame only: a popup closed takes no click, the list never grows
    if (!this->_webTty) cluster::dock_badge(face.badge, face.urgent); // the dock of the computer: the interfaces that are on it
    const ftxui::Dimensions size = ftxui::Terminal::Size();
    const std::string layout = this->_manager.ui("layout", this->_manager.config().layout);
    const std::vector<cluster::Notice> notices = this->_manager.notices(1);
    std::string status = this->_status;
    bool error = this->_statusError;
    if (!notices.empty() && notices.back().time > this->_statusTime) {
        status = cluster::one_line(notices.back().text, 160);
        error = notices.back().error;
    }
    const cluster::Config& c = this->_manager.config();
    const bool simple = cluster::simple_on(this->_manager);
    if (status.empty() && simple)
        status = "←↑↓→ " + this->sw_("k_choose") + " · Enter " + this->sw_("k_open") + " · " + c.keys.at("allow") + " " + this->sw_("allow") + " · " + c.keys.at("deny") + " "
            + this->sw_("not_now") + " · " + c.keys.at("new_session") + " " + this->sw_("nt_title") + " · " + c.keys.at("settings") + " " + this->sw_("settings") + " · "
            + c.keys.at("stats") + " " + this->sw_("stats") + " · Esc " + this->sw_("back") + " · " + c.keys.at("quit") + " " + this->sw_("k_quit");
    else if (status.empty() && layout == "grid")
        status = "grid: ←↑↓→ between the cells (empty prompt; Alt+arrows always) · " + c.keys.at("grid_open") + " or Enter (empty prompt) opens the session in the list";
    const std::optional<cluster::WebStatus> webState = cluster::web_status(this->_manager);
    const std::string web = webState ? cluster::web_line(*webState) : "";

    // its keys clicked too
    const std::function<ftxui::Element(const std::string&, const std::string&)> key = [&](const std::string& label, const std::string& action) {
        return this->tap_(ftxui::text(label) | ftxui::color(this->_theme.muted), 0, [this, action]() {(void)this->shortcut_(action);});
    };
    const std::function<ftxui::Element(void)> dot = [this]() {return ftxui::text(" · ") | ftxui::color(this->_theme.muted);}; // new each time: drawn once
    // the keys on the right: whole or not at all (a narrow terminal drops the least useful first, never a key cut in the middle)
    const std::string modeLabel = this->_mode == Mode::Graph ? std::string(this->_graphHub ? "hub" : "graph") : this->_mode == Mode::Tree ? std::string("tree")
        : this->_mode == Mode::Vision ? std::string("vision") : layout == "grid" ? std::string("grid") : std::string("list");
    struct Hint {
        std::string label;
        std::string action;
        int rank;   // kept first: the lower
    };
    std::vector<Hint> wanted = {{simple ? c.keys.at("stats") + " " + this->sw_("stats") : c.keys.at("palette") + " palette", simple ? "stats" : "palette", 0},
        {c.keys.at("settings") + " " + (simple ? this->sw_("settings") : std::string("settings")), "settings", 2}};
    if (!simple) {
        wanted.push_back({c.keys.at("next_session") + "/" + c.keys.at("prev_session") + " session", "next_session", 5});
        wanted.push_back({c.keys.at("global") + " global", "global", 4});
    }
    wanted.push_back({c.keys.at("new_session") + " " + (simple ? this->sw_("nt_title") : std::string("new")), "new_session", 3});
    wanted.push_back({c.keys.at("quit") + " " + (simple ? this->sw_("k_quit") : std::string("quit")), "", 1});
    const std::size_t leftWidth = width_(std::string(" ") + cluster::face_text(face.face) + " " + cluster::display_name() + " ") + width_(" " + modeLabel)
        + width_(" · " + this->_manager.ui("style", c.style) + (this->_manager.remote() ? " · remote" : "")) + (cluster::demo_enabled() ? 6 : 0) + 6;
    std::size_t hintRoom = static_cast<std::size_t>(std::max(0, size.dimx)) > leftWidth ? static_cast<std::size_t>(size.dimx) - leftWidth : 0;
    std::vector<const Hint*> byRank;
    for (const Hint& hint: wanted)
        byRank.push_back(&hint);
    std::sort(byRank.begin(), byRank.end(), [](const Hint* a, const Hint* b) {return a->rank < b->rank;});
    std::set<const Hint*> kept;
    for (const Hint* hint: byRank) {
        const std::size_t need = width_(hint->label) + 3;
        if (need > hintRoom) break;
        hintRoom -= need;
        kept.insert(hint);
    }
    ftxui::Elements hintRow;
    for (const Hint& hint: wanted) {
        if (!kept.contains(&hint)) continue;
        if (!hintRow.empty()) hintRow.push_back(dot());
        hintRow.push_back(hint.action.empty() ? ftxui::text(hint.label) | ftxui::color(this->_theme.muted) : key(hint.label, hint.action));
    }
    hintRow.push_back(ftxui::text(" "));
    const ftxui::Element hints = ftxui::hbox(std::move(hintRow));
    ftxui::Element top = ftxui::hbox({
        this->tap_(ftxui::text(std::string(" ") + cluster::face_text(face.face) + " " + cluster::display_name() + " ") | ftxui::bold | ftxui::color(this->_theme.bg)
            | ftxui::bgcolor(face.face == cluster::Face::Waiting ? this->_theme.warn : this->_theme.accent), 0,
            [this]() {(void)this->shortcut_("settings");}),
        cluster::demo_enabled() ? ftxui::text(" DEMO ") | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.warn) : ftxui::emptyElement(),
        this->updateMark_(),
        this->askChip_(),
        simple ? ftxui::emptyElement() : key(" " + modeLabel, "layout"),
        ftxui::text(" · " + this->_manager.ui("style", c.style) + (this->_manager.remote() ? " · remote" : "")) | ftxui::color(this->_theme.muted),
        ftxui::filler(),
        hints,
    });
    // the web access under it: its state (● someone connected, ○ open, nobody), its address, its code, the mean ping; a click: the
    // code copied; devices: their list
    const bool webUsed = !web.empty() && std::any_of(webState->devices.begin(), webState->devices.end(), [](const cluster::WebDevice& d) {return d.state == "connected";});
    ftxui::Element webRow = web.empty() ? ftxui::emptyElement() : ftxui::hbox({
        ftxui::text(webState->on ? (webUsed ? " ● " : " ○ ") : " ✕ ") | ftxui::bold | ftxui::color(!webState->on ? this->_theme.error : webUsed ? this->_theme.ok : this->_theme.accent),
        this->tap_(ftxui::text(web + " ") | ftxui::bold | ftxui::color(this->_theme.accent), 0, [this, webState]() {
            // its code copied (ready to paste in the page): the clipboard of the desktop, the terminal's (OSC 52: over ssh too)
            std::string digits;
            for (const char c: webState->pin)
                if (c >= '0' && c <= '9') digits += c;
            const bool desktop = this->copy_(digits);
            if (!this->_webTty) osc_copy_(digits);
            this->status_("web: code " + webState->pin + " copied" + (desktop ? "" : " (terminal clipboard)"));
        }),
        !webState->on ? ftxui::emptyElement() : this->tap_(ftxui::text(" devices › ") | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.accent), 0,
            [this]() {
                this->_webPicked.clear();
                this->_webCursor = 0;
                this->_webConfirm.clear();
                this->_mode = Mode::WebDevices;
            }),
    });
    // the global session asked to show a session (ui_focus); the style may have changed (ui_style)
    if (this->_manager.raiseRequest() != this->_raiseSeen) { // a notification clicked: this terminal to the front (X11), else marked
        this->_raiseSeen = this->_manager.raiseRequest();
        static const char* windowId = std::getenv("WINDOWID");
        if (!this->_webTty && windowId != nullptr && *windowId != '\0' && cluster::has_command("wmctrl")) cluster::detach({"wmctrl", "-i", "-a", windowId});
        std::cout << "\a" << std::flush; // the bell: the terminal asks for the attention (its urgency hint)
    }
    const std::pair<std::uint64_t, std::string> focus = this->_manager.focusRequest();
    if (focus.first != this->_focusSeen) {
        this->_focusSeen = focus.first;
        if (this->_manager.snapshot(focus.second)) this->_active = focus.second;
    }
    this->_manager.noteActive(this->_active);
    if (this->_manager.ui("style", this->_manager.config().style) != this->_styleSeen) {
        this->_styleSeen = this->_manager.ui("style", this->_manager.config().style);
        this->theme_();
    }
    this->_views.clear(); // filled again by the transcripts drawn
    this->_animating = false;
    this->_spinning = false;
    this->_reveal.frameStart();
    // the editor holding the answer on Other / the chat of a question (drawn in its popup): the prompt typed waits aside
    ftxui::Element input = this->_askEdit.empty() ? this->prompt_(size.dimx) : ftxui::hbox({ftxui::text(" › ") | ftxui::color(this->_theme.accent) | ftxui::bold,
        ftxui::text(cluster::trim(this->_askEditSaved.text).empty() ? "answering the question above" : "your prompt waits aside, back once the question is left")
        | ftxui::color(this->_theme.muted) | ftxui::dim, ftxui::filler()});
    // the bottom line: the status / the last notice on the left, cut to the room left by the web access on the right
    const int webWidth = web.empty() ? 0 : ftxui::string_width(web) + 4 + (webState->on ? 11 : 0);
    const std::size_t room = static_cast<std::size_t>(std::max(10, size.dimx - webWidth - 3));
    ftxui::Element bottom = ftxui::hbox({ftxui::text(" " + cluster::one_line(status, room)) | ftxui::color(error ? this->_theme.error : this->_theme.muted),
        ftxui::filler(), webRow});
    // the transcript gets the rows left by what is under it (the voice bar, the completion, the chips of the images, a prompt of
    // several lines): its last ones (the turn going on) never under them
    ftxui::Element voiceBar = this->voice_();
    ftxui::Element completion = this->completion_();
    ftxui::Element chips = this->images_();
    int under = 1; // the separator
    for (const ftxui::Element& part: {top, voiceBar, completion, chips, input, bottom}) {
        part->ComputeRequirement();
        under += part->requirement().min_y;
    }
    const int bodyHeight = std::max(3, size.dimy - under);
    ftxui::Element document = ftxui::vbox({
        top,
        this->body_(size.dimx, bodyHeight) | ftxui::flex,
        voiceBar,
        completion,
        ftxui::separatorLight() | ftxui::color(this->_theme.border),
        chips,
        input,
        bottom,
    }) | ftxui::color(this->_theme.text) | ftxui::bgcolor(this->_theme.bg);
    if (this->_reveal.active()) this->_animating = true;
    // the box of the scan over any screen (started from the settings, the palette, the question at start); its end
    // in the status line too
    const std::optional<std::pair<cluster::MachineProgress, std::int64_t>> last = this->_manager.machineProgress();
    if (last && last->first.done && last->first.id != this->_scanReported) {
        this->_scanReported = last->first.id;
        this->status_("map of this computer written: " + std::to_string(last->first.repos) + " repositories");
        if (this->_note.starts_with("mapping")) this->_note = this->_status;
    }
    const std::optional<cluster::MachineProgress> scan = this->scanShown_();
    // Normal: the note of a sub-session whose question waits on the global session (modal_, empty else)
    // a popup opened from the settings: over them (Esc: back to their page, their line)
    ftxui::Element screen = this->_mode == Mode::Settings ? this->settings_(size) : this->overSettings_() ? ftxui::dbox({this->settings_(size), this->modal_()})
        : this->_mode == Mode::Graph ? ftxui::vbox({top, this->graph_(ftxui::Dimensions{size.dimx, std::max(5, size.dimy - 1)}) | ftxui::flex})
        | ftxui::color(this->_theme.text) | ftxui::bgcolor(this->_theme.bg) : this->_mode == Mode::Tree ? ftxui::vbox({top, this->tree_(ftxui::Dimensions{size.dimx, std::max(5, size.dimy - 1)}) | ftxui::flex})
        | ftxui::color(this->_theme.text) | ftxui::bgcolor(this->_theme.bg) : this->_mode == Mode::Vision ? ftxui::vbox({top, this->vision_(ftxui::Dimensions{size.dimx, std::max(5, size.dimy - 1)}) | ftxui::flex})
        | ftxui::color(this->_theme.text) | ftxui::bgcolor(this->_theme.bg) : ftxui::dbox({document, this->modal_()});
    // a long operation: its popup over the screen (its spinner turning); one running: redrawn (its popup at 0.4 s)
    if (this->_manager.progressActive()) this->_spinning = true;
    const std::optional<cluster::Progress> running = this->_manager.progress();
    const bool busy = running && running->id != this->_progressHidden;
    if (busy) screen = ftxui::dbox({screen, this->progressBox_(*running)});
    // what failed of what the user did: over everything (OK / Retry), once its progress popup is gone (one after the other)
    if (const std::vector<cluster::Failure> failed = this->_manager.failures(); !failed.empty() && !busy) screen = ftxui::dbox({screen, this->failureBox_(failed)});
    if (!scan) return screen;
    this->_spinning = true;
    return ftxui::dbox({screen, this->scanBox_(*scan)});
}

ftxui::Element cluster::tty_ui::TtyUi::updateMark_(void)
{
    // the update on the top bar while it is not done: waiting (what for), or offered and put off (a click: its popup again)
    const cluster::UpgradeOffer offer = this->_manager.upgradeOffer();
    if (offer.started || offer.upgrading)
        return ftxui::text(" ⟳ update → " + (offer.target.empty() ? offer.version : offer.target) + (offer.upgrading ? ": switching" : offer.waiting.empty()
            ? std::string(": saving") : ": waiting for " + cluster::one_line(offer.waiting, 60)) + " ") | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.warn);
    if (offer.version.empty()) return ftxui::emptyElement();
    return this->tap_(ftxui::text(" ⬆ " + offer.version + " installed ") | ftxui::color(this->_theme.accent), 0, [this]() {this->_upgradeLater.clear();});
}

bool cluster::tty_ui::TtyUi::upgradeShown_(void) const
{
    const cluster::UpgradeOffer offer = this->_manager.upgradeOffer();
    // offered; an update waiting already: shown again only for a newer version than the one it goes to
    return !offer.version.empty() && (!offer.started || offer.version != offer.target) && offer.version != this->_upgradeLater && this->_mode == Mode::Normal
        && !this->_manager.link().lost && !offer.upgrading;
}

void cluster::tty_ui::TtyUi::upgrade_(const std::string& action)
{
    try {
        this->status_(this->_manager.upgradeAct(action));
    } catch (const utils::exception::IException& e) {
        this->status_(e.info(), true);
    }
}
