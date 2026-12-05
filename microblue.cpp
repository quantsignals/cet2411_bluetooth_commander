#include "microblue.h"
#include "microblue_protocol.h"

#include "btstack.h"
#include "microblue_profile.h"
#include "pico/cyw43_arch.h"

#include <algorithm>
#include <iostream>

namespace {
constexpr auto nameHandle = ATT_CHARACTERISTIC_GAP_DEVICE_NAME_01_VALUE_HANDLE;
constexpr auto rxHandle = ATT_CHARACTERISTIC_19B10001_E8F2_537E_4F6C_D104768A1214_01_VALUE_HANDLE;
constexpr auto txHandle = ATT_CHARACTERISTIC_19B10002_E8F2_537E_4F6C_D104768A1214_01_VALUE_HANDLE;
constexpr auto cccdHandle = ATT_CHARACTERISTIC_19B10002_E8F2_537E_4F6C_D104768A1214_01_CLIENT_CONFIGURATION_HANDLE;

MicroBlueManager* owner = nullptr;
std::string deviceName;
hci_con_handle_t connection = HCI_CON_HANDLE_INVALID;
uint16_t subscription = 0;
uint32_t generation = 0;
bool pending = false;
microblue::Parser parser;
microblue::FrameQueue rx, tx;
microblue::Frame lastSent;
MicroBlueStats counters;
btstack_packet_callback_registration_t hciEvents;
btstack_context_callback_registration_t sendRequest;

bool connected() { return connection != HCI_CON_HANDLE_INVALID; }

void log(const char* message) {
    if (COMMANDER_DIAGNOSTICS)
        std::cout << message << std::endl;
}

void advertise() {
    // AD flags and 128-bit service UUID, in Bluetooth wire byte order.
    static uint8_t data[] = {
        2, 0x01, 0x06,
        17, 0x07, 0x14, 0x12, 0x8A, 0x76, 0x04, 0xD1, 0x6C, 0x4F,
        0x7E, 0x53, 0xF2, 0xE8, 0x00, 0x00, 0xB1, 0x19
    };
    static uint8_t scanResponse[31];
    scanResponse[0] = deviceName.size() + 1;
    scanResponse[1] = 0x09; // Complete Local Name
    std::copy(deviceName.begin(), deviceName.end(), scanResponse + 2);
    bd_addr_t unused{};
    gap_advertisements_set_params(0x0030, 0x0060, 0, 0, unused, 0x07, 0);
    gap_advertisements_set_data(sizeof(data), data);
    gap_scan_response_set_data(deviceName.size() + 2, scanResponse);
    gap_advertisements_enable(1);
    if (COMMANDER_DIAGNOSTICS)
        std::cout << "Advertising: " << deviceName << std::endl;
}

void handleEvent(uint8_t type, uint16_t, uint8_t* packet, uint16_t) {
    if (type != HCI_EVENT_PACKET) return;
    switch (hci_event_packet_get_type(packet)) {
        case BTSTACK_EVENT_STATE:
            if (btstack_event_state_get_state(packet) == HCI_STATE_WORKING) advertise();
            break;
        case ATT_EVENT_CONNECTED:
            connection = att_event_connected_get_handle(packet);
            log("Connected");
            break;
        case ATT_EVENT_DISCONNECTED:
            connection = HCI_CON_HANDLE_INVALID;
            subscription = 0;
            pending = false;
            parser.reset();
            rx.clear();
            tx.clear();
            lastSent.size = 0;
            log("Disconnected");
            advertise();
            break;
    }
}

uint16_t readAttribute(hci_con_handle_t handle, uint16_t attribute, uint16_t offset,
                       uint8_t* buffer, uint16_t size) {
    if (attribute == nameHandle) {
        return att_read_callback_handle_blob(
            reinterpret_cast<const uint8_t*>(deviceName.data()), deviceName.size(), offset, buffer, size);
    }
    if (handle != connection) return 0;
    if (attribute == cccdHandle) {
        return att_read_callback_handle_little_endian_16(subscription, offset, buffer, size);
    }
    if (attribute == txHandle) {
        return att_read_callback_handle_blob(lastSent.bytes.data(), lastSent.size, offset, buffer, size);
    }
    return 0;
}

int writeAttribute(hci_con_handle_t handle, uint16_t attribute, uint16_t transaction,
                   uint16_t offset, uint8_t* buffer, uint16_t size) {
    if (handle != connection) return ATT_ERROR_WRITE_NOT_PERMITTED;
    if (transaction != ATT_TRANSACTION_MODE_NONE) return ATT_ERROR_REQUEST_NOT_SUPPORTED;
    if (offset) return ATT_ERROR_INVALID_OFFSET;
    if (attribute == cccdHandle) {
        if (size != 2) return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;
        const uint16_t requested = little_endian_read_16(buffer, 0);
        if (requested > 1) return ATT_ERROR_VALUE_NOT_ALLOWED;
        if (requested != subscription) {
            subscription = requested;
            tx.clear();
            if (subscription) ++generation;
            log(subscription ? "Notifications enabled" : "Notifications disabled");
        }
        return 0;
    }
    if (attribute != rxHandle) return ATT_ERROR_WRITE_NOT_PERMITTED;
    for (uint16_t i = 0; i < size; ++i) {
        if (!parser.feed(buffer[i])) continue;
        if (!rx.push(parser.frame())) ++counters.rxDropped;
    }
    counters.rxHighWater = std::max(counters.rxHighWater, rx.size());
    return 0;
}

void sendOne(void*) {
    pending = false;
    if (!subscription || !tx.size()) return;
    const auto& frame = tx.front();
    const auto result = att_server_notify(connection, txHandle, frame.bytes.data(), frame.size);
    if (result == ERROR_CODE_SUCCESS) {
        lastSent = frame;
        tx.pop();
        return;
    }
    ++counters.notifyErrors;
    if (result != BTSTACK_ACL_BUFFERS_FULL && result != ERROR_CODE_CONTROLLER_BUSY) tx.pop();
}

bool enqueue(const std::string& id, const std::string& value, bool latest) {
    microblue::Frame frame;
    // The Arduino reference sends each frame in a single notification.
    if (!subscription || !microblue::encode(id, value, frame) ||
        frame.size + 3 > att_server_get_mtu(connection) ||
        !(latest ? tx.pushLatest(frame) : tx.push(frame))) {
        ++counters.txRejected;
        return false;
    }
    counters.txHighWater = std::max(counters.txHighWater, tx.size());
    return true;
}
}

bool MicroBlueManager::begin(const std::string& name) {
    if (owner || name.empty() || name.size() > 29 || cyw43_arch_init() != 0) return false;
    deviceName = name;
    l2cap_init();
    sm_init();
    sm_set_io_capabilities(IO_CAPABILITY_NO_INPUT_NO_OUTPUT);
    sm_set_authentication_requirements(0);
    att_server_init(profile_data, readAttribute, writeAttribute);
    att_server_register_packet_handler(handleEvent);
    hciEvents.callback = handleEvent;
    hci_add_event_handler(&hciEvents);
    sendRequest.callback = sendOne;
    owner = this;
    if (hci_power_control(HCI_POWER_ON) == 0) {
        log("BLE initialized");
        return true;
    }
    hci_remove_event_handler(&hciEvents);
    cyw43_arch_deinit();
    owner = nullptr;
    return false;
}

void MicroBlueManager::update() {
    if (owner != this) return;
    cyw43_arch_poll();
    if (subscription && tx.size() && !pending) {
        pending = true; // The callback can run synchronously.
        if (att_server_request_to_send_notification(&sendRequest, connection) != ERROR_CODE_SUCCESS) {
            pending = false;
            ++counters.notifyErrors;
        }
    }
}

bool MicroBlueManager::isConnected() const { return owner == this && connected(); }
bool MicroBlueManager::isReady() const { return isConnected() && subscription != 0; }
uint32_t MicroBlueManager::readyGeneration() const { return owner == this ? generation : 0; }
bool MicroBlueManager::available() const { return owner == this && rx.size() != 0; }
MicroBlueMessage MicroBlueManager::read() {
    if (!available()) return {};
    const auto& frame = rx.front();
    MicroBlueMessage result{std::string(frame.id()), std::string(frame.value())};
    rx.pop();
    return result;
}
bool MicroBlueManager::write(const std::string& id, const std::string& value) {
    return owner == this && enqueue(id, value, false);
}
bool MicroBlueManager::writeLatest(const std::string& id, const std::string& value) {
    return owner == this && enqueue(id, value, true);
}
MicroBlueStats MicroBlueManager::stats() const { return owner == this ? counters : MicroBlueStats{}; }
