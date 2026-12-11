#pragma once

#include "core/services/operations.h"
#include <QMainWindow>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QStackedWidget;
class QTableView;
class QSpinBox;
class QPushButton;
class QVBoxLayout;

namespace classpilot {

class DeviceTable;
class DeviceFilter;

class MonitorWindow : public QMainWindow {
public:
    MonitorWindow(DeviceServer &deviceServer, storage::Repository &repository,
                  ControlService &controller, SceneRunner &runner, Operations &maintenance);

private:
    QVBoxLayout *page(const QString &title);
    void overviewPage();
    void roomPage();
    void devicePage();
    void logPage();
    void scenePage();
    void schedulesPage();
    void historyPage();
    void alarmsPage();
    void refreshControl(const Device &device);
    void refreshOverview();
    void refreshDetail();
    void applyFilters();
    Device selectedDevice() const;

    DeviceServer &server;
    storage::Repository &repo;
    ControlService &control;
    SceneRunner &scenes;
    Operations &operations;
    QLabel *alarmMetric = nullptr;
    QLabel *recent = nullptr;
    QStringList recentMessages;
    bool interactiveScene = false;
    QHash<QString, QString> feedback;
    QString controlDeviceId;
    QString controlAction;
    QComboBox *verb = nullptr;
    QComboBox *mode = nullptr;
    QSpinBox *value = nullptr;
    QPushButton *send = nullptr;
    QLabel *commandState = nullptr;
    QVector<Classroom> rooms;
    QListWidget *nav = nullptr;
    QStackedWidget *pages = nullptr;
    QLabel *service = nullptr;
    QLabel *userDetail = nullptr;
    QLabel *overviewStats[4]{};
    QLabel *environment = nullptr;
    QVector<QLabel *> roomSummaries;
    DeviceTable *model = nullptr;
    DeviceFilter *filter = nullptr;
    QTableView *table = nullptr;
    QComboBox *roomFilter = nullptr;
    QComboBox *typeFilter = nullptr;
    QComboBox *stateFilter = nullptr;
    QLineEdit *search = nullptr;
    QPlainTextEdit *activity = nullptr;
};

} // namespace classpilot
