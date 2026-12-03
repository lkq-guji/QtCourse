#include "logging.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QStackedWidget>
#include <QStatusBar>
#include <QVBoxLayout>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    initializeLogging("ClassPilot");

    QMainWindow window;
    window.setWindowTitle(QStringLiteral("ClassPilot · 智课中枢"));
    window.resize(860, 520);
    window.setMinimumSize(560, 360);

    auto *central = new QWidget(&window);
    auto *layout = new QHBoxLayout(central);
    layout->setContentsMargins(16, 16, 16, 12);
    layout->setSpacing(18);
    window.setCentralWidget(central);

    auto *navigation = new QListWidget(central);
    navigation->setAccessibleName(QStringLiteral("管理端导航"));
    navigation->setFixedWidth(156);
    layout->addWidget(navigation);

    auto *pages = new QStackedWidget(central);
    layout->addWidget(pages, 1);

    const QStringList pageNames{
        QStringLiteral("运行总览"),
        QStringLiteral("教室管理"),
        QStringLiteral("设备中心"),
        QStringLiteral("通信日志")
    };
    for (const QString &name : pageNames) {
        navigation->addItem(name);
        auto *page = new QWidget(pages);
        auto *pageLayout = new QVBoxLayout(page);
        auto *heading = new QLabel(name, page);
        QFont headingFont = heading->font();
        headingFont.setPointSize(18);
        headingFont.setBold(true);
        heading->setFont(headingFont);
        pageLayout->addWidget(heading);
        pageLayout->addStretch();
        pages->addWidget(page);
    }

    QObject::connect(navigation, &QListWidget::currentRowChanged,
                     pages, &QStackedWidget::setCurrentIndex);
    navigation->setCurrentRow(0);
    window.statusBar()->showMessage(QStringLiteral("服务未启动"));
    window.statusBar()->addPermanentWidget(new QLabel(QStringLiteral("软件模拟")));

    window.show();
    qInfo("Management window opened");
    const int result = app.exec();
    qInfo("Management window closed (exit code %d)", result);
    return result;
}
