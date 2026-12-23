/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file HubView.cpp

File Description:
##  Window front-end: its free helpers (pictures of chips, colours, texts)
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

std::vector<std::pair<std::string, QRectF>> cluster::gui_ui::HubView::nodes_(void) const
{
    // the nodes drawn (a session, a category / tag) and the box of their items; the tree: left to right then top to bottom, the ring: around
    std::map<std::string, QRectF> boxes;
    for (QGraphicsItem* item: this->_scene.items()) {
        const std::string id = item->data(0).toString().toStdString();
        if (id.empty() || id.starts_with("fold:") || item == this->_mark) continue;
        QRectF& box = boxes[id];
        box = box.isNull() ? item->sceneBoundingRect() : box.united(item->sceneBoundingRect());
    }
    std::vector<std::pair<std::string, QRectF>> all(boxes.begin(), boxes.end());
    const std::function<std::pair<double, double>(const QRectF&)> rank = [this](const QRectF& box) {
        if (!this->ring) return std::pair<double, double>(std::round(box.center().x() / 40), box.center().y());
        return std::pair<double, double>(QLineF(QPointF(0, 0), box.center()).length() < 40 ? -10 : std::atan2(box.center().y(), box.center().x()), 0);
    };
    std::sort(all.begin(), all.end(), [&rank](const std::pair<std::string, QRectF>& a, const std::pair<std::string, QRectF>& b) {return rank(a.second) < rank(b.second);});
    return all;
}

void cluster::gui_ui::HubView::markSelected_(void)
{
    // the node chosen: a dashed box around it (drawn again with the scene)
    if (this->_mark) {
        this->_scene.removeItem(this->_mark);
        delete this->_mark;
        this->_mark = nullptr;
    }
    if (this->_selected.empty()) return;
    for (const auto &[id, box]: this->nodes_())
        if (id == this->_selected) {
            this->_mark = this->_scene.addRect(box.adjusted(-6, -6, 6, 6), QPen(this->_markColor, 2, Qt::DashLine), Qt::NoBrush);
            this->_mark->setZValue(10);
            return;
        }
}

void cluster::gui_ui::HubView::step_(const int delta)
{
    // Tab / Shift+Tab: the next / previous node chosen, brought into view
    const std::vector<std::pair<std::string, QRectF>> all = this->nodes_();
    if (all.empty()) return;
    const int count = static_cast<int>(all.size());
    const auto it = std::find_if(all.begin(), all.end(), [this](const std::pair<std::string, QRectF>& node) {return node.first == this->_selected;});
    const int index = it == all.end() ? (delta > 0 ? 0 : count - 1) : (static_cast<int>(it - all.begin()) + delta + count) % count;
    this->_selected = all[static_cast<std::size_t>(index)].first;
    this->markSelected_();
    this->ensureVisible(all[static_cast<std::size_t>(index)].second, 60, 60);
}

bool cluster::gui_ui::HubView::pressed_(const std::string& action, const QKeyEvent* event) const
{
    // the key of an action of the graph (its alternatives separated by |, as in the terminal); Shift only counts when the key names it
    const auto found = this->keys.find(action);
    if (found == this->keys.end()) return false;
    const int key = event->key() == Qt::Key_Backtab ? Qt::Key_Tab : event->key() == Qt::Key_Enter ? Qt::Key_Return : event->key();
    const Qt::KeyboardModifiers held = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    for (const std::string& alternative: cluster::split(found->second, '|')) {
        const QKeySequence sequence(q_(alternative));
        if (sequence.isEmpty()) continue;
        const int wanted = sequence[0].key() == Qt::Key_Enter ? Qt::Key_Return : sequence[0].key();
        const Qt::KeyboardModifiers modifiers = sequence[0].keyboardModifiers();
        const bool shiftMatters = (modifiers & Qt::ShiftModifier) || wanted == Qt::Key_Tab;
        if (wanted == key && (held & ~Qt::ShiftModifier) == (modifiers & ~Qt::ShiftModifier)
            && (!shiftMatters || (held & Qt::ShiftModifier) == (modifiers & Qt::ShiftModifier)))
            return true;
    }
    return false;
}

void cluster::gui_ui::HubView::zoomBy(const double factor)
{
    const double now = this->transform().m11();
    const double wanted = std::clamp(now * factor, 0.2, 6.0);
    this->scale(wanted / now, wanted / now);
}

void cluster::gui_ui::HubView::wheelEvent(QWheelEvent* event)
{
    this->setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    this->zoomBy(event->angleDelta().y() > 0 ? 1.15 : 1 / 1.15);
    event->accept();
}

void cluster::gui_ui::HubView::keyPressEvent(QKeyEvent* event)
{
    const int step = 40;
    this->setTransformationAnchor(QGraphicsView::AnchorViewCenter);
    if (this->pressed_("graph_left", event)) this->horizontalScrollBar()->setValue(this->horizontalScrollBar()->value() - step);
    else if (this->pressed_("graph_right", event)) this->horizontalScrollBar()->setValue(this->horizontalScrollBar()->value() + step);
    else if (this->pressed_("graph_up", event)) this->verticalScrollBar()->setValue(this->verticalScrollBar()->value() - step);
    else if (this->pressed_("graph_down", event)) this->verticalScrollBar()->setValue(this->verticalScrollBar()->value() + step);
    else if (this->pressed_("graph_zoom_in", event)) this->zoomBy(1.2);
    else if (this->pressed_("graph_zoom_out", event)) this->zoomBy(1 / 1.2);
    else if (this->pressed_("graph_fit", event)) this->whole();
    else if (this->pressed_("graph_prev", event)) this->step_(-1);
    else if (this->pressed_("graph_next", event)) this->step_(1);
    else if (this->pressed_("graph_open", event) && !this->_selected.empty()) {
        const std::string node = this->_selected;
        if (node.starts_with("label:")) {
            if (this->onNode) this->onNode(node.substr(6));
        } else if (this->onOpen) {
            this->onOpen(node);
        }
    } else if (this->pressed_("graph_focus", event) && this->_selected.starts_with("label:")) {
        // the tree rooted at the node chosen (again: the whole tree)
        const std::string node = this->_selected.substr(6);
        this->focus = this->focus == node ? std::string() : node;
        if (this->onRedraw) this->onRedraw();
    } else if (this->pressed_("graph_close", event)) {
        if (this->onClose) this->onClose();
    } else {
        QGraphicsView::keyPressEvent(event);
        return;
    }
    event->accept();
}

void cluster::gui_ui::HubView::mousePressEvent(QMouseEvent* event)
{
    // a node pressed: opened at the release when the mouse did not move (a drag moves the graph)
    this->_pressed = event->pos();
    this->_pressedId.clear();
    for (QGraphicsItem* item: this->items(event->pos()))
        if (!item->data(0).toString().isEmpty()) {
            this->_pressedId = item->data(0).toString().toStdString();
            break;
        }
    QGraphicsView::mousePressEvent(event);
}

void cluster::gui_ui::HubView::mouseReleaseEvent(QMouseEvent* event)
{
    QGraphicsView::mouseReleaseEvent(event);
    if (!this->_pressedId.empty() && (event->pos() - this->_pressed).manhattanLength() < 6) {
        if (this->_pressedId.starts_with("label:")) {   // a node of the taxonomy: the list filtered to it
            if (this->onNode) this->onNode(this->_pressedId.substr(6));
        } else if (this->_pressedId.starts_with("fold:")) {
            const std::string node = this->_pressedId.substr(5);
            if (this->collapsed.erase(node) == 0) this->collapsed.insert(node);
            if (this->onRedraw) this->onRedraw();
        } else if (this->onOpen) {
            this->onOpen(this->_pressedId);
        }
    }
    this->_pressedId.clear();
}

void cluster::gui_ui::HubView::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (this->items(event->pos()).empty()) this->whole();
    else QGraphicsView::mouseDoubleClickEvent(event);
}

void cluster::gui_ui::HubView::contextMenuEvent(QContextMenuEvent* event)
{
    // a right click: the menu of the node under it (a category / tag), else the one of the graph
    std::string node;
    for (QGraphicsItem* item: this->items(event->pos())) {
        const std::string id = item->data(0).toString().toStdString();
        if (id.starts_with("label:")) {
            node = id.substr(6);
            break;
        }
    }
    if (this->onMenu) this->onMenu(node, event->globalPos());
    event->accept();
}

bool cluster::gui_ui::HubView::event(QEvent* event)
{
    // Tab / Shift+Tab: the nodes of the graph (not the next widget)
    if (event->type() == QEvent::KeyPress) {
        QKeyEvent* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) {
            this->keyPressEvent(key);
            return true;
        }
    }
    // two fingers: zoomed around the middle of the view
    if (event->type() == QEvent::Gesture)
        if (QPinchGesture* pinch = static_cast<QPinchGesture*>(static_cast<QGestureEvent*>(event)->gesture(Qt::PinchGesture))) {
            this->setTransformationAnchor(QGraphicsView::AnchorViewCenter);
            this->zoomBy(pinch->scaleFactor());
            return true;
        }
    return QGraphicsView::event(event);
}

cluster::gui_ui::HubView::HubView(QWidget* parent)
: QGraphicsView(parent)
{
    this->setScene(&this->_scene);
    this->setSceneRect(-1400, -1000, 2800, 2000);
    this->setRenderHint(QPainter::Antialiasing);
    this->setDragMode(QGraphicsView::ScrollHandDrag);
    this->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    this->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    this->setFrameShape(QFrame::NoFrame);
    this->setFocusPolicy(Qt::StrongFocus);
    this->setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    this->grabGesture(Qt::PinchGesture);
    this->setToolTip("drag · wheel · z q s d / arrows · e / a zoom · Tab: a node, Enter: open it · two fingers · double click: whole");
}

void cluster::gui_ui::HubView::whole(void)
{
    this->resetTransform();
    this->centerOn(0, 0);
}

void cluster::gui_ui::HubView::populateRing_(const std::vector<cluster::Snapshot>& sessions, const cluster::Style& st, const std::string& active)
{
    // drawn again (the view kept where it is): the lines, the nodes around, the middle one
    this->_mark = nullptr; // removed with the scene
    this->_scene.clear();
    this->_scene.setBackgroundBrush(QColor(QString::fromStdString(st.bg)));
    const cluster::Snapshot* global = nullptr;
    std::vector<const cluster::Snapshot*> others;
    for (const cluster::Snapshot& s: sessions)
        (s.spec.id == GLOBAL_ID ? global : others.emplace_back()) = &s;
    const std::function<QColor(const cluster::Snapshot&)> color = [&st](const cluster::Snapshot& s) {
        return QColor(QString::fromStdString(!s.permissions.empty() ? st.warn : s.state == cluster::State::Working || s.state == cluster::State::Starting ? st.ok
            : s.state == cluster::State::Error ? st.error : cluster::background_busy(s) ? busy_color_(st) : st.muted));
    };
    const double radius = std::max(170.0, static_cast<double>(others.size()) * 92.0 / (2.0 * M_PI));
    std::vector<LabelSpot> spots;           // the text of each node, placed once all of them are drawn (no text over a node or another text)
    std::vector<QRectF> spokes;             // the key points of the lines: obstacles of the labels
    const std::function<void(const cluster::Snapshot&, double, double, double)> node = [this, &st, &color, &active, &spots](const cluster::Snapshot& s, const double x, const double y, const double r) {
        QGraphicsEllipseItem* circle = this->_scene.addEllipse(x - r, y - r, 2 * r, 2 * r, QPen(color(s), s.spec.id == active ? 3.5 : 2), QBrush(QColor(QString::fromStdString(st.surface))));
        circle->setData(0, QString::fromStdString(s.spec.id));
        circle->setCursor(Qt::PointingHandCursor);
        circle->setToolTip(QString::fromStdString(s.spec.name + " · " + cluster::state_name(s.state) + " · " + cluster::short_path(s.spec.cwd)));
        const char* face = !s.permissions.empty() ? "•_•" : s.state == cluster::State::Working ? ">_<" : s.state == cluster::State::Error ? "o_o" : cluster::background_busy(s) ? "~_~" : "-_-";
        QGraphicsSimpleTextItem* faceItem = this->_scene.addSimpleText(face, QFont(QFontDatabase::systemFont(QFontDatabase::FixedFont).family(), r > 40 ? 13 : 10));
        faceItem->setBrush(color(s));
        faceItem->setPos(x - faceItem->boundingRect().width() / 2, y - faceItem->boundingRect().height() / 2);
        faceItem->setData(0, QString::fromStdString(s.spec.id));
        spots.push_back({x, y, r, QString::fromStdString(cluster::one_line(s.spec.global ? std::string("global") : s.spec.name, 22)),
            QString::fromStdString(s.state == cluster::State::Working ? cluster::turn_state(s).value("verb", std::string("working")) : cluster::background_busy(s)
                ? std::string("~_~ background") : cluster::state_name(s.state)),
            s.spec.id == active || s.spec.global, QString::fromStdString(s.spec.id)});
    };
    for (std::size_t i = 0; i < others.size(); ++i) {
        const double a = (static_cast<double>(i) / static_cast<double>(std::max<std::size_t>(1, others.size()))) * 2.0 * M_PI - M_PI / 2.0;
        const double x = std::cos(a) * radius;
        const double y = std::sin(a) * radius * 0.78;
        const bool solid = others[i]->state == cluster::State::Working || cluster::background_busy(*others[i]); // its background runs: solid too
        QPen pen(color(*others[i]), solid ? 2.5 : 1.5);
        if (!solid) pen.setStyle(Qt::DashLine);
        this->_scene.addLine(0, 0, x, y, pen);
        for (const double t: {0.55, 0.7, 0.85})
            spokes.emplace_back(x * t - 3, y * t - 3, 6, 6);
    }
    for (std::size_t i = 0; i < others.size(); ++i) {
        const double a = (static_cast<double>(i) / static_cast<double>(std::max<std::size_t>(1, others.size()))) * 2.0 * M_PI - M_PI / 2.0;
        node(*others[i], std::cos(a) * radius, std::sin(a) * radius * 0.78, 30);
    }
    if (global != nullptr) {
        node(*global, 0, 0, 46);
    } else { // no global session: xcluster itself in the middle
        QPen pen(QColor(QString::fromStdString(st.accent)), 2);
        pen.setStyle(Qt::DotLine);
        this->_scene.addEllipse(-40, -40, 80, 80, pen, QBrush(QColor(QString::fromStdString(st.surface))));
        QGraphicsSimpleTextItem* face = this->_scene.addSimpleText("^_^", QFont(QFontDatabase::systemFont(QFontDatabase::FixedFont).family(), 12));
        face->setBrush(QColor(QString::fromStdString(st.accent)));
        face->setPos(-face->boundingRect().width() / 2, -face->boundingRect().height() / 2);
        QGraphicsSimpleTextItem* name = this->_scene.addSimpleText(q_(cluster::display_name()));
        name->setBrush(QColor(QString::fromStdString(st.muted)));
        name->setPos(-name->boundingRect().width() / 2, 46);
    }
    this->placeLabels_(spots, spokes, st);
}

void cluster::gui_ui::HubView::placeLabels_(const std::vector<LabelSpot>& spots, const std::vector<QRectF>& obstacles, const cluster::Style& st)
{
    // the text of a node (title, status) in a box tried below, above, right, left, then the diagonals; the nodes and the key points of the edges
    // are obstacles (a grid of cells keeps it cheap: no pass over every pair); no room: the status line goes, then the end of the title, then the
    // label (its tooltip has it); the node shown keeps its label, on its plate; edges under the nodes under the labels, a plate under each text
    QFont bold;
    bold.setBold(true);
    const QFontMetricsF boldMetrics(bold);
    const QFontMetricsF plainMetrics((QFont()));
    std::map<std::pair<int, int>, std::vector<QRectF>> grid;
    const std::function<std::vector<std::pair<int, int>>(const QRectF&)> cells = [](const QRectF& box) {
        std::vector<std::pair<int, int>> out;
        for (int i = static_cast<int>(std::floor(box.left() / 80)); i <= static_cast<int>(std::floor(box.right() / 80)); ++i)
            for (int j = static_cast<int>(std::floor(box.top() / 80)); j <= static_cast<int>(std::floor(box.bottom() / 80)); ++j)
                out.emplace_back(i, j);
        return out;
    };
    const std::function<void(const QRectF&)> add = [&](const QRectF& box) {
        for (const std::pair<int, int>& cell: cells(box))
            grid[cell].push_back(box);
    };
    const std::function<bool(const QRectF&)> isFree = [&](const QRectF& box) {
        for (const std::pair<int, int>& cell: cells(box)) {
            const auto found = grid.find(cell);
            if (found == grid.end()) continue;
            for (const QRectF& other: found->second)
                if (box.intersects(other)) return false;
        }
        return true;
    };
    for (const LabelSpot& n: spots)
        add(QRectF(n.x - n.r - 2, n.y - n.r - 2, 2 * n.r + 4, 2 * n.r + 4));
    for (const QRectF& o: obstacles)
        add(o);
    std::vector<std::size_t> order(spots.size());
    std::iota(order.begin(), order.end(), static_cast<std::size_t>(0));
    std::stable_sort(order.begin(), order.end(), [&spots](const std::size_t a, const std::size_t b) {
        if (spots[a].pinned != spots[b].pinned) return spots[a].pinned;     // the one shown first, then top to bottom
        return spots[a].y != spots[b].y ? spots[a].y < spots[b].y : spots[a].x < spots[b].x;
    });
    struct Wording {
        QString title;
        QString sub;
    };
    const double gap = 5;
    for (const std::size_t index: order) {
        const LabelSpot& n = spots[index];
        const QString shortTitle = n.title.size() > 13 ? n.title.left(12) + "…" : n.title;
        QRectF box;
        int side = 0;       // 0: centered, 1: starts at the box, 2: ends at it
        QString title;
        QString sub;
        bool placed = false;
        for (const Wording& wording: {Wording{n.title, n.sub}, Wording{n.title, QString()}, Wording{shortTitle, QString()}}) {
            const double w = std::max(boldMetrics.horizontalAdvance(wording.title), plainMetrics.horizontalAdvance(wording.sub)) + 8;
            const double h = boldMetrics.height() + (wording.sub.isEmpty() ? 0.0 : plainMetrics.height()) + 4;
            const double d = n.r * 0.7;
            const std::vector<std::pair<QPointF, int>> candidates = {
                {QPointF(n.x - w / 2, n.y + n.r + gap), 0}, {QPointF(n.x - w / 2, n.y - n.r - gap - h), 0},
                {QPointF(n.x + n.r + gap, n.y - h / 2), 1}, {QPointF(n.x - n.r - gap - w, n.y - h / 2), 2},
                {QPointF(n.x + d, n.y + d + gap), 1}, {QPointF(n.x - d - w, n.y + d + gap), 2},
                {QPointF(n.x + d, n.y - d - gap - h), 1}, {QPointF(n.x - d - w, n.y - d - gap - h), 2},
            };
            for (const std::pair<QPointF, int>& candidate: candidates) {
                const QRectF wanted(candidate.first.x(), candidate.first.y(), w, h);
                if (!isFree(wanted)) continue;
                box = wanted;
                side = candidate.second;
                title = wording.title;
                sub = wording.sub;
                placed = true;
                break;
            }
            if (placed) break;
        }
        if (!placed && !n.pinned) continue;     // no room: no label (the tooltip of the node has it)
        if (!placed) {                          // the node shown: below it, on its plate, over what is there
            title = n.title;
            sub = n.sub;
            const double w = std::max(boldMetrics.horizontalAdvance(title), plainMetrics.horizontalAdvance(sub)) + 8;
            box = QRectF(n.x - w / 2, n.y + n.r + gap, w, boldMetrics.height() + plainMetrics.height() + 4);
            side = 0;
        }
        add(box);
        QColor plate(QString::fromStdString(st.bg));
        plate.setAlpha(204);
        QGraphicsRectItem* back = this->_scene.addRect(box, QPen(Qt::NoPen), QBrush(plate));
        back->setZValue(2);
        back->setData(0, n.id);
        const std::function<double(const double)> at = [&](const double width) {return side == 0 ? box.center().x() - width / 2 : side == 1 ? box.left() + 4 : box.right() - 4 - width;};
        QGraphicsSimpleTextItem* name = this->_scene.addSimpleText(title, bold);
        name->setBrush(QColor(QString::fromStdString(st.text)));
        name->setPos(at(name->boundingRect().width()), box.top() + 2);
        name->setZValue(3);
        name->setData(0, n.id);
        if (!sub.isEmpty()) {
            QGraphicsSimpleTextItem* state = this->_scene.addSimpleText(sub);
            state->setBrush(QColor(QString::fromStdString(st.muted)));
            state->setPos(at(state->boundingRect().width()), box.top() + 2 + boldMetrics.height());
            state->setZValue(3);
            state->setData(0, n.id);
        }
    }
}

void cluster::gui_ui::HubView::populateTree_(const std::vector<cluster::Snapshot>& sessions, const cluster::Style& st, const cluster::Taxonomy& taxonomy,
    const std::vector<cluster::SessionSpec>& archivedSpecs)
{
    // global at the root, then the categories / tags (the taxonomy, colored like their chips, with the number of sessions below), then the sessions as
    // leaves; left to right, a column per depth as wide as its widest node (no text over another); a folded node shows its count only
    this->_mark = nullptr; // removed with the scene
    this->_scene.clear();
    this->_scene.setBackgroundBrush(QColor(QString::fromStdString(st.bg)));
    struct Item {
        const cluster::Snapshot* snap = nullptr;
        const cluster::SessionSpec* spec = nullptr;
        bool archived = false;
    };
    const cluster::Snapshot* global = nullptr;
    std::vector<Item> items;
    for (const cluster::Snapshot& s: sessions) {
        if (s.spec.id == GLOBAL_ID) global = &s;
        else items.push_back({&s, &s.spec, false});
    }
    if (this->archived)
        for (const cluster::SessionSpec& spec: archivedSpecs)
            items.push_back({nullptr, &spec, true});
    std::set<std::string> names;
    for (const std::string& node: taxonomy.nodes()) {
        names.insert(node);
        if (!taxonomy.parent(node).empty()) names.insert(taxonomy.parent(node));
    }
    for (const Item& item: items) {
        if (!item.spec->category.empty()) names.insert(item.spec->category);
        names.insert(item.spec->tags.begin(), item.spec->tags.end());
    }
    std::map<std::string, std::vector<std::string>> kids;       // a node -> the nodes under it (sorted)
    for (const std::string& node: names)
        kids[taxonomy.parent(node)].push_back(node);
    std::map<std::string, std::vector<const Item*>> own;        // a node -> the sessions hanging directly under it ("": under global)
    std::map<std::string, std::vector<const Item*>> sub;        // a session -> the sessions of its tree under it (a sub-global's)
    std::vector<const Item*> others;                            // the other globals: a tree each, below the primary's
    std::vector<const Item*> annexes;                           // the annexes: a group of their own, at the bottom
    std::set<std::string> present;
    for (const Item& item: items)
        present.insert(item.spec->id);
    for (const Item& item: items) {
        const cluster::SessionKind kind = cluster::kind_of(*item.spec);
        if (kind == cluster::SessionKind::Global) {
            others.push_back(&item);
            continue;
        }
        if (kind == cluster::SessionKind::Annex || (item.spec->parent != GLOBAL_ID && !present.contains(item.spec->parent))) {
            annexes.push_back(&item);
            continue;
        }
        if (item.spec->parent != GLOBAL_ID) {
            sub[item.spec->parent].push_back(&item);
            continue;
        }
        std::set<std::string> labels;
        if (this->byTags) {
            if (!item.spec->category.empty()) labels.insert(item.spec->category);
            labels.insert(item.spec->tags.begin(), item.spec->tags.end());
        } else if (!cluster::Taxonomy::primary(*item.spec).empty()) {
            labels.insert(cluster::Taxonomy::primary(*item.spec));
        }
        if (labels.empty()) labels.insert(std::string());
        for (const std::string& label: labels)
            own[label].push_back(&item);
    }
    const std::function<void(const std::string&, std::set<std::string>&, const int)> collect = [&](const std::string& name, std::set<std::string>& ids, const int depth) {
        if (depth > 40) return;
        for (const Item* item: own[name])
            ids.insert(item->spec->id);
        for (const std::string& child: kids[name])
            collect(child, ids, depth + 1);
    };
    const std::function<std::size_t(const std::string&)> below = [&](const std::string& name) {
        std::set<std::string> ids;
        collect(name, ids, 0);
        return ids.size();
    };
    std::string focusNode = this->focus;
    if (!focusNode.empty() && !names.contains(focusNode)) focusNode.clear();
    QFont bold;
    bold.setBold(true);
    const QFontMetricsF boldMetrics(bold);
    struct Node {
        int kind = 0;               // 0: the root (global), 1: a category / tag, 2: a session, 3: the group of the annexes
        std::string name;
        const Item* item = nullptr;
        bool top = false;           // the node in focus (the root of the graph)
        bool has = false;           // something under it
        int depth = 0;
        double y = 0;
        double w = 0;               // its whole width, the fold mark included
        double pw = 0;              // the width of its pill
        QString text;
        std::vector<std::size_t> children;
    };
    std::vector<Node> nodes;
    const std::function<std::size_t(const int, const std::string&, const Item*, const int)> grow =
        [&](const int kind, const std::string& name, const Item* item, const int depth) -> std::size_t {
        const std::size_t index = nodes.size();
        nodes.emplace_back();
        nodes[index].kind = kind;
        nodes[index].name = name;
        nodes[index].item = item;
        nodes[index].depth = depth;
        if (kind == 2) {
            nodes[index].text = QString::fromStdString(cluster::one_line(item->spec->name, 28) + (item->archived ? " (archived)" : ""));
            nodes[index].w = 26 + boldMetrics.horizontalAdvance(nodes[index].text) + 8;
            if (depth > 40) return index;
            std::vector<std::size_t> children; // its sessions in the tree (a sub-global, another global)
            for (const Item* leaf: sub[item->spec->id])
                children.push_back(grow(2, leaf->spec->name, leaf, depth + 1));
            nodes[index].children = children;
            return index;
        }
        if (kind == 3) {
            nodes[index].text = QString("Annexes · ") + QString::number(annexes.size());
            nodes[index].pw = boldMetrics.horizontalAdvance(nodes[index].text) + 24;
            nodes[index].w = nodes[index].pw;
            std::vector<std::size_t> children;
            for (const Item* leaf: annexes)
                children.push_back(grow(2, leaf->spec->name, leaf, depth + 1));
            nodes[index].children = children;
            return index;
        }
        nodes[index].top = kind == 1 && depth == 0;
        nodes[index].has = !kids[name].empty() || !own[name].empty();
        if (kind == 0) {
            nodes[index].w = 44;
        } else {
            nodes[index].text = QString::fromStdString(cluster::one_line(name, 26)) + " · " + QString::number(below(name));
            nodes[index].pw = boldMetrics.horizontalAdvance(nodes[index].text) + 24;
            nodes[index].w = nodes[index].pw + (nodes[index].has && !nodes[index].top ? 26 : 0);
        }
        if (depth > 40 || (kind == 1 && !nodes[index].top && this->collapsed.contains(name))) return index;
        std::vector<std::size_t> children;
        for (const std::string& child: kids[name])
            if (below(child) > 0) children.push_back(grow(1, child, nullptr, depth + 1));
        for (const Item* leaf: own[name])
            children.push_back(grow(2, leaf->spec->name, leaf, depth + 1));
        nodes[index].children = children;
        return index;
    };
    const std::size_t root = grow(focusNode.empty() ? 0 : 1, focusNode, nullptr, 0);
    std::vector<std::size_t> roots = {root}; // the primary's tree, the other trees below it, the annexes at the bottom
    if (focusNode.empty()) {
        for (const Item* other: others)
            roots.push_back(grow(2, other->spec->name, other, 0));
        if (!annexes.empty()) roots.push_back(grow(3, "", nullptr, 0));
    }
    // the rows: a leaf a row, a node in the middle of its children; the columns: as wide as their widest node
    double row = 0;
    int deepest = 0;
    const std::function<void(const std::size_t)> place = [&](const std::size_t index) {
        deepest = std::max(deepest, nodes[index].depth);
        if (nodes[index].children.empty()) {
            nodes[index].y = row;
            row += 46;
            return;
        }
        for (const std::size_t child: nodes[index].children)
            place(child);
        nodes[index].y = (nodes[nodes[index].children.front()].y + nodes[nodes[index].children.back()].y) / 2;
    };
    for (const std::size_t top: roots) {
        place(top);
        if (top != roots.back()) row += 30; // a gap between two trees
    }
    std::vector<double> width(static_cast<std::size_t>(deepest) + 1, 0.0);
    for (const Node& n: nodes)
        width[static_cast<std::size_t>(n.depth)] = std::max(width[static_cast<std::size_t>(n.depth)], n.w);
    std::vector<double> left(width.size(), 0.0);
    for (std::size_t d = 1; d < width.size(); ++d)
        left[d] = left[d - 1] + width[d - 1] + 56;
    const double ox = -(left.back() + width.back()) / 2;
    const double oy = -std::max(row - 46, 0.0) / 2;
    const std::function<double(const Node&)> X = [&](const Node& n) {return ox + left[static_cast<std::size_t>(n.depth)];};
    const std::function<double(const Node&)> Y = [&](const Node& n) {return oy + n.y;};
    const std::function<QColor(const cluster::Snapshot&)> color = [&st](const cluster::Snapshot& s) {
        return QColor(QString::fromStdString(!s.permissions.empty() ? st.warn : s.state == cluster::State::Working || s.state == cluster::State::Starting ? st.ok
            : s.state == cluster::State::Error ? st.error : cluster::background_busy(s) ? busy_color_(st) : st.muted));
    };
    const QColor surface(QString::fromStdString(st.surface));
    QColor plate(QString::fromStdString(st.bg));
    plate.setAlpha(204);
    const std::function<void(const std::size_t)> draw = [&](const std::size_t index) {
        const Node& n = nodes[index];
        for (const std::size_t childIndex: n.children) {   // the edges first (under the nodes), then the node
            const Node& child = nodes[childIndex];
            const double x1 = X(n) + n.w, y1 = Y(n), x2 = X(child), y2 = Y(child), xm = (x1 + x2) / 2;
            const bool live = child.kind == 2 && child.item->snap != nullptr;
            QPen pen(child.kind == 1 ? QColor(QString::fromStdString(chip_color_(child.name))) : live ? color(*child.item->snap) : QColor(QString::fromStdString(st.border)), 1.6);
            if (child.kind == 2 && (!live || (child.item->snap->state != cluster::State::Working && !cluster::background_busy(*child.item->snap)))) pen.setStyle(Qt::DashLine);
            QPainterPath path(QPointF(x1, y1));
            path.cubicTo(xm, y1, xm, y2, x2, y2);
            this->_scene.addPath(path, pen)->setZValue(0);
            draw(childIndex);
        }
        const double x = X(n), y = Y(n);
        if (n.kind == 0) {
            const QColor c = global != nullptr ? color(*global) : QColor(QString::fromStdString(st.accent));
            QGraphicsEllipseItem* circle = this->_scene.addEllipse(x, y - 22, 44, 44, QPen(c, 2), QBrush(surface));
            circle->setZValue(1);
            circle->setToolTip(global != nullptr ? QString("the global session (click: open it)") : q_(cluster::display_name()));
            const char* face = global == nullptr ? "^_^" : !global->permissions.empty() ? "•_•" : global->state == cluster::State::Working ? ">_<" : global->state == cluster::State::Error ? "o_o" : cluster::background_busy(*global) ? "~_~" : "-_-";
            QGraphicsSimpleTextItem* faceItem = this->_scene.addSimpleText(face, QFont(QFontDatabase::systemFont(QFontDatabase::FixedFont).family(), 10));
            faceItem->setBrush(c);
            faceItem->setPos(x + 22 - faceItem->boundingRect().width() / 2, y - faceItem->boundingRect().height() / 2);
            faceItem->setZValue(2);
            QGraphicsSimpleTextItem* count = this->_scene.addSimpleText(QString("global · ") + QString::number(below("")));
            count->setBrush(QColor(QString::fromStdString(st.muted)));
            count->setPos(x + 22 - count->boundingRect().width() / 2, y + 26);
            count->setZValue(2);
            if (global != nullptr)
                for (QGraphicsItem* item: std::vector<QGraphicsItem*>{circle, faceItem, count})
                    item->setData(0, QString::fromStdString(global->spec.id));
        } else if (n.kind == 3) {
            QPainterPath pill;
            pill.addRoundedRect(QRectF(x, y - 12, n.pw, 24), 12, 12);
            QGraphicsPathItem* shape = this->_scene.addPath(pill, QPen(QColor(QString::fromStdString(st.border)), 1.5), QBrush(surface));
            shape->setZValue(1);
            shape->setToolTip("the annexes: sessions on their own, outside the trees");
            QGraphicsSimpleTextItem* text = this->_scene.addSimpleText(n.text, bold);
            text->setBrush(QColor(QString::fromStdString(st.muted)));
            text->setPos(x + 12, y - text->boundingRect().height() / 2);
            text->setZValue(2);
        } else if (n.kind == 1) {
            const QColor c(QString::fromStdString(chip_color_(n.name)));
            const QString id = QString::fromStdString("label:" + n.name);
            QPainterPath pill;
            pill.addRoundedRect(QRectF(x, y - 12, n.pw, 24), 12, 12);
            QGraphicsPathItem* shape = this->_scene.addPath(pill, n.name == this->filter ? QPen(QColor(QString::fromStdString(st.accent)), 3) : QPen(Qt::NoPen), QBrush(c));
            shape->setZValue(1);
            shape->setData(0, id);
            shape->setCursor(Qt::PointingHandCursor);
            shape->setToolTip(QString::fromStdString(n.name + ": click filters the session list to it and what is below it; right click: set parent, rename, merge, delete; the arrow folds it"));
            QGraphicsSimpleTextItem* text = this->_scene.addSimpleText(n.text, bold);
            text->setBrush(QColor(QString::fromStdString(st.bg)));
            text->setPos(x + 12, y - text->boundingRect().height() / 2);
            text->setZValue(2);
            text->setData(0, id);
            if (n.has && !n.top) {
                const bool folded = this->collapsed.contains(n.name);
                const QString foldId = QString::fromStdString("fold:" + n.name);
                QGraphicsEllipseItem* mark = this->_scene.addEllipse(x + n.pw + 4, y - 9, 18, 18, QPen(QColor(QString::fromStdString(st.border))), QBrush(surface));
                mark->setZValue(1);
                mark->setData(0, foldId);
                mark->setCursor(Qt::PointingHandCursor);
                mark->setToolTip(folded ? "unfold" : "fold");
                QGraphicsSimpleTextItem* arrow = this->_scene.addSimpleText(folded ? "▸" : "▾");
                arrow->setBrush(QColor(QString::fromStdString(st.text)));
                arrow->setPos(x + n.pw + 13 - arrow->boundingRect().width() / 2, y - arrow->boundingRect().height() / 2);
                arrow->setZValue(2);
                arrow->setData(0, foldId);
            }
        } else {
            const Item& item = *n.item;
            const bool live = item.snap != nullptr;
            const QColor c = live ? color(*item.snap) : QColor(QString::fromStdString(st.muted));
            const double opacity = item.archived ? 0.45 : !this->filter.empty() && !taxonomy.under(*item.spec, this->filter, true) ? 0.35 : 1.0;
            const QString id = live ? QString::fromStdString(item.spec->id) : QString();
            QPen pen(c, item.spec->id == this->activeId ? 3.5 : 2);
            if (!live) pen.setStyle(Qt::DotLine);
            QGraphicsEllipseItem* circle = this->_scene.addEllipse(x, y - 9, 18, 18, pen, QBrush(surface));
            QGraphicsEllipseItem* dot = this->_scene.addEllipse(x + 5.5, y - 3.5, 7, 7, QPen(Qt::NoPen), QBrush(c));
            QGraphicsRectItem* back = this->_scene.addRect(QRectF(x + 22, y - 10, boldMetrics.horizontalAdvance(n.text) + 8, 20), QPen(Qt::NoPen), QBrush(plate));
            QGraphicsSimpleTextItem* text = this->_scene.addSimpleText(n.text, bold);
            text->setBrush(QColor(QString::fromStdString(st.text)));
            text->setPos(x + 26, y - text->boundingRect().height() / 2);
            const std::string labels = cluster::label_text(*item.spec);
            for (QGraphicsItem* part: std::vector<QGraphicsItem*>{circle, dot, back, text}) {
                part->setData(0, id);
                part->setOpacity(opacity);
                part->setZValue(part == circle || part == dot ? 1 : 2);
                part->setToolTip(QString::fromStdString(item.spec->name + (item.archived ? " · archived" : " · " + std::string(cluster::state_name(item.snap->state)) + " · " + cluster::short_path(item.spec->cwd))
                    + (labels.empty() ? std::string() : "\n" + labels)));
                if (live) part->setCursor(Qt::PointingHandCursor);
            }
        }
    };
    for (const std::size_t top: roots)
        draw(top);
    this->setSceneRect(QRectF(-1400, -1000, 2800, 2000).united(this->_scene.itemsBoundingRect().adjusted(-100, -100, 100, 100)));
}

void cluster::gui_ui::HubView::populate(const std::vector<cluster::Snapshot>& sessions, const cluster::Style& st, const std::string& active, const cluster::Taxonomy& taxonomy,
    const std::vector<cluster::SessionSpec>& archivedSpecs)
{
    // the graph: always the tree (global, the taxonomy, the sessions - without labels the sessions right under global); the hub: the ring
    // (the two views never the same drawing)
    this->activeId = active;
    if (this->ring) this->populateRing_(sessions, st, active);
    else this->populateTree_(sessions, st, taxonomy, archivedSpecs);
    this->_markColor = QColor(QString::fromStdString(st.accent));
    this->markSelected_();
    if (this->fitPending) { // its first drawing: the whole graph in the view
        this->fitPending = false;
        QTimer::singleShot(0, this, [this]() {this->whole();});
    }
}
