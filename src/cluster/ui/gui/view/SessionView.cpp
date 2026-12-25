/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file SessionView.cpp

File Description:
##  Window front-end: the view of a session (cards, links, menu of a message)
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

void cluster::gui_ui::SessionView::resizeEvent(QResizeEvent* event)
{
    QFrame::resizeEvent(event);
    if (this->outline) {
        this->outline->setGeometry(this->rect());
        this->outline->raise();
    }
}

cluster::gui_ui::SessionView::SessionView(Window* window, const std::string& sessionId, const bool compact)
    : QFrame(window), id(sessionId)
{
    this->setObjectName("session");
    QVBoxLayout* layout = new QVBoxLayout(this);
    this->header = new QLabel(this);
    this->header->setObjectName("head");
    this->header->setTextFormat(Qt::RichText);
    this->header->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    QObject::connect(this->header, &QLabel::linkActivated, [window, this](const QString& link) {
        // where it runs: its folder opened, a terminal there
        const std::optional<cluster::Snapshot> snap = window->manager.snapshot(this->id);
        if (!snap) return;
        const std::filesystem::path folder = cluster::expand_home(snap->spec.cwd);
        if (link == "cluster-agents:") {
            agents_dialog_(window, this->id);
            return;
        }
        if (link == "cluster-resume:") {
            try {
                window->message(window->manager.resume(this->id), false);
            } catch (const utils::exception::IException& e) {
                window->message(e.info(), true);
            }
        } else if (link == "cluster-folder:") {
            cluster::open_folder(folder);
        } else {
            const std::string terminal = cluster::open_terminal(folder);
            window->message(terminal.empty() ? "no terminal found" : terminal + " opened in " + folder.string(), terminal.empty());
        }
    });
    this->log = new QTextBrowser(this);
    this->log->setUndoRedoEnabled(false); // its tail replaced at each tick while something moves: nothing kept to undo
    this->log->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    this->log->setOpenLinks(false);
    const std::function<void(const QUrl&)> anchorClicked = [window, this](const QUrl& url) {
        // a display: tick / click (cluster-act:<display>/<item>), its form (cluster-form:<display>), its audio (cluster-play:<display>)
        const std::string scheme = url.scheme().toStdString();
        const std::string path = url.path().toStdString();
        if (scheme == "cluster-session") { // a ::name of a text: that session shown; a closed one: restored when asked
            const std::optional<cluster::SessionCard> card = this->sessionCard(window->manager, path);
            if (!card) {
                window->message("::" + path + ": no such session", true);
                return;
            }
            if (card->closed) {
                if (QMessageBox::question(this, "Closed session", q_("::" + card->name + " (" + card->id + ") is closed. Restore it?")) != QMessageBox::Yes) return;
                try {
                    window->active = window->manager.restore(card->id);
                    this->refCards.clear();
                    window->message("::" + card->name + " restored", false);
                } catch (const std::exception& e) {
                    window->message(e.what(), true);
                    return;
                }
            } else window->active = card->id;
            window->refresh(true);
            return;
        }
        if (scheme == "cluster-path") { // a file / a folder a text names: the desktop (a script or a launcher never started)
            window->message(cluster::path_desktop(path_target_(url), window->manager.config().imageViewer), false);
            return;
        }
        if (scheme == "cluster-paste") { // a long paste of a prompt sent: its whole text
            const std::map<QString, std::pair<std::string, std::string>>::const_iterator it = this->pastes.find(url.toString());
            if (it != this->pastes.end()) window->pasted(it->second.first, it->second.second);
            return;
        }
        if (scheme == "cluster-expand") { // a part folded (… +12 lines, ∴ Thinking): every one shown in full / folded again, like the key
            window->shortcut("expand");
            return;
        }
        if (scheme == "cluster-picture") { // a picture a tool read or made: the viewer (ui.image_viewer, else the desktop's)
            const std::string viewer = cluster::trim(window->manager.config().imageViewer);
            if (viewer.empty()) QDesktopServices::openUrl(QUrl::fromLocalFile(q_(path)));
            else {
                std::vector<std::string> command = cluster::split(viewer, ' ');
                command.push_back(path);
                cluster::detach(command);
            }
            return;
        }
        if (scheme == "cluster-open" || scheme == "cluster-reveal" || scheme == "cluster-save" || scheme == "cluster-translated") {
            // a file of a file display: opened, its folder, saved elsewhere
            const std::size_t slash = path.rfind('/');
            const std::optional<cluster::Json> found = window->manager.displayOf(this->id, path.substr(0, slash));
            std::size_t which = 0;
            try {
                which = static_cast<std::size_t>(std::stoul(path.substr(slash + 1)));
            } catch (const std::exception&) {}
            if (!found || !found->contains("files") || which >= (*found)["files"].size()) return;
            const QString file = q_((*found)["files"][which].value("path", std::string()));
            if (scheme == "cluster-open") QDesktopServices::openUrl(QUrl::fromLocalFile(file));
            else if (scheme == "cluster-translated") { // a report: its translation ([language] translate_reports)
                if (const std::optional<std::string> out = window->manager.translator().report(file.toStdString())) QDesktopServices::openUrl(QUrl::fromLocalFile(q_(*out)));
            } else if (scheme == "cluster-reveal") QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(file).absolutePath()));
            else {
                const QString to = QFileDialog::getSaveFileName(this, "Save as", QDir::homePath() + "/" + QFileInfo(file).fileName());
                if (!to.isEmpty()) {
                    (void)QFile::remove(to);
                    window->message(QFile::copy(file, to) ? "saved: " + to.toStdString() : "not saved", !QFile::exists(to));
                }
            }
            return;
        }
        if (scheme != "cluster-act" && scheme != "cluster-form" && scheme != "cluster-play") {
            // a picture of this computer (a path of a tool): the viewer of ui.image_viewer when there is one
            const std::string viewer = cluster::trim(window->manager.config().imageViewer);
            if (url.isLocalFile() && !viewer.empty() && !QImageReader::imageFormat(url.toLocalFile()).isEmpty()) {
                std::vector<std::string> command = cluster::split(viewer, ' ');
                command.push_back(url.toLocalFile().toStdString());
                cluster::detach(command);
                return;
            }
            QDesktopServices::openUrl(url);
            return;
        }
        if (scheme == "cluster-form") {
            this->displayForm(window, path);
            return;
        }
        try {
            const std::size_t slash = path.rfind('/');
            const std::size_t item = scheme == "cluster-act" && slash != std::string::npos ? static_cast<std::size_t>(std::stoul(path.substr(slash + 1))) : 0;
            const std::string display = scheme == "cluster-act" ? path.substr(0, slash) : path;
            window->message(window->manager.displayAct(this->id, display, {{"item", item}}), false);
        } catch (const std::exception& e) {
            window->message(e.what(), true);
        }
    };
    QObject::connect(this->log, &QTextBrowser::anchorClicked, anchorClicked);
    // the pictures of the displays: display:<entry> in the transcript
    const std::function<QVariant(const QUrl&)> picture = [this](const QUrl& url) -> QVariant {
        const std::map<QString, QImage>::const_iterator it = this->pictures.find(url.toString());
        return it == this->pictures.end() ? QVariant() : QVariant(it->second);
    };
    this->log->document()->setResourceProvider(picture);
    const std::function<void(const QUrl&)> hover = [window, this](const QUrl& url) {
        const std::map<QString, std::pair<std::string, std::string>>::const_iterator pasted = this->pastes.find(url.toString());
        if (url.scheme() == "cluster-session") { // a ::name: its card, read from what the core holds (no model call)
            const std::optional<cluster::SessionCard> card = this->sessionCard(window->manager, url.path().toStdString());
            if (card)
                QToolTip::showText(QCursor::pos(), esc_(cluster::session_card_text(*card)) + "<br><i>" + (card->closed ? "closed · a click: restore it" : "a click: show it") + "</i>");
            else QToolTip::hideText();
        } else if (pasted != this->pastes.end()) { // a long paste of a prompt sent: its first lines
            QStringList lines = q_(pasted->second.second).split('\n');
            const qsizetype total = lines.size();
            if (total > 20) lines = lines.mid(0, 20);
            for (QString& line: lines)
                if (line.size() > 160) line = line.left(159) + "…";
            QString tip = "<pre style=\"margin:0\">" + lines.join('\n').toHtmlEscaped() + "</pre>";
            if (total > 20) tip += "<i>… " + QString::number(total - 20) + " more line(s)</i><br>";
            QToolTip::showText(QCursor::pos(), tip + "<i>" + q_(pasted->second.first).toHtmlEscaped() + " · a click: the whole text</i>");
        } else if (url.isLocalFile() && !QImage(url.toLocalFile()).isNull()) QToolTip::showText(QCursor::pos(), "<img src=\"" + url.toLocalFile() + "\" width=\"420\">");
        else QToolTip::hideText();
    };
    QObject::connect(this->log, &QTextBrowser::highlighted, hover);
    // a right click on a message or a block: Pin / Unpin
    this->log->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(this->log, &QWidget::customContextMenuRequested, [window, this](const QPoint& at) {this->entryMenu(window, this->log, at);});
    // the pinned item: always above the prompt, live like the transcript, folded by its title, scrolling inside when it is tall
    this->pinBox = new QFrame(this);
    this->pinBox->setObjectName("pinBox");
    QVBoxLayout* pinLayout = new QVBoxLayout(this->pinBox);
    pinLayout->setContentsMargins(6, 3, 6, 4);
    pinLayout->setSpacing(2);
    QHBoxLayout* pinHead = new QHBoxLayout();
    this->pinFold = new QPushButton(this->pinBox);
    this->pinFold->setFlat(true);
    this->pinFold->setStyleSheet("text-align:left;border:none;font-weight:600;padding:2px 4px;");
    this->pinFold->setToolTip("Fold / unfold the pinned item");
    QPushButton* unpin = new QPushButton("Unpin", this->pinBox);
    unpin->setToolTip("Remove the pin (the item stays in the conversation)");
    QObject::connect(unpin, &QPushButton::clicked, [window, this]() {
        try {
            window->manager.unpin(this->id);
        } catch (const utils::exception::IException& e) {
            window->message(e.info(), true);
        }
    });
    pinHead->addWidget(this->pinFold, 1);
    pinHead->addWidget(unpin);
    this->pinLog = new QTextBrowser(this->pinBox);
    this->pinLog->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    this->pinLog->setOpenLinks(false);
    QObject::connect(this->pinLog, &QTextBrowser::anchorClicked, anchorClicked);
    this->pinLog->document()->setResourceProvider(picture);
    QObject::connect(this->pinLog, &QTextBrowser::highlighted, hover);
    QObject::connect(this->pinFold, &QPushButton::clicked, [window, this]() {
        this->pinFolded = !this->pinFolded;
        this->pinLog->setVisible(!this->pinFolded);
        this->pinKey.clear();   // the arrow drawn again
        try {
            window->manager.pinFold(this->id, this->pinFolded);
        } catch (const utils::exception::IException& e) {
            window->message(e.info(), true);
        }
    });
    pinLayout->addLayout(pinHead);
    pinLayout->addWidget(this->pinLog);
    this->pinBox->setVisible(false);
    this->panels = new QLabel(this);
    this->panels->setObjectName("panels");
    this->panels->setTextFormat(Qt::RichText);
    this->panels->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    this->panels->setFixedWidth(280);
    this->panels->setVisible(!compact);

    this->permBar = new QWidget(this);
    this->permBar->setObjectName("perm");
    QHBoxLayout* perm = new QHBoxLayout(this->permBar);
    this->permLabel = new QLabel(this->permBar);
    perm->addWidget(this->permLabel, 1);
    for (const char* behavior: {"allow", "always", "deny"}) {
        QPushButton* button = new QPushButton(QString(behavior).replace(0, 1, QString(behavior).at(0).toUpper()), this->permBar);
        const std::string name = behavior;
        QObject::connect(button, &QPushButton::clicked, [window, this, name]() {
            try {
                window->manager.answer(this->id, "", name);
            } catch (const utils::exception::IException& e) {
                window->message(e.info(), true);
            }
        });
        perm->addWidget(button);
    }
    this->permBar->setVisible(false);

    // one card drawn by its two parts: the header (its top) and the body (its sides and bottom); the frame draws nothing
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    QWidget* card = new QWidget(this);
    card->setObjectName("cardBody");
    card->setAttribute(Qt::WA_StyledBackground, true);
    QVBoxLayout* inside = new QVBoxLayout(card);
    inside->setContentsMargins(4, 6, 8, 8);
    inside->setSpacing(8);
    QHBoxLayout* body = new QHBoxLayout();
    body->setSpacing(8);
    body->addWidget(this->log, 1);
    body->addWidget(this->panels);
    inside->addLayout(body, 1);
    this->newCue = new QPushButton("↓ new output", this);
    this->newCue->setFlat(true);
    this->newCue->setCursor(Qt::PointingHandCursor);
    this->newCue->setVisible(false);
    QObject::connect(this->newCue, &QPushButton::clicked, [this]() {
        QScrollBar* end = this->log->verticalScrollBar();
        end->setValue(end->maximum());
        this->newCue->setVisible(false);
    });
    QObject::connect(this->log->verticalScrollBar(), &QScrollBar::valueChanged, [this](const int value) {
        if (value >= this->log->verticalScrollBar()->maximum() - 4) this->newCue->setVisible(false); // the end reached: followed again
        if (this->log->verticalScrollBar()->maximum() > 0 && value <= this->log->verticalScrollBar()->minimum()) this->stale = true; // the top: older entries, idle too
    });
    inside->addWidget(this->newCue);
    inside->addWidget(this->pinBox);
    inside->addWidget(this->permBar);
    layout->addWidget(this->header);
    layout->addWidget(card, 1);
    this->outline = new Outline(this);
    this->outline->raise();
}

std::optional<cluster::SessionCard> cluster::gui_ui::SessionView::sessionCard(cluster::Manager& manager, const std::string& name)
{
    // read from the sessions the core holds, kept 2 s (a transcript drawn again does not list them for each link)
    const std::string key = cluster::lower(name);
    const std::int64_t now = cluster::now_ms();
    const std::map<std::string, std::pair<std::optional<cluster::SessionCard>, std::int64_t>>::const_iterator it = this->refCards.find(key);
    if (it != this->refCards.end() && now - it->second.second < 2000) return it->second.first;
    if (this->refCards.size() > 200) this->refCards.clear();
    std::optional<cluster::SessionCard> card;
    try {
        card = cluster::session_card(manager, name);
    } catch (const std::exception&) {}
    this->refCards[key] = {card, now};
    return card;
}

QString cluster::gui_ui::SessionView::sessionLinks(cluster::Manager& manager, const std::string& written, const std::string& color, const std::string& cwd,
    const std::vector<std::string>& folders)
{
    // the ::names of a known session (open or closed): links (cluster-session:<name>), the others left as typed; a folder given: the files and
    // folders the text names too (cluster-path:<line>:<path>); a session by its id (s4) or an old name: "::current-name (s4)" (names read again after 2 s)
    if (const std::int64_t now = cluster::now_ms(); now - this->namesAt >= 2000) {
        this->namesAt = now;
        try {
            this->names = cluster::session_names(manager);
        } catch (const std::exception&) {}
    }
    const std::string text = cluster::session_names_text(written, this->names);
    std::vector<cluster::PathLink> paths = cwd.empty() ? std::vector<cluster::PathLink>() : cluster::path_links(text, cwd, folders);
    if (text.find("::") == std::string::npos && paths.empty()) return esc_(text);
    QString out;
    std::size_t at = 0;
    std::size_t next = 0; // the next path
    const std::function<QString(std::size_t)> upTo = [&](const std::size_t end) { // the text from `at` to end, its paths linked
        QString part;
        for (; next < paths.size() && paths[next].start < end; ++next) {
            const cluster::PathLink& link = paths[next];
            if (link.start < at || link.end > end) continue;
            part += esc_(text.substr(at, link.start - at)) + "<a href=\"cluster-path:" + q_(cluster::url_encode(std::to_string(link.line) + ":" + link.path)) + "\" style=\"color:"
                + q_(color) + ";text-decoration:underline\">" + esc_(link.label) + "</a>";
            at = link.end;
        }
        part += esc_(text.substr(at, end - at));
        at = end;
        return part;
    };
    for (const cluster::SessionRef& ref: cluster::session_refs(text)) {
        if (ref.start < at || !this->sessionCard(manager, ref.name)) continue;
        out += upTo(ref.start) + "<a href=\"cluster-session:" + QString::fromLatin1(QUrl::toPercentEncoding(q_(ref.name))) + "\" style=\"color:" + q_(color)
            + ";text-decoration:underline\">" + esc_(text.substr(ref.start, ref.end - ref.start)) + "</a>";
        at = ref.end;
    }
    return out + upTo(text.size());
}

void cluster::gui_ui::SessionView::entryMenu(Window* window, QTextBrowser* from, const QPoint& at)
{
    // the entry under the mouse: the last anchor (xc-e<index>) before the cursor; Pin it, Unpin, Copy
    QMenu menu(from);
    const std::optional<cluster::Snapshot> snap = window->manager.snapshot(this->id);
    if (!snap) return;
    long entry = -1;
    if (from == this->log) {
        const int position = from->cursorForPosition(at).position();
        for (QTextBlock block = from->document()->begin(); block.isValid() && block.position() <= position; block = block.next())
            for (QTextBlock::iterator it = block.begin(); !it.atEnd() && it.fragment().position() <= position; ++it)
                for (const QString& name: it.fragment().charFormat().anchorNames())
                    if (name.startsWith("xc-e")) entry = name.mid(4).toLong();
    }
    if (entry >= 0 && static_cast<std::size_t>(entry) < snap->entries.size()) {
        const cluster::EntryKind kind = snap->entries[static_cast<std::size_t>(entry)].kind;
        if (kind == cluster::EntryKind::User || kind == cluster::EntryKind::Assistant || kind == cluster::EntryKind::System || kind == cluster::EntryKind::Display)
            menu.addAction(kind == cluster::EntryKind::Display ? "Pin this block (kept above the prompt)" : "Pin this message (kept above the prompt)", [window, this, entry]() {
                try {
                    (void)window->manager.pin(this->id, {{"index", entry}});
                } catch (const utils::exception::IException& e) {
                    window->message(e.info(), true);
                }
            });
    }
    if (snap->spec.pin.is_object())
        menu.addAction(q_("Unpin: " + snap->spec.pin.value("title", std::string("the pinned item"))), [window, this]() {
            try {
                window->manager.unpin(this->id);
            } catch (const utils::exception::IException& e) {
                window->message(e.info(), true);
            }
        });
    if (from->textCursor().hasSelection()) menu.addAction("Copy", [from]() {from->copy();});
    if (!menu.isEmpty()) menu.exec(from->mapToGlobal(at));
}
