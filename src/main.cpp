#include <QtWidgets>
#include <QSvgRenderer>
#include <functional>
#include <QPrinter>
#include <QPrintDialog>
static int lang = 0; // ar, en, fr, es, ru
static QString tr5(const char *s) { return QString::fromUtf8(s).split('|').value(lang); }
static QIcon icon(const char *body) {
    QByteArray svg = QByteArray("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#5eead4' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>") + body + "</svg>";
    QPixmap p(64, 64); p.fill(Qt::transparent); QPainter q(&p); QSvgRenderer r(svg); r.render(&q); q.end(); return QIcon(p);
}
#include "recorder.h"
// Full virtual-desktop overlay for region selection
class Overlay : public QWidget {
    QPixmap shot; QPoint a, b; bool drag = false; std::function<void(QPixmap)> done;
public:
    Overlay(QPixmap s, QRect geo, std::function<void(QPixmap)> f) : shot(s), done(f) {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
        setAttribute(Qt::WA_DeleteOnClose); setGeometry(geo); setMouseTracking(true);
        setCursor(Qt::CrossCursor); show(); activateWindow(); setFocus();
    }
    QRect src(QRect r) const { double x = double(shot.width()) / width(), y = double(shot.height()) / height();
        return QRect(qRound(r.x()*x), qRound(r.y()*y), qRound(r.width()*x), qRound(r.height()*y)); }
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
        if (r.width() > 2 && r.height() > 2) finish(shot.copy(src(r))); else { drag = false; update(); } }
    void keyPressEvent(QKeyEvent *e) override {
        int k = e->key(); QPoint d(k == Qt::Key_Right ? 1 : k == Qt::Key_Left ? -1 : 0, k == Qt::Key_Down ? 1 : k == Qt::Key_Up ? -1 : 0);
        if (!d.isNull()) QCursor::setPos(QCursor::pos() + d);
        else if (k == Qt::Key_Escape) finish(QPixmap());
        else if (k == Qt::Key_C) { QPoint c = src(QRect(mapFromGlobal(QCursor::pos()), QSize(1,1))).topLeft();
            QApplication::clipboard()->setText(shot.toImage().pixelColor(c).name()); }
    }
};
enum Tool { Select, Pencil, Marker, Blur, Arrow, Text, Number, Rect, Ellipse, Eraser, Curve };
class View : public QGraphicsView {
    QGraphicsItem *cur = nullptr; QPointF a; QPainterPath path;
public:
    Tool tool = Select; QColor color{"#ff4757"}; int w = 4;
    View() { setRenderHint(QPainter::Antialiasing); setBackgroundBrush(QColor("#11131c")); }
    QHash<QGraphicsScene*, QList<QGraphicsItem*>> trash;
    void redo() { if (scene() && !trash[scene()].isEmpty()) scene()->addItem(trash[scene()].takeLast()); }
    void add(QGraphicsItem *i) { qDeleteAll(trash.take(scene())); i->setFlags(QGraphicsItem::ItemIsMovable | QGraphicsItem::ItemIsSelectable); i->setData(0, true); i->setZValue(1); scene()->addItem(i); }
    void undo() { if (!scene()) return; for (auto *i : scene()->items(Qt::DescendingOrder)) if (i->data(0).toBool()) { scene()->removeItem(i); trash[scene()] << i; break; } }
    void mousePressEvent(QMouseEvent *e) override {
        if (!scene() || tool == Select || e->button() != Qt::LeftButton) return QGraphicsView::mousePressEvent(e);
        a = mapToScene(e->pos()); QPen pen(color, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        if (tool == Pencil || tool == Marker) { if (tool == Marker) pen = QPen(QColor(255,230,0,100), w*5, Qt::SolidLine, Qt::FlatCap);
            path = QPainterPath(a); auto *i = new QGraphicsPathItem(path); i->setPen(pen); add(i); cur = i; }
        else if (tool == Arrow) { auto *i = new QGraphicsPathItem; i->setPen(pen); i->setBrush(color); add(i); cur = i; }
        else if (tool == Curve) { auto *i = new QGraphicsPathItem; i->setPen(pen); auto *h = new QGraphicsPolygonItem(i); h->setPen(pen); h->setBrush(color); add(i); cur = i; }
        else if (tool == Rect || tool == Blur) { auto *i = new QGraphicsRectItem(QRectF(a, a)); i->setPen(tool == Blur ? QPen(Qt::white, 1, Qt::DashLine) : pen); add(i); cur = i; }
        else if (tool == Ellipse) { auto *i = new QGraphicsEllipseItem(QRectF(a, a)); i->setPen(pen); add(i); cur = i; }
        else if (tool == Text) { QString s = QInputDialog::getMultiLineText(this, "Tavrynexo", "✎");
            if (!s.isEmpty()) { auto *i = new QGraphicsTextItem(s); i->setDefaultTextColor(color); i->setFont(QFont("Segoe UI", 12 + w*2, QFont::Bold)); i->setPos(a); add(i); } }
        else if (tool == Number) { int n = 1; for (auto *i : scene()->items()) if (i->data(1).toBool()) ++n;
            qreal r = 14 + w; auto *c = new QGraphicsEllipseItem(-r, -r, 2*r, 2*r); c->setBrush(color); c->setPen(QPen(Qt::white, 2)); c->setData(1, true);
            auto *t = new QGraphicsSimpleTextItem(QString::number(n), c); t->setBrush(Qt::white); t->setFont(QFont("Segoe UI", int(r*.7), QFont::Bold));
            t->setPos(-t->boundingRect().center()); c->setPos(a); add(c); }
        else if (tool == Eraser) { for (auto *i : items(e->pos())) { auto *top = i->topLevelItem(); if (top->data(0).toBool()) { delete top; break; } } }
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!cur) return QGraphicsView::mouseMoveEvent(e);
        QPointF b = mapToScene(e->pos());
        if (tool == Pencil || tool == Marker) { path.lineTo(b); static_cast<QGraphicsPathItem*>(cur)->setPath(path); }
        else if (tool == Arrow) { QLineF l(b, a); double len = 10 + w*3; QPainterPath p(a); p.lineTo(l.pointAt(qMin(1.0, len*.7 / qMax(1.0, l.length()))));
            QLineF s1 = l, s2 = l; s1.setLength(len); s2.setLength(len); s1.setAngle(l.angle()+28); s2.setAngle(l.angle()-28);
            QPolygonF head; head << b << s1.p2() << s2.p2() << b; p.addPolygon(head); static_cast<QGraphicsPathItem*>(cur)->setPath(p); }
        else if (tool == Curve) { QPointF d = b - a, m = (a + b) / 2 + QPointF(d.y(), -d.x()) * 0.3; QPainterPath p(a); p.quadTo(m, b);
            QLineF s1(b, m); s1.setLength(10 + w*3); QLineF s2 = s1; s1.setAngle(s1.angle()+28); s2.setAngle(s2.angle()-28);
            static_cast<QGraphicsPathItem*>(cur)->setPath(p); QPolygonF head; head << b << s1.p2() << s2.p2();
            static_cast<QGraphicsPolygonItem*>(cur->childItems().first())->setPolygon(head); }
        else if (tool == Ellipse) static_cast<QGraphicsEllipseItem*>(cur)->setRect(QRectF(a, b).normalized());
        else static_cast<QGraphicsRectItem*>(cur)->setRect(QRectF(a, b).normalized());
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (cur && tool == Blur) { QRect r = static_cast<QGraphicsRectItem*>(cur)->rect().toRect().intersected(sceneRect().toRect()); delete cur;
            if (r.width() > 3 && r.height() > 3) { QImage img(r.size(), QImage::Format_ARGB32); img.fill(Qt::white); QPainter p(&img); scene()->render(&p, img.rect(), r); p.end();
                img = img.scaled(qMax(1, r.width()/14), qMax(1, r.height()/14), Qt::IgnoreAspectRatio, Qt::SmoothTransformation).scaled(r.size());
                auto *i = new QGraphicsPixmapItem(QPixmap::fromImage(img)); i->setPos(r.topLeft()); add(i); } }
        cur = nullptr; QGraphicsView::mouseReleaseEvent(e);
    }
    void wheelEvent(QWheelEvent *e) override { if (e->modifiers() & Qt::ControlModifier) { double f = e->angleDelta().y() > 0 ? 1.15 : 1/1.15; scale(f, f); } else QGraphicsView::wheelEvent(e); }
};
class Main : public QMainWindow {
    View *view = new View; QListWidget *strip = new QListWidget; QList<QGraphicsScene*> scenes;
    QList<std::pair<QAction*, const char*>> texts; QSettings cfg{"Tavrynexo", "ScreenStudio"};
    QAction *act(QToolBar *bar, const char *names, const char *svg, std::function<void()> f, QKeySequence k = QKeySequence()) {
        QAction *x = bar->addAction(icon(svg), QString()); x->setShortcut(k); texts.append({x, names}); connect(x, &QAction::triggered, this, f); return x; }
    void retranslate() { for (auto &t : texts) { t.first->setText(tr5(t.second)); t.first->setToolTip(tr5(t.second)); } qApp->setLayoutDirection(lang == 0 ? Qt::RightToLeft : Qt::LeftToRight); }
    void addShot(QPixmap p) {
        if (p.isNull()) return; p.setDevicePixelRatio(1);
        auto *s = new QGraphicsScene(this); s->addPixmap(p); s->setSceneRect(p.rect()); scenes << s;
        strip->addItem(new QListWidgetItem(QIcon(p), QString("%1×%2").arg(p.width()).arg(p.height()))); strip->setCurrentRow(scenes.size() - 1);
    }
    void capture(bool region, int delay = 300) {
        hide();
        QTimer::singleShot(delay, this, [this, region] {
            QRect geo; qreal dpr = 1; for (auto *s : QGuiApplication::screens()) { geo = geo.united(s->geometry()); dpr = qMax(dpr, s->devicePixelRatio()); }
            QPixmap all(geo.size() * dpr); all.fill(Qt::black); QPainter p(&all);
            for (auto *s : QGuiApplication::screens()) { QRect g = s->geometry().translated(-geo.topLeft()); p.drawPixmap(QRect(g.topLeft()*dpr, g.size()*dpr), s->grabWindow(0)); }
            p.end();
            if (region) new Overlay(all, geo, [this](QPixmap r) { show(); addShot(r); }); else { show(); addShot(all); }
        });
    }
    QImage output() { auto *s = view->scene(); if (!s) return QImage(); s->clearSelection(); QImage i(s->sceneRect().size().toSize(), QImage::Format_ARGB32); i.fill(Qt::white); QPainter p(&i); s->render(&p); return i; }
public:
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
        act(top, "تراجع|Undo|Annuler|Deshacer|Отменить", "<path d='M9 5L4 10l5 5M4 10h10a6 6 0 010 12'/>", [this]{ view->undo(); }, QKeySequence(QKeySequence::Undo));
        act(top, "حذف اللقطة|Delete shot|Supprimer|Eliminar|Удалить", "<path d='M4 7h16M9 7V4h6v3M6 7l1 14h10l1-14'/>", [this]{ int r = strip->currentRow(); if (r < 0) return;
            auto *s = scenes.takeAt(r); qDeleteAll(view->trash.take(s)); view->setScene(nullptr); delete strip->takeItem(r); delete s; view->setScene(scenes.value(strip->currentRow())); });
        act(top, "إعادة|Redo|Rétablir|Rehacer|Повторить", "<path d='M15 5l5 5-5 5M20 10H10a6 6 0 000 12'/>", [this]{ view->redo(); }, QKeySequence(QKeySequence::Redo));
        act(top, "تسجيل فيديو|Record|Filmer|Grabar|Запись", "<rect x='2' y='6' width='14' height='12' rx='2'/><path d='M16 10l6-4v12l-6-4'/>", [this]{ startRecording(this); }, QKeySequence("Ctrl+Shift+R"));
        act(top, "طباعة|Print|Imprimer|Imprimir|Печать", "<path d='M7 8V3h10v5M7 17H3V8h18v9h-4M7 14h10v7H7z'/>", [this]{ QImage i = output(); if (i.isNull()) return;
            bool ok; double cm = QInputDialog::getDouble(this, "Tavrynexo", tr5("الهامش (سم)|Margin (cm)|Marge (cm)|Margen (cm)|Поля (см)"), 1, 0, 5, 1, &ok); if (!ok) return;
            QPrinter pr(QPrinter::HighResolution); pr.setPageMargins(QMarginsF(cm*10, cm*10, cm*10, cm*10), QPageLayout::Millimeter);
            QPrintDialog dlg(&pr, this); if (dlg.exec() != QDialog::Accepted) return;
            QPainter p(&pr); p.drawImage(QRect(QPoint(0, 0), i.size().scaled(p.viewport().size(), Qt::KeepAspectRatio)), i); }, QKeySequence(QKeySequence::Print));
        auto *side = new QToolBar; addToolBar(Qt::LeftToolBarArea, side); side->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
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
          {"سهم منحني|Curved arrow|Flèche courbe|Flecha curva|Изогнутая стрелка", "<path d='M4 19C4 9 10 6 19 7M15 3l5 4-4 5'/>"}};
        for (int k = 0; k < 11; ++k) { auto *x = act(side, tools[k].n, tools[k].s, [this, k]{ view->tool = Tool(k); view->setDragMode(k ? QGraphicsView::NoDrag : QGraphicsView::RubberBandDrag); });
            x->setCheckable(true); group->addAction(x); if (!k) x->setChecked(true); }
        side->addSeparator();
        act(side, "اللون|Color|Couleur|Color|Цвет", "<circle cx='12' cy='12' r='9'/><path d='M8 9h.1M12 7h.1M16 9h.1M8 14h.1'/>", [this]{ QColor c = QColorDialog::getColor(view->color, this); if (c.isValid()) view->color = c; });
        auto *width = new QSpinBox; width->setRange(1, 40); width->setValue(4); side->addWidget(width); connect(width, &QSpinBox::valueChanged, this, [this](int v){ view->w = v; });
        auto *dock = new QDockWidget; dock->setTitleBarWidget(new QWidget); dock->setFeatures(QDockWidget::NoDockWidgetFeatures); dock->setWidget(strip); addDockWidget(Qt::BottomDockWidgetArea, dock);
        strip->setViewMode(QListView::IconMode); strip->setFlow(QListView::LeftToRight); strip->setWrapping(false); strip->setIconSize(QSize(150, 85)); strip->setFixedHeight(130);
        connect(strip, &QListWidget::currentRowChanged, this, [this](int r){ view->setScene(scenes.value(r)); });
        auto *box = new QComboBox; box->addItems({"العربية", "English", "Français", "Español", "Русский"}); top->addSeparator(); top->addWidget(box);
        lang = qBound(0, cfg.value("lang", 0).toInt(), 4); box->setCurrentIndex(lang);
        connect(box, &QComboBox::currentIndexChanged, this, [this](int i){ lang = i; cfg.setValue("lang", i); retranslate(); });
        retranslate();
    }
};
int main(int argc, char **argv) {
    QApplication app(argc, argv); app.setStyle("Fusion"); app.setFont(QFont("Segoe UI", 10));
    QPalette p(QColor("#1b1e2b")); p.setColor(QPalette::Base, QColor("#141722")); p.setColor(QPalette::Highlight, QColor("#0f766e"));
    for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::HighlightedText}) p.setColor(r, QColor("#eef2ff"));
    app.setPalette(p); Main m; m.show(); return app.exec();
}
