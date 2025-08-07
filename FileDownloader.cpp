#include "FileDownloader.h"

#include <QNetworkRequest>
#include <QNetworkReply>
#include <QFile>
#include <QTimer>
#include <QEventLoop>
#include <QCoreApplication>
#include <QFileInfo>
#include <QMessageBox>
#include <QDebug>
#include <qthread.h>

// ========================
// 内部类：DownloadDialog（嵌入 filedownloader.cpp）
// ========================


static QString formatSize(qint64 bytes)
{
    if (bytes < 0) return "未知";
    if (bytes < 1024) return QString::number(bytes) + " B";
    if (bytes < 1024 * 1024) return QString::number(bytes / 1024.0, 'f', 2) + " KB";
    if (bytes < 1024 * 1024 * 1024) return QString::number(bytes / (1024.0 * 1024), 'f', 2) + " MB";
    return QString::number(bytes / (1024.0 * 1024 * 1024), 'f', 2) + " GB";
}


DownloadDialog::DownloadDialog(const QString &fileName, QWidget *parent)
    : QDialog(parent)
    , m_canceled(false)
{
    setWindowTitle("正在下载文件...");
    setWindowModality(Qt::WindowModal);
    setMinimumWidth(450);
    setModal(true);

    auto *mainLayout = new QVBoxLayout(this);

    auto *fileLabel = new QLabel("文件: " + fileName);
    fileLabel->setStyleSheet("font-weight: bold;");
    mainLayout->addWidget(fileLabel);

    m_progressBar = new QProgressBar;
    m_progressBar->setMinimum(0);
    m_progressBar->setValue(0);
    m_progressBar->setFormat("%p%");  // 显示百分比
    mainLayout->addWidget(m_progressBar);

    m_infoLabel = new QLabel("已下载: 0 / 未知");
    m_speedLabel = new QLabel("速度: 0 B/s");
    m_timeLabel = new QLabel("剩余: 计算中");

    mainLayout->addWidget(m_infoLabel);
    mainLayout->addWidget(m_speedLabel);
    mainLayout->addWidget(m_timeLabel);

    m_cancelButton = new QPushButton("取消");
    connect(m_cancelButton, &QPushButton::clicked, this, [this]() {
        m_canceled = true;
        reject();
    });

    auto *btnLayout = new QHBoxLayout;
    btnLayout->addStretch();
    btnLayout->addWidget(m_cancelButton);
    mainLayout->addLayout(btnLayout);
}

void DownloadDialog::setProgress(qint64 received, qint64 total)
{
    if (total > 0) {
        double percent = (double)received / total * 100;
        m_progressBar->setMaximum(100);
        m_progressBar->setValue(static_cast<int>(percent));
        QString total_str = formatSize(total);
        QString received_str = formatSize(received);
        m_infoLabel->setText(QString("已下载: %1 / %2 (%3%)")
                                 .arg(received_str).arg(total_str).arg(percent, 0, 'f', 1));
    } else {
        m_progressBar->setMaximum(0);
        m_infoLabel->setText(QString("已下载: %1 / 未知").arg(received));
    }
}

void DownloadDialog::setSpeed(const QString &speed)
{
    m_speedLabel->setText("速度: " + speed);
}

void DownloadDialog::setTimeLeft(const QString &timeLeft)
{
    m_timeLabel->setText("剩余: " + timeLeft);
}

bool DownloadDialog::wasCanceled() const
{
    return m_canceled;
}

// ========================
// FileDownloader 实现
// ========================

FileDownloader::FileDownloader(QObject *parent)
    : QObject(parent)
    , m_networkManager(new QNetworkAccessManager(this))
{
}

FileDownloader::~FileDownloader()
{
}

// 格式化字节大小


bool FileDownloader::downloadFile(const QString &urlString, const QString &savePath, QWidget *parentWidget)
{
    qDebug() << "🚀 开始下载大文件：" << urlString;
    qDebug() << "💾 保存路径：" << savePath;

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
    // 使用自定义对话框
    // ========================
    DownloadDialog dialog(QFileInfo(savePath).fileName(), parentWidget);
    dialog.show();
    QCoreApplication::processEvents();

    QEventLoop loop;

    qint64 totalBytesReceived = 0;
    qint64 bytesReceivedLast = 0;
    qint64 startTime = QDateTime::currentMSecsSinceEpoch();
    double smoothedSpeed = 0.0;
    const double SMOOTH_FACTOR = 0.3;  // 平滑系数

    qint64 bytesTotal = -1;

    // ========================
    // 获取文件总大小
    // ========================
    QObject::connect(reply, &QNetworkReply::metaDataChanged, [&]() {
        QVariant header = reply->header(QNetworkRequest::ContentLengthHeader);
        if (header.isValid()) {
            bytesTotal = header.toLongLong();
            qDebug() << "📁 文件总大小：" << formatSize(bytesTotal);
        } else {
            qDebug() << "⚠️ 服务器未返回 Content-Length";
        }
    });

    // ========================
    // 超时检测（防卡死）
    // ========================
    QTimer timeoutTimer;
    timeoutTimer.setSingleShot(false);
    timeoutTimer.setInterval(60000); // 60秒无数据则记录
    QObject::connect(&timeoutTimer, &QTimer::timeout, [&]() {
        if (reply->bytesAvailable() == 0 && !reply->isFinished()) {
            qDebug() << "⏰ 60秒无新数据，当前已下载：" << formatSize(totalBytesReceived);
        }
    });
    timeoutTimer.start();

    // ========================
    // 定时器：每 30ms 更新 UI
    // ========================
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        if (!reply) return;

        qint64 currentReceived = totalBytesReceived;
        qint64 now = QDateTime::currentMSecsSinceEpoch();
        double deltaTime = now - startTime;

        // ✅ 只在有新数据时计算速度
        if (currentReceived > bytesReceivedLast && deltaTime > 0) {
            double instantaneousSpeed = (currentReceived - bytesReceivedLast) * 1000.0 / deltaTime;

            // ✅ 速度归零保护
            if (instantaneousSpeed < 1 && smoothedSpeed > 0) {
                // 保持上一次速度，不突降为 0
            } else {
                smoothedSpeed = smoothedSpeed * (1.0 - SMOOTH_FACTOR) + instantaneousSpeed * SMOOTH_FACTOR;
            }
        }

        // 更新基准值
        bytesReceivedLast = currentReceived;
        startTime = now;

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
        } else if (bytesTotal <= currentReceived && bytesTotal > 0) {
            timeLeftText = "完成";
        }

        // 更新 UI
        dialog.setProgress(currentReceived, bytesTotal);
        dialog.setSpeed(speedText);
        dialog.setTimeLeft(timeLeftText);

        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    });

    timer.start(30);

    // ========================
    // 取消下载
    // ========================
    QObject::connect(&dialog, &QDialog::rejected, [reply, &timer, &timeoutTimer]() {
        qDebug() << "🛑 用户取消下载";
        timer.stop();
        timeoutTimer.stop();
        reply->abort();
    });

    // ========================
    // 写入文件（加强版）
    // ========================
    QObject::connect(reply, &QNetworkReply::readyRead, [&]() {
        timeoutTimer.start(); // 重启超时

        while (reply->bytesAvailable() > 0) {
            QByteArray data = reply->readAll();
            if (data.isEmpty()) break;

            qint64 written = file.write(data);
            if (written == -1) {
                qDebug() << "❌ 写入失败：" << file.errorString();
                reply->abort();
                return;
            }

            file.flush(); // 强制写入磁盘
            totalBytesReceived += written;

            // 每 50MB 打印一次日志
            static qint64 lastLog = 0;
            if (totalBytesReceived - lastLog > 50 * 1024 * 1024) {
                qDebug() << "📥 已下载：" << formatSize(totalBytesReceived);
                lastLog = totalBytesReceived;
            }
        }

        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    });

    // ========================
    // 下载完成（加强版）
    // ========================
    bool success = false;
    QString errorString;

    QObject::connect(reply, &QNetworkReply::finished, [&]() {
        qDebug() << "🏁 finished 信号触发";
        timeoutTimer.stop();
        timer.stop();

        // 强制读取剩余数据（最多尝试10次）
        int flushCount = 0;
        while (reply->bytesAvailable() > 0 && flushCount < 10) {
            QByteArray data = reply->readAll();
            if (!data.isEmpty()) {
                qint64 written = file.write(data);
                if (written != -1) {
                    totalBytesReceived += written;
                    qDebug() << "📦 补读数据：" << formatSize(data.size());
                }
            }
            flushCount++;
            QThread::msleep(10); // 短暂等待
        }

        file.close();

        // 获取真实大小
        QFileInfo finfo(savePath);
        qint64 finalSize = finfo.size();

        qDebug() << "✅ 下载完成，最终大小：" << formatSize(finalSize);

        // 最终更新 UI
        dialog.setProgress(finalSize, finalSize);
        dialog.setSpeed("0 B/s");
        dialog.setTimeLeft("完成");

        if (reply->error() == QNetworkReply::NoError) {
            success = true;
            qDebug() << "🎉 下载成功！";
        } else {
            errorString = reply->errorString();
            success = false;
            qDebug() << "❌ 下载失败：" << errorString;
        }

        QCoreApplication::processEvents();
        loop.quit();
    });

    // ========================
    // 忽略 SSL 错误（测试用）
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
        qDebug() << "🗑️ 删除不完整文件：" << savePath;
    }

    return success;
}