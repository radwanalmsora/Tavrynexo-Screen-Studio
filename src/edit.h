#pragma once
class Handle : public QGraphicsEllipseItem { // drag grip with constant on-screen size
public:
    std::function<void(QPointF)> drag;
    explicit Handle(QColor c) : QGraphicsEllipseItem(-7, -7, 14, 14) { setBrush(c); setPen(QPen(Qt::white, 2)); setFlag(ItemIgnoresTransformations); setZValue(1000); hide(); }
    void mousePressEvent(QGraphicsSceneMouseEvent *e) override { e->accept(); }
    void mouseMoveEvent(QGraphicsSceneMouseEvent *e) override { if (drag) drag(e->scenePos()); }
};
static QGraphicsItem *single(QGraphicsScene *s) { auto l = s->selectedItems(); return l.size() == 1 && l[0]->data(0).toBool() ? l[0] : nullptr; }
static void keepCentre(QGraphicsItem *i) { if (i->scale() == 1 && i->rotation() == 0) i->setTransformOriginPoint(i->boundingRect().center()); }
static void bendCurve(QGraphicsItem *i, QPointF control) {
    auto *path = qgraphicsitem_cast<QGraphicsPathItem*>(i); QPolygonF pts = i->data(4).value<QPolygonF>(); if (!path || pts.size() != 3) return;
    pts[1] = control; i->setData(4, QVariant::fromValue(pts)); QPainterPath p(pts[0]); p.quadTo(control, pts[2]); path->setPath(p);
    auto kids = i->childItems();
    for (int k = 0; k < kids.size() && k < 2; ++k) { auto *h = qgraphicsitem_cast<QGraphicsPolygonItem*>(kids[k]); if (!h || h->polygon().isEmpty()) continue;
        QPointF at = pts[k == 0 ? 2 : 0]; QLineF a(at, control); a.setLength(i->data(5).toDouble()); QLineF b = a; a.setAngle(a.angle() + 28); b.setAngle(b.angle() - 28);
        h->setPolygon(QPolygonF({at, a.p2(), b.p2(), at})); }
}
class MiniMap : public QGraphicsView { // quick navigation for large images
    View *target;
public:
    explicit MiniMap(View *v) : QGraphicsView(v), target(v) { setFixedSize(180, 180); setInteractive(false); setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff); hide(); }
    void refresh() { bool big = target->scene() && (target->horizontalScrollBar()->maximum() > 0 || target->verticalScrollBar()->maximum() > 0); setVisible(big); if (!big) return;
        setScene(target->scene()); fitInView(target->sceneRect(), Qt::KeepAspectRatio); move(target->width() - width() - 24, target->height() - height() - 24); viewport()->update(); }
    void drawForeground(QPainter *p, const QRectF &) override { QPen pen(QColor("#ff4757"), 2); pen.setCosmetic(true); p->setPen(pen); p->drawRect(target->mapToScene(target->viewport()->rect()).boundingRect()); }
    void mousePressEvent(QMouseEvent *e) override { target->centerOn(mapToScene(e->pos())); viewport()->update(); }
    void mouseMoveEvent(QMouseEvent *e) override { mousePressEvent(e); }
};
