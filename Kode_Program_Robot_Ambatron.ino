#include <WiFi.h>
#include <WiFiManager.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <time.h>
#include <Adafruit_MLX90614.h>
#include <ESP32Servo.h>
#include <Firebase_ESP_Client.h>

// ================= WIFI =================
// ================= WIFI MANAGER =================
WiFiManager wifiManager;

// Firebase kirim hotspot ke web bapak
const char* firebaseURL =
  "https://garudaoperationiot-default-rtdb.asia-southeast1.firebasedatabase.app/missions/team12.json";

// Firebase kontrol robot
const char* controlFirebaseURL =
  "https://ambatron-control-default-rtdb.asia-southeast1.firebasedatabase.app/control/command.json";

//firebase kirim data status komponen
const char* statusFirebaseURL =
  "https://ambatron-control-default-rtdb.asia-southeast1.firebasedatabase.app/status.json";

// ================= PIN ESP32 =================
// L298N
const int ENA = 33;
const int ENB = 12;
const int IN1 = 25;
const int IN2 = 26;
const int IN3 = 27;
const int IN4 = 14;

// Servo
const int SERVO_CAPIT_PIN = 17;
const int SERVO_LIFT_PIN = 18;

// I2C: MLX90614 + DS3231
const int SDA_PIN = 21;
const int SCL_PIN = 22;

// Micro SD HSPI
const int SD_CS = 4;
const int SD_SCK = 16;
const int SD_MISO = 34;
const int SD_MOSI = 32;

// ================= OBJECT =================
SPIClass sdSPI(HSPI);
Adafruit_MLX90614 mlx = Adafruit_MLX90614();
Servo servoCapit;
Servo servoLift;

bool rtcOK = false;
bool mlxOK = false;
bool sdOK = false;

int motorSpeed = 150;
int capitAngle = 120;
int liftAngle = 120;
String motorState = "STOP";
String lastCommand = "X";

unsigned long lastLogTime = 0;
unsigned long lastWiFiAttempt = 0;
unsigned long lastFirebaseTime = 0;
unsigned long lastStatusFirebaseTime = 0;

//Bagian interval
const unsigned long LOG_INTERVAL = 10000;
const unsigned long WIFI_RETRY_INTERVAL = 5000;
const unsigned long FIREBASE_INTERVAL = 5000;  //kirim ke bapak
const unsigned long STATUS_FIREBASE_INTERVAL = 1000;

// ========== FIREBASE STREAM CONTROL ==========
const char* CONTROL_API_KEY = "AIzaSyB30HCq_db_jn2iWyU1w5pyuujg0Ou-fuU";

FirebaseData streamData;
FirebaseAuth controlAuth;
FirebaseConfig controlConfig;

bool streamStarted = false;

// ================= MOTOR =================
void motorStop() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, LOW);
  analogWrite(ENA, 0);
  analogWrite(ENB, 0);
  motorState = "STOP";
  lastCommand = "X";
}

void motorForward() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);
  analogWrite(ENA, motorSpeed);
  analogWrite(ENB, motorSpeed + 25);
  motorState = "MAJU";
  lastCommand = "W";
}

void motorBackward() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, HIGH);
  analogWrite(ENA, motorSpeed);
  analogWrite(ENB, motorSpeed + 40);
  motorState = "MUNDUR";
  lastCommand = "S";
}

void motorLeft() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);
  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);
  analogWrite(ENA, motorSpeed);
  analogWrite(ENB, motorSpeed);
  motorState = "KIRI";
  lastCommand = "A";
}

void motorRight() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, HIGH);
  analogWrite(ENA, motorSpeed);
  analogWrite(ENB, motorSpeed);
  motorState = "KANAN";
  lastCommand = "D";
}

// MAJU SAMBIL BELOK KIRI
void motorForwardLeft() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);

  analogWrite(ENA, motorSpeed / 8);
  analogWrite(ENB, motorSpeed);

  motorState = "MAJU KIRI";
  lastCommand = "WA";
}

// MAJU SAMBIL BELOK KANAN
void motorForwardRight() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);

  analogWrite(ENA, motorSpeed);
  analogWrite(ENB, motorSpeed / 8);

  motorState = "MAJU KANAN";
  lastCommand = "WD";
}

// ================= EKSEKUSI PERINTAH =================
void applyRobotCommand(String command) {
  command.trim();
  command.toUpperCase();

  if (command == "W") motorForward();
  else if (command == "S") motorBackward();
  else if (command == "A") motorLeft();
  else if (command == "D") motorRight();
  else if (command == "WA") motorForwardLeft();
  else if (command == "WD") motorForwardRight();
  else if (command == "X") motorStop();
}


// ================= NTP TIME / SENSOR =================
String getTimeString() {
  struct tm timeinfo;

  if (!getLocalTime(&timeinfo)) {
    rtcOK = false;
    return "--:--:--";
  }

  rtcOK = true;

  char buffer[12];
  snprintf(buffer, sizeof(buffer), "%02d:%02d:%02d",
           timeinfo.tm_hour,
           timeinfo.tm_min,
           timeinfo.tm_sec);

  return String(buffer);
}

String getDateString() {
  struct tm timeinfo;

  if (!getLocalTime(&timeinfo)) {
    rtcOK = false;
    return "Waktu belum tersedia";
  }

  rtcOK = true;

  char buffer[16];
  snprintf(buffer, sizeof(buffer), "%02d-%02d-%04d",
           timeinfo.tm_mday,
           timeinfo.tm_mon + 1,
           timeinfo.tm_year + 1900);

  return String(buffer);
}

float getObjectTemperature() {
  if (!mlxOK) return -999.0;
  return mlx.readObjectTempC();
}

float getAmbientTemperature() {
  if (!mlxOK) return -999.0;
  return mlx.readAmbientTempC();
}

// ================= FIREBASE SUHU 45 =================
void kirimDataHotspot() {
  if (WiFi.status() != WL_CONNECTED || !mlxOK) {
    return;
  }

  float objectTemp = getObjectTemperature();

  // Kirim jika suhu mencapai atau lebih dari 45
  if (objectTemp >= 45.0) {

    HTTPClient http;
    http.begin(firebaseURL);
    http.addHeader("Content-Type", "application/json");
    http.setTimeout(3000);

    String data = "{\"hotspot\":true}";
    int httpResponseCode = http.PATCH(data);

    if (httpResponseCode >= 200 && httpResponseCode < 300) {
      Serial.println("Suhu >= 45 C, hotspot true berhasil dikirim!");
    } else {
      Serial.println("Gagal mengirim hotspot true.");
      Serial.println(httpResponseCode);
    }

    http.end();
  }
}

// ================= FIREBASE TASK =================
void firebaseTask(void* parameter) {
  for (;;) {
    if (WiFi.status() == WL_CONNECTED) {
      kirimDataHotspot();
    } else {
      Serial.println("WiFi belum terhubung, Firebase menunggu...");
    }

    vTaskDelay(pdMS_TO_TICKS(FIREBASE_INTERVAL));
  }
}

// ========== FIREBASE STREAM CALLBACK ==========
// ================= FIREBASE CONTROL =================

void updateMotorSpeed(int value) {
  motorSpeed = constrain(value, 0, 255);

  Serial.print("Speed Firebase: ");
  Serial.println(motorSpeed);

  // Terapkan ulang gerakan saat speed berubah
  if (lastCommand == "W") motorForward();
  else if (lastCommand == "S") motorBackward();
  else if (lastCommand == "A") motorLeft();
  else if (lastCommand == "D") motorRight();
  else if (lastCommand == "WA") motorForwardLeft();
  else if (lastCommand == "WD") motorForwardRight();
}

void updateServoCapit(int value) {
  capitAngle = constrain(value, 0, 180);
  servoCapit.write(capitAngle);

  Serial.print("Servo capit: ");
  Serial.println(capitAngle);
}

void updateServoLift(int value) {
  liftAngle = constrain(value, 0, 180);
  servoLift.write(liftAngle);

  Serial.print("Servo lift: ");
  Serial.println(liftAngle);
}

// Membaca JSON awal dari root /control
void processControlJSON(FirebaseJson& json) {
  FirebaseJsonData result;

  json.get(result, "command");
  if (result.success && result.type == "string") {
    String command = result.stringValue;
    command.trim();
    command.toUpperCase();

    Serial.print("Command Firebase: ");
    Serial.println(command);

    applyRobotCommand(command);
  }

  json.get(result, "speed");
  if (result.success) {
    updateMotorSpeed(result.intValue);
  }

  json.get(result, "servo/capit");
  if (result.success) {
    updateServoCapit(result.intValue);
  }

  json.get(result, "servo/lift");
  if (result.success) {
    updateServoLift(result.intValue);
  }
}

// Stream callback
void streamCallback(FirebaseStream data) {
  String path = data.dataPath();

  Serial.print("Firebase path: ");
  Serial.println(path);

  // Jika Firebase mengirim JSON seluruh /control
  if (data.dataType() == "json") {
    FirebaseJson json;
    json.setJsonData(data.jsonString());

    processControlJSON(json);
    return;
  }

  // COMMAND
  if (path == "/command" && data.dataType() == "string") {
    String command = data.stringData();
    command.trim();
    command.toUpperCase();

    Serial.print("Stream command: ");
    Serial.println(command);

    applyRobotCommand(command);
  }

  // SPEED
  else if (path == "/speed") {
    updateMotorSpeed(data.intData());
  }

  // SERVO CAPIT
  else if (path == "/servo/capit") {
    updateServoCapit(data.intData());
  }

  // SERVO LIFT
  else if (path == "/servo/lift") {
    updateServoLift(data.intData());
  }

  // Firebase mengirim objek servo
  else if (path == "/servo" && data.dataType() == "json") {
    FirebaseJson json;
    json.setJsonData(data.jsonString());

    FirebaseJsonData result;

    json.get(result, "capit");
    if (result.success) {
      updateServoCapit(result.intValue);
    }

    json.get(result, "lift");
    if (result.success) {
      updateServoLift(result.intValue);
    }
  }
}

void streamTimeoutCallback(bool timeout) {
  if (timeout) {
    Serial.println("Firebase Stream timeout, stream akan dilanjutkan.");
  }

  if (!streamData.httpConnected()) {
    Serial.println(streamData.errorReason());
  }
}

// ================= KIRIM MONITORING KE FIREBASE =================

void kirimStatusFirebase() {
  if (WiFi.status() != WL_CONNECTED) {
    return;
  }

  float objectTemp = getObjectTemperature();
  float ambientTemp = getAmbientTemperature();

  String timeText = getTimeString();
  String dateText = getDateString();

  String json = "{";
  json += "\"temperature\":" + String(objectTemp, 1) + ",";
  json += "\"ambient\":" + String(ambientTemp, 1) + ",";
  json += "\"time\":\"" + timeText + "\",";
  json += "\"date\":\"" + dateText + "\",";
  json += "\"motor\":\"" + motorState + "\",";
  json += "\"sd\":\"" + String(sdOK ? "OK" : "ERROR") + "\",";
  json += "\"mlx\":\"" + String(mlxOK ? "OK" : "ERROR") + "\",";
  json += "\"rtc\":\"" + String(rtcOK ? "OK" : "ERROR") + "\"";
  json += "}";

  HTTPClient http;

  http.begin(statusFirebaseURL);
  http.addHeader("Content-Type", "application/json");
  http.setTimeout(2500);

  int responseCode = http.PUT(json);

  if (responseCode >= 200 && responseCode < 300) {
    Serial.println("Monitoring berhasil dikirim ke Firebase.");
  } else {
    Serial.print("Monitoring Firebase gagal: ");
    Serial.println(responseCode);
  }

  http.end();
}

// ================= MICRO SD =================
void initializeSD() {
  sdSPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);

  if (SD.begin(SD_CS, sdSPI)) {
    sdOK = true;

    if (!SD.exists("/robot_log.csv")) {
      File file = SD.open("/robot_log.csv", FILE_WRITE);

      if (file) {
        file.println("Tanggal,Waktu,Suhu_Objek,Suhu_Lingkungan");
        file.close();
      } else {
        sdOK = false;
      }
    }
  } else {
    sdOK = false;
    Serial.println("Micro SD gagal diinisialisasi");
  }
}

void saveLog() {
  if (!sdOK) return;

  File file = SD.open("/robot_log.csv", FILE_APPEND);

  if (!file) {
    sdOK = false;
    Serial.println("Gagal membuka file log Micro SD");
    return;
  }

  String objectTemp = mlxOK ? String(getObjectTemperature(), 1) : "NA";
  String ambientTemp = mlxOK ? String(getAmbientTemperature(), 1) : "NA";
  String dateText = rtcOK ? getDateString() : "NA";
  String timeText = rtcOK ? getTimeString() : "NA";

  file.print(dateText);
  file.print(",");
  file.print(timeText);
  file.print(",");
  file.print(objectTemp);
  file.print(",");
  file.println(ambientTemp);
  file.close();
}


// ================= SETUP =================
void setup() {
  Serial.begin(115200);

  pinMode(ENA, OUTPUT);
  pinMode(ENB, OUTPUT);
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);
  motorStop();

  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);

  servoCapit.setPeriodHertz(50);
  servoLift.setPeriodHertz(50);
  servoCapit.attach(SERVO_CAPIT_PIN, 500, 2400);
  servoLift.attach(SERVO_LIFT_PIN, 500, 2400);
  servoCapit.write(capitAngle);
  servoLift.write(liftAngle);

  Wire.begin(SDA_PIN, SCL_PIN);

  if (mlx.begin()) {
    mlxOK = true;
    Serial.println("MLX90614 siap");
  } else {
    mlxOK = false;
    Serial.println("MLX90614 tidak ditemukan");
  }

  initializeSD();

  // WiFi digunakan untuk dashboard web dan Firebase
  // ================= WIFI MANAGER =================
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);

  Serial.println("Memulai Portal WiFi...");

  if (wifiManager.startConfigPortal("AMBATRON-WIFI", "makandulu")) {
    Serial.println("WiFi berhasil terhubung!");
    Serial.print("IP ESP32: ");
    Serial.println(WiFi.localIP());

    configTime(7 * 3600, 0,
               "pool.ntp.org",
               "time.google.com",
               "time.nist.gov");

    Serial.println("Sinkronisasi waktu NTP...");

    struct tm timeinfo;
    if (getLocalTime(&timeinfo, 10000)) {
      rtcOK = true;
      Serial.println("Waktu NTP berhasil disinkronisasi!");
      Serial.println(&timeinfo, "%d-%m-%Y %H:%M:%S");
    } else {
      rtcOK = false;
      Serial.println("Sinkronisasi NTP gagal!");
    }
  } else {
    Serial.println("WiFi belum terhubung.");
  }

  // ========== FIREBASE STREAM SETUP ==========
  if (WiFi.status() == WL_CONNECTED) {

    controlConfig.api_key = CONTROL_API_KEY;

    controlConfig.database_url =
      "https://ambatron-control-default-rtdb.asia-southeast1.firebasedatabase.app";

    Serial.println("Firebase sign up anonymous...");

    if (Firebase.signUp(&controlConfig, &controlAuth, "", "")) {
      Serial.println("Anonymous sign up berhasil!");
    } else {
      Serial.println("Anonymous sign up gagal:");
      Serial.println(controlConfig.signer.signupError.message.c_str());
    }

    Firebase.begin(&controlConfig, &controlAuth);
    Firebase.reconnectWiFi(true);

    Serial.println("Firebase initialization selesai.");
  }

  // Jalankan Firebase pada Core 0
  xTaskCreatePinnedToCore(
    firebaseTask,
    "FirebaseTask",
    10000,
    NULL,
    1,
    NULL,
    0);
}

// ================= LOOP =================
void loop() {
  // Membuka Firebase Stream
  // ================= FIREBASE STREAM =================

  if (WiFi.status() == WL_CONNECTED && Firebase.ready()) {

    if (!streamStarted) {

      Serial.println("Firebase siap, membuka Stream...");

      if (Firebase.RTDB.beginStream(&streamData, "/control")) {

        Firebase.RTDB.setStreamCallback(
          &streamData,
          streamCallback,
          streamTimeoutCallback);

        streamStarted = true;
        Serial.println("Firebase Stream /control berhasil dimulai!");

      } else {

        Serial.println("Gagal membuka Stream:");
        Serial.println(streamData.errorReason());
      }
    }

    if (streamStarted) {
      Firebase.RTDB.readStream(&streamData);
    }
  }

  // ================= FIREBASE MONITORING =================

  if (WiFi.status() == WL_CONNECTED && millis() - lastStatusFirebaseTime >= STATUS_FIREBASE_INTERVAL) {

    lastStatusFirebaseTime = millis();
    kirimStatusFirebase();
  }

  // ================= WIFI RECONNECT =================
  if (WiFi.status() != WL_CONNECTED && millis() - lastWiFiAttempt >= WIFI_RETRY_INTERVAL) {

    lastWiFiAttempt = millis();

    Serial.println("WiFi terputus, mencoba reconnect...");
    WiFi.reconnect();
  }

  // Logging MicroSD
  if (millis() - lastLogTime >= LOG_INTERVAL) {
    lastLogTime = millis();
    saveLog();
  }
}
