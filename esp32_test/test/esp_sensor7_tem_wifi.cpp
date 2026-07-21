#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <DHT.h>

// 1. กำหนดข้อมูล Wi-Fi ของคุณ
const char* ssid = "@JumboPlusIoT";
const char* password = "itgstkjy";

// 2. วาง URL ที่ก๊อปปี้มาจาก Google Apps Script ทั้งหมดลงตรงนี้
const String GOOGLE_WEB_APP_URL = "https://script.google.com/macros/s/AKfycbzYUqp60jJJRrPfd7RtRe_rfBRIyL4cSBWHTnhYqXBxY6Gr6CUC5Dj7_paaFBFAJ92Qgg/exec"; 

// โครงสร้างขาสัญญาณของเซนเซอร์แต่ละตัว
struct SensorConfig {
  int powerPin;   // ขาปล่อยไฟเลี้ยง (Digital Output)
  int analogPin;  // ขาอ่านสัญญาณแอนะล็อก (ADC1 Input)
  String name;    // ชื่อเซนเซอร์สำหรับแสดงใน Serial Monitor
};

// กำหนดพินสำหรับเซนเซอร์ทั้ง 7 ตัว
// หมายเหตุ: ขาสัญญาณแอนะล็อกควรใช้ ADC1 (GPIO 32, 33, 34, 35, 36, 37, 38, 39) เพื่อหลีกเลี่ยงการชนกับโมดูล Wi-Fi
const int NUM_SENSORS = 7;
const SensorConfig sensors[NUM_SENSORS] = {
  {23, 32, "Sensor 1 (S1)"},
  {22, 33, "Sensor 2 (S2)"},
  {19, 34, "Sensor 3 (S3)"},
  {18, 35, "Sensor 4 (S4)"},
  {17, 36, "Sensor 5 (S5)"},
  {16, 39, "Sensor 6 (S6)"},
  {4,  25, "Sensor 7 (S7)"}  // Power: GPIO 4, Analog: GPIO 25 (ใช้ GPIO 25 แทน 37)
};

// การกำหนดขาของเซนเซอร์ DHT22 (Temperature & Humidity)
#define DHTPIN 27      // ขาสัญญาณ Data ของ DHT22 (เลือกขา GPIO 27 ซึ่งอยู่ฝั่งเดียวกับขาแอนะล็อก)
#define DHTTYPE DHT22  // ชนิดเซนเซอร์ DHT 22 (AM2302)

DHT dht(DHTPIN, DHTTYPE);

// ตั้งเวลานอนหลับลึก (Deep Sleep) ตื่นทุกๆ 30 วินาทีตามความต้องการเดิม
#define TIME_TO_SLEEP  600 

// ฟังก์ชันอ่านค่าเซนเซอร์รายตัวแบบรายละเอียดเพื่อความแม่นยำสูง
int readSensor(const SensorConfig& s) {
  // ตั้งค่าขาควบคุมไฟเลี้ยงเป็นเอาต์พุต และปล่อยไฟเลี้ยง
  pinMode(s.powerPin, OUTPUT);
  digitalWrite(s.powerPin, HIGH); 
  
  // รอให้เซนเซอร์เสถียรและตื่นเต็มที่ (200ms)
  delay(200); 

  // อ่านค่า 10 ครั้งแล้วเฉลี่ยเพื่อกรองสัญญาณรบกวนชั่วขณะ
  long sum = 0;
  for (int i = 0; i < 10; i++) {
    sum += analogRead(s.analogPin);
    delay(5);
  }
  int averageValue = sum / 10;
  
  // ตัดไฟเลี้ยงเซนเซอร์ทันทีหลังอ่านค่าเสร็จ ป้องกันการเกิดปฏิกิริยาเคมีไฟฟ้าและการผุกร่อน
  digitalWrite(s.powerPin, LOW); 
  
  Serial.printf("[SENSOR] %s -> ค่าดิบเฉลี่ย: %d\n", s.name.c_str(), averageValue);
  
  return averageValue;
}

void setup() {
  Serial.begin(115200);
  delay(1000); 
  Serial.println("\n--- [START] บอร์ดตื่นขึ้นมาอ่านค่าและส่งข้อมูล (7-Channel + DHT22 Mode) ---");

  // เริ่มต้นทำงานของเซนเซอร์ DHT22
  dht.begin();

  // 1. กระบวนการเปิดไฟเลี้ยงและอ่านค่าทีละตัวแบบสลับกัน (Sequential / TDM) ก่อนเปิด Wi-Fi
  int rawValues[NUM_SENSORS] = {0};
  Serial.println("[SENSOR] เริ่มอ่านค่าเซนเซอร์ดินทั้ง 7 ตัว...");
  for (int i = 0; i < NUM_SENSORS; i++) {
    rawValues[i] = readSensor(sensors[i]);
    // ปิดไฟเซนเซอร์ตัวแรกแล้ว หน่วงเวลา 2 วินาที ก่อนเริ่มจ่ายไฟให้อันถัดไป
    delay(2000); 
  }
  Serial.println("[SENSOR] อ่านค่าเซนเซอร์ดินเสร็จเรียบร้อย");

  // 2. อ่านค่าจากเซนเซอร์ DHT22 (อุณหภูมิและความชื้นสัมพัทธ์)
  Serial.println("[DHT22] เริ่มอ่านค่าอุณหภูมิและความชื้น...");
  float humidity = dht.readHumidity();
  float temperature = dht.readTemperature();

  // ตรวจสอบความถูกต้องของค่าที่อ่านได้
  if (isnan(humidity) || isnan(temperature)) {
    Serial.println("[DHT22] [ERROR] อ่านข้อมูลจากเซนเซอร์ DHT22 ล้มเหลว!");
  } else {
    Serial.printf("[DHT22] อุณหภูมิ: %.2f °C, ความชื้น: %.2f %%\n", temperature, humidity);
  }

  // 3. เริ่มเปิดระบบ Wi-Fi และเชื่อมต่ออินเทอร์เน็ต
  WiFi.begin(ssid, password);
  String macAddress = WiFi.macAddress();
  Serial.printf("\n[Wi-Fi] MAC Address: %s\n", macAddress.c_str());
  Serial.print("[Wi-Fi] กำลังเชื่อมต่อ");
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[Wi-Fi] เชื่อมต่อสำเร็จ อินเทอร์เน็ตพร้อมใช้งาน");

    // เริ่มส่งข้อมูลไปยัง Google Sheets
    HTTPClient http;
    
    // สร้าง URL โดยนำค่าอ่านของทั้ง 7 เซนเซอร์, DHT22 และ MAC Address ผูกติดท้าย
    // รูปแบบ URL: GOOGLE_WEB_APP_URL?mac=macAddr&s1=val1&s2=val2&s3=val3&s4=val4&s5=val5&s6=val6&s7=val7&temp=valTemp&humi=valHumi
    String query = "?mac=" + macAddress +
                   "&s1=" + String(rawValues[0]) +
                   "&s2=" + String(rawValues[1]) +
                   "&s3=" + String(rawValues[2]) +
                   "&s4=" + String(rawValues[3]) +
                   "&s5=" + String(rawValues[4]) +
                   "&s6=" + String(rawValues[5]) +
                   "&s7=" + String(rawValues[6]) +
                   "&temp=" + (isnan(temperature) ? "null" : String(temperature, 2)) +
                   "&humi=" + (isnan(humidity) ? "null" : String(humidity, 2));
                   
    String finalUrl = GOOGLE_WEB_APP_URL + query;
    
    Serial.println("[HTTP] กำลังส่งข้อมูล 7 เซนเซอร์ดิน + DHT22 ไป Google Sheets...");
    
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
