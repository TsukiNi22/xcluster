/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Menus.cpp

File Description:
##  Window front-end: the menus, the palette, the new and the restored sessions
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

void cluster::gui_ui::Window::runAction(const std::string& id, const std::string& value)
{
    // run in the worker: the window goes on (its progress box when it takes time), its result back here
    const std::string session = this->active;
    this->worker.push([this, id, value, session]() {
        const cluster::ActionResult result = cluster::run_action(this->manager, *this->app.voice, id, session, value);
        QMetaObject::invokeMethod(this, [this, result]() {
            if (!result.focus.empty()) this->active = result.focus;
            if (!result.message.empty() && result.ui != "vision" && result.ui != "improve") this->message(result.message, result.error);
            if (result.ui == "helper") this->openHelper(result.message);
            if (result.ui == "improve") this->improveStart(result.message);
            if (result.ui == "vision") {
                this->vision(result); // every project at a glance: the drawn timeline and the cards
            } else if (result.ui.starts_with("term:")) {
                this->openProgram(result.ui.substr(5));
            } else if (result.ui == "message") {
                this->info(result.message); // a popup (/info...): never in the conversation
            } else if (result.ui == "plugins") {
                QTimer::singleShot(0, this, [this]() {this->pluginsDialog();});
            } else if (result.ui.starts_with("pick:delete:")) { // a session deleted for good: asked here
                this->confirmDelete(result.ui.substr(12));
            } else if (result.ui.starts_with("instance:")) {
                this->switchInstance(result.ui.substr(9));
            } else if (result.ui.starts_with("pick:")) { // a next step to pick (where it applies), once this palette is closed
                const QString next = q_(result.ui.substr(5));
                QTimer::singleShot(0, this, [this, next]() {this->palette(next);});
            }
            this->refresh(true);
        }, Qt::QueuedConnection);
    });
}

void cluster::gui_ui::Window::hubMenu(const std::string& node, const QPoint& at)
{
    // the right click in the graph: a node of the taxonomy (focus, set parent, rename, merge, delete), else the graph (tree / ring, archived, tags, fold)
    const cluster::Taxonomy taxonomy = this->manager.taxonomy();
    const std::function<void(const std::string&, const std::string&, const std::string&, const bool)> edit = [this](const std::string& action, const std::string& name, const std::string& other, const bool strip) {
        try {
            this->manager.taxonomyEdit(action, name, other, strip);
            this->message("taxonomy: " + action + " " + name, false);
        } catch (const utils::exception::IException& error) {
            this->message(error.info(), true);
        }
        this->refresh(true);
    };
    QMenu menu(this);
    if (!node.empty()) {
        menu.addAction(q_("Focus the graph on " + node), [this, node]() {
            this->hub->focus = node;
            this->refresh(true);
        });
        menu.addAction("Set parent…", [this, node, taxonomy, edit]() {
            bool ok = false;
            const QString parent = QInputDialog::getText(this, "Set parent", q_("Parent of " + node + " (a category / tag; empty: under global)"), QLineEdit::Normal,
                q_(taxonomy.parent(node)), &ok);
            if (ok) edit("set_parent", node, parent.trimmed().toStdString(), false);
        });
        menu.addAction("Rename…", [this, node, edit]() {
            bool ok = false;
            const QString name = QInputDialog::getText(this, "Rename", q_("New name of " + node + " (on every session that has it)"), QLineEdit::Normal, q_(node), &ok);
            if (ok && !name.trimmed().isEmpty()) edit("rename", node, name.trimmed().toStdString(), false);
        });
        menu.addAction("Merge into…", [this, node, edit]() {
            bool ok = false;
            const QString into = QInputDialog::getText(this, "Merge", q_("Merge " + node + " into (another category / tag)"), QLineEdit::Normal, QString(), &ok);
            if (ok && !into.trimmed().isEmpty()) edit("merge", node, into.trimmed().toStdString(), false);
        });
        menu.addAction("Delete", [this, node, edit]() {
            if (QMessageBox::question(this, "Delete", q_("Delete the node " + node + "? Its children go to its parent.")) != QMessageBox::Yes) return;
            const bool strip = QMessageBox::question(this, "Delete", q_("Also remove the label " + node + " from the sessions that have it? (No: they keep it)")) == QMessageBox::Yes;
            edit("delete", node, "", strip);
        });
        menu.addSeparator();
    }
    menu.addAction(this->hub->ring ? "Graph: the categories and tags between" : "Hub: every session around the global session", [this]() {
        this->manager.setUi("layout", this->hub->ring ? "graph" : "hub");
        this->refresh(true);
    });
    if (!this->hub->focus.empty())
        menu.addAction("The whole tree (from global)", [this]() {
            this->hub->focus.clear();
            this->refresh(true);
        });
    menu.addAction(this->hub->archived ? "Archived sessions: hide" : "Archived sessions: show (greyed)", [this]() {
        this->hub->archived = !this->hub->archived;
        this->refresh(true);
    });
    menu.addAction(this->hub->byTags ? "By category, else first tag" : "By every tag (a session under each)", [this]() {
        this->hub->byTags = !this->hub->byTags;
        this->refresh(true);
    });
    menu.addAction("Unfold all", [this]() {
        this->hub->collapsed.clear();
        this->refresh(true);
    });
    menu.addAction("Fold all", [this, taxonomy]() {
        const std::vector<std::string> all = taxonomy.nodes();
        this->hub->collapsed.insert(all.begin(), all.end());
        this->refresh(true);
    });
    menu.addAction("Add node…", [this, edit]() {
        bool ok = false;
        const QString text = QInputDialog::getText(this, "Add node", "A node of the tree (a category / tag) and its parent: api backend", QLineEdit::Normal, QString(), &ok);
        const QStringList words = text.split(QRegularExpression("[\\s,]+"), Qt::SkipEmptyParts);
        if (ok && !words.isEmpty()) edit("set_parent", words[0].toStdString(), words.size() > 1 ? words[1].toStdString() : std::string(), false);
    });
    menu.exec(at);
}

void cluster::gui_ui::Window::sessionMenu(const std::string& id, const QPoint& where)
{
    // a session right-clicked: what it can do (open, rename, describe, move, archive, delete for good)
    QMenu menu(this);
    const std::vector<cluster::Action> items = cluster::filter_actions({}, "menu:" + id, &this->manager);
    for (const cluster::Action& action: items) {
        if (action.id.starts_with("delete_ask:")) menu.addSeparator();
        QAction* entry = menu.addAction(q_(action.title));
        QObject::connect(entry, &QAction::triggered, this, [this, action, id]() {
            this->active = id;
            if (action.id.starts_with("delete_ask:")) this->confirmDelete(id);
            else this->choose(action);
        });
    }
    (void)menu.exec(where);
}

void cluster::gui_ui::Window::newSession(void)
{
    // Ctrl+T: its folder (empty: a scratch folder of its own), its kind, its parent (a sub-global / sub-session only: a global or a
    // sub-global, the session shown when it is one, else its parent), its name and backend; made like the action (its core)
    QDialog dialog(this);
    dialog.setWindowTitle("New session");
    QFormLayout* form = new QFormLayout(&dialog);
    QLineEdit* cwd = new QLineEdit(&dialog);
    cwd->setPlaceholderText("empty: a scratch folder of its own (a sub-session: its parent's)");
    QComboBox* kind = new QComboBox(&dialog);
    kind->addItems({"annex", "sub-session", "sub-global", "global"});
    QComboBox* parent = new QComboBox(&dialog);
    QLabel* about = new QLabel(&dialog);     // what the kind chosen is (why not here)
    about->setWordWrap(true);
    about->setStyleSheet("color: palette(placeholder-text);");
    const std::vector<std::string> parents = cluster::new_session_parents(this->manager);
    const cluster::Forest forest = this->manager.forest();
    std::string near = this->active;
    if (const auto at = forest.find(near); at != forest.end() && !cluster::kind_has_children(at->second.kind)) near = at->second.parent;
    for (const std::string& p: parents) {
        parent->addItem(q_(p));
        if (!near.empty() && p.starts_with(near + " ")) parent->setCurrentIndex(parent->count() - 1);
    }
    QLineEdit* name = new QLineEdit(&dialog);
    name->setPlaceholderText("empty: the folder's");
    QLineEdit* backend = new QLineEdit(&dialog);
    backend->setPlaceholderText("provider[/model], empty: the default");
    form->addRow("Folder", cwd);
    const cluster::Json kinds = cluster::new_session_kinds(!parents.empty());
    if (QStandardItemModel* model = qobject_cast<QStandardItemModel*>(kind->model()); model != nullptr && parents.empty())
        for (const int row: {1, 2}) // no global / sub-global to be the parent: greyed
            model->item(row)->setEnabled(false);
    form->addRow("Kind", kind);
    form->addRow("", about);
    form->addRow("Parent", parent);
    form->addRow("Name", name);
    form->addRow("Backend", backend);
    const std::shared_ptr<int> kept = std::make_shared<int>(parent->currentIndex());
    const std::string off = parents.empty() ? "\nsub-session, sub-global: " + kinds.value("sub-session", std::string()) : std::string(); // greyed: why
    const std::function<void(void)> rowsShown = [kind, parent, about, kinds, kept, off]() { // the parent of an annex / a global: "none", greyed
        const bool sub = kind->currentText().startsWith("sub-");
        if (!sub && parent->currentIndex() >= 0) *kept = parent->currentIndex();
        parent->setEnabled(sub);
        parent->setPlaceholderText("none (this kind has no parent)");
        parent->setCurrentIndex(sub ? *kept : -1);
        about->setText(q_(kinds.value(kind->currentText().toStdString(), std::string()) + off));
    };
    QObject::connect(kind, &QComboBox::currentTextChanged, &dialog, [rowsShown](const QString&) {rowsShown();});
    rowsShown();
    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText("Create");
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted) return;
    const cluster::Json values = {{"cwd", cwd->text().toStdString()}, {"kind", kind->currentText().toStdString()}, {"parent", parent->currentText().toStdString()},
        {"name", name->text().toStdString()}, {"backend", backend->text().toStdString()}};
    this->run({"new_session", "New session", "", "", false}, values.dump());
}

void cluster::gui_ui::Window::openRestore(void)
{
    if (this->manager.trash().empty()) this->message("the trash is empty: no closed session to reopen", false);
    else this->palette("trash:"); // the archived sessions: their list (restore / delete for good)
}

void cluster::gui_ui::Window::palette(const QString& initial)
{
    QDialog dialog(this);
    dialog.setWindowTitle("Command palette");
    dialog.resize(720, 520);
    QVBoxLayout* layout = new QVBoxLayout(&dialog);
    QLineEdit* filter = new QLineEdit(&dialog);
    QListWidget* items = new QListWidget(&dialog);
    filter->setPlaceholderText("type to filter, Enter to run");
    layout->addWidget(filter);
    layout->addWidget(items);
    const std::vector<cluster::Action> all = cluster::actions(this->manager, this->active);
    std::vector<cluster::Action> shown;
    const std::function<void()> fill = [&]() {
        const std::string wanted = cluster::lower(filter->text().toStdString());
        items->clear();
        shown.clear();
        shown = cluster::filter_actions(all, wanted, &this->manager); // the closest first, the settings found too
        for (const cluster::Action& a: shown)
            items->addItem(q_(a.title));
        items->setCurrentRow(0);
    };
    filter->setText(initial);
    (void)fill();
    QObject::connect(filter, &QLineEdit::textChanged, [&]() {fill();});
    QObject::connect(filter, &QLineEdit::returnPressed, [&]() {dialog.accept();});
    QObject::connect(items, &QListWidget::itemActivated, [&]() {dialog.accept();});
    QShortcut* down = new QShortcut(QKeySequence(Qt::Key_Down), filter);
    QShortcut* up = new QShortcut(QKeySequence(Qt::Key_Up), filter);
    QObject::connect(down, &QShortcut::activated, [&]() {items->setCurrentRow(std::min(items->currentRow() + 1, items->count() - 1));});
    QObject::connect(up, &QShortcut::activated, [&]() {items->setCurrentRow(std::max(items->currentRow() - 1, 0));});
    if (dialog.exec() != QDialog::Accepted || items->currentRow() < 0 || static_cast<std::size_t>(items->currentRow()) >= shown.size()) return;
    this->choose(shown[static_cast<std::size_t>(items->currentRow())]);
}
