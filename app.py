# ============================================================
# SHEPHERDEYE v3 — PYTHON BACKEND
# Fixed: serial_connected status, signal detection
# Changed: buzzer no longer beeps on RFID scan attendance
# ============================================================

from flask import Flask, jsonify, render_template, request
import serial
import threading
import math
import time
from datetime import datetime

app = Flask(__name__)

# ════════════════════════════════════════════════════════════
#  CONFIG — Edit before running
# ════════════════════════════════════════════════════════════

SERIAL_PORT = "COM5"        # Windows: COM3/COM5 | Linux: /dev/ttyUSB0
BAUD_RATE   = 115200

HOME_LAT    = 12.5220       # Your actual camp latitude
HOME_LNG    = 76.8951       # Your actual camp longitude
GEOFENCE_KM = 0.5           # 500 meters

# Paste your actual RFID tag IDs here after scanning each card
REGISTERED_SHEEP = {
    "A1B2C3D4": "Sheep 1 — Ramu",
    "B2C3D4E5": "Sheep 2 — Kaali",
    "C3D4E5F6": "Sheep 3 — Gowri",
    "D4E5F6A7": "Sheep 4 — Bhuri",
    "E5F6A7B8": "Sheep 5 — Laxmi",
}

# ════════════════════════════════════════════════════════════
#  SHARED STATE
# ════════════════════════════════════════════════════════════

state = {
    "lat":              HOME_LAT,
    "lng":              HOME_LNG,
    "speed_kmph":       0.0,
    "satellites":       0,
    "gps_valid":        False,
    "gps_updated":      None,
    "distance_km":      0.0,
    "geofence_alert":   False,
    "tamper_alert":     False,
    "missing_sheep":    list(REGISTERED_SHEEP.values()),
    "scanned_today":    {},
    "scan_log":         [],
    "location_history": [],
    "last_gps_time":    0,
    "alert_active":     False,
    "simulate_mode":    False,
    "sim_angle":        0.0,
    "serial_connected": False,   # ← This is what the dashboard checks
}

ser_ref  = None
ser_lock = threading.Lock()

# ════════════════════════════════════════════════════════════
#  HELPERS
# ════════════════════════════════════════════════════════════

def haversine(lat1, lng1, lat2, lng2):
    R = 6371.0
    phi1, phi2 = math.radians(lat1), math.radians(lat2)
    dphi = math.radians(lat2 - lat1)
    dlam = math.radians(lng2 - lng1)
    a = math.sin(dphi/2)**2 + math.cos(phi1)*math.cos(phi2)*math.sin(dlam/2)**2
    return R * 2 * math.atan2(math.sqrt(a), math.sqrt(1-a))

def send_to_esp(cmd):
    """Send a command to the ESP32 base station."""
    global ser_ref
    with ser_lock:
        if ser_ref and ser_ref.is_open:
            try:
                ser_ref.write((cmd + "\n").encode())
                print(f"→ ESP32: {cmd}")
            except Exception as e:
                print(f"Serial write error: {e}")

def evaluate_alerts():
    """Check alert state and send ALERT_ON / ALERT_OFF to buzzer."""
    new_alert = (
        state["geofence_alert"] or
        state["tamper_alert"]
        # NOTE: missing sheep does NOT trigger buzzer — it only shows on dashboard
        # Remove the line above and add: or len(state["missing_sheep"]) > 0
        # if you want missing sheep to also buzz
    )
    if new_alert and not state["alert_active"]:
        state["alert_active"] = True
        send_to_esp("ALERT_ON")
        print("🚨 ALERT ON")
    elif not new_alert and state["alert_active"]:
        state["alert_active"] = False
        send_to_esp("ALERT_OFF")
        print("✅ ALERT OFF")

def process_gps(payload):
    if payload == "NOFIX":
        state["gps_valid"] = False
        return
    try:
        parts = payload.split(",")
        lat, lng = float(parts[0]), float(parts[1])
        spd  = float(parts[2]) if len(parts) > 2 else 0.0
        sats = int(parts[3])   if len(parts) > 3 else 0

        state.update({
            "lat": lat, "lng": lng,
            "speed_kmph": spd, "satellites": sats,
            "gps_valid": True,
            "gps_updated": datetime.now().strftime("%H:%M:%S"),
            "last_gps_time": time.time(),
            "tamper_alert": False,
        })

        dist = haversine(HOME_LAT, HOME_LNG, lat, lng)
        state["distance_km"]    = round(dist, 3)
        state["geofence_alert"] = dist > GEOFENCE_KM

        state["location_history"].append({
            "lat": lat, "lng": lng,
            "time": datetime.now().strftime("%H:%M:%S"),
            "dist": int(dist * 1000)
        })
        if len(state["location_history"]) > 200:
            state["location_history"].pop(0)

        evaluate_alerts()

    except Exception as e:
        print(f"GPS parse error: {e} | payload was: '{payload}'")

def process_rfid(tag_id):
    tag_id = tag_id.strip().upper()
    name   = REGISTERED_SHEEP.get(tag_id, f"Unknown ({tag_id})")
    known  = tag_id in REGISTERED_SHEEP
    ts     = datetime.now().strftime("%H:%M:%S")

    # ── No buzzer command for attendance scans ─────────────
    # The ESP32 still gives a local short beep from its own code,
    # but we do NOT send ALERT_ON for routine headcount scanning.
    # The buzzer only fires for geofence breach and tamper alerts.

    state["scanned_today"][tag_id] = name
    state["scan_log"].append({
        "time": ts, "tag_id": tag_id,
        "name": name, "known": known
    })
    state["missing_sheep"] = [
        n for tid, n in REGISTERED_SHEEP.items()
        if tid not in state["scanned_today"]
    ]
    print(f"📋 Scan: {name} ({'known' if known else 'UNKNOWN'}) | Missing: {len(state['missing_sheep'])}")
    # NOTE: evaluate_alerts() NOT called here — no buzzer for attendance

def process_tamper():
    if not state["tamper_alert"]:
        state["tamper_alert"] = True
        print("⚠️  TAMPER ALERT")
        evaluate_alerts()

# ════════════════════════════════════════════════════════════
#  SERIAL THREAD
# ════════════════════════════════════════════════════════════

def serial_thread():
    global ser_ref
    while True:
        try:
            with serial.Serial(SERIAL_PORT, BAUD_RATE, timeout=2) as ser:
                ser_ref = ser
                state["serial_connected"] = True
                print(f"✅ Serial connected: {SERIAL_PORT}")

                while True:
                    # Simulate mode override
                    if state["simulate_mode"]:
                        state["sim_angle"] = (state["sim_angle"] + 2.0) % 360
                        r = math.radians(state["sim_angle"])
                        # Walk in 400m circle around home
                        rad_deg = 0.004
                        slat = HOME_LAT + rad_deg * math.sin(r)
                        slng = HOME_LNG + rad_deg * math.cos(r)
                        process_gps(f"{slat:.6f},{slng:.6f},3.0,6")
                        time.sleep(1)
                        continue

                    raw = ser.readline()
                    if not raw:
                        # Check tamper — no GPS for 30 seconds
                        if state["last_gps_time"] > 0:
                            if time.time() - state["last_gps_time"] > 30:
                                process_tamper()
                        continue

                    line = raw.decode("utf-8", errors="ignore").strip()
                    if not line:
                        continue

                    print(f"← {line}")

                    if line.startswith("GPS:"):
                        process_gps(line[4:])
                    elif line.startswith("RFID:"):
                        process_rfid(line[5:])
                    elif line.startswith("TAMPER:"):
                        process_tamper()

        except serial.SerialException as e:
            ser_ref = None
            state["serial_connected"] = False
            print(f"⚠️  Serial error: {e}. Retry in 3s...")
            time.sleep(3)
        except Exception as e:
            ser_ref = None
            state["serial_connected"] = False
            print(f"⚠️  Error: {e}. Retry in 3s...")
            time.sleep(3)

# ════════════════════════════════════════════════════════════
#  FLASK ROUTES
# ════════════════════════════════════════════════════════════

@app.route("/")
def admin():
    return render_template("admin.html")

@app.route("/farmer")
def farmer():
    return render_template("farmer.html")

@app.route("/api/state")
def get_state():
    alert = state["geofence_alert"] or \
            state["tamper_alert"] or \
            len(state["missing_sheep"]) > 0
    return jsonify({
        "lat":              state["lat"],
        "lng":              state["lng"],
        "speed_kmph":       state["speed_kmph"],
        "satellites":       state["satellites"],
        "gps_valid":        state["gps_valid"],
        "gps_updated":      state["gps_updated"],
        "distance_km":      state["distance_km"],
        "distance_m":       int(state["distance_km"] * 1000),
        "geofence_km":      GEOFENCE_KM,
        "geofence_m":       int(GEOFENCE_KM * 1000),
        "geofence_alert":   state["geofence_alert"],
        "tamper_alert":     state["tamper_alert"],
        "missing_sheep":    state["missing_sheep"],
        "scanned_today":    state["scanned_today"],
        "scan_log":         state["scan_log"][-50:],
        "location_history": state["location_history"],
        "alert":            alert,
        "alert_active":     state["alert_active"],
        "simulate_mode":    state["simulate_mode"],
        "total_registered": len(REGISTERED_SHEEP),
        "total_scanned":    len(state["scanned_today"]),
        "home_lat":         HOME_LAT,
        "home_lng":         HOME_LNG,
        "serial_connected": state["serial_connected"],
    })

@app.route("/api/reset_headcount", methods=["POST"])
def reset_headcount():
    state["scanned_today"] = {}
    state["missing_sheep"] = list(REGISTERED_SHEEP.values())
    print("🔄 Headcount reset")
    return jsonify({"status": "ok"})

@app.route("/api/simulate", methods=["POST"])
def toggle_simulate():
    state["simulate_mode"] = not state["simulate_mode"]
    state["sim_angle"]     = 0.0
    if not state["simulate_mode"]:
        state["gps_valid"] = False
    print(f"🎮 Simulate: {'ON' if state['simulate_mode'] else 'OFF'}")
    return jsonify({"simulate_mode": state["simulate_mode"]})

# ════════════════════════════════════════════════════════════
#  START
# ════════════════════════════════════════════════════════════
if __name__ == "__main__":
    state["missing_sheep"] = list(REGISTERED_SHEEP.values())
    threading.Thread(target=serial_thread, daemon=True).start()

    print("\n" + "="*50)
    print("  🐑  ShepherdEye v3 Backend")
    print("="*50)
    print(f"  Port     : {SERIAL_PORT}")
    print(f"  Home     : {HOME_LAT}, {HOME_LNG}")
    print(f"  Geofence : {int(GEOFENCE_KM*1000)}m")
    print(f"  Sheep    : {len(REGISTERED_SHEEP)} registered")
    print(f"\n  Open → http://localhost:5000")
    print("="*50 + "\n")

    app.run(debug=False, host="0.0.0.0", port=5000)
