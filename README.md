Bluetooth Commander

Project starter files. To complete the project add the code as instructed by the lecture slides. In Stage 1, students use the Pico 2 W and City Tech BLE Connect to send and echo plain text over Bluetooth Low Energy. In Stage 2, they edit the same program to control LEDs and display button and potentiometer readings in MicroBlue.

## Student files

Generate a **Pico 2 W** C++ project named **bluetooth_commander** in VS Code with a USB console. Copy the following files into the generated project:

- `bluetooth_commander.cpp`
- `btstack_config.h` and `microblue_profile.gatt`
- `microblue.h`, `microblue.cpp`, `microblue_protocol.h`, and `microblue_protocol.cpp`
- `timer.h`, `button.h`, `LED.h` and `potentiometer.h` 
- `THIRD_PARTY_NOTICES.md`



For Stage 1, open [City Tech BLE Connect](https://quantsignals.github.io/ble/) in Chrome or Edge. Connect to the Pico, subscribe to TX, and send `Hello Pico` to RX in **Plain text (HM-10)** mode. For Stage 2, disconnect the browser and follow the instructions on the slides on how to set up the MicroBlue app.

## Circuit

| Component | Pico 2 W pin |
|---|---|
| Red LED through a series resistor | GP5 |
| Yellow LED through a series resistor | GP10 |
| Green LED through a series resistor, hardware PWM | GP15 |
| Pushbutton to ground, internal pull-up | GP16 |
| Potentiometer wiper | GP26 / ADC0 |
| Potentiometer outer terminals | 3V3 and GND |

The [wiring diagram](diagram.json) shows the complete circuit. Stage 1 uses only the Pico and USB connection.

## Building the project

```sh
cmake -S . -B build -G Ninja -DPICO_BOARD=pico2_w
cmake --build build
```

