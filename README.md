# COOLTRACK

**Dual-zone thermal monitoring and short-term temperature prediction**

Monitor. Predict. Alert.

COOLTRACK is an embedded systems prototype developed for ENG 318 — Embedded Systems at Fulbright University Vietnam.

The system combines an ESP32-S3 microcontroller, FreeRTOS, two DHT20 temperature and humidity sensors, and a Raspberry Pi gateway to monitor environmental conditions across two zones, predict near-term temperatures, and identify potential temperature imbalances.

## Project Demonstration

- [Final Project Presentation — Full Video](INSERT_VIDEO_LINK)
- [Experimental Demonstration Videos](INSERT_GOOGLE_DRIVE_FOLDER_LINK)

## Key Features

- Dual-zone temperature and humidity monitoring
- Nominal three-second sampling interval
- Local LCD display
- FreeRTOS-based task scheduling and communication
- Finite state machine for sensor health monitoring and recovery
- USB serial telemetry between the ESP32-S3 and Raspberry Pi
- Live web dashboard and CSV data logging
- One-step-ahead temperature prediction using ridge regression
- Configurable temperature imbalance alerts
- Controlled software fault injection and recovery testing

## Hardware

| Component | Purpose |
|---|---|
| YoloUNO ESP32-S3 | Embedded sensing and task management |
| Raspberry Pi 3 Model B | Gateway, data processing, machine learning and dashboard |
| 2 × DHT20 | Temperature and humidity sensing |
| TCA9548A | I2C multiplexing |
| I2C LCD | Local measurement display |

## System Architecture

DHT20 Sensors → TCA9548A → ESP32-S3 / FreeRTOS → USB Serial → Raspberry Pi → Live Dashboard

The ESP32-S3 handles sensor acquisition, local display, sensor health supervision and telemetry. The Raspberry Pi receives measurements, records data, performs short-term predictions and generates dashboard alerts.

## Repository Structure

- `COOLTRACK_Firmware_v2/` — Normal operating firmware
- `COOLTRACK_Firmware_v2_FaultTest/` — Controlled software fault-injection firmware
- `experimental_data/` — Recorded experimental datasets
- `templates/` — Web dashboard interface
- `cooltrack.py` — Raspberry Pi gateway application

## Running the Gateway

Install the required Python dependencies:

```bash
pip install flask pyserial numpy
```

Connect the ESP32-S3 to the Raspberry Pi through USB and run:

```bash
python3 cooltrack.py
```

Open the dashboard from a device on the same local network using the Raspberry Pi hostname or IP address and port 5000.

Optional arguments include `--serial /dev/ttyACM0` and `--port 5001`.

## Experimental Results

An extended-operation experiment conducted on December 30, 2026, produced the following results:

| Metric | Observed result |
|---|---:|
| Observation period | 14 h 48 min 21 s |
| Recorded measurements | 17,727 |
| Recorded sequence coverage | 99.77% |
| Matched one-step forecast evaluations | 17,665 |
| Ridge regression MAE | 0.01160 °C |
| Persistence baseline MAE | 0.01137 °C |
| ESP32-S3 application partition usage | 27.04% |
| Reported static RAM allocation | 6.80% |
| Raspberry Pi process CPU usage | 0.5% lifetime average at observation |
| Raspberry Pi process resident memory | 46.37 MiB at observation |
| Raspberry Pi CPU temperature | 46.2 °C at observation |
| Model fitting and inference | 6.59 ms in one dashboard observation |
| Controlled fault-test recovery | 3 out of 3 runs |

The persistence baseline performed slightly better than ridge regression during the extended experiment. This result highlights the importance of evaluating model complexity against meaningful baselines.

## Implementation Notes and Limitations

The ridge regression model uses the latest 300 consecutive valid training pairs, with a minimum of 20 pairs before activation. Its input features are T1, RH1, T2 and RH2, and its outputs are the temperatures of both zones at the next sampling instant.

Training uses recorded measurements rather than synthetic data. The live dashboard reports rolling prequential forecast error, not independent test-set accuracy.

Firmware sensor-health states and gateway temperature imbalance alerts are separate mechanisms. The gateway accepts legacy v1.0 frames as well as v2.0 telemetry. Version 2.0 measurements are written to `data/measurements_v2.0.csv`.

COOLTRACK is a monitoring and alerting prototype. It does not control air-conditioning equipment.

Additional physical fault testing, wider sensor placement, worst-case execution time measurements, runtime memory profiling and longer-horizon forecasting are needed before practical deployment.

The dashboard is intended for use on a trusted local network, not public Internet exposure.

## Future Work

- Wider spatial separation between sensors
- Physical hardware fault and communication failure testing
- Runtime memory and task-stack profiling
- Improved telemetry integrity and reliability
- Longer-horizon temperature forecasting

## Author

**Nguyen Ngoc Nhu Y**

ENG 318 — Embedded Systems  
Fulbright University Vietnam
