#pragma once

#include "core/network/device_server.h"
#include <QMainWindow>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QStackedWidget;
class QTableView;
class QVBoxLayout;

namespace classpilot {

class DeviceTable;
class DeviceFilter;

class MonitorWindow : public QMainWindow {
public:
    MonitorWindow(DeviceServer &deviceServer, storage::Repository &repository);

private:
    QVBoxLayout *page(const QString &title);
    void overviewPage();
    void roomPage();
    void devicePage();
    void logPage();
    void refreshOverview();
    void refreshDetail();
    void applyFilters();
    Device selectedDevice() const;

    DeviceServer &server;
    storage::Repository &repo;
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
