#include "microblue_protocol.h"
#include <algorithm>

namespace microblue {
namespace {
constexpr uint8_t start = 1;
constexpr uint8_t separator = 2;
constexpr uint8_t end = 3;
}

std::string_view Frame::id() const {
    return {reinterpret_cast<const char*>(bytes.data() + 1), idSize};
}

std::string_view Frame::value() const {
    return {reinterpret_cast<const char*>(bytes.data() + idSize + 2), size - idSize - 3};
}

bool encode(std::string_view id, std::string_view value, Frame& frame) {
    if (id.empty() || id.size() > idLimit || value.size() > valueLimit ||
        id.find_first_of("\x01\x02\x03") != id.npos ||
        value.find_first_of("\x01\x02\x03") != value.npos) {
        return false;
    }
    frame.idSize = id.size();
    frame.size = id.size() + value.size() + 3;
    frame.latest = false;
    frame.bytes[0] = start;
    auto split = std::copy(id.begin(), id.end(), frame.bytes.begin() + 1);
    *split++ = separator;
    *std::copy(value.begin(), value.end(), split) = end;
    return true;
}

bool Parser::feed(uint8_t byte) {
    if (byte == start) {
        current.size = 1;
        current.idSize = 0;
        current.bytes[0] = start;
        state = State::Id;
        return false;
    }
    if (state == State::Idle) return false;

    if (byte == end) {
        const bool complete = state == State::Value && current.idSize != 0;
        reset();
        if (complete) current.bytes[current.size++] = end;
        return complete;
    }
    if (byte == separator) {
        if (state == State::Id) {
            state = State::Value;
            current.bytes[current.size++] = separator;
        } else {
            reset();
        }
        return false;
    }
    if (state == State::Id) {
        if (current.idSize == idLimit) {
            reset();
            return false;
        }
        ++current.idSize;
    } else if (current.size - current.idSize - 2 == valueLimit) {
        reset();
        return false;
    }
    current.bytes[current.size++] = byte;
    return false;
}

bool FrameQueue::push(const Frame& frame) {
    if (count == queueCapacity) return false;
    frames[(head + count) % queueCapacity] = frame;
    ++count;
    return true;
}

bool FrameQueue::pushLatest(Frame frame) {
    for (unsigned i = count; i > 0; --i) {
        auto& queued = frames[(head + i - 1) % queueCapacity];
        if (queued.id() != frame.id()) continue;
        // A newer discrete event must precede the refreshed snapshot.
        if (!queued.latest) break;
        frame.latest = true;
        queued = frame;
        return true;
    }
    // Reserve the last slot for a discrete event.
    if (count >= queueCapacity - 1) return false;
    frame.latest = true;
    return push(frame);
}

void FrameQueue::pop() {
    if (!count) return;
    head = (head + 1) % queueCapacity;
    --count;
}
}
