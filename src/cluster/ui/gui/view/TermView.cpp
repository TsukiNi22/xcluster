/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file TermView.cpp

File Description:
##  Window front-end: its free helpers (pictures of chips, colours, texts)
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

void cluster::gui_ui::TermView::send(const std::string& bytes)
{
    if (this->_pty.fd < 0) return;
    for (std::size_t written = 0; written < bytes.size();) {
        const ssize_t size = ::write(this->_pty.fd, bytes.data() + written, bytes.size() - written);
        if (size <= 0) return;
        written += static_cast<std::size_t>(size);
    }
}

void cluster::gui_ui::TermView::fit(void)
{
    const int cols = std::max(20, this->width() / this->_cellW);
    const int rows = std::max(5, this->height() / this->_cellH);
    if (cols == this->_vt.cols() && rows == this->_vt.rows()) return;
    this->_vt.resize(cols, rows);
    cluster::pty_resize(this->_pty, cols, rows);
}

std::string cluster::gui_ui::TermView::mouseReport(const QMouseEvent* event, const int button, const bool release) const
{
    const int x = std::max(1, event->pos().x() / this->_cellW + 1);
    const int y = std::max(1, event->pos().y() / this->_cellH + 1);
    return "\x1b[<" + std::to_string(button) + ";" + std::to_string(x) + ";" + std::to_string(y) + (release ? "m" : "M"); // xstyle: ignore LU-ANSI (a mouse report of a terminal)
}

void cluster::gui_ui::TermView::paintEvent(QPaintEvent*)
{
    {
        // only the whole frames (?2026h ... ?2026l) are fed: a frame cut in the middle (cursor hidden, lines
        // erased, not drawn yet) is kept for the next paint, never shown (a flicker); held 150 ms at most
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_pending.empty()) {
            static constexpr std::string_view BEGIN = "\x1b[?2026h"; // xstyle: ignore LU-ANSI (synchronized update)
            static constexpr std::string_view END = "\x1b[?2026l";   // xstyle: ignore LU-ANSI (synchronized update)
            std::size_t cut = this->_pending.size();
            const std::size_t begin = this->_pending.rfind(BEGIN);
            if (begin != std::string::npos && (this->_pending.rfind(END) == std::string::npos || this->_pending.rfind(END) < begin)) cut = begin;
            if (cut < this->_pending.size() && this->_held == 0) this->_held = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            const std::int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
            if (cut < this->_pending.size() && now - this->_held >= 150) cut = this->_pending.size();
            if (cut == this->_pending.size()) this->_held = 0;
            else QTimer::singleShot(160, this, [this]() {this->update();});
            this->_vt.feed(this->_pending.substr(0, cut));
            this->_pending.erase(0, cut);
        }
    }
    QPainter painter(this);
    painter.fillRect(this->rect(), QColor(0x15, 0x17, 0x1b));
    painter.setFont(this->_font);
    const std::vector<std::vector<cluster::VtCell>>& grid = this->_vt.grid();
    for (int y = 0; y < this->_vt.rows(); ++y)
        for (int x = 0; x < this->_vt.cols(); ++x) {
            const cluster::VtCell& c = grid[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)];
            QColor fg = c.fgSet ? QColor::fromRgb(static_cast<QRgb>(c.fg)) : QColor(0xe6, 0xe7, 0xea);
            QColor bg = c.bgSet ? QColor::fromRgb(static_cast<QRgb>(c.bg)) : QColor(0x15, 0x17, 0x1b);
            if (c.inverse) std::swap(fg, bg);
            const QRect cell(x * this->_cellW, y * this->_cellH, this->_cellW * (c.ch.empty() ? 1 : cluster::Vt::width(c.ch) == 2 ? 2 : 1), this->_cellH);
            if (c.bgSet || c.inverse) painter.fillRect(cell, bg);
            if (this->_vt.cursorShown() && x == this->_vt.cursorX() && y == this->_vt.cursorY() && this->hasFocus()) painter.fillRect(cell, QColor(0xe0, 0x8a, 0x55, 140));
            if (c.ch.empty() || c.ch == " ") continue;
            QFont font = this->_font;
            font.setBold(c.bold);
            font.setItalic(c.italic);
            font.setUnderline(c.underline);
            font.setStrikeOut(c.strike);
            painter.setFont(font);
            if (c.dim) fg.setAlpha(140);
            painter.setPen(fg);
            painter.drawText(cell, Qt::AlignLeft | Qt::AlignVCenter, QString::fromStdString(c.ch));
        }
    if (!this->_alive) {
        painter.setPen(QColor(0xef, 0x6b, 0x5b));
        painter.drawText(this->rect(), Qt::AlignCenter, "The terminal interface quit (Ctrl+Q): close this window, or open it again");
    }
}

void cluster::gui_ui::TermView::keyPressEvent(QKeyEvent* event)
{
    // what a terminal sends (arrows, function keys, Ctrl / Alt letters, the text)
    const bool ctrl = event->modifiers() & Qt::ControlModifier;
    const bool alt = event->modifiers() & Qt::AltModifier;
    const bool shift = event->modifiers() & Qt::ShiftModifier;
    const int mod = 1 + (shift ? 1 : 0) + (alt ? 2 : 0) + (ctrl ? 4 : 0);
    const std::string csi = "\x1b["; // xstyle: ignore LU-ANSI (the keys of a terminal)
    const std::function<std::string(const char*)> arrow = [mod, &csi](const char* letter) {return mod == 1 ? csi + letter : csi + "1;" + std::to_string(mod) + letter;};
    const std::function<std::string(int)> tilde = [mod, &csi](const int n) {return mod == 1 ? csi + std::to_string(n) + "~" : csi + std::to_string(n) + ";" + std::to_string(mod) + "~";};
    std::string bytes;
    switch (event->key()) {
        case Qt::Key_Up: bytes = arrow("A"); break;
        case Qt::Key_Down: bytes = arrow("B"); break;
        case Qt::Key_Right: bytes = arrow("C"); break;
        case Qt::Key_Left: bytes = arrow("D"); break;
        case Qt::Key_Home: bytes = arrow("H"); break;
        case Qt::Key_End: bytes = arrow("F"); break;
        case Qt::Key_PageUp: bytes = tilde(5); break;
        case Qt::Key_PageDown: bytes = tilde(6); break;
        case Qt::Key_Delete: bytes = tilde(3); break;
        case Qt::Key_Insert: bytes = tilde(2); break;
        case Qt::Key_F1: bytes = mod == 1 ? "\x1bOP" : csi + "1;" + std::to_string(mod) + "P"; break;
        case Qt::Key_F2: bytes = mod == 1 ? "\x1bOQ" : csi + "1;" + std::to_string(mod) + "Q"; break;
        case Qt::Key_F3: bytes = mod == 1 ? "\x1bOR" : csi + "1;" + std::to_string(mod) + "R"; break;
        case Qt::Key_F4: bytes = mod == 1 ? "\x1bOS" : csi + "1;" + std::to_string(mod) + "S"; break;
        case Qt::Key_F5: bytes = tilde(15); break;
        case Qt::Key_F6: bytes = tilde(17); break;
        case Qt::Key_F7: bytes = tilde(18); break;
        case Qt::Key_F8: bytes = tilde(19); break;
        case Qt::Key_F9: bytes = tilde(20); break;
        case Qt::Key_F10: bytes = tilde(21); break;
        case Qt::Key_F11: bytes = tilde(23); break;
        case Qt::Key_F12: bytes = tilde(24); break;
        case Qt::Key_Return:
        case Qt::Key_Enter: bytes = alt || shift ? "\x1b\r" : "\r"; break;
        case Qt::Key_Backspace: bytes = alt ? "\x1b\x7f" : "\x7f"; break;
        case Qt::Key_Tab: bytes = "\t"; break;
        case Qt::Key_Backtab: bytes = csi + "Z"; break;
        case Qt::Key_Escape: bytes = "\x1b"; break;
        default: {
            const QString text = event->text();
            if (ctrl) {
                const int key = event->key();
                if (key >= Qt::Key_A && key <= Qt::Key_Z) bytes = std::string(1, static_cast<char>(key - Qt::Key_A + 1));
                else if (key == Qt::Key_Space) bytes = std::string(1, '\0');
                else if (key == Qt::Key_BracketLeft) bytes = "\x1b";
                else if (key == Qt::Key_Backslash) bytes = "\x1c";
                else if (key == Qt::Key_BracketRight) bytes = "\x1d";
            } else if (!text.isEmpty()) {
                bytes = (alt ? "\x1b" : "") + text.toStdString();
            }
        }
    }
    if (bytes.empty()) {
        QWidget::keyPressEvent(event);
        return;
    }
    this->send(bytes);
    event->accept();
}

void cluster::gui_ui::TermView::mousePressEvent(QMouseEvent* event)
{
    this->setFocus();
    if (!this->_vt.mouse()) return;
    this->_pressed = event->button() == Qt::RightButton ? 2 : event->button() == Qt::MiddleButton ? 1 : 0;
    this->send(this->mouseReport(event, this->_pressed, false));
}

void cluster::gui_ui::TermView::mouseReleaseEvent(QMouseEvent* event)
{
    if (!this->_vt.mouse()) return;
    this->send(this->mouseReport(event, this->_pressed < 0 ? 0 : this->_pressed, true));
    this->_pressed = -1;
}

void cluster::gui_ui::TermView::mouseMoveEvent(QMouseEvent* event) // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    if (this->_vt.mouse() && this->_pressed >= 0) this->send(this->mouseReport(event, 32 + this->_pressed, false));
}

void cluster::gui_ui::TermView::wheelEvent(QWheelEvent* event)
{
    if (!this->_vt.mouse()) return;
    const int x = std::max(1, static_cast<int>(event->position().x()) / this->_cellW + 1);
    const int y = std::max(1, static_cast<int>(event->position().y()) / this->_cellH + 1);
    this->send("\x1b[<" + std::string(event->angleDelta().y() > 0 ? "64" : "65") + ";" + std::to_string(x) + ";" + std::to_string(y) + "M"); // xstyle: ignore LU-ANSI (the wheel of a terminal)
    event->accept();
}

void cluster::gui_ui::TermView::focusInEvent(QFocusEvent*)
{
    this->send("\x1b[I"); // focus reporting: in - xstyle: ignore LU-ANSI (a report of a terminal)
    this->update();
}

void cluster::gui_ui::TermView::focusOutEvent(QFocusEvent*)
{
    this->send("\x1b[O"); // xstyle: ignore LU-ANSI (focus out)
    this->update();
}

cluster::gui_ui::TermView::TermView(QWidget* parent)
: QWidget(parent)
{
    this->_font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    this->_font.setPointSize(11);
    const QFontMetrics metrics(this->_font);
    this->_cellW = std::max(6, metrics.horizontalAdvance("M"));
    this->_cellH = std::max(12, metrics.height() + 2);
    this->setFocusPolicy(Qt::StrongFocus);
    this->setMouseTracking(true);
    this->setCursor(Qt::IBeamCursor);
    this->setAttribute(Qt::WA_OpaquePaintEvent);
    this->_pty = cluster::pty_spawn(this->_vt.cols(), this->_vt.rows(), false);
    this->_reader = cluster::guarded([this]() {
        std::array<char, 16384> chunk{};
        while (true) {
            const ssize_t size = ::read(this->_pty.fd, chunk.data(), chunk.size());
            if (size <= 0) break;
            {
                std::lock_guard<std::mutex> lock(this->_mutex);
                this->_pending.append(chunk.data(), static_cast<std::size_t>(size));
            }
            QMetaObject::invokeMethod(this, [this]() {this->update();}, Qt::QueuedConnection);
        }
        this->_alive = false;
        QMetaObject::invokeMethod(this, [this]() {this->update();}, Qt::QueuedConnection);
    });
}

cluster::gui_ui::TermView::~TermView()
{
    cluster::pty_kill(this->_pty); // the read ends (EIO), its thread joined, then only the fd closed
    if (this->_reader.joinable()) this->_reader.join();
    cluster::pty_close(this->_pty);
}
