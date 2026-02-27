#ifndef LOGGER_H
#define LOGGER_H

#include "Config.h"
#include "PowerManager.h"

// --- Analytics: Average Events Per Day ---
// NOTE: Caller must ensure SD is powered up before calling!
inline float getAvgEvents() {
  File f = sd.open(LOG_FILE_NAME);

  if (!f) {
    return 0;
  }

  uint32_t first = 0, last = 0, count = 0;
  char line[80];

  while (f.fgets(line, sizeof(line)) > 0) {
    if (isDigit(line[0])) {
      char* commaPtr = strchr(line, ',');
      if (commaPtr) {
        *commaPtr = '\0';
        uint32_t ts = strtoul(line, NULL, 10);
        if (first == 0) first = ts;
        last = ts;
        count++;
      }
    }
    yield(); // Keep BLE alive during long reads
  }
  f.close();

  if (count < 3) return 0;
  float days = (float)(last - first) / 86400.0;
  return (days < 0.1) ? 0 : (count / days);
}

// --- Command '1': Status Report ---
inline void displayStatus() {
  UNI_PRINTLN(F("\n--- SYSTEM STATUS ---"));

  float vbat = getBatteryVoltage();
  float percentage = (vbat - 3.4) / (4.2 - 3.4) * 100.0;
  if (percentage > 100.0) percentage = 100.0;
  if (percentage < 0.0) percentage = 0.0;

  if (percentage <= 15.0) {
    UNI_PRINTLN(F("!!! WARNING: BATTERY CRITICAL (<15%) !!!"));
  }

  UNI_PRINTF("Battery: %.2fV (%.0f%%)\n", vbat, percentage);
  UNI_PRINTF("Threshold: %.2fV\n", BATT_THRESHOLD);
  UNI_PRINTF("PIR Delay: %lus\n", PIR_DELAY_SECONDS);
  UNI_PRINTF("TZ: %s (%ld offset)\n", TZ_MNEMONIC, TZ_OFFSET_SECONDS);
  UNI_PRINTF("BLE Timeout: %us\n", BLUETOOTH_TIMEOUT);
  UNI_PRINTF("Window: %02d:00 - %02d:00\n", ACTIVE_START_HOUR, ACTIVE_END_HOUR);
  UNI_PRINTF("Test Mode: %s\n", TEST_MODE_ACTIVE ? "ON" : "OFF");
  UNI_PRINTF("PIR Calibration Mode: %s\n", PIR_CALIBRATION_MODE ? "ON" : "OFF");
  UNI_PRINTF("BLE TX Power: Adv=%ddBm, Conn=%ddBm\n", BLE_ADV_TX_POWER, BLE_CONNECTED_TX_POWER);
  UNI_PRINTF("Avg Events/Day: %.1f\n", getAvgEvents());
}

// --- Command '2': Full Log Dump ---
// NOTE: Caller must ensure SD is powered up before calling!
inline void dumpLogs() {
  File f = sd.open(LOG_FILE_NAME);
  if (f) {
    uint8_t buffer[247];
    while (f.available()) {
      int n = f.read(buffer, sizeof(buffer));
      UNI_WRITE(buffer, n);             // Use unified output (Serial + BLE)
      yield();
    }
    f.close();
  } else {
    UNI_PRINTLN(F("No log file."));
  }
}

// --- Command '4': Recent Log Dump ---
// Dumps the last ~3000 bytes of the log file (approx. 30 recent entries).
// Used for quick status checks without transferring the entire log.
// NOTE: Caller must ensure SD is powered up before calling!
inline void dumpRecentLogs() {
  File f = sd.open(LOG_FILE_NAME);          // Open log file for reading
  if (f) {
    uint32_t fileSize = f.size();           // Get total file size in bytes
    
    // Calculate read start position: last 3000 bytes (or 0 if file is smaller)
    uint32_t offset = (fileSize > 3000) ? (fileSize - 3000) : 0;
    
    f.seek(offset);                         // Seek to calculated start position
    
    // If we seeked mid-file, we may have landed in the middle of a log entry.
    // Read and discard the partial line so output starts with a complete entry.
    if (offset > 0) {
      char dummy[100];                      // Buffer for partial line (max ~100 chars)
      f.fgets(dummy, sizeof(dummy));        // Discard partial line, align to next full line
    }
    
    uint8_t buffer[247];                    // Read buffer (fits BLE MTU efficiently)
    while (f.available()) {                 // Read remaining file content
      int n = f.read(buffer, sizeof(buffer));
      UNI_WRITE(buffer, n);                 // Use unified output (Serial + BLE)
      yield();                              // Keep BLE connection alive during transfer
    }
    f.close();                              // Close file handle
  }
}

// --- Analytics: Hourly Heatmap ---
// NOTE: Caller must ensure SD is powered up before calling!
inline void runHourlyAnalytics(SdFat& sdRef) {
  UNI_PRINTLN(F("\n--- HOURLY HEATMAP ---"));
  uint16_t bins[24] = { 0 };
  File f = sdRef.open(LOG_FILE_NAME);
  if (f) {
    char line[80];
    while (f.fgets(line, sizeof(line)) > 0) {
      int commas = 0;
      char* p = line;
      while (*p && commas < 3) {
        if (*p == ',') commas++;
        p++;
      }
      if (commas == 3 && isDigit(*p)) {
        int hr = (p[0] - '0') * 10 + (p[1] - '0');
        if (hr >= 0 && hr < 24) bins[hr]++;
      }
      yield();
    }
    f.close();
    for (int i = 0; i < 24; i++) {
      UNI_PRINTF("%02d:00 | ", i);
      int stars = bins[i] / 5; // One star per 5 events
      for (int d = 0; d < stars; d++) UNI_PRINT("*");
      UNI_PRINTF(" (%u)\n", bins[i]);
    }
  }
}

// --- Analytics: Weekly Activity ---
// NOTE: Caller must ensure SD is powered up before calling!
inline void runLifespanAnalytics(SdFat& sdRef) {
  UNI_PRINTLN(F("\n--- WEEKLY ACTIVITY ---"));
  const char* days[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
  uint16_t counts[7] = { 0 };
  File f = sdRef.open(LOG_FILE_NAME);
  if (f) {
    char line[80];
    while (f.fgets(line, sizeof(line)) > 0) {
      char* p = strchr(line, ',');
      if (p) p = strchr(p + 1, ',');
      if (p) {
        p++;
        for (int i = 0; i < 7; i++) {
          if (strncmp(p, days[i], 3) == 0) {
            counts[i]++;
            break;
          }
        }
      }
      yield();
    }
    f.close();
    for (int i = 0; i < 7; i++) UNI_PRINTF("%s: %u\n", days[i], counts[i]);
  }
}

// --- CORE LOGGING FUNCTION ---
// NOTE: Caller must ensure SD is powered up before calling!
inline void logMotion() {

  // 1. READ BATTERY FIRST (While system is idle/resting)
  float restingVbat = getBatteryVoltage();

  // 2. Double-check if SD actually initialized
  // We use a small flag to prevent trying to write to a non-existent card
  if (!sd.exists("/")) {
    UNI_PRINTLN(F("Log Error: SD not ready."));
    return;
  }

  bool exists = sd.exists(LOG_FILE_NAME);
  File logFile = sd.open(LOG_FILE_NAME, FILE_WRITE);

  if (logFile) {
    if (!exists) logFile.println(F("Unix,Date,Day,Time,VBat,TZ"));

    DateTime now = rtc.now();
    const char* days[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };

    // 3. Log the "resting" voltage we captured earlier
    logFile.printf("%u,%04d-%02d-%02d,%s,%02d:%02d:%02d,%.2f,%s\n",
                    now.unixtime(), now.year(), now.month(), now.day(),
                    days[now.dayOfTheWeek()], now.hour(), now.minute(), now.second(),
                    restingVbat, TZ_MNEMONIC);
    logFile.close();

    UNI_PRINTLN(F("Log entry written to SD."));
  } else {
    UNI_PRINTLN(F("Log Error: Could not open file."));
  }
}

// --- Command '3': Erase SD Logs ---
// NOTE: Caller must ensure SD is powered up before calling!
inline void eraseSD() {
  sd.remove(LOG_FILE_NAME);
  UNI_PRINTLN(F("Logs Wiped."));
}

#endif