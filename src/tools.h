#pragma once
#include <QAbstractNativeEventFilter>
#include <algorithm>
class HotKeys : public QAbstractNativeEventFilter {
    QHash<int, QAction*> map;
public:
    HWND hwnd = nullptr;
    bool set(int id, const QKeySequence &k, QAction *a) {
        UnregisterHotKey(hwnd, id); map.remove(id); if (k.isEmpty()) return true;
        int key = k[0].key(); auto m = k[0].keyboardModifiers(); unsigned vk = 0;
        bool fkey = key >= Qt::Key_F1 && key <= Qt::Key_F12;
        if (fkey) vk = 0x70 + key - Qt::Key_F1; else if ((key >= Qt::Key_A && key <= Qt::Key_Z) || (key >= Qt::Key_0 && key <= Qt::Key_9)) vk = key;
        unsigned mods = (m & Qt::AltModifier ? 1 : 0) | (m & Qt::ControlModifier ? 2 : 0) | (m & Qt::ShiftModifier ? 4 : 0);
        if (!vk || (!mods && !fkey) || !RegisterHotKey(hwnd, id, mods | 0x4000, vk)) return false;
        map[id] = a; return true;
    }
    bool nativeEventFilter(const QByteArray &type, void *msg, qintptr *) override {
        struct Msg { void *hwnd; unsigned message; quintptr wParam; };
        auto *m = static_cast<Msg*>(msg);
        if (type != "windows_generic_MSG" || m->message != 0x0312 || !map.contains(int(m->wParam))) return false;
        map[int(m->wParam)]->trigger(); return true;
    }
};
class FloatBar : public QToolBar {
    QPoint grabAt;
public:
    FloatBar() { setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint); setIconSize(QSize(28, 28)); setContentsMargins(16, 6, 16, 6); setCursor(Qt::SizeAllCursor); }
    void mousePressEvent(QMouseEvent *e) override { grabAt = e->globalPosition().toPoint() - pos(); }
    void mouseMoveEvent(QMouseEvent *e) override { if (e->buttons() & Qt::LeftButton) move(e->globalPosition().toPoint() - grabAt); }
    void mouseReleaseEvent(QMouseEvent *) override { // snap to the nearest screen edge
        QRect g = screen()->availableGeometry(); QPoint p = pos();
        int d[4] = {p.x() - g.left(), g.right() - frameGeometry().right(), p.y() - g.top(), g.bottom() - frameGeometry().bottom()};
        int k = int(std::min_element(d, d + 4) - d); setOrientation(k < 2 ? Qt::Vertical : Qt::Horizontal); adjustSize();
        int x = k == 0 ? g.left() : k == 1 ? g.right() - width() + 1 : p.x(); int y = k == 2 ? g.top() : k == 3 ? g.bottom() - height() + 1 : p.y();
        move(qMax(g.left(), qMin(x, g.right() - width() + 1)), qMax(g.top(), qMin(y, g.bottom() - height() + 1)));
    }
};
class Bubble : public QWidget { // click ring (empty text) or key caption
    QTimer off;
public:
    QString text;
    Bubble() { setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput);
        setAttribute(Qt::WA_TranslucentBackground); setAttribute(Qt::WA_ShowWithoutActivating); off.setSingleShot(true); connect(&off, &QTimer::timeout, this, &QWidget::hide); }
    void flash(int ms) { show(); update(); off.start(ms); }
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
        if (text.isEmpty()) { p.setPen(QPen(QColor(255, 200, 0), 5)); p.setBrush(QColor(255, 220, 0, 60)); p.drawEllipse(rect().adjusted(4, 4, -4, -4)); return; }
        p.setPen(Qt::NoPen); p.setBrush(QColor(16, 24, 61, 220)); p.drawRoundedRect(rect(), 14, 14); p.setPen(Qt::white); p.setFont(QFont("Segoe UI", 20, QFont::Bold)); p.drawText(rect(), Qt::AlignCenter, text); }
};
static QString pressedKeys() {
    auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
    QStringList out;
    for (int v = 0x30; v <= 0x5A; ++v) if (down(v)) out << QString(QChar(v));
    for (int v = 0x70; v <= 0x7B; ++v) if (down(v)) out << QString("F%1").arg(v - 0x6F);
    const std::pair<int, const char*> named[] = {{8, "Backspace"}, {9, "Tab"}, {13, "Enter"}, {27, "Esc"}, {32, "Space"}, {37, "←"}, {38, "↑"}, {39, "→"}, {40, "↓"}, {46, "Del"}};
    for (auto &n : named) if (down(n.first)) out << QString::fromUtf8(n.second);
    if (out.isEmpty()) return QString();
    if (down(0x10)) out.prepend("Shift"); if (down(0x12)) out.prepend("Alt"); if (down(0x11)) out.prepend("Ctrl");
    return out.join(" + ");
}
