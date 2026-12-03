#include "protocol/json_line_framer.h"

#include <utility>

namespace classpilot::protocol {

FrameBatch JsonLineFramer::push(QByteArrayView chunk)
{
    FrameBatch batch;
    if (overflowed) {
        batch.error = ProtocolError{ErrorCode::FrameTooLarge, "Reset the framer for a new connection"};
        return batch;
    }

    while (!chunk.empty()) {
        const auto newline = chunk.indexOf('\n');
        const auto part = newline < 0 ? chunk : chunk.first(newline);
        // A trailing CR may belong to the CRLF delimiter, even across reads.
        const bool endsWithCr = part.empty() ? pending.endsWith('\r') : part.endsWith('\r');
        const qsizetype available = MaxFrameBytes - pending.size() + (endsWithCr ? 1 : 0);
        if (part.size() > available) {
            pending.clear();
            overflowed = true;
            batch.error = ProtocolError{ErrorCode::FrameTooLarge, "JSON body exceeds 65536 bytes"};
            break;
        }

        pending.append(part);
        if (newline < 0)
            break;

        if (endsWithCr)
            pending.chop(1);
        if (!pending.trimmed().isEmpty())
            batch.frames.append(std::move(pending));
        pending.clear();
        chunk = chunk.sliced(newline + 1);
    }
    return batch;
}

void JsonLineFramer::reset()
{
    pending.clear();
    overflowed = false;
}

} // namespace classpilot::protocol
