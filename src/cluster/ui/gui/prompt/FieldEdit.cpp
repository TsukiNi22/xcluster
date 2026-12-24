/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file FieldEdit.cpp

File Description:
##  Window front-end: a text field with the editing of the prompt
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

cluster::gui_ui::FieldEdit::FieldEdit(Window* owner, QWidget* parent, const std::string& asking, const bool chat, const QString& placeholder)
    : PromptEdit(owner, parent)
{
    this->asker = asking;
    this->setPlaceholderText(placeholder);
    // a /word: the skills and the commands of the agent (never the local ones: never run from here); the chat first its own (/clear, /model, /help)
    this->completion.setProvider([this, chat, prompt = cluster::completion_provider(owner->manager, [this, owner]() {return this->asker.empty() ? owner->active : this->asker;})](
        const cluster::CompletionKind kind, const std::string& query) {
        if (kind != cluster::CompletionKind::Command && kind != cluster::CompletionKind::Skill) return prompt(kind, query);
        std::vector<cluster::Candidate> items;
        if (!chat || kind != cluster::CompletionKind::Command) {
            items = prompt(cluster::CompletionKind::Skill, query);
            std::erase_if(items, [](const cluster::Candidate& c) {return c.startOnly;}); // never run from a field
            if (this->telling && kind == cluster::CompletionKind::Command && cluster::TELL_CLEAR.first.starts_with(query))
                items.insert(items.begin(), {cluster::TELL_CLEAR.first, cluster::TELL_CLEAR.first, cluster::TELL_CLEAR.second, false, "this view"});
            return items;
        }
        for (const auto &[name, what]: this->helping ? cluster::HELPER_COMMANDS : cluster::CHAT_COMMANDS)
            if (name.starts_with(query)) items.push_back({name, name, what, false, "this chat"});
        return items;
    });
    // its own list of the completion, in its popup (the one of the prompt is under it)
    this->popup = new QListWidget(parent != nullptr ? parent->window() : nullptr);
    this->popup->setFocusPolicy(Qt::NoFocus);
    this->popup->setVisible(false);
    QObject::connect(this, &QPlainTextEdit::textChanged, this, [this]() {
        if (!this->_putting && this->onEdit) this->onEdit();
    });
}

std::string cluster::gui_ui::FieldEdit::plain(void) const
{
    std::string text = PromptEdit::plain();
    for (const auto &[label, path]: this->completion.imagesIn(this->raw()))
        for (std::size_t at = text.find(label); at != std::string::npos; at = text.find(label, at + path.size()))
            text.replace(at, label.size(), path);
    return text;
}

void cluster::gui_ui::FieldEdit::setPlain(const QString& text)
{
    this->_putting = true;
    this->setText(text);
    this->_putting = false;
}

void cluster::gui_ui::FieldEdit::keyPressEvent(QKeyEvent* event)
{
    // the keys of the prompt (completion, blocks, vim), never the ones of the window (send, history, grid, modes, stop)
    const int key = event->key();
    const Qt::KeyboardModifiers held = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    if (this->popup->isVisible()) {
        PromptEdit::keyPressEvent(event); // its completion: Tab, Enter, the arrows, Esc
        return;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        if (held & (Qt::ShiftModifier | Qt::AltModifier)) this->insertPlainText("\n");
        else if (this->onEnter) this->onEnter();
        else event->ignore(); // to its popup: its default button (Answer)
        return;
    }
    if (key == Qt::Key_Tab || key == Qt::Key_Backtab) {
        QWidget::focusNextPrevChild(key == Qt::Key_Tab && !(held & Qt::ShiftModifier)); // Tab: the next field
        return;
    }
    if (key == Qt::Key_Escape) {
        if (!this->vimKey(event)) event->ignore(); // to its popup
        return;
    }
    if (key == Qt::Key_Up || key == Qt::Key_Down || ((key == Qt::Key_Left || key == Qt::Key_Right) && this->text().isEmpty())) {
        if (!this->vimKey(event)) QPlainTextEdit::keyPressEvent(event); // its lines (no history, never the cells of the grid)
        return;
    }
    if (event->matches(QKeySequence::Copy) && !this->hasSelectedText()) { // never the turn of a session from here
        if (this->onStop) this->onStop();
        return;
    }
    PromptEdit::keyPressEvent(event);
}
