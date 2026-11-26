#include "window.h"
#include <QApplication>
#include <QDir>
#include <QMessageBox>
#include <QStandardPaths>

int main(int argc, char **argv)
{
    QApplication app(argc,argv);
    app.setApplicationName("QtCourseClinic");
    app.setOrganizationName("QtCourse");
    const QString path = qEnvironmentVariable("QTCOURSE_CLINIC_DB",
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/clinic.sqlite");
    Database database;
    if (!database.open(path)) {
        QMessageBox::critical(nullptr,"数据库连接失败",QDir::toNativeSeparators(path)+"\n"+database.error());
        return 1;
    }
    Window window(database);
    window.show();
    return app.exec();
}
