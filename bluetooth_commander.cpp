// CET 2411 | Week 13 | Bluetooth Low Energy (BLE)
// Part I: Receive plain text in main() and echo it over BLE.
// Send one short plain-text message at a time (1 to 20 bytes).
// Part I uses the onboard radio with no external circuit.

#include <iostream>
#include <string>
#include "pico/stdlib.h"

using namespace std;

// Change this to your assigned group name (1 to 29 bytes).
#define COMMANDER_DEVICE_NAME "CET2411_01"

// Direct BLE declarations begin
bool initializeBluetooth();
void updateBluetooth();
bool messageAvailable();
string receiveMessage();
bool sendMessage(const string& text);
// Direct BLE declarations end

// Define LED class

int main()
{
    stdio_init_all();

    // BLE setup begin
    if (!initializeBluetooth())
    {
        cout << "Bluetooth initialization failed" << endl;
        return 1;
    }
    // BLE setup end

    // Create LED objects
    // Create input objects

    while (true)
    {
        // BLE loop begin
        updateBluetooth();
        // Receive text from browser
        // BLE loop end

        // Update LEDs
        // Read inputs and publish

        sleep_ms(1);
    }
}

// Direct BLE code begin
// Provided implementation: the application above calls these functions.
#include "pico/cyw43_arch.h"
#include "btstack.h"
#include "microblue_profile.h"  // Generated from microblue_profile.gatt

// ================================================================
// 1. Constants and shared variables
// ================================================================

const string deviceName = COMMANDER_DEVICE_NAME;
// Default Attribute Protocol (ATT) packet size is 23 bytes.
// Three bytes are needed for the operation and attribute handle.
const unsigned int maxMessageLength = 20;

// Attribute handles are local numerical identifiers in the GATT database.
// These SDK-generated constants identify our service's data endpoints.
const unsigned short nameHandle =
    ATT_CHARACTERISTIC_GAP_DEVICE_NAME_01_VALUE_HANDLE;
const unsigned short rxHandle =
    ATT_CHARACTERISTIC_19B10001_E8F2_537E_4F6C_D104768A1214_01_VALUE_HANDLE;
const unsigned short txHandle =
    ATT_CHARACTERISTIC_19B10002_E8F2_537E_4F6C_D104768A1214_01_VALUE_HANDLE;
const unsigned short subscriptionHandle =
    ATT_CHARACTERISTIC_19B10002_E8F2_537E_4F6C_D104768A1214_01_CLIENT_CONFIGURATION_HANDLE;

// The controller assigns this number when a client connects.
// The invalid value means that no client is connected.
unsigned short connectionHandle = HCI_CON_HANDLE_INVALID;

// True when the client has enabled notifications on TX.
bool subscribed = false;

// Latest received text and whether main() has read it yet.
string receivedText = "";
bool newMessage = false;

// Text most recently accepted for transmission; also readable on TX.
string outgoingText = "";

// True while BTstack has an outstanding request to call sendNotification().
// Prevents registering the same request twice.
bool notificationPending = false;

// BTstack records used to register our callback functions.
// They must remain in memory while Bluetooth is running.
btstack_packet_callback_registration_t eventRegistration = {};
btstack_context_callback_registration_t notificationRegistration = {};

// Advertising packet: each field starts with its length and type.
// 0x01 = flags; 0x06 = general discoverable, BLE only.
// 0x07 = complete list of 128-bit service UUIDs.
// The MicroBlue service UUID is stored least-significant byte first.
unsigned char advertisingData[] = {
    2, 0x01, 0x06,
    17, 0x07,
    0x14, 0x12, 0x8A, 0x76, 0x04, 0xD1, 0x6C, 0x4F,
    0x7E, 0x53, 0xF2, 0xE8, 0x00, 0x00, 0xB1, 0x19
};

// Advertising and scan response packets each hold up to 31 bytes.
// Use a separate scan response for the name, since the UUID takes space.
unsigned char scanResponse[31] = {};

// ================================================================
// 2. Advertising: announce the device to nearby clients
// ================================================================

void startAdvertising()
{
    unsigned int nameLength = deviceName.length();
    scanResponse[0] = nameLength + 1;  // Length includes the type byte
    scanResponse[1] = 0x09;            // Complete local name field

    for (unsigned int i = 0; i < nameLength; i++)
    {
        scanResponse[i + 2] = (unsigned char)deviceName[i];
    }

    // Advertising intervals use units of 0.625 ms (30 to 60 ms here).
    unsigned short minimumInterval = 48;
    unsigned short maximumInterval = 96;
    unsigned char advertisingType = 0;  // Connectable, undirected
    unsigned char addressType = 0;      // Public address type for peer
    unsigned char peerAddress[6] = {};   // Unused for undirected advertising
    unsigned char channels = 7;         // Use all three advertising channels
    unsigned char filterPolicy = 0;     // Accept all scan/connection requests

    // GAP = Generic Access Profile: discovery and connection procedures.
    gap_advertisements_set_params(minimumInterval, maximumInterval,
        advertisingType, addressType, peerAddress, channels, filterPolicy);
    gap_advertisements_set_data(sizeof(advertisingData), advertisingData);
    gap_scan_response_set_data(nameLength + 2, scanResponse);
    gap_advertisements_enable(1);

    cout << "Advertising: " << deviceName << endl;
}

// ================================================================
// 3. Connection events: BTstack calls this function automatically
// ================================================================

// packetType identifies the packet category; packet holds the event bytes.
// channel and size are required by the SDK signature but unused here.
void eventCallback(unsigned char packetType, unsigned short channel,
                   unsigned char* packet, unsigned short size)
{
    if (packetType != HCI_EVENT_PACKET)
        return;

    unsigned char eventType = hci_event_packet_get_type(packet);

    // HCI = Host Controller Interface. Wait until the controller is ready.
    if (eventType == BTSTACK_EVENT_STATE)
    {
        if (btstack_event_state_get_state(packet) == HCI_STATE_WORKING)
            startAdvertising();
    }
    else if (eventType == ATT_EVENT_CONNECTED)
    {
        connectionHandle = att_event_connected_get_handle(packet);
        cout << "Client connected" << endl;
    }
    else if (eventType == ATT_EVENT_DISCONNECTED)
    {
        connectionHandle = HCI_CON_HANDLE_INVALID;
        subscribed = false;
        notificationPending = false;
        receivedText = "";
        newMessage = false;
        outgoingText = "";

        cout << "Client disconnected" << endl;
        startAdvertising();
    }
}

// ================================================================
// 4. Read requests: return a value to the client
// ================================================================

// handle identifies the connection; attribute identifies the data item.
// offset is the starting byte. buffer and size describe the output area.
// Return the number of bytes available/copied, as required by BTstack.
unsigned short readCallback(unsigned short handle, unsigned short attribute,
                            unsigned short offset, unsigned char* buffer,
                            unsigned short size)
{
    // SDK helpers handle length queries, offsets and buffer limits.
    if (attribute == nameHandle)
    {
        return att_read_callback_handle_blob(
            (const unsigned char*)deviceName.c_str(),
            deviceName.length(), offset, buffer, size);
    }

    if (handle != connectionHandle)
        return 0;

    if (attribute == subscriptionHandle)
    {
        unsigned short configuration = 0;
        if (subscribed)
            configuration = 1;

        return att_read_callback_handle_little_endian_16(
            configuration, offset, buffer, size);
    }

    if (attribute == txHandle)
    {
        return att_read_callback_handle_blob(
            (const unsigned char*)outgoingText.c_str(),
            outgoingText.length(), offset, buffer, size);
    }

    return 0;
}

// ================================================================
// 5. Notifications: send the latest text when BTstack is ready
// ================================================================

// context is an optional SDK callback argument; we do not need it.
void sendNotification(void* context)
{
    notificationPending = false;

    // A client may have unsubscribed before this callback runs.
    if (!subscribed || connectionHandle == HCI_CON_HANDLE_INVALID)
        return;

    // Convert the string to a byte pointer and provide its byte count.
    const unsigned char* data = (const unsigned char*)outgoingText.c_str();
    unsigned short length = outgoingText.length();

    // ATT = Attribute Protocol. Send the TX value to the connected client.
    int result = att_server_notify(connectionHandle, txHandle, data, length);

    if (result == ERROR_CODE_SUCCESS)
        cout << "Sent: " << outgoingText << endl;
    else
        cout << "Notification failed: " << result << endl;
}

// ================================================================
// 6. Write requests: receive text or change the subscription
// ================================================================

// transaction describes the write procedure; offset is the byte position.
// buffer points to the bytes received; size is the number of bytes.
// Return 0 for success, or an ATT error code to reject a request.
int writeCallback(unsigned short handle, unsigned short attribute,
                  unsigned short transaction, unsigned short offset,
                  unsigned char* buffer, unsigned short size)
{
    // This example supports one client and ordinary, complete writes only.
    if (handle != connectionHandle)
        return ATT_ERROR_WRITE_NOT_PERMITTED;
    if (transaction != ATT_TRANSACTION_MODE_NONE)
        return ATT_ERROR_REQUEST_NOT_SUPPORTED;
    if (offset != 0)
        return ATT_ERROR_INVALID_OFFSET;

    // The Client Characteristic Configuration Descriptor (CCCD) controls
    // subscriptions. The browser writes a two-byte value: 0 = off, 1 = on.
    if (attribute == subscriptionHandle)
    {
        if (size != 2)
            return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;

        unsigned short configuration = little_endian_read_16(buffer, 0);
        if (configuration > 1)
            return ATT_ERROR_VALUE_NOT_ALLOWED;

        if (configuration == 1)
            subscribed = true;
        else
            subscribed = false;
        return 0;
    }

    if (attribute != rxHandle)
        return ATT_ERROR_WRITE_NOT_PERMITTED;
    if (size == 0 || size > maxMessageLength)
        return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;

    // Store one incoming message for main() to process.
    // Reject a second write until main() has retrieved the first one.
    if (newMessage)
        return ATT_ERROR_INSUFFICIENT_RESOURCES;

    receivedText = "";
    for (unsigned int i = 0; i < size; i++)
    {
        receivedText += (char)buffer[i];
    }
    newMessage = true;

    return 0;
}

// ================================================================
// 7. Initialize the Bluetooth hardware and software
// ================================================================

bool initializeBluetooth()
{
    // Ensure the name fits in the scan response array.
    if (deviceName.empty() || deviceName.length() > 29)
        return false;

    // Initialize the CYW43 wireless driver.
    if (cyw43_arch_init() != 0)
        return false;

    // L2CAP = Logical Link Control and Adaptation Protocol (data transport).
    l2cap_init();
    // SM = Security Manager (Bluetooth security procedures).
    sm_init();

    // profile_data is the generated GATT database in microblue_profile.h.
    // Register our read and write functions with the ATT server.
    att_server_init(profile_data, readCallback, writeCallback);

    // Register controller and ATT event handlers.
    eventRegistration.callback = eventCallback;
    hci_add_event_handler(&eventRegistration);
    att_server_register_packet_handler(eventCallback);

    // Register the notification callback to use for later send requests.
    notificationRegistration.callback = sendNotification;

    // Turn on the Bluetooth controller. Advertising starts in eventCallback.
    if (hci_power_control(HCI_POWER_ON) != 0)
    {
        cyw43_arch_deinit();
        return false;
    }
    return true;
}
// ================================================================
// 8. Provided functions used by the student application
// ================================================================

void updateBluetooth()
{
    cyw43_arch_poll();
}

bool messageAvailable()
{
    return newMessage;
}

string receiveMessage()
{
    newMessage = false;
    return receivedText;
}

// A true result means BTstack accepted the request.
// This introductory example accepts one pending notification at a time.
bool sendMessage(const string& text)
{
    if (connectionHandle == HCI_CON_HANDLE_INVALID || !subscribed)
        return false;
    if (notificationPending)
        return false;
    if (text.empty() || text.length() > maxMessageLength)
        return false;

    outgoingText = text;
    notificationPending = true;
    int result = att_server_request_to_send_notification(
        &notificationRegistration, connectionHandle);

    if (result != ERROR_CODE_SUCCESS)
    {
        notificationPending = false;
        return false;
    }
    return true;
}
// Direct BLE code end
