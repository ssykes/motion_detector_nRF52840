/**
 * MASTER MOTION LOGGER v3.0 (System OFF Edition)
 */

#include "Config.h"
#include "PowerManager.h"
#include "Logger.h"
#include "BluetoothHandler.h"

// --- Global Variable Definitions ---
SdFat sd;
RTC_PCF8523 rtc;
BLEUart bleuart;
uint32_t bootTime = 0;

// Configuration defaults
float BATT_THRESHOLD = 3.40;
uint32_t PIR_DELAY_SECONDS = 15;
int32_t TZ_OFFSET_SECONDS = 0;
char TZ_MNEMONIC[5] = "UTC";
bool TEST_MODE_ACTIVE = false;
uint32_t BLUETOOTH_TIMEOUT = 15L;
uint8_t ACTIVE_START_HOUR = 8;
uint8_t ACTIVE_END_HOUR = 20;
bool PIR_CALIBRATION_MODE = false;
int8_t BLE_ADV_TX_POWER = 0;       // 0 dBm = ~10-20m range
int8_t BLE_CONNECTED_TX_POWER = 4; // +4 dBm = max range

// Variables that persist while the device is AWAKE
volatile bool motionFlag = false;
uint32_t lastBleActivity = 0;
uint32_t lastMotionEpoch = 0;  // RTC epoch time of last motion (survives sleep)
bool lastRecordedPinState = false; // To track changes (explicit initialization)

void isr() {
  motionFlag = true;
}

bool isBeyondPIRDelaySeconds() {
    uint32_t secondsSinceLastLog = rtc.now().unixtime() - lastMotionEpoch;
    // UNI_PRINTF("secondsSinceLastLog: %lu\r\n", secondsSinceLastLog);
    // delay(50);
    // UNI_PRINTF("PIR_DELAY_SECONDS: %lu\r\n", PIR_DELAY_SECONDS);
    // delay(50);
    return secondsSinceLastLog >= PIR_DELAY_SECONDS;
}

bool isWithinActiveWindow() {
  DateTime now = rtc.now();
  uint8_t h = now.hour();
  if (ACTIVE_START_HOUR < ACTIVE_END_HOUR) {
    return (h >= ACTIVE_START_HOUR && h < ACTIVE_END_HOUR);
  } else {
    return (h >= ACTIVE_START_HOUR || h < ACTIVE_END_HOUR);
  }
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(PIR_PIN, INPUT);

  bootTime = millis();
  lastBleActivity = bootTime;

  #if DEBUG
    Serial.begin(115200);
    // Short wait for Serial, but don't hang forever on battery
    unsigned long startWait = millis();
    while (!Serial && (millis() - startWait < 1000));
  #endif

  // Power up SD/RTC for entire awake cycle
  powerUpSD();

  // 1. Initialize RTC (needs SD power to be accessible)
  if (!rtc.begin()) {
    UNI_PRINTLN(F("RTC Not Found"));
  }

  // Give RTC time to stabilize after power-up (PCF8523 needs ~500ms)
  delay(500);

  // Check if RTC time is valid (year 2024-2030), otherwise reset to epoch
  DateTime now = rtc.now();
  if (now.year() < 2024 || now.year() > 2030) {
    UNI_PRINTLN(F("RTC time invalid, resetting to epoch"));
    rtc.adjust(DateTime(F("2025-01-01"), F("00:00:00")));
  }

  // 2. Load settings (Required for BATT_THRESHOLD and Active Window)
  loadSettingsFromSD();

  // 3. THE WAKE-UP EVENT
  // Since we woke up from System OFF, motion happened. Log it.
  if (isBeyondPIRDelaySeconds() && isWithinActiveWindow()) {
    logMotion();
    lastMotionEpoch = rtc.now().unixtime();  // Record motion timestamp
    saveSettingsToSD();  // Save lastMotionEpoch to persist across sleep
  }
  // logMotion();
  // lastMotionEpoch = rtc.now().unixtime();  // Record motion timestamp

  // 4. Initialize Bluetooth
  Bluefruit.configPrphBandwidth(BANDWIDTH_MAX);
  Bluefruit.begin();
  Bluefruit.setName("Printer MD");
  Bluefruit.setTxPower(BLE_ADV_TX_POWER);
  Bluefruit.Periph.setConnInterval(20, 40);

  bleuart.begin();
  delay(100);

  startAdvertising();

  // 5. Arm interrupt for motion that happens WHILE we are already awake
  attachInterrupt(digitalPinToInterrupt(PIR_PIN), isr, RISING);

  lastBleActivity = millis();
  UNI_PRINTLN(F("System Awake. Radio Active."));
  // NOTE: SD stays powered during entire awake cycle - don't call powerDownSD() here
}

void handleMotion() {
  uint32_t now = millis();
  lastBleActivity = now; // Reset sleep timer

  if (TEST_MODE_ACTIVE) {
    digitalWrite(LED_BUILTIN, HIGH);
    if (Bluefruit.connected()) UNI_PRINTLN(F("[TEST] Motion Detected"));
    delay(TEST_MODE_LED_BLINK_MS);
    digitalWrite(LED_BUILTIN, LOW);
  }

  // Check if enough time has passed since last motion log
  if (!TEST_MODE_ACTIVE) {
    if (isBeyondPIRDelaySeconds() && isWithinActiveWindow()) {
        logMotion();
        lastMotionEpoch = rtc.now().unixtime();  // Record motion timestamp
        saveSettingsToSD();  // Save lastMotionEpoch to persist across sleep
    }
  }

  // AM312 Lockout
  uint32_t lockoutStart = millis();
  while (digitalRead(PIR_PIN) == HIGH) {
    if (millis() - lockoutStart > PIR_LOCKOUT_TIMEOUT_MS) break;
    yield();
  }
}

void loop() {
  // Service BLE stack
  yield();

  // Get connection state (used by power management)
  bool isConnected = Bluefruit.connected();

#if DEBUG
  // Debug: Print connection state every 5 seconds
  static uint32_t lastDebugTime = 0;
  static bool wasConnected = false;

  if (millis() - lastDebugTime >= 5000) {
    lastDebugTime = millis();
    UNI_PRINTF("[DBG] Connected=%d, lastBleActivity=%lu, age=%lu\r\n",
               isConnected ? 1 : 0,
               (unsigned long)lastBleActivity,
               (unsigned long)(millis() - lastBleActivity));
    wasConnected = isConnected;
  }
#endif

  // Check battery level before any operations
  checkBatteryCritical();

  uint32_t now = millis();

  // Auto-ramp TX power when connected for stable connection
  static bool txPowerRamped = false;
  if (Bluefruit.connected() && !txPowerRamped) {
    Bluefruit.setTxPower(BLE_CONNECTED_TX_POWER);
    txPowerRamped = true;
  } else if (!Bluefruit.connected()) {
    txPowerRamped = false;  // Reset for next connection
  }

  // --- PIR CALIBRATION MONITOR ---
  if (PIR_CALIBRATION_MODE && Bluefruit.connected()) {
      bool currentPinState = digitalRead(PIR_PIN);

      if (currentPinState != lastRecordedPinState) {
          if (currentPinState == HIGH) {
              UNI_PRINTLN(F(">>> [CAL] PIN HIGH (Motion)"));
              digitalWrite(LED_BUILTIN, HIGH);
          } else {
              UNI_PRINTLN(F("--- [CAL] PIN LOW (Clear)"));
              digitalWrite(LED_BUILTIN, LOW);
          }
          lastRecordedPinState = currentPinState;
      }
  }

  // Handle subsequent motion while awake
  if (motionFlag) {
    handleMotion();
    motionFlag = false;
  }

  // Process Bluetooth commands
  processMenu();

  // POWER MANAGEMENT
  if (!isConnected) {
    uint32_t secondsSinceLastActivity = (now - lastBleActivity) / 1000L;
    uint32_t secondsSinceLastMotion = rtc.now().unixtime() - lastMotionEpoch;

#if DEBUG
    // Debug timeout values
    static uint32_t lastTimeoutDebug = 0;
    if (millis() - lastTimeoutDebug >= 3000) {
      lastTimeoutDebug = millis();
      UNI_PRINTF("[TMO] Age=%lus, Timeout=%us, Motion=%lus, PIR_Delay=%lus, Connected=%d\r\n",
                 secondsSinceLastActivity,
                 (unsigned int)BLUETOOTH_TIMEOUT,
                 secondsSinceLastMotion,
                 (unsigned long)PIR_DELAY_SECONDS,
                 isConnected ? 1 : 0);
    }
#endif

    // Only shut down if we aren't currently "expecting" a connection or have timed out
    // AND enough time has passed since last motion
    if ((!TEST_MODE_ACTIVE && secondsSinceLastMotion >= PIR_DELAY_SECONDS) ||
        (secondsSinceLastActivity > BLUETOOTH_TIMEOUT)) {

      UNI_PRINTLN(F("No connection. Returning to System OFF..."));

      Bluefruit.Advertising.stop();
      powerDownSD(); // Kills Pololu + Isolates Pins

      // Ensure the PIR pin is set to wake the chip from total shutdown
      pinMode(PIR_PIN, INPUT_SENSE_HIGH);

      delay(SERIAL_FLUSH_MS); // Small breath for serial to flush
      sd_power_system_off();
    }
  } else {
    // When connected, reset the activity timer so we get a fresh
    // BLUETOOTH_TIMEOUT period after disconnection before sleeping
    lastBleActivity = now;
  }
}
