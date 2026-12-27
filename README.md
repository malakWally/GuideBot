# GuideBot 🦯🤖

A low-cost guide robot for visually impaired people, built for the **Data Acquisition Systems** course at AAST.

The robot rolls ahead of the user, senses what's in the way, and warns them through **vibration patterns in the handle**. It only moves while the handle is being held.

<p align="center"><img src="docs/guidebot.jpg" width="350" alt="GuideBot in a corridor"></p>

## Why

The white cane only checks the ground right in front of the user. It gives no warning about **head-level obstacles**, **stairs or drops**, or **wet floors**. Guide dogs are expensive and hard to get. GuideBot is our attempt at an affordable aid that covers all three.

## Hardware

| Part | Job |
|---|---|
| Arduino Mega 2560 | main controller |
| 4 × HC-SR04 ultrasonic | obstacles in front, left, right and at head level |
| 2 × TCRT5000 IR | cliff / drop detection |
| Water sensor | wet floors |
| FSR402 force sensor | is the user holding the handle? |
| LDR module | darkness → turns on the LED |
| ADXL345 accelerometer | bumps and tilt (logged) |
| ESP32-CAM | on-device AI (Edge Impulse) that recognises stairs and people |
| HW-738 vibration motor | haptic feedback in the handle |
| Active buzzer | emergencies only |
| 3W LED module | light in the dark |
| HC-06 Bluetooth | live data to a laptop or phone |
| MicroSD module | on-board data logging |
| MX1508 motor driver + 4 TT motors | drive |
| 2 × 18650 + fuse + switch | power |

Full pin map: [docs/wiring.md](docs/wiring.md)

## How it behaves

The code runs a simple priority system every loop:

1. **Handle released** → stop
2. **Cliff** → back up, stop, vibrate + buzzer
3. **Obstacle under 5 cm** → back up, stop, vibrate + buzzer
4. **Head-level obstacle** → stop
5. **Obstacle under 30 cm** → turn toward the side with more space
6. **Stairs** (camera) → stop
7. **Obstacle under 60 cm** → slow down
8. **Person** (camera) → slow down
9. **Wet floor** → slow down
10. **Clear** → drive forward

### Vibration patterns

| Situation | Pattern |
|---|---|
| Obstacle ahead | pulses that get faster as it gets closer |
| Wet floor | 2 buzzes |
| Head-level obstacle | 3 quick buzzes |
| Stairs | 1 long buzz |
| Person | light taps |
| Cliff / drop | 1 long + 1 short buzz (+ buzzer) |
| Very close obstacle | very fast pulses (+ buzzer) |

The buzzer only sounds in extreme cases, and only after the vibration has run for 1 second.

## Data logging

Every loop writes one CSV line with all sensor readings and the robot's decision:

```
time_ms,us_front,us_left,us_right,us_head,cliff_l,cliff_r,water,fsr,ldr,ax,ay,az,cam_label,cam_conf,state
```

The line is saved on the SD card in `LOG.CSV`, and also sent live to USB (115200 baud) and Bluetooth (9600 baud). After a run, open `LOG.CSV` in Excel to graph the readings.

## Camera

The ESP32-CAM runs an Edge Impulse model on the device and sends what it sees, such as `STAIRS,0.91`, to the Mega on Serial2. The Mega ignores labels below 70% confidence and forgets a label after 2 seconds without a new one.

- **Stairs** → the robot stops and gives one long vibration
- **Person** → the robot slows down and gives light taps

You can also test this without the camera by sending a label over Bluetooth, for example `STAIRS,0.9` or `PERSON,0.9`.
### ESP32-CAM Live Camera Server

The ESP32-CAM also supports a standalone camera web server
for live video monitoring over Wi-Fi.

Features:
- Live camera streaming through a web browser.
- QVGA (320 × 240) JPEG image capture.
- Automatic memory allocation based on PSRAM availability.
- Latest-frame capture mode to reduce stale frames.
- Optional flash LED control.
- Wi-Fi connectivity with local IP address reporting.

#### Running the Camera Server

1. Open the ESP32-CAM sketch in Arduino IDE.
2. Configure your Wi-Fi SSID and password locally.
3. Select the appropriate ESP32-CAM board configuration.
4. Upload the firmware.
5. Open the Serial Monitor at 115200 baud.
6. Copy the displayed IP address into your browser.

The computer and ESP32-CAM must be connected to the
same local network.

## Getting started

1. Install the [Arduino IDE](https://www.arduino.cc/en/software).
2. Install the libraries **Adafruit ADXL345** and **Adafruit Unified Sensor** (Library Manager).
3. Open `GuideBot/GuideBot.ino`, select **Arduino Mega 2560**, and upload with the robot battery **off**.
4. Open the Serial Monitor at **115200** to see live data.
5. Adjust the settings at the top of the file (speeds, distances, `FSR_HELD`, `CLIFF_NO_FLOOR`, …) to match your sensors.

## Team

 Malak Wally, Farida Tarek, Marha Khalil, Rita Moutran

Supervised by **Dr. Essam Seddik**, AAST.
