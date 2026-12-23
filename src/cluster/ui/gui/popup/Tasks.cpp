/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Tasks.cpp

File Description:
##  Window front-end: the tasks and the scheduled jobs
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

QTextBrowser* cluster::gui_ui::Window::makeTasksView(QWidget* parent)
{
    QTextBrowser* browser = new QTextBrowser(parent);
    browser->setObjectName("tasksPanel");
    browser->setOpenLinks(false);
    browser->setFrameShape(QFrame::NoFrame);
    browser->setVisible(false);
    // without the mouse: its links by the keys (↑↓ / j k / Tab: the next one, Enter: its actions)
    browser->setTextInteractionFlags(Qt::LinksAccessibleByKeyboard | Qt::LinksAccessibleByMouse | Qt::TextSelectableByMouse);
    Outline* outline = new Outline(browser);
    outline->setObjectName("tasksOutline");
    outline->color = QColor(q_(this->theme().accent));
    outline->raise();
    browser->setTabChangesFocus(false);
    browser->installEventFilter(this);
    QObject::connect(browser, &QTextBrowser::anchorClicked, this, [this](const QUrl& url) {
        // a task / a schedule / the archive: its actions (the palette: its reason asked when it takes one); a session: shown
        const QString link = url.toString();
        if (link.startsWith("focus:")) {
            this->active = link.mid(6).toStdString();
            this->refresh(true);
        } else if (link.startsWith("job:")) { // a heavy job: its details and its output live, like an agent
            this->jobDialog(link.mid(4).toStdString());
        } else {
            this->palette(link);
        }
    });
    return browser;
}

void cluster::gui_ui::Window::jobDialog(const std::string& id)
{
    // a heavy job of the orchestrator: its state, command, session, folder, pid, memory, threads, priority, its time live, the end of
    // its output (read again every second); its actions as buttons (stop / resume, kill, priority, its session, every action)
    QDialog dialog(this);
    dialog.setWindowTitle(q_("Job " + id));
    dialog.resize(820, 560);
    QVBoxLayout* layout = new QVBoxLayout(&dialog);
    QTextBrowser* text = new QTextBrowser(&dialog);
    layout->addWidget(text, 1);
    QHBoxLayout* row = new QHBoxLayout();
    layout->addLayout(row);
    std::shared_ptr<cluster::Json> data = std::make_shared<cluster::Json>(cluster::Json::object());
    const std::function<void(const std::string&)> act = [this, id](const std::string& what) {this->run({"job_act:" + id + ":" + what, "", "", "", false}, "");};
    std::map<std::string, QPushButton*> buttons;
    for (const auto &[key, label]: std::vector<std::pair<std::string, std::string>>{{"stop", "Stop"}, {"resume", "Resume"}, {"prio_up", "Priority +1"}, {"prio_down", "Priority -1"},
        {"kill", "Kill"}, {"session", "Its session"}, {"all", "Every action…"}}) {
        QPushButton* b = new QPushButton(q_(label), &dialog);
        b->setCursor(Qt::PointingHandCursor);
        const std::string what = key;
        QObject::connect(b, &QPushButton::clicked, [this, act, what, data, id, &dialog]() {
            if (what == "session") {
                this->active = data->value("session", std::string());
                dialog.accept();
                this->refresh(true);
            } else if (what == "all") {
                dialog.accept();
                QTimer::singleShot(0, this, [this, id]() {this->palette(q_("job:" + id));});
            } else {
                act(what);
            }
        });
        buttons[key] = b;
        row->addWidget(b);
    }
    row->addStretch(1);
    QPushButton* close = new QPushButton("Close", &dialog);
    QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);
    row->addWidget(close);
    const std::function<void()> draw = [this, text, data, buttons, id]() {
        try {
            *data = this->manager.jobsCommand("job_status", {{"id", id}, {"full", true}});
        } catch (const utils::exception::IException& e) {
            (*data)["gone"] = std::string(e.info());
        }
        const cluster::Style& st = this->theme();
        const cluster::Json& j = *data;
        const std::string state = j.value("state", std::string());
        const std::int64_t now = cluster::now();
        const std::int64_t started = j.value("started", std::int64_t{0});
        const std::int64_t ended = j.value("ended", std::int64_t{0});
        const std::int64_t took = started > 0 ? std::max<std::int64_t>(0, (ended > 0 ? ended : now) - started) : 0;
        const std::string time = started > 0 ? (took < 60 ? std::to_string(took) + " s" : took < 3600 ? std::to_string(took / 60) + " min " + std::to_string(took % 60) + " s"
            : std::to_string(took / 3600) + " h " + std::to_string(took % 3600 / 60) + " min") : std::string();
        const std::string tint = state == "running" ? st.ok : state == "queued" ? st.accent : state == "stopped" ? st.warn : state == "done" ? st.muted : st.error;
        QString html = "<b>" + esc_(id) + "</b> &nbsp;" + span_(st.accent, esc_(j.value("class", std::string()))) + " &nbsp;" + span_(tint, esc_(state))
            + (time.empty() ? QString() : " &nbsp;" + span_(st.muted, q_("⏱ " + time))) + "<br><br><table>";
        const std::function<void(const std::string&, const std::string&)> line = [&html, &st](const std::string& key, const std::string& value) {
            html += "<tr><td>" + span_(st.muted, esc_(key)) + "&nbsp;&nbsp;</td><td>" + esc_(value) + "</td></tr>";
        };
        line("command", j.value("command", std::string()));
        line("session", j.value("session", std::string()).empty() ? std::string("you") : j.value("session", std::string()));
        line("folder", cluster::short_path(j.value("cwd", std::string())));
        line("process", (j.value("pid", 0) > 0 ? "pid " + std::to_string(j.value("pid", 0)) + " · " : std::string()) + (j.value("rss_mb", 0) > 0 ? std::to_string(j.value("rss_mb", 0))
            + " MB in use · " : std::string()) + "~" + std::to_string(j.value("ram_mb", 0)) + " MB planned" + (j.value("threads", 0) > 0 ? " · " + std::to_string(j.value("threads", 0))
            + " thread(s)" : std::string()) + " · priority " + std::to_string(j.value("prio", 0)) + " · " + j.value("origin", std::string()));
        line("now", j.contains("gone") ? j.value("gone", std::string()) : j.value("message", std::string()));
        html += "</table><br><b>output</b>" + span_(st.muted, esc_(j.value("log", std::string()).empty() ? std::string() : " (" + cluster::short_path(j.value("log", std::string())) + ")"))
            + "<pre>" + esc_(cluster::tail_of(j.value("tail", std::string("(nothing yet)")), 3000)) + "</pre>";
        const int scrolled = text->verticalScrollBar()->value();
        const bool bottom = scrolled >= text->verticalScrollBar()->maximum() - 4;
        text->setHtml(html);
        text->verticalScrollBar()->setValue(bottom ? text->verticalScrollBar()->maximum() : scrolled);
        const bool live = state == "queued" || state == "running" || state == "stopped";
        buttons.at("stop")->setVisible(state == "running");
        buttons.at("resume")->setVisible(state == "stopped");
        buttons.at("prio_up")->setVisible(live);
        buttons.at("prio_down")->setVisible(live);
        buttons.at("kill")->setVisible(live);
        buttons.at("session")->setVisible(!j.value("session", std::string()).empty());
    };
    draw();
    QTimer timer(&dialog);
    QObject::connect(&timer, &QTimer::timeout, &dialog, draw);
    timer.start(1000);
    dialog.exec();
}

void cluster::gui_ui::Window::showTasks(void)
{
    // the Tasks session: shown in place of a session (list, tabs), its cell chosen (grid)
    this->active = TASKS_ID;
    this->refresh(true);
}

void cluster::gui_ui::Window::fillTasks(QTextBrowser* browser)
{
    // the todo lists of the sessions, the task queue, the schedules, the archive (a link each: its actions)
    const cluster::Style& st = this->theme();
    const std::int64_t now = cluster::now();
    const std::function<std::string(std::int64_t)> span = [](std::int64_t s) {
        s = std::max<std::int64_t>(0, s);
        return s < 60 ? std::to_string(s) + "s" : s < 3600 ? std::to_string(s / 60) + "m" : s < 86400 ? std::to_string(s / 3600) + "h" : std::to_string(s / 86400) + "d";
    };
    const std::function<std::string(const std::string&)> who = [this](const std::string& by) {
        if (by.empty()) return std::string("you");
        if (by == GLOBAL_ID) return std::string("global");
        const std::optional<cluster::Snapshot> s = this->manager.snapshot(by);
        return s ? s->spec.name : by;
    };
    const std::function<QString(const std::string&)> link = [&st](const std::string& href) {
        return "<a href=\"" + q_(href) + "\" style=\"color:" + q_(st.text) + ";text-decoration:none\">";
    };
    QString html = "<style>td{padding:3px 8px;} h3{color:" + q_(st.accent) + ";margin:14px 0 4px 0;} .m{color:" + q_(st.muted) + ";}</style>";
    html += "<p class=m>the todo lists of the sessions, the task queue, the schedules · a click on one: its actions · the prompt: a task "
        "(target | prompt: for it), +30m &lt;text&gt; / 18:00 &lt;text&gt;: a reminder</p>";
    // the todo lists
    QString todos;
    for (const cluster::Snapshot& s: this->manager.shown()) {
        if (s.todos.empty()) continue;
        const auto done = std::count_if(s.todos.begin(), s.todos.end(), [](const cluster::Todo& d) {return d.status == "completed";});
        todos += "<p>" + link("focus:" + s.spec.id) + "<b>" + esc_(s.spec.global ? "global" : s.spec.name) + "</b></a> " + span_(st.muted, QString::number(done) + "/"
            + QString::number(s.todos.size()) + " done") + "<br>";
        for (const cluster::Todo& d: s.todos) {
            const bool over = d.status == "completed";
            const bool doing = d.status == "in_progress";
            todos += "&nbsp;&nbsp;" + span_(over ? st.ok : doing ? st.accent : st.muted, over ? "☒" : doing ? "◼" : "☐") + " "
                + (over ? "<s>" + span_(st.muted, esc_(d.content)) + "</s>" : doing ? "<b>" + span_(st.accent, esc_(d.activeForm.empty() ? d.content : d.activeForm)) + "</b>"
                : esc_(d.content)) + "<br>";
        }
        todos += "</p>";
    }
    html += "<h3>Todo lists</h3>" + (todos.isEmpty() ? "<p class=m>none: a session writes its list while it works</p>" : todos);
    // the task queue
    std::vector<cluster::Task> tasks;
    std::size_t archived = 0;
    std::map<std::string, int> count;
    for (const cluster::Task& t: this->manager.tasks()) {
        if (t.archived) {
            ++archived;
            continue;
        }
        ++count[t.status];
        tasks.push_back(t);
    }
    const std::function<int(const cluster::Task&)> rank = [](const cluster::Task& x) {return x.status == "running" ? 0 : x.status == "queued" ? 1 : 2;};
    std::stable_sort(tasks.begin(), tasks.end(), [&rank](const cluster::Task& a, const cluster::Task& b) {
        return rank(a) != rank(b) ? rank(a) < rank(b) : rank(a) < 2 ? a.created < b.created : a.ended > b.ended;
    });
    html += "<h3>Task queue</h3><p class=m>" + QString::number(count["running"]) + " running · " + QString::number(count["queued"]) + " waiting · "
        + QString::number(count["done"]) + " done" + (count["failed"] ? " · " + QString::number(count["failed"]) + " failed" : QString())
        + (count["cancelled"] ? " · " + QString::number(count["cancelled"]) + " cancelled" : QString()) + "</p><table width=100%>";
    for (std::size_t i = 0; i < tasks.size() && i < 12; ++i) {
        const cluster::Task& t = tasks[i];
        const std::string tint = t.status == "running" ? st.ok : t.status == "queued" ? st.accent : t.status == "failed" ? st.error : t.status == "cancelled" ? st.warn : st.muted;
        const std::string mark = t.status == "running" ? "▶" : t.status == "queued" ? (t.forced ? "»" : "◌") : t.status == "done" ? "✓" : t.status == "failed" ? "✗"
            : t.status == "stopped" ? "⏸" : "⊘";
        const std::string where = !t.session.empty() ? (this->manager.snapshot(t.session) ? this->manager.snapshot(t.session)->spec.name : t.session) : t.target.empty() ? "any" : t.target;
        const std::string age = t.status == "queued" ? "waits " + span(now - t.created) : t.status == "running" ? span(now - t.started) : span(now - t.ended) + " ago";
        html += "<tr><td width=18>" + span_(tint, q_(mark)) + "</td><td width=\"55%\">" + link("task:" + t.id) + span_(st.muted, q_(t.id)) + " " + esc_(cluster::one_line(t.prompt, 90)) + "</a>"
            + (t.reason.empty() ? QString() : "<br>" + span_(st.warn, "↳ " + esc_(t.reason)))
            + (cluster::task_traits(t).empty() ? QString() : "<br>" + span_(st.muted, "· " + esc_(cluster::task_traits(t))))
            + (t.status == "done" && !t.result.empty() && i < 4 ? "<br>" + span_(st.muted, "= " + esc_(cluster::one_line(t.result, 120))) : QString()) + "</td><td class=m>→ " + esc_(where) + "</td><td class=m>by "
            + esc_(who(t.by)) + "</td><td class=m>" + q_(age) + "</td></tr>";
    }
    html += "</table>" + (tasks.size() > 12 ? "<p class=m>… +" + QString::number(tasks.size() - 12) + " more</p>" : QString())
        + (tasks.empty() ? "<p class=m>empty: type a prompt below</p>" : QString());
    // the heavy jobs of the resource orchestrator: the gauges of the computer, what runs, waits, is stopped
    if (const cluster::Json jobs = this->manager.jobsState(); jobs.is_object() && !jobs.empty()) {
        const cluster::Json host = jobs.value("host", cluster::Json::object());
        const int level = jobs.value("level", 0);
        char gauge[200];
        std::snprintf(gauge, sizeof(gauge), "load %.1f/core · %ld MB free · swap %ld MB", host.value("load_per_core", 0.0), host.value("mem_avail_mb", 0L), host.value("swap_used_mb", 0L));
        html += "<h3>Heavy jobs</h3><p class=m>" + QString::number(jobs.value("running", 0)) + "/" + QString::number(jobs.value("slots", 0)) + " running · " + QString::number(jobs.value("waiting", 0))
            + " waiting" + (jobs.value("stopped", 0) > 0 ? " · " + QString::number(jobs.value("stopped", 0)) + " stopped" : QString()) + " · profile " + q_(jobs.value("profile", std::string("low")))
            + (jobs.value("enabled", true) ? QString() : QString(" · OFF")) + "<br>" + q_(gauge) + " · "
            + span_(level == 0 ? st.ok : level == 1 ? st.warn : st.error, level == 0 ? "calm" : level == 1 ? "hold: nothing new starts" : "reduce: jobs slowed")
            + (level > 0 && !jobs.value("pressure", std::string()).empty() ? "<br>" + span_(st.warn, "↳ " + esc_(jobs.value("pressure", std::string()))) : QString()) + "</p><table width=100%>";
        std::size_t listed = 0;
        for (const cluster::Json& job: jobs.value("jobs", cluster::Json::array())) {
            if (++listed > 14) break;
            const std::string state = job.value("state", std::string());
            const std::string tint = state == "running" ? st.ok : state == "queued" ? st.accent : state == "failed" ? st.error : state == "done" ? st.muted : st.warn;
            const std::string mark = state == "running" ? "▶" : state == "queued" ? "◌" : state == "stopped" ? "⏸" : state == "done" ? "✓" : state == "failed" ? "✗" : "⊘";
            const std::string session = job.value("session", std::string());
            const std::string age = state == "queued" ? "#" + std::to_string(job.value("position", 0)) + " ETA " + span(job.value("eta_s", std::int64_t{0})) : state == "running" ? span(now - job.value("started", now))
                : state == "stopped" ? "stopped" : span(now - job.value("ended", now)) + " ago";
            const std::string id = job.value("id", std::string());
            html += "<tr><td width=18>" + span_(tint, q_(mark)) + "</td><td width=\"55%\">" + link("job:" + id) + span_(st.muted, q_(id)) + " " + span_(st.accent, q_(job.value("class", std::string()))) + " "
                + esc_(cluster::one_line(job.value("name", std::string()).empty() ? job.value("command", std::string()) : job.value("name", std::string()), 90)) + "</a>"
                + (state == "queued" && !job.value("waiting_for", std::string()).empty() ? "<br>" + span_(st.muted, "↳ waits for " + esc_(job.value("waiting_for", std::string()))) : QString())
                + (state == "stopped" || state == "killed" || state == "failed" ? "<br>" + span_(st.warn, "↳ " + esc_(job.value("message", std::string()))) : QString())
                + "</td><td class=m>→ " + esc_(session.empty() ? std::string("you") : who(session)) + "</td><td class=m>" + q_(age) + "</td></tr>";
        }
        html += "</table>";
        for (const cluster::Json& d: jobs.value("detected", cluster::Json::array()))
            html += "<p>" + span_(st.warn, "! outside the queue: " + esc_(cluster::one_line(d.value("command", std::string()), 100)) + " (" + QString::number(d.value("cpu_seconds", 0)) + " s CPU, "
                + esc_(who(d.value("session", std::string()))) + ")") + "</p>";
        if (jobs.value("jobs", cluster::Json::array()).empty()) html += "<p class=m>none: heavy commands go through xcluster-run / heavy_run and wait here for a slot</p>";
    }
    // the schedules
    std::vector<cluster::Schedule> planned;
    int waiting = 0;
    for (const cluster::Schedule& w: this->manager.schedules()) {
        if (w.archived) {
            ++archived;
            continue;
        }
        waiting += w.status == "waiting" ? 1 : 0;
        planned.push_back(w);
    }
    std::stable_sort(planned.begin(), planned.end(), [](const cluster::Schedule& a, const cluster::Schedule& b) {
        return (a.status == "waiting") != (b.status == "waiting") ? a.status == "waiting" : a.status == "waiting" ? a.at < b.at : a.last > b.last;
    });
    html += "<h3>Scheduled</h3><p class=m>" + QString::number(waiting) + " waiting · " + QString::number(planned.size() - static_cast<std::size_t>(waiting)) + " run / cancelled</p><table width=100%>";
    for (std::size_t i = 0; i < planned.size() && i < 12; ++i) {
        const cluster::Schedule& w = planned[i];
        const bool open = w.status == "waiting";
        const std::string when = open ? "in " + span(w.at - now) + " (" + cluster::clock_time(w.at) + ")" : w.status == "paused" ? "paused" : w.status == "done" ? "run " + span(now - w.last) + " ago" : "cancelled";
        html += "<tr><td width=18>" + span_(open ? st.accent : w.status == "done" ? st.muted : st.warn, open ? "⏱" : w.status == "done" ? "✓" : "⊘") + "</td><td>" + link("sched:" + w.id)
            + span_(st.muted, q_(w.id)) + " " + esc_(cluster::one_line(w.text, 80)) + "</a>" + (w.reason.empty() ? QString() : "<br>" + span_(st.warn, "↳ " + esc_(w.reason)))
            + (cluster::schedule_rule(w).empty() ? QString() : "<br>" + span_(st.muted, "· " + esc_(cluster::schedule_rule(w))))
            + (w.note.empty() || w.runs + w.skipped == 0 ? QString() : "<br>" + span_(st.muted, "↻ " + esc_(cluster::one_line(w.note, 100))))
            + "</td><td class=m width=\"22%\">" + q_(when + (w.every > 0 ? " · every " + span(static_cast<std::int64_t>(w.every) * 60) : "")) + "</td><td class=m>"
            + esc_(w.action == "notify" ? std::string("a notification") : w.action == "spawn" ? std::string("a new session") : w.action == "task" ? std::string("a task") : w.action == "command" ? std::string("a command") : "→ " + (w.session == GLOBAL_ID ? std::string("global") : w.session)) + "</td><td class=m>by "
            + esc_(who(w.by)) + "</td></tr>";
    }
    html += "</table>" + (planned.empty() ? "<p class=m>none</p>" : QString());
    if (archived > 0) html += "<p>" + link("archive:") + span_(st.accent, "▸ " + QString::number(archived) + " archived: open") + "</a></p>";
    if (html.toStdString() == this->tasksShownHtml && browser == this->tasksView) return; // unchanged: its scroll kept
    if (browser == this->tasksView) this->tasksShownHtml = html.toStdString();
    const int scroll = browser->verticalScrollBar()->value();
    browser->setHtml(html);
    browser->verticalScrollBar()->setValue(scroll);
}
