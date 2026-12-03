#pragma once

#include "protocol/message.h"

#include <QList>
#include <optional>

namespace classpilot::protocol {

struct FrameBatch {
    QList<QByteArray> frames;
    std::optional<ProtocolError> error;
};

// Use one instance per TCP connection. A fatal error remains latched until reset.
class JsonLineFramer {
public:
    FrameBatch push(QByteArrayView chunk);
    void reset();

private:
    QByteArray pending;
    bool overflowed = false;
};

} // namespace classpilot::protocol
