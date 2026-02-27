#ifndef CONFIG_H
#define CONFIG_H

#include <bluefruit.h>
#include <SdFat.h>
#include <RTClib.h>

// --- Debugging ---
// Set DEBUG to 1 to enable Serial output for debugging
// Set DEBUG to 0 for production (BLE-only output)
// Note: DEBUG controls whether Serial.begin() is called in setup(),
//       not whether the UNI_* macros output to Serial.
#define DEBUG 0

// --- Unified Output (Serial + Bluetooth) ---
// These macros safely handle output to Serial and/or BLE UART
// - Always checks connection status at runtime
// - Safe to call even if BLE/Serial not yet initialized
// - Serial output requires Serial.begin() to be called in setup()
// - BLE output requires Bluefruit.connected()

#define UNI_PRINT(x) do { \
  if(Serial) Serial.print(x); \
  if(Bluefruit.connected()) bleuart.print(x); \
} while(0)

#define UNI_PRINTLN(x) do { \
  if(Serial) Serial.println(x); \
  if(Bluefruit.connected()) bleuart.println(x); \
} while(0)

#define UNI_PRINTF(...) do { \
  if(Serial) Serial.printf(__VA_ARGS__); \
  if(Bluefruit.connected()) bleuart.printf(__VA_ARGS__); \
} while(0)

#define UNI_WRITE(buf, len) do { \
  if(Serial) Serial.write(buf, len); \
  if(Bluefruit.connected()) bleuart.write(buf, len); \
} while(0)

// --- Hardware Feature Toggles ---
#define USE_MOSFET_GATING 1  

// --- Hardware Pins ---
#define PIR_PIN          11   
#define SD_CS            10  
#define POWER_GATE_PIN   5   
#define VBAT_PIN         A6  
#define RTC_INT_PIN      6   

// --- File System Settings ---
#define LOG_FILE_NAME      "log.txt"
#define OLD_LOG_FILE_NAME  "old_log.txt"
#define SETTINGS_FILE_NAME "settings.txt"
static const uint32_t SD_SPEED = SD_SCK_MHZ(10);

// --- Timing Constants (ms) ---
// Time to wait for SD card power rail to stabilize after enabling MOSFET
#define SD_POWER_STABILIZE_MS 50

// Time to wait for serial buffer to flush before entering deep sleep
#define SERIAL_FLUSH_MS 10

// Time to wait for BLE advertising to initialize before checking status
#define BLE_ADVERTISING_START_MS 20

// Duration of LED blink in test mode (visual feedback for motion detected)
#define TEST_MODE_LED_BLINK_MS 50

// Maximum time to wait for PIR sensor to return to LOW state during lockout
// Prevents infinite loop if sensor gets stuck
#define PIR_LOCKOUT_TIMEOUT_MS 5000

// --- BLE Advertising Parameters ---
// Advertising interval range (in 0.625ms units): 32 = 20ms, 244 = 152.5ms
#define BLE_ADV_INTERVAL_MIN    32
#define BLE_ADV_INTERVAL_MAX    244
// Fast advertising timeout (seconds)
#define BLE_ADV_FAST_TIMEOUT    30

// --- BLE TX Power Settings ---
// TX power during advertising (lower = less range, more battery)
// Options: 4 (max), 0, -4, -8, -12, -20 (min)
extern int8_t BLE_ADV_TX_POWER;
// TX power once connected (higher = more stable connection)
extern int8_t BLE_CONNECTED_TX_POWER;

// --- Global Externs ---
extern float BATT_THRESHOLD;
extern uint32_t PIR_DELAY_SECONDS;
extern int32_t TZ_OFFSET_SECONDS; 
extern char TZ_MNEMONIC[5];
extern bool TEST_MODE_ACTIVE;
extern uint32_t BLUETOOTH_TIMEOUT; // Renamed for consistency with your menu
extern uint8_t ACTIVE_START_HOUR;
extern uint8_t ACTIVE_END_HOUR;
extern bool PIR_CALIBRATION_MODE;

extern uint32_t bootTime;
// These are the only two volatile variables we need while awake
extern volatile bool motionFlag;
extern uint32_t lastBleActivity;
// Last motion timestamp - persists across sleep via settings file
extern uint32_t lastMotionEpoch;

// Forward Declarations
extern void isr(); 
bool isWithinActiveWindow();
void handleMotion();

// Shared Hardware Objects
extern SdFat sd;
extern RTC_PCF8523 rtc;
extern BLEUart bleuart;

#endif