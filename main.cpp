#include <QApplication>
#include <QPushButton>
#include"MainWindow.h"
#include"UploadWidget.h"
#include<QMessageBox>
#include <QScreen>

QString getStyleSheet(QString filen) {
    QFile file(filen);
    file.open(QFile::ReadOnly);
    QTextStream filetext(&file);
    QString stylesheet = filetext.readAll();
    return stylesheet;

}
int main(int argc, char *argv[]) {
    QApplication a(argc, argv);
    a.setApplicationName("万能中转站");
    qApp->setStyleSheet(getStyleSheet(":/res/qss/global.qss"));
    QScreen *scr = a.primaryScreen();
    int scr_w = scr->size().width();
    int scr_h = scr->size().height();
    MainWindow *w = new MainWindow();
    //w->show();
    UploadWidget *u = new UploadWidget();
    u->show();
    u->move(scr_w, (scr_h - u->height()) / 2*0.9);
    QObject::connect(u, &UploadWidget::uploadFile, w, &MainWindow::do_fileSend_clicked);
    QObject::connect(u, &UploadWidget::sendaFile, w, &MainWindow::sendFile);
    return a.exec();
}