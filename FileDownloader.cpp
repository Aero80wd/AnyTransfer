#include "FileDownloader.h"
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QFile>
#include <QProgressDialog>
#include <QTimer>
#include <QCoreApplication>
#include <QFileInfo>
#include <QMessageBox>
#include <QDebug>

FileDownloader::FileDownloader(QObject *parent)
    : QObject(parent)
    , m_networkManager(new QNetworkAccessManager(this))
{
}

FileDownloader::~FileDownloader()
{
}

// 格式化字节大小为可读字符串
static QString formatSize(qint64 bytes)
{
    if (bytes < 0) return "未知";
    if (bytes < 1024) return QString::number(bytes) + " B";
    if (bytes < 1024 * 1024) return QString::number(bytes / 1024.0, 'f', 2) + " KB";
    if (bytes < 1024 * 1024 * 1024) return QString::number(bytes / (1024.0 * 1024), 'f', 2) + " MB";
    return QString::number(bytes / (1024.0 * 1024 * 1024), 'f', 2) + " GB";
}

bool FileDownloader::downloadFile(const QString &urlString, const QString &savePath, QWidget *parentWidget)
{
    QUrl url(urlString);
    if (!url.isValid()) {
        QMessageBox::critical(parentWidget, "错误", "无效的URL");
        return false;
    }

    QNetworkRequest request(url);
    QNetworkReply *reply = m_networkManager->get(request);

    QFile file(savePath);
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::critical(parentWidget, "错误", "无法打开文件进行写入：" + savePath);
        return false;
    }

    // ========================
    // 创建进度对话框
    // ========================
    // ✅ 关键：初始 maximum = 1，避免进入无限模式
    QProgressDialog progressDialog("正在下载...", "取消", 0, 1, parentWidget);
    progressDialog.setWindowModality(Qt::WindowModal);
    progressDialog.setMinimalDuration(0);
    progressDialog.setValue(0);

    QString fileName = QFileInfo(savePath).fileName();
    progressDialog.setLabelText(QString("文件: %1").arg(fileName));

    // 强制显示，初始化布局
    progressDialog.show();
    QCoreApplication::processEvents();

    // ========================
    // 局部事件循环
    // ========================
    QEventLoop loop;

    // ========================
    // 下载状态变量
    // ========================
    qint64 totalBytesReceived = 0;          // 手动累计已接收字节
    qint64 bytesReceivedLast = 0;
    qint64 startTime = QDateTime::currentMSecsSinceEpoch();
    double smoothedSpeed = 0.0;
    const double SMOOTH_FACTOR = 0.3;      // 平滑系数

    qint64 bytesTotal = -1;                // 总大小

    // ========================
    // 获取 Content-Length
    // ========================
    QObject::connect(reply, &QNetworkReply::metaDataChanged, [&]() {
        QVariant header = reply->header(QNetworkRequest::ContentLengthHeader);
        if (header.isValid()) {
            bytesTotal = header.toLongLong();
            if (bytesTotal > 0) {
                // ✅ 强制刷新进度条样式：先改一个值，再改回来
                progressDialog.setMaximum(1);
                QCoreApplication::processEvents();
                progressDialog.setMaximum(static_cast<int>(bytesTotal));

                // 立即更新进度
                progressDialog.setValue(static_cast<int>(qMin(totalBytesReceived, bytesTotal)));
            }
        }
    });

    // ========================
    // 定时器：每 30ms 更新 UI
    // ========================
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        if (!reply) return;

        qint64 currentReceived = totalBytesReceived;
        qint64 now = QDateTime::currentMSecsSinceEpoch();
        double deltaTime = now - startTime;

        // 计算平滑速度
        if (deltaTime > 0) {
            double instantaneousSpeed = (currentReceived - bytesReceivedLast) * 1000.0 / deltaTime;
            smoothedSpeed = smoothedSpeed * (1.0 - SMOOTH_FACTOR) + instantaneousSpeed * SMOOTH_FACTOR;
            bytesReceivedLast = currentReceived;
            startTime = now;
        }

        // ========================
        // 更新进度条（关键：避免 setMaximum(0)）
        // ========================
        if (bytesTotal > 0) {
            // 如果 maximum 不对，强制刷新样式
            if (progressDialog.maximum() != bytesTotal) {
                progressDialog.setMaximum(1);
                QCoreApplication::processEvents();
                progressDialog.setMaximum(static_cast<int>(bytesTotal));
            }
            progressDialog.setValue(static_cast<int>(qMin(currentReceived, bytesTotal)));
        }
        // 如果 bytesTotal 未知，不改 maximum，保持原值

        // ========================
        // 格式化速度
        // ========================
        QString speedText;
        if (smoothedSpeed < 1) {
            speedText = "0 B/s";
        } else if (smoothedSpeed < 1024) {
            speedText = QString::number(smoothedSpeed, 'f', 2) + " B/s";
        } else if (smoothedSpeed < 1024 * 1024) {
            speedText = QString::number(smoothedSpeed / 1024.0, 'f', 2) + " KB/s";
        } else {
            speedText = QString::number(smoothedSpeed / (1024.0 * 1024), 'f', 2) + " MB/s";
        }

        // ========================
        // 计算剩余时间
        // ========================
        QString timeLeftText = "计算中";
        if (smoothedSpeed > 1024 && bytesTotal > currentReceived && bytesTotal > 0) {
            qint64 remainingBytes = bytesTotal - currentReceived;
            qint64 secondsLeft = static_cast<qint64>(remainingBytes / smoothedSpeed);

            int hours = secondsLeft / 3600;
            int minutes = (secondsLeft % 3600) / 60;
            int seconds = secondsLeft % 60;

            if (hours > 0) {
                timeLeftText = QString("%1时%2分%3秒").arg(hours).arg(minutes).arg(seconds);
            } else if (minutes > 0) {
                timeLeftText = QString("%1分%2秒").arg(minutes).arg(seconds);
            } else {
                timeLeftText = QString("%1秒").arg(seconds);
            }
        } else if (bytesTotal <= currentReceived && bytesTotal > 0) {
            timeLeftText = "完成";
        }

        // ========================
        // 更新标签（精简为两行）
        // ========================
        progressDialog.setLabelText(
            QString("文件: %1\n速度: %2  剩余: %3")
                .arg(fileName)
                .arg(speedText)
                .arg(timeLeftText)
        );

        // ========================
        // 强制刷新 UI
        // ========================
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    });

    timer.start(30);

    // ========================
    // 取消下载
    // ========================
    QObject::connect(&progressDialog, &QProgressDialog::canceled, [reply, &timer]() {
        timer.stop();
        reply->abort();
    });

    // ========================
    // 写入文件
    // ========================
    QObject::connect(reply, &QNetworkReply::readyRead, [&]() {
        QByteArray data = reply->readAll();
        qint64 written = file.write(data);
        if (written == -1) {
            qDebug() << "写入文件失败：" << file.errorString();
            reply->abort();
            return;
        }
        totalBytesReceived += written;
    });

    // ========================
    // 下载完成
    // ========================
    bool success = false;
    QString errorString;

    QObject::connect(reply, &QNetworkReply::finished, [&]() {
        timer.stop();

        // 强制完成
        if (bytesTotal > 0) {
            progressDialog.setMaximum(1);
            QCoreApplication::processEvents();
            progressDialog.setMaximum(static_cast<int>(bytesTotal));
            progressDialog.setValue(static_cast<int>(bytesTotal));
        }

        if (reply->error() == QNetworkReply::NoError) {
            success = true;
            progressDialog.setLabelText("✅ 下载完成！");
        } else {
            errorString = reply->errorString();
            success = false;
            progressDialog.setLabelText("❌ 下载失败：" + errorString);
        }

        file.close();
        reply->deleteLater();

        QCoreApplication::processEvents();
        loop.quit();
    });

    // ========================
    // 忽略 SSL 错误
    // ========================
    QObject::connect(reply, &QNetworkReply::sslErrors, reply, static_cast<void(QNetworkReply::*)()>(&QNetworkReply::ignoreSslErrors));

    // ========================
    // 开始局部事件循环
    // ========================
    loop.exec();

    if (file.isOpen()) {
        file.close();
    }

    if (!success) {
        QFile::remove(savePath);
    }

    return success;
}