#ifndef BLUETOOTHHANDLER_H
#define BLUETOOTHHANDLER_H

#include "Config.h"
#include "PowerManager.h"
#include "Logger.h"
#include <cstring>

// --- Forward Declarations ---
void displayStatus();
void dumpLogs();
void dumpRecentLogs();
void eraseSD();
void runHourlyAnalytics(SdFat& sdRef);
void runLifespanAnalytics(SdFat& sdRef);

struct TimeZone {
  const char* mnemonic;
  long offset;
};

const TimeZone tzTable[] = {
  { "EST", -18000 }, { "EDT", -14400 }, { "CST", -21600 }, { "CDT", -18000 },
  { "MST", -25200 }, { "MDT", -21600 }, { "PST", -28800 }, { "PDT", -25200 },
  { "HST", -36000 }, { "AST", -14400 }
};

const int tzCount = sizeof(tzTable) / sizeof(tzTable[0]);

long getOffsetFromMnemonic(const char* lookup) {
  for (int i = 0; i < tzCount; i++) {
    if (strcmp(tzTable[i].mnemonic, lookup) == 0) return tzTable[i].offset;
  }
  UNI_PRINTLN(F("\nMnemonic not found. Defaulting to UTC."));
  return 0;
}

inline void displayMenu() {
  UNI_PRINTLN(F("\n--- MOTION LOGGER ---"));
  UNI_PRINTLN(F("1:Status  2:Dump    3:Wipe   4:Recent"));
  UNI_PRINTLN(F("T:Time    D:Delay   B:Batt   M:Test"));
  UNI_PRINTLN(F("C:PIR Cal U:Timeout A:Hours  L:Life  W:Window"));
  UNI_PRINTLN(F("P:TX Pwr  X:Save    m:Menu   ?:Help"));
}

inline void displayCheatSheet() {
  UNI_PRINTLN(F("\n--- FULL COMMAND LIST ---"));
  UNI_PRINTLN(F("1 : Status Report"));
  UNI_PRINTLN(F("2 : Dump Logs (CSV)"));
  UNI_PRINTLN(F("3 : Wipe SD Card"));
  UNI_PRINTLN(F("4 : Recent Logs (Last 10)"));
  UNI_PRINTLN(F("T : Set Time [MNE] [YYYY MM DD HH MM SS]"));
  UNI_PRINTLN(F("D : Set De-cluster Delay (Seconds)"));
  UNI_PRINTLN(F("B : Set Battery Cutoff (Volts)"));
  UNI_PRINTLN(F("M : Toggle Test Mode"));
  UNI_PRINTLN(F("C : Toggle PIR Calibration Mode"));
  UNI_PRINTLN(F("U : Set BLE Timeout (Seconds)"));
  UNI_PRINTLN(F("A : Run Hourly Heatmap"));
  UNI_PRINTLN(F("L : Run Day-of-Week Analytics"));
  UNI_PRINTLN(F("W : Set Active Window [StartHr] [EndHr]"));
  UNI_PRINTLN(F("P : Set BLE TX Power [Adv] [Conn]"));
  UNI_PRINTLN(F("X : Save & Reset Timer"));
  UNI_PRINTLN(F("m : Menu  ? : Help"));
}

void setTimeBLE() {
  // Short delay to let any data arrive
  delay(50);

  // Check if there's any data available
  if (!bleuart.available()) {
    // No arguments - show current time
    DateTime now = rtc.now();
    UNI_PRINTF("Current: %04d-%02d-%02d %02d:%02d:%02d\n",
                   now.year(), now.month(), now.day(), now.hour(), now.minute(), now.second());
    return;
  }

  // Read entire line: "PDT 2026/02/23 19:45:00"
  String line = bleuart.readStringUntil('\n');
  line.trim();

  if (line.length() == 0) {
    DateTime now = rtc.now();
    UNI_PRINTF("Current: %04d-%02d-%02d %02d:%02d:%02d\n",
                   now.year(), now.month(), now.day(), now.hour(), now.minute(), now.second());
    return;
  }

  // Parse: "PDT 2026/02/23 19:45:00"
  int sp1 = line.indexOf(' ');
  if (sp1 < 0) return;

  String mne = line.substring(0, sp1);
  String rest = line.substring(sp1 + 1);

  // Find space between date and time
  int sp2 = rest.indexOf(' ');
  if (sp2 < 0) return;

  String dateStr = rest.substring(0, sp2);
  String timeStr = rest.substring(sp2 + 1);

  // Parse date: 2026/02/23
  int p1 = dateStr.indexOf('/');
  int p2 = dateStr.indexOf('/', p1 + 1);
  if (p1 < 0 || p2 < 0) return;

  int y = dateStr.substring(0, p1).toInt();
  int mo = dateStr.substring(p1 + 1, p2).toInt();
  int d = dateStr.substring(p2 + 1).toInt();

  // Parse time: 19:45:00
  int c1 = timeStr.indexOf(':');
  int c2 = timeStr.indexOf(':', c1 + 1);
  if (c1 < 0 || c2 < 0) return;

  int h = timeStr.substring(0, c1).toInt();
  int mi = timeStr.substring(c1 + 1, c2).toInt();
  int s = timeStr.substring(c2 + 1).toInt();

  if (y >= 2024 && mo >= 1 && mo <= 12 && d >= 1 && d <= 31) {
    rtc.adjust(DateTime(y, mo, d, h, mi, s));

    strncpy(TZ_MNEMONIC, mne.c_str(), 4);
    TZ_MNEMONIC[4] = '\0';
    TZ_OFFSET_SECONDS = getOffsetFromMnemonic(TZ_MNEMONIC);
    saveSettingsToSD();

    UNI_PRINTF("Sync: %04d-%02d-%02d %02d:%02d:%02d %s\n", y, mo, d, h, mi, s, TZ_MNEMONIC);
  } else {
    UNI_PRINTLN(F("Error: Invalid date. Format: T PST 2026/02/13 12:00:00"));
  }
}


inline void processMenu() {
  if (!bleuart.available()) {
    yield();
    return;
  }

  static bool alertSent = false;
  if (Bluefruit.connected()) {
    if (!alertSent) {
      float vbat = getBatteryVoltage();
      if (vbat < (BATT_THRESHOLD + 0.15)) {
        UNI_PRINTLN(F("\n*** LOW BATTERY WARNING ***"));
        displayStatus();
      }
      alertSent = true;
    }
  } else {
    alertSent = false;
  }

  char cmd = bleuart.read();

  while(bleuart.peek() == ' ' || bleuart.peek() == '\n' || bleuart.peek() == '\r') {
    bleuart.read();
    yield();
  }

  switch (cmd) {
    case 'm': displayMenu(); break;
    case '?': displayCheatSheet(); break;
    case '1': displayStatus(); break;
    case '2': dumpLogs(); break;
    case '3': eraseSD(); break;
    case '4': dumpRecentLogs(); break;
    case 'T': setTimeBLE(); break;
    case 'D':
      UNI_PRINTLN(F("Enter delay (s):"));
      PIR_DELAY_SECONDS = bleuart.parseInt();
      saveSettingsToSD();
      UNI_PRINTF("Saved: %ds\n", (int)PIR_DELAY_SECONDS);
      break;
    case 'B':
      UNI_PRINTLN(F("Enter Cutoff (e.g. 3.40):"));
      BATT_THRESHOLD = bleuart.parseFloat();
      saveSettingsToSD();
      UNI_PRINTF("Saved: %.2fV\n", BATT_THRESHOLD);
      break;
    case 'A': runHourlyAnalytics(sd); break;
    case 'L': runLifespanAnalytics(sd); break;
    case 'M':
      TEST_MODE_ACTIVE = !TEST_MODE_ACTIVE;
      saveSettingsToSD();
      UNI_PRINTF("Test Mode: %s\n", TEST_MODE_ACTIVE ? "ON" : "OFF");
      break;
    case 'C':
      PIR_CALIBRATION_MODE = !PIR_CALIBRATION_MODE;
      bleuart.print(F("Calibration Mode: "));
      UNI_PRINTLN(PIR_CALIBRATION_MODE ? F("ENABLED") : F("DISABLED"));
      saveSettingsToSD(); // Keep it persistent
      break;
    case 'W':
      UNI_PRINTLN(F("Enter Start Hour (0-23):"));
      ACTIVE_START_HOUR = bleuart.parseInt();
      UNI_PRINTLN(F("Enter End Hour (0-23):"));
      while(bleuart.available()) bleuart.read();
      ACTIVE_END_HOUR = bleuart.parseInt();
      saveSettingsToSD();
      UNI_PRINTF("Window: %02d:00-%02d:00\n", ACTIVE_START_HOUR, ACTIVE_END_HOUR);
      break;
    case 'U':
      UNI_PRINTLN(F("Enter BLE Timeout (s):"));
      BLUETOOTH_TIMEOUT = bleuart.parseInt();
      saveSettingsToSD();
      UNI_PRINTF("Saved: %ds\n", (int)BLUETOOTH_TIMEOUT);
      break;
    case 'P':
      UNI_PRINTLN(F("TX Power: Adv="));
      UNI_PRINTF("%d", BLE_ADV_TX_POWER);
      UNI_PRINT(F("dBm, Conn="));
      UNI_PRINTF("%d", BLE_CONNECTED_TX_POWER);
      UNI_PRINTLN(F("dBm"));
      UNI_PRINTLN(F("Enter Adv power (4/0/-4/-8/-12/-20):"));
      BLE_ADV_TX_POWER = (int8_t)bleuart.parseInt();
      if (!isValidTxPower(BLE_ADV_TX_POWER)) {
        UNI_PRINTLN(F("Invalid! Using default: 0"));
        BLE_ADV_TX_POWER = 0;
      }
      UNI_PRINTLN(F("Enter Conn power (4/0/-4/-8/-12/-20):"));
      BLE_CONNECTED_TX_POWER = (int8_t)bleuart.parseInt();
      if (!isValidTxPower(BLE_CONNECTED_TX_POWER)) {
        UNI_PRINTLN(F("Invalid! Using default: 4"));
        BLE_CONNECTED_TX_POWER = 4;
      }
      // Apply immediately
      Bluefruit.setTxPower(BLE_ADV_TX_POWER);
      saveSettingsToSD();
      UNI_PRINTF("Saved: Adv=%ddBm, Conn=%ddBm\n", BLE_ADV_TX_POWER, BLE_CONNECTED_TX_POWER);
      break;
    case 'X':
      saveSettingsToSD();
      lastBleActivity = millis();
      UNI_PRINTLN(F("Settings Saved. Timer Reset."));
      break;
    default:
      if (cmd > 32) UNI_PRINTLN(F("Unknown. Press 'm' for menu."));
      break;
  }
  lastBleActivity = millis();
}

#endif
