#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>

// 1. กำหนดข้อมูล Wi-Fi ของคุณ
const char* ssid = "Matcha";
const char* password = "laknarai";

// 2. วาง URL ที่ก๊อปปี้มาจาก Google Apps Script ทั้งหมดลงตรงนี้ได้เลยครับ!
// (ตัวอย่าง: "https://script.google.com/macros/s/AKfycb.../exec")
const String GOOGLE_WEB_APP_URL = "https://script.google.com/macros/s/AKfycbx87b389jcmo2VUMn4WTio_8qwRpoyZ0HdIJCHqKEFNUO4WXMC-kPbq6a-kpXLG831e/exec"; 

const int SENSOR_POWER_PIN = 23;  
const int SENSOR_ANALOG_PIN = 32; 

// ตั้งเวลานอนหลับลึก (Deep Sleep) ตื่นทุกๆ 30 วินาทีตามความต้องการเดิม
#define TIME_TO_SLEEP  30 

void setup() {
  Serial.begin(115200);
  delay(1000); 
  Serial.println("\n--- [START] บอร์ดตื่นขึ้นมาอ่านค่าและส่งข้อมูล ---");

  // เริ่มเปิดระบบ Wi-Fi และเชื่อมต่ออินเทอร์เน็ต
  WiFi.begin(ssid, password);
  Serial.print("[Wi-Fi] กำลังเชื่อมต่อ");
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  int rawValue = 0;

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[Wi-Fi] เชื่อมต่อสำเร็จอินเทอร์เน็ตพร้อมใช้งาน");

    // กระบวนการเปิดไฟและอ่านค่าความชื้น
    pinMode(SENSOR_POWER_PIN, OUTPUT);
    digitalWrite(SENSOR_POWER_PIN, HIGH); 
    
    // ปรับเพิ่มเป็น 200ms เพื่อให้เซนเซอร์เสถียรและตื่นเต็มที่ก่อนอ่านค่าดิบ
    delay(200); 

    rawValue = analogRead(SENSOR_ANALOG_PIN);
    
    digitalWrite(SENSOR_POWER_PIN, LOW); // ตัดไฟเซนเซอร์ทันทีป้องกันลวดผุกร่อน
    Serial.print("[SENSOR] อ่านค่าดิบได้: ");
    Serial.println(rawValue);

    // เริ่มส่งข้อมูลไปยัง Google Sheets
    HTTPClient http;
    
    // ผูกค่าดิบต่อท้าย URL เต็มที่ก๊อปปี้มาโดยอัตโนมัติ
    String finalUrl = GOOGLE_WEB_APP_URL + "?value=" + String(rawValue);
    
    Serial.println("[HTTP] กำลังส่งข้อมูลไป Google Sheets...");
    
    http.begin(finalUrl);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS); // รองรับการรีไดเรกต์ของ Google
    
    int httpCode = http.GET(); // ส่งข้อมูลแบบ GET
    
    if (httpCode > 0) {
      Serial.printf("[HTTP] ตอบกลับรหัส: %d\n", httpCode);
      if (httpCode == HTTP_CODE_OK) {
        String payload = http.getString();
        Serial.println("[HTTP] ข้อความจาก Server: " + payload); 
      }
    } else {
      Serial.printf("[HTTP] ส่งข้อมูลล้มเหลว, ข้อผิดพลาด: %s\n", http.errorToString(httpCode).c_str());
    }
    
    http.end(); 
  } else {
    Serial.println("\n[Wi-Fi] เชื่อมต่อล้มเหลว (Timeout) ข้ามการส่งข้อมูลรอบนี้เพื่อเซฟแบตเตอรี่");
  }

  // สั่งตัดการทำงาน Wi-Fi และเข้าโหมดจำศีลหลับลึก (Deep Sleep)
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  
  Serial.println("[SLEEP] กำลังเข้าสู่โหมด Deep Sleep เป็นเวลา 30 วินาที...");
  esp_sleep_enable_timer_wakeup((uint64_t)TIME_TO_SLEEP * 1000000);
  esp_deep_sleep_start();
}

void loop() {
  // ปล่อยว่างไว้สนิท
}