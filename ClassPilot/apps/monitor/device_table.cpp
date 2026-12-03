#include "device_table.h"

#include <QColor>

namespace classpilot {

QString typeLabel(DeviceType type)
{
    switch (type) {
    case DeviceType::Projector: return "投影仪";
    case DeviceType::Light: return "灯光";
    case DeviceType::AirConditioner: return "空调";
    case DeviceType::Curtain: return "窗帘";
    case DeviceType::EnvironmentSensor: return "环境传感器";
    }
    return {};
}

QString stateLabel(DeviceState state)
{
    switch (state) {
    case DeviceState::Online: return "在线";
    case DeviceState::Offline: return "离线";
    case DeviceState::Fault: return "异常";
    }
    return {};
}

QString attributeSummary(const QJsonObject &attributes)
{
    if (attributes.contains("temperature"))
        return QString("%1 ℃   %2 %   %3 lx").arg(attributes.value("temperature").toDouble(), 0, 'f', 1)
            .arg(attributes.value("humidity").toDouble(), 0, 'f', 1).arg(attributes.value("illuminance").toDouble(), 0, 'f', 0);
    if (attributes.contains("position"))
        return QString("开度 %1%").arg(attributes.value("position").toDouble());
    if (attributes.contains("power")) {
        QString detail = attributes.value("power").toBool() ? "开启" : "关闭";
        if (attributes.contains("brightness"))
            detail += QString(" · 亮度 %1%").arg(attributes.value("brightness").toDouble());
        if (attributes.contains("target_temperature"))
            detail += QString(" · 目标 %1 ℃ · %2").arg(attributes.value("target_temperature").toDouble()).arg(attributes.value("mode").toString());
        return detail;
    }
    return "等待设备上报";
}

DeviceTable::DeviceTable(QVector<Device> devices, QObject *parent) : QAbstractTableModel(parent), rows(std::move(devices)) {}

int DeviceTable::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : rows.size(); }
int DeviceTable::columnCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : 6; }

QVariant DeviceTable::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= rows.size())
        return {};
    const auto &d = rows.at(index.row());
    if (role == Qt::ForegroundRole && index.column() == 3)
        return QColor(d.state == DeviceState::Online ? "#087c67" : d.state == DeviceState::Fault ? "#be3a42" : "#627485");
    if (role != Qt::DisplayRole)
        return {};
    switch (index.column()) {
    case 0: return d.id;
    case 1: return typeLabel(d.type);
    case 2: return d.classroomId;
    case 3: return stateLabel(d.state);
    case 4: return d.lastSeen.isValid() ? d.lastSeen.toLocalTime().toString("HH:mm:ss") : QString("—");
    case 5: return attributeSummary(d.attributes);
    }
    return {};
}

QVariant DeviceTable::headerData(int section, Qt::Orientation orientation, int role) const
{
    const QStringList names{"设备 ID", "类型", "教室", "在线状态", "最后活动", "状态摘要"};
    return orientation == Qt::Horizontal && role == Qt::DisplayRole ? names.value(section) : QVariant{};
}

void DeviceTable::updateDevice(const Device &device)
{
    for (int row = 0; row < rows.size(); ++row) {
        if (rows[row].id == device.id) {
            rows[row] = device;
            emit dataChanged(index(row, 0), index(row, 5));
            return;
        }
    }
}

void DeviceFilter::apply(const QString &roomValue, const QString &typeValue, const QString &stateValue, const QString &text)
{
    beginFilterChange();
    room = roomValue;
    type = typeValue;
    state = stateValue;
    keyword = text.trimmed();
    endFilterChange(Direction::Rows);
}

bool DeviceFilter::filterAcceptsRow(int row, const QModelIndex &) const
{
    const auto d = static_cast<DeviceTable *>(sourceModel())->at(row);
    return (room.isEmpty() || room == d.classroomId) &&
           (type.isEmpty() || type == typeLabel(d.type)) &&
           (state.isEmpty() || state == stateLabel(d.state)) &&
           (keyword.isEmpty() || d.id.contains(keyword, Qt::CaseInsensitive) ||
            d.name.contains(keyword, Qt::CaseInsensitive) || typeLabel(d.type).contains(keyword, Qt::CaseInsensitive));
}

} // namespace classpilot
