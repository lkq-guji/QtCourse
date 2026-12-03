#pragma once

#include "core/services/control_service.h"

namespace classpilot {

class Operations : public QObject {
    Q_OBJECT
public:
    Operations(DeviceServer &server, ControlService &control, SceneRunner &runner,
               storage::Repository &repository);

signals:
    void alarmsChanged();
    void schedulesChanged();

private:
    void raise(const QString &deviceId, const QString &kind, const QString &message);
    void dispatchDue();

    DeviceServer &server;
    SceneRunner &runner;
    storage::Repository &repo;
    QTimer clock;
    QString activeSchedule;
};

} // namespace classpilot
