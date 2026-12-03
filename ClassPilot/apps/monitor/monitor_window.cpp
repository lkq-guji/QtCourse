#include "monitor_window.h"
#include "device_table.h"

#include <QtWidgets>
#include <algorithm>

namespace classpilot {
namespace {

const char *MonitorStyleSheet = R"(
QMainWindow, QWidget#surface { background: #edf3f7; color: #192e42; }
QWidget#rail { background: #11283d; }
QLabel#brand { color: #ffffff; font-size: 20px; font-weight: 700; }
QLabel#product { color: #b5c8d9; }
QListWidget#navigation { border: 0; background: #11283d; color: #d7e4ed; outline: 0; }
QListWidget#navigation::item { padding: 11px 9px; margin: 2px 0; }
QListWidget#navigation::item:selected { background: #1c4e68; color: #ffffff; border-radius: 5px; }
QLabel#heading { font-size: 23px; font-weight: 700; color: #122f46; }
QLabel#service { background: #daeee9; color: #0b604f; border-radius: 5px; padding: 7px 9px; }
QGroupBox { background: #ffffff; border: 1px solid #cbdbe5; border-radius: 7px; margin-top: 12px; padding: 10px; font-weight: 600; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 5px; color: #355168; }
QLabel#metric { color: #0b5969; font-size: 31px; font-weight: 700; }
QTableView, QPlainTextEdit { background: white; border: 1px solid #cad8e2; gridline-color: #dee8ee; alternate-background-color:#f4f8fa; }
QHeaderView::section { background: #dce9ef; color: #173749; border: 0; padding: 7px; }
QPushButton { color: #12364a; background: #e1eff3; border: 1px solid #bdd3db; border-radius: 5px; padding: 6px 11px; }
QPushButton:hover { background: #cce7eb; }
QPushButton:disabled { color: #7e8a94; }
QLineEdit, QComboBox, QSpinBox, QDateTimeEdit { min-height: 23px; padding: 2px 5px; }
)";

} // namespace

MonitorWindow::MonitorWindow(DeviceServer &deviceServer, storage::Repository &repository)
    : server(deviceServer), repo(repository), rooms(repo.classrooms().value_or(QVector<Classroom>{}))
{
    setWindowTitle("ClassPilot · 智课中枢");
    resize(1180, 760);
    setMinimumSize(910, 590);
    setStyleSheet(MonitorStyleSheet);

    auto *central = new QWidget;
    setCentralWidget(central);
    auto *root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *rail = new QWidget;
    rail->setObjectName("rail");
    rail->setFixedWidth(168);
    auto *railLayout = new QVBoxLayout(rail);
    railLayout->setContentsMargins(13, 17, 13, 12);
    auto *brand = new QLabel("ClassPilot");
    brand->setObjectName("brand");
    railLayout->addWidget(brand);
    auto *product = new QLabel("智课中枢");
    product->setObjectName("product");
    railLayout->addWidget(product);
    nav = new QListWidget;
    nav->setObjectName("navigation");
    railLayout->addWidget(nav, 1);
    root->addWidget(rail);

    auto *surface = new QWidget;
    surface->setObjectName("surface");
    auto *content = new QVBoxLayout(surface);
    content->setContentsMargins(22, 16, 22, 17);
    service = new QLabel;
    service->setObjectName("service");
    content->addWidget(service);
    pages = new QStackedWidget;
    content->addWidget(pages, 1);
    root->addWidget(surface, 1);

    overviewPage();
    roomPage();
    devicePage();
    logPage();
    connect(nav, &QListWidget::currentRowChanged, pages, &QStackedWidget::setCurrentIndex);
    nav->setCurrentRow(0);

    connect(&server, &DeviceServer::deviceChanged, this, [this](const Device &device) {
        model->updateDevice(device);
        refreshOverview();
        if (selectedDevice().id == device.id)
            refreshDetail();
    });
    connect(&server, &DeviceServer::traffic, this, [this](const storage::CommunicationLog &record) {
        activity->appendPlainText(record.timestamp.toLocalTime().toString("HH:mm:ss") + "  " +
            record.direction + "  " + record.deviceId + "  " + record.messageType + "  " + record.summary);
    });
    refreshOverview();
}

QVBoxLayout *MonitorWindow::page(const QString &title)
{
    nav->addItem(title);
    auto *body = new QWidget;
    auto *layout = new QVBoxLayout(body);
    layout->setContentsMargins(0, 8, 0, 0);
    auto *heading = new QLabel(title);
    heading->setObjectName("heading");
    layout->addWidget(heading);
    pages->addWidget(body);
    return layout;
}

void MonitorWindow::overviewPage()
{
    auto *layout = page("运行总览");
    auto *cards = new QHBoxLayout;
    const QStringList titles{"教室", "设备总数", "在线设备", "离线设备"};
    for (int index = 0; index < titles.size(); ++index) {
        auto *card = new QGroupBox(titles.at(index));
        auto *body = new QVBoxLayout(card);
        overviewStats[index] = new QLabel;
        overviewStats[index]->setObjectName("metric");
        body->addWidget(overviewStats[index]);
        cards->addWidget(card, 1);
    }
    layout->addLayout(cards);
    auto *readings = new QGroupBox("实时环境");
    auto *body = new QVBoxLayout(readings);
    environment = new QLabel;
    environment->setObjectName("environment");
    environment->setTextFormat(Qt::PlainText);
    body->addWidget(environment);
    layout->addWidget(readings);
    layout->addStretch();
}

void MonitorWindow::roomPage()
{
    auto *layout = page("教室管理");
    for (const auto &room : rooms) {
        auto *card = new QGroupBox(room.id + " · " + room.name);
        auto *body = new QHBoxLayout(card);
        auto *summary = new QLabel(room.location);
        roomSummaries.append(summary);
        body->addWidget(summary, 1);
        auto *open = new QPushButton("查看设备");
        connect(open, &QPushButton::clicked, this, [this, id = room.id] {
            roomFilter->setCurrentIndex(roomFilter->findData(id));
            nav->setCurrentRow(2);
        });
        body->addWidget(open);
        layout->addWidget(card);
    }
    layout->addStretch();
}

void MonitorWindow::devicePage()
{
    auto *layout = page("设备中心");
    auto *filters = new QHBoxLayout;
    roomFilter = new QComboBox; roomFilter->addItem("全部教室", "");
    for (const auto &room : rooms)
        roomFilter->addItem(room.id, room.id);
    typeFilter = new QComboBox; typeFilter->addItem("全部类型");
    typeFilter->addItems({"投影仪", "灯光", "空调", "窗帘", "环境传感器"});
    stateFilter = new QComboBox; stateFilter->addItems({"全部状态", "在线", "离线", "异常"});
    search = new QLineEdit;
    search->setObjectName("deviceSearch");
    search->setPlaceholderText("搜索设备 ID 或名称");
    filters->addWidget(roomFilter);
    filters->addWidget(typeFilter);
    filters->addWidget(stateFilter);
    filters->addWidget(search, 1);
    layout->addLayout(filters);
    table = new QTableView;
    table->setObjectName("deviceTable");
    model = new DeviceTable(server.devices(), table);
    filter = new DeviceFilter(table);
    filter->setSourceModel(model);
    table->setModel(filter);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setAlternatingRowColors(true);
    table->setSortingEnabled(true);
    table->sortByColumn(0, Qt::AscendingOrder);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    layout->addWidget(table, 1);

    auto *detail = new QGroupBox("设备详情");
    auto *body = new QVBoxLayout(detail);
    userDetail = new QLabel("请选择设备");
    userDetail->setTextFormat(Qt::PlainText);
    body->addWidget(userDetail);
    layout->addWidget(detail);

    for (auto *combo : {roomFilter, typeFilter, stateFilter})
        connect(combo, &QComboBox::currentIndexChanged, this, &MonitorWindow::applyFilters);
    connect(search, &QLineEdit::textChanged, this, &MonitorWindow::applyFilters);
    connect(table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &MonitorWindow::refreshDetail);
}

void MonitorWindow::logPage()
{
    auto *layout = page("通信日志");
    activity = new QPlainTextEdit;
    activity->setReadOnly(true);
    activity->setMaximumBlockCount(300);
    layout->addWidget(activity, 1);
}

void MonitorWindow::refreshOverview()
{
    const auto devices = server.devices();
    const auto count = std::count_if(devices.cbegin(), devices.cend(), [](const auto &device) {
        return device.state == DeviceState::Online;
    });
    overviewStats[0]->setText(QString::number(rooms.size()));
    overviewStats[1]->setText(QString::number(devices.size()));
    overviewStats[2]->setText(QString::number(count));
    overviewStats[3]->setText(QString::number(devices.size() - count));
    service->setText(QString("软件模拟  ·  TCP 127.0.0.1:%1  ·  %2 台在线").arg(server.port()).arg(count));
    QStringList lines;
    for (int index = 0; index < rooms.size(); ++index) {
        const auto &room = rooms.at(index);
        int roomTotal = 0, roomOnline = 0;
        QString sensor = "等待传感器上报";
        for (const auto &dev : devices) {
            if (dev.classroomId != room.id)
                continue;
            ++roomTotal;
            roomOnline += dev.state == DeviceState::Online;
            if (dev.type == DeviceType::EnvironmentSensor && dev.state == DeviceState::Online)
                sensor = attributeSummary(dev.attributes);
        }
        lines.append(room.id + "    " + sensor);
        roomSummaries.at(index)->setText(QString("%1   ·   %2 / %3 台在线").arg(room.location).arg(roomOnline).arg(roomTotal));
    }
    environment->setText(lines.join('\n'));
}

Device MonitorWindow::selectedDevice() const
{
    return model->at(filter->mapToSource(table->currentIndex()).row());
}

void MonitorWindow::refreshDetail()
{
    const auto selected = selectedDevice();
    userDetail->setText(selected.id.isEmpty() ? QString("请选择设备") :
        QString("%1 · %2 · %3\n%4").arg(selected.id, typeLabel(selected.type), stateLabel(selected.state),
                                         attributeSummary(selected.attributes)));
}

void MonitorWindow::applyFilters()
{
    filter->apply(roomFilter->currentData().toString(), typeFilter->currentIndex() ? typeFilter->currentText() : QString{},
                  stateFilter->currentIndex() ? stateFilter->currentText() : QString{}, search->text());
    refreshDetail();
}

} // namespace classpilot
