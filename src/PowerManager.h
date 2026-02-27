#ifndef POWERMANAGER_H
#define POWERMANAGER_H

#include "Config.h"

/**
 * powerUpSD()
 */
inline void powerUpSD() {
#if USE_MOSFET_GATING
  pinMode(POWER_GATE_PIN, OUTPUT);
  digitalWrite(POWER_GATE_PIN, HIGH);  // Pololu ON
  delay(SD_POWER_STABILIZE_MS);        // Stabilize power rail
#endif

  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH);

  // Initialize using your defined SD_SPEED
  if (!sd.begin(SD_CS, SD_SPEED)) {
    UNI_PRINTLN(F("SD Init Failed"));
  }
}

inline void powerDownSD() {
#if USE_MOSFET_GATING
  // 1. Set SPI pins to INPUT to prevent leakage/ghost-powering
  // These constants are built into the nRF52 board definition
  pinMode(SD_CS, INPUT);
  pinMode(PIN_SPI_MOSI, INPUT);
  pinMode(PIN_SPI_SCK, INPUT);
  pinMode(PIN_SPI_MISO, INPUT);

  // 2. Kill the power
  digitalWrite(POWER_GATE_PIN, LOW);   // Pololu OFF
  
  // Note: We leave POWER_GATE_PIN as OUTPUT/LOW to hold the switch off
#endif
}

/**
 * readBatteryVoltageRaw()
 * Reads a single raw voltage sample from the battery ADC.
 * Internal helper function - use getBatteryVoltage() for averaged readings.
 */
float readBatteryVoltageRaw() {
  analogReadResolution(12);
  analogReference(AR_INTERNAL_3_0);

  int rawRead = analogRead(VBAT_PIN);
  return (rawRead * 6.0) / 4095.0;
}

float getBatteryVoltage() {
  float runningTotal = 0;
  for(int i = 0; i < 10; i++) {
    runningTotal += readBatteryVoltageRaw();
    delay(5);
  }
  return runningTotal / 10.0;
}

/**
 * Helper: Validate TX power value
 * Returns true if valid, false otherwise
 * Valid values: 4, 0, -4, -8, -12, -20
 */
inline bool isValidTxPower(int8_t power) {
  return (power == 4 || power == 0 || power == -4 || 
          power == -8 || power == -12 || power == -20);
}

/**
 * saveSettingsToSD()
 * NOTE: Caller must ensure SD is powered up before calling!
 */
inline void saveSettingsToSD() {
  File file = sd.open(SETTINGS_FILE_NAME, O_WRITE | O_CREAT | O_TRUNC);
  if (file) {
    // Format: PIR_DELAY,TZ_OFFSET,TZ_MNEMONIC,TEST_MODE,BATT_THRESHOLD,BLE_TIMEOUT,ACTIVE_START,ACTIVE_END,PIR_CAL,BLE_ADV_TX,BLE_CONN_TX,LAST_MOTION_EPOCH
    file.printf("%u,%ld,%s,%d,%.2f,%u,%u,%u,%d,%d,%d,%lu\n",
            PIR_DELAY_SECONDS, TZ_OFFSET_SECONDS, TZ_MNEMONIC,
            TEST_MODE_ACTIVE ? 1 : 0, BATT_THRESHOLD, BLUETOOTH_TIMEOUT,
            ACTIVE_START_HOUR, ACTIVE_END_HOUR, PIR_CALIBRATION_MODE,
            BLE_ADV_TX_POWER, BLE_CONNECTED_TX_POWER,
            (unsigned long)lastMotionEpoch);
    file.close();
  } else {
    UNI_PRINTLN(F("Error: Could not save settings."));
  }
}

/**
 * loadSettingsFromSD()
 * Supports both old format (9 fields), new format (11 fields with TX power),
 * and latest format (12 fields with lastMotionEpoch)
 * NOTE: Caller must ensure SD is powered up before calling!
 */
inline void loadSettingsFromSD() {
  File file = sd.open(SETTINGS_FILE_NAME, FILE_READ);

  if (file && file.size() > 0) {
    char buf[128];
    int n = file.fgets(buf, sizeof(buf));
    file.close();

    if (n > 0) {
      // Make a copy for counting fields
      char bufCopy[128];
      strncpy(bufCopy, buf, sizeof(bufCopy));

      // Count comma-separated fields
      int fieldCount = 1;  // At least 1 field
      for (char* p = buf; *p; p++) {
        if (*p == ',') fieldCount++;
      }

      char* token = strtok(buf, ",");
      if (token) PIR_DELAY_SECONDS = strtoul(token, NULL, 10);

      token = strtok(NULL, ",");
      if (token) TZ_OFFSET_SECONDS = strtol(token, NULL, 10);

      token = strtok(NULL, ",");
      if (token) {
        strncpy(TZ_MNEMONIC, token, 3);  // Max 3 chars + null terminator
        TZ_MNEMONIC[3] = '\0';           // Ensure null termination
      }

      token = strtok(NULL, ",");
      if (token) TEST_MODE_ACTIVE = (atoi(token) == 1);

      token = strtok(NULL, ",");
      if (token) BATT_THRESHOLD = atof(token);

      token = strtok(NULL, ",");
      if (token) BLUETOOTH_TIMEOUT = strtoul(token, NULL, 10);

      token = strtok(NULL, ",");
      if (token) ACTIVE_START_HOUR = (uint8_t)atoi(token);

      token = strtok(NULL, ",");
      if (token) ACTIVE_END_HOUR = (uint8_t)atoi(token);

      token = strtok(NULL, ",");
      if (token) PIR_CALIBRATION_MODE = (atoi(token) == 1);

      // Fields 10-11: TX power (new format only)
      if (fieldCount >= 11) {
        token = strtok(NULL, ",");
        if (token) {
          BLE_ADV_TX_POWER = (int8_t)atoi(token);
          if (!isValidTxPower(BLE_ADV_TX_POWER)) BLE_ADV_TX_POWER = 0;
        }
        token = strtok(NULL, ",");
        if (token) {
          BLE_CONNECTED_TX_POWER = (int8_t)atoi(token);
          if (!isValidTxPower(BLE_CONNECTED_TX_POWER)) BLE_CONNECTED_TX_POWER = 4;
        }
      } else {
        // Old format (9 fields) - use defaults
        BLE_ADV_TX_POWER = 0;
        BLE_CONNECTED_TX_POWER = 4;
      }
      
      // Field 12: lastMotionEpoch (latest format)
      if (fieldCount >= 12) {
        token = strtok(NULL, ",");
        if (token) lastMotionEpoch = strtoul(token, NULL, 10);
      }
    }
  } else {
    // No settings file - use defaults
    BLE_ADV_TX_POWER = 0;
    BLE_CONNECTED_TX_POWER = 4;
  }
}

/**
 * startAdvertising()
 */
inline void startAdvertising() {
  Bluefruit.Advertising.stop();
  Bluefruit.Advertising.clearData();
  Bluefruit.ScanResponse.clearData();

  Bluefruit.Advertising.setInterval(BLE_ADV_INTERVAL_MIN, BLE_ADV_INTERVAL_MAX);
  Bluefruit.Advertising.setFastTimeout(BLE_ADV_FAST_TIMEOUT);
  Bluefruit.Advertising.restartOnDisconnect(true);

  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addTxPower();
  Bluefruit.Advertising.addService(bleuart);
  Bluefruit.ScanResponse.addName();

  delay(BLE_ADVERTISING_START_MS);
  bool advStarted = Bluefruit.Advertising.start(0);
  UNI_PRINTF("Advertising start: %s\r\n", advStarted ? "OK" : "FAILED");
  if (advStarted) {
    UNI_PRINTLN(F("Bluetooth Active"));
  }
}


/**
 * checkBatteryCritical()
 */
inline void checkBatteryCritical() {
  static uint8_t lowBattCount = 0; 
  float currentV = getBatteryVoltage();

  if (currentV < 0.5) return; 

  if (currentV < BATT_THRESHOLD) {
    lowBattCount++;
    if (lowBattCount >= 10) {
      UNI_PRINTLN(F("CRITICAL BATTERY: SYSTEM OFF"));
      Bluefruit.Advertising.stop();
      powerDownSD();
      sd_power_system_off();
    }
  } else {
    lowBattCount = 0;
  }
}

#endif