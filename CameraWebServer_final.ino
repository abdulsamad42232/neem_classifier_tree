#include <WiFi.h>
#include "esp_camera.h"
#include <HTTPClient.h>
#include <WebServer.h>
#include <ArduinoJson.h>

// WiFi Credentials
const char* ssid = "PS A1 @22";
const char* password = "karachi@a122";

// Server Configuration
String api_url = "https://leaf-health-api-production.up.railway.app/predict";
WebServer stream_server(80);  // Separate server for streaming

// Camera Configuration (AI Thinker ESP32-CAM)
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

void setup() {
  Serial.begin(115200);
  
  // Initialize WiFi
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi Connected");
  Serial.print("Stream URL: http://");
  Serial.println(WiFi.localIP());

  // Initialize Camera
  if(!setupCamera()) {
    Serial.println("Camera Setup Failed!");
    while(1) delay(100);
  }

  // Initialize Streaming Server
  stream_server.on("/", HTTP_GET, handleRoot);
  stream_server.on("/stream", HTTP_GET, handleStream);
  stream_server.begin();
}

void loop() {
  stream_server.handleClient();
  
  static unsigned long lastPrediction = 0;
  if (millis() - lastPrediction > 5000) {  // Predict every 5 seconds
    sendImageForPrediction();
    lastPrediction = millis();
  }
}

// ======== Camera Setup ========
bool setupCamera() {
  camera_config_t config;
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

  if(psramFound()){
    config.frame_size = FRAMESIZE_QVGA;
    config.jpeg_quality = 10;
    config.fb_count = 2;
  } else {
    config.frame_size = FRAMESIZE_QVGA;
    config.jpeg_quality = 12;
    config.fb_count = 1;
  }

  return esp_camera_init(&config) == ESP_OK;
}

// ======== Prediction Function ========
void sendImageForPrediction() {
  camera_fb_t *fb = esp_camera_fb_get();
  if(!fb) {
    Serial.println("Capture failed");
    return;
  }

  HTTPClient http;
  http.begin(api_url);
  http.addHeader("Content-Type", "image/jpeg");
  
  int httpCode = http.POST(fb->buf, fb->len);
  
  if(httpCode == HTTP_CODE_OK) {
    String payload = http.getString();
    DynamicJsonDocument doc(256);
    deserializeJson(doc, payload);
    
    Serial.print("Prediction: ");
    Serial.print(doc["label"].as<String>());
    Serial.print(" (");
    Serial.print(doc["score"].as<float>(), 2);
    Serial.println(")");
  } else {
    Serial.println("Prediction failed: " + http.errorToString(httpCode));
  }
  
  http.end();
  esp_camera_fb_return(fb);
}

// ======== Streaming Server Handlers ========
void handleRoot() {
  String html = "<html><body>";
  html += "<h1>ESP32-CAM Stream</h1>";
  html += "<img src='/stream' style='width:640px;'/>";
  html += "</body></html>";
  stream_server.send(200, "text/html", html);
}

void handleStream() {
  WiFiClient client = stream_server.client();
  client.println("HTTP/1.1 200 OK");
  client.println("Content-Type: multipart/x-mixed-replace; boundary=frame");
  client.println();

  while (true) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) break;

    client.println("--frame");
    client.println("Content-Type: image/jpeg");
    client.println("Content-Length: " + String(fb->len));
    client.println();
    client.write(fb->buf, fb->len);
    client.println();

    esp_camera_fb_return(fb);
    
    if (!client.connected()) break;
    delay(10);  
  }
}