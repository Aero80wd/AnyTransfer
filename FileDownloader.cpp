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
    // ✅ 强制初始化进度条
    // ========================
    // ❌ 不要用 setRange(0, 0)！会进入无限模式
    // ✅ 初始 maximum = 1，确保是“确定模式”
    QProgressDialog progressDialog("正在下载...", "取消", 0, 1, parentWidget);
    progressDialog.setWindowModality(Qt::WindowModal);
    progressDialog.setMinimalDuration(0);
    progressDialog.setValue(0);  // 必须先设值

    QString fileName = QFileInfo(savePath).fileName();
    progressDialog.setLabelText(QString("文件: %1").arg(fileName));

    // ✅ 强制显示，初始化布局
    progressDialog.show();
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 100);

    // ========================
    // 局部事件循环
    // ========================
    QEventLoop loop;

    // ========================
    // 状态变量
    // ========================
    qint64 totalBytesReceived = 0;
    qint64 bytesReceivedLast = 0;
    qint64 startTime = QDateTime::currentMSecsSinceEpoch();
    double smoothedSpeed = 0.0;
    const double SMOOTH_FACTOR = 0.3;

    qint64 bytesTotal = -1;
    bool reached100 = false;

    // ========================
    // 获取 Content-Length
    // ========================
    QObject::connect(reply, &QNetworkReply::metaDataChanged, [&]() {
        QVariant header = reply->header(QNetworkRequest::ContentLengthHeader);
        if (header.isValid()) {
            bytesTotal = header.toLongLong();
            if (bytesTotal > 0) {
                // ✅ 防百分比消失：先改一个值
                progressDialog.setMaximum(1);
                QCoreApplication::processEvents();
                progressDialog.setMaximum(static_cast<int>(bytesTotal));
            }
        }
    });

    // ========================
    // 定时器：更新速度和剩余时间
    // ========================
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        if (!reply) return;

        qint64 currentReceived = totalBytesReceived;
        qint64 now = QDateTime::currentMSecsSinceEpoch();
        double deltaTime = now - startTime;

        if (deltaTime > 0) {
            double instantaneousSpeed = (currentReceived - bytesReceivedLast) * 1000.0 / deltaTime;
            smoothedSpeed = smoothedSpeed * (1.0 - SMOOTH_FACTOR) + instantaneousSpeed * SMOOTH_FACTOR;
            bytesReceivedLast = currentReceived;
            startTime = now;
        }

        QString speedText = (smoothedSpeed < 1024)
            ? QString::number(smoothedSpeed, 'f', 2) + " B/s"
            : (smoothedSpeed < 1024*1024
               ? QString::number(smoothedSpeed / 1024.0, 'f', 2) + " KB/s"
               : QString::number(smoothedSpeed / (1024.0*1024), 'f', 2) + " MB/s");

        QString timeLeftText = "计算中";
        if (smoothedSpeed > 1 && bytesTotal > currentReceived && bytesTotal > 0) {
            qint64 secondsLeft = static_cast<qint64>((bytesTotal - currentReceived) / smoothedSpeed);
            int h = secondsLeft/3600, m = (secondsLeft%3600)/60, s = secondsLeft%60;
            timeLeftText = h > 0 ? QString("%1h%2m").arg(h).arg(m) : m > 0 ? QString("%1m%2s").arg(m).arg(s) : QString("%1s").arg(s);
        }

        progressDialog.setLabelText(
            QString("文件: %1\n速度: %2  剩余: %3")
                .arg(fileName).arg(speedText).arg(timeLeftText)
        );

        // ✅ 仅刷新文本，不更新进度条
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 50);
    });

    timer.start(30);

    // ========================
    // 取消
    // ========================
    QObject::connect(&progressDialog, &QProgressDialog::canceled, [reply, &timer]() {
        timer.stop();
        reply->abort();
    });

    // ========================
    // ✅ 核心：在 readyRead 中更新进度
    // ========================
    QObject::connect(reply, &QNetworkReply::readyRead, [&]() {
        while (reply->bytesAvailable() > 0) {
            QByteArray data = reply->readAll();
            qint64 written = file.write(data);
            if (written == -1) {
                reply->abort();
                return;
            }
            totalBytesReceived += written;

            // ✅ 一旦到过 100%，只增不减
            if (reached100) {
                progressDialog.setValue(static_cast<int>(totalBytesReceived));
                continue;
            }

            if (bytesTotal > 0) {
                if (progressDialog.maximum() != bytesTotal) {
                    progressDialog.setMaximum(1);
                    QCoreApplication::processEvents();
                    progressDialog.setMaximum(static_cast<int>(bytesTotal));
                }

                int value = static_cast<int>(qMin(totalBytesReceived, bytesTotal));
                progressDialog.setValue(value);

                if (value >= bytesTotal) {
                    reached100 = true;
                    progressDialog.setMaximum(static_cast<int>(totalBytesReceived + 1024*1024));
                    progressDialog.setValue(static_cast<int>(totalBytesReceived));
                }
            }
        }

        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 50);
    });

    // ========================
    // ✅ 下载完成：强制补全
    // ========================
    bool success = false;
    QString errorString;

    QObject::connect(reply, &QNetworkReply::finished, [&]() {
        timer.stop();

        // ✅ 1. 补读最后数据
        if (reply->bytesAvailable() > 0) {
            QByteArray data = reply->readAll();
            if (!data.isEmpty()) {
                file.write(data);
                totalBytesReceived += data.size();
            }
        }

        // ✅ 2. 关闭文件
        file.close();

        // ✅ 3. 获取真实大小
        QFileInfo finfo(savePath);
        qint64 finalSize = finfo.size();

        // ✅ 4. 强制设为 100%
        if (finalSize > 0) {
            progressDialog.setMaximum(static_cast<int>(finalSize));
            progressDialog.setValue(static_cast<int>(finalSize));
        }

        if (reply->error() == QNetworkReply::NoError) {
            success = true;
            progressDialog.setLabelText("✅ 下载完成！");
        } else {
            success = false;
            progressDialog.setLabelText("❌ 下载失败：" + reply->errorString());
        }

        // ✅ 5. 强制刷新 UI
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 100);
        loop.quit();
    });

    // ========================
    // 忽略 SSL 错误
    // ========================
    QObject::connect(reply, &QNetworkReply::sslErrors, reply, static_cast<void(QNetworkReply::*)()>(&QNetworkReply::ignoreSslErrors));

    // ========================
    // 启动事件循环
    // ========================
    loop.exec();

    if (!success) {
        QFile::remove(savePath);
    }

    return success;
}