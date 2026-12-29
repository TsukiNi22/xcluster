/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Ask.cpp

File Description:
##  Window front-end: the questions of the sessions and of the machine
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"
#include "cluster/base/Field.hpp"

bool cluster::gui_ui::Window::askAction(const cluster::ActionPopup& popup, const std::string& input, const bool password, std::string& value)
{
    // the popup of an action, the same words as in the terminal: what it is, what happens, what the field asks, its two verbs
    const cluster::Style& st = this->theme();
    const bool yes = input == "type yes to confirm"; // a click says it here: no word typed, Escape by default
    QDialog dialog(this);
    dialog.setWindowTitle(q_(cluster::display_name()));
    dialog.setMinimumWidth(440);
    QVBoxLayout* layout = new QVBoxLayout(&dialog);
    const std::function<QLabel*(const std::string&, const QString&)> line = [&](const std::string& text, const QString& css) {
        QLabel* label = new QLabel(q_(text), &dialog);
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        label->setStyleSheet(css);
        layout->addWidget(label);
        return label;
    };
    (void)line(popup.title, "font-weight: bold;" + (popup.danger ? " color: " + q_(st.warn) + ";" : " color: " + q_(st.accent) + ";"));
    if (!popup.effect.empty()) (void)line(popup.effect, "");
    QLineEdit* field = nullptr;
    if (popup.field && !yes) {
        (void)line(popup.label, "color: " + q_(st.muted) + ";");
        field = new QLineEdit(q_(value), &dialog);
        field->setPlaceholderText(q_(popup.placeholder));
        if (password) field->setEchoMode(QLineEdit::Password);
        layout->addWidget(field);
        if (!popup.error.empty()) (void)line(popup.error, "color: " + q_(st.error) + ";");
        if (!popup.receiver.empty()) (void)line(popup.receiver, "color: " + q_(st.muted) + "; font-size: 11px;");
    }
    QDialogButtonBox* buttons = new QDialogButtonBox(&dialog);
    QPushButton* go = buttons->addButton(q_(popup.enter), popup.danger ? QDialogButtonBox::DestructiveRole : QDialogButtonBox::AcceptRole);
    QPushButton* back = buttons->addButton(q_(popup.escape), QDialogButtonBox::RejectRole);
    layout->addWidget(buttons);
    QObject::connect(go, &QPushButton::clicked, &dialog, &QDialog::accept);
    QObject::connect(back, &QPushButton::clicked, &dialog, &QDialog::reject);
    (yes ? back : go)->setDefault(true);
    if (field != nullptr) field->setFocus();
    if (dialog.exec() != QDialog::Accepted) return false;
    value = yes ? std::string("yes") : field != nullptr ? field->text().toStdString() : std::string();
    return true;
}

void cluster::gui_ui::Window::askMachine(const int startup)
{
    // the map of this computer: what is read and stored, yes / no (at start: 1 no map: no is never asked again,
    // 2 an old one: proposed again machine_days later); yes: the questions about the user still empty, the scan
    const std::string title = startup == 2 ? "The map of this computer is " + std::to_string(cluster::machine_days_old()) + " days old: sync it?\n\n"
        : startup == 3 && cluster::machine_days_old() >= 0 ? "Sync the map of this computer? (last " + cluster::machine_age() + ")\n\n" : "";
    QMessageBox box(QMessageBox::Question, q_(cluster::display_name()), q_(title + cluster::machine_scope()), QMessageBox::Yes | QMessageBox::No, this);
    box.setDefaultButton(QMessageBox::Yes);
    const int picked = box.exec();
    if (cluster::quit_requested()) return; // closed by a quit: not answered (asked again at the next start)
    if (picked != QMessageBox::Yes) {
        if (startup == 2) this->manager.machineLater();
        else if (startup == 1) this->manager.machineDecline();
        return;
    }
    for (const cluster::ProfileQuestion& q: cluster::machine_questions(this->manager.config())) {
        bool ok = false;
        QString answer;
        if (q.choices.empty()) {
            answer = QInputDialog::getText(this, "About you (for the global session)", q_(q.question), QLineEdit::Normal, q_(q.value), &ok);
        } else {
            QStringList items;
            for (const std::string& choice: q.choices)
                items << q_(choice);
            answer = QInputDialog::getItem(this, "About you (for the global session)", q_(q.question), items,
                std::max<qsizetype>(0, items.indexOf(q_(q.value))), true, &ok);
        }
        if (cluster::quit_requested()) return;
        if (ok) (void)cluster::settings_set(this->manager.config(), "user", q.key, answer.trimmed().toStdString());
    }
    (void)this->manager.config().reload();
    this->manager.scanMachine();
    this->message("mapping this computer…", false);
}

bool cluster::gui_ui::Window::askShownHere(const cluster::Ask& ask) const
{
    // the question waiting (any session): on the global session ([sessions] questions_to_global), else on its own; never over the Tasks session
    if (!ask.can("chat") && this->active == ask.session) return true; // a popup of xcluster: where it was asked too
    return this->active != TASKS_ID && (this->manager.config().questionsToGlobal ? this->active == GLOBAL_ID || ask.session == GLOBAL_ID
        : this->active == ask.session);
}

std::string cluster::gui_ui::Window::questionKey(void) const
{
    // the question key (the first of its keys), to tell it
    const std::string keys = this->manager.config().keys.contains("question") ? this->manager.config().keys.at("question") : std::string("Alt+Q");
    return keys.substr(0, keys.find('|'));
}

void cluster::gui_ui::Window::askBack(void)
{
    // the question key: its dialog open brought to the front, else the question put aside shown again, on the session where it is answered
    if (this->askDialog != nullptr) {
        this->askDialog->raise();
        this->askDialog->activateWindow();
        return;
    }
    const std::optional<cluster::Ask> ask = this->manager.asking().current();
    if (!ask) { // none open: the first of the pending list
        try {
            this->message(this->manager.askOpen("", ""), false);
        } catch (const utils::exception::IException& e) {
            this->message(e.info(), true);
        }
        return;
    }
    this->askLater.clear();
    this->asked.erase(ask->requestId);
    if (!this->askShownHere(*ask)) {
        this->active = this->manager.config().questionsToGlobal || ask->session == GLOBAL_ID ? GLOBAL_ID : ask->session;
        this->refresh(true);
    }
}

int cluster::gui_ui::Window::askRun(QDialog& dialog, bool& quitting)
{
    // the dialog shown until it ends, not modal (its own event loop: the window behind still answers); the application quitting: left as it is
    QEventLoop loop;
    bool ended = false;
    QObject::connect(&dialog, &QDialog::finished, &loop, [&ended, &loop]() {
        ended = true;
        loop.quit();
    });
    dialog.setResult(0);
    dialog.setModal(false);
    dialog.show();
    dialog.raise();
    dialog.activateWindow();
    loop.exec();
    quitting = !ended;
    if (!ended) dialog.hide();
    return ended ? dialog.result() : 4;
}

void cluster::gui_ui::Window::askCheck(void)
{
    // a question of the agent of the session shown (AskUserQuestion): its dialog, like Claude Code / Claude Desktop
    if (this->asking) return;
    if (this->manager.machineRequest() != this->machineSeen) { // the global session asked to map this computer again
        this->machineSeen = this->manager.machineRequest();
        this->asking = true;
        QTimer::singleShot(0, this, [this]() {
            this->askMachine(0);
            this->asking = false;
        });
        return;
    }
    // the question waiting (any session): on the global session ([sessions] questions_to_global), else on its own
    cluster::Asking& questions = this->manager.asking();
    (void)questions.check();
    const std::optional<cluster::Ask> ask = questions.current();
    if (!this->askLater.empty() && (!ask || ask->requestId != this->askLater || this->active != this->askLaterOn)) this->askLater.clear(); // left: back next time
    if (!ask || this->asked.contains(ask->requestId)) return;
    if (!this->askLater.empty() || !this->askShownHere(*ask)) return;
    this->asked.insert(ask->requestId);
    this->asking = true;
    QTimer::singleShot(0, this, [this, question = *ask]() {
        this->askQuestions(question);
        this->asking = false;
    });
}

QString cluster::gui_ui::Window::askHtml(const std::string& text)
{
    // a text of a question (the question, an option, its description) in rich text: bold, italic, code, links, the ::names of a known
    // session, bullets, short tables, fenced code (cluster::md_html: the parser of the terminal and the page)
    std::set<std::string> known;
    for (const cluster::SessionRef& ref: cluster::session_refs(text))
        try {
            if (cluster::session_card(this->manager, ref.name)) known.insert(cluster::lower(ref.name));
        } catch (const std::exception&) {}
    const cluster::Style style = this->theme();
    return q_(cluster::md_html(text, known, style.accent, style.surface, style.accent, this->askCwd));
}

void cluster::gui_ui::Window::askLink(const QString& link)
{
    // a link of a question clicked: the page in the browser; a ::name: that session shown behind the dialog (a closed one: restored when asked)
    const QUrl url(link);
    if (url.scheme() == "cluster-path") { // a file / a folder it names: the desktop (a script or a launcher never started)
        this->message(cluster::path_desktop(path_target_(url), this->manager.config().imageViewer), false);
        return;
    }
    if (url.scheme() != "cluster-session") {
        QDesktopServices::openUrl(url);
        return;
    }
    std::optional<cluster::SessionCard> card;
    try {
        card = cluster::session_card(this->manager, QUrl::fromPercentEncoding(url.path().toUtf8()).toStdString());
    } catch (const std::exception&) {}
    if (!card) return;
    if (card->closed) {
        if (QMessageBox::question(this, "Closed session", q_("::" + card->name + " (" + card->id + ") is closed. Restore it?")) != QMessageBox::Yes) return;
        try {
            this->active = this->manager.restore(card->id);
        } catch (const std::exception& e) {
            this->message(e.what(), true);
            return;
        }
    } else this->active = card->id;
    this->refresh(true);
}

void cluster::gui_ui::Window::askQuestions(const cluster::Ask& ask)
{
    if (const std::optional<cluster::Snapshot> asker = this->manager.snapshot(ask.session)) this->askCwd = asker->spec.cwd;
    // each question: its options (radio, or check boxes for a multi choice) and Other (typed); Decline: denied; the
    // one being answered follows the shared model both ways (the voice: a number, valide, retour...); answered
    // elsewhere (voice, web, MCP): closed
    struct Row {
        cluster::Json question;
        std::vector<QAbstractButton*> options;
        QAbstractButton* other = nullptr;
        FieldEdit* text = nullptr;          // its answer on Other: the editor of the prompt (completion, colours)
        std::vector<QLabel*> notes; // the note of each option (✎), sent with its answer
    };
    struct EnterTicks: QObject {
        bool eventFilter(QObject* watched, QEvent* event) override
        {
            QKeyEvent* key = event->type() == QEvent::KeyPress ? static_cast<QKeyEvent*>(event) : nullptr;
            if (!key || (key->key() != Qt::Key_Return && key->key() != Qt::Key_Enter)) return false; // only then: both alive
            QAbstractButton* button = qobject_cast<QAbstractButton*>(watched);
            if (button == nullptr) return false;
            button->toggle();
            return true;
        }
    } enterTicks;
    struct LabelClicks: QObject {
        bool eventFilter(QObject* watched, QEvent* event) override
        {
            // the text of an option clicked: its box clicked (chosen, ticked); on a link of the text: the link only
            if (event->type() != QEvent::MouseButtonRelease || static_cast<QMouseEvent*>(event)->button() != Qt::LeftButton) return false;
            if (!watched->property("link").toString().isEmpty()) return false;
            QAbstractButton* button = qobject_cast<QAbstractButton*>(watched->property("button").value<QObject*>());
            if (button != nullptr) button->click();
            return false;
        }
    } labelClicks;
    QDialog dialog(this);
    dialog.setWindowTitle(q_(ask.name + " asks"));
    const QRect room = this->screen() != nullptr ? this->screen()->availableGeometry() : QRect(0, 0, 1280, 800);
    dialog.setMinimumWidth(std::min(620, room.width() - 40));
    dialog.setMaximumHeight(room.height()); // never taller than the screen: the parts share it, each scrolled in its own area
    QVBoxLayout* layout = new QVBoxLayout(&dialog);
    // the questions and their options in a scrolled area (any number of them: the tool ask of xcluster has no limit of 4), the
    // buttons always under it
    QScrollArea* askScroll = new QScrollArea(&dialog);
    QWidget* questions = new QWidget(askScroll);
    QVBoxLayout* plainList = new QVBoxLayout(questions);
    askScroll->setWidgetResizable(true);
    askScroll->setFrameShape(QFrame::NoFrame);
    askScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // the texts wrapped on its width (never wider, never cut on the right)
    // sorted in categories (the tool ask of xcluster): a tab each (✓ answered, ◐ partial, ○ empty, its count), its description on top; Answer
    // sends all of them, the review tells the ones left
    const std::vector<cluster::AskCategory> categories = cluster::ask_categories(ask.questions);
    QTabWidget* askTabs = categories.empty() ? nullptr : new QTabWidget(&dialog);
    std::vector<QVBoxLayout*> lists;
    std::vector<QWidget*> pages;
    for (const cluster::AskCategory& category: categories) {
        QScrollArea* scroll = new QScrollArea(askTabs);
        QWidget* page = new QWidget(scroll);
        QVBoxLayout* pageList = new QVBoxLayout(page);
        if (!category.about.empty()) {
            QLabel* about = new QLabel(q_(category.about), page);
            about->setWordWrap(true);
            about->setStyleSheet("color: gray;");
            pageList->addWidget(about);
        }
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        askTabs->addTab(scroll, q_(category.name));
        lists.push_back(pageList);
        pages.push_back(page);
    }
    if (askTabs) askScroll->hide();
    layout->addWidget(askTabs ? static_cast<QWidget*>(askTabs) : askScroll, 1);
    std::vector<Row> rows;
    bool syncing = false;
    std::size_t lastIndex = ask.index; // the cursor of the model followed only when it moves (the voice), never as a default answer
    int lastCursor = ask.cursor;
    for (std::size_t n = 0; n < ask.questions.size(); ++n) {
        const cluster::Json& q = ask.questions[n];
        QVBoxLayout* askList = askTabs ? lists[cluster::ask_category(categories, n)] : plainList; // its category: its tab
        const bool multi = q.value("multiSelect", false);
        const bool adapted = ask.adapted.contains(n); // its answer carried over a rewrite of the session: to check
        QLabel* title = new QLabel(&dialog); // the question in rich text (Markdown), its links opened
        title->setTextFormat(Qt::RichText);
        title->setText(breakable_(q_(std::string(adapted ? "⚠ " : "") + (q.value("header", std::string()).empty() ? "" : q.value("header", std::string()) + "  ·  ")).toHtmlEscaped()
            + this->askHtml(q.value("question", std::string())) + (adapted ? "  (its answer adapted by the session: check it)" : "")));
        title->setTextInteractionFlags(Qt::TextBrowserInteraction);
        QObject::connect(title, &QLabel::linkActivated, &dialog, [this](const QString& link) {this->askLink(link);});
        title->setWordWrap(true);
        title->setStyleSheet(adapted ? "font-weight: bold; margin-top: 8px; color: #b7791f;" : "font-weight: bold; margin-top: 8px;");
        askList->addWidget(title);
        QButtonGroup* group = new QButtonGroup(&dialog);
        group->setExclusive(!multi);
        Row row{q, {}, nullptr, nullptr, {}};
        int optionAt = 0;
        for (const cluster::Json& option: cluster::json_field(q, "options", cluster::Json::array())) {
            const std::string description = option.value("description", std::string());
            QAbstractButton* button = multi ? static_cast<QAbstractButton*>(new QCheckBox(&dialog)) : new QRadioButton(&dialog);
            button->setAccessibleName(q_(option.value("label", std::string())));
            group->addButton(button);
            if (multi) button->installEventFilter(&enterTicks); // Enter ticks / unticks (never the Answer button)
            // its label and description in rich text (Markdown) beside the box: clicked, the box clicked; a link of it: opened only
            QLabel* text = new QLabel(&dialog);
            text->setTextFormat(Qt::RichText);
            text->setText(breakable_(this->askHtml(cluster::ask_label(option))
                + (description.empty() ? QString() : "<div style=\"color:gray\">" + this->askHtml(description) + "</div>")));
            text->setWordWrap(true);
            text->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
            text->setCursor(Qt::PointingHandCursor);
            text->setProperty("button", QVariant::fromValue(static_cast<QObject*>(button)));
            text->installEventFilter(&labelClicks);
            QObject::connect(text, &QLabel::linkHovered, text, [text](const QString& link) {text->setProperty("link", link);});
            QObject::connect(text, &QLabel::linkActivated, &dialog, [this](const QString& link) {this->askLink(link);});
            // ✎: a note on this option, sent with its answer ("Red (note: ...)"), shown under it
            QHBoxLayout* line = new QHBoxLayout();
            line->addWidget(button);
            line->addWidget(text, 1);
            QToolButton* noteButton = new QToolButton(&dialog);
            noteButton->setText("✎");
            noteButton->setToolTip("A note on this option, sent with its answer");
            line->addWidget(noteButton);
            askList->addLayout(line);
            QLabel* noteLabel = new QLabel(&dialog);
            noteLabel->setTextFormat(Qt::RichText);
            QObject::connect(noteLabel, &QLabel::linkActivated, &dialog, [this](const QString& link) {this->askLink(link);});
            noteLabel->setWordWrap(true);
            noteLabel->setStyleSheet("margin-left: 24px; font-style: italic;");
            noteLabel->hide();
            askList->addWidget(noteLabel);
            QObject::connect(noteButton, &QToolButton::clicked, &dialog, [this, &dialog, &ask, noteLabel, n, at = optionAt, name = option.value("label", std::string())]() {
                const std::optional<QString> typed = this->fieldDialog(&dialog, q_("A note on " + name), "Sent with its answer (empty: removed)",
                    noteLabel->property("note").toString(), ask.session);
                if (!typed) return;
                const QString text = typed->trimmed();
                this->manager.asking().note(static_cast<int>(n), at, text.toStdString());
                noteLabel->setProperty("note", text);
                noteLabel->setText(breakable_("✎ " + paths_html_(text.toStdString(), this->askCwd)));
                noteLabel->setVisible(!text.isEmpty());
            });
            row.options.push_back(button);
            row.notes.push_back(noteLabel);
            ++optionAt;
        }
        // an option with a preview (Claude Desktop): a box under the options showing the one chosen or pointed at
        std::vector<std::string> previews;
        std::vector<QString> abouts; // an option without a preview: its label and its whole description there
        for (const cluster::Json& option: cluster::json_field(q, "options", cluster::Json::array())) {
            previews.push_back(option.value("preview", std::string()));
            abouts.push_back("<p><b>" + this->askHtml(option.value("label", std::string())) + "</b></p><p>" + this->askHtml(option.value("description", std::string()))
                + "</p><p><i style=\"color:gray\">(no preview for this option)</i></p>");
        }
        if (std::any_of(previews.begin(), previews.end(), [](const std::string& p) {return !p.empty();})) {
            QTextBrowser* previewBox = new QTextBrowser(&dialog);
            previewBox->setMinimumHeight(190);
            previewBox->setOpenLinks(false);
            const cluster::Style style = this->theme();
            QObject::connect(previewBox, &QTextBrowser::anchorClicked, &dialog, [this](const QUrl& url) {this->askLink(url.toString());});
            const std::function<void(std::size_t)> show = [previewBox, previews, abouts, style, cwd = this->askCwd](const std::size_t at) {
                previewBox->setHtml(at < previews.size() && !previews[at].empty() ? preview_html_(previews[at], style, cwd)
                    : at < abouts.size() ? abouts[at] : QString("<i style=\"color:gray\">(no preview for this option)</i>"));
            };
            show(0);
            for (std::size_t i = 0; i < row.options.size(); ++i) {
                QObject::connect(row.options[i], &QAbstractButton::toggled, previewBox, [show, i](const bool on) {if (on) show(i);});
                QObject::connect(row.options[i], &QAbstractButton::pressed, previewBox, [show, i]() {show(i);});
            }
            askList->addWidget(previewBox);
        }
        QHBoxLayout* other = new QHBoxLayout();
        row.other = multi ? static_cast<QAbstractButton*>(new QCheckBox("Other:", &dialog)) : new QRadioButton("Other:", &dialog);
        row.text = new FieldEdit(this, &dialog, ask.session, false, QString());
        group->addButton(row.other);
        if (multi) row.text->onEnter = [button = row.other]() {button->toggle();}; // several choices: Enter in its field ticks / unticks Other like any
                                                                                  // option (never sends the set); one: Enter answers
        other->addWidget(row.other);
        other->addWidget(row.text, 1);
        askList->addLayout(other);
        row.other->setVisible(cluster::ask_other(q));
        row.text->setVisible(cluster::ask_other(q));
        for (std::size_t i = 0; i < row.options.size(); ++i) // the setting as it is (a popup of xcluster): Enter straight through keeps it
            if (q["options"][i].value("default", false)) row.options[i]->setChecked(true);
        // one choice: none ticked until the user picks one (the cursor of the model is never an answer)
        rows.push_back(row);
    }
    askScroll->setWidget(questions);
    int tallest = questions->sizeHint().height();
    for (std::size_t c = 0; askTabs && c < pages.size(); ++c) {
        lists[c]->addStretch(1);
        static_cast<QScrollArea*>(askTabs->widget(static_cast<int>(c)))->setWidget(pages[c]);
        tallest = std::max(tallest, pages[c]->sizeHint().height() + askTabs->tabBar()->sizeHint().height());
    }
    // the questions: all of them when they fit, else half the screen (the chat, its field and the buttons keep their room under them)
    (askTabs ? static_cast<QWidget*>(askTabs) : askScroll)->setMinimumHeight(std::min(tallest + 8, room.height() / 2));
    // a question answered here: what is chosen or typed (a category answered / partial / empty from it)
    const std::function<bool(const Row&)> rowAnswered = [](const Row& row) {
        for (const QAbstractButton* option: row.options)
            if (option->isChecked()) return true;
        return row.other->isChecked() && !cluster::trim(row.text->plain()).empty();
    };
    const std::function<void(void)> tabMarks = [&askTabs, &categories, &rows, &rowAnswered]() {
        for (std::size_t c = 0; askTabs && c < categories.size(); ++c) {
            std::size_t done = 0;
            for (std::size_t i = categories[c].from; i < categories[c].to && i < rows.size(); ++i)
                if (rowAnswered(rows[i])) ++done;
            const std::size_t total = categories[c].to - categories[c].from;
            const QString title = q_((done == total ? "✓ " : done == 0 ? "○ " : "◐ ") + categories[c].name + "  " + std::to_string(done) + "/" + std::to_string(total));
            if (askTabs->tabText(static_cast<int>(c)) != title) askTabs->setTabText(static_cast<int>(c), title);
        }
    };
    tabMarks();
    if (askTabs) askTabs->setCurrentIndex(static_cast<int>(cluster::ask_category(categories, ask.index)));
    // a click on the question being answered: the shared model too (the voice goes on from it)
    for (std::size_t k = 0; k < rows.size(); ++k) {
        for (std::size_t i = 0; i < rows[k].options.size(); ++i)
            QObject::connect(rows[k].options[i], &QAbstractButton::toggled, &dialog, [this, k, i, &syncing](const bool on) {
                const std::optional<cluster::Ask> now = this->manager.asking().current();
                if (syncing || !now || now->index != k) return;
                const bool multi = now->questions[k].value("multiSelect", false);
                if (multi ? now->picked.contains(static_cast<int>(i)) != on : on && now->cursor != static_cast<int>(i)) this->manager.asking().choose(static_cast<int>(i));
            });
        rows[k].text->onEdit = [this, k, &syncing, button = rows[k].other, field = rows[k].text]() { // typed: Other ticked, the shared model follows
            button->setChecked(true);
            const std::optional<cluster::Ask> now = this->manager.asking().current();
            if (!syncing && now && now->index == k) this->manager.asking().setOther(field->plain());
        };
    }
    QLabel* voice = new QLabel(this->manager.config().voice.enabled ? "voice: a number or an option · valide / suivant · retour · autre <answer> · la globale · annule" : "", &dialog);
    voice->setStyleSheet("color: gray;");
    layout->addWidget(voice);
    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText("Answer");
    buttons->button(QDialogButtonBox::Cancel)->setText("Decline");
    // Later: put aside, the question waiting (the window stays usable anyway: this dialog is not modal)
    QPushButton* later = buttons->addButton("Later", QDialogButtonBox::ActionRole);
    later->setToolTip(q_("To the pending list, the session goes on: " + this->questionKey() + " or the bar to answer it any time"));
    QObject::connect(later, &QPushButton::clicked, &dialog, [&dialog]() {dialog.done(4);});
    QShortcut* laterKey = new QShortcut(QKeySequence(q_(this->questionKey())), &dialog);
    QObject::connect(laterKey, &QShortcut::activated, &dialog, [&dialog]() {dialog.done(4);});
    // "Chat about this": a side chat about the questions, under them (the session untouched)
    QWidget* chatBox = new QWidget(&dialog);
    QVBoxLayout* chatLayout = new QVBoxLayout(chatBox);
    chatLayout->setContentsMargins(0, 6, 0, 0);
    QTextBrowser* chatLog = new QTextBrowser(chatBox);
    chatLog->setMinimumHeight(140);
    FieldEdit* chatInput = new FieldEdit(this, chatBox, ask.session, true, "Ask about these questions (Enter)");
    chatInput->textOnly = true;
    chatLayout->addWidget(chatLog);
    chatInput->setVisible(ask.can("chat"));
    // what the chat would fill (asked to): allowed once for these questions, then filled without asking; ignored, asked again next time
    QWidget* fillBox = new QWidget(chatBox);
    QHBoxLayout* fillLayout = new QHBoxLayout(fillBox);
    fillLayout->setContentsMargins(0, 0, 0, 0);
    QLabel* fillSaid = new QLabel(fillBox);
    fillSaid->setWordWrap(true);
    fillSaid->setStyleSheet("color: #b7791f;");
    const std::string allowKey = this->manager.config().keys.at("allow");
    const std::string denyKey = this->manager.config().keys.at("deny");
    QPushButton* fillAllow = new QPushButton(q_("Allow (" + allowKey + ")"), fillBox);
    fillAllow->setToolTip("Fill them, and let the chat fill these questions from now on without asking (never sent: you send them)");
    QPushButton* fillIgnore = new QPushButton(q_("Ignore (" + denyKey + ")"), fillBox);
    fillIgnore->setToolTip("Not filled: the chat asks again next time");
    fillLayout->addWidget(fillSaid, 1);
    fillLayout->addWidget(fillAllow);
    fillLayout->addWidget(fillIgnore);
    fillBox->hide();
    const std::function<void(bool)> fillDone = [this](const bool allow) {
        if (!this->manager.asking().current() || this->manager.asking().current()->fillSaid.empty()) return;
        const std::string done = this->manager.asking().fill(allow);
        this->message(done, false);
    };
    QObject::connect(fillAllow, &QPushButton::clicked, &dialog, [fillDone]() {fillDone(true);});
    QObject::connect(fillIgnore, &QPushButton::clicked, &dialog, [fillDone]() {fillDone(false);});
    QShortcut* fillAllowKey = new QShortcut(QKeySequence(q_(allowKey)), &dialog);
    QObject::connect(fillAllowKey, &QShortcut::activated, &dialog, [fillDone]() {fillDone(true);});
    QShortcut* fillIgnoreKey = new QShortcut(QKeySequence(q_(denyKey)), &dialog);
    QObject::connect(fillIgnoreKey, &QShortcut::activated, &dialog, [fillDone]() {fillDone(false);});
    chatLayout->addWidget(fillBox);
    chatLayout->addWidget(chatInput);
    // Alt+R: told to the session asking, in its own conversation (the tool ask of xcluster): it rewrites the questions, this window follows
    FieldEdit* tellInput = new FieldEdit(this, chatBox, ask.session, false, q_("Tell " + ask.name + ": it rewrites the questions here, your answers kept (Enter)"));
    tellInput->setVisible(ask.can("tell"));
    tellInput->telling = true;
    chatLayout->addWidget(tellInput);
    const std::string tellKept = ask.requestId + ":tell";
    tellInput->onEnter = [this, tellInput, tellKept]() {
        const std::string done = this->manager.asking().tell(tellInput->plain());
        if (done.empty()) {
            tellInput->reset();
            this->askTyped.erase(tellKept);
        } else {
            this->message(done, true);
        }
    };
    QShortcut* tellKey = new QShortcut(QKeySequence("Alt+R"), &dialog);
    QObject::connect(tellKey, &QShortcut::activated, &dialog, [chatBox, tellInput]() {
        if (!tellInput->isVisible() && chatBox->isVisible()) return; // AskUserQuestion: nothing to tell it through
        if (tellInput->isHidden()) return;
        chatBox->show();
        tellInput->setFocus();
    });
    chatBox->hide();
    layout->insertWidget(layout->count() - 1, chatBox);
    const std::string chatKept = ask.requestId + ":chat";
    chatInput->onEnter = [this, chatInput, chatKept]() {
        const std::string done = this->manager.asking().chat(chatInput->plain());
        if (done.empty()) {
            chatInput->reset();
            this->askTyped.erase(chatKept);
        } else {
            this->message(done, true);
        }
    };
    // written and not sent when the popup was put aside: back in its field, the chat open
    for (const auto &[field, key]: {std::pair<FieldEdit*, std::string>(chatInput, chatKept), std::pair<FieldEdit*, std::string>(tellInput, tellKept)}) {
        const auto found = this->askTyped.find(key);
        if (found != this->askTyped.end() && !found->second.empty()) {
            field->setPlain(q_(found->second));
            chatBox->show();
        }
        field->onEdit = [this, field = field, key = key]() {this->askTyped[key] = field->plain();};
    }
    QPushButton* help = buttons->addButton("Help", QDialogButtonBox::HelpRole);
    QObject::connect(help, &QPushButton::clicked, &dialog, [this]() {this->openDocs("question");});
    QPushButton* chatButton = buttons->addButton("Chat about this", QDialogButtonBox::ActionRole);
    QObject::connect(chatButton, &QPushButton::clicked, &dialog, [chatBox, chatInput]() {
        chatBox->setVisible(!chatBox->isVisible());
        if (chatBox->isVisible()) chatInput->setFocus();
    });
    chatButton->setToolTip("A small model, short answers; the session untouched (Alt+C)");
    chatButton->setVisible(ask.can("chat"));
    if (ask.can("tell")) {
        QPushButton* tellButton = buttons->addButton("Tell the session", QDialogButtonBox::ActionRole);
        tellButton->setToolTip(q_("Write to " + ask.name + " in its own conversation: it rewrites, adds or removes questions here; your answers kept, ⚠ adapted (Alt+R)"));
        QObject::connect(tellButton, &QPushButton::clicked, &dialog, [chatBox, tellInput]() {
            chatBox->show();
            tellInput->setFocus();
        });
    }
    QPushButton* sessionButton = buttons->addButton("Session", QDialogButtonBox::ActionRole);
    sessionButton->setToolTip("A whole session about these questions: the model of its session, tables, pictures, no length; the question waits (Alt+S)");
    QObject::connect(sessionButton, &QPushButton::clicked, &dialog, [&dialog]() {dialog.done(5);});
    QShortcut* sessionKey = new QShortcut(QKeySequence("Alt+S"), &dialog);
    QObject::connect(sessionKey, &QShortcut::activated, &dialog, [&dialog]() {dialog.done(5);});
    sessionButton->setVisible(ask.can("session"));
    sessionKey->setEnabled(ask.can("session"));
    // a free text of a popup of xcluster: who reads it (its session / the global one), changed here
    QPushButton* readerButton = nullptr;
    if (std::any_of(ask.questions.begin(), ask.questions.end(), [](const cluster::Json& q) {return cluster::ask_interpreted(q);})) {
        readerButton = buttons->addButton(QString(), QDialogButtonBox::ActionRole);
        readerButton->setToolTip("Who reads a free text typed on Other: it gives back values only, you check them and answer");
        QObject::connect(readerButton, &QPushButton::clicked, &dialog, [this]() {this->manager.asking().reader();});
    }
    QPushButton* globalButton = nullptr;
    if (ask.can("global")) { // the whole set answered by the global session: the dialog stays, its turn shown live, closed once it answered
        globalButton = buttons->addButton("Global answers", QDialogButtonBox::ActionRole);
        globalButton->setToolTip(ask.session == GLOBAL_ID ? "The global session chooses itself and says which"
            : "The global session answers them all for you (its work shown here live; you may still answer them)");
        QObject::connect(globalButton, &QPushButton::clicked, &dialog, [this]() {
            const std::string done = this->manager.asking().toGlobal();
            this->message(done, done != "the global session answers it" && done != "the global session chooses itself");
        });
    }
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [this, &dialog, &rows, &ask]() {
        // a popup of xcluster: a text typed on Other checked, or read by an agent first - nothing sent before
        for (std::size_t k = 0; !ask.can("chat") && k < rows.size(); ++k) {
            if (!rows[k].other->isChecked()) continue;
            const std::string why = this->manager.asking().vet(k, rows[k].text->plain());
            if (why.empty()) continue;
            this->message(why, true);
            return;
        }
        dialog.accept();
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    // the session at the questions (the global answering them, the one asking rewriting them): its turn live - its step, time, tokens, tools
    QLabel* workLabel = new QLabel(&dialog);
    workLabel->setTextFormat(Qt::RichText);
    workLabel->setWordWrap(true);
    workLabel->hide();
    layout->addWidget(workLabel);
    // the request under way (chat, told, free text read, given to the global) cancelled: its button, the interrupt key; what was typed back in
    // its field, the questions and the answers untouched
    const std::string cancelKey = this->manager.config().keys.at("interrupt");
    QPushButton* cancelButton = new QPushButton(q_("✕ Cancel request (" + cancelKey + ")"), &dialog);
    cancelButton->setToolTip("Cancel what is under way: the questions as they were (no session turn stopped)");
    cancelButton->setAutoDefault(false);
    cancelButton->hide();
    layout->addWidget(cancelButton, 0, Qt::AlignLeft);
    const std::function<void(void)> stop = [this, chatBox, chatInput, tellInput]() {
        const std::optional<cluster::Ask> running = this->manager.asking().current();
        if (!running || cluster::ask_cancellable(*running).empty()) return;
        const cluster::Json done = this->manager.asking().cancel();
        const std::string which = done.value("what", std::string());
        this->message(done.value("done", std::string()), which.empty());
        std::string text = done.value("text", std::string());
        if (text.empty() || (which != "chat" && which != "tell")) return; // a free text read: still in its field
        FieldEdit* field = which == "chat" ? chatInput : tellInput;
        if (const std::string typed = field->plain(); !typed.empty()) text += "\n" + typed; // what was typed meanwhile, after it
        chatBox->show();
        field->setPlain(q_(text));
        field->setFocus();
    };
    QObject::connect(cancelButton, &QPushButton::clicked, &dialog, [stop]() {stop();});
    QShortcut* cancelShortcut = new QShortcut(QKeySequence(q_(cancelKey)), &dialog);
    QObject::connect(cancelShortcut, &QShortcut::activated, &dialog, [stop]() {stop();});
    chatInput->onStop = stop;
    tellInput->onStop = stop;
    for (const Row& row: rows)
        row.text->onStop = stop;
    layout->addWidget(buttons);
    // the shared model -> the boxes (the voice); answered or declined elsewhere: closed
    std::uint64_t seen = 0;
    bool wasReading = false;
    QTimer timer(&dialog);
    QObject::connect(&timer, &QTimer::timeout, &dialog, [&]() {
        cluster::Asking& model = this->manager.asking();
        (void)model.check();
        const std::optional<cluster::Ask> now = model.current();
        if (!now || now->requestId != ask.requestId) {
            dialog.done(2);
            return;
        }
        if (now->questions != ask.questions) { // rewritten by the session (Alt+R): opened again with them, the answers carried
            dialog.done(6);
            return;
        }
        static const std::vector<std::string> spinner = {"·", "✢", "✳", "✶", "✻", "✽", "✻", "✶", "✳", "✢"};
        const std::vector<std::string> work = cluster::ask_work(*now);
        QString working;
        for (std::size_t k = 0; k < work.size(); ++k)
            working += QString(k > 0 ? "<br>" : "") + (k == 0 ? "<b style=\"color:#2f9e44\">⟲ " : k == 1 ? "<span>" + q_(spinner[static_cast<std::size_t>(cluster::now_ms() / 200)
                % spinner.size()]) + " " : "<span style=\"color:gray\">&nbsp;&nbsp;&nbsp;") + q_(work[k]).toHtmlEscaped() + (k == 0 ? "</b>" : "</span>");
        if (workLabel->text() != working) workLabel->setText(working);
        workLabel->setVisible(!work.empty());
        cancelButton->setVisible(!cluster::ask_cancellable(*now).empty());
        if (globalButton) globalButton->setEnabled(!now->global);
        if (readerButton) readerButton->setText(now->byGlobal ? "Read by: global" : "Read by: session");
        if (model.version() == seen && !now->chatting) return; // its answer coming: its time goes on
        seen = model.version();
        QString log; // its chat
        for (const auto &[role, said]: now->chat)
            log += "<p><b>" + q_(role == "user" ? "you" : role == "told" ? "you → " + now->name : role == "session" ? "⟲ " + now->name : role == "xcluster" ? "·" : "✻") + "</b> "
                + q_(said).toHtmlEscaped().replace("\n", "<br>") + "</p>";
        if (now->chatting) log += "<p>✻ " + q_(cluster::chat_thinking(*now)).toHtmlEscaped() + "</p>";
        if (!now->chat.empty()) chatBox->show();
        if (chatLog->toHtml() != log) {
            chatLog->setHtml(log);
            chatLog->moveCursor(QTextCursor::End);
        }
        fillSaid->setText(q_("⚠ the chat would fill: " + now->fillSaid + " (never sent: you send them)"));
        fillBox->setVisible(!now->fillSaid.empty());
        if (!now->fillSaid.empty()) chatBox->show();
        syncing = true;
        for (std::size_t k = 0; k < rows.size(); ++k) { // every question: one filled by the chat shows its answer too
            const std::string question = rows[k].question.value("question", std::string());
            const std::string recorded = now->answers.value(question, std::string());
            const int count = static_cast<int>(rows[k].options.size());
            for (int i = 0; i < count; ++i) {
                const std::string label = rows[k].question["options"][static_cast<std::size_t>(i)].value("label", std::string());
                const bool multi = rows[k].question.value("multiSelect", false);
                if (multi && k == now->index) {
                    rows[k].options[static_cast<std::size_t>(i)]->setChecked(now->picked.contains(i));
                } else if (multi || k != now->index) { // another question: its recorded answer
                    if (!recorded.empty()) rows[k].options[static_cast<std::size_t>(i)]->setChecked(multi ? recorded == label || recorded.find(label + ", ") != std::string::npos || recorded.ends_with(", " + label) : recorded == label);
                } else if (now->cursor == i && (now->index != lastIndex || now->cursor != lastCursor)) { // moved by the voice
                    rows[k].options[static_cast<std::size_t>(i)]->setChecked(true);
                }
            }
            if (k != now->index && !rows[k].question.value("multiSelect", false) && !recorded.empty() && !rows[k].text->hasFocus()) { // its answer typed (the chat filled its Other)
                bool label = false;
                for (int i = 0; i < count; ++i)
                    label = label || rows[k].question["options"][static_cast<std::size_t>(i)].value("label", std::string()) == recorded;
                if (!label && rows[k].text->plain() != recorded) {
                    rows[k].other->setChecked(true);
                    rows[k].text->setPlain(q_(recorded));
                }
            }
            const auto noted = now->notes.find(k); // its notes, from any interface
            for (std::size_t i = 0; i < rows[k].notes.size(); ++i) {
                const auto note = noted == now->notes.end() ? std::map<int, std::string>::const_iterator() : noted->second.find(static_cast<int>(i));
                const QString text = noted != now->notes.end() && note != noted->second.end() ? q_(note->second) : QString();
                if (rows[k].notes[i]->property("note").toString() == text) continue;
                rows[k].notes[i]->setProperty("note", text);
                rows[k].notes[i]->setText(breakable_("✎ " + paths_html_(text.toStdString(), this->askCwd)));
                rows[k].notes[i]->setVisible(!text.isEmpty());
            }
            if (k == now->index) {
                if (now->cursor == count && (now->index != lastIndex || now->cursor != lastCursor)) rows[k].other->setChecked(true);
                // never over what is being written here, nor wiped: its text only when another way gave one (the voice, the page)
                if (!rows[k].text->hasFocus() && !now->other.empty() && rows[k].text->plain() != now->other) rows[k].text->setPlain(q_(now->other));
            }
        }
        if (askTabs && now->index != lastIndex && !now->menu) askTabs->setCurrentIndex(static_cast<int>(cluster::ask_category(categories, now->index)));
        if (wasReading && now->reading.empty()) // the values its reader gave: every question shows its own, to check before answering
            for (Row& row: rows) {
                const std::string recorded = now->answers.value(row.question.value("question", std::string()), std::string());
                if (recorded.empty()) continue;
                bool label = false;
                for (std::size_t i = 0; i < row.options.size(); ++i) {
                    const bool same = row.question["options"][i].value("label", std::string()) == recorded;
                    if (same) row.options[i]->setChecked(true);
                    label = label || same;
                }
                if (label) continue;
                row.other->setChecked(true);
                row.text->setPlain(q_(recorded));
            }
        wasReading = !now->reading.empty();
        lastIndex = now->index;
        lastCursor = now->cursor;
        syncing = false;
    });
    QTimer marks(&dialog); // the marks of the askTabs, as the boxes are ticked and typed
    QObject::connect(&marks, &QTimer::timeout, &dialog, [&tabMarks]() {tabMarks();});
    if (askTabs) marks.start(300);
    timer.start(200);
    int result = 0;
    cluster::Json answers = cluster::Json::object();
    bool quitting = false;
    this->askDialog = &dialog;
    for (;;) {
        result = askRun(dialog, quitting);
        if (result != QDialog::Accepted) break;
        answers = cluster::Json::object();
        for (const Row& row: rows) {
            std::string value;
            const cluster::Json options = cluster::json_field(row.question, "options", cluster::Json::array());
            for (std::size_t i = 0; i < row.options.size(); ++i)
                if (row.options[i]->isChecked()) value += (value.empty() ? "" : ", ") + options[i].value("label", std::string());
            const std::string typed = cluster::trim(row.text->plain());
            if (row.other->isChecked() && !typed.empty()) value += (value.empty() ? "" : ", ") + typed;
            answers[row.question.value("question", std::string())] = value;
        }
        if (const std::optional<cluster::Ask> noted = this->manager.asking().current(); noted && noted->requestId == ask.requestId)
            answers = cluster::answers_noted(*noted, answers); // each option chosen with its note
        if (rows.size() < 2) break;
        // like Claude Code: every answer reviewed, Submit / Back (to the questions) / Cancel; by category, the ones left told first
        QString summary;
        std::string left;
        for (const cluster::AskCategory& category: categories) {
            std::size_t done = 0;
            for (std::size_t i = category.from; i < category.to && i < rows.size(); ++i)
                if (!cluster::trim(answers.value(rows[i].question.value("question", std::string()), std::string())).empty()) ++done;
            if (done < category.to - category.from)
                left += (left.empty() ? "" : ", ") + category.name + (done == 0 ? " (empty)" : " (" + std::to_string(done) + "/" + std::to_string(category.to - category.from) + ")");
        }
        if (!left.empty())
            summary += "<p style=\"color:#b7791f\">" + q_("⚠ questions left in " + left + ": told to " + ask.name + " as not answered").toHtmlEscaped() + "</p>";
        for (std::size_t r = 0; r < rows.size(); ++r) {
            const Row& row = rows[r];
            for (const cluster::AskCategory& category: categories)
                if (category.from == r) summary += "<h3>" + q_(category.name).toHtmlEscaped() + "</h3>";
            const std::string answer = answers.value(row.question.value("question", std::string()), std::string());
            summary += "<p>" + q_(row.question.value("question", std::string())).toHtmlEscaped() + "<br><b>→ "
                + (answer.empty() ? QString("(no answer)") : q_(answer).toHtmlEscaped()) + "</b></p>";
        }
        // the answers in a pane of 3/5 of the screen at most (scrolled: the wheel, the arrows), the buttons always in sight
        QDialog review(this);
        review.setWindowTitle(q_(ask.name + " asks · review your answers"));
        QVBoxLayout* reviewLayout = new QVBoxLayout(&review);
        QLabel* answered = new QLabel(summary);
        answered->setTextFormat(Qt::RichText);
        answered->setWordWrap(true);
        answered->setTextInteractionFlags(Qt::TextSelectableByMouse);
        QScrollArea* pane = new QScrollArea;
        pane->setWidget(answered);
        pane->setWidgetResizable(true);
        pane->setFrameShape(QFrame::NoFrame);
        pane->setMinimumWidth(520);
        const int most = this->screen() ? this->screen()->availableGeometry().height() * 3 / 5 : 600;
        pane->setMinimumHeight(std::min(most, answered->heightForWidth(500) + 8));
        pane->setMaximumHeight(most);
        reviewLayout->addWidget(pane);
        reviewLayout->addWidget(new QLabel(left.empty() ? "<b>Ready to submit your answers?</b>" : "<b>Submit with questions left?</b>"));
        QDialogButtonBox* choices = new QDialogButtonBox;
        QPushButton* submit = choices->addButton("Submit", QDialogButtonBox::AcceptRole);
        QPushButton* back = choices->addButton("Back", QDialogButtonBox::RejectRole);
        QPushButton* cancel = choices->addButton("Cancel", QDialogButtonBox::DestructiveRole);
        QObject::connect(submit, &QPushButton::clicked, &review, [&review]() {review.done(1);});
        QObject::connect(back, &QPushButton::clicked, &review, [&review]() {review.done(2);});
        QObject::connect(cancel, &QPushButton::clicked, &review, [&review]() {review.done(3);});
        reviewLayout->addWidget(choices);
        submit->setDefault(true);
        const int chosen = review.exec(); // Esc: back, like the button
        if (chosen == 2 || chosen == QDialog::Rejected) continue;
        if (chosen == 3) result = QDialog::Rejected;
        break;
    }
    timer.stop();
    this->askDialog = nullptr;
    if (quitting) return; // the application quits: the question waits (asked again at the next start)
    if (result == 4) { // Later: it goes to the pending list, its session goes on (the question key or the bar to answer it)
        this->askLater = ask.requestId;
        this->askLaterOn = this->active;
        this->asked.erase(ask.requestId);
        try {
            this->message(ask.name + ": " + this->manager.askLater(ask.session, ask.requestId) + " (" + this->questionKey() + " or the bar)", false);
        } catch (const utils::exception::IException& e) {
            this->message(e.info(), true);
        }
        return;
    }
    if (result == 2) {
        this->message("question answered", false);
        return;
    }
    if (result == 6) { // rewritten by the session: opened again with its new questions at the next look
        this->asked.erase(ask.requestId);
        this->message(ask.name + " rewrote its questions", false);
        return;
    }
    if (result == 5) { // a whole session about it, shown; the question waits like Later (back once that session is left)
        std::string id;
        const std::string done = this->manager.asking().sessionAbout(id);
        this->message(done, id.empty());
        this->asked.erase(ask.requestId);
        if (id.empty()) return; // not opened: the question shown again
        this->askLater = ask.requestId;
        this->active = id;
        this->askLaterOn = id;
        this->refresh(true);
        return;
    }
    if (result != QDialog::Accepted) {
        this->manager.asking().decline();
        this->message("question declined", false);
        return;
    }
    try {
        this->manager.answerQuestions(ask.session, ask.requestId, answers);
        this->message("answered", false);
    } catch (const utils::exception::IException& e) {
        this->message(e.info(), true); // answered elsewhere meanwhile (MCP...)
    }
}
