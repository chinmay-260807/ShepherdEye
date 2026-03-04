// ============================================================
// SHEPHERDEYE — UNIT 1 (FIELD UNIT / GPS TRANSMITTER)
// Components: ESP32 + NEO-6M GPS Module + Green LED
// 
// Wiring:
//   GPS VCC  → 3.3V
//   GPS GND  → GND
//   GPS TX   → GPIO 16
//   GPS RX   → GPIO 17
//   LED +    → GPIO 2 (with 220Ω resistor)
//   LED -    → GND
// ============================================================

#include <esp_now.h>
#include <WiFi.h>
#include <TinyGPS++.h>
#include <HardwareSerial.h>

// ── PIN DEFINITIONS ──────────────────────────────────────────
#define LED_PIN 2       // Green LED — blinks on successful send

// ── GPS SETUP ─────────────────────────────────────────────────
TinyGPSPlus gps;
HardwareSerial gpsSerial(2);  // UART2 → GPIO16=RX, GPIO17=TX

// ── ESP-NOW SETUP ─────────────────────────────────────────────
// ⚠️  IMPORTANT: Replace with YOUR Base Station MAC address
// How to get it: Upload Unit2_Base first → open Serial Monitor
// You will see: "Base Station MAC: AA:BB:CC:DD:EE:FF"
// Then replace the values below
uint8_t baseStationMAC[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// ── DATA PACKET ────────────────────────────────────────────────
// This is the exact data structure sent from Unit 1 to Unit 2
typedef struct {
  float lat;
  float lng;
  float speed_kmph;
  int   satellites;
  bool  gps_valid;
  long  timestamp;
} GPSPacket;

GPSPacket packet;
bool sendSuccess = false;

// Callback: fires after each ESP-NOW send attempt
// New signature for ESP32 Arduino core v3.x and above
// First arg changed from (const uint8_t *mac_addr) to (const wifi_tx_info_t *info)
void onDataSent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
  sendSuccess = (status == ESP_NOW_SEND_SUCCESS);
  if (sendSuccess) {
    Serial.println("✅ Packet sent to Base Station");
  } else {
    Serial.println("❌ Send FAILED — is Base Station on?");
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("==============================================");
  Serial.println("  ShepherdEye — Unit 1 (Field Unit) Starting");
  Serial.println("==============================================");

  // LED setup
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  // Startup blink to confirm power
  for (int i = 0; i < 3; i++) {
    digitalWrite(LED_PIN, HIGH); delay(200);
    digitalWrite(LED_PIN, LOW);  delay(200);
  }

  // GPS Serial
  gpsSerial.begin(9600, SERIAL_8N1, 16, 17);
  Serial.println("GPS serial started on GPIO 16/17");

  // WiFi must be STA mode for ESP-NOW
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  Serial.print("This unit's MAC: ");
  Serial.println(WiFi.macAddress());

  // Init ESP-NOW
  if (esp_now_init() != ESP_OK) {
    Serial.println("❌ ESP-NOW init FAILED. Restarting in 2s...");
    delay(2000);
    ESP.restart();
  }
  esp_now_register_send_cb(onDataSent);

  // Register Base Station as peer
  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, baseStationMAC, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;

  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("❌ Failed to add peer — check MAC address!");
  } else {
    Serial.println("✅ Base Station peer registered");
    Serial.println("Waiting for GPS fix...");
  }
}

unsigned long lastSendTime = 0;
const unsigned long SEND_INTERVAL = 5000;  // Send every 5 seconds

void loop() {
  // Feed GPS characters into TinyGPS++ parser
  while (gpsSerial.available() > 0) {
    gps.encode(gpsSerial.read());
  }

  // Every 5 seconds, build and send a packet
  if (millis() - lastSendTime >= SEND_INTERVAL) {
    lastSendTime = millis();

    if (gps.location.isValid()) {
      packet.lat        = gps.location.lat();
      packet.lng        = gps.location.lng();
      packet.speed_kmph = gps.speed.kmph();
      packet.satellites = gps.satellites.value();
      packet.gps_valid  = true;
      packet.timestamp  = millis();

      Serial.printf("📍 GPS Fix: %.6f, %.6f | Sats: %d | Speed: %.1f kmph\n",
        packet.lat, packet.lng, packet.satellites, packet.speed_kmph);
    } else {
      packet.lat        = 0.0;
      packet.lng        = 0.0;
      packet.speed_kmph = 0.0;
      packet.satellites = 0;
      packet.gps_valid  = false;
      packet.timestamp  = millis();

      Serial.printf("⏳ Waiting for GPS fix... (%d chars processed)\n",
        gps.charsProcessed());
    }

    // Send via ESP-NOW
    esp_now_send(baseStationMAC, (uint8_t *)&packet, sizeof(packet));

    // Blink LED: fast = success, slow = fail
    if (sendSuccess) {
      digitalWrite(LED_PIN, HIGH); delay(100); digitalWrite(LED_PIN, LOW);
    } else {
      digitalWrite(LED_PIN, HIGH); delay(500); digitalWrite(LED_PIN, LOW);
    }
  }
}
