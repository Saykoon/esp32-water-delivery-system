# Water Delivery System 2

**Project version 3 — Portion-based water dispensing with MQTT**

## System Description

A system for filling containers with water using portion-based dispensing.
It consists of two ESP32 microcontrollers communicating via an MQTT broker:

1. **ESP32 with water level sensor** — monitors water level and publishes data to the broker
2. **ESP32 with pump** — receives water level and controls the pump in 1L portions

## How the System Works

### Logic:

1. **Water sensor** (ESP32 #1):
   - Reads water level from an analog sensor (simulated by a potentiometer)
   - Publishes the current level to the MQTT broker every second
   - Also publishes status: `CRITICAL_LOW`, `LOW`, `NORMAL`, `HIGH`

2. **Pump controller** (ESP32 #2):
   - Listens for messages from the sensor
   - Checks water level every 1 second
   - If level < 2500:
     - Turns pump on for 1 second (1L portion)
     - Turns pump off
     - Waits for a new reading from the sensor
     - Repeats the cycle
   - If level >= 2500: pump enters standby mode

### Safety Features:
- **Pipe water correction** — after each portion, the system waits for a level update from the sensor before pumping again
- **Broker connection check** — if connection is lost, the system automatically reconnects
- **Frequent broker polling** — the system checks for messages every second

## Project Structure

```
SW/
├── water_sensor/          # ESP32 with water level sensor
│   ├── sketch.ino        # Sensor code
│   ├── diagram.json      # Wokwi schematic
│   └── libraries.txt     # Libraries (PubSubClient)
│
├── water_pump/           # ESP32 with pump control
│   ├── sketch.ino        # Pump code with portion logic
│   ├── diagram.json      # Wokwi schematic
│   └── libraries.txt     # Libraries (PubSubClient)
│
└── README.md
```

## Running in Wokwi

### Step 1: Start the water sensor
1. Open https://wokwi.com
2. Create a new ESP32 project
3. Copy files from the `water_sensor/` folder:
   - `sketch.ino` → main sketch
   - `diagram.json` → diagram
   - `libraries.txt` → libraries
4. Start the simulation (F1)

### Step 2: Start the pump
1. Open a new Wokwi tab
2. Create a new ESP32 project
3. Copy files from the `water_pump/` folder:
   - `sketch.ino` → main sketch
   - `diagram.json` → diagram
   - `libraries.txt` → libraries
4. Start the simulation (F1)

### Step 3: Testing
1. **On the sensor**: Rotate the potentiometer to simulate water level changes
2. **On the pump**: Watch the Serial Monitor — the pump reacts automatically to the level
3. **LEDs**:
   - Sensor: red (LOW), green (OK)
   - Pump: blue (pump active)

## MQTT Topics

| Topic | Direction | Description |
|-------|-----------|-------------|
| `water/sensor/status` | Sensor → Broker | Level status: `CRITICAL_LOW`, `LOW`, `NORMAL`, `HIGH` |
| `water/sensor/level` | Sensor → Broker | Numeric water level value (0–4095) |
| `water/pump/status` | Pump → Broker | Pump status: `ready`, `pumping`, `stopped` |

## Water Level Thresholds

```cpp
LEVEL_LOW      = 1000   // Low level
LEVEL_TARGET   = 2500   // Target level (stop pumping)
LEVEL_HIGH     = 3500   // High level
```

## Portion Parameters

```cpp
PORTION_TIME     = 1000ms  // Portion duration (1 second ≈ 1 litre)
CHECK_INTERVAL   = 1000ms  // Level check frequency
```

## MQTT Broker

The system uses a public broker by default:
- **Host**: `broker.hivemq.com`
- **Port**: `1883`
- **WiFi**: `Wokwi-GUEST` (no password)

## Example Operation Log

```
[SENSOR] Water level: 800 - Status: CRITICAL_LOW
[SENSOR] WARNING: LOW LEVEL - Pumping required!

[PUMP] Level received: 800
[PUMP] Low level (800) - Starting portion pump
[PUMP] PUMP ON - dispensing 1L portion
[PUMP] PUMP OFF - portion complete
[PUMP] Waiting for water level update...

[SENSOR] Water level: 1200 - Status: LOW
[PUMP] Level received: 1200
[PUMP] Low level (1200) - Starting portion pump
[PUMP] PUMP ON - dispensing 1L portion

... cycle repeats ...

[SENSOR] Water level: 2600 - Status: NORMAL
[PUMP] Level received: 2600
[PUMP] Level OK (2600) - Pump in standby
```

## Differences from Version 1

| Feature | Version 1 | Version 2 (this version) |
|---------|-----------|--------------------------|
| Communication | Polling "enable" signal | MQTT broker (independent ESP32s) |
| Control | Continuous on/off | Portion-based (1L/second) |
| Sensor | End-of-pipe signal | Continuous level monitoring |
| Empty water detection | Yes (detects signal) | Yes (detects low level) |
| Safety | Broker check | Broker check + pipe correction |

---
**Note**: This system is designed to run in the Wokwi simulator. For real-world use, pins, thresholds, and timing parameters must be adjusted accordingly.
