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

    QNetworkRequest request(url);
    QNetworkReply *reply = m_networkManager->get(request);

    QFile file(savePath);
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::critical(parentWidget, "错误", "无法打开文件进行写入：" + savePath);
        return false;
    }

    QProgressDialog progressDialog("正在下载...", "取消", 0, 100, parentWidget);
    progressDialog.setWindowModality(Qt::WindowModal);
    progressDialog.setMinimalDuration(0);
    progressDialog.setValue(0);

    QString fileName = QFileInfo(savePath).fileName();
    progressDialog.setLabelText(QString("文件: %1\n大小: 未知\n速度: 计算中...\n剩余: 计算中").arg(fileName));

    QEventLoop loop;

    qint64 totalBytesReceived = 0;
    qint64 bytesReceivedLast = 0;
    qint64 startTime = QDateTime::currentMSecsSinceEpoch();
    double smoothedSpeed = 0.0;
    const double SMOOTH_FACTOR = 0.3;

    qint64 bytesTotal = -1;
    QObject::connect(reply, &QNetworkReply::metaDataChanged, [&]() {
        QVariant header = reply->header(QNetworkRequest::ContentLengthHeader);
        if (header.isValid()) {
            bytesTotal = header.toLongLong();
            progressDialog.setMaximum(bytesTotal);
        }
    });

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

        // ✅ 计算剩余时间
        QString timeLeftText = "计算中";
        if (smoothedSpeed > 1024 && bytesTotal > currentReceived) { // 速度大于 1KB/s 才计算
            qint64 remainingBytes = bytesTotal - currentReceived;
            qint64 secondsLeft = static_cast<qint64>(remainingBytes / smoothedSpeed);

            // 格式化时间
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
        } else if (smoothedSpeed == 0 && bytesTotal > currentReceived) {
            timeLeftText = "计算中";
        } else if (bytesTotal <= currentReceived) {
            timeLeftText = "完成";
        }

        // 更新进度条
        if (bytesTotal > 0) {
            int percent = qBound(0, static_cast<int>((currentReceived * 100) / bytesTotal), 100);
            progressDialog.setMaximum(bytesTotal);
            progressDialog.setValue(currentReceived);
        } else {
            progressDialog.setMaximum(0);
        }

        // 格式化速度
        QString speedText;
        if (smoothedSpeed < 1024) {
            speedText = QString::number(smoothedSpeed, 'f', 2) + " B/s";
        } else if (smoothedSpeed < 1024 * 1024) {
            speedText = QString::number(smoothedSpeed / 1024.0, 'f', 2) + " KB/s";
        } else {
            speedText = QString::number(smoothedSpeed / (1024.0 * 1024), 'f', 2) + " MB/s";
        }

        // ✅ 更新标签：加入剩余时间
        QString totalText = (bytesTotal > 0)
            ? QString::number(bytesTotal)
            : "未知";

        progressDialog.setLabelText(
            QString("文件: %1\n"
                    "大小: %2 / %3\n"
                    "速度: %4\n"
                    "剩余: %5")
                .arg(fileName)
                .arg(currentReceived)
                .arg(totalText)
                .arg(speedText)
                .arg(timeLeftText)
        );

        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    });

    timer.start(30);

    QObject::connect(&progressDialog, &QProgressDialog::canceled, [reply, &timer]() {
        timer.stop();
        reply->abort();
    });

    QObject::connect(reply, &QNetworkReply::readyRead, [&]() {
        QByteArray data = reply->readAll();
        if (file.write(data) != -1) {
            totalBytesReceived += data.size();
        } else {
            qDebug() << "写入文件失败：" << file.errorString();
            reply->abort();
        }
    });

    bool success = false;
    QString errorString;

    QObject::connect(reply, &QNetworkReply::finished, [&]() {
        timer.stop();

        if (bytesTotal > 0 && totalBytesReceived < bytesTotal) {
            totalBytesReceived = bytesTotal;
            progressDialog.setValue(bytesTotal);
        }

        if (reply->error() == QNetworkReply::NoError) {
            success = true;
            progressDialog.setLabelText("✅ 下载完成！");
            progressDialog.setValue(progressDialog.maximum());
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

    QObject::connect(reply, &QNetworkReply::sslErrors, reply, static_cast<void(QNetworkReply::*)()>(&QNetworkReply::ignoreSslErrors));

    loop.exec();

    if (file.isOpen()) {
        file.close();
    }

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