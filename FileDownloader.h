#ifndef FILEDOWNLOADER_H
#define FILEDOWNLOADER_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
class DownloadDialog : public QDialog
{
    Q_OBJECT

public:
    explicit DownloadDialog(const QString &fileName, QWidget *parent = nullptr);

    void setProgress(qint64 received, qint64 total);
    void setSpeed(const QString &speed);
    void setTimeLeft(const QString &timeLeft);
    bool wasCanceled() const;

private:
    QProgressBar *m_progressBar;
    QLabel *m_infoLabel;
    QLabel *m_speedLabel;
    QLabel *m_timeLabel;
    QPushButton *m_cancelButton;
    bool m_canceled;
};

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