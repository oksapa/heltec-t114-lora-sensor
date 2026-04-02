#include "env.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <DallasTemperature.h>
#include <OneWire.h>
#include <RadioLib.h>
#include <SPI.h>

// --- Binary Protocol Definitions ---
struct __attribute__((packed)) Packet {
  uint16_t volts; // Voltage in millivolts
  int16_t temp;   // Temperature scaled by 100
  uint16_t counter;
  uint32_t mic;
};

const uint8_t SECRET_KEY[16] = {SECRET_KEY_BYTES};

extern "C" int siphash(const void *in, const size_t inlen, const void *k,
                       uint8_t *out, const size_t outlen);

uint16_t packet_counter = 0;

// --- Pin Definitions for Heltec T114 from variant file ---
#define VEXT_ENABLE 21
#define LORA_CS 24
#define LORA_DIO1 20
#define LORA_BUSY 17
#define LORA_RESET 25
#define LORA_SPI_MISO 23
#define LORA_SPI_MOSI 22
#define LORA_SPI_SCK 19
#define ONE_WIRE_BUS 8
#define ADC_CTRL 6
#define BATTERY_PIN 4
#define ADC_MULTIPLIER 4.9F
#define AREF_VOLTAGE 3.0F

// --- LoRa Configuration Parameters ---
#define LORA_FREQUENCY 868.525F
#define LORA_BANDWIDTH 125.0F
#define LORA_SPREADING_FACTOR 12 // Long range
#define LORA_CODING_RATE 5       // Long range (4/5)
#define LORA_SYNC_WORD 0x14
#define LORA_OUTPUT_POWER 22 // Max power
#define LORA_PREAMBLE 16

// --- Other Constants ---
#define DEEP_SLEEP_SECONDS (5 * 60) // 5 minutes
#define LOOP_DELAY_MS (DEEP_SLEEP_SECONDS * 1000)
#define JSON_PAYLOAD_SIZE 200
#define ID_NODE "SEA01"
#define KEY_PAYLOAD "CHANGE_ME"

// --- Global Objects ---
SPIClass lora_spi(NRF_SPIM0, LORA_SPI_MISO, LORA_SPI_SCK, LORA_SPI_MOSI);
SX1262 radio = new Module(LORA_CS, LORA_DIO1, LORA_RESET, LORA_BUSY, lora_spi);
OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);

void setup() {
  // --- IMPORTANT: Disable NFC to prevent spurious wake-ups if pins are
  // floating --- This involves writing to UICR, which requires specific NVMC
  // access. Only attempt if NFCPINS are not already set to Disconnected.
  if ((NRF_UICR->NFCPINS & UICR_NFCPINS_PROTECT_Msk) ==
      0) {                                  // Check if not already disconnected
    NRF_NVMC->CONFIG = NVMC_CONFIG_WEN_Wen; // Enable write access to NVMC
    while (NRF_NVMC->READY == NVMC_READY_READY_Busy)
      ;                    // Wait for NVMC to be ready
    NRF_UICR->NFCPINS = 1; // Disconnect NFC pins
    while (NRF_NVMC->READY == NVMC_READY_READY_Busy)
      ; // Wait for NVMC to be ready
    NRF_NVMC->CONFIG =
        NVMC_CONFIG_WEN_Ren; // Re-enable read-only access to NVMC
    while (NRF_NVMC->READY == NVMC_READY_READY_Busy)
      ; // Wait for NVMC to be ready
  }

  pinMode(VEXT_ENABLE, OUTPUT);
  digitalWrite(VEXT_ENABLE, HIGH);
  delay(300);

  Serial.begin(115200);
  while (!Serial && millis() < 2000)
    ;
  Serial.println("\n--- Sea Temperature Node (Final Firmware v3) ---");

  lora_spi.begin();

  // --- Radio Initialization (User's working sequence) ---
  Serial.print("[SX1262] Initializing ... ");
  // Using the comprehensive begin() call from user's working configuration
  int state = radio.begin(LORA_FREQUENCY, LORA_BANDWIDTH, LORA_SPREADING_FACTOR,
                          LORA_CODING_RATE, LORA_SYNC_WORD, LORA_OUTPUT_POWER,
                          LORA_PREAMBLE, 1.8, false);
  if (state != RADIOLIB_ERR_NONE) {
    Serial.print(F("failed, code "));
    Serial.println(state);
    while (true)
      ;
  }
  Serial.println(F("success!"));

  Serial.print(F("[SX1262] Setting hardware-specific parameters ... "));
  state = radio.setDio2AsRfSwitch(true); // RF Switch control
  if (state == RADIOLIB_ERR_NONE) {
    state = radio.setCurrentLimit(140.0); // Max current for 22dBm
  }
  if (state != RADIOLIB_ERR_NONE) {
    Serial.print(F("failed, code "));
    Serial.println(state);
    while (true)
      ;
  }
  Serial.println(F("success!"));

  sensors.begin();
  analogReference(VBAT_AR_INTERNAL);
  analogReadResolution(14);

  Serial.println("Setup complete. Ready to transmit.");
  delay(100);
}

void loop() {

  Serial.begin(115200);
  Serial.println("\n--- Wakeup Cycle Start ---");

  oneWire.begin(ONE_WIRE_BUS);
  // Note: The -127 temperature reading indicates the sensor is not connected or
  // faulty.
  sensors.requestTemperatures();
  // Wait for conversion (~750ms for 12-bit).
  // This is an active wait (System ON, ~mA) not Deep Sleep, but negligible with
  // solar.
  delay(1000);
  float temperatureC = sensors.getTempCByIndex(0);
  Serial.print("Temperature: ");
  Serial.println(temperatureC);
  pinMode(ONE_WIRE_BUS, OUTPUT);
  digitalWrite(ONE_WIRE_BUS, HIGH);

  // ADC
  analogSampleTime(SAADC_CH_CONFIG_TACQ_20us);
  pinMode(ADC_CTRL, OUTPUT);
  digitalWrite(ADC_CTRL, HIGH);
  delay(10);

  uint32_t adcSum = 0;
  for (int i = 0; i < 10; i++) {
    adcSum += analogRead(BATTERY_PIN);
    delay(1); // Small delay between readings
  }
  uint16_t adcValue = adcSum / 10;

  digitalWrite(ADC_CTRL, LOW);
  float voltage = ((float)adcValue / 16383.0F) * AREF_VOLTAGE * ADC_MULTIPLIER;
  Serial.print("Battery Voltage: ");
  Serial.println(voltage);

  // Binary Message generation
  Packet packet;
  packet.volts =
      (uint16_t)(voltage *
                 1000); // Convert float voltage to millivolts (uint16_t)
  packet.temp = (int16_t)(temperatureC *
                          100); // Convert float temp to int16_t scaled x100
  packet.counter = packet_counter++; // Assign and increment counter

  // Calculate MIC
  uint64_t mic_out_64; // siphash requires 8 (or 16) bytes output
  siphash((uint8_t *)&packet, 6, SECRET_KEY, (uint8_t *)&mic_out_64,
          sizeof(mic_out_64));       // Hash first 6 bytes
  packet.mic = (uint32_t)mic_out_64; // Use first 4 bytes as uint32_t MIC

  Serial.print("TX Packet (volts_mV: ");
  Serial.print(packet.volts);
  Serial.print(", temp_x100: ");
  Serial.print(packet.temp);
  Serial.print(", counter: ");
  Serial.print(packet.counter);
  Serial.print(", mic: ");
  Serial.print(packet.mic, HEX);
  Serial.println(")");

  // Package transmission
  Serial.print("[SX1262] Transmitting packet ... ");
  int state = radio.transmit((uint8_t *)&packet,
                             sizeof(packet)); // Transmit binary packet
  if (state == RADIOLIB_ERR_NONE) {
    Serial.println(F("success!"));
  } else {
    Serial.print(F("failed, code "));
    Serial.println(state);
  }

  radio.sleep();

  // Wait for 5 minutes before the next cycle
  Serial.print("Entering delay for 5 minutes (");
  Serial.print(LOOP_DELAY_MS / 1000UL / 60);
  Serial.println(" minutes)...");
  Serial.flush();
  Serial.end();
  delay(LOOP_DELAY_MS);
  // delay(500);
}