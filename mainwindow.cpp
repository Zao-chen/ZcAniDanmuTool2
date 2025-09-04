// mainwindow.cpp
#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QNetworkRequest>
#include <QNetworkReply>
#include <QUrlQuery>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QDebug>
#include <QRegularExpression>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    /*初始化*/
    ui->setupUi(this);
    manager = new QNetworkAccessManager(this);

    /*打开文件*/
    QStringList args = QCoreApplication::arguments();
    if(args.size() < 2)
    {
        ui->listWidget_log->addItem("打开文件失败");
        return;
    }
    QString filePath = args.at(1);
    QFileInfo fi(filePath);
    ui->listWidget_log->addItem("打开文件：" + fi.fileName());

    /*名称获取*/
    QString name = getName(fi.fileName());
    ui->listWidget_log->addItem("获取到名称：" + name);

    /*ep获取*/
    int ep = extractEpisode(fi.fileName()).toInt()-1;
    ui->listWidget_log->addItem("获取到ep：" + QString::number(ep));

    /*进行搜索*/
    QString urlStr = QString("https://ani.gamer.com.tw/search.php?keyword=%1")
                         .arg(QUrl::toPercentEncoding(name));
    QUrl url(urlStr);
    QNetworkRequest request(url);
    QNetworkReply *reply = manager->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply,ep,filePath]()
    {
        if(reply->error() != QNetworkReply::NoError)
        {
            ui->listWidget_log->addItem("搜索请求失败：" + reply->errorString());
            reply->deleteLater();
            return;
        }
        QString html = reply->readAll();
        QRegularExpression re("<a\\s+href=[\'\"]animeRef\\.php\\?sn=(\\d+)[\'\"]\\s+class=[\'\"]theme-list-main[\'\"]");
        QRegularExpressionMatch match = re.match(html);
        if(match.hasMatch())
        {
            QString refSn = match.captured(1);
            ui->listWidget_log->addItem("获取到RefSn：" + refSn);

            /*读取重定向的VideoSn*/
            fetchVideoSn(refSn, [this,filePath](QString videoSn)
            {
                /*读取弹幕*/
                fetchDanmu(videoSn, [this,filePath](QByteArray response)
                {
                    int lastDotIndex = filePath.lastIndexOf('.');
                    QString baseName = (lastDotIndex != -1) ? filePath.left(lastDotIndex) : filePath;
                    ui->listWidget_log->addItem(baseName);
                    saveDanmuToAss(response, baseName+".ass");
                    ui->listWidget_log->addItem("弹幕保存完成");
                });
            },ep);
        }
        reply->deleteLater();
    });
}

MainWindow::~MainWindow()
{
    delete ui;
}

// 获取最终跳转的VideoSn
void MainWindow::fetchVideoSn(const QString &refSn, std::function<void(QString)> callback, int ep)
{
    QUrl url("https://ani.gamer.com.tw/animeRef.php?sn=" + refSn);
    QNetworkRequest request(url);

    // Qt 6 中 QNetworkRequest 没有 FollowRedirectsAttribute，这里可以通过 QNetworkAccessManager::get 自动处理跳转
    QNetworkReply *reply = manager->get(request);


    connect(reply, &QNetworkReply::finished, this, [this, reply, callback,ep]()
    {
        if(reply->error() != QNetworkReply::NoError) {
            ui->listWidget_log->addItem("请求失败：" + reply->errorString());
            reply->deleteLater();
            return;
        }

        // 获取最终 URL
        QUrl finalUrl = reply->url();
        QUrlQuery query(finalUrl); // Qt 6 正确写法
        QString videoSn = query.queryItemValue("sn"); // 这里用 queryItemValue

        ui->listWidget_log->addItem("获取到剧集sn：" + videoSn);

        QRegularExpression re("data-ani-video-sn=\"(\\d+)\"");
        QByteArray content = reply->readAll();
        QString html = QString::fromUtf8(content);

        // 遍历所有匹配
        QRegularExpressionMatchIterator it = re.globalMatch(html);

        int count = 0;
        QString sn;
        while (it.hasNext()) {
            QRegularExpressionMatch match = it.next();
            if (count == ep) { // ep 从0开始，0表示第一个
                sn = match.captured(1);
                break;
            }
            count++;
        }

        if (!sn.isEmpty()) {
            ui->listWidget_log->addItem("获取到单集sn：" + sn);
            if(callback) callback(sn); // 用找到的 sn 回调
        } else {
            ui->listWidget_log->addItem("未找到第 " + QString::number(ep+1) + " 个 sn");
            if(callback) callback(""); // 可选，回调空字符串表示未找到
        }


        reply->deleteLater();
    });
}



// 获取弹幕
void MainWindow::fetchDanmu(const QString &sn, std::function<void(QByteArray)> callback)
{
    QUrl url("https://ani.gamer.com.tw/ajax/danmuGet.php");
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    request.setRawHeader("User-Agent", "Mozilla/5.0");

    QUrlQuery params;
    params.addQueryItem("sn", sn);

    QNetworkReply *reply = manager->post(request, params.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
        if(reply->error() == QNetworkReply::NoError) {
            if(callback) callback(reply->readAll());
        } else {
            qDebug() << "请求错误:" << reply->errorString();
        }
        reply->deleteLater();
    });
}

// 保存弹幕到ASS
void MainWindow::saveDanmuToAss(const QByteArray &jsonData, const QString &filePath)
{
    QJsonDocument doc = QJsonDocument::fromJson(jsonData);
    if(!doc.isArray()) {
        qDebug() << "JSON解析失败";
        return;
    }

    QFile file(filePath);
    if(!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qDebug() << "无法创建文件";
        return;
    }

    QTextStream out(&file);
    out << "[Script Info]\nTitle: 弹幕字幕\nScriptType: v4.00+\nPlayResX: 1920\nPlayResY: 1080\n\n";
    out << "[V4+ Styles]\nFormat: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, "
           "Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding\n";
    out << "Style: Default,SimHei,24,&H00FFFFFF,&H000000FF,&H00000000,&H64000000,1,0,0,0,100,100,0,0,1,0,1,2,10,10,10,1\n\n";
    out << "[Events]\nFormat: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\n";

    QJsonArray arr = doc.array();
    for(const QJsonValue &val : arr) {
        QJsonObject obj = val.toObject();
        QString text = obj["text"].toString();
        int startTime = obj["time"].toInt();
        int endTime = startTime + 200; //速度
        int fontSize = obj["size"].toInt() == 0 ? 24 : 29; //大小

        QString colorStr = obj["color"].toString();
        bool ok;
        int r = colorStr.mid(1,2).toInt(&ok,16);
        int g = colorStr.mid(3,2).toInt(&ok,16);
        int b = colorStr.mid(5,2).toInt(&ok,16);
        QString assColor = QString("&H%1%2%3&").arg(b,2,16,QChar('0')).arg(g,2,16,QChar('0')).arg(r,2,16,QChar('0'));
        int lineHeight = 30; //行数
        int line = rand() % 7;
        int y = line * lineHeight + 30;
        QString assText = QString("{\\move(2120,%1,-200,%1)\\fs%2\\c%3}%4").arg(y).arg(fontSize).arg(assColor).arg(text);

        auto formatTime = [](int t){
            int s = t/10%60, m = t/10/60%60, h = t/10/3600, deci = t%10;
            return QString("%1:%2:%3.%4").arg(h,2,10,QChar('0')).arg(m,2,10,QChar('0')).arg(s,2,10,QChar('0')).arg(deci);
        };

        out << QString("Dialogue: 0,%1,%2,Default,,0,0,0,,%3\n").arg(formatTime(startTime)).arg(formatTime(endTime)).arg(assText);
    }

    file.close();
    qDebug() << "ASS 文件生成完成:" << filePath;
}

// 获取名称
QString MainWindow::getName(const QString &oriname)
{
    QString name = QFileInfo(oriname).completeBaseName();
    name.remove(QRegularExpression("\\[.*?\\]"));
    name.remove(QRegularExpression("\\(.*?\\)"));
    name.remove(QRegularExpression("\\s*-\\s*\\d+.*$"));
    return name.trimmed();
}
QString MainWindow::extractEpisode(const QString &filename) {
    // 匹配 - 01 或 [1] 或 [01] 等
    QRegularExpression re("-\\s*(\\d{1,3})|\\[(\\d{1,3})\\]");
    QRegularExpressionMatch match = re.match(filename);

    if (match.hasMatch()) {
        // 判断哪个捕获组有值
        if (!match.captured(1).isEmpty())
            return match.captured(1);
        else
            return match.captured(2);
    }
    return {}; // 未匹配到
}
