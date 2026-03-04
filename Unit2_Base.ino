// ============================================================
// SHEPHERDEYE — UNIT 2 (BASE STATION / BEACON)
// Components: ESP32 + RC522 RFID + Buzzer + Red LED
//
// Wiring:
//   RC522 VCC  → 3.3V  ⚠️ NOT 5V
//   RC522 GND  → GND
//   RC522 SDA  → GPIO 5
//   RC522 SCK  → GPIO 18
//   RC522 MOSI → GPIO 23
//   RC522 MISO → GPIO 19
//   RC522 RST  → GPIO 27
//   RC522 IRQ  → Not connected
//
//   Buzzer +   → GPIO 14
//   Buzzer -   → GND
//
//   Red LED +  → GPIO 26 (with 220Ω resistor)
//   Red LED -  → GND
// ============================================================

#include <esp_now.h>
#include <WiFi.h>
#include <SPI.h>
#include <MFRC522.h>

// ── PIN DEFINITIONS ──────────────────────────────────────────
#define SS_PIN      5
#define RST_PIN     27
#define BUZZER_PIN  14
#define LED_PIN     26   // Red LED — on during alert

// ── RFID ─────────────────────────────────────────────────────
MFRC522 rfid(SS_PIN, RST_PIN);

// ── DATA PACKET (must match Unit 1 exactly) ──────────────────
typedef struct {
  float lat;
  float lng;
  float speed_kmph;
  int   satellites;
  bool  gps_valid;
  long  timestamp;
} GPSPacket;

GPSPacket lastGPS;
bool newGPSData    = false;
bool alertActive   = false;
unsigned long lastGPSTime = 0;

// ── ESP-NOW RECEIVE CALLBACK ──────────────────────────────────
// New signature for ESP32 Arduino core v3.x and above
void onDataReceived(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len) {
  if (len == sizeof(GPSPacket)) {
    memcpy(&lastGPS, data, sizeof(GPSPacket));
    newGPSData  = true;
    lastGPSTime = millis();
  }
}

// ── BUZZER HELPERS ────────────────────────────────────────────
void beep(int times, int onMs, int offMs) {
  for (int i = 0; i < times; i++) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(onMs);
    digitalWrite(BUZZER_PIN, LOW);
    if (i < times - 1) delay(offMs);
  }
}

void beepStartup()  { beep(2, 100, 80);  }
void beepScan()     { beep(1, 80,  0);   }   // Short beep — card scanned
void beepAlert()    { beep(3, 300, 150); }   // Triple beep — alert
void beepAllClear() { beep(1, 500, 0);   }   // Long beep — all safe

void setup() {
  Serial.begin(115200);
  Serial.println("==============================================");
  Serial.println("  ShepherdEye — Unit 2 (Base Station) Starting");
  Serial.println("==============================================");

  // Pin modes
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LED_PIN,    OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(LED_PIN,    LOW);

  // WiFi — STA mode required for ESP-NOW
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

  // ⚠️  IMPORTANT: Print this MAC and paste it into Unit1_Field.ino
  Serial.print(">>> BASE STATION MAC (paste into Unit1_Field.ino): ");
  Serial.println(WiFi.macAddress());

  // Init ESP-NOW
  if (esp_now_init() != ESP_OK) {
    Serial.println("❌ ESP-NOW init FAILED. Restarting...");
    delay(2000);
    ESP.restart();
  }
  esp_now_register_recv_cb(onDataReceived);
  Serial.println("✅ ESP-NOW ready — listening for Field Unit");

  // Init SPI and RFID
  SPI.begin();
  rfid.PCD_Init();
  delay(50);
  Serial.println("✅ RFID reader ready");
  Serial.println("----------------------------------------------");
  Serial.println("Commands from Python: ALERT_ON / ALERT_OFF");
  Serial.println("----------------------------------------------\n");

  // Startup confirmation beep
  beepStartup();
}

unsigned long lastAlertBeep = 0;

void loop() {

  // ── Forward GPS data to Python via Serial ─────────────────
  if (newGPSData) {
    newGPSData = false;
    if (lastGPS.gps_valid) {
      Serial.printf("GPS:%.6f,%.6f,%.1f,%d\n",
        lastGPS.lat, lastGPS.lng,
        lastGPS.speed_kmph, lastGPS.satellites);
    } else {
      Serial.println("GPS:NOFIX");
    }
  }

  // ── Tamper detection — no signal for 30s ─────────────────
  if (lastGPSTime > 0 && millis() - lastGPSTime > 30000) {
    Serial.println("TAMPER:1");
    lastGPSTime = millis(); // reset so it doesn't spam
  }

  // ── Read commands from Python backend ────────────────────
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();

    if (cmd == "ALERT_ON") {
      alertActive = true;
      digitalWrite(LED_PIN, HIGH);
      Serial.println("ACK:ALERT_ON");

    } else if (cmd == "ALERT_OFF") {
      alertActive = false;
      digitalWrite(LED_PIN, LOW);
      digitalWrite(BUZZER_PIN, LOW);
      Serial.println("ACK:ALERT_OFF");
      beepAllClear();
    }
  }

  // ── Continuous alert buzzer ───────────────────────────────
  if (alertActive && millis() - lastAlertBeep > 3000) {
    lastAlertBeep = millis();
    beepAlert();
  }

  // ── Scan RFID tags ────────────────────────────────────────
  if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {

    // Build tag ID string
    String tagID = "";
    for (byte i = 0; i < rfid.uid.size; i++) {
      if (rfid.uid.uidByte[i] < 0x10) tagID += "0";
      tagID += String(rfid.uid.uidByte[i], HEX);
    }
    tagID.toUpperCase();

    // Send to Python
    Serial.printf("RFID:%s\n", tagID.c_str());

    // NOTE: No beep for routine attendance scanning — it's annoying.
    // Buzzer only fires when Python sends ALERT_ON (geofence/tamper).

    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
    delay(600);  // debounce
  }
}
