//
// Created by JH182 on 25-8-4.
//

#ifndef UPLOADWIDGET_H
#define UPLOADWIDGET_H

#include <QWidget>
#include <QDesktopServices>
#include <QUrl>
#include<QDir>
#include<QMessageBox>
#include <QProgressBar>
#include<QPropertyAnimation>
#include<QGraphicsDropShadowEffect>
#include<QCursor>
QT_BEGIN_NAMESPACE
namespace Ui { class UploadWidget; }
QT_END_NAMESPACE

class UploadWidget : public QWidget {
Q_OBJECT

public:
    explicit UploadWidget(QWidget *parent = nullptr);
    ~UploadWidget() override;
private slots:
    void do_openFolder_clicked();
signals:
    void uploadFile();
    void sendaFile(QString filepath);
private:
    bool eventFilter(QObject *watch, QEvent *event) override;
    void timerEvent(QTimerEvent *event) override;
    //void enterEvent(QEnterEvent *event) override;
    //void leaveEvent(QEvent *event) override;
    // void dragEnterEvent(QDragEnterEvent *event) override;
    // void dropEvent(QDropEvent *event) override;
private:
    bool show_flag = false;
    QPropertyAnimation *show_ani;
    Ui::UploadWidget *ui;
};


#endif //UPLOADWIDGET_H
