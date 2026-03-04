==============================================================
  SHEPHERDEYE v3 — COMPLETE SETUP GUIDE
  Team Sahastrix | Parivarthan 2026
==============================================================

──────────────────────────────────────────────────────────────
 FOLDER STRUCTURE
──────────────────────────────────────────────────────────────

ShepherdEye_v3/
├── app.py                      ← Run this (Python backend)
├── requirements.txt            ← pip install -r requirements.txt
├── README.txt                  ← this file
├── Unit1_Field/
│   └── Unit1_Field.ino         ← Upload to Field ESP32 (GPS unit)
├── Unit2_Base/
│   └── Unit2_Base.ino          ← Upload to Base ESP32 (RFID + Buzzer)
└── templates/
    ├── admin.html              ← Admin dashboard (map + legal guide)
    └── farmer.html             ← Farmer color UI (multi-language)

──────────────────────────────────────────────────────────────
 WIRING — UNIT 1 (FIELD UNIT)
 ESP32 + NEO-6M GPS + Green LED
──────────────────────────────────────────────────────────────

  NEO-6M GPS        →    ESP32
  ──────────────────────────────
  VCC               →    3.3V
  GND               →    GND
  TX                →    GPIO 16
  RX                →    GPIO 17

  Green LED (+)     →    GPIO 2   (with 220Ω resistor)
  Green LED (-)     →    GND

  Power: USB power bank → ESP32 micro-USB

──────────────────────────────────────────────────────────────
 WIRING — UNIT 2 (BASE STATION)
 ESP32 + RC522 RFID + Buzzer + Red LED
──────────────────────────────────────────────────────────────

  RC522 RFID        →    ESP32
  ──────────────────────────────
  VCC (3.3V)        →    3.3V    ⚠️  NEVER connect to 5V!
  GND               →    GND
  SDA (SS)          →    GPIO 5
  SCK               →    GPIO 18
  MOSI              →    GPIO 23
  MISO              →    GPIO 19
  RST               →    GPIO 27
  IRQ               →    Not connected

  Buzzer (+)        →    GPIO 14
  Buzzer (-)        →    GND

  Red LED (+)       →    GPIO 26  (with 220Ω resistor)
  Red LED (-)       →    GND

  Power: USB cable → Laptop (also carries Serial data)

──────────────────────────────────────────────────────────────
 STEP 1 — ARDUINO IDE SETUP
──────────────────────────────────────────────────────────────

1. Install Arduino IDE: https://arduino.cc

2. Add ESP32 board support:
   File → Preferences → Additional Board Manager URLs → paste:
   https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json

3. Tools → Board Manager → search "esp32" → Install by Espressif Systems

4. Install Libraries (Tools → Manage Libraries):
   ✅ TinyGPS++  by Mikal Hart
   ✅ MFRC522    by GithubCommunity

──────────────────────────────────────────────────────────────
 STEP 2 — GET THE BASE STATION MAC ADDRESS
──────────────────────────────────────────────────────────────

1. Upload Unit2_Base.ino to the Base Station ESP32
2. Open Serial Monitor → set baud to 115200
3. Look for this line:
   >>> BASE STATION MAC (paste into Unit1_Field.ino): AA:BB:CC:DD:EE:FF

4. Open Unit1_Field.ino → find this line:
   uint8_t baseStationMAC[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

5. Replace the values. Example for MAC A4:CF:12:7B:3E:22:
   uint8_t baseStationMAC[] = {0xA4, 0xCF, 0x12, 0x7B, 0x3E, 0x22};

6. Upload Unit1_Field.ino to the Field ESP32
   Serial Monitor should show "✅ Packet sent to Base Station" every 5s

──────────────────────────────────────────────────────────────
 STEP 3 — REGISTER YOUR RFID TAGS
──────────────────────────────────────────────────────────────

1. Run Unit2_Base, open Serial Monitor
2. Tap each RFID card/keychain on the RC522 reader
3. Each tap prints: RFID:A1B2C3D4
4. Write down which ID = which sheep

5. Open app.py → update REGISTERED_SHEEP:

   REGISTERED_SHEEP = {
       "A1B2C3D4": "Sheep 1 — Ramu",
       "B2C3D4E5": "Sheep 2 — Kaali",
       "C3D4E5F6": "Sheep 3 — Gowri",
       ...
   }

──────────────────────────────────────────────────────────────
 STEP 4 — PYTHON SETUP
──────────────────────────────────────────────────────────────

1. Install Python 3: https://python.org

2. Open terminal in the ShepherdEye_v3 folder:
   pip install -r requirements.txt

3. Find your Serial port:
   Windows → Device Manager → Ports → look for "CP210x" → COM?
   Linux   → ls /dev/ttyUSB*      (usually /dev/ttyUSB0)
   Mac     → ls /dev/tty.*        (usually /dev/tty.usbserial-XXXX)

4. Edit app.py — change these 3 lines:
   SERIAL_PORT = "COM5"        ← your actual port
   HOME_LAT    = 12.5220       ← your camp latitude
   HOME_LNG    = 76.8951       ← your camp longitude

5. Run:
   python app.py

──────────────────────────────────────────────────────────────
 STEP 5 — OPEN DASHBOARDS
──────────────────────────────────────────────────────────────

   Admin + Legal Guide  →  http://localhost:5000
   Farmer View          →  http://localhost:5000/farmer

Farmer view language support:
  ಕನ್ನಡ  |  हिंदी  |  తెలుగు  |  தமிழ்  |  English

──────────────────────────────────────────────────────────────
 BUZZER BEHAVIOUR (v3)
──────────────────────────────────────────────────────────────

  ✅ Startup           → 2 short beeps (system ready)
  🔇 RFID scan         → SILENT (no beep — not annoying)
  🚨 Geofence breach   → 3 beeps, repeats every 3 seconds
  🚨 Tamper / no signal → 3 beeps, repeats every 3 seconds
  ✅ Alert cleared     → 1 long beep (all safe)

──────────────────────────────────────────────────────────────
 WHAT EACH DASHBOARD VIEW DOES
──────────────────────────────────────────────────────────────

  Dashboard  → Live map with sheep location and GPS trail,
               headcount status, scan log, GPS signal details,
               simulate mode button, evidence PDF export

  Farmer View → Full-screen color UI
               🟢 Green = Safe, 🔴 Red = Alert
               Multi-language, minimal, works on any phone
               Color + number only — no reading required

  Legal Guide → Step-by-step guide for what to do if sheep
               are stolen or slaughtered:
               → Immediate actions (first hour)
               → How to file an FIR (and what to do if police refuse)
               → IPC sections to cite: §379, §380, §428, §429, §411
               → Government compensation schemes + amounts
               → Free legal aid (DLSA Karnataka)
               → All emergency helpline numbers

──────────────────────────────────────────────────────────────
 DEMO CHECKLIST
──────────────────────────────────────────────────────────────

[ ] Unit 2 powered → 2 startup beeps heard
[ ] Unit 2 Serial Monitor shows MAC address
[ ] Unit 1 flashed with correct MAC → "Packet sent: OK" every 5s
[ ] GPS gets fix (take Unit 1 outdoors, wait 1-2 min)
[ ] RFID tag IDs noted and pasted into app.py
[ ] python app.py running, no errors
[ ] Header shows green "LIVE" dot at localhost:5000
[ ] Scan cards → appear in scan log (no buzzer beep)
[ ] Simulate button → sheep moves in circle on map
[ ] Move outside geofence → red alert + buzzer fires
[ ] Farmer view → language switch works

──────────────────────────────────────────────────────────────
 JUDGE DEMO SCRIPT (2 minutes)
──────────────────────────────────────────────────────────────

1. Show farmer view → Green screen → switch language to Hindi
2. Scan all 5 cards (silent) → all present → stays green
3. Reset headcount → scan only 4 → 1 MISSING → RED alert
4. Click Simulate → sheep marker moves on map
5. Herd crosses geofence → BOUNDARY ALERT → buzzer fires
6. Switch to Dashboard → show map, trail, scan log
7. Click Legal Guide → show IPC sections and compensation table
8. Click Evidence PDF → printable theft proof document
9. Say: "₹450 total cost. Zero internet. Zero SIM. Zero towers."

==============================================================
