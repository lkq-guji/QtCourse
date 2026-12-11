#include "monitor_window.h"
#include "device_table.h"

#include <QtWidgets>
#include <algorithm>

namespace classpilot {
namespace {

const char *MonitorStyleSheet = R"(
QMainWindow, QWidget#surface { background: #f0f2f8; color: #202842; }
QWidget#rail { background: #181d35; }
QLabel#brand { color: #ffffff; font-size: 20px; font-weight: 700; }
QLabel#product { color: #b8c2de; }
QListWidget#navigation { border: 0; background: #181d35; color: #dce2f3; outline: 0; }
QListWidget#navigation::item { padding: 11px 9px; margin: 2px 0; }
QListWidget#navigation::item:selected { background: #4b4688; color: #ffffff; border-radius: 5px; }
QLabel#heading { font-size: 23px; font-weight: 700; color: #242c50; }
QLabel#service { background: #dff1eb; color: #0a5e52; border-radius: 5px; padding: 7px 9px; }
QGroupBox { background: #ffffff; border: 1px solid #d2d8e9; border-radius: 7px; margin-top: 12px; padding: 10px; font-weight: 600; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 5px; color: #454d70; }
QLabel#metric { color: #514899; font-size: 31px; font-weight: 700; }
QTableView, QPlainTextEdit { background: white; border: 1px solid #d2d8e9; gridline-color: #e4e7f2; alternate-background-color:#f6f7fc; }
QHeaderView::section { background: #e5e7f5; color: #29345d; border: 0; padding: 7px; }
QPushButton { color: #343367; background: #e7e7f8; border: 1px solid #ccd1e9; border-radius: 5px; padding: 6px 11px; }
QPushButton:hover { background: #d8d8f6; }
QPushButton[primary="true"] { color: #ffffff; background: #51479c; border-color: #51479c; font-weight: 600; }
QPushButton[primary="true"]:hover { background: #453b88; }
QPushButton:disabled { color: #6f7488; background: #e8eaf1; border-color: #d8dbea; }
QTableView::item:selected { background: #e0dcfa; color: #282456; }
QLineEdit, QComboBox, QSpinBox, QDateTimeEdit { min-height: 23px; padding: 2px 5px; }
)";

} // namespace

MonitorWindow::MonitorWindow(DeviceServer &deviceServer, storage::Repository &repository,
                             ControlService &controller, SceneRunner &runner, Operations &maintenance)
    : server(deviceServer), repo(repository), control(controller), scenes(runner), operations(maintenance), rooms(repo.classrooms().value_or(QVector<Classroom>{}))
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
    scenePage();
    schedulesPage();
    historyPage();
    alarmsPage();
    connect(nav, &QListWidget::currentRowChanged, pages, &QStackedWidget::setCurrentIndex);
    nav->setCurrentRow(0);

    connect(&server, &DeviceServer::deviceChanged, this, [this](const Device &device) {
        model->updateDevice(device);
        refreshOverview();
        if (selectedDevice().id == device.id)
            refreshDetail();
    });
    connect(&server, &DeviceServer::traffic, this, [this](const storage::CommunicationLog &record) {
        if (record.messageType == "heartbeat" || record.messageType == "telemetry" || record.messageType == "status")
            return;
        recentMessages.prepend(record.timestamp.toLocalTime().toString("HH:mm:ss") + "  " +
            record.deviceId + "  " + record.messageType + "  " + record.result);
        while (recentMessages.size() > 5)
            recentMessages.removeLast();
        recent->setText(recentMessages.join('\n'));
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
    auto *alarmCard = new QGroupBox("未处理告警");
    auto *alarmLayout = new QVBoxLayout(alarmCard);
    alarmMetric = new QLabel;
    alarmMetric->setObjectName("metric");
    alarmMetric->setText(QString::number(repo.openAlarmCount()));
    alarmLayout->addWidget(alarmMetric);
    cards->addWidget(alarmCard, 1);
    connect(&operations, &Operations::alarmsChanged, this, [this] {
        alarmMetric->setText(QString::number(repo.openAlarmCount()));
    });
    layout->addLayout(cards);
    auto *readings = new QGroupBox("实时环境");
    auto *body = new QVBoxLayout(readings);
    environment = new QLabel;
    environment->setObjectName("environment");
    environment->setTextFormat(Qt::PlainText);
    body->addWidget(environment);
    layout->addWidget(readings);
    auto *recentCard = new QGroupBox("最近通信");
    auto *recentLayout = new QVBoxLayout(recentCard);
    recent = new QLabel("等待设备接入");
    recent->setTextFormat(Qt::PlainText);
    recent->setMinimumHeight(100);
    recentLayout->addWidget(recent);
    layout->addWidget(recentCard);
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
            typeFilter->setCurrentIndex(0);
            stateFilter->setCurrentIndex(0);
            search->clear();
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
    roomFilter = new QComboBox;
    roomFilter->setObjectName("deviceRoom");
    roomFilter->addItem("全部教室", "");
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
    verb = new QComboBox;
    verb->setObjectName("deviceCommand");
    mode = new QComboBox;
    mode->addItems({"cool", "heat", "auto", "fan"});
    value = new QSpinBox;
    value->setRange(0, 100);
    send = new QPushButton("发送控制命令");
    send->setObjectName("sendCommand");
    send->setProperty("primary", true);
    commandState = new QLabel;
    verb->setObjectName("deviceCommand");
    value->setObjectName("commandValue");
    commandState->setObjectName("commandFeedback");
    commandState->setTextFormat(Qt::PlainText);
    auto *controlRow = new QHBoxLayout;
    controlRow->addWidget(verb);
    controlRow->addWidget(value);
    controlRow->addWidget(mode);
    controlRow->addWidget(send);
    controlRow->addWidget(commandState, 1);
    body->addLayout(controlRow);
    connect(verb, &QComboBox::currentIndexChanged, this, [this] { refreshControl(selectedDevice()); });
    connect(send, &QPushButton::clicked, this, [this] {
        const auto device = selectedDevice();
        const auto action = verb->currentData().toString();
        QJsonObject params;
        QString command = action;
        if (action == "power_on" || action == "power_off") {
            command = "set_power";
            params.insert("power", action == "power_on");
        } else if (action == "set_mode") {
            params.insert("mode", mode->currentText());
        } else {
            params.insert(action.mid(4), value->value());
        }
        if (!control.submit(device, command, params).isEmpty())
            feedback.insert(device.id, "等待 ACK");
        refreshControl(device);
    });
    connect(&control, &ControlService::finished, this,
            [this](const QString &, const QString &id, CommandState status, const QString &detail) {
        feedback.insert(id, commandStateLabel(status) + " · " + detail);
        if (selectedDevice().id == id)
            refreshDetail();
    });
    refreshControl({});
    layout->addWidget(detail);

    for (auto *combo : {roomFilter, typeFilter, stateFilter})
        connect(combo, &QComboBox::currentIndexChanged, this, &MonitorWindow::applyFilters);
    connect(search, &QLineEdit::textChanged, this, &MonitorWindow::applyFilters);
    connect(table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &MonitorWindow::refreshDetail);
}

void MonitorWindow::refreshControl(const Device &device)
{
    const bool changedDevice = controlDeviceId != device.id;
    if (changedDevice) {
        controlDeviceId = device.id;
        const QSignalBlocker block(verb);
        verb->clear();
        if (device.type == DeviceType::Projector || device.type == DeviceType::Light ||
            device.type == DeviceType::AirConditioner) {
            verb->addItem("开启", "power_on");
            verb->addItem("关闭", "power_off");
        }
        if (device.type == DeviceType::Light)
            verb->addItem("设定亮度", "set_brightness");
        if (device.type == DeviceType::AirConditioner) {
            verb->addItem("设定温度", "set_temperature");
            verb->addItem("切换模式", "set_mode");
        }
        if (device.type == DeviceType::Curtain)
            verb->addItem("设定开度", "set_position");
    }
    const auto action = verb->currentData().toString();
    const bool controllable = !device.id.isEmpty() && verb->count() > 0;
    const bool temperature = action == "set_temperature";
    const bool numeric = temperature || action == "set_brightness" || action == "set_position";
    verb->setVisible(controllable);
    value->setVisible(controllable && numeric);
    if (temperature) {
        value->setRange(16, 30);
        value->setSuffix(" ℃");
    } else {
        value->setRange(0, 100);
        value->setSuffix(" %");
    }
    mode->setVisible(controllable && action == "set_mode");
    if (changedDevice || controlAction != action) {
        controlAction = action;
        if (numeric) {
            const auto key = temperature ? QString("target_temperature") : action.mid(4);
            const int initial = temperature ? 25 : action == "set_position" ? 100 : 0;
            value->setValue(device.attributes.value(key).toInt(initial));
        } else if (action == "set_mode") {
            const int index = mode->findText(device.attributes.value("mode").toString());
            mode->setCurrentIndex(qMax(0, index));
        }
    }
    send->setVisible(controllable);
    const bool pending = control.busy(device.id);
    send->setEnabled(controllable && device.state == DeviceState::Online && !pending);
    commandState->setText(pending ? QString("等待设备 ACK") : feedback.value(device.id));
    const auto text = commandState->text();
    const auto tone = pending ? "#915711" : text.startsWith("成功") ? "#0c7160" : "#a63a55";
    commandState->setStyleSheet(QString("QLabel { color: %1; }").arg(tone));
}

void MonitorWindow::scenePage()
{
    auto *layout = page("场景联动");
    auto *bar = new QHBoxLayout;
    auto *room = new QComboBox;
    room->setObjectName("sceneRoom");
    for (const auto &entry : rooms)
        room->addItem(entry.id + " · " + entry.name, entry.id);
    auto *preset = new QComboBox;
    preset->setObjectName("scenePreset");
    const auto presets = repo.scenes().value_or(QVector<Scene>{});
    for (const auto &entry : presets)
        preset->addItem(entry.name, entry.id);
    auto *execute = new QPushButton("执行场景");
    execute->setObjectName("runScene");
    execute->setProperty("primary", true);
    auto *retry = new QPushButton("重试选中设备");
    retry->setEnabled(false);
    bar->addWidget(room, 1);
    bar->addWidget(preset, 1);
    bar->addWidget(execute);
    bar->addWidget(retry);
    layout->addLayout(bar);
    auto *message = new QLabel("请选择教室和预置场景");
    message->setObjectName("sceneResult");
    layout->addWidget(message);
    auto *results = new QTableWidget(0, 3);
    results->setObjectName("sceneOutcomes");
    results->setHorizontalHeaderLabels({"设备", "结果", "说明"});
    results->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    results->horizontalHeader()->setStretchLastSection(true);
    results->verticalHeader()->hide();
    results->setSelectionBehavior(QAbstractItemView::SelectRows);
    results->setSelectionMode(QAbstractItemView::SingleSelection);
    results->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(results, 1);

    const auto start = [this, room, preset, execute, retry, results, message, presets](const QString &only) {
        const auto id = preset->currentData().toString();
        const auto selected = std::find_if(presets.cbegin(), presets.cend(), [&](const Scene &scene) { return scene.id == id; });
        if (selected == presets.cend() || !scenes.start(room->currentData().toString(), *selected, only)) {
            message->setText("场景正在运行，或没有设备可执行");
            return;
        }
        interactiveScene = true;
        if (only.isEmpty())
            results->setRowCount(0);
        execute->setEnabled(false);
        retry->setEnabled(false);
        room->setEnabled(false);
        preset->setEnabled(false);
        message->setText("等待各设备返回 ACK");
    };
    connect(execute, &QPushButton::clicked, this, [start] { start({}); });
    const auto updateRetry = [results, retry, this] {
        const auto *status = results->item(results->currentRow(), 1);
        retry->setEnabled(!scenes.busy() && status &&
                          status->data(Qt::UserRole).toInt() != static_cast<int>(CommandState::Succeeded));
    };
    connect(results, &QTableWidget::currentCellChanged, this, updateRetry);
    connect(retry, &QPushButton::clicked, this, [start, results] {
        if (const auto *device = results->item(results->currentRow(), 0))
            start(device->text());
    });
    const auto clearResults = [results, retry, message] {
        results->setRowCount(0);
        retry->setEnabled(false);
        message->setText("请选择教室和预置场景");
    };
    connect(room, &QComboBox::currentIndexChanged, this, clearResults);
    connect(preset, &QComboBox::currentIndexChanged, this, clearResults);
    connect(&scenes, &SceneRunner::finished, this, [=](const QVector<SceneOutcome> &items) {
        if (!interactiveScene)
            return;
        interactiveScene = false;
        for (const auto &item : items) {
            int row = 0;
            while (row < results->rowCount() && results->item(row, 0)->text() != item.deviceId)
                ++row;
            if (row == results->rowCount()) {
                results->insertRow(row);
                results->setItem(row, 0, new QTableWidgetItem(item.deviceId));
            }
            auto *status = new QTableWidgetItem(commandStateLabel(item.status));
            status->setData(Qt::UserRole, static_cast<int>(item.status));
            status->setForeground(QColor(item.status == CommandState::Succeeded ? "#0c7160" : "#a63a55"));
            results->setItem(row, 1, status);
            results->setItem(row, 2, new QTableWidgetItem(item.detail));
        }
        int success = 0, failed = 0, timedOut = 0;
        for (int row = 0; row < results->rowCount(); ++row) {
            const auto state = static_cast<CommandState>(results->item(row, 1)->data(Qt::UserRole).toInt());
            success += state == CommandState::Succeeded;
            failed += state == CommandState::Failed;
            timedOut += state == CommandState::TimedOut;
        }
        const auto label = success == results->rowCount() ? "全部成功" : success ? "部分成功" : "未成功";
        message->setText(QString("%1  ·  成功 %2  /  失败 %3  /  超时 %4").arg(label).arg(success).arg(failed).arg(timedOut));
        execute->setEnabled(true);
        room->setEnabled(true);
        preset->setEnabled(true);
        updateRetry();
    });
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
    const auto faultCount = std::count_if(devices.cbegin(), devices.cend(), [](const auto &device) {
        return device.state == DeviceState::Fault;
    });
    overviewStats[3]->setText(QString::number(devices.size() - count - faultCount));
    service->setText(QString("软件模拟  ·  TCP 127.0.0.1:%1  ·  %2 台在线  ·  %3 台异常")
                         .arg(server.port()).arg(count).arg(faultCount));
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
    refreshControl(selected);
}

void MonitorWindow::applyFilters()
{
    filter->apply(roomFilter->currentData().toString(), typeFilter->currentIndex() ? typeFilter->currentText() : QString{},
                  stateFilter->currentIndex() ? stateFilter->currentText() : QString{}, search->text());
    refreshDetail();
}

} // namespace classpilot
