#pragma once
#include <QAudioDevice>
#include <QAudioInput>
#include <QCamera>
#include <QCameraDevice>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QMediaFormat>
#include <QMediaRecorder>
#include <QScreenCapture>
#include <QVideoWidget>

static void startRecording(QMainWindow *main) {
    QDialog d(main); d.setWindowTitle(tr5("تسجيل الشاشة|Screen recording|Enregistrement|Grabación|Запись экрана"));
    auto *form = new QFormLayout(&d);
    auto *scr = new QComboBox; for (auto *s : QGuiApplication::screens()) scr->addItem(s->name());
    auto *mic = new QCheckBox(tr5("الميكروفون|Microphone|Microphone|Micrófono|Микрофон"));
    auto *cam = new QCheckBox(tr5("الكاميرا|Webcam|Webcam|Cámara web|Веб-камера"));
    mic->setEnabled(!QMediaDevices::audioInputs().isEmpty()); cam->setEnabled(!QMediaDevices::videoInputs().isEmpty());
    auto *separate = new QCheckBox(tr5("حفظ الكاميرا في ملف منفصل|Save webcam as separate file|Webcam dans un fichier séparé|Cámara en archivo aparte|Камера в отдельный файл"));
    separate->setEnabled(false); QObject::connect(cam, &QCheckBox::toggled, separate, &QWidget::setEnabled);
    auto *quality = new QComboBox;
    quality->addItem(tr5("جودة عالية|High quality|Haute qualité|Alta calidad|Высокое качество"), int(QMediaRecorder::HighQuality));
    quality->addItem(tr5("حجم أصغر|Smaller file|Fichier léger|Archivo pequeño|Меньший файл"), int(QMediaRecorder::LowQuality));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    for (QWidget *w : {static_cast<QWidget*>(scr), static_cast<QWidget*>(mic), static_cast<QWidget*>(cam), static_cast<QWidget*>(quality), static_cast<QWidget*>(buttons)}) form->addRow(w);
    auto *delay = new QSpinBox; delay->setRange(0, 3600); delay->setPrefix("⏱ "); delay->setSuffix(" s"); form->insertRow(4, delay);
    auto *limit = new QSpinBox; limit->setRange(0, 600); limit->setPrefix("⏹ "); limit->setSuffix(" min"); form->insertRow(5, limit); form->insertRow(3, separate);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    if (d.exec() != QDialog::Accepted) return;
    QString file = QFileDialog::getSaveFileName(main, QString(), "tutorial.mp4", "MP4 (*.mp4)");
    if (file.isEmpty()) return;
    QScreen *target = QGuiApplication::screens().value(scr->currentIndex(), QGuiApplication::primaryScreen());
    int wait = delay->value() * 1000, maxMs = limit->value() * 60000;
    auto *root = new QObject(main);
    auto *session = new QMediaCaptureSession(root);
    auto *capture = new QScreenCapture(root); capture->setScreen(target); session->setScreenCapture(capture);
    if (mic->isChecked()) session->setAudioInput(new QAudioInput(QMediaDevices::defaultAudioInput(), root));
    QVideoWidget *preview = nullptr; QMediaRecorder *camRec = nullptr;
    if (cam->isChecked()) { // movable webcam window, recorded as part of the screen
        auto *camera = new QCamera(QMediaDevices::defaultVideoInput(), root); auto *cs = new QMediaCaptureSession(root);
        preview = new QVideoWidget; preview->setWindowFlags(Qt::Tool | Qt::WindowStaysOnTopHint); preview->resize(320, 240);
        preview->move(target->availableGeometry().bottomLeft() + QPoint(20, -270));
        cs->setCamera(camera); cs->setVideoOutput(preview); preview->show(); camera->start();
        if (separate->isChecked()) { camRec = new QMediaRecorder(root); cs->setRecorder(camRec); SetWindowDisplayAffinity(reinterpret_cast<HWND>(preview->winId()), 0x11); }
    }
    auto *rec = new QMediaRecorder(root); session->setRecorder(rec);
    QMediaFormat fmt(QMediaFormat::MPEG4); fmt.setVideoCodec(QMediaFormat::VideoCodec::H264); fmt.setAudioCodec(QMediaFormat::AudioCodec::AAC);
    rec->setMediaFormat(fmt); rec->setQuality(QMediaRecorder::Quality(quality->currentData().toInt())); rec->setOutputLocation(QUrl::fromLocalFile(file));
    if (camRec) { QFileInfo info(file); QMediaFormat f(QMediaFormat::MPEG4); f.setVideoCodec(QMediaFormat::VideoCodec::H264); camRec->setMediaFormat(f);
        camRec->setOutputLocation(QUrl::fromLocalFile(info.dir().filePath(info.completeBaseName() + "_camera.mp4"))); }
    auto *stop = new QPushButton("■ 00:00:00"); stop->setWindowFlags(Qt::FramelessWindowHint | Qt::Tool | Qt::WindowStaysOnTopHint);
    stop->setStyleSheet("background:#e11d48;color:white;padding:10px 20px;font-weight:bold");
    SetWindowDisplayAffinity(reinterpret_cast<HWND>(stop->winId()), 0x11); // hide button from the video
    auto finish = [=] { stop->hide(); stop->deleteLater(); if (preview) { preview->hide(); preview->deleteLater(); } root->deleteLater(); main->show(); };
    QObject::connect(stop, &QPushButton::clicked, root, [=] { if (rec->recorderState() == QMediaRecorder::StoppedState) finish(); else rec->stop(); });
    auto stopped = [=](QMediaRecorder::RecorderState s) { if (s != QMediaRecorder::StoppedState || rec->recorderState() != QMediaRecorder::StoppedState) return;
        if (camRec && camRec->recorderState() != QMediaRecorder::StoppedState) camRec->stop(); else finish(); };
    QObject::connect(rec, &QMediaRecorder::recorderStateChanged, root, stopped);
    if (camRec) QObject::connect(camRec, &QMediaRecorder::recorderStateChanged, root, stopped);
    QObject::connect(rec, &QMediaRecorder::errorOccurred, root, [=](QMediaRecorder::Error, const QString &text) { QString m = text; finish(); QMessageBox::warning(main, "Tavrynexo", m); });
    auto *timer = new QTimer(root);
    QObject::connect(timer, &QTimer::timeout, stop, [=] { stop->setText("■ " + QTime(0, 0).addMSecs(int(rec->duration())).toString("hh:mm:ss")); if (maxMs && rec->duration() >= maxMs) rec->stop(); });
    timer->start(500); main->hide(); stop->move(target->geometry().center().x() - 70, target->geometry().top() + 10); stop->show();
    capture->start(); QTimer::singleShot(400 + wait, rec, &QMediaRecorder::record);
    if (camRec) QTimer::singleShot(400 + wait, camRec, &QMediaRecorder::record);
}
