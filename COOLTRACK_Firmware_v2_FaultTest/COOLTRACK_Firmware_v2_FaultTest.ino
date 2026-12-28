
#include <Wire.h>
#include <DHT20.h>
#include <LiquidCrystal_I2C.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <freertos/queue.h>
#include <math.h>

// ========================================
// 1. HARDWARE CONFIGURATION
// ========================================

#define SDA_PIN 11
#define SCL_PIN 12

#define TCA_ADDR 0x70
#define DHT_ADDR 0x38
#define LCD_ADDR 0x21

#define SENSOR_PERIOD 3000
#define LCD_PERIOD 1000
#define SUPERVISOR_TIMEOUT 7000
#define QUEUE_DEPTH 8

DHT20 dht1;
DHT20 dht2;

LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);

// ========================================
// 2. SHARED DATA AND MUTEXES
// ========================================

struct SensorData {
  uint32_t sequence;
  uint32_t timestamp;

  float t1;
  float h1;
  float t2;
  float h2;

  bool valid1;
  bool valid2;
};

SensorData sharedData = {};

SemaphoreHandle_t i2cMutex;
SemaphoreHandle_t dataMutex;
SemaphoreHandle_t lcdReady;
QueueHandle_t sensorQueue;
QueueHandle_t serialQueue;

enum SystemState { STARTING, MONITORING, DEGRADED, RECOVERING, STALE };
struct Frame {
  SensorData data;
  SystemState state;
};
const char *stateName(SystemState state) {
  switch (state) {
    case STARTING: return "STARTING";
    case MONITORING: return "MONITORING";
    case DEGRADED: return "DEGRADED";
    case RECOVERING: return "RECOVERING";
    case STALE: return "STALE";
    default: return "UNKNOWN";
  }
}
SystemState displayState = STARTING; // protected by dataMutex


// ========================================
// 3. I2C HELPER FUNCTIONS
// ========================================

bool selectChannel(uint8_t channel) {
  if (channel > 7) return false;

  Wire.beginTransmission(TCA_ADDR);
  Wire.write(1 << channel);

  return Wire.endTransmission() == 0;
}

bool checkDevice(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

bool initialized[2] = {false, false}; // only sensor task after setup

bool readSensor(DHT20 &sensor,
                uint8_t channel,
                float &temperature,
                float &humidity) {

  if (!selectChannel(channel) || !checkDevice(DHT_ADDR)) {
    initialized[channel] = false; return false;
  }
  if (!initialized[channel]) { sensor.begin(); initialized[channel] = true; }
  if (sensor.read() != 0) { initialized[channel] = false; return false; }

  temperature = sensor.getTemperature();
  humidity = sensor.getHumidity();

  return isfinite(temperature) && isfinite(humidity) &&
         temperature >= -40 && temperature <= 85 &&
         humidity >= 0 && humidity <= 100;
}

// ========================================
// 4. THREAD-SAFE DATA ACCESS
// ========================================

// ========================================
// 5. TASK 1 - SENSOR ACQUISITION
// ========================================

void sensorTask(void *parameter) {

  TickType_t lastWake = xTaskGetTickCount();
  uint32_t sequence = 0;

  while (true) {

    SensorData current = {};

    // Lock the shared I2C bus
    xSemaphoreTake(i2cMutex, portMAX_DELAY);

    current.valid1 = readSensor(
      dht1, 0, current.t1, current.h1
    );

    current.valid2 = readSensor(
      dht2, 1, current.t2, current.h2
    );

    xSemaphoreGive(i2cMutex);

    current.sequence = ++sequence;
    current.timestamp = millis();
    if (current.sequence >= 40 && current.sequence <= 49) {
      current.valid2 = false;
      current.t2 = NAN;
      current.h2 = NAN;
    }

    // Queue transfers a complete snapshot to the event-driven supervisor.
    // A bounded wait avoids permanently blocking the acquisition task.
    xQueueSend(sensorQueue, &current, pdMS_TO_TICKS(100));

    vTaskDelayUntil(
      &lastWake,
      pdMS_TO_TICKS(SENSOR_PERIOD)
    );
  }
}

// ========================================
// 6. TASK 2 - LCD DISPLAY
// ========================================

void displaySensor(int row,
                   int id,
                   bool valid,
                   float temp,
                   float hum) {

  char line[17];

  if (valid) {
    snprintf(
      line, sizeof(line),
      "S%d:%4.1fC %4.1f%%",
      id, temp, hum
    );
  } else {
    snprintf(
      line, sizeof(line),
      "S%d: SENSOR ERR", id
    );
  }

  lcd.setCursor(0, row);

  // Pad remaining characters with spaces
  lcd.print(line);

  for (int i = strlen(line); i < 16; i++) {
    lcd.print(' ');
  }
}

void lcdTask(void *parameter) {
  while (true) {
    // Binary semaphore wakes the display on a fresh supervisor event.
    // Timeout also allows a periodic refresh at least every LCD_PERIOD.
    xSemaphoreTake(lcdReady, pdMS_TO_TICKS(LCD_PERIOD));
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    SensorData data = sharedData;
    SystemState status = displayState;
    xSemaphoreGive(dataMutex);
    xSemaphoreTake(i2cMutex, portMAX_DELAY);
    if (status == STALE) {
      lcd.setCursor(0, 0); lcd.print("DATA STALE      ");
      lcd.setCursor(0, 1); lcd.print("Waiting sensor  ");
    } else if (data.sequence > 0) {
      displaySensor(0, 1, data.valid1, data.t1, data.h1);
      displaySensor(1, 2, data.valid2, data.t2, data.h2);
    }
    xSemaphoreGive(i2cMutex);
  }
}

// Supervisor: queue-driven FSM, with timeout event for missing data.
void supervisorTask(void *parameter) {
  SystemState status = STARTING;
  uint8_t goodCount = 0;
  while (true) {
    SensorData data = {};
    if (xQueueReceive(sensorQueue, &data,
                      pdMS_TO_TICKS(SUPERVISOR_TIMEOUT)) != pdTRUE) {
      status = STALE;
      goodCount = 0;
      xSemaphoreTake(dataMutex, portMAX_DELAY);
      displayState = status;
      xSemaphoreGive(dataMutex);
      xSemaphoreGive(lcdReady);
      continue;
    }
    if (!data.valid1 || !data.valid2) {
      status = DEGRADED;
      goodCount = 0;
    } else {
      if (goodCount < 2) ++goodCount;
      status = goodCount >= 2 ? MONITORING : RECOVERING;
    }
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    sharedData = data;
    displayState = status;
    xSemaphoreGive(dataMutex);
    xSemaphoreGive(lcdReady);
    Frame frame = {data, status};
    xQueueSend(serialQueue, &frame, pdMS_TO_TICKS(100));
  }
}

// ========================================
// 7. TASK 3 - JSON SERIAL TRANSMISSION
// ========================================

void formatValue(char *buffer,
                 size_t size,
                 bool valid,
                 float value) {

  if (valid && isfinite(value)) {
    snprintf(buffer, size, "%.2f", value);
  } else {
    snprintf(buffer, size, "null");
  }
}

void serialTask(void *parameter) {

  while (true) {
    Frame frame;
    if (xQueueReceive(serialQueue, &frame, portMAX_DELAY) == pdTRUE) {
      SensorData data = frame.data;

      char t1[20], h1[20];
      char t2[20], h2[20];

      formatValue(t1, sizeof(t1),
                  data.valid1, data.t1);

      formatValue(h1, sizeof(h1),
                  data.valid1, data.h1);

      formatValue(t2, sizeof(t2),
                  data.valid2, data.t2);

      formatValue(h2, sizeof(h2),
                  data.valid2, data.h2);

      char message[400];

      snprintf(
        message, sizeof(message),

        "{\"device\":\"COOLTRACK\","
        "\"seq\":%lu,"
        "\"uptime_ms\":%lu,"
        "\"t1\":%s,\"h1\":%s,"
        "\"t2\":%s,\"h2\":%s,"
        "\"valid1\":%s,\"valid2\":%s,"
        "\"firmware\":\"2.0\",\"fsm\":\"%s\"}",

        (unsigned long)data.sequence,
        (unsigned long)data.timestamp,

        t1, h1, t2, h2,

        data.valid1 ? "true" : "false",
        data.valid2 ? "true" : "false",
        stateName(frame.state)
      );

      Serial.println(message);

    }

  }
}

// ========================================
// 8. SYSTEM INITIALIZATION
// ========================================

void fatalError(const char *message) {

  Serial.println(message);

  while (true) {
    delay(1000);
  }
}

void setup() {

  Serial.begin(115200);

  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(100000);

  delay(2000);

  Serial.println("========================");
  Serial.println("COOLTRACK Firmware v2.0");
  Serial.println("========================");

  // Check multiplexer
  if (!checkDevice(TCA_ADDR)) {
    fatalError("[ERROR] TCA9548A not found");
  }

  Serial.println("[OK] TCA9548A: 0x70");

  // Check LCD
  if (!checkDevice(LCD_ADDR)) {
    fatalError("[ERROR] LCD not found");
  }

  lcd.init();
  lcd.backlight();

  lcd.setCursor(0, 0);
  lcd.print("COOLTRACK");

  lcd.setCursor(0, 1);
  lcd.print("Starting RTOS...");

  Serial.println("[OK] LCD: 0x21");

  // Initialize Sensor 1
  if (selectChannel(0) &&
      checkDevice(DHT_ADDR)) {

    dht1.begin();
    initialized[0] = true;
    Serial.println("[OK] DHT20 CH0");
  } else {
    Serial.println("[WARN] DHT20 CH0 absent; retry during sampling");
  }

  // Initialize Sensor 2
  if (selectChannel(1) &&
      checkDevice(DHT_ADDR)) {

    dht2.begin();
    initialized[1] = true;
    Serial.println("[OK] DHT20 CH1");
  } else {
    Serial.println("[WARN] DHT20 CH1 absent; retry during sampling");
  }

  // Create RTOS communication objects
  i2cMutex = xSemaphoreCreateMutex();
  dataMutex = xSemaphoreCreateMutex();
  lcdReady = xSemaphoreCreateBinary();
  sensorQueue = xQueueCreate(QUEUE_DEPTH, sizeof(SensorData));
  serialQueue = xQueueCreate(QUEUE_DEPTH, sizeof(Frame));

  if (i2cMutex == NULL ||
      dataMutex == NULL || !lcdReady || !sensorQueue || !serialQueue) {

    fatalError("[ERROR] Mutex creation");
  }

  Serial.println("[OK] I2C Mutex");
  Serial.println("[OK] Data Mutex");
  Serial.println("[OK] Binary Semaphore + 2 Queues");
  if (xTaskCreate(supervisorTask, "SupervisorTask", 4096, NULL, 2, NULL) != pdPASS) {
    fatalError("[ERROR] Supervisor Task creation");
  }
  Serial.println("[OK] Supervisor Task");

  // Create FreeRTOS tasks
  BaseType_t s = xTaskCreate(
    sensorTask,
    "SensorTask",
    4096,
    NULL,
    2,
    NULL
  );

  BaseType_t l = xTaskCreate(
    lcdTask,
    "LCDTask",
    4096,
    NULL,
    1,
    NULL
  );

  if (s != pdPASS || l != pdPASS) {
    fatalError("[ERROR] Task creation");
  }

  Serial.println("[OK] Sensor Task");
  Serial.println("[OK] LCD Task");
  Serial.println("[OK] Starting Serial Task");

  BaseType_t p = xTaskCreate(
    serialTask,
    "SerialTask",
    4096,
    NULL,
    1,
    NULL
  );

  if (p != pdPASS) {
    fatalError("[ERROR] Serial Task creation");
  }
}

// ========================================
// 9. MAIN LOOP
// ========================================

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}