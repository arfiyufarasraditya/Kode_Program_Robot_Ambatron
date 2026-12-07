/*
  CAMVISION - ESP32-CAM AI Thinker + WiFiManager
  Stream : http://ESP32_IP:81/stream
  Flash  : http://ESP32_IP/flash?state=on|off
  Camera : http://ESP32_IP/camera?resolution=QVGA&quality=14&brightness=0&contrast=0&saturation=0&vflip=0&hmirror=1

  WiFi Config Portal:
  SSID     : CAMVISION-WIFI
  Password : makandulu
*/

#include "esp_camera.h"
#include <WiFi.h>
#include <WiFiManager.h>
#include <WebServer.h>
#include "esp_http_server.h"

// ================= WIFI MANAGER =================
WiFiManager wifiManager;

// ================= PIN CAMERA =================
#define PWDN_GPIO_NUM 32
#define RESET_GPIO_NUM -1
#define XCLK_GPIO_NUM 0
#define SIOD_GPIO_NUM 26
#define SIOC_GPIO_NUM 27
#define Y9_GPIO_NUM 35
#define Y8_GPIO_NUM 34
#define Y7_GPIO_NUM 39
#define Y6_GPIO_NUM 36
#define Y5_GPIO_NUM 21
#define Y4_GPIO_NUM 19
#define Y3_GPIO_NUM 18
#define Y2_GPIO_NUM 5
#define VSYNC_GPIO_NUM 25
#define HREF_GPIO_NUM 23
#define PCLK_GPIO_NUM 22
#define FLASH_LED_PIN 4

// ================= SERVER =================
WebServer controlServer(80);
httpd_handle_t streamServer = NULL;
sensor_t *cameraSensor = NULL;

// ================= RESOLUTION =================
framesize_t getFrameSize(String name) {
  name.toUpperCase();

  if (name == "VGA") return FRAMESIZE_VGA;
  if (name == "SVGA") return FRAMESIZE_SVGA;
  if (name == "XGA") return FRAMESIZE_XGA;
  if (name == "SXGA") return FRAMESIZE_SXGA;
  if (name == "UXGA") return FRAMESIZE_UXGA;

  return FRAMESIZE_QVGA;
}

// ================= STREAM HANDLER =================
static esp_err_t streamHandler(httpd_req_t *req) {
  esp_err_t result = httpd_resp_set_type(
    req, "multipart/x-mixed-replace;boundary=camframe");

  if (result != ESP_OK) return result;

  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  httpd_resp_set_hdr(req, "Cache-Control", "no-cache, no-store, must-revalidate");

  while (true) {
    camera_fb_t *fb = esp_camera_fb_get();

    if (!fb) {
      result = ESP_FAIL;
      break;
    }

    char header[96];

    int headerLen = snprintf(
      header, sizeof(header),
      "--camframe\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n",
      (unsigned int)fb->len);

    result = httpd_resp_send_chunk(req, header, headerLen);

    if (result == ESP_OK) {
      result = httpd_resp_send_chunk(
        req, (const char *)fb->buf, fb->len);
    }

    if (result == ESP_OK) {
      result = httpd_resp_send_chunk(req, "\r\n", 2);
    }

    esp_camera_fb_return(fb);

    if (result != ESP_OK) break;
  }

  return result;
}

// ================= STREAM SERVER =================
void startStreamServer() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();

  config.server_port = 81;
  config.ctrl_port = 32769;
  config.max_uri_handlers = 4;
  config.lru_purge_enable = true;

  httpd_uri_t streamUri = {};

  streamUri.uri = "/stream";
  streamUri.method = HTTP_GET;
  streamUri.handler = streamHandler;
  streamUri.user_ctx = NULL;

  if (httpd_start(&streamServer, &config) == ESP_OK) {
    httpd_register_uri_handler(streamServer, &streamUri);
    Serial.println("Stream server started");
  } else {
    Serial.println("Stream server failed");
  }
}

// ================= CORS =================
void addCorsHeaders() {
  controlServer.sendHeader("Access-Control-Allow-Origin", "*");
  controlServer.sendHeader("Access-Control-Allow-Methods", "GET, OPTIONS");
  controlServer.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  controlServer.sendHeader("Cache-Control", "no-store");
}

// ================= SETUP =================
void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(FLASH_LED_PIN, OUTPUT);
  digitalWrite(FLASH_LED_PIN, LOW);

  // ================= CAMERA CONFIG =================
  camera_config_t config = {};

  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;

  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;

  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;

  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;

  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;

  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;

  bool hasPSRAM = psramFound();

  config.frame_size = FRAMESIZE_QVGA;
  config.jpeg_quality = 14;
  config.fb_count = hasPSRAM ? 2 : 1;
  config.grab_mode = CAMERA_GRAB_LATEST;
  config.fb_location = hasPSRAM ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;

  Serial.printf("PSRAM: %s\n", hasPSRAM ? "Detected" : "Not detected");

  // ================= INIT CAMERA =================
  esp_err_t cameraResult = esp_camera_init(&config);

  if (cameraResult != ESP_OK) {
    Serial.printf("Camera init failed: 0x%x\n", cameraResult);
    return;
  }

  cameraSensor = esp_camera_sensor_get();

  if (cameraSensor) {
    Serial.printf("Camera sensor PID: 0x%04X\n", cameraSensor->id.PID);

    cameraSensor->set_hmirror(cameraSensor, 1);
    cameraSensor->set_vflip(cameraSensor, 0);
    cameraSensor->set_framesize(cameraSensor, FRAMESIZE_QVGA);
    cameraSensor->set_quality(cameraSensor, 14);
    cameraSensor->set_brightness(cameraSensor, 0);
    cameraSensor->set_contrast(cameraSensor, 0);
    cameraSensor->set_saturation(cameraSensor, 0);
  }

  // ================= WIFI MANAGER =================
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);

  Serial.println("Memulai Portal WiFi...");

  if (wifiManager.startConfigPortal("CAMVISION-WIFI", "makandulu")) {
    Serial.println("WiFi berhasil terhubung!");
    Serial.print("IP ESP32-CAM: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("WiFi belum terhubung.");
  }

  // ================= WIFI INFO =================
  Serial.println("WiFi connected");

  Serial.print("CAMERA_IP=");
  Serial.println(WiFi.localIP());

  Serial.print("Stream URL: http://");
  Serial.print(WiFi.localIP());
  Serial.println(":81/stream");

  // ================= ROOT =================
  controlServer.on("/", HTTP_GET, []() {
    addCorsHeaders();

    controlServer.send(
      200, "text/plain",
      "CAMVISION ESP32-CAM is online");
  });

  // ================= FLASH OPTIONS =================
  controlServer.on("/flash", HTTP_OPTIONS, []() {
    addCorsHeaders();
    controlServer.send(204);
  });

  // ================= FLASH CONTROL =================
  controlServer.on("/flash", HTTP_GET, []() {
    String state = controlServer.arg("state");

    addCorsHeaders();

    if (state == "on") {
      digitalWrite(FLASH_LED_PIN, HIGH);
      controlServer.send(200, "text/plain", "ON");

    } else if (state == "off") {
      digitalWrite(FLASH_LED_PIN, LOW);
      controlServer.send(200, "text/plain", "OFF");

    } else {
      controlServer.send(
        400, "text/plain",
        "Use state=on or state=off");
    }
  });

  // ================= CAMERA OPTIONS =================
  controlServer.on("/camera", HTTP_OPTIONS, []() {
    addCorsHeaders();
    controlServer.send(204);
  });

  // ================= CAMERA SETTINGS =================
  controlServer.on("/camera", HTTP_GET, []() {
    addCorsHeaders();

    if (!cameraSensor) {
      controlServer.send(
        500, "text/plain",
        "Camera sensor unavailable");
      return;
    }

    if (controlServer.hasArg("resolution")) {
      cameraSensor->set_framesize(
        cameraSensor,
        getFrameSize(controlServer.arg("resolution")));
    }

    if (controlServer.hasArg("quality")) {
      int value = constrain(
        controlServer.arg("quality").toInt(), 4, 30);
      cameraSensor->set_quality(cameraSensor, value);
    }

    if (controlServer.hasArg("brightness")) {
      int value = constrain(
        controlServer.arg("brightness").toInt(), -2, 2);
      cameraSensor->set_brightness(cameraSensor, value);
    }

    if (controlServer.hasArg("contrast")) {
      int value = constrain(
        controlServer.arg("contrast").toInt(), -2, 2);
      cameraSensor->set_contrast(cameraSensor, value);
    }

    if (controlServer.hasArg("saturation")) {
      int value = constrain(
        controlServer.arg("saturation").toInt(), -2, 2);
      cameraSensor->set_saturation(cameraSensor, value);
    }

    if (controlServer.hasArg("vflip")) {
      int value = controlServer.arg("vflip").toInt();
      cameraSensor->set_vflip(cameraSensor, value ? 1 : 0);
    }

    if (controlServer.hasArg("hmirror")) {
      int value = controlServer.arg("hmirror").toInt();
      cameraSensor->set_hmirror(cameraSensor, value ? 1 : 0);
    }

    controlServer.send(
      200, "text/plain",
      "Pengaturan kamera berhasil diterapkan.");
  });

  // ================= START SERVER =================
  controlServer.begin();
  startStreamServer();

  Serial.println("CAMVISION camera ready");
}

// ================= LOOP =================
void loop() {
  controlServer.handleClient();
  delay(2);
}
