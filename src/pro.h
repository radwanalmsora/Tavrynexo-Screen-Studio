#pragma once
// rows the page moved up between two frames (0 = no reliable match); top 1/6 skipped for sticky headers
static int scrollShift(const QImage &a, const QImage &b) {
    int h = a.height(), w = a.width(), top = h / 6, best = 0; double score = 0.03;
    for (int s = 1; s < h - top - h / 8; ++s) { int bad = 0, total = ((h - s - top + 2) / 3) * ((w + 6) / 7);
        for (int y = top; y < h - s && bad < score * total; y += 3) { auto *p = reinterpret_cast<const QRgb*>(a.constScanLine(y + s)); auto *q = reinterpret_cast<const QRgb*>(b.constScanLine(y));
            for (int x = 0; x < w; x += 7) bad += p[x] != q[x]; }
        if (bad < score * total) { score = double(bad) / total; best = s; if (!bad) break; } }
    return best;
}
static bool savePsd(const QImage &src, const QString &file) { // flat 8-bit RGB PSD
    QImage i = src.convertToFormat(QImage::Format_RGB32); if (i.width() > 30000 || i.height() > 30000) return false;
    QSaveFile o(file); if (!o.open(QIODevice::WriteOnly)) return false; QDataStream s(&o);
    s.writeRawData("8BPS", 4); s << quint16(1) << quint32(0) << quint16(0) << quint16(3) << quint32(i.height()) << quint32(i.width()) << quint16(8) << quint16(3);
    s << quint32(0) << quint32(0) << quint32(0) << quint16(0); QByteArray row(i.width(), 0);
    for (int shift : {16, 8, 0}) for (int y = 0; y < i.height(); ++y) { auto *p = reinterpret_cast<const QRgb*>(i.constScanLine(y));
        for (int x = 0; x < i.width(); ++x) row[x] = char(p[x] >> shift); s.writeRawData(row.constData(), row.size()); }
    return o.commit();
}
// split content on a plain background (colour of the top-left pixel) into separate blocks
static QList<QRect> findObjects(const QImage &img) {
    const int n = 8; int cw = (img.width() + n - 1) / n, ch = (img.height() + n - 1) / n; QRgb bg = img.pixel(0, 0); QByteArray ink(cw * ch, 0);
    for (int y = 0; y < img.height(); ++y) for (int x = 0; x < img.width(); ++x) { QRgb c = img.pixel(x, y);
        if (qAbs(qRed(c)-qRed(bg)) + qAbs(qGreen(c)-qGreen(bg)) + qAbs(qBlue(c)-qBlue(bg)) > 30) ink[(y/n)*cw + x/n] = 1; }
    QList<QRect> out;
    for (int k = 0; k < ink.size() && out.size() < 500; ++k) { if (!ink[k]) continue; ink[k] = 0; QList<QPoint> st{QPoint(k % cw, k / cw)}; QRect box(st.first(), QSize(1, 1));
        while (!st.isEmpty()) { QPoint p = st.takeLast(); box |= QRect(p, QSize(1, 1));
            for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) { int x = p.x() + dx, y = p.y() + dy;
                if (x >= 0 && y >= 0 && x < cw && y < ch && ink[y*cw + x]) { ink[y*cw + x] = 0; st << QPoint(x, y); } } }
        out << QRect(box.topLeft() * n, box.size() * n).intersected(img.rect()); }
    return out;
}
// offline OCR through the engine built into Windows 10/11
static void runOcr(QWidget *parent, const QImage &img, const QString &language) {
    static const char *script = R"PS(param($p,$out,$lang)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Runtime.WindowsRuntime
$null=[Windows.Media.Ocr.OcrEngine,Windows.Foundation,ContentType=WindowsRuntime]
$null=[Windows.Graphics.Imaging.BitmapDecoder,Windows.Foundation,ContentType=WindowsRuntime]
$null=[Windows.Storage.StorageFile,Windows.Foundation,ContentType=WindowsRuntime]
$null=[Windows.Globalization.Language,Windows.Foundation,ContentType=WindowsRuntime]
$m=([System.WindowsRuntimeSystemExtensions].GetMethods()|?{$_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1'})[0]
function Wait($o,$t){$k=$m.MakeGenericMethod($t).Invoke($null,@($o));$null=$k.Wait(-1);$k.Result}
$f=Wait ([Windows.Storage.StorageFile]::GetFileFromPathAsync($p)) ([Windows.Storage.StorageFile])
$s=Wait ($f.OpenAsync([Windows.Storage.FileAccessMode]::Read)) ([Windows.Storage.Streams.IRandomAccessStream])
$d=Wait ([Windows.Graphics.Imaging.BitmapDecoder]::CreateAsync($s)) ([Windows.Graphics.Imaging.BitmapDecoder])
$b=Wait ($d.GetSoftwareBitmapAsync()) ([Windows.Graphics.Imaging.SoftwareBitmap])
$e=[Windows.Media.Ocr.OcrEngine]::TryCreateFromLanguage([Windows.Globalization.Language]::new($lang))
if(!$e){[Console]::Error.WriteLine("OCR language not installed: $lang");exit 2}
$r=Wait ($e.RecognizeAsync($b)) ([Windows.Media.Ocr.OcrResult])
[IO.File]::WriteAllLines($out,[string[]]@($r.Lines|%{$_.Text}))
)PS";
    QTemporaryDir dir; QString ps = dir.filePath("ocr.ps1"), png = dir.filePath("in.png"), txt = dir.filePath("out.txt");
    { QFile f(ps); if (!f.open(QIODevice::WriteOnly)) return; f.write(script); }
    QImage big = img.width() < 2000 && img.height() < 4000 ? img.scaled(img.size() * 2, Qt::KeepAspectRatio, Qt::SmoothTransformation) : img; big.save(png);
    QApplication::setOverrideCursor(Qt::WaitCursor); QProcess p;
    p.start("powershell.exe", {"-NoProfile", "-ExecutionPolicy", "Bypass", "-File", QDir::toNativeSeparators(ps), QDir::toNativeSeparators(png), QDir::toNativeSeparators(txt), language});
    bool done = p.waitForFinished(60000); QApplication::restoreOverrideCursor();
    QFile r(txt); if (!done || p.exitCode() != 0 || !r.open(QIODevice::ReadOnly)) { QMessageBox::warning(parent, "OCR", QString::fromLocal8Bit(p.readAllStandardError()).left(600)); return; }
    QDialog d(parent); d.resize(560, 420); d.setWindowTitle("OCR"); auto *l = new QVBoxLayout(&d); auto *edit = new QPlainTextEdit(QString::fromUtf8(r.readAll()).remove(QChar(0xFEFF))); l->addWidget(edit);
    QApplication::clipboard()->setText(edit->toPlainText()); d.exec();
}
