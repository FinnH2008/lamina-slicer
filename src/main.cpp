#include "App.h"

#include <QCommandLineParser>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlExpression>
#include <QQuickStyle>
#include <QQuickWindow>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("Lamina");
    app.setOrganizationName("Lamina");
    app.setApplicationVersion(LAMINA_VERSION);
    app.setWindowIcon(QIcon(":/lamina.png"));
    QQuickStyle::setStyle("Basic");
    QFontDatabase::addApplicationFont(":/BricolageGrotesque.ttf");
    QFontDatabase::addApplicationFont(":/AtkinsonHyperlegibleNext.ttf");
    app.setFont(QFont("Atkinson Hyperlegible Next", 11));

    QCommandLineParser args;
    args.addHelpOption();
    args.addVersionOption();
    args.addPositionalArgument("modelle", "STL-, 3MF- oder OBJ-Dateien", "[modelle...]");
    args.process(app);

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Lamina", "Main");
    if (auto *lamina = engine.singletonInstance<App *>("Lamina", "App")) {
        QList<QUrl> files;
        for (const auto &f : args.positionalArguments())
            files << QUrl::fromLocalFile(f);
        if (!files.isEmpty())
            lamina->open(files);
    }
#ifdef LAMINA_DEV_SHOTS
    if (const auto dir = qEnvironmentVariable("LAMINA_SHOTS"); !dir.isEmpty() && !engine.rootObjects().isEmpty()) {
        auto *w = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        // "millisekunden:qml-ausdruck:dateiname;..." nacheinander abarbeiten
        int at = 0;
        for (const auto &step : qEnvironmentVariable("LAMINA_STEPS").split(";;", Qt::SkipEmptyParts)) {
            const auto p = step.split("::");
            at += p[0].toInt();
            QTimer::singleShot(at, w, [w, p, dir, &engine] {
                if (!p.value(1).isEmpty()) {
                    QQmlExpression e(QQmlEngine::contextForObject(w), w, p[1]);
                    e.evaluate();
                    if (e.hasError())
                        qWarning() << e.error();
                }
                if (!p.value(2).isEmpty())
                    w->grabWindow().save(dir + "/" + p[2] + ".png");
            });
        }
        QTimer::singleShot(at + 300, &app, &QCoreApplication::quit);
    }
#endif
#ifdef Q_OS_WIN
    // Der Installer erkennt daran, ob Lamina noch laeuft.
    const HANDLE running = CreateMutexW(nullptr, FALSE, L"Lamina-laeuft");
#endif
    const int code = app.exec();
#ifdef Q_OS_WIN
    CloseHandle(running);
#endif
    if (auto *lamina = engine.singletonInstance<App *>("Lamina", "App"))
        lamina->installUpdate();
    return code;
}
