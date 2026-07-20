#include <Arduino.h>
#include <bluefruit.h>

// ─── ค่าคงที่ ────────────────────────────────────────────────
const uint32_t ADVERTISE_DURATION_MS = 5000;  // ส่ง BLE 5 วินาที
const uint32_t SLEEP_DURATION_MS     = 60000; // หลับ 1 นาที

const int SOIL_POWER_PIN  = A6; // P0.29 → ไฟเลี้ยงเซนเซอร์
const int SOIL_SIGNAL_PIN = A7; // P0.31 → สัญญาณ ADC จากเซนเซอร์

// ─── ตัวแปร ──────────────────────────────────────────────────
uint8_t count_number = 0;
int     soil_value   = 0;
char    id_str[13]   = {0};

// ─── ฟังก์ชัน ─────────────────────────────────────────────────

void setupBLE() {
  Bluefruit.begin();

  uint8_t mac[6];
  Bluefruit.getAddr(mac);
  sprintf(id_str, "%02X%02X%02X%02X%02X%02X",
          mac[5], mac[4], mac[3], mac[2], mac[1], mac[0]);

  char name_buf[32];
  sprintf(name_buf, "SoilSensor_%s", id_str);
  Bluefruit.setName(name_buf);

  Bluefruit.setTxPower(4);
  Bluefruit.ScanResponse.addName();
  Bluefruit.Advertising.setInterval(160, 160);
}

void advertiseOnce(int val) {
  uint8_t pkt[4];
  pkt[0] = 0x01;
  pkt[1] = 0x02;
  pkt[2] = (val >> 8) & 0xFF;
  pkt[3] =  val       & 0xFF;

  Bluefruit.Advertising.clearData();
  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addManufacturerData(pkt, sizeof(pkt));
  Bluefruit.Advertising.start(0); // 0 = ส่งตลอดจนกว่าจะสั่ง stop()
}

int readSoil() {
  digitalWrite(SOIL_POWER_PIN, HIGH);
  delay(50);
  int val = analogRead(SOIL_SIGNAL_PIN);
  digitalWrite(SOIL_POWER_PIN, LOW);
  return val;
}

// ─── setup ───────────────────────────────────────────────────
void setup() {
  pinMode(SOIL_POWER_PIN, OUTPUT);
  digitalWrite(SOIL_POWER_PIN, LOW);

  count_number = (uint8_t)NRF_POWER->GPREGRET;

  setupBLE();
}

// ─── loop ────────────────────────────────────────────────────
void loop() {
  // STEP 1: อ่านค่าเซนเซอร์ดิน
  soil_value = readSoil();

  // STEP 2: ส่ง BLE
  advertiseOnce(soil_value);
  delay(ADVERTISE_DURATION_MS); // รอ 5 วินาที

  // STEP 3: สั่ง stop() เองเสมอ — ไม่ใช้ timeout เพื่อไม่ให้ BLE stack ค้าง
  Bluefruit.Advertising.stop();

  count_number++;
  NRF_POWER->GPREGRET = count_number;

  // STEP 4: หลับ 1 นาที
  delay(SLEEP_DURATION_MS);
}