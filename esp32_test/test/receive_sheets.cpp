/*
 * receive_sheets.cpp
 * ----------------------------------------------------------------
 * ESP32 BLE Scanner — รับข้อมูล id และ soil จาก nRF52840
 * แล้วส่งไปบันทึกลง Google Sheets ผ่าน Google Apps Script (HTTPS POST)
 * 
 * แก้ไขปัญหา: แรมไม่พอสำหรับการเชื่อมต่อ SSL (Memory allocation failed)
 * โดยการปิด BLE scan ชั่วขณะก่อนส่งข้อมูล HTTPS และเปิดกลับมาใหม่
 * ----------------------------------------------------------------
 */

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

// ──────────────────────────────────────────────
//  การตั้งค่า (แก้ไขให้ตรงกับของคุณ)
// ──────────────────────────────────────────────
#define WIFI_SSID      "Matcha"
#define WIFI_PASSWORD  "laknarai"

// วาง URL ของ Google Apps Script Web App ตรงนี้
#define SCRIPT_URL     "https://script.google.com/macros/s/AKfycbzBmeUBBuDD-qyAZO66Z7g3rF0mfCouI82QC-6pPoBUi8vwQ-WjSZZpOORYNH4LTZ5PxA/exec"

// ──────────────────────────────────────────────
//  ตัวแปรสถานะ
// ──────────────────────────────────────────────
int scanTime = 5; // สแกนรอบละ 5 วินาที
BLEScan* pBLEScan;

// ตัวแปรสำหรับเก็บข้อมูลชั่วคราวเพื่อส่งใน loop() หลัก (เลี่ยงการส่งใน Callback)
volatile bool     hasNewData = false;
volatile uint16_t latestSoil = 0;
String            latestId   = "";

// ──────────────────────────────────────────────
//  fn: เชื่อมต่อ Wi-Fi
// ──────────────────────────────────────────────
void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;

  Serial.printf("[WiFi] กำลังเชื่อมต่อ %s ...\n", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  int retry = 0;
  while (WiFi.status() != WL_CONNECTED && retry < 20) {
    delay(500);
    Serial.print(".");
    retry++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\n[WiFi] เชื่อมต่อสำเร็จ IP: %s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.println("\n[WiFi] เชื่อมต่อล้มเหลว จะลองใหม่ในรอบถัดไป");
  }
}

// ──────────────────────────────────────────────
//  fn: บันทึกข้อมูล id + soil ลง Google Sheets
// ──────────────────────────────────────────────
bool saveToGoogleSheet(const String& id, uint16_t soil) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[Sheets] Wi-Fi ไม่ได้เชื่อมต่อ ข้ามการส่งข้อมูล");
    return false;
  }

  // สร้าง URL แบบ GET มี query parameter id และ soil
  String finalUrl = String(SCRIPT_URL) + "?id=" + id + "&soil=" + String(soil);
  Serial.printf("[Sheets] กำลังส่งข้อมูล → id=%s, soil=%d\n", id.c_str(), soil);
  Serial.println("[Sheets] URL: " + finalUrl);

  HTTPClient http;
  http.begin(finalUrl);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS); // รองรับการรีไดเรกต์ของ Google

  int httpCode = http.GET(); // ส่งข้อมูลแบบ GET

  if (httpCode > 0) {
    Serial.printf("[Sheets] ตอบกลับรหัส: %d\n", httpCode);
    if (httpCode == HTTP_CODE_OK) {
      String payload = http.getString();
      Serial.println("[Sheets] ✅ บันทึกสำเร็จ ข้อความจาก Server: " + payload);
      http.end();
      return true;
    } else {
      Serial.printf("[Sheets] ❌ ส่งข้อมูลล้มเหลว (HTTP %d)\n", httpCode);
      http.end();
      return false;
    }
  } else {
    Serial.printf("[Sheets] ❌ ส่งข้อมูลล้มเหลว, ข้อผิดพลาด: %s\n", http.errorToString(httpCode).c_str());
    http.end();
    return false;
  }
}

// ──────────────────────────────────────────────
//  BLE Callback — เรียกเมื่อพบอุปกรณ์
// ──────────────────────────────────────────────
class MyAdvertisedDeviceCallbacks : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice advertisedDevice) {
    if (!advertisedDevice.haveName()) return;

    String name = advertisedDevice.getName().c_str();

    // กรองเฉพาะ SoilSensor_XXXXXXXXXXXX
    if (name.indexOf("SoilSensor_") < 0) return;

    if (!advertisedDevice.haveManufacturerData()) return;

    std::string rawData = advertisedDevice.getManufacturerData();

    // รูปแบบ: [0x01][0x02][soil_high][soil_low]
    if (rawData.length() >= 4 &&
        (uint8_t)rawData[0] == 0x01 &&
        (uint8_t)rawData[1] == 0x02) {

      latestSoil = ((uint8_t)rawData[2] << 8) | (uint8_t)rawData[3];
      latestId   = name.substring(11); // ตัด "SoilSensor_" ออก
      hasNewData = true; // ตั้งธงว่ามีข้อมูลใหม่พร้อมส่งใน loop()

      // สั่งให้ BLE หยุดสแกนชั่วคราว เพื่อปล่อยแรมไปทำ HTTPS
      pBLEScan->stop();
      Serial.println("[BLE] ตรวจพบเซ็นเซอร์! หยุดการสแกนชั่วคราวเพื่อส่งข้อมูล...");
    }
  }
};

// ──────────────────────────────────────────────
//  setup
// ──────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n--- [START] ESP32 BLE Scanner + Google Sheets (RAM Optimized) ---");

  // เชื่อมต่อ Wi-Fi
  connectWiFi();

  // เริ่มต้น BLE
  BLEDevice::init("");
  pBLEScan = BLEDevice::getScan();
  pBLEScan->setAdvertisedDeviceCallbacks(new MyAdvertisedDeviceCallbacks());
  pBLEScan->setActiveScan(true);
  pBLEScan->setInterval(100);
  pBLEScan->setWindow(99);
}

// ──────────────────────────────────────────────
//  loop
// ──────────────────────────────────────────────
void loop() {
  // ตรวจสอบ Wi-Fi ตลอดเวลา
  connectWiFi();

  // ถ้ามีข้อมูลเซ็นเซอร์ใหม่เข้ามา
  if (hasNewData) {
    // ส่งข้อมูลลง Google Sheet
    saveToGoogleSheet(latestId, latestSoil);
    
    // เคลียร์สถานะหลังจากส่งแล้ว
    hasNewData = false;
    
    // ปิดการใช้งาน Wi-Fi เพื่อเตรียมพร้อมนอนหลับลึก
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    
    Serial.println("[SLEEP] กำลังเข้าสู่โหมด Deep Sleep เป็นเวลา 9 นาที 50 วินาที...");
    esp_sleep_enable_timer_wakeup(590ULL * 1000000ULL);
    esp_deep_sleep_start();
  }

  Serial.println("กำลังสแกนหา SoilSensor ในพื้นที่...");

  // เริ่มต้นสแกนใหม่ (แบบ Blocking)
  BLEScanResults foundDevices = pBLEScan->start(scanTime, false);
  Serial.printf("สแกนเสร็จสิ้น (พบอุปกรณ์รอบตัว: %d ตัว)\n\n", foundDevices.getCount());

  pBLEScan->clearResults();

  delay(1000);
}
