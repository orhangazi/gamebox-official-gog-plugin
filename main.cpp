#include "Progress.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QEventLoop>
#include <QUrlQuery>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QUrlQuery>
#include <QRegularExpression>
#include <cstdio>
#include <windows.h>

namespace {
using Json = QJsonObject;
qint64 downloadBytes(const QJsonObject &info) {
    const auto sizes=info["size"].toObject();
    return sizes["*"].toObject()["download_size"].toInteger()+sizes["en-US"].toObject()["download_size"].toInteger();
}
bool validId(const QString &id) { static const QRegularExpression re("^[1-9][0-9]{0,19}$"); return re.match(id).hasMatch(); }
void send(Json message) {
    message["jsonrpc"]="2.0";
    const auto line=QJsonDocument(message).toJson(QJsonDocument::Compact)+'\n';
    fwrite(line.constData(),1,line.size(),stdout);
    fflush(stdout);
}
QString accountAt(const QString &dir) {
    QFile file(dir+"/auth.json");
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object()["46899977096215655"].toObject()["user_id"].toVariant().toString();
}
bool readLibrary(const QByteArray &token,QJsonArray &games) {
    QNetworkAccessManager network;
    for (int page=1;page<=10000;++page) {
        QNetworkRequest req(QUrl(QString("https://embed.gog.com/account/getFilteredProducts?mediaType=1&page=%1").arg(page)));
        req.setRawHeader("Authorization","Bearer "+token);
        req.setTransferTimeout(30000);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
        auto reply=network.get(req);
        QEventLoop loop;
        QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
        if (!reply->isFinished()) loop.exec();
        reply->deleteLater();
        const auto data=QJsonDocument::fromJson(reply->readAll()).object();
        const int pages=data["totalPages"].toInt(-1);
        if (reply->error() || reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200 ||
            !data["products"].isArray() || pages<0 || (data.contains("page") && data["page"].toInt()!=page)) return false;
        for (const auto &item:data["products"].toArray()) {
            const auto g=item.toObject();
            if (!g["worksOn"].toObject()["Windows"].toBool(true)) continue;
            const auto id=g["id"].toVariant().toString(), title=g["title"].toString();
            if (!validId(id) || title.isEmpty()) return false;
            games.append(Json{{"app_id",id},{"external_uid",id},{"name",title}});
        }
        if (page>=pages) return true;
    }
    return false;
}
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    // stdin stays open for control notifications while a download is running.
    setvbuf(stdin,nullptr,_IONBF,0);
    char line[65536];
    if (!fgets(line,sizeof(line),stdin)) return 1;
    const auto req=QJsonDocument::fromJson(line).object();
    const auto id=req.value("id");
    const auto method=req["method"].toString();
    const auto params=req["params"].toObject();
    auto reply=[id](Json result) { send({{"id",id},{"result",result}}); return 0; };
    auto error=[id](int code,QString message) {
        send({{"id",id},{"error",Json{{"code",code},{"message",message}}}});
        return 1;
    };
    if (req["jsonrpc"]!="2.0" || !id.isDouble()) return error(-32600,"Invalid request");
    const auto dir=qEnvironmentVariable("GAMEBOX_PLUGIN_DATA");
    if (!QDir::isAbsolutePath(dir) || !QDir().mkpath(dir)) return error(-32001,"Data directory unavailable");
    const auto account=accountAt(dir);
    const auto auth=dir+"/auth.json";
    const auto game=params["gameId"].toString();
    if (method=="initialize" || method=="getAccount") {
        QUrl url("https://auth.gog.com/auth");
        QUrlQuery q;
        q.addQueryItem("client_id","46899977096215655");
        q.addQueryItem("response_type","code");
        q.addQueryItem("redirect_uri","https://embed.gog.com/on_login_success?origin=client");
        url.setQuery(q);
        return reply({{"apiVersion",1},{"account",account},{"loginUrl",url.toString(QUrl::FullyEncoded)}});
    }
    if (method=="logout") {
        if (QFile::exists(auth) && !QFile::remove(auth)) return error(-32002,"Logout failed");
        return reply({{"account",""}});
    }
    if (method=="getInstalledGames") {
        Json installed;
        for (const auto &entry:params["folders"].toArray()) {
            if (!QDir::isAbsolutePath(entry.toString())) continue;
            QDir root(entry.toString());
            auto dirs=root.entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot);
            dirs.prepend(QFileInfo(root.path()));
            for (const auto &folder:dirs) {
                for (const auto &file:QDir(folder.absoluteFilePath()).entryList({"goggame-*.info"},QDir::Files)) {
                    const auto key=file.mid(8,file.size()-13);
                    if (validId(key)) installed[key]=Json{{"path",folder.absoluteFilePath()}};
                }
            }
        }
        return reply({{"installed",installed}});
    }
    const bool download=method=="install" || method=="verify" || method=="resumeDownload";
    const auto path=params["installPath"].toString();
    const QStringList options{game,"--platform","windows","--skip-dlcs","--lang","en-US"};
    QStringList args{"--auth-config-path",auth};
    if (method=="authenticate") {
        const auto code=params["code"].toString();
        if (!QRegularExpression("^[A-Za-z0-9_.~-]{4,1024}$").match(code).hasMatch()) return error(-32602,"Invalid code");
        args+=QStringList{"auth","--code",code};
    } else if (method=="getLibrary") {
        args.append("auth");
    } else {
        if (!validId(game)) return error(-32602,"Invalid game");
        if (method=="launch") {
            if (!QDir::isAbsolutePath(path) || !QFileInfo(QDir(path).filePath("goggame-"+game+".info")).isFile())
                return error(-32602,"Missing installation");
            args={"launch",path,game,"--platform","windows"};
        } else if (method=="uninstall") {
            // GameBOX validates ownership and moves the managed folder to the recycle bin first.
            const auto manifest=dir+"/heroic_gogdl/manifests/"+game;
            if (QFile::exists(manifest) && !QFile::remove(manifest)) return error(-32002,"Manifest cleanup failed");
            return reply({});
        } else {
            if (account.isEmpty() || params["account"].toString()!=account) return error(-32003,"Account mismatch");
            if (download) {
                if (!QDir::isAbsolutePath(path)) return error(-32602,"Invalid path");
                args.append(method=="verify" || params["repair"].toBool()?"repair":"download");
                args+=options+QStringList{"--path",path};
            } else if (method=="getDownloadSize") args+=QStringList{"info"}+options;
            else return error(-32601,"Unknown method");
        }
    }
    QProcess cli;
    auto env=QProcessEnvironment::systemEnvironment();
    env.insert("GOGDL_CONFIG_PATH",dir);
    env.insert("PYTHONIOENCODING","utf-8");
    cli.setProcessEnvironment(env);
    cli.setProgram(app.applicationDirPath()+"/dependencies/gogdl.exe");
    cli.setWorkingDirectory(dir);
    cli.setArguments(args);
    cli.setStandardInputFile(QProcess::nullDevice());
    cli.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *p){p->flags|=CREATE_NO_WINDOW;});
    if (method=="launch") {
        cli.setStandardOutputFile(QProcess::nullDevice());
        cli.setStandardErrorFile(QProcess::nullDevice());
        if (!cli.startDetached()) return error(-32004,"Launch failed");
        return reply({});
    }
    QByteArray err,body;
    QVariantMap values;
    auto drain=[&] {
        const auto data=cli.readAllStandardOutput(),logs=cli.readAllStandardError();
        if (!download) {body+=data;return;}
        err+=logs;
        static const QRegularExpression pct(R"(Progress:\s*([\d.]+)\s+\d+/(\d+))");
        while (err.contains('\n')) {
            auto end=err.indexOf('\n');
            auto line=err.first(end+1); err.remove(0,end+1);
            auto m=pct.match(QString::fromUtf8(line));
            if (m.hasMatch()) {
                values["percent"]=m.captured(1).toDouble();
                values["work"]=m.captured(2).toLongLong();
            }
            QByteArray tail;
            if (!readEpicDownloadLines(tail,line,values) && !m.hasMatch()) continue;
            Json event{{"downloadId",params.value("downloadId")},{"status","downloading"}};
            for (const auto &key:values.keys()) {
                const auto name=key=="percent"?"progress":key=="work"?"work":key=="received"?"downloadedBytes":key=="total"?"totalBytes":"speedBytes";
                event[name]=values[key].toDouble();
            }
            send({{"method","downloadProgress"},{"params",event}});
        }
        if (err.size()>65536) err.clear();
    };
    cli.start();
    if (!cli.waitForStarted()) return error(-32005,"Helper unavailable");
    while (cli.state()!=QProcess::NotRunning) {
        cli.waitForFinished(150);
        drain();
        DWORD available=0;
        if (download && PeekNamedPipe(GetStdHandle(STD_INPUT_HANDLE),nullptr,0,nullptr,&available,nullptr)
            && available && fgets(line,sizeof(line),stdin)) {
            const auto control=QJsonDocument::fromJson(line).object();
            const auto action=control["method"].toString();
            if (control["jsonrpc"]=="2.0" && !control.contains("id")
                && control["params"].toObject()["downloadId"]==params.value("downloadId")
                && (action=="pauseDownload" || action=="cancelDownload")) {
                cli.kill();
                cli.waitForFinished(1000);
                return reply({{"stopped",true}});
            }
        }
        if (body.size()>32*1024*1024) { cli.kill(); return error(-32006,"Response too large"); }
    }
    drain();
    if (cli.exitStatus()!=QProcess::NormalExit || cli.exitCode()!=0) return error(-32007,"GOG operation failed");
    const auto data=QJsonDocument::fromJson(body).object();
    if (method=="getDownloadSize")
        return reply({{"folder_name",data["folder_name"]},{"bytes",downloadBytes(data)}});
    if (download) return reply({});
    const auto user=accountAt(dir);
    const auto token=data["access_token"].toString().toLatin1();
    if (token.isEmpty() || user.isEmpty()) return error(-32003,"Login required");
    if (method=="authenticate") return reply({{"account",user}});
    QCoreApplication::addLibraryPath(QDir(app.applicationDirPath()+"/../..").absolutePath());
    QJsonArray games;
    if (data["user_id"].toVariant().toString()!=user || !readLibrary(token,games) || user!=accountAt(dir))
        return error(-32008,"Library unavailable");
    return reply({{"account",user},{"games",games}});
}
