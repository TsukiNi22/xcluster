/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Tasks.cpp

File Description:
##  Terminal front-end: the tasks and the tree of the sessions
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"
#include "cluster/base/Field.hpp"

void cluster::tty_ui::TtyUi::openGraph_(const bool hub)
{
    this->_graphHub = hub;
    this->_graph.title = hub ? "Hub" : "Graph";
    this->_graph.tree = !hub; // the graph: a tree from the top; the hub: rings around global
    this->_graph.onOpen = [this](const std::string& id) { // a session opened: its view, the graph closed
        if (!this->_manager.snapshot(id)) return;
        this->_active = id;
        this->_mode = Mode::Normal;
    };
    this->_graph.onMenu = [this](const std::string& id) { // the menu of a session (its right click in the lists); a group, a label: none
        if (!this->_manager.snapshot(id)) return;
        this->_mode = Mode::Normal;
        this->_active = id;
        this->pick_("menu:" + id);
    };
    this->_mode = Mode::Graph;
}

ftxui::Element cluster::tty_ui::TtyUi::graph_(const ftxui::Dimensions& size)
{
    // the trees: each global a root, its sessions under their parents; the annexes in a group of their own (a root "Annexes");
    // the states in colours (permission waiting, working, error, idle), read only
    std::vector<cluster::GraphNode> nodes;
    bool global = false;
    std::set<std::string> labels;
    std::map<std::string, int> under;   // the sessions below a label
    std::set<std::string> present;
    for (const cluster::Snapshot& s: this->sessions_())
        present.insert(s.spec.id);
    for (const cluster::Snapshot& s: this->sessions_()) {
        const cluster::SessionKind kind = cluster::kind_of(s.spec);
        cluster::GraphNode node;
        node.id = s.spec.id;
        node.name = s.spec.global ? "global" : s.spec.name;
        node.kind = kind == cluster::SessionKind::Global ? cluster::GraphKind::Global : cluster::GraphKind::Session;
        node.tone = s.asked() > 0 ? cluster::GraphTone::Waiting : s.state == cluster::State::Working || s.state == cluster::State::Starting ? cluster::GraphTone::Working
            : s.state == cluster::State::Error ? cluster::GraphTone::Error : cluster::background_busy(s) ? cluster::GraphTone::Busy : cluster::GraphTone::Idle;
        node.detail = s.asked() > 0 ? "waiting for you" : cluster::background_busy(s) ? "~_~ background" : cluster::state_label(s);
        node.info = cluster::short_path(s.spec.cwd) + (kind == cluster::SessionKind::Global ? std::string() : " · " + cluster::kind_name(kind));
        node.tokens = s.spec.tokens;
        node.parent = kind == cluster::SessionKind::Global ? "" : kind != cluster::SessionKind::Annex && present.contains(s.spec.parent) ? s.spec.parent : "annexes";
        global = global || node.kind == cluster::GraphKind::Global;
        if (node.parent == "annexes" && labels.insert("annexes").second) {
            cluster::GraphNode group;
            group.id = "annexes";
            group.name = "Annexes";
            group.kind = cluster::GraphKind::Label;
            group.detail = "sessions on their own, outside the trees";
            nodes.push_back(group);
        }
        if (node.parent == "annexes") ++under["annexes"];
        if (!this->_graphHub && node.kind == cluster::GraphKind::Session) {
            // the graph: the session under its category (else its first tag), the levels of the taxonomy between it and its parent
            std::string up = node.parent;
            for (const std::string& level: this->_manager.groupPath(s.spec)) {
                const std::string id = "label:" + up + ":" + level;
                if (labels.insert(id).second) {
                    cluster::GraphNode label;
                    label.id = id;
                    label.name = level;
                    label.kind = cluster::GraphKind::Label;
                    label.detail = "category / tag";
                    label.parent = up;
                    nodes.push_back(label);
                }
                ++under[id];
                up = id;
            }
            node.parent = up;
        }
        nodes.push_back(node);
    }
    for (cluster::GraphNode& node: nodes)
        if (node.kind == cluster::GraphKind::Label) node.count = under[node.id];
    if (!global) { // none: the app itself in the middle
        cluster::GraphNode root;
        root.id = GLOBAL_ID;
        root.name = cluster::display_name();
        root.kind = cluster::GraphKind::Global;
        nodes.insert(nodes.begin(), root);
    }
    this->_graph.setNodes(nodes);
    const Theme& t = this->_theme;
    return this->_graph.render(size.dimx, size.dimy, {t.bg, t.surface, t.text, t.muted, t.accent, t.ok, t.warn, t.error, t.busy}, this->_active, this->_manager.config().keys);
}

void cluster::tty_ui::TtyUi::openVision_(const cluster::Json& data)
{
    this->_vision.setData(data);
    this->_vision.open();
    this->_vision.onOpen = [this](const std::string& id) { // a session gone to: its view, the vision closed
        if (this->_manager.snapshot(id)) this->_active = id;
    };
    this->_visionAt = static_cast<std::int64_t>(std::time(nullptr));
    this->_mode = Mode::Vision;
}

ftxui::Element cluster::tty_ui::TtyUi::vision_(const ftxui::Dimensions& size)
{
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    if (now - this->_visionAt >= 2) { // the states move: read again, the gists asked stay those of the opening
        cluster::Json data = cluster::vision_data(this->_manager, false);
        cluster::vision_gists(this->_manager, data, false);
        cluster::vision_translate(this->_manager, data);
        this->_vision.setData(std::move(data));
        this->_visionAt = now;
    }
    const Theme& t = this->_theme;
    return this->_vision.render(size.dimx, size.dimy, {t.bg, t.surface, t.text, t.muted, t.accent, t.ok, t.warn, t.error, t.busy});
}

void cluster::tty_ui::TtyUi::openTree_(void)
{
    this->_mode = Mode::Tree;
    const std::vector<std::string> ids = this->_treeIds;
    const auto at = std::find(ids.begin(), ids.end(), this->_active);
    this->_treeSel = at == ids.end() ? 0 : static_cast<int>(at - ids.begin());
}

ftxui::Element cluster::tty_ui::TtyUi::tree_(const ftxui::Dimensions& size)
{
    // the sessions by project folder: a folder, then its sessions (state, name, labels, what it does); a click opens one
    std::map<std::string, std::vector<cluster::Snapshot>> folders;
    for (const cluster::Snapshot& s: this->sessions_())
        folders[cluster::short_path(s.spec.cwd)].push_back(s);
    this->_treeIds.clear();
    ftxui::Elements rows = {ftxui::hbox({ftxui::text(" ⑂ Tree ") | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.accent),
        ftxui::text(" the sessions by project folder · " + std::to_string(folders.size()) + " folder" + (folders.size() == 1 ? "" : "s")) | ftxui::color(this->_theme.muted),
        ftxui::filler(), ftxui::text("↑ ↓ choose · Enter open · F2 the list · Esc close ") | ftxui::color(this->_theme.muted)}), ftxui::text("")};
    int focusRow = 0;
    for (const auto &[folder, sessions]: folders) {
        rows.push_back(ftxui::text(" ▾ " + folder) | ftxui::bold | ftxui::color(this->_theme.accent));
        for (std::size_t i = 0; i < sessions.size(); ++i) {
            const cluster::Snapshot& s = sessions[i];
            const int index = static_cast<int>(this->_treeIds.size());
            this->_treeIds.push_back(s.spec.id);
            const bool on = index == this->_treeSel;
            if (on) focusRow = static_cast<int>(rows.size());
            const std::string branch = i + 1 == sessions.size() ? "   └─ " : "   ├─ ";
            const std::string labels = (s.spec.category.empty() ? std::string() : "  " + s.spec.category) + [&]() {
                std::string tags;
                for (const std::string& tag: s.spec.tags)
                    tags += " #" + tag;
                return tags;
            }();
            const std::string id = s.spec.id;
            const bool busy = cluster::background_busy(s); // its background runs: active, purple
            ftxui::Element row = ftxui::hbox({ftxui::text(branch) | ftxui::color(this->_theme.border), ftxui::text(s.asked() > 0 ? "!" : s.state == cluster::State::Working || busy ? "●"
                : s.state == cluster::State::Error ? "✖" : "○") | ftxui::color(s.asked() > 0 ? this->_theme.warn : s.state == cluster::State::Working ? this->_theme.ok
                : s.state == cluster::State::Error ? this->_theme.error : busy ? this->_theme.busy : this->_theme.muted),
                ftxui::text(" "),
                ftxui::text(s.spec.global ? "global" : s.spec.name) | ftxui::bold, ftxui::text(std::string("  ") + (busy ? "~_~ background" : cluster::state_label(s)))
                | ftxui::color(busy ? this->_theme.busy : this->_theme.muted),
                ftxui::text(labels) | ftxui::color(this->_theme.accent), ftxui::text(s.spec.summary.empty() ? "" : "  · " + cluster::one_line(s.spec.summary, 60)) | ftxui::color(this->_theme.muted) | ftxui::dim});
            rows.push_back(this->tap_(on ? row | ftxui::inverted : row, 0, [this, id]() {
                this->_active = id;
                this->_manager.setUi("layout", "list");
                this->_mode = Mode::Normal;
            }));
        }
    }
    if (this->_treeIds.empty()) rows.push_back(ftxui::text("   no session yet") | ftxui::color(this->_theme.muted));
    (void)size;
    (void)focusRow;
    return ftxui::vbox(std::move(rows)) | ftxui::yframe | ftxui::flex;
}

/* rendering */
ftxui::Element cluster::tty_ui::TtyUi::tasksRow_(const bool active, const int clip)
{
    // the Tasks session in the list: what runs, waits, is scheduled
    const std::vector<cluster::Task> tasks = this->_manager.tasks();
    const std::vector<cluster::Schedule> schedules = this->_manager.schedules();
    const auto running = std::count_if(tasks.begin(), tasks.end(), [](const cluster::Task& t) {return t.status == "running";});
    const auto queued = std::count_if(tasks.begin(), tasks.end(), [](const cluster::Task& t) {return t.status == "queued";});
    const auto waiting = std::count_if(schedules.begin(), schedules.end(), [](const cluster::Schedule& w) {return w.status == "waiting";});
    ftxui::Element line = ftxui::hbox({ftxui::text("≡ ") | ftxui::color(this->_theme.accent), ftxui::text("Tasks") | (active ? ftxui::bold : ftxui::nothing) | ftxui::color(this->_theme.text),
        ftxui::filler(), ftxui::text(running > 0 ? std::to_string(running) + "▶ " : "") | ftxui::color(this->_theme.ok)});
    ftxui::Element sub = ftxui::text("  " + std::to_string(queued) + " waiting · " + std::to_string(waiting) + " scheduled") | ftxui::color(this->_theme.muted) | ftxui::dim;
    ftxui::Element block = this->tap_(ftxui::vbox({line, sub}), 0, [this]() {this->_active = TASKS_ID;}, clip);
    return active ? block | ftxui::bgcolor(this->_theme.surface) : block;
}

bool cluster::tty_ui::TtyUi::tasksKey_(const ftxui::Event& event)
{
    // the Tasks session without the mouse: an item chosen, its part jumped to, its actions opened
    const int count = static_cast<int>(this->_taskItems.size());
    const bool grid = this->_manager.ui("layout", this->_manager.config().layout) == "grid" && !this->sessions_().empty();
    // the grid: the Tasks is a cell; left leaves it, up / down leave it from the first / the last item (nothing to choose: always)
    if (grid && event == ftxui::Event::ArrowLeft) {
        this->moveDir_(-1, 0);
        return true;
    }
    if (grid && ((event == ftxui::Event::ArrowUp && this->_taskSel <= 0) || (event == ftxui::Event::ArrowDown && this->_taskSel >= count - 1))) {
        this->moveDir_(0, event == ftxui::Event::ArrowUp ? -1 : 1);
        return true;
    }
    if (count == 0) return false;
    int& sel = this->_taskSel;
    sel = std::clamp(sel, 0, count - 1);
    const std::function<int(int)> part = [this](const int index) {return this->_taskItems[static_cast<std::size_t>(index)].first;};
    if (event == ftxui::Event::ArrowDown || event == ftxui::Event::Character('j')) {
        sel = std::min(count - 1, sel + 1);
    } else if (event == ftxui::Event::ArrowUp || event == ftxui::Event::Character('k')) {
        sel = std::max(0, sel - 1);
    } else if (event == ftxui::Event::PageDown) {
        sel = std::min(count - 1, sel + 8);
    } else if (event == ftxui::Event::PageUp) {
        sel = std::max(0, sel - 8);
    } else if (event == ftxui::Event::Home || event == ftxui::Event::Character('g')) {
        sel = 0;
    } else if (event == ftxui::Event::End || event == ftxui::Event::Character('G')) {
        sel = count - 1;
    } else if (event == ftxui::Event::Tab) { // the first item of the next part (round)
        int next = sel;
        while (next < count && part(next) == part(sel)) ++next;
        sel = next < count ? next : 0;
    } else if (event == ftxui::Event::TabReverse) { // the first item of this part, else of the one before
        int first = sel;
        while (first > 0 && part(first - 1) == part(sel)) --first;
        if (first == sel && sel > 0) {
            first = sel - 1;
            while (first > 0 && part(first - 1) == part(sel - 1)) --first;
        }
        sel = first;
    } else if (event == ftxui::Event::Return || event == ftxui::Event::Character(' ') || event == ftxui::Event::ArrowRight || event == ftxui::Event::Character('l')) {
        const std::function<void(void)> act = this->_taskItems[static_cast<std::size_t>(sel)].second;
        if (act) act();
    } else {
        return false;
    }
    return true;
}

ftxui::Element cluster::tty_ui::TtyUi::tasksView_(const int width, const int height, const bool cell)
{
    // the todo lists of the sessions, the task queue, the schedules, the archive; a click on one: its actions (a cell of the grid:
    // shown only, nothing chosen nor acted in it - Enter opens it in the list, like the other cells)
    const Theme& t = this->_theme;
    const std::int64_t now = cluster::now();
    const std::function<std::string(std::int64_t)> span = [](std::int64_t s) {
        s = std::max<std::int64_t>(0, s);
        return s < 60 ? std::to_string(s) + "s" : s < 3600 ? std::to_string(s / 60) + "m" : s < 86400 ? std::to_string(s / 3600) + "h" + (s % 3600 >= 60 ? std::to_string(s % 3600 / 60) + "m" : "")
            : std::to_string(s / 86400) + "d";
    };
    const std::function<std::string(const std::string&)> who = [this](const std::string& by) {
        if (by.empty()) return std::string("you");
        if (by == GLOBAL_ID) return std::string("global");
        const std::optional<cluster::Snapshot> s = this->_manager.snapshot(by);
        return s ? s->spec.name : by;
    };
    const std::vector<cluster::Task> tasks = this->_manager.tasks();
    const std::vector<cluster::Schedule> schedules = this->_manager.schedules();
    const int room = std::max(30, width - 4);
    // each item: chosen by the keys (lit, kept in sight) or clicked; its part (todo lists, queue, schedules, archive)
    this->_taskSel = std::clamp(this->_taskSel, 0, std::max(0, static_cast<int>(this->_taskItems.size()) - 1));
    this->_taskItems.clear();
    const std::function<ftxui::Element(const int, ftxui::Element, const std::function<void(void)>&)> item =
        [this, &t, cell](const int part, ftxui::Element element, const std::function<void(void)>& act) {
            if (cell) return ftxui::hbox({ftxui::text(" "), std::move(element) | ftxui::flex});
            const int index = static_cast<int>(this->_taskItems.size());
            this->_taskItems.emplace_back(part, act);
            ftxui::Element shown = this->tap_(std::move(element), 0, [this, index, act]() {
                this->_taskSel = index;
                act();
            });
            return index == this->_taskSel ? ftxui::hbox({ftxui::text("▌") | ftxui::color(t.accent), shown | ftxui::flex}) | ftxui::bgcolor(t.surface) | ftxui::bold
                | ftxui::focus : ftxui::hbox({ftxui::text(" "), shown | ftxui::flex});
        };
    ftxui::Elements out = {ftxui::hbox({ftxui::text(" ≡ Tasks ") | ftxui::bold | ftxui::color(t.bg) | ftxui::bgcolor(t.accent),
        ftxui::text("  the todo lists of the sessions, the task queue, the schedules") | ftxui::color(t.muted), ftxui::filler()})};
    const std::function<void(const std::string&, const std::string&)> title = [&](const std::string& name, const std::string& count) {
        out.push_back(ftxui::text(""));
        out.push_back(ftxui::hbox({ftxui::text(" " + name + " ") | ftxui::bold | ftxui::color(t.accent), ftxui::text(count) | ftxui::color(t.muted), ftxui::filler()}));
        out.push_back(ftxui::separatorLight() | ftxui::color(t.border));
    };
    // the todo lists (like claude.ai): done / to do of each session
    std::size_t lists = 0;
    ftxui::Elements todos;
    for (const cluster::Snapshot& s: this->_manager.list(true)) {
        if (s.todos.empty()) continue;
        ++lists;
        const auto done = std::count_if(s.todos.begin(), s.todos.end(), [](const cluster::Todo& d) {return d.status == "completed";});
        const std::string id = s.spec.id;
        todos.push_back(item(0, ftxui::hbox({ftxui::text(" " + (s.spec.global ? std::string("global") : s.spec.name)) | ftxui::bold | ftxui::color(t.text),
            ftxui::text("  " + std::to_string(done) + "/" + std::to_string(s.todos.size()) + " done") | ftxui::color(done == static_cast<long>(s.todos.size()) ? t.ok : t.muted),
            ftxui::filler()}), [this, id]() {this->_active = id;}));
        std::size_t shown = 0;
        for (const cluster::Todo& d: s.todos) {
            if (++shown > 8) break;
            const bool active = d.status == "in_progress";
            const bool over = d.status == "completed";
            todos.push_back(ftxui::hbox({ftxui::text(over ? "   ☒ " : active ? "   ◼ " : "   ☐ ") | ftxui::color(over ? t.ok : active ? t.accent : t.muted),
                ftxui::text(cluster::one_line(active && !d.activeForm.empty() ? d.activeForm : d.content, static_cast<std::size_t>(room - 6)))
                | (over ? ftxui::color(t.muted) | ftxui::dim | ftxui::strikethrough : active ? ftxui::color(t.accent) | ftxui::bold : ftxui::color(t.text))}));
        }
        if (s.todos.size() > 8) todos.push_back(ftxui::text("   … +" + std::to_string(s.todos.size() - 8) + " more") | ftxui::color(t.muted) | ftxui::dim);
    }
    title("Todo lists", std::to_string(lists) + " session(s)");
    if (todos.empty()) out.push_back(ftxui::text("   none: a session writes its list while it works (TodoWrite)") | ftxui::color(t.muted) | ftxui::dim);
    for (ftxui::Element& e: todos)
        out.push_back(std::move(e));
    // the task queue: what runs, waits, ended (the first ones)
    std::vector<cluster::Task> shown;
    std::map<std::string, int> count;
    std::size_t archived = 0;
    for (const cluster::Task& task: tasks) {
        if (task.archived) {
            ++archived;
            continue;
        }
        ++count[task.status];
        shown.push_back(task);
    }
    const std::function<int(const cluster::Task&)> rank = [](const cluster::Task& x) {return x.status == "running" ? 0 : x.status == "queued" ? 1 : 2;};
    std::stable_sort(shown.begin(), shown.end(), [&rank](const cluster::Task& a, const cluster::Task& b) {
        return rank(a) != rank(b) ? rank(a) < rank(b) : rank(a) < 2 ? a.created < b.created : a.ended > b.ended;
    });
    title("Task queue", std::to_string(count["running"]) + " running · " + std::to_string(count["queued"]) + " waiting · " + std::to_string(count["done"]) + " done"
        + (count["failed"] > 0 ? " · " + std::to_string(count["failed"]) + " failed" : "") + (count["cancelled"] > 0 ? " · " + std::to_string(count["cancelled"]) + " cancelled" : ""));
    if (shown.empty()) out.push_back(ftxui::text("   empty: type a prompt below (a task for a free session; target | prompt: for it)") | ftxui::color(t.muted) | ftxui::dim);
    for (std::size_t i = 0; i < shown.size() && i < 10; ++i) {
        const cluster::Task& task = shown[i];
        const ftxui::Color tint = task.status == "running" ? t.ok : task.status == "queued" ? t.accent : task.status == "done" ? t.muted : task.status == "failed" ? t.error : t.warn;
        const std::string mark = task.status == "running" ? "▶" : task.status == "queued" ? (task.forced ? "»" : "◌") : task.status == "done" ? "✓" : task.status == "failed" ? "✗"
            : task.status == "stopped" ? "⏸" : "⊘";
        const std::string where = !task.session.empty() ? (this->_manager.snapshot(task.session) ? this->_manager.snapshot(task.session)->spec.name : task.session)
            : task.target.empty() ? "any free session" : task.target;
        const std::string age = task.status == "queued" ? "waits " + span(now - task.created) : task.status == "running" ? span(now - task.started) : span(now - task.ended) + " ago";
        const std::string id = task.id;
        out.push_back(item(1, ftxui::hbox({ftxui::text("  " + mark + " ") | ftxui::color(tint) | ftxui::bold, ftxui::text(task.id + "  ") | ftxui::color(t.muted),
            ftxui::text(cluster::one_line(task.prompt, static_cast<std::size_t>(std::max(20, room - 58)))) | ftxui::color(task.status == "done" ? t.muted : t.text), ftxui::filler(),
            ftxui::text("  → " + cluster::one_line(where, 16)) | ftxui::color(t.muted), ftxui::text("  by " + who(task.by)) | ftxui::color(t.muted) | ftxui::dim,
            ftxui::text("  " + age + " ") | ftxui::color(t.muted) | ftxui::dim}), [this, id]() {this->pick_("task:" + id);}));
        if (!task.reason.empty()) out.push_back(ftxui::text("       ↳ " + cluster::one_line(task.reason, static_cast<std::size_t>(room - 10))) | ftxui::color(t.warn) | ftxui::dim);
        if (const std::string traits = cluster::task_traits(task); !traits.empty()) out.push_back(ftxui::text("       · " + cluster::one_line(traits, static_cast<std::size_t>(room - 10))) | ftxui::color(t.muted) | ftxui::dim);
        if (task.status == "done" && !task.result.empty() && i < 4) out.push_back(ftxui::text("       = " + cluster::one_line(task.result, static_cast<std::size_t>(room - 10))) | ftxui::color(t.muted) | ftxui::dim);
    }
    if (shown.size() > 10) out.push_back(ftxui::text("     … +" + std::to_string(shown.size() - 10) + " more") | ftxui::color(t.muted) | ftxui::dim);
    // the heavy jobs of the resource orchestrator: the gauges of the computer, what runs, waits, is stopped (a click: kill / stop / resume / priority)
    {
        const cluster::Json jobs = this->_manager.jobsState();
        if (jobs.is_object() && !jobs.empty()) {
            const cluster::Json host = cluster::json_field(jobs, "host", cluster::Json::object());
            const int level = jobs.value("level", 0);
            title("Heavy jobs", std::to_string(jobs.value("running", 0)) + "/" + std::to_string(jobs.value("slots", 0)) + " running · " + std::to_string(jobs.value("waiting", 0)) + " waiting"
                + (jobs.value("stopped", 0) > 0 ? " · " + std::to_string(jobs.value("stopped", 0)) + " stopped" : "") + " · profile " + jobs.value("profile", std::string("low"))
                + (jobs.value("enabled", true) ? "" : " · OFF"));
            char gauge[200];
            std::snprintf(gauge, sizeof(gauge), "   load %.1f/core · %ld MB free · swap %ld MB%s", host.value("load_per_core", 0.0), host.value("mem_avail_mb", 0L), host.value("swap_used_mb", 0L),
                host.value("psi_mem", -1.0) >= 0 ? (" · stall cpu " + std::to_string(static_cast<int>(host.value("psi_cpu", 0.0))) + "% mem " + std::to_string(static_cast<int>(host.value("psi_mem", 0.0)))
                + "% io " + std::to_string(static_cast<int>(host.value("psi_io", 0.0))) + "%").c_str() : "");
            out.push_back(ftxui::hbox({ftxui::text(gauge) | ftxui::color(t.muted), ftxui::text(level == 0 ? "  ● calm" : level == 1 ? "  ● hold: nothing new starts" : "  ● reduce: jobs slowed")
                | ftxui::color(level == 0 ? t.ok : level == 1 ? t.warn : t.error), ftxui::filler()}));
            if (level > 0 && !jobs.value("pressure", std::string()).empty()) out.push_back(ftxui::text("       ↳ " + jobs.value("pressure", std::string())) | ftxui::color(t.warn) | ftxui::dim);
            std::size_t listed = 0;
            for (const cluster::Json& job: cluster::json_field(jobs, "jobs", cluster::Json::array())) {
                if (++listed > 12) break;
                const std::string state = job.value("state", std::string());
                const ftxui::Color tint = state == "running" ? t.ok : state == "queued" ? t.accent : state == "stopped" ? t.warn : state == "done" ? t.muted : state == "failed" ? t.error : t.warn;
                const std::string mark = state == "running" ? "▶" : state == "queued" ? "◌" : state == "stopped" ? "⏸" : state == "done" ? "✓" : state == "failed" ? "✗" : "⊘";
                const std::string session = job.value("session", std::string());
                const std::string age = state == "queued" ? "#" + std::to_string(job.value("position", 0)) + (job.contains("eta_s") ? " ETA " + span(job.value("eta_s", std::int64_t{0})) : std::string()) : state == "running" ? span(now - job.value("started", now))
                    : state == "stopped" ? "stopped" : span(now - job.value("ended", now)) + " ago";
                const std::string id = job.value("id", std::string());
                out.push_back(item(4, ftxui::hbox({ftxui::text("  " + mark + " ") | ftxui::color(tint) | ftxui::bold, ftxui::text(id + "  ") | ftxui::color(t.muted),
                    ftxui::text(job.value("class", std::string()) + "  ") | ftxui::color(t.accent) | ftxui::dim,
                    ftxui::text(cluster::one_line(job.value("name", std::string()).empty() ? job.value("command", std::string()) : job.value("name", std::string()), static_cast<std::size_t>(std::max(16, room - 60))))
                    | ftxui::color(state == "done" ? t.muted : t.text), ftxui::filler(), ftxui::text("  → " + cluster::one_line(session.empty() ? std::string("you") : who(session), 14)) | ftxui::color(t.muted),
                    ftxui::text("  " + age + " ") | ftxui::color(t.muted) | ftxui::dim}), [this, id]() {this->openJob_(id);}));
                if (state == "queued" && !job.value("waiting_for", std::string()).empty()) out.push_back(ftxui::text("       ↳ waits for " + cluster::one_line(job.value("waiting_for", std::string()), static_cast<std::size_t>(room - 20))) | ftxui::color(t.muted) | ftxui::dim);
                if (state == "stopped") out.push_back(ftxui::text("       ↳ " + cluster::one_line(job.value("message", std::string()), static_cast<std::size_t>(room - 10))) | ftxui::color(t.warn) | ftxui::dim);
                if (state == "killed" || state == "failed") out.push_back(ftxui::text("       ↳ " + cluster::one_line(job.value("message", std::string()), static_cast<std::size_t>(room - 10))) | ftxui::color(t.warn) | ftxui::dim);
            }
            for (const cluster::Json& d: cluster::json_field(jobs, "detected", cluster::Json::array()))
                out.push_back(ftxui::text("  ! outside the queue: " + cluster::one_line(d.value("command", std::string()), static_cast<std::size_t>(std::max(20, room - 40))) + " (" + std::to_string(d.value("cpu_seconds", 0))
                    + " s CPU, " + who(d.value("session", std::string())) + ")") | ftxui::color(t.warn) | ftxui::dim);
            if (cluster::json_field(jobs, "jobs", cluster::Json::array()).empty()) out.push_back(ftxui::text("   none: heavy commands go through xcluster-run / heavy_run and wait here for a slot") | ftxui::color(t.muted) | ftxui::dim);
        }
    }
    // the schedules: the waiting ones by their time, then the ones run / cancelled
    int waiting = 0;
    const std::vector<cluster::Schedule> planned = cluster::planned_schedules(schedules, archived, waiting);
    title("Scheduled", std::to_string(waiting) + " waiting · " + std::to_string(planned.size() - static_cast<std::size_t>(waiting)) + " run / cancelled");
    if (planned.empty()) out.push_back(ftxui::text("   none: +30m <text> or 18:00 <text> below (a prompt to the global session), or ask the global session") | ftxui::color(t.muted) | ftxui::dim);
    for (std::size_t i = 0; i < planned.size() && i < 10; ++i) {
        const cluster::Schedule& w = planned[i];
        const bool open = w.status == "waiting";
        const std::string when = open ? "in " + span(w.at - now) + " (" + cluster::clock_time(w.at) + ")" : w.status == "paused" ? "paused" : w.status == "done" ? "run " + span(now - w.last) + " ago" : "cancelled";
        const std::string where = w.action == "notify" ? "a notification" : w.action == "spawn" ? "a new session" : w.action == "task" ? "a task" : w.action == "command" ? "a command" : "→ " + (w.session == GLOBAL_ID ? std::string("global") : (this->_manager.snapshot(w.session) ? this->_manager.snapshot(w.session)->spec.name : w.session));
        const std::string id = w.id;
        out.push_back(item(2, ftxui::hbox({ftxui::text(open ? "  ⏱ " : w.status == "done" ? "  ✓ " : "  ⊘ ") | ftxui::color(open ? t.accent : w.status == "done" ? t.muted : t.warn) | ftxui::bold,
            ftxui::text(w.id + "  ") | ftxui::color(t.muted), ftxui::text(when + (w.every > 0 ? " · every " + span(static_cast<std::int64_t>(w.every) * 60) : "") + "  ") | ftxui::color(open ? t.text : t.muted),
            ftxui::text(cluster::one_line(w.text, static_cast<std::size_t>(std::max(20, room - 70)))) | ftxui::color(open ? t.text : t.muted), ftxui::filler(),
            ftxui::text("  " + where) | ftxui::color(t.muted), ftxui::text("  by " + who(w.by) + " ") | ftxui::color(t.muted) | ftxui::dim}), [this, id]() {this->pick_("sched:" + id);}));
        if (!w.reason.empty()) out.push_back(ftxui::text("       ↳ " + cluster::one_line(w.reason, static_cast<std::size_t>(room - 10))) | ftxui::color(t.warn) | ftxui::dim);
        if (const std::string rule = cluster::schedule_rule(w); !rule.empty()) out.push_back(ftxui::text("       · " + cluster::one_line(rule, static_cast<std::size_t>(room - 10))) | ftxui::color(t.muted) | ftxui::dim);
        if (!w.note.empty() && w.runs + w.skipped > 0) out.push_back(ftxui::text("       ↻ " + cluster::one_line(w.note, static_cast<std::size_t>(room - 10))) | ftxui::color(t.muted) | ftxui::dim);
    }
    if (planned.size() > 10) out.push_back(ftxui::text("     … +" + std::to_string(planned.size() - 10) + " more") | ftxui::color(t.muted) | ftxui::dim);
    if (archived > 0) {
        out.push_back(ftxui::text(""));
        out.push_back(item(3, ftxui::text("  ▸ " + std::to_string(archived) + " archived: open") | ftxui::color(t.accent), [this]() {this->pick_("archive:");}));
    }
    out.push_back(ftxui::text(""));
    out.push_back(ftxui::paragraph("  ↑↓ / j k: choose · Tab / Shift+Tab: the next / previous part · Enter / →: its actions (a todo list: its session) · "
        "PgUp / PgDn, Home / End · Alt+N / Alt+P, Ctrl+B + arrow: another session") | ftxui::color(t.muted) | ftxui::dim);
    out.push_back(ftxui::paragraph("  its actions (a click too): start / run now, cancel or delete with a reason told to the session that made it, archive · "
        "the prompt: a task (target | prompt: for it), +30m <text> / 18:00 <text>: a reminder to the global session; a schedule: pause, resume, snooze, run now, edit") | ftxui::color(t.muted) | ftxui::dim);
    return ftxui::vbox(std::move(out)) | ftxui::yframe | ftxui::size(ftxui::HEIGHT, ftxui::LESS_THAN, height) | ftxui::flex;
}
