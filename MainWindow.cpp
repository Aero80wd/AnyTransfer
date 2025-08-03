//
// Created by jiahang on 25-7-31.
//

// You may need to build the project (run Qt uic code generator) to get "ui_MainWindow.h" resolved

#include "MainWindow.h"
#include "ui_MainWindow.h"

bool copyFileToFilesFolder(const QString &sourceFilePath)
{
    // 检查源文件是否存在
    QFileInfo sourceInfo(sourceFilePath);
    if (!sourceInfo.exists()) {
        qDebug() << "源文件不存在:" << sourceFilePath;
        return false;
    }

    // 确保 ./files 目录存在，如果不存在则创建
    QDir filesDir("./files");
    if (!filesDir.exists()) {
        if (!filesDir.mkpath(".")) {
            qDebug() << "无法创建 ./files 目录";
            return false;
        }
        qDebug() << "已创建 ./files 目录";
    }

    // 构造目标文件路径
    QString destinationFilePath = "./files/" + sourceInfo.fileName();

    // 如果目标文件已存在，可以选择删除或重命名
    QFileInfo destinationInfo(destinationFilePath);
    if (destinationInfo.exists()) {
        qDebug() << "目标文件已存在，将覆盖:" << destinationFilePath;
        // 或者您可以选择重命名文件：
        // destinationFilePath = "./files/" + sourceInfo.baseName() +
        //                      "_" + QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss") +
        //                      "." + sourceInfo.suffix();
    }

    // 执行文件复制
    if (QFile::copy(sourceFilePath, destinationFilePath)) {
        qDebug() << "文件复制成功:" << sourceFilePath << " -> " << destinationFilePath;
        return true;
    } else {
        qDebug() << "文件复制失败:" << sourceFilePath;
        return false;
    }
}
QString getPreferredLocalIP()
{
    // 尝试获取第一个非回环的 IPv4 地址
    QList<QHostAddress> addresses = QNetworkInterface::allAddresses();

    foreach (const QHostAddress &address, addresses) {
        if (address.protocol() == QAbstractSocket::IPv4Protocol &&
            !address.isLoopback() &&
            !address.isLinkLocal() &&
            address != QHostAddress::LocalHost) {
            return address.toString();
            }
    }

    // 如果没有找到合适的地址，返回本地回环地址
    return QHostAddress(QHostAddress::LocalHost).toString();
}

MainWindow::MainWindow(QWidget *parent) :
    QMainWindow(parent), ui(new Ui::MainWindow) {
    ui->setupUi(this);
    udpSocket = new QUdpSocket(this);
    udpSocket->setSocketOption(QAbstractSocket::MulticastTtlOption,1);
    clientId = QUuid::createUuid().toString();
    initSlots();

}

MainWindow::~MainWindow() {
    delete ui;
}

void MainWindow::initSlots() {
    qDebug() << "MainWindow::initSlots";
    connect(ui->udp_start,&QPushButton::clicked,this,&MainWindow::do_udpStart_clicked);
    connect(ui->send_msg,&QPushButton::clicked,this,&MainWindow::do_msgSend_clicked);
    connect(udpSocket,&QUdpSocket::readyRead,this,&MainWindow::do_socketReadyRead,Qt::QueuedConnection);
    connect(ui->send_file,&QPushButton::clicked,this,&MainWindow::do_fileSend_clicked);
}

void MainWindow::do_udpStart_clicked() {

    qDebug() << "MainWindow::do_udpStart_clicked";
    QString ip = ui->udp_ip->text();
    udpSocket->setProxy(QNetworkProxy::NoProxy);
    // 验证IP地址是否有效
    if (!groupAddress.setAddress(ip)) {
        ui->msg_show->appendPlainText("[ERROR] 无效的IP地址: " + ip);
        return;
    }

    // 检查是否是多播地址
    if (!groupAddress.isMulticast()) {
        ui->msg_show->appendPlainText("[ERROR] 不是有效的多播地址: " + ip);
        return;
    }

    quint16 port = ui->udp_port->text().toUInt();
    if (port == 0) {
        ui->msg_show->appendPlainText("[ERROR] 无效的端口号");
        return;
    }

    // 检查 bind 是否成功
    if (udpSocket->bind(QHostAddress::AnyIPv4, port, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        qDebug() << "Socket bound successfully";

        // 检查 joinMulticastGroup 是否成功
        if (udpSocket->joinMulticastGroup(groupAddress)) {
            sendUdpMessage("<AT_MSGTYPE_NOTICE>||客户端" + clientId + "加入多播组");
            qDebug() << "Joined multicast group successfully";
        } else {
            ui->msg_show->appendPlainText("[ERROR] 无法加入多播组" + ip + ":" + QString::number(port));
            qDebug() << "Failed to join multicast group:" << udpSocket->errorString();
        }
    } else {
        ui->msg_show->appendPlainText("[ERROR] 绑定端口失败:" + QString::number(port));
        qDebug() << "Bind failed:" << udpSocket->errorString();
    }

    initHttpServer();

}
void MainWindow::do_msgSend_clicked() {
    quint16 port = ui->udp_port->text().toUInt();
    QString msg = ui->udp_msg->text();
    QByteArray datagram = msg.toUtf8();
    udpSocket->writeDatagram(datagram,groupAddress,port);
}

void MainWindow::sendUdpMessage(QString msg) {
    quint16 port = ui->udp_port->text().toUInt();
    QByteArray datagram = msg.toUtf8();
    udpSocket->writeDatagram(datagram,groupAddress,port);
}
void MainWindow::do_socketReadyRead() {
    while(udpSocket->hasPendingDatagrams())
    {
        QByteArray datagram;
        datagram.resize(udpSocket->pendingDatagramSize());
        QHostAddress peerAddr;
        quint16 peerPort;
        udpSocket->readDatagram(datagram.data(),datagram.size(),&peerAddr,&peerPort);

        QString str=datagram.data();
        if (str.contains("<AT_MSGTYPE_NOTICE>")) {
            ui->msg_show->appendPlainText("[NOTICE from client] " + str.split("||")[1]);
            continue;
        }
        QString peer="[从 "+peerAddr.toString()+":"+QString::number(peerPort)+" 发送] ";

        ui->msg_show->appendPlainText(peer+str);

        if (str.contains("<AT_MSGTYPE_FILE>")) {
            if (str.split("||")[1] == clientId) continue;
            QString fileUrl = str.split("||")[2];
            FileDownloader downloader;
            bool success = downloader.downloadFile(
                fileUrl,
                "./files/" + fileUrl.split("/").last()
            );
            if (success) {
                sendUdpMessage("文件" + fileUrl.split("/").last() + "成功接受");
            } else {
                sendUdpMessage("文件" + fileUrl.split("/").last() + "接受失败");
            }
        }
    }
}

void MainWindow::do_fileSend_clicked() {
    QString fileName = QFileDialog::getOpenFileName(this, tr("选择文件"), "", tr("所有文件 (*.*)"));
    copyFileToFilesFolder(fileName);
    QFileInfo fileInfo(fileName);
    sendUdpMessage("<AT_MSGTYPE_FILE>||" + clientId + "||http://" + getPreferredLocalIP() + ":" + QString::number(fileServerPort) + "/get_file/" + fileInfo.fileName());
}


void MainWindow::initHttpServer() {
    fileServer = new QHttpServer(this);
    fileServerPort = QRandomGenerator::global()->bounded(3000,10000);
    fileServer->route("/",[=] {
        return QHttpServerResponse("Emm....This the AnyTransfer's fileserver\n"
                                   "Please use https://serverIP:7777/get_file and file name to get file.");
    });
    fileServer->route("/get_file/<arg>", [](const QString &fileName) {
        QString filePath = "./files/" + fileName;
        if (QFile::exists(filePath)) {
            return QHttpServerResponse::fromFile(filePath);
        } else {
            return QHttpServerResponse("File not found");
        }
    });

    filetcpServer = new QTcpServer(this);

    if (filetcpServer->listen(QHostAddress::Any, fileServerPort)) {
        // 绑定到 QTcpServer
        if (fileServer->bind(filetcpServer)) {
            // 注意：某些版本可能需要调用一个隐式的启动方法
            // 尝试访问一下服务器是否工作
            sendUdpMessage("<AT_MSGTYPE_NOTICE>||" + clientId + "的文件服务器在端口" + QString::number(fileServerPort) + "启动成功！");
        } else {
            sendUdpMessage("<AT_MSGTYPE_NOTICE>||" + clientId + "的文件服务器无法绑定到QTcpServer！");
        }
    } else {
        sendUdpMessage("<AT_MSGTYPE_NOTICE>||" + clientId + "的文件服务器无法绑定到端口7777，请检查是否被占用！");
    }
}