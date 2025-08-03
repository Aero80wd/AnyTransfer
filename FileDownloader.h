#ifndef FILEDOWNLOADER_H
#define FILEDOWNLOADER_H

#include <QObject>
#include <QNetworkAccessManager>

class DownloadDialog; // 前向声明

class FileDownloader : public QObject
{
    Q_OBJECT

public:
    explicit FileDownloader(QObject *parent = nullptr);
    ~FileDownloader();

    // 阻塞式下载，返回是否成功
    bool downloadFile(const QString &urlString, const QString &savePath, QWidget *parentWidget = nullptr);

private:
    QNetworkAccessManager *m_networkManager;
};

#endif // FILEDOWNLOADER_H