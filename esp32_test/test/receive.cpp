#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>

int scanTime = 5; // สแกนทุกๆ 5 วินาที
BLEScan* pBLEScan;

class MyAdvertisedDeviceCallbacks: public BLEAdvertisedDeviceCallbacks {
    void onResult(BLEAdvertisedDevice advertisedDevice) {
      if (advertisedDevice.haveName()) {
        String name = advertisedDevice.getName().c_str();
        // ตรวจสอบว่าชื่อมีคำว่า "SoilSensor_" หรือไม่
        if (name.indexOf("SoilSensor_") >= 0) {
          Serial.println("========================================");
          Serial.print("พบอุปกรณ์: ");
          Serial.println(name);
          Serial.print("ความแรงสัญญาณ (RSSI): ");
          Serial.print(advertisedDevice.getRSSI());
          Serial.println(" dBm");
          
          if (advertisedDevice.haveManufacturerData()) {
            std::string rawData = advertisedDevice.getManufacturerData();
            
            Serial.print("Manufacturer Data (HEX): ");
            for (size_t i = 0; i < rawData.length(); i++) {
              Serial.printf("%02X ", (uint8_t)rawData[i]);
            }
            Serial.println();
            
            // ข้อมูลจาก nRF52840 จะมีรูปแบบ: {0x01, 0x02, soil_high, soil_low}
            if (rawData.length() >= 4) {
              uint8_t prefix1 = rawData[0];
              uint8_t prefix2 = rawData[1];
              if (prefix1 == 0x01 && prefix2 == 0x02) {
                uint16_t soil = ((uint8_t)rawData[2] << 8) | (uint8_t)rawData[3];
                
                // ดึง id จากชื่ออุปกรณ์ เช่น SoilSensor_3C8A1F2B4C6D -> 3C8A1F2B4C6D
                // ความยาวของคำว่า "SoilSensor_" คือ 11 ตัวอักษร
                String id = name.substring(11);
                
                Serial.printf("id = %s\n", id.c_str());
                Serial.printf("soil = %d\n", soil);
              }
            }
          }
          Serial.println("========================================");
        }
      }
    }
};

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n--- [START] ตัวรับสัญญาณ ESP32 BLE Scanner พร้อมทำงาน ---");

  BLEDevice::init("");
  pBLEScan = BLEDevice::getScan(); // สร้างออบเจกต์สแกน
  pBLEScan->setAdvertisedDeviceCallbacks(new MyAdvertisedDeviceCallbacks());
  pBLEScan->setActiveScan(true);   // เปิดใช้งาน Active Scan เพื่อรับสัญญาณชื่อบอร์ดที่รวดเร็ว
  pBLEScan->setInterval(100);      // สัญญาณความถี่หน้าต่างการสแกน (100 ms)
  pBLEScan->setWindow(99);         // ช่วงเวลาสแกนจริงในแต่ละหน้าต่าง (99 ms)
}

void loop() {
  Serial.println("กำลังสแกนหา SoilSensor ในพื้นที่...");
  
  // เริ่มสแกนเป็นเวลา 5 วินาที
  BLEScanResults foundDevices = pBLEScan->start(scanTime, false);
  
  Serial.printf("สแกนเสร็จสิ้น (พบอุปกรณ์ทั้งหมดรอบตัว: %d ตัว)\n\n", foundDevices.getCount());
  
  // ล้างหน่วยความจำบัฟเฟอร์การสแกนเพื่อไม่ให้แรมเต็ม
  pBLEScan->clearResults(); 
  
  delay(1000); // รอ 1 วินาทีก่อนเริ่มรอบถัดไป
}
