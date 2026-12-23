/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Widgets.cpp

File Description:
##  Window front-end: its free helpers (pictures of chips, colours, texts)
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

void cluster::gui_ui::Outline::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(this->color, 1.5));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(this->rect()).adjusted(0.75, 0.75, -0.75, -0.75), 12, 12);
}

cluster::gui_ui::Outline::Outline(QWidget* parent)
: QWidget(parent)
{
    this->setAttribute(Qt::WA_TransparentForMouseEvents);
    this->setAttribute(Qt::WA_NoSystemBackground);
}

cluster::gui_ui::SimpleTile::SimpleTile(QWidget* parent)
: QFrame(parent)
{
    this->setCursor(Qt::PointingHandCursor);
    this->setAttribute(Qt::WA_Hover, true);
}

void cluster::gui_ui::SimpleTile::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && this->rect().contains(event->position().toPoint()) && this->onClick) this->onClick();
    QFrame::mouseReleaseEvent(event);
}
