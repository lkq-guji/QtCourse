#include "monitor_window.h"

#include <QtWidgets>
#include <QPainter>
#include <QPainterPath>
#include <QUuid>
#include <algorithm>
#include <array>

namespace classpilot {
namespace {

QTableWidget *makeTable(const QStringList &headers, const char *name)
{
    auto *table = new QTableWidget(0, headers.size());
    table->setObjectName(name);
    table->setHorizontalHeaderLabels(headers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->hide();
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    return table;
}

void fillRow(QTableWidget *table, int row, const QStringList &values)
{
    for (int i = 0; i < values.size(); ++i)
        table->setItem(row, i, new QTableWidgetItem(values.at(i)));
}

QString localTime(const QDateTime &value)
{
    return value.isValid() ? value.toLocalTime().toString("MM-dd HH:mm:ss") : QString("—");
}

QDateTimeEdit *timePicker(const QDateTime &time)
{
    auto *edit = new QDateTimeEdit(time);
    edit->setCalendarPopup(true);
    edit->setDisplayFormat("yyyy-MM-dd HH:mm:ss");
    return edit;
}

struct RangeControls {
    QDateTimeEdit *from;
    QDateTimeEdit *to;
    QCheckBox *untilNow;

    storage::HistoryFilter filter(const QString &room, const QString &device, int limit = 200) const
    {
        return {from->dateTime().toUTC(), untilNow->isChecked() ? QDateTime::currentDateTimeUtc() :
                to->dateTime().toUTC(), room, device, limit};
    }
};

RangeControls addRange(QVBoxLayout *layout, int seconds)
{
    auto *bar = new QHBoxLayout;
    const auto now = QDateTime::currentDateTime();
    auto *from = timePicker(now.addSecs(-seconds));
    auto *to = timePicker(now);
    auto *untilNow = new QCheckBox("截止当前");
    untilNow->setChecked(true);
    to->setEnabled(false);
    QObject::connect(untilNow, &QCheckBox::toggled, to, [to](bool value) {
        to->setEnabled(!value);
        if (!value) to->setDateTime(QDateTime::currentDateTime());
    });
    bar->addWidget(new QLabel("从"));
    bar->addWidget(from, 1);
    bar->addWidget(new QLabel("至"));
    bar->addWidget(to, 1);
    bar->addWidget(untilNow);
    layout->addLayout(bar);
    return {from, to, untilNow};
}

class TrendPlot : public QWidget {
public:
    TrendPlot() { setMinimumHeight(320); setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding); }

    void display(QVector<storage::TelemetryRecord> points)
    {
        rows = std::move(points);
        std::reverse(rows.begin(), rows.end());
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), QColor("#ffffff"));
        p.setPen(QColor("#7d849d"));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
        if (rows.isEmpty()) {
            p.drawText(rect(), Qt::AlignCenter, "当前时间范围内没有遥测数据");
            return;
        }

        const std::array series{
            Series{"温度  ℃", "#6655b7", &Telemetry::temperature},
            Series{"湿度  %", "#027f74", &Telemetry::humidity},
            Series{"光照  lx", "#a56316", &Telemetry::illuminance}
        };
        const qint64 start = rows.front().timestamp.toMSecsSinceEpoch();
        const qint64 span = qMax<qint64>(1, rows.back().timestamp.toMSecsSinceEpoch() - start);
        const double rowHeight = (height() - 38.0) / series.size();
        for (int i = 0; i < int(series.size()); ++i) {
            const auto &s = series.at(i);
            const QRectF plot(82, rowHeight * i + 23, width() - 106, rowHeight - 30);
            double low = rows.front().values.*s.value;
            double high = low;
            for (const auto &point : rows) {
                low = qMin(low, point.values.*s.value);
                high = qMax(high, point.values.*s.value);
            }
            if (high == low) {
                low -= 1;
                high += 1;
            }
            p.setPen(QColor(s.color));
            p.drawText(QPointF(15, plot.top() - 6), QString::fromUtf8(s.label));
            p.setPen(QColor("#59607c"));
            p.drawText(QPointF(15, plot.top() + 11), QString::number(high, 'f', 1));
            p.drawText(QPointF(15, plot.bottom()), QString::number(low, 'f', 1));
            p.setPen(QColor("#e0e3ef"));
            p.drawRect(plot);
            p.drawLine(plot.left(), plot.center().y(), plot.right(), plot.center().y());

            QPainterPath path;
            p.setPen(QPen(QColor(s.color), 2.2));
            p.setBrush(QColor(s.color));
            for (const auto &row : rows) {
                const auto offset = row.timestamp.toMSecsSinceEpoch() - start;
                const QPointF point(plot.left() + double(offset) / span * plot.width(),
                                    plot.bottom() - (row.values.*s.value - low) / (high - low) * plot.height());
                if (path.elementCount() == 0)
                    path.moveTo(point);
                else
                    path.lineTo(point);
                if (rows.size() <= 25)
                    p.drawEllipse(point, 2.8, 2.8);
            }
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        }
        p.setPen(QColor("#59607c"));
        p.drawText(QRectF(82, height() - 28, width() - 106, 20), Qt::AlignLeft, localTime(rows.front().timestamp));
        p.drawText(QRectF(82, height() - 28, width() - 106, 20), Qt::AlignRight, localTime(rows.back().timestamp));
    }

private:
    struct Series { const char *label; const char *color; double Telemetry::*value; };
    QVector<storage::TelemetryRecord> rows;
};

} // namespace

void MonitorWindow::historyPage()
{
    auto *layout = page("历史曲线");
    const auto range = addRange(layout, 3600);
    auto *bar = new QHBoxLayout;
    auto *sensor = new QComboBox;
    for (const auto &device : server.devices())
        if (device.type == DeviceType::EnvironmentSensor)
            sensor->addItem(device.classroomId + " · 环境传感器", device.id);
    auto *refresh = new QPushButton("查询遥测");
    refresh->setObjectName("queryHistory");
    refresh->setProperty("primary", true);
    auto *result = new QLabel;
    result->setObjectName("historyStatus");
    bar->addWidget(sensor);
    bar->addWidget(refresh);
    bar->addWidget(result, 1);
    layout->addLayout(bar);
    auto *plot = new TrendPlot;
    plot->setObjectName("telemetryPlot");
    layout->addWidget(plot, 1);

    const auto run = [this, range, sensor, result, plot] {
        const auto id = sensor->currentData().toString();
        constexpr int MaxPoints = 300;
        const auto filter = range.filter({}, id, MaxPoints + 1);
        if (filter.from > filter.to) {
            plot->display({});
            result->setText("起始时间不能晚于截止时间");
            return;
        }

        auto rows = repo.telemetry(filter);
        if (!rows) {
            plot->display({});
            result->setText("无法读取遥测数据");
            return;
        }
        const bool truncated = rows->size() > MaxPoints;
        if (truncated)
            rows->resize(MaxPoints);
        result->setText(truncated ? QString("仅显示最近 %1 个采样点").arg(MaxPoints) :
                                   QString("%1 个采样点").arg(rows->size()));
        plot->display(std::move(*rows));
    };
    connect(refresh, &QPushButton::clicked, this, run);
    connect(sensor, &QComboBox::currentIndexChanged, this, run);
    run();
}

void MonitorWindow::logPage()
{
    auto *layout = page("通信日志");
    const auto range = addRange(layout, 3600);
    auto *bar = new QHBoxLayout;
    auto *device = new QComboBox;
    device->addItem("全部设备", "");
    for (const auto &row : server.devices())
        device->addItem(row.id, row.id);
    auto *direction = new QComboBox;
    direction->addItem("全部方向", "");
    direction->addItem("接收", "in");
    direction->addItem("发送", "out");
    direction->addItem("本地", "local");
    auto *kind = new QComboBox;
    kind->setObjectName("logType");
    kind->addItem("全部类型", "");
    for (const auto name : {"register", "register_ack", "status", "heartbeat", "telemetry", "event",
                            "command", "ack", "disconnect", "invalid", "oversized"})
        kind->addItem(name, name);
    auto *refresh = new QPushButton("查询日志");
    refresh->setObjectName("queryLogs");
    refresh->setProperty("primary", true);
    bar->addWidget(device);
    bar->addWidget(direction);
    bar->addWidget(kind);
    bar->addWidget(refresh);
    bar->addStretch();
    layout->addLayout(bar);

    auto *split = new QSplitter(Qt::Vertical);
    auto *logs = makeTable({"时间", "方向", "设备", "消息", "结果", "摘要"}, "trafficTable");
    activity = new QPlainTextEdit;
    activity->setObjectName("rawMessage");
    activity->setReadOnly(true);
    activity->setPlaceholderText("选中一行查看原始报文");
    split->addWidget(logs);
    split->addWidget(activity);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 1);
    layout->addWidget(split, 1);
    const auto run = [this, range, device, direction, kind, logs] {
        const auto rows = repo.logs(range.filter({}, device->currentData().toString(), 400),
                                    kind->currentData().toString(), direction->currentData().toString());
        logs->setRowCount(0);
        activity->clear();
        if (!rows) {
            activity->setPlainText("查询失败，请核对时间范围");
            return;
        }
        logs->setRowCount(rows->size());
        for (int index = 0; index < rows->size(); ++index) {
            const auto &row = rows->at(index);
            fillRow(logs, index, {localTime(row.timestamp), row.direction, row.deviceId, row.messageType,
                                  row.result, row.summary.left(96)});
            logs->item(index, 0)->setData(Qt::UserRole, row.rawMessage);
        }
        if (rows->isEmpty())
            activity->setPlainText("当前条件没有结果");
    };
    connect(logs, &QTableWidget::currentCellChanged, this, [this, logs](int row) {
        const auto *cell = logs->item(row, 0);
        activity->setPlainText(cell ? cell->data(Qt::UserRole).toString() : QString{});
    });
    connect(refresh, &QPushButton::clicked, this, run);
    connect(nav, &QListWidget::currentRowChanged, this, [run, index = nav->count() - 1](int row) {
        if (row == index) run();
    });
}

void MonitorWindow::alarmsPage()
{
    auto *layout = page("告警中心");
    const auto range = addRange(layout, 7 * 24 * 3600);
    auto *table = makeTable({"时间", "设备", "级别", "类别", "状态", "说明", "备注"}, "alarmTable");
    auto *bar = new QHBoxLayout;
    auto *remark = new QLineEdit;
    remark->setObjectName("alarmRemark");
    remark->setPlaceholderText("确认备注（选填）");
    remark->setMaxLength(200);
    auto *refresh = new QPushButton("查询告警");
    auto *ack = new QPushButton("确认选中告警");
    ack->setObjectName("ackAlarm");
    ack->setProperty("primary", true);
    ack->setEnabled(false);
    auto *status = new QLabel;
    bar->addWidget(remark, 1);
    bar->addWidget(refresh);
    bar->addWidget(ack);
    layout->addLayout(bar);
    layout->addWidget(table, 1);
    layout->addWidget(status);

    const auto run = [this, range, table, ack, status] {
        const auto rows = repo.alarms(range.filter({}, {}, 300));
        table->setRowCount(0);
        ack->setEnabled(false);
        status->setText(rows ? QString("%1 条告警").arg(rows->size()) : QString("查询失败，请核对时间范围"));
        if (!rows) return;
        table->setRowCount(rows->size());
        for (int index = 0; index < rows->size(); ++index) {
            const auto &row = rows->at(index);
            const bool open = !row.acknowledgedAt.isValid();
            const QString type = row.type == "offline" ? "设备离线" : row.type == "command_timeout" ? "命令超时" : "遥测越界";
            fillRow(table, index, {localTime(row.createdAt), row.deviceId,
                row.level == AlarmLevel::Error ? "错误" : "警告", type, open ? "未处理" : "已确认", row.message, row.remark});
            table->item(index, 0)->setData(Qt::UserRole, row.id);
            if (open) table->item(index, 4)->setForeground(QColor("#a63a55"));
        }
    };
    connect(table, &QTableWidget::currentCellChanged, this, [table, ack](int row) {
        const auto *cell = table->item(row, 4);
        ack->setEnabled(cell && cell->text() == "未处理");
    });
    connect(ack, &QPushButton::clicked, this, [this, table, remark, run, status] {
        if (const auto *cell = table->item(table->currentRow(), 0)) {
            if (!repo.acknowledgeAlarm(cell->data(Qt::UserRole).toString(), QDateTime::currentDateTimeUtc(), remark->text().trimmed())) {
                status->setText("确认失败，请刷新后重试");
                return;
            }
            remark->clear();
            alarmMetric->setText(QString::number(repo.openAlarmCount()));
            run();
        }
    });
    connect(refresh, &QPushButton::clicked, this, run);
    const int pageIndex = nav->count() - 1;
    connect(&operations, &Operations::alarmsChanged, this, [this, pageIndex, run] {
        if (nav->currentRow() == pageIndex) run();
    });
    connect(nav, &QListWidget::currentRowChanged, this, [pageIndex, run](int row) {
        if (row == pageIndex) run();
    });
}

void MonitorWindow::schedulesPage()
{
    auto *layout = page("定时任务");
    auto *form = new QHBoxLayout;
    auto *name = new QLineEdit;
    name->setObjectName("scheduleName");
    name->setMaxLength(48);
    name->setPlaceholderText("任务名称");
    auto *room = new QComboBox;
    for (const auto &item : rooms)
        room->addItem(item.id, item.id);
    auto *preset = new QComboBox;
    preset->setObjectName("schedulePreset");
    for (const auto &item : repo.scenes().value_or(QVector<Scene>{}))
        preset->addItem(item.name, item.id);
    auto *when = timePicker(QDateTime::currentDateTime().addSecs(60));
    when->setObjectName("scheduleTime");
    auto *save = new QPushButton("添加一次性任务");
    save->setObjectName("addSchedule");
    save->setProperty("primary", true);
    form->addWidget(name, 1);
    form->addWidget(room);
    form->addWidget(preset);
    form->addWidget(when);
    form->addWidget(save);
    layout->addLayout(form);
    auto *table = makeTable({"任务", "教室", "场景", "执行时间", "状态", "结果"}, "scheduleTable");
    layout->addWidget(table, 1);

    auto *status = new QLabel;
    auto *buttons = new QHBoxLayout;
    auto *toggle = new QPushButton("启用／停用");
    auto *remove = new QPushButton("删除选中任务");
    buttons->addWidget(toggle);
    buttons->addWidget(remove);
    buttons->addWidget(status, 1);
    layout->addLayout(buttons);
    const auto run = [this, table, status, preset] {
        table->setRowCount(0);
        const auto rows = repo.schedules();
        status->setText(rows ? QString("%1 个任务").arg(rows->size()) : QString("查询任务失败"));
        if (!rows) return;
        table->setRowCount(rows->size());
        for (int index = 0; index < rows->size(); ++index) {
            const auto &row = rows->at(index);
            QString state = row.enabled ? "等待执行" : "停用";
            if (row.executionStatus == "running") state = "已认领，待结果";
            else if (row.executionStatus == "succeeded") state = "已完成";
            else if (row.executionStatus == "partial") state = "部分成功";
            else if (row.executionStatus == "failed") state = "失败";
            else if (row.executionStatus == "interrupted") state = "运行中断";
            else if (row.lastExecutedAt.isValid()) state = "已执行";
            const auto date = row.executeAt.toLocalTime().toString("yyyy-MM-dd HH:mm:ss");
            const int sceneIndex = preset->findData(row.sceneId);
            const auto scene = sceneIndex < 0 ? row.sceneId : preset->itemText(sceneIndex);
            fillRow(table, index, {row.name, row.classroomId, scene, date, state, row.executionResult});
            table->item(index, 0)->setData(Qt::UserRole, row.id);
            table->item(index, 0)->setData(Qt::UserRole + 1, row.enabled);
        }
    };
    connect(save, &QPushButton::clicked, this, [=] {
        const auto title = name->text().trimmed();
        const auto at = when->dateTime().toUTC();
        if (title.isEmpty() || at <= QDateTime::currentDateTimeUtc()) {
            status->setText("请输入任务名称和未来时间");
            return;
        }
        if (!repo.saveSchedule({QUuid::createUuid().toString(QUuid::WithoutBraces), title,
                                room->currentData().toString(), preset->currentData().toString(), at, {}, true, {}, {}})) {
            status->setText("保存定时任务失败");
            return;
        }
        name->clear();
        run();
    });
    connect(toggle, &QPushButton::clicked, this, [=] {
        if (const auto *row = table->item(table->currentRow(), 0)) {
            if (repo.setScheduleEnabled(row->data(Qt::UserRole).toString(), !row->data(Qt::UserRole + 1).toBool()))
                run();
            else status->setText("已经执行的任务不能再次启用");
        }
    });
    connect(remove, &QPushButton::clicked, this, [=] {
        if (const auto *row = table->item(table->currentRow(), 0)) {
            const auto id = row->data(Qt::UserRole).toString();
            if (QMessageBox::question(this, "删除任务", "确定删除选中的定时任务？",
                                      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
                if (repo.deleteSchedule(id)) run();
                else status->setText("任务正在执行，暂时无法删除");
            }
        }
    });
    connect(&operations, &Operations::schedulesChanged, this, run);
    run();
}

} // namespace classpilot
