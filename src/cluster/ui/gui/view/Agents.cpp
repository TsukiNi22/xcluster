/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Agents.cpp

File Description:
##  Window front-end: the background work of a session (agents, shells, monitors, jobs), their windows
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/Background.hpp"
#include "cluster/ui/gui/GuiUi.hpp"
#include "cluster/base/Field.hpp"

// a line of the list: its state, what it is as a card (title, what it runs, what it says), its time
_cold static QTreeWidgetItem* work_line_(const cluster::Style& st, const cluster::Json& item)
{
    const std::function<std::string(const char*)> said = [&item](const char* key) {return item.value(key, std::string());};
    const std::string meta = said("meta") + (said("meta").empty() || said("stats").empty() ? "" : " · ") + said("stats");
    const std::pair<const char*, std::string> lines[] = {{"", meta}, {"$ ", said("kind") == "wakeup" ? std::string() : said("command")}, {"▸ ", said("action")},
        {"! ", said("reason")}, {"⤷ ", said("result")}, {"", said("last")}};
    std::string card = said("title");
    for (const auto &[lead, text]: lines)
        if (!text.empty()) card += "\n" + (lead + cluster::one_line(text, 200));
    const std::string over = said("exit") + (said("exit").empty() || said("time").empty() ? "" : " · ") + said("time");
    QTreeWidgetItem* line = new QTreeWidgetItem(QStringList{cluster::gui_ui::q_(said("mark") + " " + said("word")), cluster::gui_ui::q_(card), cluster::gui_ui::q_(over)});
    line->setForeground(0, QColor(cluster::gui_ui::q_(cluster::gui_ui::tone_colour_(st, said("tone")))));
    line->setData(0, Qt::UserRole, cluster::gui_ui::q_(said("key")));
    return line;
}

// the sections of the data as a tree: a kind, its items (an agent under the one which started it), its done ones folded
_cold static void work_fill_(QTreeWidget* tree, const cluster::Style& st, const cluster::Json& data, std::map<std::string, cluster::Json>& items, const std::set<std::string>& unfolded)
{
    const std::function<void(const cluster::Json&, QTreeWidgetItem*)> add = [&st, &items](const cluster::Json& list, QTreeWidgetItem* under) {
        std::vector<QTreeWidgetItem*> above;
        for (const cluster::Json& item: list) {
            QTreeWidgetItem* line = work_line_(st, item);
            above.resize(std::min(above.size(), static_cast<std::size_t>(item.value("depth", 0))));
            (above.empty() ? under : above.back())->addChild(line);
            line->setExpanded(true);
            above.push_back(line);
            items[item.value("key", std::string())] = item;
        }
    };
    for (const cluster::Json& section: cluster::json_field(data, "sections", cluster::Json::array())) {
        const std::string id = section.value("id", std::string());
        std::string title = section.value("title", std::string());
        for (const cluster::Json& said: cluster::json_field(section, "tally", cluster::Json::array()))
            title += "   " + said.value("text", std::string());
        QTreeWidgetItem* top = new QTreeWidgetItem(tree, QStringList{cluster::gui_ui::q_(section.value("icon", std::string())), cluster::gui_ui::q_(title)});
        QFont bold = top->font(1);
        bold.setBold(true);
        top->setFont(1, bold);
        top->setExpanded(true);
        add(cluster::json_field(section, "items", cluster::Json::array()), top);
        const cluster::Json folded = cluster::json_field(section, "folded", cluster::Json::array());
        if (folded.empty()) continue;
        QTreeWidgetItem* fold = new QTreeWidgetItem(top, QStringList{"✓", cluster::gui_ui::q_(std::to_string(folded.size()) + " done")});
        fold->setData(0, Qt::UserRole, cluster::gui_ui::q_("f:" + id));
        add(folded, fold);
        fold->setExpanded(unfolded.contains("f:" + id));
    }
}

// its details: an agent / a shell in its window, a job in its own, a wake-up told
_cold static void work_open_(cluster::gui_ui::Window* window, const std::string& session, const cluster::Json& item)
{
    const std::string key = item.value("key", std::string());
    const std::string id = item.value("id", std::string());
    if (key.starts_with("j:")) window->jobDialog(id);
    else if (key.starts_with("s:")) window->info("# Wake-up " + id + "\n" + item.value("meta", std::string()) + " · " + item.value("time", std::string())
        + "\n```text\n" + item.value("command", std::string()) + "\n```");
    else cluster::gui_ui::agent_window_(window, session, id);
}

// stop what can be: an agent / a shell (its task), a heavy job, a wake-up; asked first
_cold static void work_stop_(cluster::gui_ui::Window* window, QWidget* parent, const std::string& session, const cluster::Json& item)
{
    const std::string how = item.value("stop", std::string());
    const std::string id = item.value("id", std::string());
    if (how.empty()) return window->message("nothing to stop there", false);
    if (how == "agent") {
        const std::optional<cluster::Snapshot> snap = window->manager.snapshot(session);
        if (!snap) return;
        for (const cluster::SubAgent& a: snap->agents)
            if (a.taskId == id) return cluster::gui_ui::agent_stop_(window, parent, session, a);
        return window->message("it already ended", false);
    }
    if (QMessageBox::question(parent, "Stop it?", cluster::gui_ui::q_("Stop '" + item.value("title", std::string()) + "'?")) != QMessageBox::Yes) return;
    try {
        if (how == "job") window->message(window->manager.jobsCommand("job_kill", {{"id", id}, {"reason", "stopped by the user"}}).value("message", std::string("stopping the job")), false);
        else {
            window->manager.cancelSchedule(id);
            window->message("wake-up cancelled", false);
        }
    } catch (const utils::exception::IException& e) {
        window->message(e.info(), true);
    }
}

/* the agents and shells of a session: the ones it runs itself (its Agent tool, its commands in the background) */
std::string cluster::gui_ui::agent_time_(const cluster::SubAgent& a)
{
    if (a.started <= 0) return "-";
    const std::int64_t s = std::max<std::int64_t>(0, ((a.ended > 0 ? a.ended : cluster::now_ms()) - a.started) / 1000);
    if (s < 60) return std::to_string(s) + " s";
    if (s < 3600) return std::to_string(s / 60) + " min " + std::to_string(s % 60) + " s";
    return std::to_string(s / 3600) + " h " + std::to_string(s % 3600 / 60) + " min";
}

void cluster::gui_ui::agent_stop_(Window* window, QWidget* parent, const std::string& session, const cluster::SubAgent& a)
{
    // its stop_task: the agent / the shell ends, its session goes on
    if (a.status != "running") return window->message("it already ended", false);
    if (a.taskId.empty()) return window->message("claude did not tell its task yet: stop the turn of the session instead", true);
    if (QMessageBox::question(parent, "Stop it?", q_("Stop " + std::string(a.kind == "shell" ? "the shell" : "the agent") + " '" + a.description + "'? Its session goes on."))
        != QMessageBox::Yes)
        return;
    try {
        window->manager.stopAgent(session, a.taskId);
        window->message("stopping it (its session goes on)", false);
    } catch (const utils::exception::IException& e) {
        window->message(e.info(), true);
    }
}

void cluster::gui_ui::agent_window_(Window* window, const std::string& session, const std::string& task)
{
    // one agent / shell: its activity (its words, its tools, their results) or the end of its output, live; small / big
    QDialog* dialog = new QDialog(window);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->resize(560, 460);
    QVBoxLayout* layout = new QVBoxLayout(dialog);
    QLabel* meta = new QLabel(dialog);
    meta->setWordWrap(true);
    QTextBrowser* body = new QTextBrowser(dialog);
    body->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    QHBoxLayout* buttons = new QHBoxLayout();
    QPushButton* size = new QPushButton("Big", dialog);
    QPushButton* script = new QPushButton("Open the script", dialog); // a shell: the script it runs, its log (their app of the computer)
    QPushButton* log = new QPushButton("Open the log", dialog);
    QPushButton* stop = new QPushButton("Stop", dialog);
    QPushButton* close = new QPushButton("Close", dialog);
    script->hide();
    log->hide();
    buttons->addWidget(size);
    buttons->addWidget(script);
    buttons->addWidget(log);
    buttons->addStretch();
    buttons->addWidget(stop);
    buttons->addWidget(close);
    layout->addWidget(meta);
    layout->addWidget(body, 1);
    layout->addLayout(buttons);
    const std::function<std::optional<cluster::SubAgent>(void)> find = [window, session, task]() -> std::optional<cluster::SubAgent> {
        const std::optional<cluster::Snapshot> snap = window->manager.snapshot(session);
        if (!snap) return std::nullopt;
        for (const cluster::SubAgent& a: snap->agents)
            if (a.taskId == task || a.toolUseId == task) return a;
        return std::nullopt;
    };
    std::shared_ptr<std::string> last = std::make_shared<std::string>();
    const std::function<void(void)> refresh = [=]() {
        const std::optional<cluster::SubAgent> a = find();
        if (!a) {
            meta->setText("not kept any more");
            return;
        }
        dialog->setWindowTitle(q_((a->kind == "shell" ? "Shell: " : "Agent: ") + a->description));
        meta->setText(q_(agent_state_(*a) + " · " + (a->kind == "shell" ? std::string("$ shell in the background") : a->type + " · " + (a->model.empty() ? std::string("model not seen yet") : a->model))
            + " · ⏱ " + agent_time_(*a) + (a->tokens > 0 ? " · " + cluster::human_tokens(a->tokens) + " tokens" : std::string())));
        stop->setEnabled(a->status == "running" && !a->stopping && !a->taskId.empty());
        script->setVisible(!a->script.empty());
        log->setVisible(!a->outputFile.empty());
        std::string text;
        if (!a->prompt.empty()) text += (a->kind == "shell" ? "$ " : "asked › ") + a->prompt + "\n\n";
        if (!a->script.empty()) text += "script: " + a->script + "\n";
        if (!a->outputFile.empty()) text += "log: " + a->outputFile + "\n\n";
        for (const cluster::Entry& e: a->entries) {
            if (e.kind == cluster::EntryKind::User && !a->prompt.empty()) continue;
            text += e.kind == cluster::EntryKind::Tool ? "▸ " + e.tool + " " + e.text + "\n" : e.kind == cluster::EntryKind::ToolResult || e.kind == cluster::EntryKind::Error ? "  " + e.text + "\n" : e.text + "\n\n";
        }
        if (!a->outputFile.empty()) {
            text += cluster::clean_utf8(cluster::read_end(a->outputFile, 8000));
        }
        if (!a->summary.empty()) text += "\n⤷ " + a->summary;
        if (text == *last) return;
        *last = text;
        const bool end = body->verticalScrollBar()->value() >= body->verticalScrollBar()->maximum() - 20;
        body->setPlainText(q_(text));
        if (end) body->verticalScrollBar()->setValue(body->verticalScrollBar()->maximum());
    };
    QObject::connect(size, &QPushButton::clicked, dialog, [dialog, size]() {
        const bool big = size->text() == "Big";
        const QRect screen = dialog->screen() ? dialog->screen()->availableGeometry() : QRect(0, 0, 1280, 800);
        dialog->resize(big ? QSize(screen.width() * 9 / 10, screen.height() * 9 / 10) : QSize(560, 460));
        if (big) dialog->move(screen.center() - dialog->rect().center());
        size->setText(big ? "Small" : "Big");
    });
    QObject::connect(stop, &QPushButton::clicked, dialog, [=]() {
        if (const std::optional<cluster::SubAgent> a = find()) agent_stop_(window, dialog, session, *a);
    });
    QObject::connect(script, &QPushButton::clicked, dialog, [=]() {
        if (const std::optional<cluster::SubAgent> a = find(); a && !a->script.empty()) QDesktopServices::openUrl(QUrl::fromLocalFile(q_(a->script)));
    });
    QObject::connect(log, &QPushButton::clicked, dialog, [=]() {
        if (const std::optional<cluster::SubAgent> a = find(); a && !a->outputFile.empty()) QDesktopServices::openUrl(QUrl::fromLocalFile(q_(a->outputFile)));
    });
    QObject::connect(close, &QPushButton::clicked, dialog, &QDialog::close);
    QTimer* timer = new QTimer(dialog);
    QObject::connect(timer, &QTimer::timeout, dialog, refresh);
    timer->start(1000);
    refresh();
    body->verticalScrollBar()->setValue(body->verticalScrollBar()->maximum());
    dialog->show();
}

void cluster::gui_ui::agents_dialog_(Window* window, const std::string& session)
{
    // the background work of the session by kind, live: ↑↓ choose, a click or Enter opens, S stops
    QDialog* dialog = new QDialog(window);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->resize(900, 520);
    QVBoxLayout* layout = new QVBoxLayout(dialog);
    QLabel* note = new QLabel(q_(cluster::display_named("What runs behind this session: its agents (its Agent tool, not the sessions of xcluster), its shells, "
        "monitors and wake-ups, its heavy jobs. A click or Enter: the details · S: stop it, the session goes on · Esc: close.")), dialog);
    note->setWordWrap(true);
    QTreeWidget* tree = new QTreeWidget(dialog);
    tree->setColumnCount(3);
    tree->setHeaderHidden(true);
    tree->header()->setStretchLastSection(false);
    tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    QHBoxLayout* buttons = new QHBoxLayout();
    QPushButton* open = new QPushButton("Open", dialog);
    QPushButton* stop = new QPushButton("Stop", dialog);
    QPushButton* close = new QPushButton("Close", dialog);
    for (QPushButton* button: {open, stop, close})
        button->setAutoDefault(false); // Enter is the list's
    buttons->addWidget(open);
    buttons->addWidget(stop);
    buttons->addStretch();
    buttons->addWidget(close);
    layout->addWidget(note);
    layout->addWidget(tree, 1);
    layout->addLayout(buttons);

    std::shared_ptr<std::map<std::string, cluster::Json>> items = std::make_shared<std::map<std::string, cluster::Json>>();
    std::shared_ptr<std::set<std::string>> unfolded = std::make_shared<std::set<std::string>>();
    std::shared_ptr<std::string> drawn = std::make_shared<std::string>();
    const std::function<QString(void)> current = [tree]() {return tree->currentItem() ? tree->currentItem()->data(0, Qt::UserRole).toString() : QString();};
    const std::function<void(void)> refresh = [=]() {
        const std::optional<cluster::Snapshot> snap = window->manager.snapshot(session);
        if (!snap) return;
        const cluster::Json data = cluster::background_collect(*snap, window->manager.jobsState(), window->manager.schedules(), cluster::now_ms(), cluster::background_tail);
        dialog->setWindowTitle(q_("Background work of " + data.value("owner", std::string())));
        const std::string dumped = data.dump(-1, ' ', false, cluster::Json::error_handler_t::replace);
        if (dumped == *drawn) return;
        *drawn = dumped;
        const QString keep = current();
        const int at = tree->verticalScrollBar()->value();
        tree->clear();
        items->clear();
        work_fill_(tree, window->theme(), data, *items, *unfolded);
        QTreeWidgetItem* chosen = nullptr;
        for (QTreeWidgetItemIterator it(tree); *it != nullptr; ++it) {
            const QString key = (*it)->data(0, Qt::UserRole).toString();
            if (!keep.isEmpty() && key == keep) {
                chosen = *it;
                break;
            }
            if (chosen == nullptr && !key.isEmpty()) chosen = *it;
        }
        if (chosen != nullptr) tree->setCurrentItem(chosen);
        tree->verticalScrollBar()->setValue(at);
    };
    // the chosen line: a fold opens / closes, the rest is acted on
    const std::function<void(const bool)> act = [=](const bool stopping) {
        const std::string key = current().toStdString();
        if (key.starts_with("f:") && !stopping) return tree->currentItem()->setExpanded(!tree->currentItem()->isExpanded());
        const std::map<std::string, cluster::Json>::const_iterator it = items->find(key);
        if (it == items->end()) return;
        const cluster::Json item = it->second; // the list may be drawn again while a dialog is open
        if (stopping) work_stop_(window, dialog, session, item);
        else work_open_(window, session, item);
    };
    QObject::connect(tree, &QTreeWidget::itemExpanded, dialog, [unfolded](QTreeWidgetItem* line) {unfolded->insert(line->data(0, Qt::UserRole).toString().toStdString());});
    QObject::connect(tree, &QTreeWidget::itemCollapsed, dialog, [unfolded](QTreeWidgetItem* line) {unfolded->erase(line->data(0, Qt::UserRole).toString().toStdString());});
    QObject::connect(tree, &QTreeWidget::itemClicked, dialog, [act]() {act(false);});
    QObject::connect(open, &QPushButton::clicked, dialog, [act]() {act(false);});
    QObject::connect(stop, &QPushButton::clicked, dialog, [act]() {act(true);});
    for (const Qt::Key key: {Qt::Key_Return, Qt::Key_Enter, Qt::Key_S}) {
        QShortcut* shortcut = new QShortcut(QKeySequence(key), tree);
        shortcut->setContext(Qt::WidgetShortcut);
        QObject::connect(shortcut, &QShortcut::activated, dialog, [act, key]() {act(key == Qt::Key_S);});
    }
    QObject::connect(close, &QPushButton::clicked, dialog, &QDialog::close);
    QTimer* timer = new QTimer(dialog);
    QObject::connect(timer, &QTimer::timeout, dialog, refresh);
    timer->start(1000);
    refresh();
    tree->setFocus();
    dialog->show();
}
