/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Settings.cpp

File Description:
##  Window front-end: the settings
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

void cluster::gui_ui::Window::settings(const std::string& focus, const bool search)
{
    // Every option of config.toml, one tab per section; saved in the file (comments kept), reloaded live; focus: the
    // one shown (section.key), search: its field first
    QDialog dialog(this);
    dialog.setWindowTitle(q_(cluster::display_name() + " setup"));
    dialog.resize(860, 620);
    dialog.setPalette(QApplication::palette());
    dialog.setStyleSheet(this->styleSheet());
    QVBoxLayout* layout = new QVBoxLayout(&dialog);
    QTabWidget* sections = new QTabWidget(&dialog);
    const cluster::Config& config = this->manager.config();
    std::vector<std::pair<cluster::Setting, std::function<std::string()>>> fields; // <setting, value of its widget>
    std::map<std::string, std::string> opened;     // section.key -> its value as the page showed it at its opening (or at its last save)
    const std::function<bool(const cluster::Setting&, const std::string&)> changed = [&opened](const cluster::Setting& setting, const std::string& value) {
        const auto it = opened.find(setting.section + "." + setting.key);
        return it != opened.end() && it->second != value;
    };
    this->manager.refreshAccounts();
    const std::vector<cluster::SettingsPage> pages = cluster::settings_pages(config);
    std::vector<std::vector<std::pair<QLabel*, QWidget*>>> placed(pages.size()); // per page, per setting: its label, its widget
    std::vector<QScrollArea*> scrolls;
    std::vector<std::function<void()>> marks; // the dangerous marks, followed while the values change
    // the Services tab: its cards filled from services() (read by the worker while the tab is shown)
    struct ServicesView {
        std::vector<std::function<void(const cluster::Json&)>> fills;
        std::int64_t at = 0;            // ms of its last read (0: read again)
        std::uint64_t seen = 0;         // the version of the core it was read at
        bool reading = false;
        bool alive = true;              // the dialog still open
        QWidget* page = nullptr;        // its tab
        QWidget* profiles = nullptr;    // the Profiles tab (the same cards)
    };
    const std::shared_ptr<ServicesView> svc = std::make_shared<ServicesView>();
    std::function<void(const std::string&)> jump; // Settings > Overview: a setting shown on its own page (set once showAt is made)

    for (const cluster::SettingsPage& page: pages) {
        QWidget* tab = new QWidget(sections);
        QFormLayout* form = new QFormLayout(tab);
        for (const cluster::Setting& setting: page.settings) {
            const std::string current = setting.value(config);
            const QString tip = q_(setting.description + (setting.restart ? "\n(applied at the next start)" : ""));
            QWidget* widget = nullptr;
            QLabel* info = nullptr;     // a choice of engine: what it handles, its limits, its links
            std::function<std::string()> read;
            if (setting.kind == cluster::SettingKind::Bool) {
                QCheckBox* box = new QCheckBox(tab);
                box->setChecked(current == "true");
                read = [box]() {return box->isChecked() ? std::string("true") : std::string("false");};
                widget = box;
            } else if (setting.kind == cluster::SettingKind::Choice) {
                QComboBox* box = new QComboBox(tab);
                for (const std::string& choice: setting.choices)
                    box->addItem(choice.empty() ? QString("(agent default)") : q_(choice), q_(choice));
                box->setCurrentIndex(std::max(0, box->findData(q_(current))));
                read = [box]() {return box->currentData().toString().toStdString();};
                widget = box;
                if (setting.choiceHelp) {
                    for (int i = 0; i < box->count(); ++i)
                        box->setItemData(i, q_(setting.choiceHelp(box->itemData(i).toString().toStdString())), Qt::ToolTipRole);
                    info = new QLabel(tab);
                    info->setWordWrap(true);
                    info->setOpenExternalLinks(true);
                    info->setTextInteractionFlags(Qt::TextBrowserInteraction);
                    const std::function<std::string(const std::string&)> help = setting.choiceHelp;
                    const std::function<void()> show = [info, box, help]() {info->setText(engine_html_(help(box->currentData().toString().toStdString())));};
                    show();
                    QObject::connect(box, &QComboBox::currentIndexChanged, info, show);
                }
            } else if (setting.kind == cluster::SettingKind::Int) {
                QSpinBox* box = new QSpinBox(tab);
                box->setRange(0, 1000000);
                box->setValue(QString::fromStdString(current).toInt());
                read = [box]() {return std::to_string(box->value());};
                widget = box;
            } else if (setting.kind == cluster::SettingKind::Float) {
                QDoubleSpinBox* box = new QDoubleSpinBox(tab);
                box->setRange(0, 1000000);
                box->setDecimals(2);
                box->setValue(QString::fromStdString(current).toDouble());
                read = [box]() {return QString::number(box->value()).toStdString();};
                widget = box;
            } else if (setting.kind == cluster::SettingKind::Action && (page.section == "services" || page.section == "profiles")) {
                // a sub service: its card (its state, its lines, its buttons)
                const std::string name = setting.key.substr(4);
                QFrame* card = new QFrame(tab);
                card->setObjectName("svcCard");
                card->setStyleSheet("QFrame#svcCard{border:1px solid " + q_(this->theme().border) + ";border-radius:8px;}");
                QVBoxLayout* inside = new QVBoxLayout(card);
                QLabel* state = new QLabel(card);
                state->setTextFormat(Qt::RichText);
                state->setWordWrap(true);
                state->setTextInteractionFlags(Qt::TextSelectableByMouse);
                inside->addWidget(state);
                QHBoxLayout* row = new QHBoxLayout();
                std::vector<QPushButton*> buttons;
                for (int b = 0; b < 6; ++b) {
                    QPushButton* button = new QPushButton(card);
                    button->hide();
                    row->addWidget(button);
                    buttons.push_back(button);
                    QObject::connect(button, &QPushButton::clicked, &dialog, [this, button, name, svc, &dialog]() {
                        std::string action = button->property("action").toString().toStdString();
                        const std::string label = button->text().toStdString();
                        if (cluster::service_asks(action)) { // a text first (a profile's name)
                            bool ok = false;
                            const QString text = QInputDialog::getText(&dialog, q_(label), q_(cluster::service_ask_question(action)), QLineEdit::Normal, QString(), &ok);
                            if (!ok || text.trimmed().isEmpty()) return;
                            action = cluster::service_ask_action(action) + ":" + text.trimmed().toStdString();
                        }
                        if (cluster::service_risky(name, action)
                            && QMessageBox::question(&dialog, q_(label), q_(label + " (" + name + ")?")) != QMessageBox::Yes) return;
                        button->setEnabled(false);
                        this->worker.push([this, name, action, button, svc]() { // its progress / failure popups
                            std::string done;
                            bool failed = false;
                            try {
                                done = cluster::service_act(this->manager, name, action);
                            } catch (const utils::exception::IException& e) {
                                done = std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info());
                                failed = true;
                            }
                            const bool rows = !failed && (name == "profiles" || name.starts_with("profile:"))
                                && !action.starts_with("note") && action != "apply" && action != "save_over" && action != "undo";
                            QMetaObject::invokeMethod(this, [this, done, failed, button, svc, rows]() {
                                this->message(done, failed);
                                if (!svc->alive) return;
                                if (rows) { // a profile added, renamed, gone: the settings opened again on this tab (its rows)
                                    if (QDialog* open = qobject_cast<QDialog*>(button->window())) open->reject();
                                    QTimer::singleShot(0, this, [this]() {this->settings();});
                                    return;
                                }
                                button->setEnabled(true);
                                svc->at = 0; // read again
                            }, Qt::QueuedConnection);
                        });
                    });
                }
                row->addStretch(1);
                inside->addLayout(row);
                const cluster::Style st = this->theme();
                svc->fills.push_back([card, state, buttons, name, st](const cluster::Json& all) {
                    QString html = "<b>" + esc_(cluster::service_summary(name, all)) + "</b>";
                    for (const cluster::ServiceLine& l: cluster::service_lines(name, all)) {
                        const std::string color = l.kind == "error" ? st.error : l.kind == "ok" ? st.ok : l.kind == "warn" ? st.warn : l.kind == "heard" ? st.accent
                            : l.kind == "text" ? st.text : st.muted;
                        html += "<br>" + (l.kind == "log" ? "<span style=\"color:" + q_(color) + ";font-family:monospace;font-size:9pt\">" + esc_(l.text) + "</span>"
                            : span_(color, esc_(l.text)));
                    }
                    state->setText(html);
                    state->setMinimumHeight(state->heightForWidth(std::max(320, state->width()))); // its lines all shown (wrapped rich text)
                    card->setMinimumHeight(card->layout()->totalMinimumSize().height()); // the card around them (its buttons under them)
                    card->updateGeometry();
                    const std::vector<std::pair<std::string, std::string>> list = cluster::service_buttons(name, all);
                    for (std::size_t b = 0; b < buttons.size(); ++b) {
                        buttons[b]->setVisible(b < list.size());
                        if (b >= list.size()) continue;
                        buttons[b]->setText(q_(list[b].first));
                        buttons[b]->setProperty("action", q_(list[b].second));
                    }
                });
                svc->fills.back()(cluster::Json()); // "reading…"
                read = [current]() {return current;}; // not an option: never a change
                widget = card;
            } else if (setting.kind == cluster::SettingKind::Action && (setting.key == "ov_summary" || setting.key == "cm_summary")) {
                // at a glance (task 11): the key numbers as tiles - a number big, its word under it, warn when a change / a failure is told
                const cluster::Style st = this->theme();
                QString html = "<table cellspacing=\"6\" cellpadding=\"6\"><tr>";
                std::vector<std::string> parts;
                for (std::size_t from = 0; from <= current.size();) {
                    const std::size_t at = std::min(current.find(" · ", from), current.size());
                    parts.push_back(current.substr(from, at - from));
                    from = at + std::string(" · ").size();
                }
                for (const std::string& part: parts) {
                    const std::size_t space = part.find(' ');
                    const std::string number = space == std::string::npos ? part : part.substr(0, space);
                    const std::string word = space == std::string::npos ? std::string() : part.substr(space + 1);
                    const bool warn = (word.find("changed") != std::string::npos || word.find("behind") != std::string::npos || word.find("failed") != std::string::npos
                        || word.find("waiting") != std::string::npos) && number != "0";
                    html += "<td style=\"border:1px solid " + q_(st.border) + ";background:" + q_(st.surface) + "\"><span style=\"font-size:15pt;font-weight:600;color:"
                        + q_(warn ? st.warn : st.text) + "\">" + esc_(number) + "</span><br>" + span_(st.muted, esc_(word)) + "</td>";
                }
                QLabel* tiles = new QLabel(html + "</tr></table>", tab);
                tiles->setTextFormat(Qt::RichText);
                tiles->setToolTip(q_(setting.description));
                read = [current]() {return current;}; // not an option: never a change
                widget = tiles;
            } else if (setting.kind == cluster::SettingKind::Action && page.section == "overview") {
                // Overview: a setting (opened on its page), a session (its view), a note (in full), Restart (the cost asked first)
                QPushButton* button = new QPushButton(q_(current), tab);
                button->setStyleSheet("text-align:left;");
                const std::string key = setting.key;
                const std::string full = setting.description;
                const std::string title = setting.label;
                QObject::connect(button, &QPushButton::clicked, [this, key, full, title, button, &jump]() {
                    if (key.starts_with("ov:")) {
                        jump(key.substr(3));
                    } else if (key.starts_with("ovs:")) {
                        this->active = key.substr(4);
                        button->window()->close();
                        this->refresh(true);
                    } else if (key.starts_with("ovn:")) {
                        QMessageBox::information(button->window(), q_(title), q_(full));
                    } else if (key == "ov_restart") {
                        try {
                            const cluster::Json plan = this->manager.restartBehind(false);
                            if (plan.value("sessions", 0) == 0) {
                                this->message(plan.value("message", std::string()), false);
                                return;
                            }
                            if (QMessageBox::question(button->window(), "Restart the sessions behind", q_(plan.value("message", std::string()) + "\n\nStart them again now?"))
                                != QMessageBox::Yes) return;
                            this->message(this->manager.restartBehind(true).value("message", std::string()), false);
                        } catch (const utils::exception::IException& e) {
                            this->message(e.info(), true);
                        }
                    }
                });
                read = [current]() {return current;}; // not an option: never a change
                widget = button;
            } else if (setting.kind == cluster::SettingKind::Action) {
                QPushButton* button = new QPushButton(q_("▶ " + current), tab);
                const std::string key = setting.key;
                QObject::connect(button, &QPushButton::clicked, [this, key, button]() {
                    if (key.starts_with("showcase_")) button->window()->close(); // the settings closed: the showcase seen where it happens
                    this->settingAction(key);
                });
                read = [current]() {return current;}; // not an option: never a change
                widget = button;
            } else {
                QLineEdit* line = new QLineEdit(q_(current), tab);
                read = [line]() {return cluster::trim(line->text().toStdString());};
                widget = line;
                if (setting.kind == cluster::SettingKind::Text || setting.kind == cluster::SettingKind::List) { // the values it takes, suggested as typed
                    QStringListModel* model = new QStringListModel(line);
                    QCompleter* completer = new QCompleter(model, line);
                    completer->setCompletionMode(QCompleter::UnfilteredPopupCompletion); // already ranked and complete values: shown as they are
                    line->setCompleter(completer);
                    QObject::connect(line, &QLineEdit::textEdited, line, [model, line, setting, &config]() {
                        QStringList values;
                        for (const std::string& value: cluster::setting_suggestions(config, setting, line->text().toStdString()))
                            values << q_(value);
                        model->setStringList(values);
                    });
                }
            }
            widget->setToolTip(tip);
            QLabel* label = new QLabel(tab);
            label->setTextFormat(Qt::RichText);
            label->setToolTip(tip);
            const cluster::Style st = this->theme();
            // ⚠: it can be dangerous; red: its value is; !: one of its keys another action has too (the keys as typed in the page)
            const std::function<void()> mark = [label, widget, setting, read, st, &fields, &config]() {
                const bool now = !cluster::setting_danger(setting, read()).empty();
                std::string twice;
                if (setting.section == "keys") {
                    std::map<std::string, std::string> keys = config.keys;
                    for (const auto &[other, value]: fields)
                        if (other.section == "keys") keys[other.key] = value();
                    keys[setting.key] = read();
                    for (const auto &[key, others]: cluster::setting_key_clashes(keys, setting.key)) {
                        std::string names;
                        for (const std::string& o: others)
                            names += (names.empty() ? "" : ", ") + o;
                        twice += (twice.empty() ? "" : " · ") + key + " is also " + names;
                    }
                    widget->setStyleSheet(twice.empty() ? QString() : "QLineEdit{color:" + q_(st.warn) + ";border:1px solid " + q_(st.warn) + ";}");
                    widget->setToolTip(twice.empty() ? q_(setting.description) : q_("! " + twice + " (only one of them works)"));
                }
                label->setText((now ? "<span style=\"color:" + q_(st.error) + ";font-weight:600\">" + esc_(setting.label) + "</span>" : esc_(setting.label))
                    + (setting.restart ? " *" : "") + (setting.danger ? " <span style=\"color:#e5b400\" title=\"can be dangerous\">⚠</span>" : "")
                    + (twice.empty() ? QString() : " <span style=\"color:" + q_(st.warn) + ";font-weight:800\">!</span>"));
                label->setToolTip(twice.empty() ? q_(setting.description) : q_("! " + twice));
            };
            mark();
            if (setting.danger || setting.section == "keys") marks.push_back(mark);
            form->addRow(label, widget);
            if (info != nullptr) form->addRow(info);
            if (const std::string greyed = setting.greyed ? setting.greyed(this->manager.config()) : std::string(); !greyed.empty()) {
                // no effect with the other settings of the moment: greyed, why under it (still editable)
                label->setStyleSheet("color:" + q_(this->theme().muted));
                QLabel* note = new QLabel(q_("(" + greyed + ")"), tab);
                note->setStyleSheet("color:" + q_(this->theme().muted) + ";font-style:italic");
                form->addRow(note);
            }
            {
                // what its value needs and is missing: red under it, its Install button
                QWidget* needRow = new QWidget(tab);
                QHBoxLayout* needLayout = new QHBoxLayout(needRow);
                needLayout->setContentsMargins(0, 0, 0, 0);
                QLabel* need = new QLabel(needRow);
                need->setWordWrap(true);
                need->setStyleSheet("color:" + q_(this->theme().error) + ";font-weight:600;");
                QPushButton* install = new QPushButton(needRow);
                needLayout->addWidget(need, 1);
                needLayout->addWidget(install);
                form->addRow(needRow);
                const cluster::Setting copy = setting;
                const std::function<std::string()> value = read;
                const std::function<void()> check = [this, needRow, need, install, copy, value]() {
                    const cluster::Requirement r = cluster::setting_requirement(this->manager, copy, value());
                    needRow->setVisible(!r.problem.empty());
                    need->setText(q_("✗ " + r.problem));
                    install->setVisible(!r.package.empty());
                    install->setText(q_("Install " + r.package));
                    install->setProperty("package", q_(r.package));
                };
                QObject::connect(install, &QPushButton::clicked, this, [this, install, check]() {
                    const std::string package = install->property("package").toString().toStdString();
                    install->setEnabled(false);
                    install->setText("installing…");
                    const std::string error = cluster::install_package(package, &this->manager); // its password window, its popup
                    install->setEnabled(true);
                    this->message(error.empty() ? package + " installed" : error, !error.empty());
                    check();
                });
                check();
                marks.push_back(check);
            }
            if (!setting.description.empty()) { // its help under it, line by line (not only on hover)
                QLabel* help = new QLabel(q_(setting.description), tab);
                help->setWordWrap(true);
                help->setStyleSheet("color:" + q_(this->theme().muted) + ";font-size:11px;margin:0 0 6px 0;");
                form->addRow(help);
            }
            fields.emplace_back(setting, read);
            placed[scrolls.size()].emplace_back(label, widget);
        }
        if (page.section == "services") { // read again by hand (Refresh: manual)
            QPushButton* again = new QPushButton("Read again", tab);
            QObject::connect(again, &QPushButton::clicked, &dialog, [svc]() {svc->at = 0;});
            form->addRow(again);
        }
        QScrollArea* scroll = new QScrollArea(sections);
        if (page.section == "services") svc->page = scroll;
        if (page.section == "profiles") svc->profiles = scroll;
        scrolls.push_back(scroll);
        scroll->setWidget(tab);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        sections->addTab(scroll, q_((cluster::settings_special(page.section) ? "◆ " : "") + page.title)); // Overview, Debug: marked, at the end
    }
    for (std::size_t p = 0; p < pages.size(); ++p)
        if (pages[p].section == "keys") // its tab marked ! (warning colour) while a key is used twice
            marks.push_back([this, sections, p, title = pages[p].title, &fields, &config]() {
                std::map<std::string, std::string> keys = config.keys;
                for (const auto &[other, value]: fields)
                    if (other.section == "keys") keys[other.key] = value();
                const bool twice = std::any_of(keys.begin(), keys.end(), [&keys](const std::pair<const std::string, std::string>& k) {
                    return !cluster::setting_key_clashes(keys, k.first).empty();
                });
                const int index = static_cast<int>(p);
                sections->setTabText(index, q_(title + (twice ? "  !" : "")));
                sections->tabBar()->setTabTextColor(index, twice ? QColor(q_(this->theme().warn)) : QColor());
            });
    QTimer* marking = new QTimer(&dialog);
    QObject::connect(marking, &QTimer::timeout, &dialog, [&marks]() {
        for (const std::function<void()>& mark: marks)
            mark();
    });
    marking->start(400);
    // the Services tab shown: read (live: when the core changes, else every 0.7 s; interval: every Delay; manual: by hand)
    QObject::connect(&dialog, &QDialog::finished, &dialog, [svc]() {svc->alive = false;});
    const std::function<std::string(const std::string&)> svcSetting = [&fields](const std::string& key) {
        for (const auto &[setting, value]: fields)
            if (setting.section == "services" && setting.key == key) return value();
        return std::string();
    };
    QTimer* reading = new QTimer(&dialog);
    QObject::connect(reading, &QTimer::timeout, &dialog, [this, svc, sections, svcSetting]() {
        if (svc->reading || (sections->currentWidget() != svc->page && sections->currentWidget() != svc->profiles) || sections->currentWidget() == nullptr) return;
        const std::string mode = svcSetting("refresh");
        const std::int64_t delay = static_cast<std::int64_t>(std::max(1, std::atoi(svcSetting("delay").c_str()))) * 1000;
        const std::int64_t now = cluster::now_ms();
        const std::uint64_t version = this->manager.version();
        if (svc->at != 0 && !(mode == "live" && ((version != svc->seen && now - svc->at >= 300) || now - svc->at >= 700))
            && !(mode == "interval" && now - svc->at >= delay)) return;
        svc->reading = true;
        svc->seen = version;
        this->worker.push([this, svc]() {
            cluster::Json got;
            try {
                got = cluster::services(this->manager);
            } catch (const utils::exception::IException& e) {
                got = {{"error", e.info()}};
            }
            QMetaObject::invokeMethod(this, [svc, got]() {
                svc->reading = false;
                svc->at = cluster::now_ms();
                if (!svc->alive) return;
                for (const std::function<void(const cluster::Json&)>& fill: svc->fills)
                    (void)fill(got);
            }, Qt::QueuedConnection);
        });
    });
    reading->start(250);
    // a setting shown: its tab, scrolled to it, its field focused, its label lit a moment
    const std::function<void(std::size_t, std::size_t)> showAt = [&sections, &scrolls, &placed, this](const std::size_t p, const std::size_t i) {
        if (p >= placed.size() || i >= placed[p].size()) return;
        sections->setCurrentIndex(static_cast<int>(p));
        const auto [label, widget] = placed[p][i];
        scrolls[p]->ensureWidgetVisible(widget, 40, 80);
        widget->setFocus();
        label->setStyleSheet("background:" + q_(this->theme().accent) + ";color:" + q_(this->theme().bg) + ";border-radius:4px;padding:1px 4px;");
        QTimer::singleShot(2500, label, [label]() {label->setStyleSheet("");});
    };
    jump = [&pages, &showAt](const std::string& where) {
        for (std::size_t p = 0; p < pages.size(); ++p)
            for (std::size_t i = 0; i < pages[p].settings.size(); ++i)
                if (pages[p].section != "overview" && pages[p].settings[i].section + "." + pages[p].settings[i].key == where) {
                    showAt(p, i);
                    return;
                }
    };
    // the search: every page, by its name (c2dmp-hsm) far before its description; each hit says where it matched
    QLineEdit* find = new QLineEdit(&dialog);
    find->setPlaceholderText("Search a setting: its name or words of its description (Ctrl+F)  ·  ↓ / Enter: open it");
    find->setClearButtonEnabled(true);
    QListWidget* hits = new QListWidget(&dialog);
    hits->setVisible(false);
    hits->setMaximumHeight(220);
    hits->setMouseTracking(true);
    hits->setStyleSheet("QListWidget::item:hover{background:" + q_(this->theme().surface) + ";}");
    std::vector<cluster::SettingHit> found;
    QObject::connect(find, &QLineEdit::textChanged, &dialog, [find, hits, &found, &pages]() {
        found = cluster::settings_search(pages, find->text().toStdString());
        hits->clear();
        for (const cluster::SettingHit& hit: found) {
            const cluster::Setting& s = pages[hit.page].settings[hit.item];
            QListWidgetItem* item = new QListWidgetItem(q_(s.label + "   · " + pages[hit.page].title + (hit.name ? "" : "   (found in its description)")), hits);
            item->setToolTip(q_(s.description));
        }
        hits->setVisible(!find->text().trimmed().isEmpty());
        if (!found.empty()) hits->setCurrentRow(0);
    });
    const std::function<void()> open = [hits, find, &found, &showAt]() {
        const int row = hits->currentRow();
        if (row < 0 || static_cast<std::size_t>(row) >= found.size()) return;
        const cluster::SettingHit hit = found[static_cast<std::size_t>(row)];
        hits->setVisible(false);
        find->clearFocus();
        showAt(hit.page, hit.item);
    };
    QObject::connect(find, &QLineEdit::returnPressed, &dialog, open);
    QObject::connect(hits, &QListWidget::itemActivated, &dialog, open);
    QObject::connect(hits, &QListWidget::itemClicked, &dialog, open);
    QShortcut* findDown = new QShortcut(QKeySequence(Qt::Key_Down), find, nullptr, nullptr, Qt::WidgetShortcut);
    QObject::connect(findDown, &QShortcut::activated, hits, [hits]() {hits->setFocus(); hits->setCurrentRow(std::min(hits->currentRow() + 1, hits->count() - 1));});
    QShortcut* findKey = new QShortcut(QKeySequence::Find, &dialog);
    QObject::connect(findKey, &QShortcut::activated, find, [find]() {find->setFocus(); find->selectAll();});
    layout->addWidget(find);
    layout->addWidget(hits);
    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [this, &fields, &dialog, changed]() {
        std::map<std::pair<std::string, std::string>, std::pair<cluster::Setting, std::string>> now;
        for (const auto &[setting, read]: fields)
            if (const std::string value = read(); changed(setting, value)) now[{setting.section, setting.key}] = {setting, value};
        if (this->confirmDangers(now, &dialog)) dialog.accept(); // back: the page stays open
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QPushButton* help = buttons->addButton("Help", QDialogButtonBox::HelpRole); // the help of this page: its docs page in the browser of the desktop
    QObject::connect(help, &QPushButton::clicked, &dialog, [this]() {this->openDocs("settings");});
    // Ctrl+S: saved, the page stays (the values written become the current ones); F10: save and close
    QShortcut* saveKey = new QShortcut(QKeySequence("Ctrl+S"), &dialog);
    QObject::connect(saveKey, &QShortcut::activated, [this, &fields, &dialog, &opened, changed]() {
        std::map<std::pair<std::string, std::string>, std::pair<cluster::Setting, std::string>> now;
        for (const auto &[setting, read]: fields) {
            const std::string value = read();
            if (changed(setting, value)) now[{setting.section, setting.key}] = {setting, value};
        }
        if (!this->confirmDangers(now, &dialog)) return; // back: nothing saved
        if (now.empty()) return;
        try {
            cluster::settings_write(this->manager.config(), now);
        } catch (const utils::exception::IException& e) {
            this->message(std::string("not saved: ") + e.info(), true);
            return;
        }
        for (const char* key: {"layout", "style", "vim", "group_by_category"})
            if (now.contains({"ui", key})) this->manager.setUi(key, now.at({"ui", key}).second);
        (void)this->manager.config().reload();
        for (const auto &[key, change]: now)
            opened[key.first + "." + key.second] = change.second;
        dialog.setWindowTitle(q_(cluster::display_name() + " setup - " + std::to_string(now.size()) + " setting(s) saved"));
    });
    QShortcut* closeKey = new QShortcut(QKeySequence(Qt::Key_F10), &dialog);
    QObject::connect(closeKey, &QShortcut::activated, buttons, &QDialogButtonBox::accepted);
    layout->addWidget(sections, 1);
    layout->addWidget(new QLabel("* applied at the next start · hover an option for its help · Ctrl+S save · F10 save & close · Esc close (asks to save the changes)", &dialog));
    layout->addWidget(buttons);
    // Debug: XCLUSTER_SCREENSHOT also saves this page (<file>-settings.png), then closes it
    const char* screenshot = std::getenv("XCLUSTER_SCREENSHOT");
    if (screenshot && *screenshot) {
        const QString path = QString(screenshot).replace(".png", "-settings.png");
        if (const char* tab = std::getenv("XCLUSTER_SCREENSHOT_TAB"); tab && *tab) // that tab shown (its title)
            for (int i = 0; i < sections->count(); ++i)
                if (sections->tabText(i) == QString(tab)) sections->setCurrentIndex(i);
        QTimer::singleShot(1200, &dialog, [&dialog, path]() {
            dialog.grab().save(path);
            dialog.reject();
        });
    }
    if (!focus.empty())
        for (std::size_t p = 0; p < pages.size(); ++p)
            for (std::size_t i = 0; i < pages[p].settings.size(); ++i)
                if (pages[p].settings[i].section + "." + pages[p].settings[i].key == focus)
                    QTimer::singleShot(0, &dialog, [showAt, p, i]() {showAt(p, i);});
    if (search) QTimer::singleShot(0, find, [find]() {find->setFocus();});
    if (focus.empty() && !std::getenv("XCLUSTER_SCREENSHOT_TAB") && this->settingsTab >= 0 && this->settingsTab < sections->count()) sections->setCurrentIndex(this->settingsTab); // where it was left
    for (const auto &[setting, read]: fields)
        opened[setting.section + "." + setting.key] = read();
    for (const std::function<void()>& mark: marks)
        mark();
    const bool accepted = dialog.exec() == QDialog::Accepted;
    this->settingsTab = sections->currentIndex(); // closed, saved or not: reopened on this tab

    std::map<std::pair<std::string, std::string>, std::pair<cluster::Setting, std::string>> changes;
    for (const auto &[setting, read]: fields) {
        const std::string value = read();
        if (changed(setting, value)) changes[{setting.section, setting.key}] = {setting, value};
    }
    if (changes.empty()) return;
    if (!accepted && !this->confirmDangers(changes, this)) { // closed: its dangerous ones asked now
        this->message("not saved", false);
        return;
    }
    // closed (Esc / Cancel) with changes: asked, no = dropped
    if (!accepted && ((screenshot && *screenshot)
        || QMessageBox::question(this, q_(cluster::display_name() + " setup"), q_("Save the " + std::to_string(changes.size()) + " change(s)?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) != QMessageBox::Yes))
        return;
    try {
        cluster::settings_write(config, changes);
    } catch (const utils::exception::IException& e) {
        this->message(std::string("not saved: ") + e.info(), true);
        return;
    }
    for (const char* key: {"layout", "style", "vim", "group_by_category"})
        if (changes.contains({"ui", key})) this->manager.setUi(key, changes.at({"ui", key}).second);
    (void)this->manager.config().reload();
    this->bindKeys();
    this->signature.clear();
    this->message(std::to_string(changes.size()) + " setting(s) saved", false);
}

void cluster::gui_ui::Window::settingAction(const std::string& key)
{
    // an action of the settings: the map of this computer, the system prompt of the global session or of the
    // sub-sessions (edited here), the showcase of the Debug page (in a thread: the window never frozen)
    if (key.starts_with("plugsrc_")) { // a source of Settings > Plugins: its page in the Plugins browser (or its field to add one)
        const std::string open = key == "plugsrc_add" ? std::string("+add") : key.substr(8);
        QTimer::singleShot(0, this, [this, open]() {this->pluginsDialog(open);});
        return;
    }
    if (key == "code_mode_profile" || key == "cm_internal") { // Settings > MCP / Code mode: the profile of the code mode (a popup)
        this->run({"code_mode", "", "", "", false}, "");
        return;
    }
    if (key.starts_with("cm_") || key.starts_with("sk_")) { // Settings > Code mode / Plugins: the stats of a server, a profile, a skill in full
        for (const cluster::SettingsPage& page: cluster::settings_pages(this->manager.config()))
            for (const cluster::Setting& s: page.settings)
                if ((s.section == "code_mode" || s.section == "plugins") && s.key == key) QMessageBox::information(nullptr, q_(s.label), q_(s.value(this->manager.config()) + "\n\n" + s.description));
        return;
    }
    if (key.starts_with("account_")) {
        // a provider: its key asked (without echo) and stored, removed, or its login run
        const bool remove = key.starts_with("account_rm_");
        const std::string name = key.substr(remove ? 11 : 8);
        const std::optional<cluster::Provider> provider = this->manager.auth().find(name);
        if (!provider) return;
        if (remove) this->run({"auth_logout:" + name, "", "", "", false}, "");
        else if (provider->auth == cluster::AuthKind::Key) this->choose({"auth_key:" + name, "Provider " + name + ": store the API key", "API key", "", false});
        else this->run({"auth_login:" + name, "", "", "", false}, "");
        return;
    }
    if (key.starts_with("sound_")) { // the soundboard of the Debug page: at once, the settings stay open
        try {
            this->message(this->manager.playSound(key.substr(6)), false);
        } catch (const utils::exception::IException& e) {
            this->message(e.info(), true);
        }
        return;
    }
    if (key.starts_with("showcase_")) {
        cluster::guarded([this, what = key.substr(9)]() {
            std::string done;
            bool error = false;
            try {
                done = cluster::showcase(this->manager, what, "window");
            } catch (const utils::exception::IException& e) {
                done = e.info();
                error = true;
            }
            QMetaObject::invokeMethod(this, [this, done, error]() {this->message(done, error);}, Qt::QueuedConnection);
        }).detach();
        return;
    }
    if (key == "machine_sync") {
        this->askMachine(0);
        return;
    }
    if (key != "edit_prompt" && key != "edit_sessions_prompt" && key != "edit_vocabulary" && key != "edit_words") return;
    const bool global = key == "edit_prompt";
    const bool vocabulary = key == "edit_vocabulary" || key == "edit_words"; // a list of the voice: no restart
    const cluster::Config& config = this->manager.config();
    const std::filesystem::path path = cluster::expand_home(global ? config.globalPrompt : key == "edit_words" ? cluster::voice_words_path(config.voice.words).string() : vocabulary ? cluster::vocabulary_path(config.voice.vocabulary).string() : config.sessionsPrompt);
    std::ifstream in(path);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    bool ok = false;
    const QString edited = QInputDialog::getMultiLineText(this, global ? "System prompt of the global session" : vocabulary ? "Vocabulary of the voice"
        : "System prompt of the sub-sessions", q_(cluster::short_path(path.string()) + (vocabulary ? " (name = how it is heard, ...)" : " (empty: none)")), q_(text), &ok);
    if (!ok || edited.toStdString() == text) return;
    std::ofstream(path) << edited.toStdString();
    if (vocabulary) {
        this->message("vocabulary saved: used from the next sentence heard", false);
        return;
    }
    if (!global) {
        this->message("system prompt of the sub-sessions saved: taken by each one at its next start (/clear, /model...)", false);
        return;
    }
    try {
        this->manager.restartGlobal();
        this->message("system prompt saved: the global session started again (same conversation)", false);
    } catch (const utils::exception::IException& e) {
        this->message(std::string("system prompt saved, the global session not restarted: ") + e.info(), true);
    }
}
