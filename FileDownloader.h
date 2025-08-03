#ifndef FILEDOWNLOADER_H
#define FILEDOWNLOADER_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QProgressDialog>

class FileDownloader : public QObject
{
    Q_OBJECT

public:
    explicit FileDownloader(QObject *parent = nullptr);
    ~FileDownloader();

    bool downloadFile(const QString &urlString, const QString &savePath, QWidget *parentWidget = nullptr);

private:
    QNetworkAccessManager *m_networkManager;
};

#endif // FILEDOWNLOADER_H