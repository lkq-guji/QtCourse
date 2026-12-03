#include "logging.h"

#include <QApplication>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QMainWindow>
#include <QVBoxLayout>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    initializeLogging("DeviceSimulator");

    QMainWindow window;
    window.setWindowTitle(QStringLiteral("DeviceSimulator · 设备模拟器"));
    window.resize(520, 320);
    window.setMinimumSize(340, 220);

    auto *central = new QWidget(&window);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(20, 20, 20, 20);

    auto *connection = new QGroupBox(QStringLiteral("连接状态"), central);
    auto *form = new QFormLayout(connection);
    form->addRow(QStringLiteral("当前状态"), new QLabel(QStringLiteral("未连接"), connection));
    form->addRow(QStringLiteral("默认管理端"), new QLabel(QStringLiteral("127.0.0.1:9000"), connection));

    layout->addWidget(connection);
    layout->addStretch();
    window.setCentralWidget(central);

    window.show();
    qInfo("Simulator window opened");
    const int result = app.exec();
    qInfo("Simulator window closed (exit code %d)", result);
    return result;
}
