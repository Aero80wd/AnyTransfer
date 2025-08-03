//
// Created by jiahang on 25-7-31.
//

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include<QUdpSocket>
#include<QNetworkProxy>
#include<QFileDialog>
#include<QHttpServer>
#include<QUuid>
#include<QMessageBox>
#include<QTcpServer>
#include"FileDownloader.h"
#include<QNetworkInterface>
#include<QRandomGenerator>
#include<QProgressDialog>
QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow {
Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
private:
    void initSlots();
    void sendUdpMessage(QString msg);
    void initHttpServer();
private slots:
    void do_udpStart_clicked();
    void do_msgSend_clicked();
    void do_socketReadyRead();
    void do_fileSend_clicked();
private:
    QUdpSocket *udpSocket;
    QHostAddress groupAddress;
    QString clientId;
    QHttpServer *fileServer;
    QTcpServer *filetcpServer;
    int fileServerPort;
private:
    Ui::MainWindow *ui;
};


#endif //MAINWINDOW_H
