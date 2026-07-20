// test_sleep.cpp — Mock version + Sleep (ใช้กับถ่านกระดุม)
// ส่ง BLE Advertising ด้วยค่าหลอกๆ 5 วินาที → หลับ (WFI) 1 นาที → ตื่นใหม่
//
// หมายเหตุ: nRF52840 ใช้ FreeRTOS tickless idle ระหว่าง delay()
//   → CPU เข้า WFI อัตโนมัติ กินไฟต่ำ (ไม่ต้องจัดการ register เอง)
//   System OFF จริงต้องการ GPIO sense ปลุก ซึ่งต้องมีฮาร์ดแวร์ภายนอก
// ─────────────────────────────────────────────────────────────────────────────

#include <Arduino.h>
#include <bluefruit.h>

// ─── ค่าคงที่ ────────────────────────────────────────────────
const uint32_t ADVERTISE_DURATION_MS = 5000;  // ส่ง BLE 5 วินาที
const uint32_t SLEEP_DURATION_MS     = 60000; // หลับ 1 นาที (FreeRTOS WFI)

// ─── ตัวแปร ──────────────────────────────────────────────────
uint8_t count_number = 0;
char    id_str[13]   = {0};

// ─── ค่า Mock ────────────────────────────────────────────────
static int mock_soil_value = 512;

int getMockSoil() {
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
  // ใช้ timeout (หน่วย = วินาที) แทน start(0) เพื่อให้ BLE auto-stop เอง
  // ไม่ต้องเรียก Advertising.stop() ทีหลัง
  Bluefruit.Advertising.start(ADVERTISE_DURATION_MS / 1000);
}

// ─── setup ───────────────────────────────────────────────────
void setup() {
  randomSeed(NRF_FICR->DEVICEID[0]);

  count_number = (uint8_t)NRF_POWER->GPREGRET;
  mock_soil_value = 400 + (count_number % 5) * 60;

  setupBLE();
}

// ─── loop ────────────────────────────────────────────────────
void loop() {
  // STEP 1: Mock soil value
  int soil_value = getMockSoil();

  // STEP 2: ส่ง BLE — start() จะ auto-stop หลังครบ ADVERTISE_DURATION_MS
  advertiseOnce(soil_value);

  // รอให้ส่งครบ + buffer 500ms ให้ BLE stack ปิดสนิท
  delay(ADVERTISE_DURATION_MS + 500);

  // STEP 3: บันทึก counter
  count_number++;
  NRF_POWER->GPREGRET = count_number;

  // STEP 4: หลับ 1 นาที (FreeRTOS WFI, BLE radio ปิดแล้ว)
  delay(SLEEP_DURATION_MS);
}
