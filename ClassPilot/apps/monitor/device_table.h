#pragma once

#include "domain/models.h"

#include <QAbstractTableModel>
#include <QSortFilterProxyModel>

namespace classpilot {

QString typeLabel(DeviceType type);
QString stateLabel(DeviceState state);
QString attributeSummary(const QJsonObject &attributes);

class DeviceTable : public QAbstractTableModel {
public:
    explicit DeviceTable(QVector<Device> devices, QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    Device at(int row) const { return rows.value(row); }
    void updateDevice(const Device &device);

private:
    QVector<Device> rows;
};

class DeviceFilter : public QSortFilterProxyModel {
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;
    void apply(const QString &room, const QString &type, const QString &state, const QString &keyword);
protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;
private:
    QString room, type, state, keyword;
};

} // namespace classpilot
