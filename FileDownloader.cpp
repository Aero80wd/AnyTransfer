#include "FileDownloader.h"
#include <QNetworkRequest>
#include <QUrl>
#include <QMessageBox>
#include <QDebug>
#include <QCoreApplication>

FileDownloader::FileDownloader(QObject *parent)
    : QObject(parent)
    , m_networkManager(new QNetworkAccessManager(this))
    , m_reply(nullptr)
    , m_file(nullptr)
    , m_progressDialog(nullptr)
    , m_speedTimer(new QTimer(this))
    , m_bytesReceivedLast(0)
    , m_speed(0)
{
    connect(m_speedTimer, &QTimer::timeout, this, &FileDownloader::updateSpeed);
}

FileDownloader::~FileDownloader()
{
    if (m_progressDialog && m_progressDialog->isVisible()) {
        m_progressDialog->deleteLater();
    }
}

bool FileDownloader::downloadFile(const QString &urlString, const QString &savePath, QWidget *parentWidget)
{
    QUrl url(urlString);
    if (!url.isValid()) {
        QMessageBox::critical(parentWidget, "错误", "无效的URL");
        return false;
    }

    // 创建网络请求
    QNetworkRequest request(url);
    QNetworkReply *reply = m_networkManager->get(request);

    // 打开文件
    QFile file(savePath);
    if (!file.isOpen() && !file.open(QIODevice::WriteOnly)) {
        QMessageBox::critical(parentWidget, "错误", "无法打开文件进行写入：" + savePath);
        return false;
    }

    // 创建进度对话框
    QProgressDialog progressDialog("正在下载...", "取消", 0, 100, parentWidget);
    progressDialog.setWindowModality(Qt::WindowModal);
    progressDialog.setMinimumDuration(0);
    progressDialog.setValue(0);

    QString fileName = QFileInfo(savePath).fileName();
    progressDialog.setLabelText(QString("文件: %1\n大小: 未知\n速度: 计算中...").arg(fileName));

    // 局部事件循环（用于同步等待）
    QEventLoop loop;

    // 测速变量
    qint64 bytesReceivedLast = 0;
    qint64 startTime = QDateTime::currentMSecsSinceEpoch();
    double smoothedSpeed = 0.0;           // 平滑速度（B/s）
    const double SMOOTH_FACTOR = 0.3;     // 平滑系数（0.3 表示 70% 旧值 + 30% 新值）

    // 定时器：每 30ms 更新一次 UI（约 33 FPS）
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        if (!reply) return;

        // 当前已接收的总字节数 = 已写入文件 + 缓冲区待读取
        qint64 currentReceived = file.size() + reply->bytesAvailable();

        // 计算时间差和瞬时速度
        qint64 now = QDateTime::currentMSecsSinceEpoch();
        double deltaTimeMs = now - startTime;
        if (deltaTimeMs <= 0) return;

        double instantaneousSpeed = (currentReceived - bytesReceivedLast) * 1000.0 / deltaTimeMs;

        // 滑动平均（低通滤波），避免速度剧烈跳动
        smoothedSpeed = smoothedSpeed * (1.0 - SMOOTH_FACTOR) + instantaneousSpeed * SMOOTH_FACTOR;

        // 更新基准值
        bytesReceivedLast = currentReceived;
        startTime = now;

        // 获取文件总大小（Content-Length）
        qint64 bytesTotal = -1;
        QVariant header = reply->header(QNetworkRequest::ContentLengthHeader);
        if (header.isValid()) {
            bytesTotal = header.toLongLong();
        }

        // 更新进度条
        if (bytesTotal > 0) {
            int percent = qBound(0, static_cast<int>((currentReceived * 100) / bytesTotal), 100);
            progressDialog.setMaximum(bytesTotal);
            progressDialog.setValue(currentReceived);
        } else {
            progressDialog.setMaximum(0); // 不确定大小，显示为“无限”进度条
        }

        // 格式化速度显示
        QString speedText;
        if (smoothedSpeed < 1024) {
            speedText = QString::number(smoothedSpeed, 'f', 2) + " B/s";
        } else if (smoothedSpeed < 1024 * 1024) {
            speedText = QString::number(smoothedSpeed / 1024.0, 'f', 2) + " KB/s";
        } else {
            speedText = QString::number(smoothedSpeed / (1024.0 * 1024), 'f', 2) + " MB/s";
        }

        // 更新标签
        QString totalText = (bytesTotal > 0) ? QString::number(bytesTotal) : "未知";
        progressDialog.setLabelText(
            QString("文件: %1\n大小: %2 / %3\n速度: %4")
                .arg(fileName)
                .arg(currentReceived)
                .arg(totalText)
                .arg(speedText)
        );

        // ✅ 强制刷新 UI（关键！否则更新仍可能延迟）
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    });

    // 启动定时器：30ms 刷新一次，足够流畅
    timer.start(30);

    // 连接“取消”按钮
    QObject::connect(&progressDialog, &QProgressDialog::canceled, [reply, &timer]() {
        timer.stop();
        reply->abort(); // 中断下载
    });

    // 收到数据时写入文件
    QObject::connect(reply, &QNetworkReply::readyRead, [&]() {
        if (file.isOpen()) {
            file.write(reply->readAll());
        }
    });

    // 下载完成（成功或失败）
    bool success = false;
    QString errorString;

    QObject::connect(reply, &QNetworkReply::finished, [&]() {
        timer.stop();  // 停止刷新
        if (reply->error() == QNetworkReply::NoError) {
            success = true;
            progressDialog.setLabelText("✅ 下载完成！");
            if (progressDialog.maximum() > 0) {
                progressDialog.setValue(progressDialog.maximum());
            }
        } else {
            errorString = reply->errorString();
            success = false;
            progressDialog.setLabelText("❌ 下载失败：" + errorString);
        }
        file.close();
        reply->deleteLater();
        loop.quit(); // 退出局部事件循环
    });

    // 忽略 SSL 错误（适用于自签名证书）
    QObject::connect(reply, &QNetworkReply::sslErrors, reply, static_cast<void(QNetworkReply::*)()>(&QNetworkReply::ignoreSslErrors));

    // 开始局部事件循环，等待下载完成
    loop.exec();

    // 清理
    if (file.isOpen()) {
        file.close();
    }

    // 失败则删除不完整文件
    if (!success) {
        QFile::remove(savePath);
    }

    return success;
}

void FileDownloader::onDownloadProgress(qint64 bytesReceived, qint64 bytesTotal)
{
    if (m_progressDialog) {
        if (bytesTotal > 0) {
            int percent = static_cast<int>((bytesReceived * 100) / bytesTotal);
            m_progressDialog->setValue(percent);
            m_progressDialog->setMaximum(bytesTotal);
            m_progressDialog->setValue(bytesReceived);
        } else {
            m_progressDialog->setMaximum(0); // 不确定大小时显示为不确定进度
        }
    }
}

void FileDownloader::onReadyRead()
{
    if (m_file && m_reply) {
        m_file->write(m_reply->readAll());
    }
}

void FileDownloader::onDownloadFinished()
{
    if (m_reply && m_reply->error() == QNetworkReply::NoError) {
        if (m_file) {
            m_file->close();
        }
        m_speedTimer->stop();
        if (m_progressDialog) {
            m_progressDialog->setValue(m_progressDialog->maximum());
            m_progressDialog->setLabelText("下载完成！");
            QThread::msleep(300); // 短暂显示完成状态
        }
    }
}

void FileDownloader::updateSpeed()
{
    if (!m_reply) return;

    qint64 currentReceived = m_reply->bytesAvailable() + m_reply->size();
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    qint64 elapsed = (now - m_startTime) / 1000.0;

    if (elapsed > 0) {
        m_speed = (currentReceived - m_bytesReceivedLast) * 1000 / (now - m_startTime) * 2; // 平滑估算
    }

    QString speedText = m_speed < 1024
        ? QString::number(m_speed, 'f', 2) + " B/s"
        : (m_speed < 1024*1024
            ? QString::number(m_speed / 1024.0, 'f', 2) + " KB/s"
            : QString::number(m_speed / (1024.0*1024), 'f', 2) + " MB/s");

    if (m_progressDialog) {
        QString labelText = m_progressDialog->labelText().split("\n").first();
        m_progressDialog->setLabelText(labelText + QString("\n速度: %1").arg(speedText));
    }

    m_bytesReceivedLast = currentReceived;
    m_startTime = now;
}