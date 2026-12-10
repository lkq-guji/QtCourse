#pragma once

#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpSocket>

namespace Protocol {
constexpr int DefaultPort = 45454;
constexpr int MaxFrameBytes = 64 * 1024;
constexpr int MaxNicknameLength = 24;
constexpr int MaxMessageLength = 1000;

inline bool send(QTcpSocket *socket, const QJsonObject &object)
{
    const QByteArray frame = QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
    if (socket->bytesToWrite() + frame.size() > 4 * MaxFrameBytes) {
        QMetaObject::invokeMethod(socket, [socket] { socket->abort(); }, Qt::QueuedConnection);
        return false;
    }
    return socket->write(frame) == frame.size();
}

enum class ReadResult { Incomplete, Complete, Invalid };

inline ReadResult read(QTcpSocket *socket, QJsonObject &object)
{
    if (!socket->canReadLine())
        return socket->bytesAvailable() > MaxFrameBytes ? ReadResult::Invalid
                                                         : ReadResult::Incomplete;

    const QByteArray frame = socket->readLine(MaxFrameBytes + 2);
    if (frame.size() > MaxFrameBytes || !frame.endsWith('\n'))
        return ReadResult::Invalid;

    const QJsonDocument document = QJsonDocument::fromJson(frame);
    if (!document.isObject())
        return ReadResult::Invalid;

    object = document.object();
    return ReadResult::Complete;
}
}
