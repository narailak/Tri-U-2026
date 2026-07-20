
// ส่ง BLE Advertising ด้วยค่าหลอกๆ ทุก 5 วินาที โดยไม่หลับ (no deep sleep)
// ─────────────────────────────────────────────────────────────────────────────

#include <Arduino.h>
#include <bluefruit.h>

// ─── ค่าคงที่ ────────────────────────────────────────────────
const uint32_t PUBLISH_INTERVAL_MS = 5000; // pub ทุก 5 วินาที

// ─── ตัวแปร ──────────────────────────────────────────────────
uint8_t count_number = 0;
char    id_str[13]   = {0};

// ─── ค่า Mock ────────────────────────────────────────────────
// จำลองค่าความชื้นดิน (0–1023) วนเวียนระหว่าง 300–700
static int mock_soil_value = 512;

int getMockSoil() {
  // สร้างค่า "เหมือนจริง" โดยบวก/ลบ random เล็กน้อยทุกรอบ
  mock_soil_value += random(-30, 31);
  if (mock_soil_value < 300) mock_soil_value = 300;
  if (mock_soil_value > 700) mock_soil_value = 700;
  return mock_soil_value;
}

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

// ─── setup ───────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  randomSeed(analogRead(0)); // seed random จาก noise ของ ADC pin ที่ไม่ได้ต่ออะไร

  count_number = (uint8_t)NRF_POWER->GPREGRET;

  setupBLE();

  Serial.print("[BASE] Device ID: ");
  Serial.println(id_str);
  Serial.println("[BASE] Mock mode — no real sensor, publishing every 5s");
}

// ─── loop ────────────────────────────────────────────────────
void loop() {
  // STEP 1: รับค่า Mock แทนเซนเซอร์จริง
  int soil_value = getMockSoil();

  // STEP 2: ส่ง BLE Advertising
  advertiseOnce(soil_value);

  Serial.print("[BASE] count=");
  Serial.print(count_number);
  Serial.print("  mock_soil=");
  Serial.println(soil_value);

  // STEP 3: รอ 5 วินาที (publish interval) แล้ว stop advertising
  delay(PUBLISH_INTERVAL_MS);
  Bluefruit.Advertising.stop();

  // STEP 4: เพิ่ม counter (ไม่หลับ — ไม่มี deep sleep)
  count_number++;
  NRF_POWER->GPREGRET = count_number;
}
