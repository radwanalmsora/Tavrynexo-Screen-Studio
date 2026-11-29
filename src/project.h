#pragma once
static void writeItem(QDataStream &s, QGraphicsItem *i) {
    s << i->rotation() << i->scale() << i->transformOriginPoint() << i->data(4) << i->data(5); s << qint32(i->type()) << i->pos() << i->opacity() << i->data(1) << i->data(2) << (i->graphicsEffect() != nullptr);
    if (auto *t = qgraphicsitem_cast<QGraphicsTextItem*>(i)) s << t->defaultTextColor() << t->font() << t->toPlainText();
    else if (auto *u = qgraphicsitem_cast<QGraphicsSimpleTextItem*>(i)) s << u->brush() << u->font() << u->text();
    else if (auto *p = qgraphicsitem_cast<QGraphicsPixmapItem*>(i)) s << p->pixmap();
    else if (auto *a = dynamic_cast<QAbstractGraphicsShapeItem*>(i)) { s << a->pen() << a->brush();
        if (auto *x = qgraphicsitem_cast<QGraphicsPathItem*>(i)) s << x->path();
        else if (auto *r = qgraphicsitem_cast<QGraphicsRectItem*>(i)) s << r->rect();
        else if (auto *e = qgraphicsitem_cast<QGraphicsEllipseItem*>(i)) s << e->rect();
        else if (auto *g = qgraphicsitem_cast<QGraphicsPolygonItem*>(i)) s << g->polygon(); }
    s << qint32(i->childItems().size()); for (auto *c : i->childItems()) writeItem(s, c);
}
static QGraphicsItem *readItem(QDataStream &s, int depth = 0) {
    qint32 type = 0, n = 0; QPointF pos; qreal op = 1; QVariant d1, d2; bool shadow = false;
    qreal rot = 0, sc = 1; QPointF origin; QVariant d4, d5; s >> rot >> sc >> origin >> d4 >> d5; s >> type >> pos >> op >> d1 >> d2 >> shadow;
    if (s.status() != QDataStream::Ok || depth > 3) return nullptr;
    QGraphicsItem *i = nullptr; QColor c; QFont f; QString t; QPen pen; QBrush br;
    if (type == QGraphicsTextItem::Type) { s >> c >> f >> t; auto *x = new QGraphicsTextItem(t); x->setDefaultTextColor(c); x->setFont(f); i = x; }
    else if (type == QGraphicsSimpleTextItem::Type) { s >> br >> f >> t; auto *x = new QGraphicsSimpleTextItem(t); x->setBrush(br); x->setFont(f); i = x; }
    else if (type == QGraphicsPixmapItem::Type) { QPixmap p; s >> p; i = new QGraphicsPixmapItem(p); }
    else { s >> pen >> br; QAbstractGraphicsShapeItem *a = nullptr;
        if (type == QGraphicsPathItem::Type) { QPainterPath v; s >> v; a = new QGraphicsPathItem(v); }
        else if (type == QGraphicsRectItem::Type) { QRectF v; s >> v; a = new QGraphicsRectItem(v); }
        else if (type == QGraphicsEllipseItem::Type) { QRectF v; s >> v; a = new QGraphicsEllipseItem(v); }
        else if (type == QGraphicsPolygonItem::Type) { QPolygonF v; s >> v; a = new QGraphicsPolygonItem(v); }
        else return nullptr;
        a->setPen(pen); a->setBrush(br); i = a; }
    i->setPos(pos); i->setTransformOriginPoint(origin); i->setRotation(rot); i->setScale(sc); i->setData(4, d4); i->setData(5, d5); i->setOpacity(op); i->setData(1, d1); i->setData(2, d2); if (shadow) i->setGraphicsEffect(new QGraphicsDropShadowEffect);
    s >> n; for (int k = 0; k < n; ++k) { auto *child = readItem(s, depth + 1); if (!child) break; child->setParentItem(i); }
    return i;
}
static void writeList(QDataStream &s, const QList<QGraphicsItem*> &all) {
    QList<QGraphicsItem*> v; for (auto *i : all) if (i->data(0).toBool()) v << i;
    s << qint32(v.size()); for (auto *i : v) writeItem(s, i);
}
static void readList(QDataStream &s, View *view, QPointF offset = QPointF()) {
    qint32 n = 0; s >> n;
    for (int k = 0; k < n; ++k) { auto *i = readItem(s); if (!i) break; view->add(i); i->moveBy(offset.x(), offset.y()); }
}
