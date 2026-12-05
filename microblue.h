#pragma once

#include <cstdint>
#include <string>

class MicroBlueMessage {
public:
    std::string id;
    std::string value;
    bool hasId() const { return !id.empty(); }
    bool hasValue() const { return !value.empty(); }
    std::string toString() const { return "id=" + id + " value=" + value; }
};

struct MicroBlueStats {
    uint32_t rxDropped = 0;
    uint32_t txRejected = 0;
    uint32_t notifyErrors = 0;
    unsigned rxHighWater = 0;
    unsigned txHighWater = 0;
};

// One active manager, with lifetime spanning the main loop. Call from core 0.
class MicroBlueManager {
public:
    MicroBlueManager() = default;
    MicroBlueManager(const MicroBlueManager&) = delete;
    MicroBlueManager& operator=(const MicroBlueManager&) = delete;
    bool begin(const std::string& name);
    void update();
    bool isConnected() const;
    bool isReady() const;
    uint32_t readyGeneration() const;
    bool available() const;
    MicroBlueMessage read();
    bool write(const std::string& id, const std::string& value);
    bool writeLatest(const std::string& id, const std::string& value);
    MicroBlueStats stats() const;
};
