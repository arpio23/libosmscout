#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "MapQuickView.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    QQmlApplicationEngine engine;

    qmlRegisterType<MapQuickView>("OsmScout", 1, 0, "MapQuickView");

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));

    if (engine.rootObjects().isEmpty())
        return -1;

    return app.exec();
}
