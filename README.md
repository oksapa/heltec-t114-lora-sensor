# Sea Temperature Node (Firmware v3)

A LoRa-enabled remote sensor node designed to monitor sea temperature, built on the Heltec Mesh Node T114 (nRF52840 + SX1262). This project uses a custom binary protocol with cryptographic integrity checks (SipHash) and is optimized for low-power operation.

## Hardware

*   **Microcontroller:** Heltec Mesh Node T114 (Nordic nRF52840)
*   **LoRa Module:** Semtech SX1262 (Onboard)
*   **Temperature Sensor:** DS18B20 Waterproof Probe (OneWire)
    *   Data Pin: GPIO 8
*   **Battery Monitoring:**
    *   Voltage Divider: 390kΩ / 100kΩ
    *   ADC Pin: GPIO 4 (AIN2)
    *   Control Pin: GPIO 6 (ADC_CTRL)

## Software Configuration

*   **Framework:** Arduino (via PlatformIO)
*   **LoRa Library:** RadioLib
*   **LoRa Parameters:**
    *   Frequency: 868.525 MHz
    *   Bandwidth: 125 kHz
    *   Spreading Factor: 12 (SF12)
    *   Coding Rate: 4/5
    *   Output Power: **22 dBm (Max)**
    *   Current Limit: **140 mA (Max for SX1262)**
*   **ADC Configuration:**
    *   Resolution: 14-bit
    *   Reference Voltage: 3.0V Internal (`AR_INTERNAL_3_0`)
    *   Sample Time: 20µs (`SAADC_CH_CONFIG_TACQ_20us`)
    *   Oversampling: Software averaging of 10 samples
*   **Sleep Mode:** **5-minute intervals** (currently implemented via `delay` with radio sleep and peripheral shutdown; full `System OFF` pending FreeRTOS integration).

## Binary Protocol

Data is transmitted as a packed binary structure to minimize airtime and power usage.

### Packet Structure (10 Bytes)

| Field | Type | Description |
| :--- | :--- | :--- |
| `volts` | `uint16_t` | Battery voltage in millivolts (e.g., 4200 for 4.2V) |
| `temp` | `int16_t` | Temperature in Celsius * 100 (e.g., 2550 for 25.50°C) |
| `counter` | `uint16_t` | Incremental packet counter |
| `mic` | `uint32_t` | Message Integrity Code (First 4 bytes of SipHash-2-4) |

### Airtime & Duty Cycle

*   **Total Airtime:** ~1.25 seconds per packet.
*   **Duty Cycle:** ~0.41% (Legal limit in EU868 G1 band is 1.0%).
*   **Min Interval (Legal):** ~126 seconds.

### Security

*   **Algorithm:** SipHash-2-4
*   **Input:** First 6 bytes of the packet (`volts` + `temp` + `counter`)
*   **Key:** Configurable 16-byte `SECRET_KEY` (managed via `include/env.h`)

## Installation

1.  **Prerequisites:**
    *   Visual Studio Code with PlatformIO extension.
    *   Nordic nRF52 Platform installed in PlatformIO.

2.  **Configuration:**
    *   Copy `include/env.h.example` to `include/env.h`.
    *   Edit `include/env.h` and replace the `SECRET_KEY_BYTES` with your 16-byte secret key.

3.  **Build & Upload:**
    *   Open the project in VS Code.
    *   Connect the Heltec T114 via USB.
    *   Run the `PlatformIO: Upload` task.

4.  **Monitoring:**
    *   Use the Serial Monitor (baud rate 115200) to view debug output, including sensor readings and hexadecimal packet dumps.
