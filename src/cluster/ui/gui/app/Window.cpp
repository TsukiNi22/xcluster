/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Window.cpp

File Description:
##  Window front-end: the window built, its events, its theme and keys
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

bool cluster::gui_ui::Window::historyStep(const int delta)
{
    // +1 older, -1 newer, never looped; the text left (changed or not) is kept for when it comes back; the prompts
    // of the session shown only (Ctrl+R: every session), from the newest again when it changed
    if (this->historySession != this->active) {
        this->historyAt = -1;
        this->historyEdits.clear();
    }
    if (this->historyAt == -1 && delta > 0) {
        this->historyList = this->manager.drafts(500, this->active);
        this->historySession = this->active;
    }
    const int to = this->historyAt + delta;
    if (to < -1 || to >= static_cast<int>(this->historyList.size())) return false;
    // each prompt with its own blocks: the images and pastes of the others are never its chips (nor sent with it)
    this->historyEdits[this->historyAt] = this->input->draft();
    this->historyAt = to;
    const auto edited = this->historyEdits.find(to);
    this->input->loadDraft(edited != this->historyEdits.end() ? edited->second : this->historyList[static_cast<std::size_t>(to)]);
    this->message(to == -1 ? "back to the prompt being written" : "history " + std::to_string(to + 1) + "/" + std::to_string(this->historyList.size()) + " (↓ newer)", false);
    return true;
}

void cluster::gui_ui::Window::historyReset(void)
{
    this->historyAt = -1;
    this->historyEdits.clear();
    this->historyList.clear();
}

void cluster::gui_ui::Window::switchInstance(const std::string& name)
{
    // another xcluster: this window becomes its interface; what runs here goes on in background
    if (!this->manager.replica() && this->manager.busy()) {
        this->message("not switched: sessions are working and this window runs them ([ui] shared_core off)", true);
        return;
    }
    if (this->manager.busy()) this->manager.requestBackground();
    cluster::request_instance(name);
    this->quitDecided = true;
    this->close();
}

void cluster::gui_ui::Window::closeEvent(QCloseEvent* event)
{
    // sessions running (a turn, prompts queued): keep them in background / stop everything / back ([ui] quit_background)
    const std::string& mode = this->manager.config().quitBackground;
    if (!this->quitDecided && mode != "never" && !cluster::quit_requested() && this->manager.busy()) {
        if (mode == "ask") {
            QMessageBox box(QMessageBox::Question, q_(cluster::display_name()), q_(cluster::display_named("Sessions are still running.\n\nKeep them running in background? The core goes on "
                "without window, closes its web access and stops by itself once every session is idle (opening xcluster meanwhile shows them again).")),
                QMessageBox::NoButton, this);
            QPushButton* keep = box.addButton("Keep in background", QMessageBox::AcceptRole);
            QPushButton* stop = box.addButton("Stop everything", QMessageBox::DestructiveRole);
            box.addButton(QMessageBox::Cancel);
            box.setDefaultButton(keep);
            box.exec();
            if (box.clickedButton() == keep) this->manager.requestBackground();
            else if (box.clickedButton() != stop) {
                event->ignore();
                return;
            }
        } else {
            this->manager.requestBackground();
        }
    }
    if (this->askDialog != nullptr) this->askDialog->done(4); // a question open (its dialog not modal): it waits, never declined by the quit
    this->quitDecided = true;
    this->worker.stop(); // the running job ends first
    if (this->input) this->manager.draftSave("gui", this->input->draft()); // what is typed and not sent: kept for the next start (after it: its last word)
    QMainWindow::closeEvent(event);
}

cluster::gui_ui::Window::Window(cluster::App& application)
: app(application), manager(*application.manager)
{
    this->setWindowTitle(q_(cluster::display_name()));
    this->resize(1400, 860);
    this->bindKeys();
    if (this->app.options.layout.empty()) this->manager.setUi("layout", "list"); // every start on the list (as the terminal and the page)
    this->rebuild();
    QTimer* timer = new QTimer(this);
    QObject::connect(timer, &QTimer::timeout, [this]() {this->tick();});
    timer->start(50);
    QTimer* face = new QTimer(this); // the icon follows the state (>_< running, •_• waiting on you, o_o an error...)
    QObject::connect(face, &QTimer::timeout, [this]() {this->showFace();});
    face->start(500);
    this->showFace();
    // a check of the look (tests): every view in turn, a picture of the window just after the change and once it settled
    if (const char* shots = std::getenv("XCLUSTER_GUI_SHOT"); shots != nullptr && *shots != '\0') {
        const std::string dir = shots;
        QTimer* cycle = new QTimer(this);
        std::shared_ptr<int> step = std::make_shared<int>(0);
        QObject::connect(cycle, &QTimer::timeout, this, [this, dir, step]() {
            if (cluster::simple_on(this->manager)) { // the simple mode: its home, a session opened, its windows (each shot, then closed)
                static const std::array<const char*, 5> simple = {"simple-home", "simple-panel", "simple-settings", "simple-stats", "simple-newtask"};
                if (*step >= static_cast<int>(simple.size())) return;
                const std::string view = simple[static_cast<std::size_t>(*step)];
                ++*step;
                if (view == "simple-panel") {
                    const std::vector<cluster::Snapshot> all = this->manager.shown();
                    const auto other = std::find_if(all.begin(), all.end(), [](const cluster::Snapshot& s) {return !s.spec.global;});
                    if (other != all.end()) this->simpleOpen(other->spec.id);
                } else if (view != "simple-home") {
                    this->simpleClose();
                    QTimer::singleShot(1200, this, [dir, view]() {
                        if (QWidget* modal = QApplication::activeModalWidget(); modal != nullptr) {
                            modal->grab().save(QString::fromStdString(dir + "/" + view + ".png"));
                            modal->close();
                        }
                    });
                    QTimer::singleShot(0, this, [this, view]() {
                        if (view == "simple-settings") this->simpleSettings();
                        else if (view == "simple-stats") this->simpleStats();
                        else this->simpleNewTask();
                    });
                    return;
                }
                QTimer::singleShot(1500, this, [this, dir, view]() {this->grab().save(QString::fromStdString(dir + "/" + view + ".png"));});
                return;
            }
            static const std::array<const char*, 6> shots = {"list", "grid", "graph", "hub", "tree", "tasks"};
            if (*step >= static_cast<int>(shots.size())) return;
            const std::string view = shots[static_cast<std::size_t>(*step)];
            ++*step;
            if (view == "tasks") this->active = TASKS_ID;
            this->manager.setUi("layout", view == "tasks" ? "list" : view);
            this->refresh(true);
            QTimer::singleShot(120, this, [this, dir, view]() {this->grab().save(QString::fromStdString(dir + "/" + view + "-early.png"));});
            QTimer::singleShot(1500, this, [this, dir, view]() {this->grab().save(QString::fromStdString(dir + "/" + view + ".png"));});
        });
        cycle->start(2500);
    }
}

bool cluster::gui_ui::Window::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == this->autonomeCover && event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) return true; // only Quit (twice)
    // the grid: a click on a cell makes it the one of the prompt (the prompt keeps the keys; the Tasks keeps them for its links)
    if (event->type() == QEvent::MouseButtonPress && watched->property("ccCell").isValid()) {
        const std::string id = watched->property("ccCell").toString().toStdString();
        if (id != this->active)
            QTimer::singleShot(0, this, [this, id]() {
                this->active = id;
                this->refresh(true);
                if (id != TASKS_ID) this->input->setFocus();
            });
    }
    if (this->simpleHome != nullptr && watched == this->simpleHome->viewport() && event->type() == QEvent::Resize) // its columns of cards: as many as fit
        QTimer::singleShot(0, this, [this]() {if (this->simpleHome != nullptr) this->refreshSimple();});
    if (this->list && watched == this->list->viewport() && event->type() == QEvent::Resize && this->list->viewport()->width() != this->listWidth)
        QTimer::singleShot(0, this, [this]() {this->refresh(true);});
    // a Tasks panel resized: its outline with it
    if (event->type() == QEvent::Resize && watched->objectName() == "tasksPanel")
        if (QWidget* outline = static_cast<QWidget*>(watched)->findChild<QWidget*>("tasksOutline", Qt::FindDirectChildrenOnly)) {
            outline->setGeometry(static_cast<QWidget*>(watched)->rect());
            outline->raise();
        }
    // the Tasks view: ↑↓ / j k move between its links like Tab / Shift+Tab
    if (watched == this->tasksView && event->type() == QEvent::KeyPress) {
        const QKeyEvent* key = static_cast<QKeyEvent*>(event);
        const bool down = key->key() == Qt::Key_Down || key->key() == Qt::Key_J;
        const bool up = key->key() == Qt::Key_Up || key->key() == Qt::Key_K;
        if ((down || up) && key->modifiers() == Qt::NoModifier) {
            QKeyEvent tab(QEvent::KeyPress, down ? Qt::Key_Tab : Qt::Key_Backtab, down ? Qt::NoModifier : Qt::ShiftModifier);
            QCoreApplication::sendEvent(this->tasksView, &tab);
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void cluster::gui_ui::Window::showFace(void)
{
    QTimer::singleShot(0, this, [this]() {this->webAsk();}); // a device asking to connect: its dialog
    const cluster::AppFace face = this->manager.appFace(this->app.voice->listening());
    // the update not done yet: on the top bar and the title (waiting: what for; offered: installed)
    const cluster::UpgradeOffer offer = this->manager.upgradeOffer();
    const std::string update = offer.started || offer.upgrading ? "⟳ update → " + (offer.target.empty() ? offer.version : offer.target)
        + (offer.upgrading ? ": switching" : offer.waiting.empty() ? std::string(": saving") : ": waiting for " + cluster::one_line(offer.waiting, 60))
        : offer.version.empty() ? std::string() : "⬆ " + offer.version + " installed";
    const std::string key = std::string(cluster::face_name(face.face)) + std::to_string(face.badge) + (face.urgent ? "!" : "") + update;
    cluster::dock_badge(face.badge, face.urgent);
    if (key == this->faceShown) return;
    this->faceShown = key;
    QPixmap pixmap;
    pixmap.loadFromData(QByteArray::fromStdString(cluster::face_svg(face.face, face.badge, face.urgent)), "SVG");
    this->setWindowIcon(QIcon(pixmap));
    this->setWindowTitle(QString("(") + QString::fromUtf8(cluster::face_text(face.face)) + ") " + (face.badge > 0 ? QString::number(face.badge) + " · " : QString())
        + q_(cluster::display_name()) + (update.empty() ? QString() : " · " + q_(update)));
    if (this->brand) {
        const cluster::Style& st = this->theme();
        this->brand->setText(pill_(cluster::face_text(face.face), st.accent, mix_(st.surface, st.accent, 0.18), true, true, 9.5) + "&nbsp; " + q_(cluster::display_name())
            + (update.empty() ? QString() : "&nbsp; " + pill_(update, offer.started || offer.upgrading ? st.warn : st.accent,
                mix_(st.surface, offer.started || offer.upgrading ? st.warn : st.accent, 0.18), true, true, 9.0)));
    }
}

const cluster::Style& cluster::gui_ui::Window::theme(void) const
{
    const cluster::Config& config = this->manager.config();
    auto it = config.styles.find(this->manager.ui("style", config.style));
    return it != config.styles.end() ? it->second : config.currentStyle();
}

void cluster::gui_ui::Window::applyStyle(void)
{
    const cluster::Style& s = this->theme();
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(q_(s.bg)));
    palette.setColor(QPalette::Base, QColor(q_(s.surface)));
    palette.setColor(QPalette::AlternateBase, QColor(q_(s.bg)));
    palette.setColor(QPalette::Text, QColor(q_(s.text)));
    palette.setColor(QPalette::WindowText, QColor(q_(s.text)));
    palette.setColor(QPalette::Button, QColor(q_(s.surface)));
    palette.setColor(QPalette::ButtonText, QColor(q_(s.text)));
    palette.setColor(QPalette::Highlight, QColor(q_(s.accent)));
    palette.setColor(QPalette::HighlightedText, QColor(q_(s.bg)));
    palette.setColor(QPalette::PlaceholderText, QColor(q_(s.muted)));
    QApplication::setPalette(palette);
    // one look with the web page: surfaces, 1 px lines, rounded panels, the accent for what is active, thin scroll bars
    const std::string tint = mix_(s.surface, s.accent, 0.14);
    const std::string hover = mix_(s.surface, s.accent, 0.07);
    const std::string sunk = mix_(s.bg, s.surface, 0.5);
    this->setStyleSheet(q_(
        "QMainWindow,QDialog{background:" + s.bg + ";}"
        "QWidget#topbar{background:" + s.surface + ";border-bottom:1px solid " + s.border + ";}"
        "QLabel#brand{font-weight:600;font-size:11pt;padding:0 6px;}"
        "QFrame#segs{border:1px solid " + s.border + ";border-radius:10px;background:" + s.bg + ";}"
        "QPushButton#seg{border:1px solid transparent;border-radius:7px;padding:4px 14px;background:transparent;margin:0;}"
        "QPushButton#seg:hover{background:" + hover + ";}"
        "QPushButton#seg:checked{background:" + tint + ";color:" + s.accent + ";font-weight:600;border-color:" + s.accent + ";}"
        "QFrame#session{background:transparent;border:none;}"
        "QLabel#head{border:none;border-bottom:1px solid " + s.border + ";border-top-left-radius:12px;border-top-right-radius:12px;}"
        "QWidget#cardBody{background:" + s.bg + ";border:none;border-bottom-left-radius:12px;border-bottom-right-radius:12px;}"
        "QLabel#head{padding:10px 12px;background:" + s.surface + ";}"
        "QLineEdit,QTextEdit,QPlainTextEdit,QSpinBox,QDoubleSpinBox{border:1px solid " + s.border + ";border-radius:10px;padding:7px 10px;background:" + s.surface + ";}"
        "QLineEdit:focus,QTextEdit:focus,QPlainTextEdit:focus{border-color:" + s.accent + ";}"
        "QFrame#composer{background:" + s.surface + ";border:1px solid " + s.border + ";border-radius:14px;}"
        "QFrame#composer QLineEdit,QFrame#composer QTextEdit,QFrame#composer QPlainTextEdit{border:none;background:transparent;padding:2px 4px;}"
        "QFrame#pinBox{border:1px solid " + s.accent + ";border-radius:8px;background:" + s.surface + ";}"
        "QFrame#pinBox QTextBrowser{background:" + s.surface + ";}"
        "QTextBrowser{border:none;border-radius:0;background:" + s.bg + ";selection-background-color:" + s.accent + ";selection-color:" + s.bg + ";padding:6px 10px;}"
        "QTextBrowser#tasksPanel{border:none;border-radius:12px;background:" + s.bg + ";padding:12px 16px;}"
        "QTreeWidget{border:1px solid " + s.border + ";border-radius:12px;background:" + s.bg + ";padding:6px;outline:0;}"
        "QTreeWidget::item{padding:4px 2px;border-radius:6px;}"
        "QTreeWidget::item:hover{background:" + hover + ";}"
        "QTreeWidget::item:selected{background:" + tint + ";color:" + s.text + ";}"
        "QHeaderView::section{background:" + s.surface + ";color:" + s.muted + ";border:none;border-bottom:1px solid " + s.border + ";padding:6px 8px;}"
        "QPushButton{border:1px solid " + s.border + ";border-radius:8px;padding:6px 12px;background:" + s.surface + ";}"
        "QPushButton:hover{border-color:" + s.accent + ";background:" + hover + ";}"
        "QPushButton:pressed{background:" + tint + ";}"
        "QPushButton#primary{background:" + s.accent + ";color:" + s.bg + ";border:none;font-weight:600;padding:7px 16px;}"
        "QPushButton#primary:hover{background:" + mix_(s.accent, s.text, 0.15) + ";}"
        "QListWidget{border:none;background:" + s.bg + ";outline:0;padding:4px;}"
        "QListWidget::item{border-radius:10px;margin:2px 0;}"
        "QListWidget::item:hover{background:" + hover + ";}"
        "QListWidget::item:selected{background:" + tint + ";color:" + s.text + ";}"
        "QLabel#panels{background:" + s.surface + ";border:none;border-radius:10px;padding:10px;}"
        "QWidget#perm{background:" + mix_(s.surface, s.warn, 0.10) + ";border:1px solid " + s.warn + ";border-radius:10px;}"
        "QLabel#status{color:" + s.muted + ";font-size:9pt;padding:2px 4px;}"
        "QSplitter::handle{background:transparent;width:8px;}"
        "QScrollBar:vertical{background:transparent;width:10px;margin:2px;}"
        "QScrollBar::handle:vertical{background:" + s.border + ";border-radius:4px;min-height:32px;}"
        "QScrollBar::handle:vertical:hover{background:" + s.muted + ";}"
        "QScrollBar:horizontal{background:transparent;height:10px;margin:2px;}"
        "QScrollBar::handle:horizontal{background:" + s.border + ";border-radius:4px;min-width:32px;}"
        "QScrollBar::add-line,QScrollBar::sub-line,QScrollBar::add-page,QScrollBar::sub-page{background:none;border:none;width:0;height:0;}"
        "QTabWidget::pane{border:1px solid " + s.border + ";border-radius:10px;top:-1px;background:" + s.bg + ";}"
        "QTabBar::tab{background:transparent;border:1px solid transparent;border-radius:8px;padding:6px 12px;margin:2px;color:" + s.muted + ";}"
        "QTabBar::tab:selected{background:" + tint + ";color:" + s.accent + ";border-color:" + s.accent + ";}"
        "QTabBar::tab:hover{color:" + s.text + ";}"
        "QComboBox{border:1px solid " + s.border + ";border-radius:8px;padding:5px 10px;background:" + s.surface + ";}"
        "QComboBox QAbstractItemView{background:" + s.surface + ";border:1px solid " + s.border + ";selection-background-color:" + tint + ";}"
        "QCheckBox::indicator{width:16px;height:16px;border:1px solid " + s.border + ";border-radius:4px;background:" + sunk + ";}"
        "QCheckBox::indicator:checked{background:" + s.accent + ";border-color:" + s.accent + ";}"
        "QToolTip{background:" + s.surface + ";color:" + s.text + ";border:1px solid " + s.border + ";border-radius:6px;padding:6px;}"
        "QMenu{background:" + s.surface + ";border:1px solid " + s.border + ";border-radius:8px;padding:4px;}"
        "QMenu::item{padding:6px 14px;border-radius:6px;} QMenu::item:selected{background:" + tint + ";}"
        "QProgressBar{border:1px solid " + s.border + ";border-radius:6px;background:" + sunk + ";text-align:center;}"
        "QProgressBar::chunk{background:" + s.accent + ";border-radius:5px;}"));
}

void cluster::gui_ui::Window::bindKeys(void)
{
    for (QShortcut* shortcut: this->shortcuts)
        delete shortcut;
    this->shortcuts.clear();
    for (const auto &[action, key]: this->manager.config().keys) {
        if (action == "prefix") continue; // only the chords below
        if (action == "undo" || action == "redo" || action == "select_all" || action == "cut" || action == "paste") continue; // the prompt (Qt)
        if (action == "mode_cycle") continue; // Shift+Tab: in the prompt (else it moves the focus)
        if (action.starts_with("graph_")) continue; // the graph / hub view reads them (shortcuts of the window: letters lost by every view)
        for (const std::string& alternative: cluster::split(key, '|')) {
            QShortcut* shortcut = new QShortcut(QKeySequence(q_(alternative)), this);
            const std::string name = action;
            QObject::connect(shortcut, &QShortcut::activated, [this, name]() {this->shortcut(name);});
            this->shortcuts.push_back(shortcut);
        }
    }
    // Alt+1..9: session N
    for (int n = 1; n <= 9; ++n) {
        QShortcut* shortcut = new QShortcut(QKeySequence(q_("Alt+" + std::to_string(n))), this);
        QObject::connect(shortcut, &QShortcut::activated, [this, n]() {
            const std::vector<cluster::Snapshot> all = this->manager.shown();
            if (static_cast<std::size_t>(n) <= all.size()) this->active = all[static_cast<std::size_t>(n - 1)].spec.id;
            this->refresh(true);
        });
        this->shortcuts.push_back(shortcut);
    }
    // prefix then an arrow (Ctrl+B, Left...): session on the left / right / above / below
    const std::string prefix = this->manager.config().keys.contains("prefix") ? this->manager.config().keys.at("prefix") : "Ctrl+B";
    for (const auto &[arrow, direction]: std::vector<std::pair<std::string, std::pair<int, int>>>{
        {"Left", {-1, 0}}, {"Right", {1, 0}}, {"Up", {0, -1}}, {"Down", {0, 1}}}) {
        QShortcut* shortcut = new QShortcut(QKeySequence(q_(prefix + ", " + arrow)), this);
        const std::pair<int, int> move = direction;
        QObject::connect(shortcut, &QShortcut::activated, [this, move]() {this->moveDir(move.first, move.second);});
        this->shortcuts.push_back(shortcut);
    }
}

void cluster::gui_ui::Window::run(const cluster::Action& action, const std::string& value)
{
    const std::string base = action.id.substr(0, action.id.find(':'));
    if (action.ui) cluster::stats_note(this->manager, "palette", base); // the Features page of the stats (the others: counted by the core)
    const std::string arg = action.id.find(':') == std::string::npos ? "" : action.id.substr(action.id.find(':') + 1);
    if (base == "layout") {
        this->manager.setUi("layout", arg);
        this->signature.clear();
    } else if (base == "style") {
        this->manager.setUi("style", arg);
        this->applyStyle();
        this->signature.clear();
    } else if (base == "settings") {
        this->settings();
    } else if (base == "new_project") {
        QTimer::singleShot(0, this, [this]() {this->palette("new:");});
    } else if (base == "setting") {
        this->settings(arg); // found in the palette: opened at it
    } else if (base == "settings_search") {
        this->settings("", true);
    } else if (base == "machine_sync" || base == "edit_global_prompt" || base == "edit_sessions_prompt" || base == "edit_vocabulary" || base == "edit_words") {
        this->settingAction(base == "edit_global_prompt" ? "edit_prompt" : base);
    } else if (base == "restore_menu") {
        this->openRestore();
    } else if (base == "web_devices") {
        this->webDevices();
    } else if (base == "quit") {
        this->close();
    } else if (base == "auth_login" || base == "auth_logout") {
        this->message("Interactive login: run in a terminal\n\n    xcluster auth " + std::string(base == "auth_login" ? "login " : "logout ") + arg, false);
    } else {
        this->runAction(action.id, value);
    }
    this->refresh(true);
}
