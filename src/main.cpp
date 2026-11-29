#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <QtWidgets>
#include <memory>
#include <QSvgRenderer>
#include <functional>
#include <cmath>
#include <QPrinter>
#include <QPrintDialog>
static int lang = 0; // ar, en, fr, es, ru
static QString tr5(const char *s) { return QString::fromUtf8(s).split('|').value(lang); }
static QIcon icon(const char *body) {
    QByteArray svg = QByteArray("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#5eead4' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>") + body + "</svg>";
    QPixmap p(64, 64); p.fill(Qt::transparent); QPainter q(&p); QSvgRenderer r(svg); r.render(&q); q.end(); return QIcon(p);
}
#include "recorder.h"
static QRect lastSel; // last selected region, global coordinates
// Full virtual-desktop overlay for region selection
class Overlay : public QWidget {
    QPixmap shot; QPoint a, b; bool drag = false; std::function<void(QPixmap)> done;
public:
    Overlay(QPixmap s, QRect geo, std::function<void(QPixmap)> f) : shot(s), done(f) {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
        setAttribute(Qt::WA_DeleteOnClose); if (auto *sc = QGuiApplication::screenAt(geo.center())) setScreen(sc); setGeometry(geo); setMouseTracking(true);
        setCursor(Qt::CrossCursor); show(); activateWindow(); setFocus();
    }
    QRect src(QRect r) const { double x = double(shot.width()) / width(), y = double(shot.height()) / height();
        return QRect(qRound(r.x()*x), qRound(r.y()*y), qRound(r.width()*x), qRound(r.height()*y)); }
    void enterEvent(QEnterEvent *) override { activateWindow(); setFocus(); update(); }
    void leaveEvent(QEvent *) override { update(); }
    void finish(QPixmap p) { auto f = done; close(); f(p); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.drawPixmap(rect(), shot); p.fillRect(rect(), QColor(0,0,0,90));
        QPoint c = mapFromGlobal(QCursor::pos()); QRect sel = QRect(a, b).normalized();
        if (drag) { p.drawPixmap(sel, shot, src(sel)); p.setPen(QPen(QColor("#5eead4"), 2)); p.drawRect(sel); }
        p.setPen(QColor("#5eead4")); p.drawLine(0, c.y(), width(), c.y()); p.drawLine(c.x(), 0, c.x(), height());
        QSize s = src(sel).size();
        QString t = drag ? QString("%1 × %2").arg(s.width()).arg(s.height()) : QString("%1, %2   [C] color  [Esc]").arg(c.x()).arg(c.y());
        QRect box(c + QPoint(14, 14), QSize(210, 26)); p.fillRect(box, QColor("#10183d")); p.setPen(Qt::white); p.drawText(box, Qt::AlignCenter, t);
    }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() != Qt::LeftButton) return finish(QPixmap()); a = b = e->pos(); drag = true; }
    void mouseMoveEvent(QMouseEvent *e) override { b = e->pos(); update(); }
    void mouseReleaseEvent(QMouseEvent *) override { if (!drag) return; QRect r = QRect(a, b).normalized();
        if (r.width() > 2 && r.height() > 2) { lastSel = r.translated(geometry().topLeft()); finish(shot.copy(src(r))); } else { drag = false; update(); } }
    void keyPressEvent(QKeyEvent *e) override {
        int k = e->key(); QPoint d(k == Qt::Key_Right ? 1 : k == Qt::Key_Left ? -1 : 0, k == Qt::Key_Down ? 1 : k == Qt::Key_Up ? -1 : 0);
        if (!d.isNull()) QCursor::setPos(QCursor::pos() + d);
        else if (k == Qt::Key_Escape) finish(QPixmap());
        else if (k == Qt::Key_C) { QPoint c = src(QRect(mapFromGlobal(QCursor::pos()), QSize(1,1))).topLeft();
            QApplication::clipboard()->setText(shot.toImage().pixelColor(c).name()); }
    }
};
enum Tool { Select, Pencil, Marker, Blur, Arrow, Text, Number, Rect, Oval, Eraser, Curve, Fill };
class View : public QGraphicsView {
    QGraphicsItem *cur = nullptr; QPointF a; QPainterPath path;
public:
    Tool tool = Select; QColor color{"#ff4757"}; int w = 4; Qt::PenStyle dash = Qt::SolidLine; qreal alpha = 1; bool shadow = false; int tip = 10; int ends = 0; // 0 end, 1 start, 2 both
    static void paint(QGraphicsItem *i, QColor c) {
        if (auto *t = qgraphicsitem_cast<QGraphicsTextItem*>(i)) t->setDefaultTextColor(c);
        else if (auto *s = dynamic_cast<QAbstractGraphicsShapeItem*>(i)) { if (!i->data(1).toBool() && !i->data(2).toBool()) { QPen p = s->pen(); QColor n = c; n.setAlpha(p.color().alpha()); p.setColor(n); s->setPen(p); for (auto *k : i->childItems()) paint(k, c); }
            if (s->brush().style() != Qt::NoBrush) s->setBrush(c); } }
    void each(std::function<void(QGraphicsItem*)> f) { if (scene()) for (auto *i : scene()->selectedItems()) f(i); }
    void pens(std::function<void(QPen&)> f) { each([&](QGraphicsItem *i) { auto *s = dynamic_cast<QAbstractGraphicsShapeItem*>(i); if (s && !i->data(1).toBool() && !i->data(2).toBool()) { QPen p = s->pen(); f(p); s->setPen(p); } }); }
    void fill(QPoint at) {
        QImage img(sceneRect().size().toSize(), QImage::Format_ARGB32); img.fill(Qt::white); { QPainter p(&img); scene()->render(&p); }
        if (!img.rect().contains(at)) return;
        QImage out(img.size(), QImage::Format_ARGB32); out.fill(Qt::transparent); QRgb t = img.pixel(at); QList<QPoint> st{at};
        while (!st.isEmpty()) { QPoint q = st.takeLast(); if (!img.rect().contains(q) || qAlpha(out.pixel(q))) continue; QRgb c = img.pixel(q);
            if (qAbs(qRed(c)-qRed(t)) > 24 || qAbs(qGreen(c)-qGreen(t)) > 24 || qAbs(qBlue(c)-qBlue(t)) > 24) continue;
            out.setPixel(q, color.rgb()); st << q + QPoint(1,0) << q - QPoint(1,0) << q + QPoint(0,1) << q - QPoint(0,1); }
        add(new QGraphicsPixmapItem(QPixmap::fromImage(out))); }
    View() { setRenderHint(QPainter::Antialiasing); setBackgroundBrush(QColor("#11131c")); }
    QHash<QGraphicsScene*, QList<QGraphicsItem*>> trash;
    void redo() { if (scene() && !trash[scene()].isEmpty()) scene()->addItem(trash[scene()].takeLast()); }
    void add(QGraphicsItem *i) { qDeleteAll(trash.take(scene())); i->setFlags(QGraphicsItem::ItemIsMovable | QGraphicsItem::ItemIsSelectable); i->setData(0, true); i->setZValue(1); scene()->addItem(i); }
    void undo() { if (!scene()) return; for (auto *i : scene()->items(Qt::DescendingOrder)) if (i->data(0).toBool()) { scene()->removeItem(i); trash[scene()] << i; break; } }
    void mousePressEvent(QMouseEvent *e) override {
        if (!scene() || tool == Select || e->button() != Qt::LeftButton) return QGraphicsView::mousePressEvent(e);
        a = mapToScene(e->pos()); QPen pen(color, w, dash, Qt::RoundCap, Qt::RoundJoin);
        if (tool == Pencil || tool == Marker) { if (tool == Marker) pen = QPen(QColor(255,230,0,100), w*5, Qt::SolidLine, Qt::FlatCap);
            path = QPainterPath(a); auto *i = new QGraphicsPathItem(path); i->setPen(pen); add(i); cur = i; }
        else if (tool == Arrow) { auto *i = new QGraphicsPathItem; i->setPen(pen); i->setBrush(color); add(i); cur = i; }
        else if (tool == Curve) { auto *i = new QGraphicsPathItem; i->setPen(pen); for (int k = 0; k < 2; ++k) { auto *h = new QGraphicsPolygonItem(i); h->setPen(pen); h->setBrush(color); } add(i); cur = i; }
        else if (tool == Rect || tool == Blur) { auto *i = new QGraphicsRectItem(QRectF(a, a)); i->setPen(tool == Blur ? QPen(Qt::white, 1, Qt::DashLine) : pen); add(i); cur = i; }
        else if (tool == Oval) { auto *i = new QGraphicsEllipseItem(QRectF(a, a)); i->setPen(pen); add(i); cur = i; }
        else if (tool == Text) { QString s = QInputDialog::getMultiLineText(this, "Tavrynexo", "✎");
            if (!s.isEmpty()) { auto *i = new QGraphicsTextItem(s); i->setDefaultTextColor(color); i->setFont(QFont("Segoe UI", 12 + w*2, QFont::Bold)); i->setPos(a); add(i); } }
        else if (tool == Number) { int n = 1; for (auto *i : scene()->items()) if (i->data(1).toBool()) ++n;
            qreal r = 14 + w; auto *c = new QGraphicsEllipseItem(-r, -r, 2*r, 2*r); c->setBrush(color); c->setPen(QPen(Qt::white, 2)); c->setData(1, true);
            auto *t = new QGraphicsSimpleTextItem(label(n), c); t->setBrush(Qt::white); t->setFont(QFont("Segoe UI", int(r*.7), QFont::Bold));
            t->setPos(-t->boundingRect().center()); c->setPos(a); add(c); }
        else if (tool == Fill) fill(a.toPoint());
        else if (tool == Eraser) { for (auto *i : items(e->pos())) { auto *top = i->topLevelItem(); if (top->data(0).toBool()) { delete top; break; } } }
    }
    QPolygonF headAt(QPointF at, QPointF from) const { QLineF s1(at, from); s1.setLength(tip + w*3); QLineF s2 = s1; s1.setAngle(s1.angle()+28); s2.setAngle(s2.angle()-28);
        QPolygonF h; h << at << s1.p2() << s2.p2() << at; return h; }
    int numStyle = 0; std::function<void(QPixmap)> openImage;
    QString label(int n) const {
        if (numStyle == 1 || numStyle == 2) return QString(QChar((numStyle == 1 ? 'A' : 'a') + (n - 1) % 26));
        if (numStyle == 3) { QString r; const std::pair<int, const char*> t[] = {{100,"C"},{90,"XC"},{50,"L"},{40,"XL"},{10,"X"},{9,"IX"},{5,"V"},{4,"IV"},{1,"I"}}; for (auto &x : t) while (n >= x.first) { r += x.second; n -= x.first; } return r; }
        QString r = QString::number(n); if (numStyle == 4) for (QChar &c : r) c = QChar(0x0660 + c.digitValue()); return r; }
    static bool droppable(const QMimeData *m) { return m->hasUrls() || m->hasImage(); }
    void dragEnterEvent(QDragEnterEvent *e) override { if (droppable(e->mimeData())) e->acceptProposedAction(); }
    void dragMoveEvent(QDragMoveEvent *e) override { if (droppable(e->mimeData())) e->acceptProposedAction(); }
    void dropEvent(QDropEvent *e) override {
        QList<QPixmap> list; for (const QUrl &u : e->mimeData()->urls()) list << QPixmap(u.toLocalFile());
        if (list.isEmpty() && e->mimeData()->hasImage()) list << QPixmap::fromImage(qvariant_cast<QImage>(e->mimeData()->imageData()));
        QPointF at = mapToScene(e->position().toPoint());
        for (QPixmap p : list) { if (p.isNull()) continue; p.setDevicePixelRatio(1); if (scene()) { auto *i = new QGraphicsPixmapItem(p); i->setPos(at); add(i); at += QPointF(24, 24); } else if (openImage) openImage(p); }
        e->acceptProposedAction(); }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        for (auto *i : items(e->pos())) if (auto *t = qgraphicsitem_cast<QGraphicsTextItem*>(i)) { if (!t->topLevelItem()->data(0).toBool()) continue; bool ok;
            QString s = QInputDialog::getMultiLineText(this, "Tavrynexo", "✎", t->toPlainText(), &ok); if (ok && !s.isEmpty()) { t->setPlainText(s);
                if (auto *box = qgraphicsitem_cast<QGraphicsRectItem*>(t->parentItem())) box->setRect(t->boundingRect().adjusted(-8, -8, 8, 8)); } return; }
        QGraphicsView::mouseDoubleClickEvent(e); }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!cur) return QGraphicsView::mouseMoveEvent(e);
        QPointF b = mapToScene(e->pos());
        if (tool == Pencil || tool == Marker) { path.lineTo(b); static_cast<QGraphicsPathItem*>(cur)->setPath(path); }
        else if (tool == Arrow) { double len = tip + w*3; QLineF line(a, b); double t = qMin(0.5, len*.7 / qMax(1.0, line.length()));
            QPainterPath p(ends != 0 ? line.pointAt(t) : a); p.lineTo(ends != 1 ? line.pointAt(1 - t) : b);
            if (ends != 1) p.addPolygon(headAt(b, a)); if (ends != 0) p.addPolygon(headAt(a, b)); static_cast<QGraphicsPathItem*>(cur)->setPath(p); }
        else if (tool == Curve) { QPointF d = b - a, m = (a + b) / 2 + QPointF(d.y(), -d.x()) * 0.3; QPainterPath p(a); p.quadTo(m, b); static_cast<QGraphicsPathItem*>(cur)->setPath(p); cur->setData(4, QVariant::fromValue(QPolygonF({a, m, b}))); cur->setData(5, double(tip + w*3));
            auto kids = cur->childItems(); static_cast<QGraphicsPolygonItem*>(kids[0])->setPolygon(ends != 1 ? headAt(b, m) : QPolygonF());
            static_cast<QGraphicsPolygonItem*>(kids[1])->setPolygon(ends != 0 ? headAt(a, m) : QPolygonF()); }
        else if (tool == Oval) static_cast<QGraphicsEllipseItem*>(cur)->setRect(QRectF(a, b).normalized());
        else static_cast<QGraphicsRectItem*>(cur)->setRect(QRectF(a, b).normalized());
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (cur && tool == Blur) { QRect r = static_cast<QGraphicsRectItem*>(cur)->rect().toRect().intersected(sceneRect().toRect()); delete cur;
            if (r.width() > 3 && r.height() > 3) { QImage img(r.size(), QImage::Format_ARGB32); img.fill(Qt::white); QPainter p(&img); scene()->render(&p, img.rect(), r); p.end();
                img = img.scaled(qMax(1, r.width()/14), qMax(1, r.height()/14), Qt::IgnoreAspectRatio, Qt::SmoothTransformation).scaled(r.size());
                auto *i = new QGraphicsPixmapItem(QPixmap::fromImage(img)); i->setPos(r.topLeft()); add(i); } }
        if (cur && tool != Blur) { cur->setOpacity(alpha); if (shadow) cur->setGraphicsEffect(new QGraphicsDropShadowEffect); }
        cur = nullptr; QGraphicsView::mouseReleaseEvent(e);
    }
    void wheelEvent(QWheelEvent *e) override { if (e->modifiers() & Qt::ControlModifier) { double f = e->angleDelta().y() > 0 ? 1.15 : 1/1.15; scale(f, f); } else QGraphicsView::wheelEvent(e); }
};
#include "project.h"
#include "tools.h"
#include "video.h"
#include "pro.h"
#include "edit.h"
class Main : public QMainWindow {
    View *view = new View; QListWidget *strip = new QListWidget; QList<QGraphicsScene*> scenes;
    QList<std::pair<QAction*, const char*>> texts; QSettings cfg{"Tavrynexo", "ScreenStudio"};
    QAction *act(QToolBar *bar, const char *names, const char *svg, std::function<void()> f, QKeySequence k = QKeySequence()) {
        QAction *x = bar->addAction(icon(svg), QString()); x->setShortcut(k); texts.append({x, names}); connect(x, &QAction::triggered, this, f); return x; }
    void retranslate() { for (auto &t : texts) { t.first->setText(tr5(t.second)); t.first->setToolTip(tr5(t.second)); } for (auto &l : labels) l.first->setText(tr5(l.second)); qApp->setLayoutDirection(lang == 0 ? Qt::RightToLeft : Qt::LeftToRight); }
    void addShot(QPixmap p) {
        if (p.isNull()) return; p.setDevicePixelRatio(1);
        auto *s = new QGraphicsScene(this); s->addPixmap(p); s->setSceneRect(p.rect()); scenes << s; watch(s);
        strip->addItem(new QListWidgetItem(QIcon(p), QString("%1×%2").arg(p.width()).arg(p.height()))); strip->setCurrentRow(scenes.size() - 1);
    }
    void capture(bool region, int delay = 300) {
        hide();
        QTimer::singleShot(delay, this, [this, region] {
            const auto screens = QGuiApplication::screens(); QList<QPixmap> shots; QRect all;
            for (auto *s : screens) { QPixmap g = s->grabWindow(0); g.setDevicePixelRatio(1); shots << g; all = all.united(QRect(s->geometry().topLeft(), g.size())); }
            if (!region) { QPixmap full(all.size()); full.fill(Qt::black); { QPainter p(&full); for (int k = 0; k < shots.size(); ++k) p.drawPixmap(screens[k]->geometry().topLeft() - all.topLeft(), shots[k]); } show(); addShot(full); return; }
            auto open = std::make_shared<QList<QPointer<QWidget>>>();
            std::function<void(QPixmap)> done = [this, open](QPixmap r) { for (auto &o : *open) if (o) o->close(); if (scrolling && !r.isNull()) { scrolling = false; QCursor::setPos(lastSel.center());
                QTimer::singleShot(500, this, [this]{ QImage first = frame(); scrollStep(first, first, 0); }); return; } scrolling = false; show(); addShot(r); };
            for (int k = 0; k < shots.size(); ++k) *open << new Overlay(shots[k], screens[k]->geometry(), done);
        });
    }
    QImage output() { auto *s = view->scene(); if (!s) return QImage(); s->clearSelection(); QImage i(s->sceneRect().size().toSize(), QImage::Format_ARGB32); i.fill(Qt::white); QPainter p(&i); s->render(&p); return i; }
    QByteArray clip;
    void extras() {
        addToolBarBreak(); auto *bar = addToolBar("extra"); bar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        act(bar, "حفظ المشروع|Save project|Enregistrer projet|Guardar proyecto|Сохранить проект", "<path d='M3 6h6l2 2h10v11H3zM12 11v6M9 14l3 3 3-3'/>", [this]{
            QString f = QFileDialog::getSaveFileName(this, QString(), "project.tvx", "Tavrynexo (*.tvx)"); if (!f.isEmpty() && !writeProject(f)) QMessageBox::warning(this, "Tavrynexo", f); });
        act(bar, "فتح مشروع|Open project|Ouvrir projet|Abrir proyecto|Открыть проект", "<path d='M3 6h6l2 2h10v11H3zM12 17v-6M9 14l3-3 3 3'/>", [this]{
            QString f = QFileDialog::getOpenFileName(this, QString(), QString(), "Tavrynexo (*.tvx)"); if (!f.isEmpty() && !readProject(f)) QMessageBox::warning(this, "Tavrynexo", f); });
        act(bar, "نسخ العناصر|Copy items|Copier éléments|Copiar elementos|Копировать объекты", "<circle cx='8' cy='8' r='5'/><rect x='10' y='10' width='10' height='10'/>", [this]{
            if (!view->scene()) return; clip.clear(); QDataStream s(&clip, QIODevice::WriteOnly); writeList(s, view->scene()->selectedItems()); }, QKeySequence("Ctrl+Shift+C"));
        act(bar, "لصق العناصر|Paste items|Coller éléments|Pegar elementos|Вставить объекты", "<path d='M9 4H5v17h14V4h-4M9 2h6v4H9zM12 10v7M8.500 13.500h7'/>", [this]{
            if (!view->scene() || clip.isEmpty()) return; QDataStream s(clip); readList(s, view, QPointF(15, 15)); }, QKeySequence("Ctrl+Shift+V"));
        act(bar, "تدوير|Rotate|Pivoter|Girar|Повернуть", "<path d='M20 12a8 8 0 11-3-6M17 2v5h-5'/>", [this]{ QImage i = output(); if (!i.isNull()) addShot(QPixmap::fromImage(i.transformed(QTransform().rotate(90)))); });
        act(bar, "قلب|Flip|Miroir|Voltear|Отразить", "<path d='M12 3v18M9 7l-6 10h6zM15 7l6 10h-6z'/>", [this]{ QImage i = output(); if (!i.isNull()) addShot(QPixmap::fromImage(i.mirrored(true, false))); });
        act(bar, "تصغير 50%|Resize 50%|Réduire 50%|Reducir 50%|Уменьшить 50%", "<path d='M4 4h16v16H4zM4 12h8v8'/>", [this]{ QImage i = output(); if (!i.isNull()) addShot(QPixmap::fromImage(i.scaled(i.size() / 2, Qt::KeepAspectRatio, Qt::SmoothTransformation))); });
        act(bar, "قص المحدد|Crop to selection|Rogner|Recortar|Обрезать", "<path d='M7 2v15h15M2 7h15v15'/>", [this]{ if (!view->scene()) return; auto sel = view->scene()->selectedItems(); if (sel.isEmpty()) return;
            auto *i = sel.first(); QRect r = i->sceneBoundingRect().toRect(); i->hide(); QImage img = output(); i->show(); addShot(QPixmap::fromImage(img.copy(r.intersected(img.rect())))); });
        act(bar, "ملاحظة|Note|Note|Nota|Заметка", "<path d='M4 4h16v11l-5 5H4zM15 20v-5h5M8 9h8'/>", [this]{ if (!view->scene()) return; QString t = QInputDialog::getMultiLineText(this, "Tavrynexo", "✎"); if (t.isEmpty()) return;
            auto *tx = new QGraphicsTextItem(t); tx->setDefaultTextColor(Qt::black); tx->setFont(QFont("Segoe UI", 16));
            auto *box = new QGraphicsRectItem(tx->boundingRect().adjusted(-8, -8, 8, 8)); box->setBrush(QColor("#fde68a")); box->setData(2, true); tx->setParentItem(box); box->setPos(view->mapToScene(view->viewport()->rect().center())); view->add(box); });
        auto *st = act(bar, "ملصقات|Stickers|Autocollants|Pegatinas|Стикеры", "<circle cx='12' cy='12' r='9'/><path d='M8 14q4 4 8 0M9 9h.1M15 9h.1'/>", []{});
        auto *menu = new QMenu(this); for (const char *e : {"✅", "❌", "⭐", "⚠️", "❤️", "👍", "🔥", "💡", "📌", "👉"}) { QString face = QString::fromUtf8(e); menu->addAction(face, this, [this, face]{ if (!view->scene()) return;
            auto *i = new QGraphicsTextItem(face); i->setFont(QFont("Segoe UI Emoji", 48)); i->setPos(view->mapToScene(view->viewport()->rect().center())); view->add(i); }); }
        connect(st, &QAction::triggered, this, [menu]{ menu->popup(QCursor::pos()); });
        auto *mon = act(bar, "مراقبة الحافظة|Watch clipboard|Surveiller presse-papiers|Vigilar portapapeles|Следить за буфером", "<path d='M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12z'/><circle cx='12' cy='12' r='3'/>", []{}); mon->setCheckable(true);
        connect(QApplication::clipboard(), &QClipboard::dataChanged, this, [this, mon]{ auto *c = QApplication::clipboard(); if (mon->isChecked() && !c->ownsClipboard()) addShot(c->pixmap()); });
    }
    HotKeys hk;
    void moreTools() {
        auto *tip = new QSpinBox; tip->setRange(4, 80); tip->setValue(10); tip->setPrefix("▶ "); addToolBarBreak();
        auto *bar = addToolBar("more"); bar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon); findChild<QToolBar*>("props")->addWidget(tip);
        connect(tip, &QSpinBox::valueChanged, this, [this](int v){ view->tip = v; });
        act(bar, "إدراج صورة|Insert image|Insérer image|Insertar imagen|Вставить изображение", "<rect x='3' y='4' width='18' height='16' rx='2'/><path d='M3 17l5-5 4 4 3-3 6 6'/>", [this]{ if (!view->scene()) return;
            QPixmap p(QFileDialog::getOpenFileName(this, QString(), QString(), "Images (*.png *.jpg *.bmp *.svg)")); if (p.isNull()) return; p.setDevicePixelRatio(1);
            auto *i = new QGraphicsPixmapItem(p); i->setPos(view->mapToScene(view->viewport()->rect().center()) - QPointF(p.width()/2.0, p.height()/2.0)); view->add(i); });
        act(bar, "كولاج|Collage|Collage|Collage|Коллаж", "<path d='M3 3h8v11H3zM13 3h8v6h-8zM13 11h8v10h-8zM3 16h8v5H3z'/>", [this]{ int n = scenes.size(); if (n < 2) return;
            QList<QImage> v; QSize cell; for (auto *sc : scenes) { sc->clearSelection(); QImage i(sc->sceneRect().size().toSize(), QImage::Format_ARGB32); i.fill(Qt::white); { QPainter p(&i); sc->render(&p); } v << i; cell = cell.expandedTo(i.size()); }
            int cols = int(std::ceil(std::sqrt(double(n)))), rows = (n + cols - 1) / cols, gap = 20;
            QImage all(cols*(cell.width()+gap)+gap, rows*(cell.height()+gap)+gap, QImage::Format_ARGB32); if (all.isNull()) return; all.fill(Qt::white); { QPainter p(&all);
            for (int k = 0; k < n; ++k) p.drawImage(gap + (k%cols)*(cell.width()+gap) + (cell.width()-v[k].width())/2, gap + (k/cols)*(cell.height()+gap) + (cell.height()-v[k].height())/2, v[k]); }
            addShot(QPixmap::fromImage(all)); });
        act(bar, "لقطات متتالية|Burst capture|Rafale|Ráfaga|Серия снимков", "<path d='M8 8h13v12H8zM5 16V5h12M2 13V2h12'/>", [this]{ bool ok; int n = QInputDialog::getInt(this, "Tavrynexo", "× (2 s)", 5, 2, 30, 1, &ok);
            if (ok) for (int k = 0; k < n; ++k) QTimer::singleShot(k * 2000, this, [this]{ capture(false); }); });
        auto pick = [this]{ QString p = QFileDialog::getOpenFileName(this, QString(), "C:/Program Files", "Programs (*.exe)"); if (!p.isEmpty()) cfg.setValue("editor", p); };
        act(bar, "فتح في محرر خارجي|External editor|Éditeur externe|Editor externo|Внешний редактор", "<path d='M14 3h7v7M21 3l-9 9M19 14v7H3V5h7'/>", [this, pick]{ QImage i = output(); if (i.isNull()) return;
            if (!QFile::exists(cfg.value("editor").toString())) pick(); QString exe = cfg.value("editor").toString(), f = QDir::temp().filePath("tavrynexo_edit.png");
            if (!exe.isEmpty() && i.save(f)) QProcess::startDetached(exe, {f}); });
        act(bar, "اختيار المحرر|Choose editor|Choisir l’éditeur|Elegir editor|Выбрать редактор", "<circle cx='12' cy='12' r='3'/><path d='M12 2v4M12 18v4M2 12h4M18 12h4M5 5l3 3M16 16l3 3M19 5l-3 3M8 16l-3 3'/>", pick);
        auto *fb = new FloatBar; for (int k : {0, 1, 10}) fb->addAction(texts[k].first);
        auto *fl = act(bar, "الشريط العائم|Floating bar|Barre flottante|Barra flotante|Плавающая панель", "<rect x='2' y='8' width='20' height='8' rx='4'/><path d='M7 12h.1M12 12h.1M17 12h.1'/>", []{}); fl->setCheckable(true);
        connect(fl, &QAction::toggled, this, [fb](bool on){ fb->setVisible(on); if (on) SetWindowDisplayAffinity(reinterpret_cast<HWND>(fb->winId()), 0x11); });
        auto *ring = new Bubble; ring->resize(60, 60); auto *cap = new Bubble; cap->resize(420, 60); auto *poll = new QTimer(this);
        connect(poll, &QTimer::timeout, this, [ring, cap, was = false]() mutable {
            bool click = (GetAsyncKeyState(1) | GetAsyncKeyState(2)) & 0x8000; if (click && !was) { ring->move(QCursor::pos() - QPoint(30, 30)); ring->flash(350); } was = click;
            QString k = pressedKeys(); if (k.isEmpty()) return; auto *s = QGuiApplication::screenAt(QCursor::pos()); if (!s) return;
            cap->text = k; cap->move(s->availableGeometry().center().x() - 210, s->availableGeometry().bottom() - 100); cap->flash(1200); });
        auto *fx = act(bar, "تأثيرات النقر والمفاتيح|Click & key effects|Effets clic et touches|Efectos de clic y teclas|Эффекты мыши и клавиш", "<path d='M9 9l11 4-5 2-2 5zM9 2v3M2 9h3M4 4l2 2'/>", []{}); fx->setCheckable(true);
        connect(fx, &QAction::toggled, this, [poll, ring, cap](bool on){ if (on) poll->start(20); else { poll->stop(); ring->hide(); cap->hide(); } });
        hk.hwnd = reinterpret_cast<HWND>(winId()); qApp->installNativeEventFilter(&hk);
        const QStringList defaults{"Ctrl+Alt+R", "Ctrl+Alt+F", "Ctrl+Alt+V"}; const QList<int> ids{0, 1, 10};
        for (int k = 0; k < 3; ++k) hk.set(k, QKeySequence(cfg.value(QString("hk%1").arg(k), defaults[k]).toString()), texts[ids[k]].first);
        act(bar, "اختصارات عامة|Global hotkeys|Raccourcis globaux|Atajos globales|Горячие клавиши", "<rect x='2' y='6' width='20' height='12' rx='2'/><path d='M6 10h.1M10 10h.1M14 10h.1M18 10h.1M8 14h8'/>", [this, defaults, ids]{
            QDialog d(this); auto *form = new QFormLayout(&d); QList<QKeySequenceEdit*> edits;
            for (int k = 0; k < 3; ++k) { edits << new QKeySequenceEdit(QKeySequence(cfg.value(QString("hk%1").arg(k), defaults[k]).toString())); form->addRow(texts[ids[k]].first->text(), edits[k]); }
            auto *b = new QDialogButtonBox(QDialogButtonBox::Ok); form->addRow(b); connect(b, &QDialogButtonBox::accepted, &d, &QDialog::accept); if (d.exec() != QDialog::Accepted) return;
            for (int k = 0; k < 3; ++k) { QKeySequence s = edits[k]->keySequence(); if (hk.set(k, s, texts[ids[k]].first)) cfg.setValue(QString("hk%1").arg(k), s.toString()); else QMessageBox::warning(this, "Tavrynexo", "✖ " + s.toString()); } });
    }
    void mediaTools() {
        auto *bar = addToolBar("media"); bar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        act(bar, "محرر الفيديو و GIF|Video editor & GIF|Vidéo et GIF|Vídeo y GIF|Видео и GIF", "<rect x='3' y='5' width='18' height='14' rx='2'/><path d='M10 9l5 3-5 3z'/>", [this]{ videoEditor(this); });
        auto *menu = new QMenu(this);
        for (const char *body : STICKERS) { QPixmap pm = sticker(body); auto *x = menu->addAction(QIcon(pm), QString::number(menu->actions().size() + 1));
            connect(x, &QAction::triggered, this, [this, pm]{ if (!view->scene()) return; auto *i = new QGraphicsPixmapItem(pm); i->setPos(view->mapToScene(view->viewport()->rect().center()) - QPointF(72, 72)); view->add(i); }); }
        auto *st = act(bar, "ملصقات رسومية|Graphic stickers|Autocollants graphiques|Pegatinas gráficas|Графические стикеры", "<path d='M4 4h16v10l-6 6H4zM14 20v-6h6'/><circle cx='10' cy='10' r='3'/>", []{});
        connect(st, &QAction::triggered, this, [menu]{ menu->popup(QCursor::pos()); });
    }
    bool scrolling = false; QPointer<View> live;
    QImage frame() { QScreen *s = QGuiApplication::screenAt(lastSel.center()); if (!s) return QImage(); QRect r = lastSel.translated(-s->geometry().topLeft());
        QImage i = s->grabWindow(0, r.x(), r.y(), r.width(), r.height()).toImage().convertToFormat(QImage::Format_RGB32); i.setDevicePixelRatio(1); return i; }
    void scrollStep(QImage prev, QImage result, int step) {
        mouse_event(0x0800, 0, 0, static_cast<unsigned long>(-240), 0);
        QTimer::singleShot(700, this, [this, prev, result, step]{
            QImage next = frame(); int s = next.isNull() || next == prev ? 0 : scrollShift(prev, next);
            if (s <= 0 || step >= 80 || result.height() > 28000 || (GetAsyncKeyState(27) & 0x8000)) { show(); addShot(QPixmap::fromImage(result)); return; }
            QImage all(result.width(), result.height() + s, QImage::Format_RGB32); { QPainter p(&all); p.drawImage(0, 0, result); p.drawImage(0, result.height(), next.copy(0, next.height() - s, next.width(), s)); }
            scrollStep(next, all, step + 1); });
    }
    void liveEdit() {
        auto *group = findChild<QActionGroup*>(); if (live || !group) return;
        View *old = view; QScreen *sc = screen(); QRect g = sc->geometry(); hide();
        View *v = new View; live = v; v->setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint); v->setAttribute(Qt::WA_TranslucentBackground);
        v->setFrameShape(QFrame::NoFrame); v->setStyleSheet("background:transparent"); v->setBackgroundBrush(QColor(0, 0, 0, 1));
        v->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); v->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        v->setScene(new QGraphicsScene(0, 0, g.width(), g.height(), v)); v->setGeometry(g); watch(v->scene()); v->color = old->color; v->w = old->w; view = v; group->actions()[1]->trigger();
        auto *bar = new QToolBar(v); bar->setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        for (int k : {0, 1, 2, 4, 5, 6, 7, 8, 9, 10}) bar->addAction(group->actions()[k]);
        bar->addAction(texts[7].first);
        auto end = [this, v, old]{ view = old; v->hide(); qDeleteAll(v->trash.take(v->scene())); forget(v->scene()); live = nullptr; v->deleteLater(); show(); };
        bar->addAction(icon("<circle cx='12' cy='12' r='8' fill='#ff4757'/>"), tr5("اللون|Color|Couleur|Color|Цвет"), this, [v]{ QColor c = QColorDialog::getColor(v->color, v); if (c.isValid()) v->color = c; });
        auto *pass = bar->addAction(icon("<path d='M8 12V5a2 2 0 014 0v5l6 2v5l-2 5h-7l-5-8 2-1z'/>"), tr5("استخدام سطح المكتب|Use desktop|Utiliser le bureau|Usar escritorio|Работа с рабочим столом")); pass->setCheckable(true);
        connect(pass, &QAction::toggled, v, [v, bar](bool on){ v->setWindowFlag(Qt::WindowTransparentForInput, on); v->show(); bar->show(); bar->raise(); });
        bar->addAction(icon("<path d='M3 7h4l2-3h6l2 3h4v13H3z'/><circle cx='12' cy='13' r='4'/>"), tr5("التقاط|Capture|Capturer|Capturar|Снимок"), this, [this, sc, bar, end]{ bar->hide();
            QTimer::singleShot(300, this, [this, sc, end]{ QPixmap p = sc->grabWindow(0); end(); addShot(p); }); });
        bar->addAction(icon("<path d='M6 6l12 12M18 6L6 18'/>"), tr5("إغلاق|Close|Fermer|Cerrar|Закрыть"), this, end);
        v->show(); bar->adjustSize(); bar->move(g.center().x() - bar->width() / 2, g.top() + 20); bar->show(); SetWindowDisplayAffinity(reinterpret_cast<HWND>(bar->winId()), 0x11);
    }
    void proTools() {
        addToolBarBreak(); auto *bar = addToolBar("pro"); bar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        act(bar, "التقاط بالتمرير|Scrolling capture|Capture défilante|Captura con desplazamiento|Снимок с прокруткой", "<rect x='5' y='2' width='14' height='20' rx='2'/><path d='M12 6v12M8 14l4 4 4-4'/>", [this]{ if (live) return; scrolling = true; capture(true); });
        act(bar, "تعديل مباشر|Live edit|Édition en direct|Edición en vivo|Живое редактирование", "<path d='M3 4h18v12H3zM8 20h8M9 13l6-6 2 2-6 6H9z'/>", [this]{ liveEdit(); });
        act(bar, "استخراج النص|OCR|Reconnaissance de texte|Extraer texto|Распознать текст", "<path d='M3 8V3h5M16 3h5v5M21 16v5h-5M8 21H3v-5M8 8h8M12 8v9'/>", [this]{ QImage i = output(); if (i.isNull()) return;
            const QStringList codes{"ar-SA", "en-US", "fr-FR", "es-ES", "ru-RU"}; bool ok; QString c = QInputDialog::getItem(this, "OCR", "OCR", codes, lang, false, &ok); if (ok) runOcr(this, i, c); });
        act(bar, "عناصر حرة|Free objects|Objets libres|Objetos libres|Свободные объекты", "<rect x='3' y='3' width='8' height='8'/><rect x='13' y='13' width='8' height='8'/><path d='M14 3h7v7M10 21H3v-7'/>", [this]{ QImage i = output(); if (i.isNull()) return; i = i.convertToFormat(QImage::Format_RGB32);
            auto rects = findObjects(i); if (rects.isEmpty()) return; QImage base = i; { QPainter p(&base); for (QRect r : rects) p.fillRect(r, i.pixelColor(0, 0)); } addShot(QPixmap::fromImage(base));
            for (QRect r : rects) { auto *item = new QGraphicsPixmapItem(QPixmap::fromImage(i.copy(r))); item->setShapeMode(QGraphicsPixmapItem::BoundingRectShape); item->setPos(r.topLeft()); view->add(item); }
            if (auto *g = findChild<QActionGroup*>()) g->actions()[0]->trigger(); });
        auto pick = [this]{ QString p = QFileDialog::getOpenFileName(this, QString(), "C:/Program Files", "Programs (*.exe)"); if (!p.isEmpty()) cfg.setValue("psdApp", p); };
        act(bar, "تصدير PSD|Export PSD|Exporter PSD|Exportar PSD|Экспорт PSD", "<path d='M6 2h9l5 5v15H6zM15 2v5h5M9 14l3 3 3-3M12 10v7'/>", [this]{ QImage i = output(); if (i.isNull()) return;
            QString f = QFileDialog::getSaveFileName(this, QString(), "shot.psd", "Photoshop (*.psd)"); if (f.isEmpty()) return;
            if (!savePsd(i, f)) { QMessageBox::warning(this, "Tavrynexo", f); return; } QString app = cfg.value("psdApp").toString(); if (QFile::exists(app)) QProcess::startDetached(app, {QDir::toNativeSeparators(f)}); });
        act(bar, "تطبيق PSD|PSD application|Application PSD|Aplicación PSD|Приложение PSD", "<rect x='3' y='4' width='18' height='16' rx='2'/><path d='M3 9h18M8 14h8'/>", pick);
    }
    QList<std::pair<QLabel*, const char*>> labels; int plain = 0;
    static QString english(const char *n) { return QString::fromUtf8(n).split('|').value(1); }
    void shortcutDialog() {
        QDialog d(this); d.resize(520, 600); auto *v = new QVBoxLayout(&d); auto *page = new QWidget; auto *form = new QFormLayout(page); QList<QKeySequenceEdit*> edits;
        for (int i = 0; i < plain; ++i) { QAction *x = texts[i].first; auto *name = new QWidget; auto *h = new QHBoxLayout(name); h->setContentsMargins(0, 0, 0, 0);
            auto *pic = new QLabel; pic->setPixmap(x->icon().pixmap(20, 20)); h->addWidget(pic); h->addWidget(new QLabel(x->text()), 1); edits << new QKeySequenceEdit(x->shortcut()); form->addRow(name, edits.last()); }
        auto *area = new QScrollArea; area->setWidget(page); area->setWidgetResizable(true); v->addWidget(area);
        auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); v->addWidget(b);
        connect(b, &QDialogButtonBox::accepted, &d, [&] { QSet<QString> seen; for (auto *e : edits) { QString s = e->keySequence().toString(); if (s.isEmpty()) continue;
                if (seen.contains(s)) { QMessageBox::warning(&d, "Tavrynexo", "✖ " + s); return; } seen.insert(s); } d.accept(); });
        connect(b, &QDialogButtonBox::rejected, &d, &QDialog::reject); if (d.exec() != QDialog::Accepted) return;
        for (int i = 0; i < plain; ++i) { QKeySequence s = edits[i]->keySequence(); texts[i].first->setShortcut(s); cfg.setValue("sc/" + english(texts[i].second), s.toString()); }
    }
    void organize() {
        auto *tmp = addToolBar("tmp");
        act(tmp, "تخصيص الاختصارات|Shortcuts|Raccourcis|Atajos|Сочетания клавиш", "<path d='M4 7h10M18 7h2M4 17h2M10 17h10'/><circle cx='16' cy='7' r='2'/><circle cx='8' cy='17' r='2'/>", [this]{ shortcutDialog(); });
        act(tmp, "حذف العنصر|Delete item|Supprimer l’élément|Eliminar elemento|Удалить объект", "<path d='M5 5l14 14M19 5L5 19'/>", [this]{ if (view->scene()) qDeleteAll(view->scene()->selectedItems()); }, QKeySequence(Qt::Key_Delete));
        QHash<QString, QAction*> a; plain = texts.size();
        for (auto &t : texts) { a[english(t.second)] = t.first; t.first->setParent(this); addAction(t.first); QString key = "sc/" + english(t.second); if (cfg.contains(key)) t.first->setShortcut(QKeySequence(cfg.value(key).toString())); }
        auto *side = findChild<QToolBar*>("side"); auto *props = findChild<QToolBar*>("props");
        for (auto *bar : findChildren<QToolBar*>(Qt::FindDirectChildrenOnly)) if (bar != side && bar != props) { removeToolBar(bar); delete bar; }
        side->setMovable(false); side->setIconSize(QSize(22, 22)); props->setMovable(false); props->setMinimumWidth(170); props->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        const char *names[] = {"السُمك|Width|Épaisseur|Grosor|Толщина", "رأس السهم|Arrowhead|Pointe|Punta|Наконечник", "نمط الترقيم|Numbering style|Numérotation|Numeración|Стиль нумерации", "نمط الخط|Line style|Style de trait|Estilo de línea|Стиль линии", "الشفافية|Opacity|Opacité|Opacidad|Непрозрачность", "حجم الرأس|Head size|Taille de pointe|Tamaño de punta|Размер наконечника"};
        int n = 0; for (QAction *x : props->actions()) if (qobject_cast<QWidgetAction*>(x) && n < 6) { auto *l = new QLabel; props->insertWidget(x, l); labels.append({l, names[n++]}); }
        auto *quick = addToolBar("quick"); quick->setMovable(false); quick->setIconSize(QSize(28, 28)); quick->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        for (const char *k : {"Region", "Full screen", "Scrolling capture", "Live edit", "", "Record", "Video editor & GIF", "", "Open", "Save", "Copy", "OCR", "", "Undo", "Redo"}) if (a.contains(k)) quick->addAction(a[k]); else quick->addSeparator();
        auto menu = [&](const char *title, const QStringList &keys) { auto *m = menuBar()->addMenu(QString()); texts.append({m->menuAction(), title}); for (auto &k : keys) if (a.contains(k)) m->addAction(a[k]); };
        menu("ملف|File|Fichier|Archivo|Файл", {"Open", "Open project", "Save", "Save project", "Export PSD", "Print", "External editor", "Choose editor", "PSD application"});
        menu("التقاط|Capture|Capture|Captura|Захват", {"Region", "Full screen", "In 5 s", "Scrolling capture", "Burst capture", "Live edit", "Watch clipboard", "Floating bar"});
        menu("تحرير|Edit|Édition|Editar|Правка", {"Undo", "Redo", "Copy", "Paste", "Copy items", "Paste items", "Delete item", "Delete shot", "Insert image", "Note", "Stickers", "Graphic stickers"});
        menu("صورة|Image|Image|Imagen|Изображение", {"Rotate", "Flip", "Resize 50%", "Crop to selection", "Collage", "Free objects", "OCR"});
        menu("فيديو|Video|Vidéo|Vídeo|Видео", {"Record", "Video editor & GIF", "Click & key effects"});
        menu("الإعدادات|Settings|Réglages|Ajustes|Настройки", {"Shortcuts", "Global hotkeys"});
        auto *size = new QLabel; auto *zoom = new QSlider(Qt::Horizontal); zoom->setRange(10, 400); zoom->setValue(100); zoom->setFixedWidth(180); auto *pct = new QLabel("100%");
        statusBar()->addWidget(size); statusBar()->addPermanentWidget(zoom); statusBar()->addPermanentWidget(pct);
        connect(zoom, &QSlider::valueChanged, this, [this, pct](int z){ view->resetTransform(); view->scale(z / 100.0, z / 100.0); pct->setText(QString::number(z) + "%"); });
        connect(strip, &QListWidget::currentRowChanged, this, [this, size]{ size->setText(strip->currentItem() ? strip->currentItem()->text() : QString()); });
    }
    struct Hist { QList<QByteArray> list; int pos = -1; };
    QHash<QGraphicsScene*, Hist> hist; QHash<QGraphicsScene*, QList<Handle*>> grips; bool dirty = false, unsaved = false;
    void watch(QGraphicsScene *s) {
        auto *size = new Handle(QColor("#14b8a6")), *turn = new Handle(QColor("#6366f1")), *bend = new Handle(QColor("#f59e0b"));
        for (auto *h : {size, turn, bend}) s->addItem(h); grips[s] = {size, turn, bend};
        size->drag = [s](QPointF p){ if (auto *i = single(s)) { keepCentre(i); QPointF o = i->transformOriginPoint(); double base = QLineF(o, i->boundingRect().bottomRight()).length(); if (base > 0) i->setScale(qBound(0.1, QLineF(i->mapToScene(o), p).length() / base, 20.0)); } };
        turn->drag = [s](QPointF p){ if (auto *i = single(s)) { keepCentre(i); i->setRotation(90 - QLineF(i->mapToScene(i->transformOriginPoint()), p).angle()); } };
        bend->drag = [s](QPointF p){ if (auto *i = single(s)) bendCurve(i, i->mapFromScene(p)); };
        auto place = [this, s]{ if (!grips.contains(s)) return; auto g = grips[s]; auto *i = single(s); for (auto *h : g) h->setVisible(i); if (!i) return;
            QRectF r = i->boundingRect(); g[0]->setPos(i->mapToScene(r.bottomRight())); g[1]->setPos(i->mapToScene(QPointF(r.center().x(), r.top())));
            QPolygonF c = i->data(4).value<QPolygonF>(); g[2]->setVisible(c.size() == 3); if (c.size() == 3) g[2]->setPos(i->mapToScene(c[1])); };
        connect(s, &QGraphicsScene::selectionChanged, this, place);
        connect(s, &QGraphicsScene::changed, this, [this, place]{ dirty = true; place(); });
    }
    void forget(QGraphicsScene *s) { s->disconnect(this); grips.remove(s); hist.remove(s); }
    void commit() {
        auto *s = view->scene(); if (!s || QApplication::mouseButtons() != Qt::NoButton) return;
        QByteArray b; { QDataStream w(&b, QIODevice::WriteOnly); writeList(w, s->items(Qt::AscendingOrder)); }
        Hist &h = hist[s]; if (h.pos >= 0 && h.list[h.pos] == b) return;
        h.list = h.list.mid(0, h.pos + 1); h.list << b; if (h.list.size() > 50) h.list.removeFirst(); h.pos = h.list.size() - 1; unsaved = true;
    }
    void step(int d) {
        commit(); auto *s = view->scene(); if (!s || !hist.contains(s)) return; int n = hist[s].pos + d; if (n < 0 || n >= hist[s].list.size()) return;
        hist[s].pos = n; QByteArray b = hist[s].list[n]; s->clearSelection(); QList<QGraphicsItem*> old; for (auto *i : s->items()) if (i->data(0).toBool()) old << i; qDeleteAll(old);
        QDataStream r(b); readList(r, view); unsaved = true;
    }
    bool writeProject(const QString &f) {
        QSaveFile o(f); if (!o.open(QIODevice::WriteOnly)) return false; QDataStream s(&o); s.setVersion(QDataStream::Qt_6_0); s << QString("TVX2") << qint32(scenes.size());
        for (auto *sc : scenes) { auto all = sc->items(Qt::AscendingOrder); for (auto *i : all) if (!i->data(0).toBool() && !i->parentItem()) if (auto *p = qgraphicsitem_cast<QGraphicsPixmapItem*>(i)) s << p->pixmap(); writeList(s, all); }
        return o.commit();
    }
    bool readProject(const QString &f) {
        QFile in(f); if (!in.open(QIODevice::ReadOnly)) return false; QDataStream s(&in); s.setVersion(QDataStream::Qt_6_0); QString magic; qint32 n = 0; s >> magic >> n; if (magic != "TVX2") return false;
        for (int k = 0; k < n; ++k) { QPixmap bg; s >> bg; if (bg.isNull()) break; addShot(bg); readList(s, view); }
        return s.status() == QDataStream::Ok;
    }
    static QString autoFile() { QString d = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation); QDir().mkpath(d); return d + "/autosave.tvx"; }
    void autosave() { if (!unsaved) return; bool ok = true; if (scenes.isEmpty()) QFile::remove(autoFile()); else ok = writeProject(autoFile()); unsaved = !ok; }
    void editing() {
        view->openImage = [this](QPixmap p){ addShot(p); };
        auto *mini = new MiniMap(view); View *base = view; auto *t = new QTimer(this);
        connect(t, &QTimer::timeout, this, [this, mini, base]{ if (dirty && QApplication::mouseButtons() == Qt::NoButton) { dirty = false; commit(); } if (view == base) mini->refresh(); });
        connect(strip, &QListWidget::currentRowChanged, this, [this]{ dirty = true; }); t->start(300);
    }
public:
    ~Main() override { for (auto *s : scenes) s->disconnect(this); }
    void restore() {
        if (QFile::exists(autoFile()) && QMessageBox::question(this, "Tavrynexo", tr5("استعادة الجلسة السابقة؟|Restore the last session?|Restaurer la dernière session ?|¿Restaurar la última sesión?|Восстановить прошлый сеанс?")) == QMessageBox::Yes) readProject(autoFile());
        auto *t = new QTimer(this); connect(t, &QTimer::timeout, this, [this]{ autosave(); }); t->start(30000); connect(qApp, &QCoreApplication::aboutToQuit, this, [this]{ autosave(); });
    }
    int selfTest() {
        QStringList report; int failed = 0;
        auto check = [&](const QString &name, bool ok) { report << (ok ? "PASS " : "FAIL ") + name; failed += !ok; };
        for (int i = 0; i < texts.size(); ++i) { QString n = english(texts[i].second); check("5 languages: " + n, QString::fromUtf8(texts[i].second).split('|').size() == 5); if (i < plain) check("icon: " + n, !texts[i].first->icon().isNull()); }
        int saved = lang; for (lang = 0; lang < 5; ++lang) retranslate(); lang = saved; retranslate();
        QPixmap pm(400, 300); pm.fill(Qt::white); addShot(pm); auto *r = new QGraphicsRectItem(20, 20, 50, 50); r->setBrush(Qt::red); commit(); view->add(r); commit();
        auto count = [this]{ int n = 0; for (auto *i : view->scene()->items()) n += i->data(0).toBool(); return n; };
        QImage o = output(); check("render", o.size() == pm.size() && o.pixelColor(45, 45) == QColor(Qt::red));
        check("free objects", findObjects(o.convertToFormat(QImage::Format_RGB32)).size() == 1);
        step(-1); check("undo", count() == 0); step(1); check("redo", count() == 1);
        QByteArray buf; { QDataStream w(&buf, QIODevice::WriteOnly); writeList(w, view->scene()->items()); }
        addShot(pm); { QDataStream rs(buf); readList(rs, view); } check("project items", count() == 1);
        QTemporaryDir dir; QString psd = dir.filePath("a.psd"); check("psd", savePsd(o, psd) && QFileInfo(psd).size() == 40 + 400 * 300 * 3);
        check("png", o.save(dir.filePath("a.png")));
        QImage a(100, 300, QImage::Format_RGB32), b = a; for (int y = 0; y < 300; ++y) for (int x = 0; x < 100; ++x) { a.setPixel(x, y, qRgb(y % 256, y / 256, x)); b.setPixel(x, y, qRgb((y + 40) % 256, (y + 40) / 256, x)); }
        check("scroll stitching", scrollShift(a, b) == 40);
        check("ffmpeg.exe", QFile::exists(QCoreApplication::applicationDirPath() + "/ffmpeg.exe"));
        for (int k = 0; k < QGuiApplication::screens().size(); ++k) { auto *s = QGuiApplication::screens()[k]; report << QString("INFO screen %1: %2x%3 scale %4").arg(k).arg(s->size().width()).arg(s->size().height()).arg(s->devicePixelRatio()); }
        QFile f("selftest.txt"); if (f.open(QIODevice::WriteOnly)) f.write(report.join('\n').toUtf8()); return failed ? 1 : 0;
    }
    Main() {
        setWindowTitle("Tavrynexo Screen Studio"); resize(1200, 760); setCentralWidget(view);
        auto *top = addToolBar("main"); top->setToolButtonStyle(Qt::ToolButtonTextUnderIcon); top->setMovable(false);
        act(top, "تحديد منطقة|Region|Zone|Región|Область", "<path d='M4 8V4h4M16 4h4v4M20 16v4h-4M8 20H4v-4M9 12h6M12 9v6'/>", [this]{ capture(true); }, QKeySequence("Ctrl+R"));
        act(top, "كل الشاشات|Full screen|Plein écran|Pantalla completa|Весь экран", "<rect x='3' y='4' width='18' height='12' rx='2'/><path d='M8 20h8M12 16v4'/>", [this]{ capture(false); }, QKeySequence("Ctrl+F"));
        act(top, "بعد 5 ثوان|In 5 s|Dans 5 s|En 5 s|Через 5 с", "<circle cx='12' cy='13' r='8'/><path d='M12 9v4l3 2M9 2h6'/>", [this]{ capture(true, 5000); });
        act(top, "فتح صورة|Open|Ouvrir|Abrir|Открыть", "<path d='M3 6h6l2 2h10v11H3z'/>", [this]{ addShot(QPixmap(QFileDialog::getOpenFileName(this, QString(), QString(), "Images (*.png *.jpg *.bmp)"))); }, QKeySequence(QKeySequence::Open));
        act(top, "حفظ|Save|Enregistrer|Guardar|Сохранить", "<path d='M5 3h12l4 4v14H3V3zM7 3v6h9M7 21v-7h10v7'/>", [this]{ QImage i = output(); if (i.isNull()) return;
            QString f = QFileDialog::getSaveFileName(this, QString(), "shot.png", "PNG (*.png);;JPEG (*.jpg)"); if (!f.isEmpty() && !i.save(f)) QMessageBox::warning(this, "Tavrynexo", f); }, QKeySequence(QKeySequence::Save));
        act(top, "نسخ|Copy|Copier|Copiar|Копировать", "<rect x='8' y='8' width='12' height='12' rx='2'/><path d='M16 8V4H4v12h4'/>", [this]{ QImage i = output(); if (!i.isNull()) QApplication::clipboard()->setImage(i); }, QKeySequence(QKeySequence::Copy));
        act(top, "لصق|Paste|Coller|Pegar|Вставить", "<path d='M9 4H5v17h14V4h-4M9 2h6v4H9z'/>", [this]{ addShot(QApplication::clipboard()->pixmap()); }, QKeySequence(QKeySequence::Paste));
        act(top, "تراجع|Undo|Annuler|Deshacer|Отменить", "<path d='M9 5L4 10l5 5M4 10h10a6 6 0 010 12'/>", [this]{ step(-1); }, QKeySequence(QKeySequence::Undo));
        act(top, "حذف اللقطة|Delete shot|Supprimer|Eliminar|Удалить", "<path d='M4 7h16M9 7V4h6v3M6 7l1 14h10l1-14'/>", [this]{ int r = strip->currentRow(); if (r < 0) return;
            auto *s = scenes.takeAt(r); qDeleteAll(view->trash.take(s)); forget(s); unsaved = true; view->setScene(nullptr); delete strip->takeItem(r); delete s; view->setScene(scenes.value(strip->currentRow())); });
        act(top, "إعادة|Redo|Rétablir|Rehacer|Повторить", "<path d='M15 5l5 5-5 5M20 10H10a6 6 0 000 12'/>", [this]{ step(1); }, QKeySequence(QKeySequence::Redo));
        act(top, "تسجيل فيديو|Record|Filmer|Grabar|Запись", "<rect x='2' y='6' width='14' height='12' rx='2'/><path d='M16 10l6-4v12l-6-4'/>", [this]{ startRecording(this); }, QKeySequence("Ctrl+Shift+R"));
        act(top, "طباعة|Print|Imprimer|Imprimir|Печать", "<path d='M7 8V3h10v5M7 17H3V8h18v9h-4M7 14h10v7H7z'/>", [this]{ QImage i = output(); if (i.isNull()) return;
            bool ok; double cm = QInputDialog::getDouble(this, "Tavrynexo", tr5("الهامش (سم)|Margin (cm)|Marge (cm)|Margen (cm)|Поля (см)"), 1, 0, 5, 1, &ok); if (!ok) return;
            QPrinter pr(QPrinter::HighResolution); pr.setPageMargins(QMarginsF(cm*10, cm*10, cm*10, cm*10), QPageLayout::Millimeter);
            QPrintDialog dlg(&pr, this); if (dlg.exec() != QDialog::Accepted) return;
            QPainter p(&pr); p.drawImage(QRect(QPoint(0, 0), i.size().scaled(p.viewport().size(), Qt::KeepAspectRatio)), i); }, QKeySequence(QKeySequence::Print));
        auto *side = new QToolBar; addToolBar(Qt::LeftToolBarArea, side); side->setObjectName("side"); side->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        auto *group = new QActionGroup(this);
        struct T { const char *n, *s; };
        const T tools[] = {
          {"تحديد|Select|Sélection|Seleccionar|Выбор", "<path d='M5 3l14 8-6 2-3 6z'/>"},
          {"قلم|Pencil|Crayon|Lápiz|Карандаш", "<path d='M4 20l1-5L16 4l4 4L9 19zM14 6l4 4'/>"},
          {"تظليل|Highlighter|Surligneur|Resaltador|Маркер", "<path d='M9 14l-2-2 9-9 5 5-9 9zM7 12l-3 6h6l2-2M3 22h18'/>"},
          {"تمويه|Blur|Flou|Desenfoque|Размытие", "<path d='M12 3s7 8 7 12a7 7 0 01-14 0c0-4 7-12 7-12z'/>"},
          {"سهم|Arrow|Flèche|Flecha|Стрелка", "<path d='M5 19L19 5M9 5h10v10'/>"},
          {"نص|Text|Texte|Texto|Текст", "<path d='M5 6V4h14v2M12 4v16M9 20h6'/>"},
          {"ترقيم|Numbering|Numéros|Numeración|Нумерация", "<circle cx='12' cy='12' r='9'/><path d='M10 9l3-2v10'/>"},
          {"مستطيل|Rectangle|Rectangle|Rectángulo|Прямоугольник", "<rect x='4' y='6' width='16' height='12' rx='1'/>"},
          {"بيضوي|Ellipse|Ellipse|Elipse|Эллипс", "<ellipse cx='12' cy='12' rx='9' ry='7'/>"},
          {"ممحاة|Eraser|Gomme|Borrador|Ластик", "<path d='M4 15L14 5l6 6-9 9H8zM9 10l6 6M12 20h9'/>"},
          {"سهم منحني|Curved arrow|Flèche courbe|Flecha curva|Изогнутая стрелка", "<path d='M4 19C4 9 10 6 19 7M15 3l5 4-4 5'/>"},
          {"تعبئة|Fill|Remplir|Rellenar|Заливка", "<path d='M5 11l7-7 7 7-7 7zM3 21h18'/>"}};
        for (int k = 0; k < 12; ++k) { auto *x = act(side, tools[k].n, tools[k].s, [this, k]{ view->tool = Tool(k); view->setDragMode(k ? QGraphicsView::NoDrag : QGraphicsView::RubberBandDrag); });
            x->setCheckable(true); group->addAction(x); if (!k) x->setChecked(true); }
        auto *props = new QToolBar; addToolBar(Qt::RightToolBarArea, props); props->setObjectName("props");
        act(props, "اللون|Color|Couleur|Color|Цвет", "<circle cx='12' cy='12' r='9'/><path d='M8 9h.1M12 7h.1M16 9h.1M8 14h.1'/>", [this]{ QColor c = QColorDialog::getColor(view->color, this); if (c.isValid()) view->each([c](QGraphicsItem *i){ View::paint(i, c); }), view->color = c; });
        auto *width = new QSpinBox; width->setRange(1, 40); width->setValue(4); props->addWidget(width);
        auto *ends = new QComboBox; ends->addItems({"—▶", "◀—", "◀—▶"}); props->addWidget(ends); connect(ends, &QComboBox::currentIndexChanged, this, [this](int k){ view->ends = k; });
        auto *nums = new QComboBox; nums->addItems({"1 2 3", "A B C", "a b c", "I II III", "١ ٢ ٣"}); props->addWidget(nums); connect(nums, &QComboBox::currentIndexChanged, this, [this](int k){ view->numStyle = k; }); connect(width, &QSpinBox::valueChanged, this, [this](int v){ view->w = v; view->pens([v](QPen &p){ p.setWidth(v); }); });
        auto *style = new QComboBox; style->addItems({"───", "- - -", "· · ·"}); props->addWidget(style);
        connect(style, &QComboBox::currentIndexChanged, this, [this](int k){ view->dash = Qt::PenStyle(k + 1); view->pens([this](QPen &p){ p.setStyle(view->dash); }); });
        auto *op = new QSpinBox; op->setRange(10, 100); op->setValue(100); op->setSuffix("%"); props->addWidget(op);
        connect(op, &QSpinBox::valueChanged, this, [this](int v){ view->alpha = v / 100.0; view->each([this](QGraphicsItem *i){ i->setOpacity(view->alpha); }); });
        auto *sh = act(props, "ظل|Shadow|Ombre|Sombra|Тень", "<rect x='4' y='4' width='12' height='12'/><path d='M8 20h12V8'/>", []{}); sh->setCheckable(true);
        connect(sh, &QAction::toggled, this, [this](bool on){ view->shadow = on; view->each([on](QGraphicsItem *i){ i->setGraphicsEffect(on ? new QGraphicsDropShadowEffect : nullptr); }); });
        auto *dock = new QDockWidget; dock->setTitleBarWidget(new QWidget); dock->setFeatures(QDockWidget::NoDockWidgetFeatures); dock->setWidget(strip); addDockWidget(Qt::BottomDockWidgetArea, dock);
        strip->setViewMode(QListView::IconMode); strip->setFlow(QListView::LeftToRight); strip->setWrapping(false); strip->setIconSize(QSize(150, 85)); strip->setFixedHeight(130);
        connect(strip, &QListWidget::currentRowChanged, this, [this](int r){ view->setScene(scenes.value(r)); });
        auto *box = new QComboBox; box->addItems({"العربية", "English", "Français", "Español", "Русский"}); menuBar()->setCornerWidget(box);
        lang = qBound(0, cfg.value("lang", 0).toInt(), 4); box->setCurrentIndex(lang);
        connect(box, &QComboBox::currentIndexChanged, this, [this](int i){ lang = i; cfg.setValue("lang", i); retranslate(); });
        extras();
        moreTools();
        mediaTools();
        proTools();
        organize();
        editing();
        retranslate();
    }
};
int main(int argc, char **argv) {
    QApplication app(argc, argv); app.setStyle("Fusion"); app.setFont(QFont("Segoe UI", 10));
    QPalette p(QColor("#1b1e2b")); p.setColor(QPalette::Base, QColor("#141722")); p.setColor(QPalette::Highlight, QColor("#0f766e"));
    for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::HighlightedText}) p.setColor(r, QColor("#eef2ff"));
    app.setPalette(p);
    app.setStyleSheet("QToolBar{background:#1b1e2b;border:0;spacing:4px;padding:6px}QToolButton{border-radius:8px;padding:6px 8px}QToolButton:hover{background:#2a2f45}QToolButton:checked{background:#0f766e}"
        "QMenuBar,QStatusBar{background:#141722}QMenuBar::item{padding:6px 12px}QMenuBar::item:selected,QMenu::item:selected{background:#0f766e}QMenu{background:#1b1e2b;border:1px solid #333a55}QListWidget{border:0;border-top:1px solid #333a55}"); Main m; if (app.arguments().contains("--selftest")) return m.selfTest(); m.show(); m.restore(); return app.exec();
}
