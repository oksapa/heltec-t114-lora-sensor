# Project Context: Sea Temperature Node

## Overview
This project is a firmware implementation for a LoRaWAN/LoRa node monitoring sea temperature using a Heltec Mesh Node T114 (nRF52840). It reports temperature and battery voltage using a custom binary protocol.

## Technical Specifications

### Hardware
- **Board:** Heltec Mesh Node T114
- **Platform:** Nordic nRF52 (via PlatformIO)
- **Radio:** SX1262 (RadioLib)
- **Sensors:** 
    - DS18B20 (OneWire, Pin 8)
    - Battery Voltage (Resistor Divider 390k/100k, Pin 4/AIN2)

### ADC Configuration (Critical)
The ADC configuration was tuned to resolve stability issues:
- **Resolution:** 14-bit
- **Reference:** 3.0V Internal (`VBAT_AR_INTERNAL`) - *Note: Code explicitly calls `analogReference(VBAT_AR_INTERNAL)`.*
- **Acquisition Time:** 20µs (`SAADC_CH_CONFIG_TACQ_20us`) - *Set via direct register access in `setup()`.*
- **Multiplier:** 4.9 (Derived from resistor divider)
- **Averaging:** 10 samples with 1ms delay between reads.

### Protocol
Transitioned from JSON to a packed binary struct (10 bytes):
```cpp
struct __attribute__((packed)) Packet {
  uint16_t volts;   // mV
  int16_t temp;     // Deg C * 100
  uint16_t counter; // Rolling counter
  uint32_t mic;     // SipHash-2-4 (first 4 bytes)
};
```
- **Integrity:** SipHash-2-4 used for MIC.
- **Key:** Configurable 16-byte `SECRET_KEY` managed in `include/env.h` (git-ignored).

### Power Management
- **Strategy:** Deep sleep intervals of 30 minutes.
- **Current Implementation:** Uses `delay()` for timing due to FreeRTOS constraints with the Arduino nRF52 core.
- **Peripheral Control:** 
    - `VEXT_ENABLE` (Pin 21) controls external power.
    - `ADC_CTRL` (Pin 6) enables the voltage divider.
    - `radio.sleep()` called before wait loop.
    - `Serial.flush()` and `Serial.end()` used before wait loop.

## Recent Changes
1.  **Environment Configuration:** Moved `SECRET_KEY` configuration to `include/env.h` (excluded from git) to improve security. Created `include/env.h.example` as a template.
2.  **Fixed ADC Instability:** Implemented direct SAADC register configuration for 20µs acquisition time and added averaging.
3.  **Protocol Switch:** Moved from JSON to Binary Protocol to save airtime.
4.  **SipHash Integration:** Added `siphash` function and defined `Packet` structure.
5.  **Voltage Calculation:** Corrected divisor to 16383.0 (14-bit) and verified multiplier.

## Future Todos