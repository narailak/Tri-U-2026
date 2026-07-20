#include <Arduino.h>
#include <WiFi.h>

// กำหนดพินตามไดอะแกรมที่เราย้ายใหม่เพื่อความเสถียร
const int SENSOR_POWER_PIN = 23;  // ขาเปิด-ปิดไฟให้เซนเซอร์ลวด (GPIO 23)
const int SENSOR_ANALOG_PIN = 32; // ขาอ่านค่าอนาล็อกสัดส่วนแรงดัน (GPIO 32)

// ตั้งเวลานอนหลับลึก (Deep Sleep) ให้ตื่นขึ้นมาทุก ๆ 30 วินาทีตามที่ต้องการ
#define TIME_TO_SLEEP  10 

void setup() {
  // เปิดพอร์ต Serial ความเร็ว 115200 เพื่อพิมพ์ค่าออกหน้าจอคอมพิวเตอร์
  Serial.begin(115200);
  delay(1000); 
  Serial.println("\n--- [START] บอร์ดตื่นขึ้นมาอ่านค่ารอบใหม่ ---");

  // 1. สั่งดับระบบ Wi-Fi ของชิปทันทีเพื่อประหยัดไฟถ่านกระดุม ไม่ให้แรงดันวูบ
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);

  // ตั้งค่าพินจ่ายไฟ
  pinMode(SENSOR_POWER_PIN, OUTPUT);
  digitalWrite(SENSOR_POWER_PIN, LOW); // ดับไฟเซนเซอร์ไว้ก่อนในช่วงแรก

  // 2. เริ่มกระบวนการเปิดไฟและอ่านค่าความชื้น
  digitalWrite(SENSOR_POWER_PIN, HIGH); // จ่ายไฟเลี้ยงให้แผ่นลวด
  delay(20); // หน่วงเวลาสั้น ๆ 20 มิลลิวินาที ให้กระแสไฟฟ้านิ่งสนิทผ่านดินและตัวเก็บประจุ

  // อ่านสัญญาณอนาล็อกดิบ (ค่า ADC ช่วง 0 - 4095 ตามสเปกฮาร์ดแวร์ ESP32)
  int rawValue = analogRead(SENSOR_ANALOG_PIN);
  
  // สั่งตัดไฟเลี้ยงเซนเซอร์ทันที เพื่อเซฟพลังงานและป้องกันลวดผุกร่อนเกิดคราบดำ
  digitalWrite(SENSOR_POWER_PIN, LOW); 

  // 3. พิมพ์ค่าดิบออกทาง Serial Monitor (สคริปต์ Python ใน Pi จะจับบรรทัดนี้ไปเซฟลง CSV)
  Serial.println(rawValue); 
  
  // พิมพ์ข้อความสถานะกำกับไว้เล็กน้อยเพื่อความสวยงาม
  Serial.print("[LOG] บันทึกค่าดิบสำเร็จ: ");
  Serial.println(rawValue);
  Serial.println("----------------------------------------");

  // 4. สั่งบอร์ดเข้าโหมดจำศีลหลับลึก (Deep Sleep) ดับชิปเพื่อเซฟไฟ
  // คำนวณเวลา: วินาทีที่ต้องการ * 1,000,000 ไมโครวินาที
  esp_sleep_enable_timer_wakeup((uint64_t)TIME_TO_SLEEP * 1000000);
  
  // เริ่มต้นการหลับลึก ระบบจะหยุดทำงานตรงนี้แล้วนับถอยหลัง 30 วินาทีเพื่อไปรันที่ setup() ใหม่
  esp_deep_sleep_start();
}

void loop() {
  // ปล่อยว่างไว้สนิท เพราะระบบ Deep Sleep รันจบที่ setup() ทุกรอบครับ
}