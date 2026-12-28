#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlError>
#include <QQmlEngine>
#include <QIcon>
#include <QWindow>
#include <QFile>
#include <QTextStream>
#include <QDateTime>
#include <QDir>
#include <QStandardPaths>
#include <QStringList>
#include <QMutex>
#include <QMutexLocker>
#include "app/BackendBridge.hpp"
#include "app/LiveOutputItem.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

QMutex g_logMutex;
QString g_logPath;
QStringList g_recentErrors;

void appendStartupLog(const QString& line) {
    QMutexLocker lock(&g_logMutex);
    if (g_logPath.isEmpty()) {
        const QString base = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
        g_logPath = QDir(base).filePath(QStringLiteral("ScamScaler-startup.log"));
    }
    QFile file(g_logPath);
    if (file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        QTextStream ts(&file);
        ts << QDateTime::currentDateTime().toString(Qt::ISODate) << " " << line << "\n";
    }
}

void qtMessageHandler(QtMsgType type, const QMessageLogContext&, const QString& msg) {
    QString prefix = QStringLiteral("[INFO]");
    bool isError = false;
    switch (type) {
        case QtDebugMsg: prefix = QStringLiteral("[DEBUG]"); break;
        case QtInfoMsg: prefix = QStringLiteral("[INFO]"); break;
        case QtWarningMsg: prefix = QStringLiteral("[WARN]"); isError = true; break;
        case QtCriticalMsg: prefix = QStringLiteral("[CRIT]"); isError = true; break;
        case QtFatalMsg: prefix = QStringLiteral("[FATAL]"); isError = true; break;
    }
    appendStartupLog(prefix + " " + msg);
    if (isError) {
        QMutexLocker lock(&g_logMutex);
        if (g_recentErrors.size() < 20) {
            g_recentErrors.append(msg);
        }
    }
}

void showFatalDialog(const QString& details) {
    const QString text = QStringLiteral("ScamScaler could not open.\n\nPlease try reinstalling the app.\n\n")
        + details
        + QStringLiteral("\n\nLog file: ") + g_logPath;
#ifdef _WIN32
    MessageBoxW(nullptr, reinterpret_cast<const wchar_t*>(text.utf16()), L"ScamScaler", MB_ICONERROR | MB_OK);
#else
    appendStartupLog(text);
#endif
}

} // namespace

int main(int argc, char* argv[]) {
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");
    }

    qInstallMessageHandler(qtMessageHandler);
    appendStartupLog(QStringLiteral("Starte ScamScaler v") + QStringLiteral(SCAMSCALER_VERSION));

    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("Scamer2005"));
    app.setApplicationName(QStringLiteral("ScamScaler"));
    app.setApplicationVersion(QStringLiteral(SCAMSCALER_VERSION));
    app.setWindowIcon(QIcon(QStringLiteral(":/qt/qml/ScamScaler/resources/scamscaler.ico")));

    qmlRegisterType<scamscaler::app::LiveOutputItem>("ScamScaler.Live", 1, 0, "LiveOutputView");

    scamscaler::app::BackendBridge bridge;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &bridge);

    QStringList qmlWarnings;
    QObject::connect(&engine, &QQmlApplicationEngine::warnings, &app,
                     [&qmlWarnings](const QList<QQmlError>& warnings) {
                         for (const auto& w : warnings) {
                             const QString s = w.toString();
                             qmlWarnings.append(s);
                             appendStartupLog(QStringLiteral("[QML] ") + s);
                         }
                     });

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, [&qmlWarnings]() {
                         QString details = qmlWarnings.join(QStringLiteral("\n"));
                         if (details.isEmpty()) {
                             QMutexLocker lock(&g_logMutex);
                             details = g_recentErrors.join(QStringLiteral("\n"));
                         }
                         if (details.isEmpty()) {
                             details = QStringLiteral("Unexpected startup error.");
                         }
                         showFatalDialog(details);
                         QCoreApplication::exit(-1);
                     },
                     Qt::QueuedConnection);

    engine.loadFromModule("ScamScaler", "Main");
    if (engine.rootObjects().isEmpty()) {
        appendStartupLog(QStringLiteral("No root objects after loadFromModule."));
    }
#ifdef _WIN32
    else if (auto* rootWin = qobject_cast<QWindow*>(engine.rootObjects().first())) {
        // WDA_EXCLUDEFROMCAPTURE (0x11) prevents flickering self-capture on Windows 10/11
        constexpr DWORD kExcludeFromCapture = 0x00000011;
        SetWindowDisplayAffinity(reinterpret_cast<HWND>(rootWin->winId()), kExcludeFromCapture);
    }
#endif
    return app.exec();
}
