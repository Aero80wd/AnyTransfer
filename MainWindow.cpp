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
}
QString getPreferredLocalIP() {
    QList<QHostAddress> addresses = QNetworkInterface::allAddresses();

    // 优先选择以 192.168 开头的地址
    for (const QHostAddress &address : addresses) {
        if (address.protocol() == QAbstractSocket::IPv4Protocol &&
            !address.isLoopback() &&
            address.toString().startsWith("192.168")) {
            return address.toString();
            }
    }

    // 其次选择其他私有地址
    for (const QHostAddress &address : addresses) {
        if (address.protocol() == QAbstractSocket::IPv4Protocol &&
            !address.isLoopback() &&
            (address.toString().startsWith("10.") || address.toString().startsWith("172."))) {
            return address.toString();
            }
    }

    // 最后选择其他非回环地址
    for (const QHostAddress &address : addresses) {
        if (address.protocol() == QAbstractSocket::IPv4Protocol &&
            !address.isLoopback()) {
            return address.toString();
            }
    }

    // 如果没有找到合适的地址，返回本地回环地址
    return "127.0.0.1";
}

MainWindow::MainWindow(QWidget *parent) :
    QMainWindow(parent), ui(new Ui::MainWindow) {
    ui->setupUi(this);
    udpSocket = new QUdpSocket(this);
    udpSocket->setSocketOption(QAbstractSocket::MulticastTtlOption,1);
    clientId = QUuid::createUuid().toString();
    initSlots();
    do_udpStart_clicked();
    initHttpServer();
    initTrayIcon();
    setWindowIcon(QIcon(":/res/image/icon.png"));
    setAttribute(Qt::WA_QuitOnClose, false);
}

MainWindow::~MainWindow() {
    delete ui;
}

void MainWindow::initSlots() {
    connect(ui->udp_start,&QPushButton::clicked,this,&MainWindow::do_udpStart_clicked);
    connect(ui->udp_stop, &QPushButton::clicked,this,&MainWindow::do_udpStop_clicked);
    connect(ui->send_msg,&QPushButton::clicked,this,&MainWindow::do_msgSend_clicked);
    connect(udpSocket,&QUdpSocket::readyRead,this,&MainWindow::do_socketReadyRead);
    connect(ui->send_file,&QPushButton::clicked,this,&MainWindow::do_fileSend_clicked);
}

void MainWindow::do_udpStart_clicked() {

    QString ip = ui->udp_ip->currentText();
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

    quint16 port = ui->udp_port->value();
    QString localIP = getPreferredLocalIP();
    QHostAddress localAddress(localIP);

    qDebug() << "尝试绑定到本地地址:" << localIP << "端口:" << port;
    if (port == 0) {
        ui->msg_show->appendPlainText("[ERROR] 无效的端口号");
        return;
    }

    // 检查 bind 是否成功
    if (udpSocket->bind(localAddress, port, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        qDebug() << "Socket bound successfully";

        // 检查 joinMulticastGroup 是否成功
        if (udpSocket->joinMulticastGroup(groupAddress)) {
            sendUdpMessage("<AT_MSGTYPE_NOTICE>||客户端" + clientId + "加入多播组");
            qDebug() << "Joined multicast group successfully";
            ui->udp_start->setEnabled(false);
            ui->udp_stop->setEnabled(true);
        } else {
            ui->msg_show->appendPlainText("[ERROR] 无法加入多播组" + ip + ":" + QString::number(port));
            qDebug() << "Failed to join multicast group:" << udpSocket->errorString();
        }
    } else {
        ui->msg_show->appendPlainText("[ERROR] 绑定端口失败:" + QString::number(port));
        qDebug() << "Bind failed:" << udpSocket->errorString();
    }



}

void MainWindow::do_udpStop_clicked() {
    ui->udp_start->setEnabled(true);
    ui->udp_stop->setEnabled(false);
    sendUdpMessage("<AT_MSGTYPE_NOTICE>||客户端" + clientId + "退出多播组");
    ui->msg_show->appendPlainText("[*local] 客户端" + clientId + "退出多播组");
    udpSocket->leaveMulticastGroup(groupAddress);
    udpSocket->abort();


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
    qDebug() << "MainWindow::do_socketReadyRead";
    while(udpSocket->hasPendingDatagrams())
    {
        qDebug() << "read a datagram";
        QByteArray datagram;
        datagram.resize(udpSocket->pendingDatagramSize());
        QHostAddress peerAddr;
        quint16 peerPort;
        udpSocket->readDatagram(datagram.data(),datagram.size(),&peerAddr,&peerPort);

        QString str=datagram.data();
        QString peer="[从 "+peerAddr.toString()+":"+QString::number(peerPort)+" 发送] ";
        if (str.contains("<AT_MSGTYPE_NOTICE>")) {
            ui->msg_show->appendPlainText("[NOTICE] " + str.split("||")[1]);
            trayIcon->showMessage("公告",str.split("||")[1],QSystemTrayIcon::Information);
        }else if (str.contains("<AT_MSGTYPE_FILE>")) {


            QString fileUrl = str.split("||")[2];
            ui->msg_show->appendPlainText(peer+"我发送了新文件"+fileUrl.split("/").last());
            if (str.split("||")[1] == clientId) continue;

            FileDownloader downloader;
            bool success = downloader.downloadFile(
                fileUrl,
                "./files/" + fileUrl.split("/").last()
            );
            if (success) {
                sendUdpMessage("<AT_MSGTYPE_FILESTAT>||"+fileUrl.split("/").last()+"||OK");
            } else {
                sendUdpMessage("<AT_MSGTYPE_FILESTAT>||"+fileUrl.split("/").last()+"||FAILED");
            }
        }else if (str.contains("<AT_MSGTYPE_FILESTAT>")) {
            if (str.split("||")[2] == "OK") {
                ui->msg_show->appendPlainText(peer+"文件"+str.split("||")[1]+"接收成功");
                trayIcon->showMessage("提示",peerAddr.toString()+":"+QString::number(peerPort)+" 收到了文件 "+str.split("||")[1],QSystemTrayIcon::Information);
            } else {
                ui->msg_show->appendPlainText(peer+"文件"+str.split("||")[1]+"接收失败");
                trayIcon->showMessage("错误",peerAddr.toString()+":"+QString::number(peerPort)+" 未收到文件 "+str.split("||")[1],QSystemTrayIcon::Critical);
            }
        }
        else {
            ui->msg_show->appendPlainText(peer+str);
        }





    }
}

void MainWindow::do_fileSend_clicked() {
    QString fileName = QFileDialog::getOpenFileName(this, tr("选择文件"), "", tr("所有文件 (*.*)"));
    sendFile(fileName);
}

void MainWindow::sendFile(QString filepath) {
    if (filepath == "") return;
    copyFileToFilesFolder(filepath);
    QFileInfo fileInfo(filepath);
    sendUdpMessage("<AT_MSGTYPE_FILE>||" + clientId + "||http://" + getPreferredLocalIP() + ":" + QString::number(fileServerPort) + "/get_file/" + fileInfo.fileName());
    trayIcon->showMessage("提示","文件" + fileInfo.fileName() + "已发送，等待接收......",QSystemTrayIcon::Information);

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

void MainWindow::initTrayIcon() {
    trayIcon = new QSystemTrayIcon(this);
    trayIcon->setIcon(QIcon(":/res/image/icon.png"));
    trayMenu = new QMenu(this);
    QAction* openMainWindow = new QAction("主界面",this);
    connect(openMainWindow,&QAction::triggered,this,&MainWindow::showNormal);
    QAction* quitApp = new QAction("退出",this);
    connect(quitApp,&QAction::triggered,this,[=] {
        qApp->quit();
    });
    // 显式连接 activated 信号，处理双击和触发事件
    connect(trayIcon, &QSystemTrayIcon::activated, this, [=](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger) {
            showNormal(); // 或者根据需要执行其他操作
        }
        // 注意：通常不需要在这里手动弹出菜单，设置 setContextMenu 后会自动处理右键
        // 但如果自动行为不工作，可以尝试手动弹出（但这通常不是推荐做法）
        // if (reason == QSystemTrayIcon::Context) {
        //     trayMenu->popup(QCursor::pos()); // 手动弹出菜单
        // }
    });
    trayMenu->addAction(openMainWindow);
    trayMenu->addSeparator();
    trayMenu->addAction(quitApp);
    trayIcon->setContextMenu(trayMenu);
    trayIcon->show();
}