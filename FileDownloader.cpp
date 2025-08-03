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

    // 创建进度对话框
    QProgressDialog progressDialog("正在下载...", "取消", 0, 100, parentWidget);
    progressDialog.setWindowModality(Qt::WindowModal);
    progressDialog.setMinimalDuration(0);

    // ✅ 关键修复：避免 maximum=0 导致进度条进入“无限模式”
    progressDialog.setMaximum(1);  // 至少为 1
    progressDialog.setValue(0);

    QString fileName = QFileInfo(savePath).fileName();
    progressDialog.setLabelText(QString("文件: %1").arg(fileName));

    // 显示对话框，强制布局初始化
    progressDialog.show();
    QCoreApplication::processEvents();

    // 局部事件循环
    QEventLoop loop;

    // 下载状态变量
    qint64 totalBytesReceived = 0;
    qint64 bytesReceivedLast = 0;
    qint64 startTime = QDateTime::currentMSecsSinceEpoch();
    double smoothedSpeed = 0.0;
    const double SMOOTH_FACTOR = 0.3;  // 平滑系数

    qint64 bytesTotal = -1;

    // 在 metaDataChanged 中获取 Content-Length
    QObject::connect(reply, &QNetworkReply::metaDataChanged, [&]() {
        QVariant header = reply->header(QNetworkRequest::ContentLengthHeader);
        if (header.isValid()) {
            bytesTotal = header.toLongLong();
            if (bytesTotal > 0) {
                progressDialog.setMaximum(bytesTotal);  // ✅ 更新最大值
            }
        }
    });

    // 定时器：每 30ms 更新 UI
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

        // 更新进度条（确保 maximum > 0）
        if (bytesTotal > 0) {
            progressDialog.setMaximum(bytesTotal);
            progressDialog.setValue(qMin(currentReceived, bytesTotal));
        }
        // 如果 bytesTotal 未知，保持当前 maximum，不设为 0

        // 格式化速度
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

        // 计算剩余时间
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
        } else if (bytesTotal <= currentReceived) {
            timeLeftText = "完成";
        }

        // ✅ 更新标签（精简为两行，避免撑开）
        progressDialog.setLabelText(
            QString("文件: %1\n"
                    "速度: %2  剩余: %3")
                .arg(fileName)
                .arg(speedText)
                .arg(timeLeftText)
        );

        // 强制刷新 UI
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    });

    timer.start(30);

    // 取消下载
    QObject::connect(&progressDialog, &QProgressDialog::canceled, [reply, &timer]() {
        timer.stop();
        reply->abort();
    });

    // 写入文件并累计字节数
    QObject::connect(reply, &QNetworkReply::readyRead, [&]() {
        QByteArray data = reply->readAll();
        if (file.write(data) == -1) {
            qDebug() << "写入文件失败：" << file.errorString();
            reply->abort();
            return;
        }
        totalBytesReceived += data.size();
    });

    // 下载完成
    bool success = false;
    QString errorString;

    QObject::connect(reply, &QNetworkReply::finished, [&]() {
        timer.stop();

        // ✅ 强制完成：设置最大值和进度
        if (bytesTotal > 0) {
            progressDialog.setMaximum(bytesTotal);
            progressDialog.setValue(bytesTotal);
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

    // 忽略 SSL 错误
    QObject::connect(reply, &QNetworkReply::sslErrors, reply, static_cast<void(QNetworkReply::*)()>(&QNetworkReply::ignoreSslErrors));

    // 开始局部事件循环
    loop.exec();

    if (file.isOpen()) {
        file.close();
    }

    if (!success) {
        QFile::remove(savePath);
    }

    return success;
}