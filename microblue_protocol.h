#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace microblue {
constexpr unsigned idLimit = 32;
constexpr unsigned valueLimit = 128;
constexpr unsigned queueCapacity = 16;

struct Frame {
    std::array<uint8_t, idLimit + valueLimit + 3> bytes{};
    unsigned size = 0;
    unsigned idSize = 0;
    bool latest = false;

    std::string_view id() const;
    std::string_view value() const;
};

bool encode(std::string_view id, std::string_view value, Frame& frame);

class Parser {
public:
    bool feed(uint8_t byte);
    void reset() { state = State::Idle; }
    const Frame& frame() const { return current; }

private:
    enum class State { Idle, Id, Value };
    State state = State::Idle;
    Frame current;
};

class FrameQueue {
public:
    bool push(const Frame& frame);
    bool pushLatest(Frame frame);
    const Frame& front() const { return frames[head]; }
    void pop();
    unsigned size() const { return count; }
    void clear() { head = count = 0; }

private:
    std::array<Frame, queueCapacity> frames;
    unsigned head = 0;
    unsigned count = 0;
};
}
