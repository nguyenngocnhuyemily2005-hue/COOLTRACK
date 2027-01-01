
# COOLTRACK

### Dual-zone thermal monitoring and short-term temperature forecasting

An embedded systems project integrating ESP32-S3, FreeRTOS, Raspberry Pi, and lightweight machine learning for environmental monitoring, temperature forecasting, and configurable imbalance alerts.

![ESP32-S3](https://img.shields.io/badge/ESP32--S3-Embedded_Sensing-1F6F78)
![FreeRTOS](https://img.shields.io/badge/FreeRTOS-Task_Management-1F6F78)
![Raspberry Pi](https://img.shields.io/badge/Raspberry_Pi-Edge_Computing-C51A4A)
![Python](https://img.shields.io/badge/Python-Gateway-3776AB)
![Flask](https://img.shields.io/badge/Flask-Web_Dashboard-14213D)
![Version](https://img.shields.io/badge/Version-2.0-1F6F78)

**Monitor. Predict. Alert.**

**Author:** Nguyen Ngoc Nhu Y  
**Course:** ENG 318 — Embedded Systems  
**Institution:** Fulbright University Vietnam  
**Project type:** Individual final project  
**Academic year:** 2026–2027

---

## 1. Project Overview

COOLTRACK is a working prototype designed to monitor temperature and humidity in two locations, predict their next temperature readings, and identify potential temperature imbalances.

The project was motivated by the observation that temperature can vary between different locations within an indoor environment, even when they are served by the same cooling system.

Rather than relying on a single measurement, COOLTRACK collects data from two sensors and combines embedded sensing with local edge computing.

The system focuses on three main functions:

- **Monitor:** Collect temperature and humidity measurements from two sensors every three seconds.
- **Predict:** Estimate the next temperature reading for each sensor using ridge regression trained on recent measurements.
- **Alert:** Compare measured and predicted temperature differences against a configurable threshold.

COOLTRACK is a monitoring and alerting prototype. It does not directly control air conditioners, fans, or other cooling equipment.

## 2. Final Project Presentation

**[Watch the complete COOLTRACK project presentation](https://drive.google.com/file/d/1YsFvw_-0lkwGLRnwc4I9kCP7-kW8ia83/view?usp=sharing)**

The presentation combines technical animations, actual hardware photographs, dashboard recordings, experimental data, and personal reflections to explain how the system was designed, implemented, tested, and evaluated.

It covers twelve sections:

1. Project Introduction
2. Problem Statement
3. Monitor, Predict, Alert
4. Physical Prototype & Hardware
5. System Architecture & Data Flow
6. FreeRTOS & Task Communication
7. Finite State Machine
8. Raspberry Pi & Live Dashboard
9. Machine Learning
10. Experimental Testing & Fault Recovery
11. Performance & Resource Usage
12. Conclusion & Reflection

Additional experimental recordings, including the LCD and dashboard fault-recovery demonstrations, are available here:

**[Project video folder and experimental recordings](https://drive.google.com/drive/folders/1RIgTUynrZNRhCloOW0cBr8SnHr8Fi5S6?usp=sharing)**

## 3. Physical Prototype

![Actual COOLTRACK prototype](assets/prototype.jpg)

*The actual working COOLTRACK prototype, including the YoloUNO ESP32-S3, Raspberry Pi, two DHT20 sensors, I²C multiplexer, and LCD.*

The prototype was assembled and tested using physical hardware. Sensor measurements were collected directly from the environment rather than generated synthetically.

### Hardware Components

| Component | Purpose |
|---|---|
| YoloUNO ESP32-S3 | Embedded sensing and FreeRTOS task management |
| Raspberry Pi 3 Model B | Local data processing, logging, forecasting, and web dashboard |
| DHT20 × 2 | Temperature and relative humidity measurements |
| TCA9548A | I²C channel multiplexing |
| 16×2 I²C LCD | Local measurement display and fault indications |
| USB cable | Serial communication between ESP32-S3 and Raspberry Pi |
| Breadboard and connecting wires | Hardware integration |

### I²C Configuration

| Device | Address | Connection |
|---|---|---|
| TCA9548A multiplexer | `0x70` | Main I²C bus |
| DHT20 — Sensor 1 | `0x38` | Multiplexer channel 0 |
| DHT20 — Sensor 2 | `0x38` | Multiplexer channel 1 |
| 16×2 LCD | `0x21` | Main I²C bus |

ESP32-S3 I²C pins:

- SDA: GPIO 11
- SCL: GPIO 12

Both DHT20 sensors use the same I²C address. The TCA9548A allows the firmware to access each sensor independently by selecting its corresponding channel.

## 4. System Architecture

COOLTRACK separates embedded sensing from higher-level data processing.

```mermaid
flowchart TD
    S1["DHT20 — Sensor 1"] --> M["TCA9548A I2C Multiplexer"]
    S2["DHT20 — Sensor 2"] --> M
    M --> E["YoloUNO ESP32-S3"]
    E --> LCD["16×2 LCD"]
    E -->|USB Serial / JSON| R["Raspberry Pi 3 Model B"]
    R --> CSV["CSV Data Logging"]
    R --> ML["Ridge Regression"]
    R --> WEB["Flask Dashboard"]
    ML --> WEB
    WEB --> B["Local Web Browser"]
```

### Embedded Layer — ESP32-S3

- Reads both temperature and humidity sensors.
- Coordinates concurrent operations using FreeRTOS.
- Maintains the firmware finite state machine.
- Updates the local LCD.
- Transmits structured telemetry to the Raspberry Pi.

### Edge Computing Layer — Raspberry Pi

- Receives and validates serial telemetry.
- Coordinates receiving and processing threads.
- Stores measurements in CSV files.
- Trains and evaluates the temperature forecasting model.
- Determines dashboard alert conditions.
- Serves a live dashboard over the local network.

The forecasting model runs on the Raspberry Pi, not on the ESP32-S3.

## 5. FreeRTOS Implementation

The ESP32-S3 firmware separates sensing, supervision, communication, and display updates into four application tasks.

| Task | Priority | Main Responsibility |
|---|---:|---|
| Sensor Task | 2 | Read both DHT20 sensors |
| Supervisor Task | 2 | Validate measurements and manage firmware states |
| Serial Task | 1 | Transmit structured telemetry |
| LCD Task | 1 | Update the local display |

### Inter-task Communication

| Mechanism | Purpose |
|---|---|
| `sensorQueue` | Transfers measurements from Sensor Task to Supervisor Task |
| `serialQueue` | Transfers telemetry to Serial Task |
| `lcdReady` | Binary semaphore used for LCD update notification |
| `dataMutex` | Protects shared measurement data |
| `i2cMutex` | Protects access to the shared I²C bus |

```mermaid
flowchart LR
    S["Sensor Task"] --> SQ["sensorQueue"]
    SQ --> SUP["Supervisor Task"]
    SUP --> TQ["serialQueue"]
    TQ --> SER["Serial Task"]
    SUP --> D["Shared Measurements"]
    D --> LCD["LCD Task"]
    SUP -. lcdReady .-> LCD
```

The synchronization mechanisms serve different purposes:

- Queues transfer data between tasks.
- The binary semaphore signals that an LCD update is available.
- Mutexes protect shared resources from concurrent access.

This design separates application responsibilities and reduces direct dependencies between tasks.

The nominal sensor sampling period is **3,000 milliseconds**.

## 6. Finite State Machine

Firmware version 2.0 introduces an explicit finite state machine managed by the Supervisor Task.

| State | Description |
|---|---|
| `STARTING` | Initial firmware state |
| `RECOVERING` | First valid sample received during startup or recovery |
| `MONITORING` | Normal sensor acquisition |
| `DEGRADED` | At least one sensor reading is invalid |
| `STALE` | No new sample received within the Supervisor timeout |

### Normal Startup and Recovery

```mermaid
stateDiagram-v2
    [*] --> STARTING
    STARTING --> RECOVERING: First valid sample
    RECOVERING --> MONITORING: Second consecutive valid sample
    MONITORING --> MONITORING: Valid sample
    MONITORING --> DEGRADED: Invalid sample
    RECOVERING --> DEGRADED: Invalid sample
    STARTING --> DEGRADED: Invalid sample
    STALE --> DEGRADED: Invalid sample
    DEGRADED --> RECOVERING: Valid sample
    STALE --> RECOVERING: Valid sample
    MONITORING --> STALE: Queue timeout
    DEGRADED --> STALE: Queue timeout
    RECOVERING --> STALE: Queue timeout
    STARTING --> STALE: Queue timeout
```

*Simplified state-transition diagram. Repeated fault conditions may retain the current fault state.*

Two consecutive valid samples are required to establish or restore normal monitoring. An invalid reading or a missing-sample timeout resets the consecutive-valid-sample counter.

### Missing Data Detection

The firmware and Raspberry Pi gateway use separate mechanisms:

| Layer | Condition | Result |
|---|---|---|
| ESP32-S3 | Supervisor queue receive timeout of 7 seconds | Firmware enters `STALE` |
| Raspberry Pi | No fresh telemetry for more than 10 seconds | Dashboard indicates no fresh data |

In the current firmware, a Supervisor timeout does not generate a new `STALE` telemetry frame. The Raspberry Pi therefore detects missing telemetry independently rather than relying on receiving a `STALE` message.

Firmware state, gateway freshness, and temperature imbalance alerts describe different aspects of system behavior.

## 7. Raspberry Pi Gateway and Live Dashboard

The Raspberry Pi gateway is implemented in Python using:

- `pyserial` for USB serial communication.
- `threading` for concurrent receiving and processing.
- `queue` for bounded telemetry buffering.
- NumPy for numerical computations.
- Flask for the local web dashboard.
- CSV files for persistent measurement logging.

### Thread Communication

The receiving thread reads newline-delimited JSON messages, parses and validates telemetry, and inserts accepted frames into a bounded queue.

A counting semaphore signals data availability to the processing thread.

The processing thread retrieves queued frames, updates the forecasting model, evaluates alert conditions, logs measurements, and updates shared dashboard data.

The telemetry queue has a capacity of 100 frames. When it is full, a new frame is rejected and the drop counter is incremented.

### Live Dashboard

![COOLTRACK live dashboard](assets/dashboard.png)

*Actual dashboard captured during the extended operation experiment on December 30, 2026.*

The dashboard presents:

- Current temperature and relative humidity for both sensors.
- Temperature and humidity differences.
- Live temperature history.
- One-step-ahead temperature predictions.
- Rolling forecast mean absolute error.
- Model fitting and inference time.
- Gateway processing statistics.
- Firmware version and FSM state.
- Configurable temperature imbalance threshold.
- Recent measurements and CSV download.

The dashboard is intended for use on a trusted local network. It is not designed as a publicly exposed Internet service.

## 8. Machine Learning

COOLTRACK uses lightweight ridge regression to forecast the next temperature measurement for both sensors.

### Input Features and Prediction Targets

The input vector at sample \(t\) consists of four measured variables:

$$
x_t = [T_{1,t}, RH_{1,t}, T_{2,t}, RH_{2,t}]
$$

The prediction targets are the two temperatures at the next sample:

$$
y_{t+1} = [T_{1,t+1}, T_{2,t+1}]
$$

Since the nominal sampling period is three seconds, this represents a nominal three-second-ahead prediction.

### Training Strategy

- Training data consists of actual sensor measurements.
- Training pairs are constructed from consecutive valid samples.
- A minimum of 20 training pairs is required.
- The rolling training window contains up to 300 pairs.
- Input features are standardized before fitting.
- Ridge regression is implemented using NumPy.
- Training restarts when the gateway application restarts.

### Forecast Evaluation

The live gateway follows a prequential evaluation approach:

1. Predict the next temperature measurement.
2. Receive the next actual measurement.
3. Compare the previous prediction against the observation.
4. Update the training data and fit the model again.

The dashboard reports a rolling mean absolute error over recent evaluated forecasts.

This is an online forecasting metric, not independent held-out test-set accuracy.

### Comparison with a Persistence Baseline

An offline persistence baseline was evaluated using the same matched observations from the extended operation experiment.

The persistence baseline assumes that the next temperature equals the current temperature.

| Model | Mean Absolute Error |
|---|---:|
| Ridge regression | 0.01160 °C |
| Persistence baseline | 0.01137 °C |

Evaluation scope: **17,665 matched one-step-ahead evaluations.**

Persistence achieved a slightly lower mean absolute error, by approximately 0.00023 °C, under the observed experimental conditions.

The results do not establish that ridge regression is superior to a simpler forecasting method. They demonstrate that model complexity should be evaluated against a meaningful baseline, especially when predicting slowly changing environmental measurements over a short horizon.

Persistence was evaluated offline as a reference and was not deployed in the live gateway.

### Temperature Imbalance Alerts

The predicted temperature difference is calculated as:

$$
\Delta T_{\mathrm{predicted}} = \left|\hat{T}_{1,t+1}-\hat{T}_{2,t+1}\right|
$$

The dashboard compares this difference with a user-defined threshold.

The alert logic evaluates conditions in the following order:

1. Sensor error.
2. Forecast imbalance.
3. Measured imbalance.
4. Normal monitoring.

The default threshold is 1.0 °C and can be adjusted through the dashboard.

This threshold is a prototype demonstration setting, not a validated thermal comfort standard.

## 9. Experimental Testing

The system was evaluated through normal monitoring, configurable alert demonstrations, controlled software fault injection, and extended operation.

### 9.1 Normal Operation

The prototype demonstrated:

- Periodic acquisition from both DHT20 sensors.
- Local LCD updates.
- USB serial telemetry.
- Raspberry Pi processing and CSV logging.
- Live dashboard visualization.
- Online temperature forecasting.

### 9.2 Configurable Alert Demonstration

The alert threshold was adjusted through the dashboard to demonstrate how the system responds to different temperature imbalance conditions.

A forecast imbalance alert does not necessarily indicate a sensor failure. The firmware can remain in `MONITORING` while a temperature imbalance alert is active.

### 9.3 Controlled Software Fault Injection

A separate firmware sketch was used to deliberately invalidate Sensor 2 measurements for sequence numbers 40–49.

```cpp
if (current.sequence >= 40 && current.sequence <= 49) {
    current.valid2 = false;
    current.t2 = NAN;
    current.h2 = NAN;
}
```

The test deliberately modifies the measurement validity and values in software. It does not physically disconnect the sensor.

The normal hardware configuration and Supervisor FSM are retained.

### Observed Recovery Sequence

| Sequence | Observed firmware state |
|---|---|
| 39 | `MONITORING` |
| 40–49 | `DEGRADED` |
| 50 | `RECOVERING` |
| 51 | `MONITORING` |

Across three recorded fault-injection runs:

| Observation | Result |
|---|---:|
| Recorded invalid Sensor 2 samples classified as `DEGRADED` | 29/29 |
| Recorded invalid Sensor 2 samples with Sensor 1 remaining valid | 29/29 |
| Runs recovering to `MONITORING` | 3/3 |

Sequence 40 was not recorded in the first run, resulting in 29 recorded invalid samples rather than 30.

The LCD and dashboard demonstrations were recorded during separate test runs after separate YoloUNO resets. Their displayed measurements are therefore not synchronized.

The normal firmware was restored after controlled fault testing.

**[View the experimental fault-recovery recordings](https://drive.google.com/drive/folders/1RIgTUynrZNRhCloOW0cBr8SnHr8Fi5S6?usp=sharing)**

These results demonstrate recovery from the specific injected software fault. Physical sensor disconnection, electrical faults, and other hardware failure modes require additional testing.

## 10. Performance and Resource Usage

### 10.1 Extended Operation

An additional extended operation experiment was conducted on December 30, 2026.

| Metric | Observed Result |
|---|---:|
| Observation period | 14 h 48 min 21 s |
| Recorded measurements | 17,727 |
| Expected sequence positions within the recorded range | 17,768 |
| Missing sequence positions | 41 |
| Recorded sequence coverage | 99.77% |
| Valid Sensor 1 measurements | 17,727/17,727 |
| Valid Sensor 2 measurements | 17,727/17,727 |
| Recorded `MONITORING` states | 17,727/17,727 |

The recorded sequence coverage is calculated as:

$$
\frac{17727}{17768}\times100
\approx99.77\%
$$

The recorded measurements demonstrate sampling behavior consistent with the nominal three-second period.

However, 41 sequence positions were missing, and their cause was not independently established. Therefore, the result should not be interpreted as lossless telemetry delivery.

### 10.2 ESP32-S3 Firmware Memory Footprint

![ESP32-S3 compilation output](assets/esp32_compilation.png)

*Arduino IDE compilation output from the firmware build on December 28, 2026.*

| Resource | Reported Usage | Available Budget | Calculated Percentage |
|---|---:|---:|---:|
| Application program storage | 354,399 bytes | 1,310,720 bytes | 27.04% |
| Static/global RAM allocation | 22,296 bytes | 327,680 bytes | 6.80% |

Board configuration:

- Board profile: ESP32S3 Dev Module.
- Configured flash size: 4 MB.
- Configured CPU frequency: 240 MHz.
- PSRAM: Disabled.
- Default application partition: 1.25 MiB.
- USB CDC on boot: Enabled.

The application storage percentage refers to the configured application partition, not the entire flash device.

The RAM percentage refers to the compile-time memory allocation reported by Arduino IDE. It does not represent total runtime RAM usage, FreeRTOS stack utilization, or peak heap consumption.

### 10.3 Raspberry Pi Resource Usage

A resource-usage snapshot was collected on December 30, 2026, at approximately 15:28.

| Metric | Observed Result |
|---|---:|
| Gateway process elapsed time | 14 h 42 min 19 s |
| Process CPU usage — lifetime average | 0.5% |
| Process resident memory (RSS) | 47,484 KiB |
| Process resident memory (converted) | 46.37 MiB |
| Process memory percentage | 5.1% |
| CPU temperature | 46.2 °C |
| System swap used | 0 B |

The CPU percentage is the lifetime average reported by `ps`. Resident memory and temperature are snapshot measurements, not recorded peak values.

### 10.4 Bounded Data Structures

| Data Structure | Capacity |
|---|---:|
| Telemetry queue | 100 frames |
| Dashboard history | 240 samples |
| Machine learning training window | 300 pairs |
| Rolling forecast error history | 100 errors |

The rolling collections retain recent information while preventing indefinite growth in these in-memory data structures.

CSV files are stored persistently on disk and continue to grow as additional measurements are recorded.

### 10.5 Model Computation Time

A dashboard snapshot during extended operation reported a combined model fitting and inference time of **6.59 ms**, with 300 training pairs.

Relative to the nominal sampling period:

$$
\frac{6.59}{3000}\times100
\approx0.22\%
$$

This suggests that the model computation was lightweight relative to the sampling period under the observed conditions.

The measurement does not represent end-to-end system latency or worst-case execution time.

## 11. Experimental Datasets

The `experimental_data/` directory contains recorded measurements from different development and evaluation stages.

| Dataset | Description |
|---|---|
| [V1.0 Full Measurements](experimental_data/COOLTRACK_v1.0_Full_Measurements.csv) | Measurements from the initial implementation |
| [V2.0 Full Measurements](experimental_data/COOLTRACK_v2.0_Full_Measurements.csv) | Earlier measurement export from firmware/gateway version 2.0 |
| [V2.0 Final Run](experimental_data/COOLTRACK_v2.0_Final_Run.csv) | Expanded version 2.0 dataset, including controlled fault-injection runs |
| [V2 Demo Measurements](experimental_data/COOLTRACK_v2_Demo_Measurements_2026-12-30.csv) | Measurements used for the dashboard and forecasting demonstrations |
| [V2 Extended Run](experimental_data/COOLTRACK_v2_Extended_Run_2026-12-30.csv) | Extended operation dataset used for sequence coverage, forecasting, and performance evaluation |

### Dataset Overlap

These files represent different export points and should not be treated as five independent datasets.

- The V2.0 Full Measurements dataset overlaps with the V2.0 Final Run dataset.
- The V2 Demo Measurements dataset overlaps with the V2 Extended Run dataset.

The earlier exports are retained for documentation and historical reference.

For aggregate analysis, overlapping records should be identified and excluded to avoid double-counting.

The original recorded datasets are preserved. Missing sequence positions should not be silently filled or treated as observed measurements.

## 12. Repository Structure

```text
COOLTRACK/
├── COOLTRACK_Firmware_v2/
│   └── COOLTRACK_Firmware_v2.ino
├── COOLTRACK_Firmware_v2_FaultTest/
│   └── Fault-injection firmware sketch
├── assets/
│   ├── prototype.jpg
│   ├── dashboard.png
│   └── esp32_compilation.png
├── experimental_data/
│   ├── COOLTRACK_v1.0_Full_Measurements.csv
│   ├── COOLTRACK_v2.0_Final_Run.csv
│   ├── COOLTRACK_v2.0_Full_Measurements.csv
│   ├── COOLTRACK_v2_Demo_Measurements_2026-12-30.csv
│   └── COOLTRACK_v2_Extended_Run_2026-12-30.csv
├── templates/
│   └── index.html
├── cooltrack.py
└── README.md
```

The main implementation consists of:

- [Normal ESP32-S3 firmware](COOLTRACK_Firmware_v2/)
- [Controlled fault-injection firmware](COOLTRACK_Firmware_v2_FaultTest/)
- [Raspberry Pi gateway](cooltrack.py)
- [Dashboard HTML template](templates/index.html)
- [Experimental datasets](experimental_data/)

## 13. Installation and Usage

### 13.1 ESP32-S3 Firmware

Requirements:

- Arduino IDE.
- ESP32 Arduino board support.
- DHT20 library.
- LiquidCrystal_I2C library.
- FreeRTOS support provided by the ESP32 Arduino framework.

Open the normal firmware sketch in:

```text
COOLTRACK_Firmware_v2/
```

Select the ESP32S3 Dev Module board profile and configure USB CDC and the appropriate serial port.

Verify the I²C connections, multiplexer channels, sensor wiring, and GPIO assignments before uploading the firmware.

Use the normal firmware for regular monitoring. The separate fault-test firmware is intended only for controlled experiments.

### 13.2 Raspberry Pi Gateway

Requirements:

- Python 3
- Flask
- pyserial
- NumPy

Clone the repository:

```bash
git clone https://github.com/nguyenngocnhuyemily2005-hue/COOLTRACK.git
cd COOLTRACK
```

Create and activate a Python virtual environment if needed:

```bash
python3 -m venv --system-site-packages .venv
source .venv/bin/activate
```

Install the required Python packages:

```bash
python3 -m pip install flask pyserial numpy
```

Connect the ESP32-S3 to the Raspberry Pi through USB.

Check the available serial devices:

```bash
ls -l /dev/serial/by-id/
ls -l /dev/ttyACM* /dev/ttyUSB* 2>/dev/null
```

Start the gateway:

```bash
python3 cooltrack.py
```

An explicit serial port can also be specified:

```bash
python3 cooltrack.py --serial /dev/ttyACM0
```

The gateway uses port 5000 by default. An alternative port can be specified if necessary:

```bash
python3 cooltrack.py --port 5001
```

### 13.3 Accessing the Dashboard

From a browser on the same local network, open:

```text
http://<raspberry-pi-ip-address>:5000
```

During project development, the Raspberry Pi hostname was:

```text
embedded-yemily.local
```

The original development dashboard was accessed at:

```text
http://embedded-yemily.local:5000
```

The hostname and serial device may differ on another installation.

Version 2.0 measurements are logged to:

```text
data/measurements_v2.0.csv
```

The gateway also accepts legacy version 1.0 telemetry, for which the firmware FSM is reported as `UNKNOWN`.

Press `Ctrl+C` in the gateway terminal to stop the application.

## 14. Limitations

COOLTRACK demonstrates the feasibility of combining embedded sensing, multitasking, local data processing, and lightweight forecasting on resource-constrained hardware.

Several limitations remain:

- Only two sensor locations were evaluated.
- Sensor placement was constrained by the prototype wiring.
- The forecasting horizon is limited to one sampling interval.
- Ridge regression did not outperform the persistence baseline in the extended-run evaluation.
- Forecasting performance was not independently validated across multiple rooms, seasons, or operating conditions.
- Controlled software fault injection does not cover all physical hardware failures.
- The cause of missing sequence positions was not established.
- Worst-case execution time and peak runtime memory usage were not measured.
- The alert threshold is not a validated thermal comfort standard.
- The prototype does not perform closed-loop cooling control.

These limitations define the scope of the current implementation and provide directions for further development.

## 15. Future Work

Potential improvements include:

### Environmental Validation

- Increase the distance between sensor locations.
- Evaluate different indoor layouts and cooling conditions.
- Collect longer and more diverse experimental datasets.

### Fault Tolerance

- Test physical sensor and communication failures.
- Evaluate recovery under additional hardware fault conditions.
- Improve telemetry integrity checking and delivery mechanisms.

### Embedded Performance

- Measure worst-case task execution times.
- Profile FreeRTOS task stack utilization.
- Monitor runtime heap and peak memory usage.

### Machine Learning

- Evaluate longer forecasting horizons.
- Compare additional models against simple baselines.
- Assess forecasting performance under different environmental conditions.

These are proposed improvements rather than features implemented in the current prototype.

## 16. Personal Reflection

This project gave me an opportunity to connect embedded systems concepts with the practical challenges of building a working system.

Implementing FreeRTOS helped me understand how tasks, queues, mutexes, and semaphores interact beyond individual classroom exercises. Hardware troubleshooting also taught me to verify actual pin functions and connections rather than relying only on wire colors.

The machine learning evaluation was another important lesson. A more complex model does not necessarily produce better predictions, and a meaningful baseline is essential when evaluating performance.

Throughout the project, I learned that building a working prototype is only one part of engineering. Testing its behavior, understanding its limitations, documenting failures, and identifying realistic improvements are equally important.

Good engineering is not just about making something work. It is also about understanding why it works, how it fails, and how it can be improved.

## 17. Author and Acknowledgements

**Nguyen Ngoc Nhu Y**  
Fulbright University Vietnam  
ENG 318 — Embedded Systems  
Individual Final Project, 2026–2027

I would like to thank Dr. Le Trong Nhan for his guidance throughout the course and for providing the hardware resources that made this project possible.

---

**COOLTRACK — Monitor. Predict. Alert.**
