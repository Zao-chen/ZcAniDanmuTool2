// mainwindow.h
#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QNetworkAccessManager>
#include <QByteArray>
#include <functional>

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private:
    Ui::MainWindow *ui;
    QNetworkAccessManager *manager;  // 全局网络管理器

    void fetchVideoSn(const QString &refSn, std::function<void(QString)> callback, int ep);
    void fetchDanmu(const QString &sn, std::function<void(QByteArray)> callback);
    void saveDanmuToAss(const QByteArray &jsonData, const QString &filePath);
    QString getName(const QString &oriname);
    QString extractEpisode(const QString &oriname);
};

#endif // MAINWINDOW_H
