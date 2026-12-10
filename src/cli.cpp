// Minimal CLI over bbcore: detect / list / install / uninstall.
// License: GPL-3.0 (same as the bbinstaller project).
#include "bb.h"

#include <QCoreApplication>
#include <QTimer>
#include <QTextStream>
#include <cstdio>

namespace {

QTextStream out(stdout);
QTextStream errOut(stderr);

// Password comes from BB10_DEVICE_PW (automation) or an interactive prompt.
// It is never printed, logged or stored.
QString readPassword()
{
    const QByteArray env = qgetenv("BB10_DEVICE_PW");
    if (!env.isEmpty()) return QString::fromUtf8(env);
    fputs("Device password (empty if none): ", stdout);
    fflush(stdout);
    QByteArray line;
    int c;
    while ((c = getchar()) != EOF && c != '\n')
        if (c != '\r') line.append(char(c));
    return QString::fromUtf8(line).trimmed();
}

int usage()
{
    errOut << "usage:\n"
           << "  bbinstaller-cli detect\n"
           << "  bbinstaller-cli list\n"
           << "  bbinstaller-cli install <file.bar> [more.bar ...]\n"
           << "  bbinstaller-cli uninstall <packageId> [more ...] [--dry-run]\n";
    return 2;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments().mid(1);
    if (args.isEmpty()) return usage();
    const QString cmd = args.first();

    // detect: find the phone on the USB link
    QHash<QString, bb::DeviceInfo> found;
    QTimer::singleShot(0, &app, [&] {
        int exit = 0;
        try {
            QNetworkAccessManager nam;
            std::optional<bb::DeviceInfo> info;
            for (const QString &ip : bb::candidateIps())
                if ((info = bb::identify(nam, ip))) break;
            if (!info) {
                errOut << "no phone found on the USB link\n";
                exit = 1;
            } else if (cmd == QLatin1String("detect")) {
                out << "ip=" << info->ip << " model=" << info->model
                    << " os=" << info->os << " protocol=" << info->protocol << "\n";
            } else {
                bb::Device device(*info);
                device.login(readPassword());
                if (cmd == QLatin1String("list")) {
                    const QVector<bb::InstalledApp> apps = device.listApps();
                    for (const bb::InstalledApp &a : apps)
                        out << a.packageId << '\t' << a.type << '\t' << a.version << '\t' << a.name << '\n';
                    out.flush();
                } else if (cmd == QLatin1String("install")) {
                    const QStringList files = args.mid(1);
                    if (files.isEmpty()) { errOut << "no .bar files\n"; exit = 2; }
                    else {
                        device.install(files, [](const bb::Progress &p) {
                            const char *phase = p.phase == bb::Progress::Upload ? "upload"
                                                : p.phase == bb::Progress::Install ? "install"
                                                : p.phase == bb::Progress::Finish ? "finish" : "done";
                            out << phase << " " << p.index << " " << p.percent << "%\n";
                        });
                        out << "install completed\n";
                    }
                } else if (cmd == QLatin1String("uninstall")) {
                    QStringList ids = args.mid(1);
                    bool dry = ids.removeAll(QStringLiteral("--dry-run")) > 0;
                    if (ids.isEmpty()) { errOut << "no package ids\n"; exit = 2; }
                    else if (dry) {
                        out << "dry run, would uninstall:\n";
                        for (const QString &id : ids) out << id << "\n";
                    } else {
                        device.uninstall(ids, [](int done, int total) {
                            out << "deleted " << done << "/" << total << "\n";
                        });
                        out << "uninstall completed\n";
                    }
                } else {
                    exit = usage();
                }
            }
        } catch (const bb::Error &e) {
            errOut << "error: " << e.message << "\n";
            exit = 1;
        }
        out.flush();
        app.exit(exit);
    });
    return app.exec();
}
