#pragma once
#include <QAudioOutput>
#include <QMediaPlayer>
static bool runFfmpeg(QWidget *parent, QStringList args) {
    QProcess p; p.start(QCoreApplication::applicationDirPath() + "/ffmpeg.exe", QStringList{"-y", "-nostdin", "-loglevel", "error"} + args);
    if (!p.waitForStarted()) { QMessageBox::warning(parent, "Tavrynexo", "ffmpeg.exe: " + p.errorString()); return false; }
    QProgressDialog wait("FFmpeg…", "✖", 0, 0, parent); wait.setWindowModality(Qt::ApplicationModal); wait.show();
    QEventLoop loop; bool cancelled = false;
    QObject::connect(&p, &QProcess::finished, &loop, &QEventLoop::quit);
    QObject::connect(&wait, &QProgressDialog::canceled, &p, [&] { cancelled = true; p.kill(); });
    if (p.state() != QProcess::NotRunning) loop.exec();
    bool ok = !cancelled && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0; bool stopped = cancelled;
    wait.disconnect(&p); wait.close();
    if (!ok && !stopped) QMessageBox::warning(parent, "Tavrynexo", QString::fromUtf8(p.readAllStandardError()).right(800));
    return ok;
}
static void videoEditor(QWidget *parent) {
    QDialog d(parent); d.setWindowTitle(tr5("محرر الفيديو|Video editor|Éditeur vidéo|Editor de vídeo|Видеоредактор")); d.resize(820, 600);
    auto *layout = new QVBoxLayout(&d); auto *screen = new QVideoWidget; screen->setMinimumSize(640, 360); layout->addWidget(screen, 1);
    auto *player = new QMediaPlayer(&d); player->setVideoOutput(screen); player->setAudioOutput(new QAudioOutput(&d));
    auto *seek = new QSlider(Qt::Horizontal); auto *info = new QLabel; layout->addWidget(seek); layout->addWidget(info);
    QString file; qint64 from = 0, to = 0;
    auto time = [](qint64 ms) { return QTime(0, 0).addMSecs(int(ms)).toString("hh:mm:ss.zzz"); };
    auto show = [&] { info->setText(time(player->position()) + "    [ " + time(from) + " → " + time(to) + " ]"); };
    QObject::connect(player, &QMediaPlayer::durationChanged, &d, [&](qint64 n) { seek->setRange(0, int(n)); from = 0; to = n; show(); });
    QObject::connect(player, &QMediaPlayer::positionChanged, &d, [&](qint64 n) { if (!seek->isSliderDown()) seek->setValue(int(n)); show(); });
    QObject::connect(seek, &QSlider::sliderMoved, &d, [&](int v) { player->setPosition(v); });
    auto *quality = new QComboBox; quality->addItem("8 Mbps", "8M"); quality->addItem("4 Mbps", "4M"); quality->addItem("2 Mbps", "2M"); quality->addItem("20 Mbps (4K)", "20M");
    auto *mute = new QCheckBox(tr5("بدون صوت|Mute|Sans son|Sin sonido|Без звука"));
    auto *row = new QHBoxLayout; layout->addLayout(row);
    auto button = [&](const QString &text, QStyle::StandardPixmap ic, std::function<void()> f) {
        auto *b = new QPushButton(d.style()->standardIcon(ic), text); b->setAutoDefault(false); row->addWidget(b); QObject::connect(b, &QPushButton::clicked, &d, f); };
    auto target = [&](const char *name, const char *filter) { QString out = QFileDialog::getSaveFileName(&d, QString(), name, filter); return out == file ? QString() : out; };
    auto cut = [&] { return QStringList{"-ss", QString::number(from / 1000.0, 'f', 3), "-t", QString::number((to - from) / 1000.0, 'f', 3), "-i", file}; };
    button(tr5("فتح|Open|Ouvrir|Abrir|Открыть"), QStyle::SP_DirOpenIcon, [&] { QString f = QFileDialog::getOpenFileName(&d, QString(), QString(), "Video (*.mp4 *.mkv *.mov *.avi *.webm)"); if (f.isEmpty()) return; file = f; player->setSource(QUrl::fromLocalFile(f)); player->play(); });
    button("⏯", QStyle::SP_MediaPlay, [&] { if (player->playbackState() == QMediaPlayer::PlayingState) player->pause(); else player->play(); });
    button(tr5("البداية|Start|Début|Inicio|Начало"), QStyle::SP_MediaSkipBackward, [&] { from = player->position(); show(); });
    button(tr5("النهاية|End|Fin|Fin|Конец"), QStyle::SP_MediaSkipForward, [&] { to = player->position(); show(); });
    row->addWidget(quality); row->addWidget(mute);
    button("MP4", QStyle::SP_DialogSaveButton, [&] { if (file.isEmpty() || to <= from) return; QString out = target("cut.mp4", "MP4 (*.mp4)"); if (out.isEmpty()) return; player->pause();
        QStringList a = cut() << "-c:v" << "h264_mf" << "-b:v" << quality->currentData().toString(); if (mute->isChecked()) a << "-an"; else a << "-c:a" << "aac"; runFfmpeg(&d, a << out); });
    button("GIF", QStyle::SP_FileIcon, [&] { if (file.isEmpty() || to <= from) return; QString out = target("clip.gif", "GIF (*.gif)"); if (out.isEmpty()) return; player->pause();
        runFfmpeg(&d, cut() << "-vf" << "fps=12,scale='min(960,iw)':-1:flags=lanczos,split[a][b];[a]palettegen[p];[b][p]paletteuse" << "-loop" << "0" << out); });
    button(tr5("دمج|Merge|Fusionner|Unir|Объединить"), QStyle::SP_FileDialogDetailedView, [&] {
        QStringList in = QFileDialog::getOpenFileNames(&d, QString(), QString(), "MP4 (*.mp4)"); if (in.size() < 2) return; in.sort();
        QString out = QFileDialog::getSaveFileName(&d, QString(), "merged.mp4", "MP4 (*.mp4)"); if (out.isEmpty() || in.contains(out)) return;
        QTemporaryFile list; if (!list.open()) return; for (QString f : in) list.write("file '" + f.replace("'", "'\\''").toUtf8() + "'\n"); list.close();
        runFfmpeg(&d, {"-f", "concat", "-safe", "0", "-i", list.fileName(), "-c", "copy", out}); });
    d.exec(); player->disconnect(); seek->disconnect(); player->stop(); player->setVideoOutput(static_cast<QObject*>(nullptr));
}
static QPixmap sticker(const char *body) {
    QByteArray svg = QByteArray("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 48 48' stroke='white' stroke-width='2' stroke-linejoin='round'>") + body + "</svg>";
    QPixmap p(144, 144); p.fill(Qt::transparent); QPainter q(&p); QSvgRenderer r(svg); r.render(&q); q.end(); return p;
}
static const char *STICKERS[] = {
    "<circle cx='24' cy='24' r='22' fill='#16a34a'/><path d='M12 25l8 8 16-17' fill='none' stroke-width='6'/>",
    "<circle cx='24' cy='24' r='22' fill='#dc2626'/><path d='M15 15l18 18M33 15L15 33' stroke-width='6'/>",
    "<path d='M24 3l22 40H2z' fill='#f59e0b'/><path d='M24 17v12M24 36v1' stroke-width='5'/>",
    "<path d='M24 2l7 14 15 2-11 11 3 16-14-8-14 8 3-16L2 18l15-2z' fill='#facc15'/>",
    "<path d='M24 44C-14 20 10-6 24 13 38-6 62 20 24 44z' fill='#e11d48'/>",
    "<circle cx='24' cy='24' r='22' fill='#2563eb'/><path d='M24 22v15M24 12v1' stroke-width='6'/>",
    "<circle cx='24' cy='24' r='22' fill='#7c3aed'/><path d='M17 18c0-10 15-10 15-1 0 7-8 6-8 13M24 37v1' fill='none' stroke-width='5'/>",
    "<path d='M3 5h42v29H22L10 45V34H3z' fill='#0d9488'/><path d='M12 19h1M24 19h1M36 19h1' stroke-width='5' stroke-linecap='round'/>",
    "<path d='M24 46S8 29 8 18a16 16 0 0132 0c0 11-16 28-16 28z' fill='#ea580c'/><circle cx='24' cy='18' r='6' fill='white'/>",
    "<path d='M3 17h22V6l21 18-21 18V31H3z' fill='#db2777'/>"};
