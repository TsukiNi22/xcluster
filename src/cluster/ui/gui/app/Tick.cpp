/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Tick.cpp

File Description:
##  Window front-end: what it does at each tick (refresh, the upgrades, the scans)
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"
#include "cluster/base/Field.hpp"
#include <QWindow>

void cluster::gui_ui::Window::autonomeShow(const std::vector<cluster::Snapshot>& sessions)
{
    // the autonomous mode: a modal dashboard over the window (keys, clicks, shortcuts blocked), quit = two confirmations, then its recap
    const cluster::Json a = this->manager.autonome();
    if (!a.value("on", false)) {
        if (this->autonomeCover != nullptr) this->autonomeCover->hide();
        return;
    }
    const cluster::Style st = this->theme();
    if (this->autonomeCover == nullptr) {
        this->autonomeCover = new QDialog(this, Qt::Dialog | Qt::FramelessWindowHint);
        this->autonomeCover->setModal(true);
        this->autonomeCover->setWindowModality(Qt::ApplicationModal);
        QVBoxLayout* layout = new QVBoxLayout(this->autonomeCover);
        this->autonomeText = new QLabel(this->autonomeCover);
        this->autonomeText->setTextFormat(Qt::RichText);
        this->autonomeText->setWordWrap(true);
        this->autonomeText->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        layout->addWidget(this->autonomeText, 1);
        QHBoxLayout* buttons = new QHBoxLayout();
        buttons->addStretch(1);
        this->autonomeStay = new QPushButton("Stay", this->autonomeCover);
        this->autonomeQuit = new QPushButton("Quit", this->autonomeCover);
        buttons->addWidget(this->autonomeStay);
        buttons->addWidget(this->autonomeQuit);
        layout->addLayout(buttons);
        QObject::connect(this->autonomeStay, &QPushButton::clicked, [this]() {
            this->autonomeStep = 0;
            this->refresh(true);
        });
        QObject::connect(this->autonomeQuit, &QPushButton::clicked, [this]() {
            if (this->autonomeStep == 0) {
                this->autonomeStep = 1;
                this->refresh(true);
                return;
            }
            this->autonomeStep = 0;
            try {
                const cluster::Json done = this->manager.autonomeStop(true);
                this->autonomeCover->hide();
                QMessageBox::information(this, "Back: what happened", q_(done.value("recap", std::string("autonomous mode off"))));
            } catch (const utils::exception::IException& e) {
                this->message(e.info(), true);
            }
            this->refresh(true);
        });
        // Esc never closes it: only Quit (twice)
        this->autonomeCover->installEventFilter(this);
    }
    const cluster::Json o = cluster::json_field(a, "options", cluster::Json::object());
    const cluster::Json c = cluster::json_field(a, "counts", cluster::Json::object());
    const std::int64_t since = (cluster::now() - a.value("since", cluster::now())) / 60;
    QString html = "<h2 style=\"margin:0\">" + esc_(std::string(a.value("over", false) ? "Autonomous mode - window over" : a.value("finished", false) ? "Autonomous mode - all done"
        : "Autonomous mode") + " · " + (since >= 60 ? std::to_string(since / 60) + " h " : std::string()) + std::to_string(since % 60) + " min") + "</h2>"
        + span_(st.muted, esc_("permissions " + o.value("permissions", std::string()) + " · models " + o.value("models", std::string()) + " · questions "
            + o.value("questions", std::string()) + " · global's questions " + o.value("global_questions", std::string()) + " · retries "
            + (o.value("retries", 0) > 0 ? std::to_string(o.value("retries", 0)) : std::string("no limit")) + " · on by " + a.value("by", std::string("user"))))
        + "<table cellspacing=\"6\" cellpadding=\"6\"><tr>";
    for (const char* key: {"allowed", "denied", "answered", "global", "waiting", "retried"})
        html += "<td style=\"border:1px solid " + q_(st.border) + "\"><span style=\"font-size:15pt;font-weight:600\">" + QString::number(c.value(key, 0)) + "</span><br>"
            + span_(st.muted, key) + "</td>";
    html += "</tr></table><table cellspacing=\"2\">";
    for (const cluster::Snapshot& s: sessions)
        if (s.state != cluster::State::Stopped)
            html += "<tr><td><b>" + esc_(s.spec.name) + "</b>&nbsp;</td><td>" + span_(st.muted, esc_(std::string(cluster::state_label(s)) + (s.spec.summary.empty() ? ""
                : " · " + cluster::one_line(s.spec.summary, 80)))) + "</td><td align=\"right\">" + span_(st.muted, "&nbsp;&nbsp;" + q_(this->manager.tokensLabel(s, true)).toHtmlEscaped().replace(" ", "&nbsp;")) + "</td></tr>";
    html += "</table>";
    const cluster::Json log = cluster::json_field(a, "log", cluster::Json::array());
    for (std::size_t i = log.size() > 6 ? log.size() - 6 : 0; i < log.size(); ++i)
        html += "<br>" + span_(st.muted, "<span style=\"font-family:monospace;font-size:9pt\">" + esc_(cluster::clock_time(log[i].value("at", static_cast<std::int64_t>(0))) + " "
            + log[i].value("name", std::string("xcluster")) + ": " + log[i].value("decision", std::string()) + " - " + cluster::one_line(log[i].value("what", std::string()), 90)) + "</span>");
    if (this->autonomeStep == 1) html += "<br><br><b>" + span_(st.error, "Quit the autonomous mode? Nothing is decided for you any more.") + "</b>";
    this->autonomeText->setText(html);
    this->autonomeQuit->setText(this->autonomeStep == 1 ? "Yes, quit the mode" : "Quit");
    this->autonomeStay->setVisible(this->autonomeStep == 1);
    this->autonomeCover->setGeometry(this->geometry());
    if (!this->autonomeCover->isVisible()) this->autonomeCover->show();
    this->autonomeCover->raise();
}

void cluster::gui_ui::Window::refresh(const bool force)
{
    // nothing copied nor built before knowing it is needed: a change drawn at most every 150 ms (a stream changes at each tick), a turn
    // running twice a second (its times, its counts)
    const std::uint64_t version = this->manager.version() + this->app.voice->version();
    const std::int64_t tick = cluster::now_ms();
    const std::string look = this->active + "\n" + this->labelFilter + "\n" + std::to_string(this->expanded) + std::to_string(this->autonomeStep);
    const bool whole = force || this->signature.empty() || look != this->drawnShown;
    const bool due = whole || (version != this->lastVersion ? tick - this->drawnAt >= 150 : this->working && tick - this->drawnAt >= 500);
    if (!due) {
        this->animate();
        return;
    }
    this->rebuild();
    this->lastVersion = version;
    this->drawnAt = tick;
    this->beatAt = tick;
    this->drawnShown = this->active + "\n" + this->labelFilter + "\n" + std::to_string(this->expanded) + std::to_string(this->autonomeStep); // rebuild may change it
    const std::vector<cluster::Snapshot> sessions = this->manager.shown();
    const cluster::Style& st = this->theme();
    this->autonomeShow(sessions);
    if (this->simpleHome != nullptr) this->refreshSimple();

    if (this->folders != nullptr) {
        // the tree: a folder, its sessions (their state, labels and what they do), kept open as it was
        std::map<std::string, std::vector<const cluster::Snapshot*>> byFolder;
        for (const cluster::Snapshot& s: sessions)
            byFolder[cluster::short_path(s.spec.cwd)].push_back(&s);
        std::set<QString> closed;
        for (int i = 0; i < this->folders->topLevelItemCount(); ++i)
            if (!this->folders->topLevelItem(i)->isExpanded()) closed.insert(this->folders->topLevelItem(i)->text(0));
        const QTreeWidgetItem* was = this->folders->currentItem();
        const QString chosen = was == nullptr ? QString() : was->data(0, Qt::UserRole).toString().isEmpty() ? "folder:" + was->text(0) : was->data(0, Qt::UserRole).toString();
        this->folders->clear();
        for (const auto &[folder, members]: byFolder) {
            QTreeWidgetItem* top = new QTreeWidgetItem(this->folders, {q_(folder)});
            top->setForeground(0, QColor(q_(st.accent)));
            for (const cluster::Snapshot* s: members) {
                std::string labels = s->spec.category;
                for (const std::string& tag: s->spec.tags)
                    labels += (labels.empty() ? "#" : " #") + tag;
                QTreeWidgetItem* row = new QTreeWidgetItem(top, {q_(s->spec.global ? "global" : s->spec.name), q_(s->asked() > 0 ? "waiting for you"
                    : cluster::background_busy(*s) ? "~_~ background" : cluster::state_label(*s)), q_(labels), q_(cluster::one_line(s->spec.summary, 80))});
                row->setData(0, Qt::UserRole, q_(s->spec.id));
                if (chosen == q_(s->spec.id)) this->folders->setCurrentItem(row);
                row->setForeground(1, QColor(q_(s->asked() > 0 ? st.warn : s->state == cluster::State::Working ? st.ok : s->state == cluster::State::Error
                    ? st.error : cluster::background_busy(*s) ? busy_color_(st) : st.muted)));
            }
            top->setExpanded(!closed.contains(q_(folder)));
            if (chosen == "folder:" + q_(folder)) this->folders->setCurrentItem(top);
        }
        this->folders->resizeColumnToContents(0);
        this->folders->resizeColumnToContents(1);
    }
    if (this->hub != nullptr) {
        this->hub->filter = this->labelFilter;
        this->hub->populate(sessions, st, this->active, this->manager.taxonomy(), this->hub->archived ? this->manager.trash() : std::vector<cluster::SessionSpec>());
        const bool global = std::any_of(sessions.begin(), sessions.end(), [](const cluster::Snapshot& s) {return s.spec.id == GLOBAL_ID;});
        QString note;
        if (sessions.size() <= (global ? 1U : 0U)) note += "No sub-session yet: ask the global session, or create one (Ctrl+T). ";
        if (!global) note += "No global session (settings › Global session). ";
        this->hubNote->setText(esc_(note.toStdString()) + span_(st.muted, "drag · wheel · z q s d / arrows · e / a zoom · 0 whole · Tab: a node · Enter: open · F: its tree · Esc: the list"));
    }
    if (this->list) {
        const QSignalBlocker block(this->list);
        const int scrolled = this->list->verticalScrollBar()->value();   // where it was scrolled to, kept over the refresh
        int used = 0;       // the rows drawn: the ones of before kept and changed in place
        int current = -1;
        this->listWidth = this->list->viewport()->width();
        const std::function<void(const QString&, const QString&, const bool)> put = [this, &used](const QString& text, const QString& tip, const bool wrap) {
            QListWidgetItem* item = used < this->list->count() ? this->list->item(used) : new QListWidgetItem(this->list);
            QLabel* row = qobject_cast<QLabel*>(this->list->itemWidget(item));
            const bool made = row == nullptr;
            if (made) {
                row = new QLabel(this->list);
                row->setTextFormat(Qt::RichText);
                row->setAttribute(Qt::WA_TransparentForMouseEvents);
                row->setContentsMargins(10, 7, 10, 7);
            }
            row->setWordWrap(wrap);
            const bool changed = made || row->text() != text;
            if (changed) row->setText(text);
            if (item->toolTip() != tip) item->setToolTip(tip);
            const int width = wrap ? this->listWidth : 0;
            if (changed || item->data(Qt::UserRole).toInt() != width) { // measured again only then
                item->setData(Qt::UserRole, width);
                item->setSizeHint(QSize(0, (wrap ? row->heightForWidth(width) : row->sizeHint().height()) + 4));
            }
            if (made) this->list->setItemWidget(item, row);
            ++used;
        };
        {
            // the Tasks session: first, what runs / waits / is scheduled
            const std::vector<cluster::Task> tasks = this->manager.tasks();
            const std::vector<cluster::Schedule> planned = this->manager.schedules();
            const auto running = std::count_if(tasks.begin(), tasks.end(), [](const cluster::Task& t) {return t.status == "running";});
            const auto queued = std::count_if(tasks.begin(), tasks.end(), [](const cluster::Task& t) {return t.status == "queued";});
            const auto waiting = std::count_if(planned.begin(), planned.end(), [](const cluster::Schedule& w) {return w.status == "waiting";});
            put(span_(st.accent, "☰") + "&nbsp; <b>Tasks</b>" + (running > 0 ? "&nbsp; " + span_(st.ok, QString::number(running) + " ▶") : QString()) + "<br>"
                + span_(st.muted, "<span style=\"font-family:monospace;font-size:8.5pt\">" + QString::number(queued) + " waiting · " + QString::number(waiting) + " scheduled</span>"),
                "the todo lists of the sessions, the task queue, the schedules", false);
            if (this->active == TASKS_ID) current = 0;
        }
        const bool grouped = this->manager.ui("group_by_category", this->manager.config().groupByCategory ? "true" : "false") == "true";
        const cluster::Taxonomy taxonomy = this->manager.taxonomy();
        const cluster::Snapshot* before = nullptr;
        const int room = std::max(120, this->listWidth - 26);
        QFont small = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        small.setPointSizeF(8.5);
        QFont bold = this->list->font();
        bold.setBold(true);
        const QFontMetrics smallMetrics(small);
        const QFontMetrics boldMetrics(bold);
        const std::vector<std::string> heads = this->manager.shownHeads(sessions);
        std::string head;  // the bar of a tree / of the annexes, drawn over the first session of its group shown
        for (std::size_t at = 0; at < sessions.size(); ++at) {
            const cluster::Snapshot& s = sessions[at];
            if (!heads[at].empty()) head = heads[at];
            // grouped: the category over the first session of each group; its chips (category, tags) under its description
            if (!this->labelFilter.empty() && !s.spec.global && !taxonomy.under(s.spec, this->labelFilter, true)) continue;   // a node chosen in the hub
            QString header;
            const bool barred = !head.empty();
            if (barred) {
                header += "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"3\" style=\"margin-bottom:4px\"><tr><td bgcolor=\"" + q_(mix_(st.surface, head == "Annexes"
                    ? st.muted : st.accent, 0.25)) + "\">" + span_(head == "Annexes" ? st.muted : st.accent, "<b>━ " + esc_(head) + "</b>") + "</td></tr></table>";
                head.clear();
            }
            const bool root = cluster::kind_of(s.spec) == cluster::SessionKind::Global;
            if (grouped && !root) {
                // the heads of the taxonomy: the levels of its path the previous session did not have, nested (none: "no category")
                const std::vector<std::string> path = taxonomy.group(s.spec);
                const std::vector<std::string> beforePath = before == nullptr || barred || cluster::kind_of(before->spec) == cluster::SessionKind::Global
                    ? std::vector<std::string>{"\x01"} : taxonomy.group(before->spec);
                if (path != beforePath)
                    for (std::size_t depth = path.empty() ? 0: cluster::Taxonomy::common_prefix(beforePath, path); depth < std::max<std::size_t>(path.size(), 1); ++depth) {
                        const std::string node = depth < path.size() ? path[depth] : std::string();
                        header += "<div style=\"margin-left:" + QString::number(static_cast<int>(depth) * 12) + "px\">" + span_(node.empty() ? st.muted : chip_color_(node),
                            "<b>▾ " + esc_(node.empty() ? std::string("no category") : node) + "</b>") + "</div>";
                    }
            }
            before = &s;
            QString chips;
            if (!s.spec.category.empty()) chips += "<br>" + pill_(s.spec.category, st.bg, chip_color_(s.spec.category), false, true, 8.2);
            if (!s.spec.role.empty()) // its role in a team of providers: role·provider, muted
                chips += (chips.isEmpty() ? "<br>" : " ") + pill_(s.spec.role + "·" + s.spec.backend.substr(0, s.spec.backend.find('/')), st.muted, st.bg, false, false, 8.2, true);
            for (const std::string& tag: s.spec.tags)
                chips += (chips.isEmpty() ? "<br>" : " ") + pill_("#" + tag, chip_color_(tag), st.bg, false, false, 8.2, true);
            const std::string dot = s.state == cluster::State::Working ? st.ok : s.state == cluster::State::Waiting || s.asked() > 0 ? st.warn
                : s.state == cluster::State::Error ? st.error : cluster::background_busy(s) ? busy_color_(st) : st.muted;
            const char* face = s.asked() > 0 ? "•_•" : s.state == cluster::State::Working ? ">_<" : s.state == cluster::State::Error ? "o_o" : cluster::background_busy(s) ? "~_~" : "-_-";
            const cluster::TodoCount todo = cluster::todo_count(s); // its task list (stale: warn)
            // the name gives way to what follows it on its line (its face, task list, badge, tokens): a number never wrapped nor cut
            const QString counted = q_(this->manager.tokensLabel(s, false));
            const int beside = static_cast<int>(smallMetrics.horizontalAdvance(counted)) + (todo.total > 0 ? 48 : 0) + (s.asked() == 0 ? 0 : 20);
            const QString name = boldMetrics.elidedText(q_(s.spec.name), Qt::ElideRight, std::max(40, room - 72 - beside));
            const QString what = smallMetrics.elidedText(q_(s.spec.summary.empty() ? s.spec.backend.substr(0, s.spec.backend.find('/')) + " · " + cluster::short_path(s.spec.cwd)
                : cluster::one_line(s.spec.summary, 400)), Qt::ElideRight, room);
            const cluster::Json kind = cluster::kind_style_json(s.spec); // its kind: an icon before its name
            const QString text = header + "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\"><tr><td>" + span_(dot, "●") + "&nbsp;"
                + span_(kind.value("color", st.muted), q_(kind.value("icon", std::string()))) + "&nbsp;<b>" + name.toHtmlEscaped() + "</b>&nbsp; "
                + pill_(face, dot, mix_(st.surface, dot, 0.22))
                + (cluster::keep_warm_on(this->manager.config(), s) ? "&nbsp;" + span_(st.warn, "♨") : QString()) // kept warm
                + (todo.total > 0 ? "&nbsp;&nbsp;" + span_(todo.stale ? st.warn : st.accent, "✓" + QString::number(todo.done) + "/" + QString::number(todo.total)) : QString())
                + (s.asked() == 0 ? QString() : "&nbsp;&nbsp;" + span_(st.warn, "<b>" + QString::number(s.asked()) + "</b>"))
                + "</td><td align=\"right\">" + span_(st.muted, "<span style=\"font-family:monospace;font-size:9pt\">&nbsp;&nbsp;" + counted.toHtmlEscaped().replace(" ", "&nbsp;")
                + "</span>") + "</td></tr></table>" + span_(st.muted, "<span style=\"font-family:monospace;font-size:8.5pt;white-space:pre\">" + what.toHtmlEscaped()
                + "</span>") + chips;
            if (s.spec.id == this->active) current = used;
            put(text, q_((s.spec.summary.empty() ? std::string() : s.spec.summary + "\n") + cluster::short_path(s.spec.cwd)
                + (s.spec.category.empty() && s.spec.tags.empty() ? std::string() : "\n" + cluster::label_text(s.spec))
                + "\n" + this->manager.tokensTooltip(s)), true);
        }
        while (this->list->count() > used)
            delete this->list->takeItem(this->list->count() - 1);
        this->list->setCurrentRow(current);
        // back where it was; the session shown brought in view when it changes, or the height of the list does
        this->list->doItemsLayout();
        this->list->verticalScrollBar()->setValue(scrolled);
        const std::string follow = this->active + "/" + std::to_string(this->list->viewport()->height());
        if (follow != this->listShown && this->list->currentItem() != nullptr) {
            this->list->scrollToItem(this->list->currentItem(), QAbstractItemView::EnsureVisible);
            this->listShown = follow;
        }
    }
    if (this->gridArea != nullptr && this->gridShown != this->active && this->views.contains(this->active)) {
        this->gridShown = this->active; // once its cell is laid out
        QTimer::singleShot(0, this->gridArea, [area = this->gridArea, view = this->views[this->active]]() {area->ensureWidgetVisible(view, 0, 0);});
    }
    if (this->tabs) {
        const QSignalBlocker block(this->tabs);
        if (this->active == TASKS_ID) this->tabs->setCurrentIndex(0);
        for (std::size_t i = 0; i < sessions.size() && static_cast<int>(i) + 1 < this->tabs->count(); ++i) {
            this->tabs->setTabText(static_cast<int>(i) + 1, q_(sessions[i].spec.name + (sessions[i].permissions.empty() ? "" : " !")));
            if (sessions[i].spec.id == this->active) this->tabs->setCurrentIndex(static_cast<int>(i) + 1);
        }
    }
    this->reveal.frameStart();
    this->working = false;
    // one session that cannot be drawn: told, the others and the rest of the window drawn
    const std::function<void(cluster::gui_ui::SessionView*, const cluster::Snapshot&, const bool)> update_view = [&](cluster::gui_ui::SessionView* view, const cluster::Snapshot& s,
        const bool compact) {
        try {
            view->update(s, st, this->manager, compact, this->reveal, this->expanded);
        } catch (const std::exception& e) {
            cluster::debug("render", "session " + s.spec.id + " could not be drawn: " + e.what());
            this->message(s.spec.name + " could not be drawn: " + cluster::one_line(e.what(), 160), true);
        }
    };
    for (const cluster::Snapshot& s: sessions) {
        this->working |= s.state == cluster::State::Working;
        auto it = this->views.find(s.spec.id);
        if (it != this->views.end()) {
            const bool on = s.spec.id == this->active;
            if (!it->second->property("active").isValid() || it->second->property("active").toBool() != on) { // styled again: only then
                it->second->setProperty("active", on);
                it->second->style()->unpolish(it->second);
                it->second->style()->polish(it->second);
            }
            update_view(it->second, s, true);
        } else if (s.spec.id == this->active && this->views.contains("")) {
            this->views[""]->id = s.spec.id;
            update_view(this->views[""], s, false);
        }
    }
    this->showProgress();
    this->showFailure();
    // the Tasks session shown: its view in place of the session
    const bool gridCell = this->manager.ui("layout", this->manager.config().layout) == "grid";   // the grid: the Tasks always a cell of it
    const bool tasksShown = (this->active == TASKS_ID || gridCell) && this->tasksView != nullptr;
    if (this->views.contains("") && this->tasksView != nullptr) this->views[""]->setVisible(!tasksShown);
    if (this->tasksView != nullptr) {
        if (tasksShown && !gridCell && !this->tasksView->isVisible()) QTimer::singleShot(0, this->tasksView, [view = this->tasksView]() {view->setFocus();}); // its keys at once
        this->tasksView->setVisible(tasksShown);
        if (tasksShown) this->fillTasks(this->tasksView);
    }
    this->modeTarget();
    // the Tasks session: no prompt
    if (this->input != nullptr) {
        const bool off = this->active == TASKS_ID;
        if (this->input->isEnabled() == off) {
            this->input->setEnabled(!off);
            this->input->setPlaceholderText(off ? "Tasks: no prompt here · a click on a row: its actions · Ctrl+N / Ctrl+P: another session"
                : "Prompt (Enter to send, Shift / Alt+Enter new line) · @ file · / command · ! shell · : command · Ctrl+K palette · F1 keys");
        }
    }

    // voice bar, last notice
    const cluster::Voice& voice = *this->app.voice;
    const cluster::VoiceConf& conf = this->manager.config().voice;
    QString voiceText;
    if (voice.listening()) voiceText = span_(st.ok, conf.mode == "wake" ? (voice.armed() ? "◉ armed: say the command" : q_("○ waiting for \"" + conf.wakeWord + "\"")) : "◉ listening", true);
    if (voice.listening() && !voice.ready()) voiceText = span_(st.warn, "… loading the speech model (~10 s)", true);
    const std::int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    int waiting = 0;
    if (const std::string silent = voice.silent(); !silent.empty()) // muted or at volume 0: said as long as it stays
        voiceText += "  " + span_(st.error, esc_("⚠ " + silent), true);
    for (const cluster::Pending& p: voice.pending()) {
        if (p.target.empty()) { // live: what is being said, its end
            voiceText += "  <i>" + span_(st.muted, esc_("🎙 " + cluster::tail_utf8(p.text, 160))) + "</i>";
            continue;
        }
        ++waiting;
        const std::string when = p.paused ? " (paused while you speak)" : p.deadline > 0 ? " (sent in " + std::to_string(std::max<std::int64_t>(0, (p.deadline - now + 999) / 1000)) + "s)"
            : " (F5 to end)";
        voiceText += "  " + span_(st.accent, esc_("→ " + [this, &p]() {
            const std::optional<cluster::Snapshot> snap = this->manager.snapshot(p.target);
            return p.target == GLOBAL_ID ? std::string("global") : snap && !snap->spec.name.empty() ? snap->spec.name : p.target;
        }() + ":")) + " " + span_(st.text, esc_("\"" + p.text + "\""), true)
            + span_(p.paused ? st.warn : st.muted, esc_(when));
    }
    if (waiting > 0) // its validation: clicked, or Escape (the last one) / Ctrl+C (all)
        voiceText += "&nbsp;&nbsp;<a href=\"voice-send\" style=\"text-decoration:none\">" + span_(st.ok, "✓ Send now", true) + "</a>&nbsp;&nbsp;"
            "<a href=\"voice-drop\" style=\"text-decoration:none\">" + span_(st.error, "✗ Drop", true) + "</a>&nbsp;&nbsp;"
            "<a href=\"voice-edit\" style=\"text-decoration:none\">" + span_(st.accent, "✎ Correct", true) + "</a>&nbsp;&nbsp;" + span_(st.muted, "Escape: drop");
    if (voice.speaking()) voiceText += "  " + span_(st.muted, "speaking (" + q_(conf.wakeWord.empty() ? "" : "") + q_(this->manager.config().keys.at("mute")) + " mute)");
    if (const std::optional<cluster::Ask> question = this->manager.asking().current(); question && this->askDialog == nullptr) // put aside, or on another session
        voiceText += QString(voiceText.isEmpty() ? "" : "&nbsp;&nbsp;") + "<a href=\"ask-open\" style=\"text-decoration:none\">"
            + span_(st.warn, esc_("? " + question->name + " asks (" + this->questionKey() + ")"), true) + "</a>";
    else if (!question) { // none waits: the ones put on later, counted
        std::size_t pending = 0;
        for (const cluster::Snapshot& s: this->manager.listLight(true)) pending += s.pendingLater();
        if (pending > 0)
            voiceText += QString(voiceText.isEmpty() ? "" : "&nbsp;&nbsp;") + "<a href=\"ask-open\" style=\"text-decoration:none\">"
                + span_(st.warn, esc_("? " + std::to_string(pending) + " later (" + this->questionKey() + ")")) + "</a>";
    }
    // the web access: its address and code shown while it is open
    const std::optional<cluster::WebStatus> webState = cluster::web_status(this->manager);
    const std::string web = webState ? cluster::web_line(*webState) : "";
    if (this->webLabel != nullptr) {
        this->webLabel->setText(web.empty() ? QString() : "<a href=\"web-copy\" style=\"text-decoration:none\" title=\"copy the code\">" + span_(st.accent, esc_(web), true)
            + "</a>&nbsp;&nbsp;<a href=\"web-devices\" style=\"text-decoration:none\">" + span_(st.muted, "devices ›") + "</a>");
        this->webLabel->setVisible(!web.empty());
    }
    this->voiceLabel->setText(voiceText);
    this->voiceLabel->setVisible(!voiceText.isEmpty());
    const std::vector<cluster::Notice> notices = this->manager.notices(1);
    if (!notices.empty() && notices.back().time > this->statusTime)
        this->status->setText(span_(notices.back().error ? st.error : st.muted, esc_(cluster::one_line(notices.back().text, 200))));
}

void cluster::gui_ui::Window::animate(void)
{
    // between two drawings: the text being typed, the live block of a turn (spinner, times) and the box of a long operation; never a
    // transcript built again, its session copied only while something is typed or its steps are shown in full
    for (const auto &[key, view]: this->views)
        if (view->stale) { // its top reached: more entries, at once
            view->stale = false;
            this->refresh(true);
            return;
        }
    if (this->progressing) this->showProgress();
    const std::int64_t now = cluster::now_ms();
    const bool beat = now - this->beatAt >= 150;
    if (beat) this->beatAt = now;
    std::optional<std::vector<cluster::Snapshot>> light;
    this->reveal.frameStart();
    for (const auto &[key, view]: this->views) {
        if (!view->isVisible() || (!view->typing && !(beat && view->working))) continue;
        const bool compact = !key.empty();
        if (view->typing || this->expanded) {
            if (const std::optional<cluster::Snapshot> s = this->manager.snapshot(view->id))
                view->transcript(*s, this->theme(), this->manager, compact, this->reveal, this->expanded);
            continue;
        }
        if (!light) light = this->manager.listLight(true);
        for (const cluster::Snapshot& s: *light)
            if (s.spec.id == view->id) view->beat(s, this->theme(), this->manager, compact, this->expanded);
    }
}

void cluster::gui_ui::Window::scanProgress(void)
{
    // the scan running (then 4 s): its bar, its steps checked, the last lines, the one running, the next one
    const std::optional<std::pair<cluster::MachineProgress, std::int64_t>> scan = this->manager.machineProgress();
    const std::int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const bool shown = scan && (scan->second == 0 || now - scan->second < 4000);
    if (!shown) {
        if (this->scanDialog) this->scanDialog->hide();
        return;
    }
    if (!this->scanDialog) {
        this->scanDialog = new QDialog(this);
        this->scanDialog->setWindowTitle("Map of this computer");
        this->scanDialog->resize(560, 220);
        QVBoxLayout* layout = new QVBoxLayout(this->scanDialog);
        this->scanBar = new QProgressBar(this->scanDialog);
        this->scanText = new QLabel(this->scanDialog);
        layout->addWidget(this->scanBar);
        layout->addWidget(this->scanText);
    }
    const cluster::MachineProgress& p = scan->first;
    this->scanBar->setValue(static_cast<int>(p.fraction * 100));
    QString text;
    for (const auto &[name, state]: p.steps)
        text += q_((state == 2 ? "✓ " : state == 1 ? "◌ " : "· ") + name + "    ");
    text += "<br><br>";
    for (const std::string& line: p.log)
        text += "✓ " + esc_(line) + "<br>";
    if (!p.now.empty()) text += "<b>◌ " + esc_(p.now) + "</b><br>";
    if (!p.next.empty()) text += "· next: " + esc_(p.next);
    this->scanText->setText(text);
    if (!this->scanDialog->isVisible()) this->scanDialog->show();
}

void cluster::gui_ui::Window::showUpgrade(void)
{
    // a newer xcluster installed: Update (default) / Ignore this version / Quit
    const cluster::UpgradeOffer offer = this->manager.upgradeOffer();
    // an update waiting already: offered again only for a newer version than the one it goes to (Update moves it there)
    if (offer.version.empty() || offer.upgrading || (offer.started && offer.version == offer.target) || offer.version == this->upgradeAsked
        || QApplication::activeModalWidget() != nullptr)
        return;
    this->upgradeAsked = offer.version;
    std::string notes;
    for (std::size_t i = 0; i < offer.notes.size() && i < 10; ++i) {
        const std::size_t space = offer.notes[i].find(' ');
        const std::string kind = offer.notes[i].substr(0, space);
        notes += "<br>• <b>" + std::string(kind == "fix" ? "fix" : kind == "feat" ? "new" : kind) + "</b> " + esc_(cluster::one_line(space == std::string::npos
            ? offer.notes[i] : offer.notes[i].substr(space + 1), 160)).toStdString();
    }
    if (offer.notes.size() > 10) notes += "<br>… " + std::to_string(offer.notes.size() - 10) + " more";
    const std::string jump = offer.jump.empty() ? std::string() : " &nbsp;<i>" + offer.jump + (offer.jump == "patch" ? " (fixes and small additions)" : offer.jump == "minor"
        ? " (new features)" : " (big changes)") + "</i>";
    QMessageBox box(QMessageBox::Information, q_(cluster::display_name()), q_(std::string(offer.started ? "<b>A newer " + cluster::display_name() + " came while the update waits</b>" : "<b>A newer " + cluster::display_name() + " is installed</b>")
        + "<br>" + std::string(CLUSTER_VERSION) + " → " + offer.version + jump + (offer.started ? "<br>the update waiting goes to " + offer.target + ": Update moves it to " + offer.version : std::string())
        + (notes.empty() ? std::string() : "<br><br><b>What it brings</b>" + notes)
        + "<br><br>Update: the agents go on (turns, background shells, Monitors, sub-agents), the core and every terminal / window "
        "switch to the new version by themselves."), QMessageBox::NoButton, this);
    QPushButton* update = box.addButton("Update", QMessageBox::AcceptRole);
    QPushButton* ignore = box.addButton("Ignore this version", QMessageBox::RejectRole);
    QPushButton* quit = box.addButton("Quit", QMessageBox::DestructiveRole);
    box.setDefaultButton(update);
    box.exec();
    const std::string action = box.clickedButton() == update ? "update" : box.clickedButton() == ignore ? "ignore" : box.clickedButton() == quit ? "quit" : "";
    if (action.empty()) return;
    try {
        this->message(this->manager.upgradeAct(action), false);
    } catch (const utils::exception::IException& e) {
        this->message(e.info(), true);
    }
}

void cluster::gui_ui::Window::tick(void)
{
    if (cluster::quit_requested()) { // Ctrl+C in the terminal, kill, the terminal closed: the normal quit
        // a dialog open (a question at start...): closed without its answer first, else it keeps its own loop running
        for (int i = 0; i < 8 && QApplication::activeModalWidget() != nullptr; ++i)
            QApplication::activeModalWidget()->close();
        this->close();
        QCoreApplication::quit();
        return;
    }
    // a window not seen (minimized, hidden, covered): once a second, for its notifications and questions
    if (this->isMinimized() || !this->isVisible() || (this->windowHandle() != nullptr && !this->windowHandle()->isExposed())) {
        if (cluster::now_ms() - this->unseenAt < 1000) return;
        this->unseenAt = cluster::now_ms();
    }
    this->scanProgress();
    this->showLink();
    this->showUpgrade();
    // the global session asked to show a session (ui_focus) or another style (ui_style)
    const std::pair<std::uint64_t, std::string> focus = this->manager.focusRequest();
    if (this->manager.raiseRequest() != this->raiseSeen) { // a notification clicked: this window to the front
        this->raiseSeen = this->manager.raiseRequest();
        const std::string token = this->manager.raiseToken(); // Wayland: the focus is given with the token of the click
        if (!token.empty()) qputenv("XDG_ACTIVATION_TOKEN", QByteArray::fromStdString(token));
        if (this->isMinimized()) this->showNormal();
        this->show();
        this->raise();
        this->activateWindow();
        if (token.empty()) QApplication::alert(this);
    }
    if (focus.first != this->focusSeen) {
        this->focusSeen = focus.first;
        if (cluster::light_session(this->manager, focus.second)) {
            this->active = focus.second;
            this->signature.clear();
        }
    }
    if (!this->manager.replica()) {
        this->manager.noteActive(this->active);
    } else if (this->active != this->notedActive) { // told to the core out of the window thread
        this->notedActive = this->active;
        this->worker.push([this, id = this->active]() {this->manager.noteActive(id);});
    }
    this->askCheck();
    const std::string style = this->manager.ui("style", this->manager.config().style);
    if (style != this->styleSeen) {
        this->styleSeen = style;
        this->applyStyle();
        this->signature.clear();
    }
    if (this->manager.config().reload()) {
        this->bindKeys();
        this->signature.clear();
    }
    if (this->input) this->input->vimSync();
    this->refresh(false);
}
