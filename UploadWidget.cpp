//
// Created by JH182 on 25-8-4.
//

// You may need to build the project (run Qt uic code generator) to get "ui_UploadWidget.h" resolved

#include "UploadWidget.h"

#include <QDragEnterEvent>
#include <QScreen>
#include<QDropEvent>
#include<QMimeData>
#include "ui_UploadWidget.h"


UploadWidget::UploadWidget(QWidget *parent) :
    QWidget(parent), ui(new Ui::UploadWidget) {
    ui->setupUi(this);
    setWindowFlags(Qt::WindowType::FramelessWindowHint | Qt::WindowType::Tool | Qt::WindowType::WindowStaysOnTopHint);
    setAttribute(Qt::WidgetAttribute::WA_TranslucentBackground);
    connect(ui->open_folder, &QPushButton::clicked, this, &UploadWidget::do_openFolder_clicked);
    connect(ui->file_select, &QPushButton::clicked, this, [this]() {
        emit uploadFile();
    });
    QScreen *scr = qApp->primaryScreen();
    int scr_w = scr->size().width();
    int scr_h = scr->size().height();
    show_ani = new QPropertyAnimation(this,"pos");
    show_ani->setDuration(400);
    show_ani->setEasingCurve(QEasingCurve::InOutCubic);
    show_ani->setStartValue(QPoint(scr_w - 15, (scr_h - height()) / 2*0.9));
    show_ani->setEndValue(QPoint((scr_w - width()) * 0.9975, (scr_h - height()) / 2*0.9));
    // 实例化阴影效果
    QGraphicsDropShadowEffect *shadow = new QGraphicsDropShadowEffect(ui->frame);
    // 设置阴影距离
    shadow->setOffset(0, 0);
    // 设置阴影颜色
    shadow->setColor(QColor("#444444"));
    // 设置阴影圆角
    shadow->setBlurRadius(20);
    ui->frame->setGraphicsEffect(shadow);
    startTimer(10);
    installEventFilter(this);
    setAcceptDrops(true);

}

UploadWidget::~UploadWidget() {
    delete ui;
}

void UploadWidget::do_openFolder_clicked() {
    QDir currentDir = QDir::current();
    QString targetDirPath = currentDir.filePath("files");
    QDir targetDir(targetDirPath);

    // 如果 files 文件夹不存在，则创建
    if (!targetDir.exists()) {
        if (!currentDir.mkdir("files")) {
            QMessageBox::warning(nullptr, "错误", "无法创建 files 文件夹！");
        }
    }
    QDesktopServices::openUrl(QUrl("file:///" + QDir::currentPath() + "/files"));
}

// void UploadWidget::enterEvent(QEnterEvent *event) {
//     if (show_flag) return;
//     show_flag = true;
//     show_ani->setDirection(QAbstractAnimation::Forward);
//     show_ani->start();
// }
//
// void UploadWidget::leaveEvent(QEvent *event) {
//     if (!show_flag) return;
//     QScreen *scr = qApp->primaryScreen();
//     int scr_w = scr->size().width();
//     int scr_h = scr->size().height();
//     if (QCursor::pos(scr).x() > scr_w - 15) {
//         return;
//     }
//     show_flag = false;
//     show_ani->setDirection(QAbstractAnimation::Backward);
//     show_ani->start();
// }

// void UploadWidget::dragEnterEvent(QDragEnterEvent *event) {
//     //if (event->mimeData()->hasFormat("text/uri-list"))
//         event->acceptProposedAction();
//
// }
//
// void UploadWidget::dropEvent(QDropEvent *event) {
//     QList<QUrl> urls = event->mimeData()->urls();
//     if (urls.isEmpty()) return;
//     for (int i = 0;i<urls.size();i++) {
//         emit sendaFile(urls[i].toLocalFile());
//     }
//
// }

bool UploadWidget::eventFilter(QObject *watch, QEvent *event) {

    if (event->type() == QEvent::DragEnter) {
        qDebug() << "Drag enter";
        QDragEnterEvent *e = static_cast<QDragEnterEvent *>(event);
        if (e->mimeData()->hasFormat("text/uri-list")) {
            e->acceptProposedAction();
        }
        return true;
    }
    if (event->type() == QEvent::Drop) {
        qDebug() << "Drop";
        QDropEvent *e = static_cast<QDropEvent *>(event);
        QList<QUrl> urls = e->mimeData()->urls();
        if (urls.isEmpty()) return QWidget::eventFilter(watch, event);
        for (int i = 0;i<urls.size();i++) {
            emit sendaFile(urls[i].toLocalFile());
        }
        return true;
    }
    return QWidget::eventFilter(watch, event);
}
void UploadWidget::timerEvent(QTimerEvent *event) {
    QScreen *scr = qApp->primaryScreen();
    int scr_w = scr->size().width();
    if (show_flag && show_ani->state() == QAbstractAnimation::Stopped) {
        move((scr_w - width()) * 0.9975, (QCursor::pos().y() - height()/2));
    }
    if (QCursor::pos().x() > scr_w-10) {
        if (show_flag) return;
        show_ani->setEndValue(QPoint((scr_w - width()) * 0.9975, (QCursor::pos().y() - height()/2)));
        show_flag = true;
        show_ani->setDirection(QAbstractAnimation::Forward);
        show_ani->start();

    }
    if (QCursor::pos().x() < scr_w-width()-10){
        if (!show_flag) return;
        show_ani->setEndValue(QPoint((scr_w - width()) * 0.9975, (QCursor::pos().y() - height()/2)));
        show_flag = false;
        show_ani->setDirection(QAbstractAnimation::Backward);
        show_ani->start();
    }
}