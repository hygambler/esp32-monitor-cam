#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <esp_camera.h>
#include <esp_sleep.h>
#include <time.h>
#include "board_config.h"
#include "secrets.h"

constexpr char REQUEST[] = "home/camera/request";
constexpr char LATEST[] = "home/camera/latest";
constexpr size_t MAX_JPEG = 60 * 1024; // Leave room for the MQTT header in a 64 KiB packet.
static_assert(POLL_SECONDS > 0);
static_assert(BUTTON_GPIO >= -1 && BUTTON_GPIO <= 21, "Choose an ESP32-S3 RTC GPIO");
WiFiClientSecure tls;
PubSubClient mqtt(tls);
bool requested = false;

void onMessage(char* topic, byte* data, unsigned int length) {
  if (strcmp(topic, REQUEST) == 0 && length == 4 && memcmp(data, "SNAP", 4) == 0) {
    requested = true;
  }
}

bool connectCloud() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 12000) delay(100);
  if (WiFi.status() != WL_CONNECTED) return false;
  configTime(0, 0, "ntp.aliyun.com", "pool.ntp.org");
  start = millis();
  while (time(nullptr) < 1704067200 && millis() - start < 8000) delay(100);
  if (time(nullptr) < 1704067200) return false;
  tls.setCACert(MQTT_CA);
  tls.setHandshakeTimeout(8);
  mqtt.setServer(MQTT_HOST, 8883);
  mqtt.setCallback(onMessage);
  mqtt.setSocketTimeout(8);
  char id[32];
  snprintf(id, sizeof(id), "s3cam-%012llx", (unsigned long long)ESP.getEfuseMac());
  return mqtt.connect(id, MQTT_USER, MQTT_PASSWORD) && mqtt.subscribe(REQUEST, 1);
}

bool startCamera() {
  if (!psramFound()) {
    Serial.println("Enable the PSRAM mode specified by your board vendor.");
    return false;
  }
  camera_config_t c{};
  c.pin_d0 = CAM_D[0]; c.pin_d1 = CAM_D[1]; c.pin_d2 = CAM_D[2]; c.pin_d3 = CAM_D[3];
  c.pin_d4 = CAM_D[4]; c.pin_d5 = CAM_D[5]; c.pin_d6 = CAM_D[6]; c.pin_d7 = CAM_D[7];
  c.pin_xclk = CAM_XCLK; c.pin_pclk = CAM_PCLK;
  c.pin_vsync = CAM_VSYNC; c.pin_href = CAM_HREF;
  c.pin_sccb_sda = CAM_SDA; c.pin_sccb_scl = CAM_SCL;
  c.pin_pwdn = CAM_PWDN; c.pin_reset = CAM_RESET;
  c.ledc_timer = LEDC_TIMER_0; c.ledc_channel = LEDC_CHANNEL_0;
  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_JPEG;
  c.frame_size = FRAMESIZE_SVGA;
  c.jpeg_quality = 16;
  c.fb_count = 1;
  c.fb_location = CAMERA_FB_IN_PSRAM;
  c.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  esp_err_t result = esp_camera_init(&c);
  if (result != ESP_OK) Serial.printf("Camera init error: 0x%x\n", result);
  return result == ESP_OK;
}

bool publishPhoto() {
  if (!startCamera()) return false;
  camera_fb_t* frame = esp_camera_fb_get();
  if (frame) esp_camera_fb_return(frame); // Let automatic exposure settle.
  frame = esp_camera_fb_get();
  bool sent = false;
  if (frame && frame->len > 0 && frame->len <= MAX_JPEG &&
      mqtt.beginPublish(LATEST, frame->len, true)) {
    size_t offset = 0;
    while (offset < frame->len) {
      size_t count = mqtt.write(frame->buf + offset, min(size_t(1024), frame->len - offset));
      if (!count) break;
      offset += count;
    }
    sent = offset == frame->len && mqtt.endPublish() == 1;
    if (!sent) tls.stop(); // Discard a partial MQTT packet.
  } else if (frame && frame->len > MAX_JPEG) {
    Serial.println("JPEG too large; lower frame_size or increase jpeg_quality number.");
  }
  if (frame) esp_camera_fb_return(frame);
  esp_camera_deinit();
  return sent;
}

void setup() {
  Serial.begin(115200);
  bool localTrigger = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0;
  if (connectCloud()) {
    uint32_t start = millis();
    while (!requested && millis() - start < 2500 && mqtt.connected()) {
      mqtt.loop();
      delay(10);
    }
    if (localTrigger || requested) {
      bool sent = publishPhoto();
      Serial.println(sent ? "JPEG sent" : "Capture or send failed");
      if (sent && requested) mqtt.publish(REQUEST, "", true); // Clear retained SNAP.
    }
    if (mqtt.connected()) mqtt.disconnect();
  } else {
    Serial.println("Wi-Fi, time sync or MQTT unavailable; retry at next wake.");
  }
  tls.stop();
  WiFi.mode(WIFI_OFF);
  esp_sleep_enable_timer_wakeup(uint64_t(POLL_SECONDS) * 1000000ULL);
  if (BUTTON_GPIO >= 0) {
    pinMode(BUTTON_GPIO, INPUT);
    if (digitalRead(BUTTON_GPIO) == HIGH) {
      esp_sleep_enable_ext0_wakeup(static_cast<gpio_num_t>(BUTTON_GPIO), 0);
    }
  }
  esp_deep_sleep_start();
}

void loop() {}
