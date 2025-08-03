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
        QMessageBox::warning(nullptr, "错误", "源文件不存在：" + sourceFilePath);
        return false;
    }

    if (!sourceInfo.isFile()) {
        QMessageBox::warning(nullptr, "错误", "路径不是文件：" + sourceFilePath);
        return false;
    }

    // 构建目标目录：当前可执行程序所在目录下的 files 文件夹
    QDir currentDir = QDir::current();
    QString targetDirPath = currentDir.filePath("files");
    QDir targetDir(targetDirPath);

    // 如果 files 文件夹不存在，则创建
    if (!targetDir.exists()) {
        if (!currentDir.mkdir("files")) {
            QMessageBox::warning(nullptr, "错误", "无法创建 files 文件夹！");
            return false;
        }
    }

    // 构建目标文件路径
    QString targetFilePath = targetDir.filePath(sourceInfo.fileName());

    // 打开源文件
    QFile sourceFile(sourceFilePath);
    if (!sourceFile.open(QIODevice::ReadOnly)) {
        //QMessageBox::warning(nullptr, "错误", "无法打开源文件！");
        return false;
    }

    // 打开目标文件
    QFile destFile(targetFilePath);
    if (!destFile.open(QIODevice::WriteOnly)) {
        sourceFile.close();
        //QMessageBox::warning(nullptr, "错误", "无法创建目标文件！");
        return false;
    }

    // 创建进度条对话框
    QProgressDialog progress("正在拷贝文件...", "取消", 0, 100, nullptr);
    progress.setWindowModality(Qt::WindowModal);
    progress.setWindowTitle("文件拷贝中...");
    progress.setValue(0);

    // 分块拷贝（每次 64KB）
    const qint64 blockSize = 65536; // 64 KB
    qint64 totalSize = sourceInfo.size();
    qint64 copiedSize = 0;
    char buffer[blockSize];

    bool success = true;

    while (copiedSize < totalSize) {
        // 读取数据块
        qint64 bytesRead = sourceFile.read(buffer, blockSize);
        if (bytesRead <= 0) {
            break; // 读取失败或结束
        }

        // 写入数据块
        if (destFile.write(buffer, bytesRead) != bytesRead) {
            success = false;
            break;
        }

        copiedSize += bytesRead;

        // 更新进度条
        int progressValue = static_cast<int>((static_cast<double>(copiedSize) / totalSize) * 100);
        progress.setValue(progressValue);

        // 处理事件循环，让界面保持响应
        QApplication::processEvents();

        // 检查用户是否点击了取消
        if (progress.wasCanceled()) {
            success = false;
            break;
        }
    }

    // 关闭文件
    sourceFile.close();
    destFile.close();

    // 如果拷贝被取消或失败，删除部分写入的目标文件
    if (!success) {
        destFile.remove();
        //QMessageBox::warning(nullptr, "提示", "文件拷贝被取消或失败！");
        return false;
    }

    // 完成
    progress.setValue(100);
    QApplication::processEvents();

    //QMessageBox::information(nullptr, "成功", "文件拷贝完成！");
    return true;
}QString getPreferredLocalIP()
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