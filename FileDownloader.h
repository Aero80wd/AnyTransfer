#ifndef FILEDOWNLOADER_H
#define FILEDOWNLOADER_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QFile>
#include <QProgressDialog>
#include <QTimer>
#include <QUrl>
#include<QFileInfo>
#include<QThread>

class FileDownloader : public QObject
{
    Q_OBJECT

public:
    explicit FileDownloader(QObject *parent = nullptr);
    ~FileDownloader();

    // 阻塞式下载函数
    bool downloadFile(const QString &urlString, const QString &savePath, QWidget *parentWidget = nullptr);

private slots:
    void onDownloadProgress(qint64 bytesReceived, qint64 bytesTotal);
    void onReadyRead();
    void onDownloadFinished();
    void updateSpeed();

private:
    QNetworkAccessManager *m_networkManager;
    QNetworkReply *m_reply;
    QFile *m_file;
    QProgressDialog *m_progressDialog;
    QTimer *m_speedTimer;

    qint64 m_bytesReceivedLast;
    qint64 m_speed; // bytes per second
    qint64 m_startTime;
};

#endif // FILEDOWNLOADER_H