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
// declared here to avoid windows.h name clashes (e.g. Ellipse)
extern "C" __declspec(dllimport) int __stdcall SetWindowDisplayAffinity(void *, unsigned long);

static void startRecording(QMainWindow *main) {
    QDialog d(main); d.setWindowTitle(tr5("تسجيل الشاشة|Screen recording|Enregistrement|Grabación|Запись экрана"));
    auto *form = new QFormLayout(&d);
    auto *scr = new QComboBox; for (auto *s : QGuiApplication::screens()) scr->addItem(s->name());
    auto *mic = new QCheckBox(tr5("الميكروفون|Microphone|Microphone|Micrófono|Микрофон"));
    auto *cam = new QCheckBox(tr5("الكاميرا|Webcam|Webcam|Cámara web|Веб-камера"));
    mic->setEnabled(!QMediaDevices::audioInputs().isEmpty()); cam->setEnabled(!QMediaDevices::videoInputs().isEmpty());
    auto *quality = new QComboBox;
    quality->addItem(tr5("جودة عالية|High quality|Haute qualité|Alta calidad|Высокое качество"), int(QMediaRecorder::HighQuality));
    quality->addItem(tr5("حجم أصغر|Smaller file|Fichier léger|Archivo pequeño|Меньший файл"), int(QMediaRecorder::LowQuality));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    for (QWidget *w : {static_cast<QWidget*>(scr), static_cast<QWidget*>(mic), static_cast<QWidget*>(cam), static_cast<QWidget*>(quality), static_cast<QWidget*>(buttons)}) form->addRow(w);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    if (d.exec() != QDialog::Accepted) return;
    QString file = QFileDialog::getSaveFileName(main, QString(), "tutorial.mp4", "MP4 (*.mp4)");
    if (file.isEmpty()) return;
    QScreen *target = QGuiApplication::screens().value(scr->currentIndex(), QGuiApplication::primaryScreen());
    auto *root = new QObject(main);
    auto *session = new QMediaCaptureSession(root);
    auto *capture = new QScreenCapture(root); capture->setScreen(target); session->setScreenCapture(capture);
    if (mic->isChecked()) session->setAudioInput(new QAudioInput(QMediaDevices::defaultAudioInput(), root));
    QVideoWidget *preview = nullptr;
    if (cam->isChecked()) { // movable webcam window, recorded as part of the screen
        auto *camera = new QCamera(QMediaDevices::defaultVideoInput(), root); auto *cs = new QMediaCaptureSession(root);
        preview = new QVideoWidget; preview->setWindowFlags(Qt::Tool | Qt::WindowStaysOnTopHint); preview->resize(320, 240);
        preview->move(target->availableGeometry().bottomLeft() + QPoint(20, -270));
        cs->setCamera(camera); cs->setVideoOutput(preview); preview->show(); camera->start();
    }
    auto *rec = new QMediaRecorder(root); session->setRecorder(rec);
    QMediaFormat fmt(QMediaFormat::MPEG4); fmt.setVideoCodec(QMediaFormat::VideoCodec::H264); fmt.setAudioCodec(QMediaFormat::AudioCodec::AAC);
    rec->setMediaFormat(fmt); rec->setQuality(QMediaRecorder::Quality(quality->currentData().toInt())); rec->setOutputLocation(QUrl::fromLocalFile(file));
    auto *stop = new QPushButton("■ 00:00:00"); stop->setWindowFlags(Qt::FramelessWindowHint | Qt::Tool | Qt::WindowStaysOnTopHint);
    stop->setStyleSheet("background:#e11d48;color:white;padding:10px 20px;font-weight:bold");
    SetWindowDisplayAffinity(reinterpret_cast<void*>(stop->winId()), 0x11); // hide button from the video
    auto finish = [=] { stop->hide(); stop->deleteLater(); if (preview) { preview->hide(); preview->deleteLater(); } root->deleteLater(); main->show(); };
    QObject::connect(stop, &QPushButton::clicked, rec, &QMediaRecorder::stop);
    QObject::connect(rec, &QMediaRecorder::recorderStateChanged, root, [=](QMediaRecorder::RecorderState s) { if (s == QMediaRecorder::StoppedState) finish(); });
    QObject::connect(rec, &QMediaRecorder::errorOccurred, root, [=](QMediaRecorder::Error, const QString &text) { QString m = text; finish(); QMessageBox::warning(main, "Tavrynexo", m); });
    auto *timer = new QTimer(root);
    QObject::connect(timer, &QTimer::timeout, stop, [=] { stop->setText("■ " + QTime(0, 0).addMSecs(int(rec->duration())).toString("hh:mm:ss")); });
    timer->start(500); main->hide(); stop->move(target->geometry().center().x() - 70, target->geometry().top() + 10); stop->show();
    capture->start(); QTimer::singleShot(400, rec, &QMediaRecorder::record);
}
