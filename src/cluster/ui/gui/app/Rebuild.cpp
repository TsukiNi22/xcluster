/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Rebuild.cpp

File Description:
##  Window front-end: the window rebuilt from the state of the sessions
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

void cluster::gui_ui::Window::rebuild(void)
{
    // Central widget for the current layout and set of sessions
    const std::vector<cluster::Snapshot> sessions = this->manager.shown();
    const bool simple = cluster::simple_on(this->manager);
    const std::string layout = simple ? std::string("simple") : this->manager.ui("layout", this->manager.config().layout);
    std::string sig = layout + "|" + cluster::simple_lang(this->manager);
    for (const cluster::Snapshot& s: sessions)
        sig += "|" + s.spec.id;
    for (const std::string& head: this->manager.shownHeads(sessions)) // the bars of the grid
        sig += "|" + head;
    if (sig == this->signature) return;
    this->signature = sig;
    this->applyStyle();
    this->views.clear();
    this->list = nullptr;
    this->tabs = nullptr;
    this->tasksView = nullptr;
    this->hub = nullptr;
    this->hubNote = nullptr;
    this->folders = nullptr;
    this->gridArea = nullptr;
    this->listShown.clear();
    this->gridShown.clear();
    this->simpleHome = nullptr;
    this->simpleSide = nullptr;
    this->simpleSideName = nullptr;
    this->simpleKey.clear();
    if (this->active != TASKS_ID && std::none_of(sessions.begin(), sessions.end(), [&](const cluster::Snapshot& s) {return s.spec.id == this->active;})
        && !sessions.empty()) // the Tasks session kept (not a session: it is never in the list)
        this->active = sessions.front().spec.id;

    QWidget* central = new QWidget(this);
    QVBoxLayout* root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 8);
    root->setSpacing(8);
    // the top bar: its face, the layouts, the palette / the web devices / the settings (like the web page)
    QWidget* topbar = new QWidget(central);
    topbar->setObjectName("topbar");
    topbar->setAttribute(Qt::WA_StyledBackground, true);
    QHBoxLayout* top = new QHBoxLayout(topbar);
    top->setContentsMargins(12, 8, 12, 8);
    top->setSpacing(0);
    this->brand = new QLabel(topbar);
    this->brand->setObjectName("brand");
    this->brand->setTextFormat(Qt::RichText);
    top->addWidget(this->brand);
    this->faceShown.clear(); // the title of this new bar drawn at once
    top->addSpacing(14);
    this->webLabel = new QLabel(topbar); // the web access: its address, its code, connected, mean ping (a click: the code copied)
    this->webLabel->setTextFormat(Qt::RichText);
    this->webLabel->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    this->webLabel->setVisible(false);
    QObject::connect(this->webLabel, &QLabel::linkActivated, this, [this](const QString& link) {this->webLink(link);});
    QFrame* segs = new QFrame(topbar);
    segs->setObjectName("segs");
    segs->setVisible(!simple); // the simple mode: no layouts
    QHBoxLayout* segRow = new QHBoxLayout(segs);
    segRow->setContentsMargins(3, 3, 3, 3);
    segRow->setSpacing(2);
    top->addWidget(segs);
    for (const auto &[name, label]: simple ? std::vector<std::pair<std::string, std::string>>{} : std::vector<std::pair<std::string, std::string>>{{"list", "List"}, {"grid", "Grid"},
        {"graph", "Graph"}, {"hub", "Hub"}, {"tree", "Tree"}}) {
        QPushButton* seg = new QPushButton(q_(label), segs);
        seg->setObjectName("seg");
        seg->setCheckable(true);
        seg->setChecked(layout == name);
        seg->setCursor(Qt::PointingHandCursor);
        const std::string chosen = name;
        QObject::connect(seg, &QPushButton::clicked, [this, chosen]() {
            this->manager.setUi("layout", chosen);
            this->refresh(true);
        });
        segRow->addWidget(seg);
    }
    top->addStretch(1);
    const std::string lang = cluster::simple_lang(this->manager);
    // the simple mode: its stats, the docs, its settings only
    const std::vector<std::pair<std::string, std::string>> topActions = simple ? std::vector<std::pair<std::string, std::string>>{{cluster::simple_word("stats", lang), "s_stats"},
        {"?", "docs"}, {cluster::simple_word("settings", lang), "s_settings"}} : std::vector<std::pair<std::string, std::string>>{{"Tasks", "tasks"}, {"Palette", "palette"},
        {"Devices", "devices"}, {"Settings", "settings"}, {"Docs", "docs"}};
    for (const auto &[label, action]: topActions) {
        if (action == "devices" && !cluster::web_status(this->manager)) continue;
        QPushButton* button = new QPushButton(q_(label), topbar);
        button->setCursor(Qt::PointingHandCursor);
        const std::string name = action;
        QObject::connect(button, &QPushButton::clicked, [this, name]() {
            if (name == "tasks") this->showTasks();
            else if (name == "s_stats") this->simpleStats();
            else if (name == "s_settings") this->simpleSettings();
            else if (name == "devices") this->webDevices();
            else if (name == "settings") this->settings();
            else if (name == "docs") this->openDocs("");
            else this->shortcut(name);
        });
        top->addSpacing(6);
        top->addWidget(button);
    }
    root->addWidget(topbar);
    QWidget* body = new QWidget(central);
    QVBoxLayout* inner = new QVBoxLayout(body);
    inner->setContentsMargins(10, 0, 10, 0);
    inner->setSpacing(8);
    root->addWidget(body, 1);
    root = inner;
    if (simple) {
        // the home (its cards) on the left, the session opened on the right (‹ back to the home)
        QSplitter* splitter = new QSplitter(central);
        this->simpleHome = new QScrollArea(splitter);
        this->simpleHome->setFrameShape(QFrame::NoFrame);
        this->simpleHome->setWidgetResizable(true);
        this->simpleHome->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        this->simpleHome->viewport()->installEventFilter(this); // resized: its columns of cards again
        this->simpleSide = new QWidget(splitter);
        QVBoxLayout* sideLayout = new QVBoxLayout(this->simpleSide);
        sideLayout->setContentsMargins(0, 0, 0, 0);
        QHBoxLayout* sideHead = new QHBoxLayout();
        QPushButton* back = new QPushButton("‹", this->simpleSide);
        back->setToolTip(q_(cluster::simple_word("back", lang)) + " (Esc)");
        back->setCursor(Qt::PointingHandCursor);
        QObject::connect(back, &QPushButton::clicked, [this]() {this->simpleClose();});
        this->simpleSideName = new QLabel(this->simpleSide);
        this->simpleSideName->setStyleSheet("font-weight:600;font-size:12pt;");
        QPushButton* stop = new QPushButton(q_(cluster::simple_word("stop", lang)), this->simpleSide);
        stop->setCursor(Qt::PointingHandCursor);
        QObject::connect(stop, &QPushButton::clicked, [this, lang]() {
            if (QMessageBox::question(this, q_(cluster::simple_word("stop_ask", lang)), q_(cluster::simple_word("stop_why", lang))) != QMessageBox::Yes) return;
            try {
                this->manager.interrupt(this->active);
            } catch (const utils::exception::IException& e) {
                this->message(e.info(), true);
            }
        });
        sideHead->addWidget(back);
        sideHead->addWidget(this->simpleSideName, 1);
        sideHead->addWidget(stop);
        sideLayout->addLayout(sideHead);
        SessionView* view = new SessionView(this, "", false);
        view->plain = true;
        this->views[""] = view;
        sideLayout->addWidget(view, 1);
        this->simpleSide->setVisible(this->simplePanel);
        splitter->setStretchFactor(0, 1);
        splitter->setStretchFactor(1, 1);
        root->addWidget(splitter, 1);
        QShortcut* home = new QShortcut(QKeySequence(Qt::Key_Escape), this->simpleSide, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
        QObject::connect(home, &QShortcut::activated, [this]() {this->simpleClose();});
    } else if (layout == "grid" && !sessions.empty()) {
        // the sessions, then the Tasks as a cell; as many columns as fit (a cell never narrower than GRID_CELL), the rows that do not fit scroll
        this->gridArea = new QScrollArea(central);
        this->gridArea->setFrameShape(QFrame::NoFrame);
        this->gridArea->setWidgetResizable(true);
        this->gridArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        QWidget* cells = new QWidget(this->gridArea);
        cells->setObjectName("gridCells");
        QGridLayout* grid = new QGridLayout(cells);
        grid->setContentsMargins(0, 0, 0, 0);
        const int fit = std::max(1, (this->width() - 40) / GRID_CELL.width());
        this->gridColumns = std::min(fit, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(sessions.size() + 1)))));
        const int columns = this->gridColumns;
        const std::function<void(QWidget*, const std::string&)> cell = [this](QWidget* widget, const std::string& id) {
            widget->setMinimumSize(GRID_CELL);
            widget->setProperty("ccCell", q_(id));
            widget->installEventFilter(this);
        };
        const std::vector<std::string> heads = this->manager.shownHeads(sessions);
        for (std::size_t i = 0; i < sessions.size(); ++i) {
            SessionView* view = new SessionView(this, sessions[i].spec.id, true);
            this->views[sessions[i].spec.id] = view;
            cell(view, sessions[i].spec.id);
            if (!heads[i].empty()) { // the first cell of a tree / of the annexes: its bar on top
                QLabel* bar = new QLabel(view);
                bar->setTextFormat(Qt::RichText);
                bar->setText(span_(heads[i] == "Annexes" ? this->theme().muted : this->theme().accent, "<b>━ " + esc_(heads[i]) + "</b>"));
                if (QVBoxLayout* box = qobject_cast<QVBoxLayout*>(view->layout()); box != nullptr) box->insertWidget(0, bar);
            }
            for (QWidget* part: {static_cast<QWidget*>(view->header), view->log->viewport()}) {
                part->setProperty("ccCell", q_(sessions[i].spec.id));
                part->installEventFilter(this);
            }
            grid->addWidget(view, static_cast<int>(i) / columns, static_cast<int>(i) % columns);
        }
        this->tasksView = this->makeTasksView(cells);
        cell(this->tasksView, TASKS_ID);
        this->tasksView->viewport()->setProperty("ccCell", q_(TASKS_ID));
        this->tasksView->viewport()->installEventFilter(this);
        grid->addWidget(this->tasksView, static_cast<int>(sessions.size()) / columns, static_cast<int>(sessions.size()) % columns);
        for (int r = 0; r < grid->rowCount(); ++r)
            grid->setRowStretch(r, 1);
        this->gridArea->setWidget(cells);
        root->addWidget(this->gridArea, 1);
    } else if (layout == "hub" || layout == "graph") {
        // the graph (the categories / tags between global and the sessions) or the hub (every session around global); a node clicked: its session
        // shown in the list layout
        this->hub = new HubView(central);
        this->hub->ring = layout == "hub";
        this->hub->onOpen = [this](const std::string& id) {
            this->active = id;
            this->manager.setUi("layout", "list");
            this->refresh(true);
        };
        this->hub->onNode = [this](const std::string& node) {   // a node of the taxonomy: the list filtered to what is below it (again: all)
            this->labelFilter = this->labelFilter == node ? std::string() : node;
            this->refresh(true);
        };
        this->hub->onMenu = [this](const std::string& node, const QPoint& at) {this->hubMenu(node, at);};
        this->hub->onRedraw = [this]() {this->refresh(true);};
        this->hub->onClose = [this]() {
            this->manager.setUi("layout", "list");
            this->refresh(true);
        };
        this->hub->keys = this->manager.config().keys;
        root->addWidget(this->hub, 1);
        this->hubNote = new QLabel(central);
        this->hubNote->setAlignment(Qt::AlignCenter);
        this->hubNote->setWordWrap(true);
        root->addWidget(this->hubNote);
        QTimer::singleShot(0, this->hub, [hub = this->hub]() {hub->whole();});
    } else if (layout == "tree") {
        // the sessions by project folder; a session double clicked: shown in the list layout
        this->folders = new QTreeWidget(central);
        this->folders->setHeaderLabels({"Session", "State", "Labels", "What it does"});
        this->folders->setRootIsDecorated(true);
        this->folders->setUniformRowHeights(true);
        QObject::connect(this->folders, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* item, int) {   // double click / Enter
            const std::string id = item->data(0, Qt::UserRole).toString().toStdString();
            if (id.empty()) return;
            this->active = id;
            this->manager.setUi("layout", "list");
            this->refresh(true);
        });
        root->addWidget(this->folders, 1);
    } else if (layout == "tabs") {
        this->tabs = new QTabBar(central);
        this->tabs->setContextMenuPolicy(Qt::CustomContextMenu);
        QObject::connect(this->tabs, &QTabBar::customContextMenuRequested, this, [this](const QPoint& pos) {
            const int index = this->tabs->tabAt(pos) - 1; // the Tasks session first
            const std::vector<cluster::Snapshot> all = this->manager.shown();
            if (index >= 0 && static_cast<std::size_t>(index) < all.size()) this->sessionMenu(all[static_cast<std::size_t>(index)].spec.id, this->tabs->mapToGlobal(pos));
        });
        this->tabs->addTab("☰ Tasks");
        for (const cluster::Snapshot& s: sessions)
            this->tabs->addTab(q_(s.spec.name));
        QObject::connect(this->tabs, &QTabBar::currentChanged, [this](int index) {
            const std::vector<cluster::Snapshot> all = this->manager.shown();
            if (index == 0) this->active = TASKS_ID;
            else if (index > 0 && static_cast<std::size_t>(index - 1) < all.size()) this->active = all[static_cast<std::size_t>(index - 1)].spec.id;
            this->refresh(true);
        });
        root->addWidget(this->tabs);
        SessionView* view = new SessionView(this, "", false);
        this->views[""] = view;
        root->addWidget(view, 1);
        this->tasksView = this->makeTasksView(central);
        root->addWidget(this->tasksView, 1);
    } else {
        QSplitter* splitter = new QSplitter(central);
        this->list = new QListWidget(splitter);
        this->list->setContextMenuPolicy(Qt::CustomContextMenu); // a session right-clicked: its menu
        this->list->setCursor(Qt::PointingHandCursor);
        QObject::connect(this->list, &QListWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
            const int row = this->list->indexAt(pos).row() - 1; // the Tasks session first
            const std::vector<cluster::Snapshot> all = this->manager.shown();
            if (row >= 0 && static_cast<std::size_t>(row) < all.size()) this->sessionMenu(all[static_cast<std::size_t>(row)].spec.id, this->list->viewport()->mapToGlobal(pos));
        });
        this->list->setMinimumWidth(220);
        this->list->viewport()->installEventFilter(this); // resized: its rows elided again
        this->list->setWordWrap(true);
        this->list->setTextElideMode(Qt::ElideMiddle);
        this->list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        QObject::connect(this->list, &QListWidget::currentRowChanged, [this](int row) {
            const std::vector<cluster::Snapshot> all = this->manager.shown();
            const std::string chosen = row == 0 ? std::string(TASKS_ID) : row > 0 && static_cast<std::size_t>(row - 1) < all.size() ? all[static_cast<std::size_t>(row - 1)].spec.id : "";
            if (!chosen.empty() && chosen != this->active) {
                this->active = chosen;
                this->refresh(true);
            }
        });
        SessionView* view = new SessionView(this, "", false);
        this->views[""] = view;
        splitter->addWidget(this->list);
        QWidget* side = new QWidget(splitter); // the session shown, or the Tasks session
        QVBoxLayout* sideLayout = new QVBoxLayout(side);
        sideLayout->setContentsMargins(0, 0, 0, 0);
        sideLayout->addWidget(view, 1);
        this->tasksView = this->makeTasksView(side);
        sideLayout->addWidget(this->tasksView, 1);
        splitter->addWidget(side);
        splitter->setStretchFactor(1, 1);
        root->addWidget(splitter, 1);
    }
    this->voiceLabel = new QLabel(central);
    this->voiceLabel->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    QObject::connect(this->voiceLabel, &QLabel::linkActivated, [this](const QString& link) {this->webLink(link);});
    root->addWidget(this->voiceLabel);
    QHBoxLayout* bar = new QHBoxLayout();
    this->input = new PromptEdit(this, central);
    QObject::connect(this->input, &QPlainTextEdit::textChanged, this, [this]() {if (this->target) this->modeTarget();}); // its mode (! / :) shown
    {
        // the prompt not sent yet: saved a moment after its last change (and at the close), given back at the next start
        QTimer* keep = new QTimer(this);
        keep->setSingleShot(true);
        keep->setInterval(700);
        QObject::connect(keep, &QTimer::timeout, this, [this]() { // a big paste in it: never the window waiting
            this->worker.push([this, draft = this->input->draft()]() {this->manager.draftSave("gui", draft);});
        });
        QObject::connect(this->input, &QPlainTextEdit::textChanged, keep, [keep]() {keep->start();});
        QTimer::singleShot(0, this, [this]() { // once the prompt and its chips exist
            if (!this->input->toPlainText().trimmed().isEmpty()) return;
            if (const std::optional<cluster::Draft> kept = this->manager.draftLoad("gui")) {
                this->input->loadDraft(*kept);
                this->message("your unsent prompt is back", false);
            }
        });
    }
    this->input->setPlaceholderText(simple ? q_(cluster::simple_word(this->active == GLOBAL_ID ? "prompt_hint" : "tell_it", lang) + "   (" + cluster::simple_word("prompt_modes", lang) + ")")
        : QString("Prompt (Enter to send, Shift / Alt+Enter new line) · @ file · / command · ! shell · : command · Ctrl+K palette · F1 keys"));
    this->input->chipsBar = new QWidget(central);
    new QHBoxLayout(this->input->chipsBar);
    this->input->chipsBar->layout()->setContentsMargins(0, 0, 0, 0);
    this->input->chipsBar->setVisible(false);
    root->addWidget(this->input->chipsBar);
    this->findBar = new QWidget(central);
    QHBoxLayout* findLayout = new QHBoxLayout(this->findBar);
    findLayout->setContentsMargins(0, 0, 0, 0);
    findLayout->addWidget(new QLabel("Find:", this->findBar));
    this->findInput = new QLineEdit(this->findBar);
    this->findInput->setPlaceholderText("text of the transcript · Enter older · Shift+Enter newer · Esc close");
    findLayout->addWidget(this->findInput, 1);
    QObject::connect(this->findInput, &QLineEdit::textChanged, [this]() {this->find(true);});
    QObject::connect(this->findInput, &QLineEdit::returnPressed, [this]() {
        this->find(!(QApplication::keyboardModifiers() & Qt::ShiftModifier));
    });
    QShortcut* closeFind = new QShortcut(QKeySequence(Qt::Key_Escape), this->findInput, nullptr, nullptr, Qt::WidgetShortcut);
    QObject::connect(closeFind, &QShortcut::activated, [this]() {
        this->findBar->setVisible(false);
        this->input->setFocus();
    });
    this->findBar->setVisible(false);
    root->addWidget(this->findBar);
    this->input->popup = new QListWidget(central);
    this->input->popup->setFocusPolicy(Qt::NoFocus);
    this->input->popup->setVisible(false);
    this->target = new QLabel(central);
    QPushButton* sendButton = new QPushButton(simple ? q_(cluster::simple_word("send", lang)) : QString("Send"), central);
    sendButton->setObjectName("primary");
    sendButton->setCursor(Qt::PointingHandCursor);
    QObject::connect(sendButton, &QPushButton::clicked, [this]() {this->send();});
    this->input->vimLabel = new QLabel(central);
    this->input->vimLabel->setStyleSheet("font-weight:bold;");
    // the composer: the prompt, its target, Send, in one rounded field
    QFrame* composer = new QFrame(central);
    composer->setObjectName("composer");
    composer->setLayout(bar);
    bar->setContentsMargins(8, 6, 6, 6);
    QToolButton* clip = new QToolButton(central);
    clip->setText("📎");
    clip->setToolTip("Attach files, images (or drop / paste them)");
    clip->setCursor(Qt::PointingHandCursor);
    clip->setAutoRaise(true);
    QObject::connect(clip, &QToolButton::clicked, [this, clip]() {
        QMenu menu(clip);
        const bool link = this->manager.config().attach.link;
        menu.addAction("Files…");
        QAction* images = menu.addAction("Images…");
        QAction* linked = link ? menu.addAction("Link files (no copy)…") : nullptr;
        QAction* chosen = menu.exec(clip->mapToGlobal(QPoint(0, -menu.sizeHint().height())));
        if (!chosen) return;
        const QString filter = chosen == images ? "Images (*.png *.jpg *.jpeg *.gif *.webp *.bmp *.heic);;All files (*)" : "All files (*)";
        const QStringList paths = QFileDialog::getOpenFileNames(this, chosen == linked ? "Link files" : "Attach files", QDir::homePath(), filter);
        if (!paths.isEmpty()) this->input->attachFiles(paths, chosen == linked ? 2 : 1);
        this->input->setFocus();
    });
    bar->addWidget(clip);
    bar->addWidget(this->input, 1);
    bar->addWidget(this->input->vimLabel);
    bar->addWidget(this->target);
    QToolButton* better = new QToolButton(central);
    better->setText("✨");
    better->setToolTip("Improve the prompt: the helper model rewrites it, never sends it");
    better->setCursor(Qt::PointingHandCursor);
    better->setAutoRaise(true);
    QObject::connect(better, &QToolButton::clicked, [this]() {
        if (!this->improveTyped()) this->improveStart("");
    });
    bar->addWidget(better);
    bar->addSpacing(6);
    bar->addWidget(sendButton);
    root->addWidget(composer);
    this->status = new QLabel(central);
    this->status->setObjectName("status");
    this->status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); // a long one cut, the web access kept
    // the bottom line: the status / the last notice on the left, the web access on the right
    QHBoxLayout* bottom = new QHBoxLayout();
    bottom->setContentsMargins(0, 0, 14, 0);
    bottom->addWidget(this->status, 1);
    bottom->addWidget(this->webLabel);
    root->addLayout(bottom);
    this->setCentralWidget(central);
    this->showFace(); // its title at once (not at the next tick of the face: blank meanwhile)
    this->input->setFocus();
    if (this->hub) this->hub->setFocus(); // its keys at once (a click on the prompt to write)
    else if (this->folders) this->folders->setFocus();
    this->lastVersion = 0;
    this->faceShown.clear(); // the new top bar gets its face
}
