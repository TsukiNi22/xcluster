/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file PromptEdit.cpp

File Description:
##  Window front-end: the prompt (completion, attachments, pastes, keys, vim)
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"
#include <QPaintEvent>
#include <QPainter>

cluster::PromptMode cluster::gui_ui::PromptEdit::modeOf(const std::string& text)
{
    if (this->window->input != this) return {};
    if (text.starts_with("/")) {
        // read again for another session at once, for a change every 2 s at most (a turn changes all the time: never at each keystroke)
        const std::pair<std::string, std::uint64_t> key{this->window->active, this->window->manager.version()};
        if (key.first != this->commandsKey.first || (key.second != this->commandsKey.second && cluster::now_ms() - this->commandsAt >= 2000)) {
            this->commandsKey = key;
            this->commandsAt = cluster::now_ms();
            this->commands = cluster::prompt_commands(this->window->manager, key.first);
        }
    }
    return cluster::prompt_mode(text, this->commands);
}

void cluster::gui_ui::PromptEdit::paintEvent(QPaintEvent* event)
{
    QPlainTextEdit::paintEvent(event);
    if (this->document()->blockCount() != 1 || !this->text().startsWith('/')) return;
    const std::string hint = this->modeOf(this->text().toStdString()).hint;
    if (hint.empty()) return;
    QTextCursor end(this->document());
    end.movePosition(QTextCursor::End);
    const QRect at = this->cursorRect(end);
    const int from = at.right() + this->fontMetrics().horizontalAdvance(' ');
    const QRect room(from, at.top(), this->viewport()->width() - from, at.height());
    if (room.width() <= 0) return;
    QPainter painter(this->viewport());
    painter.setPen(QColor(q_(this->window->theme().muted)));
    painter.setFont(this->font());
    painter.drawText(room, Qt::AlignLeft | Qt::AlignVCenter, this->fontMetrics().elidedText(q_(hint), Qt::ElideRight, room.width()));
}

void cluster::gui_ui::PromptEdit::setSelection(const int start, const int length)
{
    QTextCursor cursor = this->textCursor();
    cursor.setPosition(start);
    cursor.setPosition(start + length, QTextCursor::KeepAnchor);
    this->setTextCursor(cursor);
}

void cluster::gui_ui::AtomHighlighter::highlightBlock(const QString& text)
{
    QTextCharFormat format;
    format.setFontWeight(QFont::Bold);
    format.setForeground(this->_edit->palette().color(QPalette::Highlight));
    QColor back = this->_edit->palette().color(QPalette::Highlight);
    back.setAlpha(45);
    format.setBackground(back);
    for (const std::size_t i: this->_edit->completion.promptAtoms()) { // the ones of this prompt: the label of an earlier one is a plain text now
        const QString label = QString::fromStdString(this->_edit->completion.atom(i).label);
        for (int at = text.indexOf(label); at >= 0; at = text.indexOf(label, at + 1))
            this->setFormat(at, static_cast<int>(label.size()), format);
    }
    // @files, ::sessions and the /commands / skills that exist like the atoms, #labels in green, `code` in orange; a first /word that does not exist in red
    const std::string line = text.toStdString();
    for (const cluster::PromptMark& mark: cluster::prompt_marks(line, this->_edit->knownSlash())) {
        const bool unknown = mark.kind == cluster::MarkKind::Unknown;
        if (unknown && this->currentBlock().blockNumber() > 0) continue;
        QTextCharFormat shown = format;
        if (unknown) {
            shown.setForeground(QColor(0xef, 0x6b, 0x5b));
            shown.setBackground(Qt::transparent);
            shown.setFontUnderline(true);
        } else if (mark.kind == cluster::MarkKind::Tag) {
            shown.setForeground(QColor(0x3f, 0xa9, 0x6a));
            shown.setBackground(Qt::transparent);
        } else if (mark.kind == cluster::MarkKind::Code) {
            shown.setFontWeight(QFont::Normal);
            shown.setForeground(QColor(0xd9, 0x82, 0x2b));
        }
        const int from = static_cast<int>(QString::fromStdString(line.substr(0, mark.start)).size());
        this->setFormat(from, static_cast<int>(QString::fromStdString(line.substr(mark.start, mark.end - mark.start)).size()), shown);
    }
    // the /command of the mode, in its colour (never "unknown" while it is written)
    if (this->currentBlock().blockNumber() > 0) return;
    const cluster::PromptMode mode = this->_edit->modeOf(line);
    if (mode.name == 0) return;
    const cluster::Style& st = this->_edit->window->theme();
    QTextCharFormat command;
    command.setFontWeight(QFont::Bold);
    command.setForeground(QColor(q_(mode.ink == cluster::PromptInk::Warn ? st.warn : mode.ink == cluster::PromptInk::Ok ? st.ok : st.accent)));
    this->setFormat(0, static_cast<int>(QString::fromStdString(line.substr(0, mode.name)).size()), command);
}

cluster::gui_ui::PromptEdit::PromptEdit(Window* owner, QWidget* parent)
    : QPlainTextEdit(parent), window(owner)
{
    this->completion.setProvider(cluster::completion_provider(owner->manager, [this, owner]() {return this->asker.empty() ? owner->active : this->asker;}));
    this->setTabChangesFocus(false);
    this->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    new AtomHighlighter(this);
    QObject::connect(this, &QPlainTextEdit::textChanged, [this]() {
        if (this->text() != this->syncedText || this->cursorPosition() != this->syncedCursor) this->refreshCompletion();
        this->fit();
        this->refreshChips();
    });
    QObject::connect(this, &QPlainTextEdit::cursorPositionChanged, [this]() {
        // never inside a label (click, vim): to its end
        QTextCursor cursor = this->textCursor();
        const std::optional<std::pair<int, int>> inside = this->atomNear(cursor.position(), 0);
        if (inside) {
            cursor.setPosition(inside->second, cursor.hasSelection() ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
            this->setTextCursor(cursor);
            return;
        }
        if (this->text() != this->syncedText || this->cursorPosition() != this->syncedCursor) this->refreshCompletion();
        // a line kept above / below the cursor when the prompt scrolls: after the scroll of Qt (which stops at the edge line)
        QTimer::singleShot(0, this, [this]() {
            QScrollBar* bar = this->verticalScrollBar();
            const int line = this->fontMetrics().lineSpacing();
            const QRect at = this->cursorRect();
            if (at.top() < line && bar->value() > bar->minimum()) bar->setValue(bar->value() - 1);
            else if (at.bottom() > this->viewport()->height() - line && bar->value() < bar->maximum()) bar->setValue(bar->value() + 1);
        });
    });
    this->fit();
}

void cluster::gui_ui::PromptEdit::fit(void)
{
    const int lines = std::clamp(static_cast<int>(this->document()->size().height()), 1, 8);
    this->setFixedHeight(lines * this->fontMetrics().lineSpacing() + 2 * this->frameWidth() + static_cast<int>(2 * this->document()->documentMargin()) + 4);
}

void cluster::gui_ui::PromptEdit::refreshCompletion(void)
{
    // the completion of the shared editor on the text of Qt (UTF-8 bytes <-> UTF-16 positions)
    const std::string text = this->text().toStdString();
    const std::size_t cursor = this->text().left(this->cursorPosition()).toStdString().size();
    this->syncedText = this->text();
    this->syncedCursor = this->cursorPosition();
    this->completion.sync(text, cursor);
    if (!this->popup) return;
    if (!this->completion.completing()) {
        this->popup->setVisible(false);
        return;
    }
    const std::string prefix = this->completion.kind() == cluster::CompletionKind::Session ? "::" : this->completion.kind() == cluster::CompletionKind::Tag ? "#" : this->completion.kind() == cluster::CompletionKind::Category ? "$" : this->completion.kind() == cluster::CompletionKind::File ? "@" : this->completion.kind() == cluster::CompletionKind::Command || this->completion.kind() == cluster::CompletionKind::Skill ? "/" : "";
    this->popup->clear();
    for (const cluster::Candidate& c: this->completion.items()) {
        if (c.source.empty()) {
            this->popup->addItem(q_(prefix + c.label + "    " + cluster::one_line(c.description, 80)));
            continue;
        }
        // a /command or a skill: what picking it costs (0 tokens: a filled badge, green when xcluster alone; a turn of the model: orange text), its
        // source in a coloured badge at the side; the legend in the tooltip
        QListWidgetItem* item = new QListWidgetItem();
        this->popup->addItem(item);
        const QString cost = c.cost.empty() ? QString() : c.cost == "tokens"
            ? "<span style=\"color:#c26a1c;font-weight:600\">&nbsp;" + esc_(cluster::slash_cost_label(c.cost)) + "&nbsp;</span>&nbsp;&nbsp;"
            : "<span style=\"background:" + QString(c.cost == "local" ? "#2e7d4f" : "#4a68a8") + ";color:#fff;font-weight:700\">&nbsp;" + esc_(cluster::slash_cost_label(c.cost))
                + "&nbsp;</span>&nbsp;&nbsp;";
        QLabel* row = new QLabel("&nbsp;" + esc_(prefix + c.label) + "&nbsp;&nbsp;" + cost + "<span style=\"background:" + q_(cluster::source_color(c.source)) + ";color:#fff;font-weight:600\">&nbsp;"
            + esc_(c.source) + "&nbsp;</span>&nbsp;&nbsp;<small>" + esc_(cluster::one_line(c.description, 80)) + "</small>");
        if (!c.cost.empty()) item->setToolTip(q_(cluster::slash_cost_legend()));
        row->setAttribute(Qt::WA_TransparentForMouseEvents);
        row->setEnabled(!c.startOnly); // greyed: it does nothing here
        this->popup->setItemWidget(item, row);
        item->setSizeHint(row->sizeHint());
    }
    this->popup->setCurrentRow(this->completion.selectedItem());
    const int rows = std::min(8, this->popup->count());
    const int height = rows * (this->popup->sizeHintForRow(0) + 2) + 6;
    const QPoint at = this->mapTo(this->popup->parentWidget(), QPoint(0, 0));
    const bool under = at.y() - height - 2 < 0 && at.y() + this->height() + height + 2 <= this->popup->parentWidget()->height(); // no room above (a field high in its popup)
    this->popup->setGeometry(at.x(), under ? at.y() + this->height() + 2 : at.y() - height - 2, this->width(), height);
    this->popup->raise();
    this->popup->setVisible(true);
}

void cluster::gui_ui::PromptEdit::apply(const bool final)
{
    // the word replaced through a selection + insert: the undo of Qt keeps working
    if (!this->completion.completing()) return;
    const cluster::Candidate candidate = this->completion.items()[static_cast<std::size_t>(this->completion.selectedItem())];
    const std::string text = this->text().toStdString();
    const int start = static_cast<int>(QString::fromStdString(text.substr(0, this->completion.completionStart())).size());
    this->setSelection(start, this->cursorPosition() - start);
    if (candidate.value.starts_with(cluster::ATTACH_IMAGE) || candidate.value.starts_with(cluster::ATTACH_TEXT)) {
        // [I / [T: the picture / the pasted text chosen, as its block
        this->insert("");
        if (candidate.value.starts_with(cluster::ATTACH_IMAGE)) this->addImage(candidate.value.substr(2));
        else this->insert(q_(this->completion.shown(this->completion.pasteAtom(candidate.value.substr(2))) + " "));
        this->completion.dismiss();
        this->popup->setVisible(false);
        return;
    }
    this->insert(q_(candidate.value + (final && !candidate.directory ? " " : "")));
    if (final) {
        this->completion.dismiss();
        this->popup->setVisible(false);
    }
}

std::optional<std::pair<int, int>> cluster::gui_ui::PromptEdit::atomNear(const int pos, const int where) const
{
    // a label of an atom: ending at pos (-1), starting at pos (1), or around pos (0); <start, end> in UTF-16
    const QString text = this->text();
    for (std::size_t i = 0; i < this->completion.atomCount(); ++i) {
        const QString label = QString::fromStdString(this->completion.atom(i).label);
        const int size = static_cast<int>(label.size());
        for (int at = text.indexOf(label); at >= 0; at = text.indexOf(label, at + 1)) {
            if ((where < 0 && at + size == pos) || (where > 0 && at == pos) || (where == 0 && at < pos && pos < at + size))
                return std::make_pair(at, at + size);
        }
    }
    return std::nullopt;
}

void cluster::gui_ui::PromptEdit::attachOne(const cluster::Attachment& item)
{
    // an image as the atom [Image #N] (given to the agent as a picture), the others as @path (read by the agent)
    if (item.image) this->addImage(item.path);
    else this->insert(q_("@" + item.path + " "));
}

void cluster::gui_ui::PromptEdit::attachJob(const std::string& name, std::function<cluster::Attachment(const std::string&)> make)
{
    // in the worker: a big file, a big picture (its conversion takes seconds) never stops the window; its popup when it takes time, its result back here
    const std::string session = this->asker.empty() ? this->window->active : this->asker; // a field of a question: stored with the session asking
    ++this->window->attaching; // a prompt sent meanwhile waits for it
    this->window->worker.push([this, name, make = std::move(make), session]() {
        cluster::Busy busy(this->window->manager, "Importing " + name, session);
        try {
            const cluster::Attachment item = make(session);
            busy.end(true, "imported (" + cluster::size_text(item.size) + ")");
            QMetaObject::invokeMethod(this, [this, item]() {
                this->attachOne(item);
                this->window->attached(true);
            });
        } catch (const std::exception& e) {
            const utils::exception::IException* detail = dynamic_cast<const utils::exception::IException*>(&e);
            const std::string why = detail != nullptr && !std::string(detail->info()).empty() ? std::string(detail->info()) : std::string(e.what());
            busy.end(false, why);
            QMetaObject::invokeMethod(this, [this, why]() {
                this->window->message(why, true);
                this->window->attached(false);
            });
        }
    });
}

void cluster::gui_ui::PromptEdit::attachBytes(const std::string& name, std::string bytes)
{
    this->attachJob(name, [this, name, bytes = std::move(bytes)](const std::string& session) {
        return cluster::attach_store(this->window->manager.config(), session, name, bytes);
    });
}

bool cluster::gui_ui::PromptEdit::attachPicture(const QMimeData* mime, const std::string& name)
{
    // as its source gives it when it is a file format (never decoded to be coded again: seconds on a big picture), else coded in the worker
    for (const auto &[format, extension]: std::array<std::pair<const char*, const char*>, 4>{{{"image/png", ".png"}, {"image/jpeg", ".jpg"}, {"image/webp", ".webp"}, {"image/gif", ".gif"}}}) {
        if (!mime->hasFormat(format)) continue;
        const QByteArray bytes = mime->data(format);
        if (bytes.isEmpty()) continue;
        this->attachBytes(name + extension, bytes.toStdString());
        return true;
    }
    if (!mime->hasImage()) return false;
    const QImage image = qvariant_cast<QImage>(mime->imageData());
    if (image.isNull()) return false;
    this->attachJob(name + ".png", [this, image, name](const std::string& session) {
        cluster::busy_step("Coding the picture (" + std::to_string(image.width()) + " x " + std::to_string(image.height()) + ")");
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        if (!image.save(&buffer, "PNG")) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "this picture could not be coded");
        return cluster::attach_store(this->window->manager.config(), session, name + ".png", bytes.toStdString());
    });
    return true;
}

void cluster::gui_ui::PromptEdit::attachFiles(const QStringList& paths, const int mode)
{
    const cluster::Config& config = this->window->manager.config();
    if (!config.attach.enabled) {
        this->window->message("attachments are off (settings: Attachments)", true);
        return;
    }
    bool link = mode == 2;
    if (mode == 0 && config.attach.link) { // this computer: nothing to upload, the choice is yours
        QMessageBox box(QMessageBox::Question, "Attach", "Attach " + QString::number(paths.size()) + " file(s): link them (the files of this computer are read where they are, nothing copied) or copy them?",
            QMessageBox::NoButton, this);
        QPushButton* linked = box.addButton("Link", QMessageBox::AcceptRole);
        QPushButton* copied = box.addButton("Copy", QMessageBox::AcceptRole);
        box.addButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() == linked) link = true;
        else if (box.clickedButton() != copied) return;
    }
    // the files already in this prompt count: the images (atoms) and the @paths of the attachments
    const std::string root = cluster::attach_root(config).string();
    std::size_t count = this->completion.images().size();
    for (qsizetype at = this->text().indexOf(q_("@" + root)); at >= 0; at = this->text().indexOf(q_("@" + root), at + 1)) ++count;
    for (const QString& path: paths) {
        if (static_cast<int>(count) >= config.attach.maxFiles) {
            this->window->message("at most " + std::to_string(config.attach.maxFiles) + " files per prompt (settings: Attachments)", true);
            break;
        }
        // one after the other, in the worker: each its popup when it takes time (its percent)
        const std::string file = path.toStdString();
        this->attachJob(QFileInfo(path).fileName().toStdString(), [this, file, link](const std::string& session) {
            const cluster::Config& settings = this->window->manager.config();
            return link ? cluster::attach_link(settings, session, file, cluster::AttachScope::User) : cluster::attach_file(settings, session, file);
        });
        ++count;
    }
}

void cluster::gui_ui::PromptEdit::say(const std::string& why)
{
    this->window->message(why, true);
    if (this->QWidget::window() != this->window->QWidget::window()) // a field of a dialog: its status line is behind it
        QToolTip::showText(this->mapToGlobal(this->cursorRect().bottomLeft()), q_(why), this);
}

std::string cluster::gui_ui::PromptEdit::pasteRefusal(const QMimeData* mime) const
{
    if (mime == nullptr || mime->formats().isEmpty()) return "the clipboard is empty";
    if (mime->hasUrls()) return "";
    if (mime->hasImage()) return this->textOnly && !mime->hasText() ? "this chat takes text only: the picture is not attached" : "";
    if (mime->hasText()) return mime->text().isEmpty() ? "the clipboard holds an empty text" : "";
    return "the clipboard holds " + mime->formats().mid(0, 3).join(", ").left(80).toStdString() + ": not a text, a picture or files";
}

void cluster::gui_ui::PromptEdit::insertFromMimeData(const QMimeData* source)
{
    const std::function<void(const std::string&)> paste = [this](const std::string& text) {
        this->insertPlainText(QString::fromStdString(this->completion.shown(this->completion.newPaste(text))));
    };
    if (source->hasUrls()) { // files dropped / pasted from a file manager: attached (the other urls: their text)
        QStringList files, others;
        for (const QUrl& url: source->urls())
            if (url.isLocalFile()) (QFileInfo(url.toLocalFile()).isFile() ? files : others) << url.toLocalFile();
        if (!files.isEmpty() && !this->textOnly) {
            this->attachFiles(files);
            if (!others.isEmpty()) this->say(std::to_string(others.size()) + " of the copied cannot be attached (a folder, or gone)");
            return;
        }
        if (!files.isEmpty() || !others.isEmpty()) { // nothing to attach here: their paths
            if (!this->textOnly) this->say("a folder, or a file gone, cannot be attached: its path is pasted");
            paste((files + others).join("\n").toStdString());
            return;
        }
    }
    if (source->hasImage() && !source->hasText()) { // a picture dragged from a browser / an editor
        if (this->textOnly) this->say("this chat takes text only: the picture is not attached");
        else if (!this->attachPicture(source, "image")) this->say("the picture of the clipboard could not be read");
        return;
    }
    if (source->hasText() && (!source->hasImage() || this->textOnly)) {
        paste(source->text().toStdString());
        return;
    }
    QPlainTextEdit::insertFromMimeData(source);
}

bool cluster::gui_ui::PromptEdit::addImage(const std::string& path, const bool insert)
{
    // the same image (file named by its content) again: one more reference to it, one image sent
    const std::string label = this->completion.shown(this->completion.newImage(path));
    const bool present = this->text().contains(q_(label));
    if (insert) this->insert(q_(label + " "));
    this->refreshChips();
    return !present;
}

void cluster::gui_ui::PromptEdit::refreshChips(void)
{
    // one button per atom of the prompt, dim when out of the text: click puts it back, right click opens the image,
    // hover shows the image / the pasted text
    if (!this->chipsBar) return;
    const QString text = this->text();
    const std::vector<std::size_t> atoms = this->completion.promptAtoms();
    QString shown; // at each keystroke: the buttons made again only when they would differ
    for (const std::size_t index: atoms) {
        const cluster::Atom& atom = this->completion.atom(index);
        shown += QString::number(index) + (text.contains(q_(atom.label)) ? "+" : "-") + q_(atom.label + "\x1f" + atom.image + "\x1f"
            + std::to_string(std::hash<std::string>{}(atom.content))) + "\x1e";
    }
    if (shown == this->chipsShown) return;
    this->chipsShown = shown;
    QLayoutItem* item = nullptr;
    while ((item = this->chipsBar->layout()->takeAt(0))) {
        if (item->widget()) item->widget()->deleteLater(); // a chip may be the one being clicked
        delete item;
    }
    for (const std::size_t index: atoms) {
        const cluster::Atom& atom = this->completion.atom(index);
        const QString label = q_(atom.label);
        const bool in = text.contains(label);
        QPushButton* chip = new QPushButton(label + (atom.image.empty() ? QString() : " " + q_(std::filesystem::path(atom.image).filename().string())), this->chipsBar);
        chip->setFlat(!in);
        chip->setStyleSheet(in ? "padding:2px 6px;" : "padding:2px 6px;color:palette(mid);");
        if (atom.image.empty()) {
            QStringList lines = q_(atom.content).split('\n');
            const qsizetype total = lines.size();
            if (total > 40) lines = lines.mid(0, 40);
            chip->setToolTip("<pre>" + lines.join('\n').toHtmlEscaped() + (total > 40 ? "\n… " + QString::number(total - 40) + " more line(s)" : QString()) + "</pre>");
        } else {
            chip->setToolTip("<img src=\"" + q_(atom.image) + "\" width=\"520\"><br>click: in the prompt · right click: open");
            chip->setContextMenuPolicy(Qt::CustomContextMenu);
            const std::string image = atom.image;
            QObject::connect(chip, &QPushButton::customContextMenuRequested, [this, image](const QPoint&) {
                const std::string viewer = cluster::trim(this->window->manager.config().imageViewer);
                if (viewer.empty()) {
                    QDesktopServices::openUrl(QUrl::fromLocalFile(q_(image)));
                } else {
                    std::vector<std::string> command = cluster::split(viewer, ' ');
                    command.push_back(image);
                    cluster::detach(command);
                }
            });
        }
        QObject::connect(chip, &QPushButton::clicked, [this, index, label]() {
            this->insert(label + (this->completion.atom(index).image.empty() ? QString() : QString(" ")));
            this->setFocus();
        });
        this->chipsBar->layout()->addWidget(chip);
    }
    static_cast<QHBoxLayout*>(this->chipsBar->layout())->addStretch(1);
    this->chipsBar->setVisible(!atoms.empty());
}

void cluster::gui_ui::PromptEdit::setText(const QString& text)
{
    this->setPlainText(text);
    this->moveCursor(QTextCursor::End);
    this->completion.dismiss(); // the arrows go on browsing; it opens again when the word is changed
    if (this->popup) this->popup->setVisible(false);
}

void cluster::gui_ui::PromptEdit::loadDraft(const cluster::Draft& draft)
{
    // its images (labels in the order of the text) and its pasted texts as blocks
    this->reset();
    for (const std::string& image: draft.images)
        this->addImage(image, false);
    std::string text = draft.text;
    for (const std::string& paste: draft.pastes) {
        // its marks with it (a draft of the prompt: its block told as pasted), else the text alone: the block brings them back
        const std::string marked = cluster::paste_mark(paste);
        std::size_t at = text.find(marked);
        const std::size_t size = at != std::string::npos ? marked.size() : paste.size();
        if (at == std::string::npos) at = text.find(paste);
        if (at != std::string::npos) text.replace(at, size, this->completion.shown(this->completion.pasteAtom(paste)));
    }
    this->setText(q_(text));
}

void cluster::gui_ui::PromptEdit::reset(void)
{
    this->clear();
    this->completion.clear();
    this->refreshChips();
    if (this->popup) this->popup->setVisible(false);
}

const std::set<std::string>& cluster::gui_ui::PromptEdit::knownSlash(void)
{
    const std::pair<std::string, std::uint64_t> key{this->asker.empty() ? this->window->active : this->asker, this->window->manager.version()};
    if (key.first != this->knownKey.first || (key.second != this->knownKey.second && cluster::now_ms() - this->knownAtMs >= 2000)) { // as modeOf
        this->knownKey = key;
        this->knownAtMs = cluster::now_ms();
        this->known = cluster::slash_known(this->window->manager, key.first);
    }
    return this->known;
}

void cluster::gui_ui::PromptEdit::vimSync(void)
{
    const bool on = this->window->manager.ui("vim", this->window->manager.config().vim ? "true" : "false") == "true";
    this->completion.setVim(on);
    this->completion.setPasteLimits(this->window->manager.config().pasteLines, this->window->manager.config().pasteChars);
    const cluster::VimMode vim = this->completion.vim();
    const bool block = vim != cluster::VimMode::Off && vim != cluster::VimMode::Insert;
    this->setCursorWidth(block ? std::max(2, this->fontMetrics().horizontalAdvance('M')) : 1);
    if (!this->vimLabel) return;
    static const std::map<cluster::VimMode, QString> names = {{cluster::VimMode::Insert, "-- INSERT --"}, {cluster::VimMode::Normal, "-- NORMAL --"},
        {cluster::VimMode::Visual, "-- VISUAL --"}, {cluster::VimMode::VisualLine, "-- V-LINE --"}};
    this->vimLabel->setVisible(vim != cluster::VimMode::Off);
    if (vim != cluster::VimMode::Off) this->vimLabel->setText(names.at(vim) + " " + q_(this->completion.vimPending()));
}

bool cluster::gui_ui::PromptEdit::vimKey(QKeyEvent* event)
{
    // the shared editor runs the vim command on the text of Qt, the result goes back as one edit (undo of Qt kept)
    this->vimSync();
    const cluster::VimMode vim = this->completion.vim();
    if (vim == cluster::VimMode::Off) return false;
    const bool escape = event->key() == Qt::Key_Escape;
    if (vim == cluster::VimMode::Insert && !escape) return false;
    if (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) {
        if (vim != cluster::VimMode::Insert && event->key() == Qt::Key_R && event->modifiers() == Qt::ControlModifier) {
            this->redo();
            return true;
        }
        return false; // the shortcuts
    }
    if (vim != cluster::VimMode::Insert && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
        (void)this->completion.vimKey("Escape");
        this->window->send();
        return true;
    }
    static const std::map<int, std::string> keys = {{Qt::Key_Left, "h"}, {Qt::Key_Right, "l"}, {Qt::Key_Up, "k"}, {Qt::Key_Down, "j"},
        {Qt::Key_Backspace, "h"}, {Qt::Key_Home, "0"}, {Qt::Key_End, "$"}, {Qt::Key_Delete, "x"}, {Qt::Key_Escape, "Escape"}};
    std::string key = keys.contains(event->key()) ? keys.at(event->key()) : event->text().toStdString();
    if (key.empty() || (key.size() == 1 && static_cast<unsigned char>(key[0]) < 0x20 && key != "Escape")) return vim != cluster::VimMode::Insert;
    if (key == "u" && vim == cluster::VimMode::Normal && this->completion.vimPending().empty()) {
        this->undo();
        return true;
    }
    const QString before = this->text();
    this->completion.sync(this->raw(), this->completion.atomize(before.left(this->cursorPosition()).toStdString()).size());
    const bool used = this->completion.vimKey(key);
    const std::string after = this->completion.text();
    const QString text = QString::fromStdString(this->completion.shown(after));
    const std::function<int(std::size_t)> utf16 = [this, &after](std::size_t at) {
        return static_cast<int>(QString::fromStdString(this->completion.shown(after.substr(0, std::min(at, after.size())))).size());
    };
    QTextCursor cursor = this->textCursor();
    if (text != before) {
        cursor.beginEditBlock();
        cursor.select(QTextCursor::Document);
        cursor.insertText(text);
        cursor.endEditBlock();
    }
    const std::pair<std::size_t, std::size_t> sel = this->completion.selection();
    const cluster::VimMode now = this->completion.vim();
    if ((now == cluster::VimMode::Visual || now == cluster::VimMode::VisualLine) && sel.first != sel.second) {
        cursor.setPosition(utf16(sel.first));
        cursor.setPosition(utf16(sel.second), QTextCursor::KeepAnchor);
    } else {
        cursor.setPosition(utf16(this->completion.cursor()));
    }
    this->setTextCursor(cursor);
    if (now != cluster::VimMode::Insert && this->popup) this->popup->setVisible(false);
    this->vimSync();
    return used;
}

void cluster::gui_ui::PromptEdit::keyPressEvent(QKeyEvent* event)
{
    if (!(this->popup && this->popup->isVisible()) && this->vimKey(event)) return;
    {
        // an atom ([Image #N], [Pasted text #N]) is one character: removed / crossed at once
        QTextCursor cursor = this->textCursor();
        const bool shift = event->modifiers() & Qt::ShiftModifier;
        const int key = event->key();
        std::optional<std::pair<int, int>> atom;
        if (!cursor.hasSelection() && key == Qt::Key_Backspace) atom = this->atomNear(cursor.position(), -1);
        else if (!cursor.hasSelection() && key == Qt::Key_Delete) atom = this->atomNear(cursor.position(), 1);
        if (atom) {
            cursor.setPosition(atom->first);
            cursor.setPosition(atom->second, QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
            this->setTextCursor(cursor);
            return;
        }
        if ((key == Qt::Key_Left || key == Qt::Key_Right) && !(event->modifiers() & Qt::ControlModifier)) {
            atom = this->atomNear(cursor.position(), key == Qt::Key_Left ? -1 : 1);
            if (atom) {
                cursor.setPosition(key == Qt::Key_Left ? atom->first : atom->second, shift ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
                this->setTextCursor(cursor);
                return;
            }
        }
    }
    const bool open = this->popup && this->popup->isVisible();
    const bool enter = event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
    if (!open && this->text().isEmpty() && this->window->gridKey(event)) return;
    if (enter && (event->modifiers() & (Qt::ShiftModifier | Qt::AltModifier))) {
        const std::string before = this->text().toStdString();
        this->insertPlainText("\n"); // Alt+Enter / Shift+Enter: new line
        this->settle(before);
        return;
    }
    if (enter && !open) {
        this->window->send();
        return;
    }
    if (!open && (event->key() == Qt::Key_Up || event->key() == Qt::Key_Down) && !(event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))) {
        // on the first / last line of the prompt: the history (never looped)
        QTextCursor probe = this->textCursor();
        const bool edge = !probe.movePosition(event->key() == Qt::Key_Up ? QTextCursor::Up : QTextCursor::Down);
        if (edge && event->key() == Qt::Key_Up && this->window->takeBackUp()) return; // a prompt queued or not answered yet: back first
        if (edge && this->window->historyStep(event->key() == Qt::Key_Up ? 1 : -1)) return;
    }
    if (event->key() == Qt::Key_Backtab) {
        this->window->shortcut("mode_cycle");
        return;
    }
    if (event->key() == Qt::Key_Escape && !open) {
        this->window->escape();
        return;
    }
    if (open) {
        if (event->key() == Qt::Key_Tab) {
            this->apply(false);
            return;
        }
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            if (this->completion.enterTakes()) {
                this->apply(true);
                return;
            }
            this->completion.dismiss(); // only greyed commands: Enter does what it does
            this->popup->setVisible(false);
        }
        if (event->key() == Qt::Key_Up || event->key() == Qt::Key_Down) {
            this->completion.select(event->key() == Qt::Key_Up ? -1 : 1);
            this->popup->setCurrentRow(this->completion.selectedItem());
            return;
        }
        if (event->key() == Qt::Key_Escape) {
            this->completion.dismiss();
            this->popup->setVisible(false);
            return;
        }
        if (event->key() == Qt::Key_Space && !(this->cursorPosition() > 0 && this->text().at(this->cursorPosition() - 1) == '\\')) {
            this->completion.dismiss();
            this->popup->setVisible(false);
        }
    }
    if (event->key() == Qt::Key_Tab) return;
    if (event->matches(QKeySequence::Copy) && !this->hasSelectedText()) {
        this->window->shortcut("interrupt"); // Ctrl+C without selection: clear the prompt, else stop the turn
        return;
    }
    if (event->matches(QKeySequence::Paste)) {
        // an image of the clipboard: saved, [Image #N] in the prompt, previewed on hover of its chip
        const QMimeData* mime = QApplication::clipboard()->mimeData();
        if (mime && mime->hasImage() && !this->textOnly && this->attachPicture(mime, "clipboard")) return; // stored with the attachments of the session (caps, EXIF, purge)
        if (const std::string why = this->pasteRefusal(mime); !why.empty()) { // never a Ctrl+V doing nothing without a word
            this->say(why);
            return;
        }
    }
    const bool undo = event->matches(QKeySequence::Undo) || event->matches(QKeySequence::Redo); // a state of before: as it was
    const std::string before = undo ? std::string() : this->text().toStdString();
    QPlainTextEdit::keyPressEvent(event);
    if (!undo) this->settle(before);
}

void cluster::gui_ui::PromptEdit::inputMethodEvent(QInputMethodEvent* event)
{
    const std::string before = this->text().toStdString();
    QPlainTextEdit::inputMethodEvent(event);
    if (!event->commitString().isEmpty()) this->settle(before);
}

void cluster::gui_ui::PromptEdit::settle(const std::string& before)
{
    // the marks of the pastes after an edit (tag characters glued to the letter before them: the cursor at the start of a paste is inside
    // it): only the part that changes is replaced, in the undo step of the edit
    const QString now = this->text();
    const std::string after = now.toStdString();
    if (after == before) return;
    const cluster::PasteSettled settled = cluster::paste_settle(before, after, static_cast<std::size_t>(now.left(this->textCursor().position()).toUtf8().size()));
    const QString wanted = QString::fromStdString(settled.text);
    if (wanted == now) return;
    qsizetype head = 0;
    while (head < now.size() && head < wanted.size() && now[head] == wanted[head])
        ++head;
    if (head > 0 && now[head - 1].isHighSurrogate()) --head;
    qsizetype tail = 0;
    while (tail < now.size() - head && tail < wanted.size() - head && now[now.size() - 1 - tail] == wanted[wanted.size() - 1 - tail])
        ++tail;
    if (tail > 0 && now[now.size() - tail].isLowSurrogate()) --tail;
    QTextCursor cursor(this->document());
    cursor.joinPreviousEditBlock();
    cursor.setPosition(static_cast<int>(head));
    cursor.setPosition(static_cast<int>(now.size() - tail), QTextCursor::KeepAnchor);
    cursor.insertText(wanted.mid(head, wanted.size() - tail - head));
    cursor.endEditBlock();
    QTextCursor caret = this->textCursor();
    caret.setPosition(static_cast<int>(QString::fromStdString(settled.text.substr(0, settled.caret)).size()));
    this->setTextCursor(caret);
}
