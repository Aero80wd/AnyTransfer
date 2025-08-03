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
    // ✅ 初始 maximum = 1，防止进入无限模式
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
                // ✅ 强制刷新进度条样式
                progressDialog.setMaximum(1);
                QCoreApplication::processEvents();
                progressDialog.setMaximum(static_cast<int>(bytesTotal));
            }
        }
    });

    // ========================
    // 定时器：每 30ms 更新速度和剩余时间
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
        // ✅ 只更新标签，不更新进度条
        // ========================
        progressDialog.setLabelText(
            QString("文件: %1\n速度: %2  剩余: %3")
                .arg(fileName)
                .arg(speedText)
                .arg(timeLeftText)
        );

        // 强制刷新 UI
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
    // ✅ 核心修复：在 readyRead 中更新进度条（与写入同步）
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

        // ✅ 在这里更新进度条：确保与实际写入同步
        if (bytesTotal > 0) {
            // 防止百分比消失
            if (progressDialog.maximum() != bytesTotal) {
                progressDialog.setMaximum(1);
                QCoreApplication::processEvents();
                progressDialog.setMaximum(static_cast<int>(bytesTotal));
            }
            int value = static_cast<int>(qMin(totalBytesReceived, bytesTotal));
            progressDialog.setValue(value);
        }

        // 可选：刷新 UI
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    });

    // ========================
    // 下载完成
    // ========================
    bool success = false;
    QString errorString;

    QObject::connect(reply, &QNetworkReply::finished, [&]() {
        timer.stop();

        // ✅ 关闭文件，确保 size 正确
        file.close();

        // ✅ 获取最终文件大小
        QFileInfo finfo(savePath);
        qint64 finalSize = finfo.size();

        // ✅ 最终校准进度条
        if (bytesTotal > 0) {
            progressDialog.setMaximum(static_cast<int>(bytesTotal));
            progressDialog.setValue(static_cast<int>(qMin(finalSize, bytesTotal)));
        }

        if (reply->error() == QNetworkReply::NoError) {
            success = true;
            progressDialog.setLabelText("✅ 下载完成！");
        } else {
            errorString = reply->errorString();
            success = false;
            progressDialog.setLabelText("❌ 下载失败：" + errorString);
        }

        // 最终刷新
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