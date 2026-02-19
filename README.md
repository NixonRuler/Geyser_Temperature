# Geyser Temperature Monitor

IoT-based geyser/water heater temperature monitoring system using ESP8266 and MQTT.

## Features

- **Non-blocking architecture** - Uses state machines and millis() timing
- **NTC Thermistor support** - Accurate temperature reading using Steinhart-Hart equation
- **MQTT Integration** - Publishes temperature readings to your broker
- **OTA Updates** - Firmware updates over WiFi (Over-The-Air)
- **WiFi auto-reconnect** - Automatic recovery from connection loss

## Hardware

- ESP8266 (e.g., Wemos D1 Mini, NodeMCU)
- NTC Thermistor (100kΩ @ 25°C)
- 115kΩ series resistor (for voltage divider)

## Software Requirements

- Arduino IDE with ESP8266 board support
- Libraries:
  - [PubSubClient](https://github.com/knolleary/pubsubclient)
  - [ArduinoOTA](https://github.com/esp8266/Arduino/tree/master/libraries/ArduinoOTA) (included with ESP8266 board)

## Installation

1. Clone this repository
2. Copy `secrets.h.template` to `secrets.h`
3. Edit `secrets.h` with your WiFi and MQTT credentials
4. Add `secrets.h` to your `.gitignore`

```bash
cp secrets.h.template secrets.h
echo "secrets.h" >> .gitignore
```

5. Upload via USB (first time)
6. Subsequent updates can be done via OTA

## Configuration

Edit `secrets.h` with your settings:

```cpp
#define WIFI_SSID     "Your_WiFi_Network"
#define WIFI_PASSWORD "Your_WiFi_Password"
#define MQTT_SERVER   "192.168.1.104"
#define MQTT_PORT     1883
```

### Optional: Static IP

Enable static IP in `secrets.h`:

```cpp
#define USE_STATIC_IP
#define LOCAL_IP    192, 168, 1, 58
#define GATEWAY     192, 168, 1, 1
#define SUBNET      255, 255, 255, 0
```

### Optional: OTA Password

Secure OTA updates by setting a password:

```cpp
#define OTA_PASSWORD "your_secure_password"
```

## OTA Firmware Updates

After initial upload, you can update firmware over WiFi:

**Arduino IDE:**
1. Tools → Port → Network Ports → your device IP
2. Upload sketch

**Command Line:**
```bash
curl -F "image=@build/sketch.ino.bin" http://<device-ip>/update
```

## MQTT Topics

| Topic | Description |
|-------|-------------|
| `Geyser/Temp` | Temperature in Celsius (published every 5 seconds) |

## Project Structure

```
Geyser_Temperature/
├── Geyser_Temperature.ino   # Main application code
├── secrets.h.template       # Template for credentials
├── .gitignore              # Git ignore rules
└── README.md               # This file
```

## License

MIT License - see LICENSE file for details.

## Author

NixonRuler
