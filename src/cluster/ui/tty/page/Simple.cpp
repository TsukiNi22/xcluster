/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Simple.cpp

File Description:
##  Terminal front-end: the simple mode
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"
#include "cluster/base/Field.hpp"

void cluster::tty_ui::TtyUi::simpleOpen_(const std::string& id)
{
    this->_active = id;
    this->_simplePanel = id != GLOBAL_ID;
}

void cluster::tty_ui::TtyUi::simpleAnswer_(const std::string& behavior)
{
    // an ask of the home answered (the one chosen, else the first)
    if (this->_simpleAskIds.empty()) return;
    const std::size_t at = this->_simpleSel >= 0 && this->_simpleSel < static_cast<int>(this->_simpleAskIds.size()) ? static_cast<std::size_t>(this->_simpleSel) : 0;
    const auto [session, request] = this->_simpleAskIds[at];
    try {
        this->_manager.answer(session, request, behavior);
        const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(session);
        this->status_(this->sw_(behavior == "deny" ? "refused" : "allowed", {{"name", snap ? (snap->spec.global ? this->sw_("assistant") : snap->spec.name) : session}}));
    } catch (const utils::exception::IException& e) {
        this->status_(e.info(), true);
    }
}

ftxui::Element cluster::tty_ui::TtyUi::simpleBody_(const int width, const int height, const std::vector<cluster::Snapshot>& list)
{
    // the home: hello, the counts (a click filters), what needs you, a card per session, a new task; a session opened: on its right
    const cluster::Json s = cluster::simple_json(this->_manager);
    const std::optional<cluster::Ask> question = this->_manager.asking().current();
    const int homeWidth = this->_simplePanel ? std::clamp(width / 2, 34, 70) : width;
    this->_simpleItems.clear();
    this->_simpleAskIds.clear();
    ftxui::Elements col;
    col.push_back(ftxui::text(" " + s.value("greeting", std::string())) | ftxui::bold);
    col.push_back(ftxui::text(" " + s.value("subtitle", std::string())) | ftxui::color(this->_theme.muted));
    col.push_back(ftxui::text(""));
    ftxui::Elements chips = {ftxui::text(" ")};
    const cluster::Json counts = cluster::json_field(s, "counts", cluster::Json::object());
    for (const auto &[kind, word]: std::vector<std::pair<std::string, std::string>>{{"working", "chip_working"}, {"needs", "chip_needs"}, {"done", "chip_done"}}) {
        const int n = counts.value(kind, 0);
        const ftxui::Color color = kind == "working" ? this->_theme.ok : kind == "needs" ? this->_theme.warn : this->_theme.muted;
        const std::string label = " ● " + (n == 1 ? this->sw_(word + "_one") : this->sw_(word, {{"n", std::to_string(n)}})) + " ";
        ftxui::Element chip = ftxui::text(label) | ftxui::bold;
        chip = this->_simpleFilter == kind ? chip | ftxui::color(this->_theme.bg) | ftxui::bgcolor(color) : chip | ftxui::color(n ? color : this->_theme.muted);
        const std::string chosen = kind;
        chips.push_back(this->tap_(chip, 0, [this, chosen]() {this->_simpleFilter = this->_simpleFilter == chosen ? std::string() : chosen;}));
        chips.push_back(ftxui::text(" "));
    }
    col.push_back(ftxui::hbox(std::move(chips)));
    col.push_back(ftxui::text(""));
    // what needs you
    col.push_back(ftxui::text(" " + this->sw_("needs_you")) | ftxui::bold);
    const cluster::Json asks = cluster::json_field(s, "asks", cluster::Json::array());
    int index = 0;
    const std::function<ftxui::Element(ftxui::Element, bool)> frame = [this](ftxui::Element content, const bool chosen) {
        ftxui::Element box = content | ftxui::borderStyled(chosen ? ftxui::HEAVY : ftxui::ROUNDED) | ftxui::color(chosen ? this->_theme.accent : this->_theme.border);
        return chosen ? box | ftxui::select : box; // the home scrolls to the one chosen (no focus: the cursor of the prompt)
    };
    for (const cluster::Json& a: asks) {
        const std::string session = a.value("session", std::string());
        const std::string request = a.value("request_id", std::string());
        this->_simpleAskIds.push_back({session, request});
        const bool chosen = index == this->_simpleSel;
        ftxui::Elements buttons;
        for (const auto &[behavior, word]: std::vector<std::pair<std::string, std::string>>{{"allow", "allow"}, {"always", "always"}, {"deny", "not_now"}}) {
            const std::string b = behavior;
            const int at = index;
            buttons.push_back(this->tap_(ftxui::text(" " + this->sw_(word) + " ") | ftxui::bold | (b == "allow" ? ftxui::color(this->_theme.okInk) | ftxui::bgcolor(this->_theme.ok)
                : ftxui::color(this->_theme.text)), 0, [this, b, at]() {
                    this->_simpleSel = at;
                    this->simpleAnswer_(b);
                }));
            buttons.push_back(ftxui::text(" "));
        }
        ftxui::Element card = ftxui::hbox({ftxui::vbox({ftxui::text(a.value("what", std::string())) | ftxui::bold | ftxui::color(this->_theme.text),
            ftxui::paragraph(a.value("detail", std::string())) | ftxui::color(this->_theme.muted)}) | ftxui::flex, ftxui::hbox(std::move(buttons))});
        col.push_back(frame(card, chosen) | ftxui::color(this->_theme.warn));
        this->_simpleItems.push_back([this, session]() {this->simpleOpen_(session);});
        ++index;
    }
    if (question) {
        const std::string first = question->questions.is_array() && !question->questions.empty() && question->questions[0].is_object()
            ? question->questions[0].value("question", std::string()) : "";
        const std::string session = question->session;
        const bool chosen = index == this->_simpleSel;
        col.push_back(frame(ftxui::hbox({ftxui::vbox({ftxui::text(this->sw_("ask_question", {{"name", question->name}})) | ftxui::bold | ftxui::color(this->_theme.text),
            ftxui::paragraph(first) | ftxui::color(this->_theme.muted)}) | ftxui::flex, this->tap_(ftxui::text(" " + this->sw_("answer") + " ") | ftxui::bold
            | ftxui::color(this->_theme.okInk) | ftxui::bgcolor(this->_theme.ok), 0, [this, session]() {this->simpleOpen_(session);})}), chosen));
        this->_simpleItems.push_back([this, session]() {this->simpleOpen_(session);});
        ++index;
    }
    if (asks.empty() && !question) col.push_back(ftxui::text("  " + this->sw_("nothing_waits")) | ftxui::color(this->_theme.muted) | ftxui::dim);
    this->_simpleAsks = index;
    col.push_back(ftxui::text(""));
    // the work: a card per session, then a new task
    std::vector<cluster::Json> cards;
    for (const cluster::Json& c: cluster::json_field(s, "cards", cluster::Json::array()))
        if (this->_simpleFilter.empty() || c.value("state", std::string()) == this->_simpleFilter) cards.push_back(c);
    col.push_back(ftxui::hbox({ftxui::text(" " + this->sw_("your_work") + " ") | ftxui::bold, ftxui::text(std::to_string(cards.size())) | ftxui::color(this->_theme.muted)}));
    const int columns = std::max(1, (homeWidth - 2) / 32);
    this->_simpleCols = columns;
    const int cardWidth = (homeWidth - 2) / columns;
    static const std::map<std::string, std::string> states = {{"working", "st_working"}, {"needs", "st_needs"}, {"stuck", "st_stuck"}, {"done", "st_done"},
        {"ready", "st_ready"}, {"starting", "st_starting"}};
    std::vector<ftxui::Elements> grid;
    const std::size_t total = cards.size() + 1;
    for (std::size_t i = 0; i < total; ++i) {
        if (i % static_cast<std::size_t>(columns) == 0) grid.emplace_back();
        const bool chosen = index == this->_simpleSel;
        if (i == cards.size()) { // the new task
            ftxui::Element add = ftxui::text(this->sw_("new_task")) | ftxui::bold | ftxui::color(this->_theme.muted) | ftxui::center
                | ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, 5) | ftxui::borderStyled(chosen ? ftxui::HEAVY : ftxui::DASHED)
                | ftxui::color(chosen ? this->_theme.accent : this->_theme.border);
            add = add | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, cardWidth);
            grid.back().push_back(this->tap_(chosen ? add | ftxui::select : add, 0, [this]() {(void)this->shortcut_("new_session");}));
            this->_simpleItems.push_back([this]() {(void)this->shortcut_("new_session");});
            ++index;
            continue;
        }
        const cluster::Json& c = cards[i];
        const std::string state = c.value("state", std::string());
        const ftxui::Color color = state == "working" ? this->_theme.ok : state == "needs" ? this->_theme.warn : state == "stuck" ? this->_theme.error
            : state == "starting" ? this->_theme.accent : this->_theme.muted;
        const auto word = states.find(state);
        const int done = c.value("done", 0);
        const int all = c.value("total", 0);
        const std::string tag = c.value("tag", std::string());
        const std::string foot = all > 0 ? this->sw_("steps", {{"a", std::to_string(done)}, {"b", std::to_string(all)}}) : state == "done" ? c.value("ago", std::string()) : "";
        ftxui::Elements in = {
            ftxui::hbox({ftxui::text(cluster::one_line(c.value("name", std::string()), static_cast<std::size_t>(std::max(6, cardWidth - 16)))) | ftxui::bold | ftxui::color(this->_theme.text),
                ftxui::filler(), ftxui::text(this->sw_(word != states.end() ? word->second : state)) | ftxui::bold | ftxui::color(color)}),
            ftxui::paragraph(cluster::one_line(c.value("doing", std::string()), 90)) | ftxui::color(this->_theme.muted) | ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, 2),
            all > 0 ? ftxui::gauge(static_cast<float>(done) / static_cast<float>(all)) | ftxui::color(this->_theme.ok) : ftxui::text(""),
            ftxui::hbox({ftxui::text(tag.empty() ? std::string() : "● " + tag) | ftxui::color(this->chip_color_(tag)), ftxui::filler(),
                ftxui::text(foot) | ftxui::color(this->_theme.muted)}),
        };
        const std::string id = c.value("id", std::string());
        ftxui::Element card = frame(ftxui::vbox(std::move(in)), chosen) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, cardWidth);
        grid.back().push_back(this->tap_(card, 0, [this, id]() {this->simpleOpen_(id);}));
        this->_simpleItems.push_back([this, id]() {this->simpleOpen_(id);});
        ++index;
    }
    while (grid.back().size() < static_cast<std::size_t>(columns)) grid.back().push_back(ftxui::filler());
    col.push_back(ftxui::gridbox(grid));
    this->_simpleSel = std::clamp(this->_simpleSel, 0, std::max(0, index - 1));
    ftxui::Element home = ftxui::vbox(std::move(col)) | ftxui::yframe | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, homeWidth);
    if (!this->_simplePanel) return home | ftxui::flex;
    const auto opened = std::find_if(list.begin(), list.end(), [&](const cluster::Snapshot& x) {return x.spec.id == this->_active;});
    if (opened == list.end()) {
        this->_simplePanel = false;
        return home | ftxui::flex;
    }
    ftxui::Element head = ftxui::hbox({this->tap_(ftxui::text(" ‹ ") | ftxui::bold | ftxui::color(this->_theme.accent), 0, [this]() {
            this->_simplePanel = false;
            this->_active = GLOBAL_ID;
        }), ftxui::text(opened->spec.global ? this->sw_("assistant") : opened->spec.name) | ftxui::bold, ftxui::filler(),
        ftxui::text(" Esc " + this->sw_("back") + " ") | ftxui::color(this->_theme.muted)});
    return ftxui::hbox({home, ftxui::separatorLight() | ftxui::color(this->_theme.border),
        ftxui::vbox({head, this->session_(*opened, width - homeWidth - 1, height - 1, true) | ftxui::flex}) | ftxui::flex});
}

/* a heavy job opened */
void cluster::tty_ui::TtyUi::openJob_(const std::string& id)
{
    this->_jobOpen = id;
    this->_jobRead = 0;
    this->_jobData = cluster::Json::object();
    this->_mode = Mode::Job;
}

ftxui::Element cluster::tty_ui::TtyUi::jobView_(void)
{
    // its details and the end of its output, read again every second (its time and its memory live)
    const std::int64_t now = cluster::now_ms();
    if (now - this->_jobRead >= 1000) {
        this->_jobRead = now;
        try {
            const cluster::Json got = this->_manager.jobsCommand("job_status", {{"id", this->_jobOpen}, {"full", true}});
            this->_jobData = got.is_object() ? cluster::json_clean(got) : cluster::Json::object();
        } catch (const utils::exception::IException& e) {
            this->_jobData = {{"gone", e.info()}};
        }
    }
    this->_animating = true; // its time ticks
    const cluster::Json& j = this->_jobData;
    const Theme& th = this->_theme;
    const std::function<std::string(std::int64_t)> took = [](const std::int64_t ms) {   // 42 s, 3 min 05 s, 1 h 02 min
        const std::int64_t s = std::max<std::int64_t>(0, ms / 1000);
        char text[40];
        if (s < 60) std::snprintf(text, sizeof(text), "%lld s", static_cast<long long>(s));
        else if (s < 3600) std::snprintf(text, sizeof(text), "%lld min %02lld s", static_cast<long long>(s / 60), static_cast<long long>(s % 60));
        else std::snprintf(text, sizeof(text), "%lld h %02lld min", static_cast<long long>(s / 3600), static_cast<long long>(s % 3600 / 60));
        return std::string(text);
    };
    if (j.contains("gone")) return ftxui::vbox({ftxui::text(" Job " + this->_jobOpen + " is gone ") | ftxui::bold | ftxui::color(th.warn),
        ftxui::text(" " + j.value("gone", std::string())) | ftxui::color(th.muted), ftxui::text(" Esc close") | ftxui::color(th.muted)});
    const std::string state = j.value("state", std::string());
    const ftxui::Color tint = state == "running" ? th.ok : state == "queued" ? th.accent : state == "stopped" ? th.warn : state == "done" ? th.muted : th.error;
    const std::string mark = state == "running" ? "▶" : state == "queued" ? "◌" : state == "stopped" ? "⏸" : state == "done" ? "✓" : state == "failed" ? "✗" : "⊘";
    const std::int64_t started = j.value("started", std::int64_t{0}) * 1000;
    const std::int64_t ended = j.value("ended", std::int64_t{0}) * 1000;
    const std::string session = j.value("session", std::string());
    const std::optional<cluster::Snapshot> owner = session.empty() ? std::nullopt : this->_manager.snapshot(session);
    const std::function<ftxui::Element(const std::string&, const std::string&)> line = [&th](const std::string& key, const std::string& value) {
        return ftxui::hbox({ftxui::text(" " + key) | ftxui::color(th.muted) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 13), ftxui::paragraph(value) | ftxui::color(th.text)});
    };
    ftxui::Elements rows = {
        ftxui::hbox({ftxui::text(" " + mark + " ") | ftxui::bold | ftxui::color(tint), ftxui::text(this->_jobOpen + " ") | ftxui::bold,
            ftxui::text(j.value("class", std::string()) + " ") | ftxui::color(th.accent), ftxui::text(state) | ftxui::color(tint), ftxui::filler(),
            ftxui::text(started > 0 ? "⏱ " + took((ended > 0 ? ended : now) - started) + " " : "") | ftxui::color(th.muted)}),
        ftxui::separatorLight() | ftxui::color(th.border),
        line("command", j.value("command", std::string())),
        line("session", session.empty() ? std::string("you") : owner ? (owner->spec.global ? std::string("global") : owner->spec.name) + " (" + session + ")" : session),
        line("folder", cluster::short_path(j.value("cwd", std::string()))),
        line("process", (j.value("pid", 0) > 0 ? "pid " + std::to_string(j.value("pid", 0)) + " · " : std::string()) + (j.value("rss_mb", 0) > 0 ? std::to_string(j.value("rss_mb", 0))
            + " MB in use · " : std::string()) + "~" + std::to_string(j.value("ram_mb", 0)) + " MB planned" + (j.value("threads", 0) > 0 ? " · " + std::to_string(j.value("threads", 0))
            + " thread(s)" : std::string()) + " · priority " + std::to_string(j.value("prio", 0)) + " · " + j.value("origin", std::string())),
        line("now", j.value("message", std::string())),
    };
    const std::string tail = j.value("tail", std::string());
    rows.push_back(ftxui::text(" output" + std::string(j.value("log", std::string()).empty() ? "" : " (" + cluster::short_path(j.value("log", std::string())) + ")")) | ftxui::bold
        | ftxui::color(th.muted));
    std::vector<std::string> lines = cluster::split(tail, '\n');
    while (!lines.empty() && cluster::trim(lines.back()).empty()) lines.pop_back();
    const std::size_t room = static_cast<std::size_t>(std::max(4, ftxui::Terminal::Size().dimy - 22));
    if (lines.empty()) rows.push_back(ftxui::text("   (nothing yet)") | ftxui::color(th.muted) | ftxui::dim);
    for (std::size_t i = lines.size() > room ? lines.size() - room : 0; i < lines.size(); ++i)
        rows.push_back(ftxui::text("   " + cluster::one_line(lines[i], 200)) | ftxui::color(th.muted));
    rows.push_back(ftxui::separatorLight() | ftxui::color(th.border));
    const bool live = state == "running" || state == "stopped" || state == "queued";
    rows.push_back(ftxui::paragraph(std::string(" ") + (state == "running" ? "s stop · " : state == "stopped" ? "s resume · " : "") + (live ? "k kill · + / - priority · " : "")
        + (owner ? "o its session · " : "") + "a every action · Esc close") | ftxui::color(th.muted));
    return ftxui::vbox(std::move(rows));
}

bool cluster::tty_ui::TtyUi::jobKey_(const ftxui::Event& event)
{
    const std::string id = this->_jobOpen;
    const std::string state = this->_jobData.value("state", std::string());
    const std::function<void(const std::string&)> act = [this, id](const std::string& what) {
        this->run_({"job_act:" + id + ":" + what, "", "", "", false}, "");
        this->_jobRead = 0; // its new state at once
    };
    if (event == ftxui::Event::Escape || event == ftxui::Event::Character('q')) this->_mode = Mode::Normal;
    else if (event == ftxui::Event::Character('s') && state == "running") act("stop");
    else if (event == ftxui::Event::Character('s') && state == "stopped") act("resume");
    else if (event == ftxui::Event::Character('k') && (state == "running" || state == "stopped" || state == "queued")) act("kill");
    else if (event == ftxui::Event::Character('+')) act("prio_up");
    else if (event == ftxui::Event::Character('-')) act("prio_down");
    else if (event == ftxui::Event::Character('o') && !this->_jobData.value("session", std::string()).empty()) {
        this->_active = this->_jobData.value("session", std::string());
        this->_mode = Mode::Normal;
    } else if (event == ftxui::Event::Character('a')) {
        this->pick_("job:" + id);
    }
    return true;
}

bool cluster::tty_ui::TtyUi::simpleKey_(const ftxui::Event& event)
{
    // the home without the mouse (the prompt empty): ←↑↓→ an item, Enter it; Esc: the session on the right closed
    if (!this->_editor.text().empty() || this->_editor.completing()) return false;
    if (event == ftxui::Event::Escape && this->_simplePanel) {
        this->_simplePanel = false;
        this->_active = GLOBAL_ID;
        return true;
    }
    if (this->_simplePanel) return false; // its transcript keeps its keys
    const int count = static_cast<int>(this->_simpleItems.size());
    if (count == 0) return false;
    int& sel = this->_simpleSel;
    if (event == ftxui::Event::ArrowLeft) sel = std::max(0, sel - 1);
    else if (event == ftxui::Event::ArrowRight) sel = std::min(count - 1, sel + 1);
    else if (event == ftxui::Event::ArrowUp) sel = sel < this->_simpleAsks ? std::max(0, sel - 1) : sel - this->_simpleCols < this->_simpleAsks ? std::max(0, this->_simpleAsks - 1) : sel - this->_simpleCols;
    else if (event == ftxui::Event::ArrowDown) sel = sel < this->_simpleAsks ? sel + 1 : std::min(count - 1, sel + this->_simpleCols);
    else if (event == ftxui::Event::Return) this->_simpleItems[static_cast<std::size_t>(std::clamp(sel, 0, count - 1))]();
    else return false;
    sel = std::clamp(sel, 0, count - 1);
    return true;
}

std::vector<cluster::tty_ui::SimpleRow> cluster::tty_ui::TtyUi::simpleRows_(void) const
{
    // the rows of the page of its settings shown
    const std::string& page = this->_simplePage;
    std::vector<SimpleRow> rows;
    if (page == "general") {
        rows.push_back({this->sw_("set_language"), this->sw_("set_language_d"), "ui", "language", {{"en", "English"}, {"fr", "Français"}}, "choice"});
        std::vector<std::pair<std::string, std::string>> styles;
        for (const cluster::SettingsPage& p: cluster::settings_pages(this->_manager.config()))
            for (const cluster::Setting& s: p.settings)
                if (s.section == "ui" && s.key == "style")
                    for (const std::string& c: s.choices)
                        styles.push_back({c, c});
        rows.push_back({this->sw_("set_look"), this->sw_("set_look_d"), "ui", "style", styles, "choice"});
        rows.push_back({this->sw_("set_notify"), this->sw_("set_notify_d"), "ui", "notify", {{"false", "off"}, {"true", "on"}}, "switch"});
        rows.push_back({this->sw_("set_interface"), this->sw_("set_interface_d"), "ui", "mode", {{"simple", this->sw_("simple")}, {"classic", this->sw_("classic")}}, "choice"});
    } else if (page == "account") {
        rows.push_back({this->sw_("set_provider"), this->sw_("set_provider_d") + " · " + this->simpleValue_("agent", "provider"), "agent", "provider", {}, "full"});
        for (const cluster::SettingsPage& p: cluster::settings_pages(this->_manager.config()))
            for (const cluster::Setting& s: p.settings)
                if (s.key.starts_with("account_") && !s.key.starts_with("account_rm_"))
                    rows.push_back({cluster::trim(s.label), s.value ? s.value(this->_manager.config()) : "", "", "", {}, "info"});
    } else if (page == "assistant") {
        const std::string orch = this->simpleValue_("agent", "orchestration").empty() ? std::string("hybrid") : this->simpleValue_("agent", "orchestration");
        rows.push_back({this->sw_("set_orch"), this->sw_("orch_" + orch), "agent", "orchestration", {{"compact", "Compact"}, {"hybrid", "Hybrid"}, {"ultra", "Ultra"}}, "choice"});
        rows.push_back({this->sw_("set_smart"), this->sw_("set_smart_d"), "agent", "effort", {{"low", this->sw_("smart_fast")}, {"", this->sw_("smart_balanced")},
            {"high", this->sw_("smart_best")}}, "choice"});
        rows.push_back({this->sw_("set_ask"), this->sw_("set_ask_d"), "agent", "permission_mode", {{"default", this->sw_("ask_every")}, {"acceptEdits", this->sw_("ask_edits")},
            {"bypassPermissions", this->sw_("ask_never") + " ⚠"}}, "choice"});
        rows.push_back({this->sw_("set_parallel"), this->sw_("set_parallel_d"), "sessions", "max_parallel", {{"2", "2"}, {"4", "4"}, {"8", "8"}}, "choice"});
    } else if (page == "phone") {
        const std::optional<cluster::WebStatus> web = cluster::web_status(this->_manager);
        rows.push_back({this->sw_("set_web"), this->sw_("set_web_d") + (web && web->on ? " · " + web->url + " · code " + web->pin : std::string()), "", "", {}, "info"});
        rows.push_back({this->sw_("set_web_start"), this->sw_("set_web_start_d"), "web", "enabled", {{"false", "off"}, {"true", "on"}}, "switch"});
    } else if (page == "keys") {
        std::map<std::string, std::string> keys = this->_manager.config().keys;
        for (const auto &[where, v]: this->_simpleChanges)
            if (where.first == "keys") keys[where.second] = v;
        for (const cluster::SettingsPage& p: cluster::settings_pages(this->_manager.config()))
            for (const cluster::Setting& s: p.settings) {
                if (s.section != "keys") continue;
                std::string twice;
                for (const auto &[k, others]: cluster::setting_key_clashes(keys, s.key)) {
                    std::string names;
                    for (const std::string& o: others)
                        names += (names.empty() ? "" : ", ") + o;
                    twice += (twice.empty() ? "" : " · ") + this->sw_("keys_twice", {{"key", k}, {"other", names}});
                }
                std::string words = cluster::trim(s.label);
                std::replace(words.begin(), words.end(), '_', ' ');
                rows.push_back({words + (twice.empty() ? "" : " !"), keys[s.key] + (twice.empty() ? "" : "  " + twice), "keys", s.key, {}, "full"});
            }
    } else {
        rows.push_back({this->sw_("about_version"), cluster::display_version(CLUSTER_VERSION), "", "", {}, "info"});
        rows.push_back({this->sw_("about_docs"), this->sw_("about_docs_d"), "", "", {}, "docs"});
        rows.push_back({this->sw_("full_settings"), "", "", "", {}, "full"});
    }
    return rows;
}

std::string cluster::tty_ui::TtyUi::simpleValue_(const std::string& section, const std::string& key) const
{
    const auto changed = this->_simpleChanges.find({section, key});
    if (changed != this->_simpleChanges.end()) return changed->second;
    for (const cluster::SettingsPage& p: cluster::settings_pages(this->_manager.config()))
        for (const cluster::Setting& s: p.settings)
            if (s.section == section && s.key == key && s.value) return s.value(this->_manager.config());
    return "";
}

bool cluster::tty_ui::TtyUi::webReadOnly_(const std::string& section, const std::string& key) const // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    // the terminal page: the sections the computer opened to it ([web] settings), never that list
    return this->_webTty && (!cluster::web_may(this->_manager.config(), section) || (section == "web" && key == "settings"));
}

void cluster::tty_ui::TtyUi::simpleSave_(void)
{
    // the changes written (a dangerous one: Enter once more), the language / the mode / the look followed at once
    const cluster::Config& config = this->_manager.config();
    if (!this->_simpleConfirm)
        for (const auto &[where, v]: this->_simpleChanges)
            for (const cluster::SettingsPage& p: cluster::settings_pages(config))
                for (const cluster::Setting& s: p.settings)
                    if (s.section == where.first && s.key == where.second && s.value && s.value(config) != v)
                        if (const std::string warning = cluster::setting_danger(s, v); !warning.empty()) {
                            this->_simpleConfirm = true;
                            this->status_(warning + " · Enter: " + this->sw_("save"), true);
                            return;
                        }
    for (const auto &[where, v]: this->_simpleChanges) {
        if (this->webReadOnly_(where.first, where.second)) { // written from this process: no gate of the core on the way
            this->status_(WEB_READ_ONLY, true);
            return;
        }
        try {
            (void)cluster::settings_set(config, where.first, where.second, v);
            if (where.first == "ui" && (where.second == "mode" || where.second == "language" || where.second == "style")) this->_manager.setUi(where.second, v);
        } catch (const utils::exception::IException& e) {
            this->status_(e.info(), true);
            return;
        }
    }
    (void)this->_manager.config().reload();
    this->theme_();
    this->_simpleChanges.clear();
    this->_simpleConfirm = false;
    this->_mode = Mode::Normal;
    this->status_(this->sw_("saved"));
}

ftxui::Element cluster::tty_ui::TtyUi::simpleWindow_(void)
{
    // Mode::Simple: its settings (pages on the left, rows on the right) or its stats
    const std::function<ftxui::Element(const std::string&)> title = [this](const std::string& text) {
        return ftxui::text(" " + text + " ") | ftxui::bold | ftxui::color(this->_theme.accent);
    };
    if (this->_simpleWin == "stats") {
        this->_manager.usageRefresh();
        const cluster::Json usage = this->_manager.usageJson("");
        const cluster::Json vendors = usage.is_array() ? usage : usage.is_object() ? cluster::Json::array({usage}) : cluster::Json::array();
        const std::function<std::string(std::int64_t)> fmt = [](const std::int64_t n) {
            return n >= 1000000 ? std::to_string(n / 1000000) + "." + std::to_string(n / 100000 % 10) + "M" : n >= 1000 ? std::to_string(n / 1000) + "k" : std::to_string(n);
        };
        ftxui::Elements lines = {title(this->sw_("stats")), ftxui::text("")};
        for (const cluster::Json& v: vendors) {
            const std::string vendor = v.value("vendor", std::string());
            for (const auto &[field, word]: std::vector<std::pair<std::string, std::string>>{{"seven_day", "st_week"}, {"five_hour", "st_5h"}}) {
                if (!v.contains(field) || !v[field].is_object()) continue;
                const double left = std::max(0.0, 100.0 - v[field].value("used_percent", 0.0));
                lines.push_back(ftxui::hbox({ftxui::text(" " + this->sw_(word) + " · " + vendor + "  ") | ftxui::color(this->_theme.muted),
                    ftxui::text(std::to_string(static_cast<int>(left)) + "%") | ftxui::bold}));
                lines.push_back(ftxui::hbox({ftxui::text(" "), ftxui::gauge(static_cast<float>(left / 100.0)) | ftxui::color(this->_theme.ok) | ftxui::flex, ftxui::text(" ")}));
            }
            const cluster::Json today = cluster::json_field(v, "today", cluster::Json::object());
            const cluster::Json week = cluster::json_field(v, "last_7_days", cluster::Json::object());
            lines.push_back(ftxui::hbox({ftxui::text(" " + this->sw_("st_today") + " · " + vendor + "  ") | ftxui::color(this->_theme.muted),
                ftxui::text(fmt(today.value("tokens", std::int64_t{0}))) | ftxui::bold, ftxui::text("  " + std::to_string(today.value("answers", today.value("turns", 0))) + (today.contains("answers") ? " answers" : " turns")) | ftxui::color(this->_theme.muted)}));
            lines.push_back(ftxui::hbox({ftxui::text(" " + this->sw_("st_7days") + " · " + vendor + "  ") | ftxui::color(this->_theme.muted),
                ftxui::text(fmt(week.value("tokens", std::int64_t{0}))) | ftxui::bold}));
            lines.push_back(ftxui::text(""));
        }
        std::vector<cluster::Snapshot> sessions = this->_manager.shown();
        std::erase_if(sessions, [](const cluster::Snapshot& x) {return x.spec.tokens <= 0;});
        std::sort(sessions.begin(), sessions.end(), [](const cluster::Snapshot& a, const cluster::Snapshot& b) {return a.spec.tokens > b.spec.tokens;});
        if (!sessions.empty()) lines.push_back(ftxui::text(" " + this->sw_("st_top")) | ftxui::bold);
        for (std::size_t i = 0; i < sessions.size() && i < 6; ++i)
            lines.push_back(ftxui::hbox({ftxui::text(" " + cluster::one_line(sessions[i].spec.global ? this->sw_("assistant") : sessions[i].spec.name, 18) + " ")
                | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 20), ftxui::gauge(static_cast<float>(sessions[i].spec.tokens) / static_cast<float>(sessions.front().spec.tokens))
                | ftxui::color(this->_theme.accent) | ftxui::flex, ftxui::text(" " + this->sw_("st_tokens", {{"n", fmt(sessions[i].spec.tokens)}}) + " ") | ftxui::color(this->_theme.muted)}));
        lines.push_back(ftxui::text(""));
        lines.push_back(ftxui::text(" f " + this->sw_("st_full") + " · Esc " + this->sw_("close")) | ftxui::color(this->_theme.muted));
        return ftxui::vbox(std::move(lines));
    }
    static const std::vector<std::pair<std::string, std::string>> pages = {{"general", "set_general"}, {"account", "set_account"}, {"assistant", "set_assistant"},
        {"phone", "set_phone"}, {"keys", "set_keys"}, {"about", "set_about"}};
    ftxui::Elements nav;
    for (const auto &[id, word]: pages) {
        const std::string page = id;
        const bool on = id == this->_simplePage;
        nav.push_back(this->tap_(ftxui::text(" " + this->sw_(word) + " ") | (on ? ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.accent)
            : ftxui::color(this->_theme.text)), 1, [this, page]() {
                this->_simplePage = page;
                this->_simpleRow = 0;
            }));
    }
    const std::vector<SimpleRow> rows = this->simpleRows_();
    this->_simpleRow = std::clamp(this->_simpleRow, 0, std::max(0, static_cast<int>(rows.size()) - 1));
    ftxui::Elements right;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const SimpleRow& r = rows[i];
        const bool chosen = static_cast<int>(i) == this->_simpleRow;
        ftxui::Elements choice;
        const std::string value = r.section.empty() ? std::string() : this->simpleValue_(r.section, r.key);
        for (const auto &[v, label]: r.options) {
            const bool on = v == value || (r.key == "mode" && v == "simple" && value.empty());
            choice.push_back(ftxui::text(" " + label + " ") | (on ? ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.accent) : ftxui::color(this->_theme.muted)));
        }
        if (r.kind == "full" || r.kind == "docs") choice.push_back(ftxui::text(" " + this->sw_("open") + " › ") | ftxui::color(this->_theme.accent));
        right.push_back(ftxui::hbox({ftxui::text(chosen ? "▸ " : "  ") | ftxui::color(this->_theme.accent), ftxui::vbox({ftxui::text(r.title) | ftxui::bold,
            ftxui::paragraph(r.help) | ftxui::color(this->_theme.muted)}) | ftxui::flex, ftxui::hbox(std::move(choice))})
            | (chosen ? ftxui::bgcolor(this->_theme.pick) : ftxui::Decorator(ftxui::nothing)));
        right.push_back(ftxui::text(""));
    }
    return ftxui::vbox({title(this->sw_("settings")), ftxui::separatorLight() | ftxui::color(this->_theme.border),
        ftxui::hbox({ftxui::vbox(std::move(nav)) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 24), ftxui::separatorLight() | ftxui::color(this->_theme.border),
            ftxui::vbox(std::move(right)) | ftxui::yframe | ftxui::flex}) | ftxui::size(ftxui::HEIGHT, ftxui::LESS_THAN, std::max(10, ftxui::Terminal::Size().dimy - 8)),
        ftxui::separatorLight() | ftxui::color(this->_theme.border),
        ftxui::paragraph(" " + this->sw_("keys_settings")) | ftxui::color(this->_theme.muted)});
}

bool cluster::tty_ui::TtyUi::simpleWinKey_(const ftxui::Event& event)
{
    // Mode::Simple: its keys (settings: Tab page, ↑↓ row, ←→ / Space change, Enter save, f full settings; Esc: closed, reopened here)
    if (event == ftxui::Event::Escape) {
        this->_simpleChanges.clear();
        this->_simpleConfirm = false;
        this->_mode = Mode::Normal;
        return true;
    }
    if (this->_simpleWin == "stats") {
        if (event == ftxui::Event::Character('f')) {
            this->_mode = Mode::Normal;
            this->run_({"stats", "", "", "", false}, "");
        }
        return true;
    }
    static const std::vector<std::string> pages = {"general", "account", "assistant", "phone", "keys", "about"};
    const std::vector<SimpleRow> rows = this->simpleRows_();
    const auto page = std::find(pages.begin(), pages.end(), this->_simplePage);
    const int at = page == pages.end() ? 0 : static_cast<int>(page - pages.begin());
    if (event == ftxui::Event::Tab || event == ftxui::Event::TabReverse || event == ftxui::Event::PageDown || event == ftxui::Event::PageUp) {
        const int step = event == ftxui::Event::Tab || event == ftxui::Event::PageDown ? 1 : -1;
        this->_simplePage = pages[static_cast<std::size_t>((at + step + static_cast<int>(pages.size())) % static_cast<int>(pages.size()))];
        this->_simpleRow = 0;
    } else if (event == ftxui::Event::ArrowUp || event == ftxui::Event::ArrowDown) { // round: the first one after the last
        const int size = std::max(1, static_cast<int>(rows.size()));
        this->_simpleRow = (this->_simpleRow + (event == ftxui::Event::ArrowDown ? 1 : size - 1)) % size;
    } else if (event == ftxui::Event::Character('f')) {
        this->_mode = Mode::Normal;
        this->openSettings_();
    } else if (!rows.empty() && (event == ftxui::Event::ArrowLeft || event == ftxui::Event::ArrowRight || event == ftxui::Event::Character(' '))) {
        const SimpleRow& r = rows[static_cast<std::size_t>(std::clamp(this->_simpleRow, 0, static_cast<int>(rows.size()) - 1))];
        if (r.options.empty()) return true;
        if (this->webReadOnly_(r.section, r.key)) {
            this->status_(WEB_READ_ONLY, true);
            return true;
        }
        const std::string value = this->simpleValue_(r.section, r.key);
        int now = 0;
        for (std::size_t i = 0; i < r.options.size(); ++i)
            if (r.options[i].first == value) now = static_cast<int>(i);
        const int size = static_cast<int>(r.options.size());
        now = (now + (event == ftxui::Event::ArrowLeft ? size - 1 : 1)) % size;
        this->_simpleChanges[{r.section, r.key}] = r.options[static_cast<std::size_t>(now)].first;
        this->_simpleConfirm = false;
    } else if (event == ftxui::Event::Return) {
        const SimpleRow* r = rows.empty() ? nullptr : &rows[static_cast<std::size_t>(std::clamp(this->_simpleRow, 0, static_cast<int>(rows.size()) - 1))];
        if (r != nullptr && r->kind == "full") {
            this->_mode = Mode::Normal;
            this->openSettings_();
        } else if (r != nullptr && r->kind == "docs") {
            this->_mode = Mode::Normal;
            this->run_({"docs", "", "", "", false}, "");
        } else {
            this->simpleSave_();
        }
    }
    return true;
}
