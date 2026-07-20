// sensor_sleep.cpp — Real Sensor version + Sleep (ใช้กับถ่านกระดุม)
// ส่ง BLE Advertising ด้วยค่าจากเซนเซอร์จริง 5 วินาที → หลับ (WFI) 1 นาที → ตื่นใหม่
//
// ─── วงจรการต่อสาย ────────────────────────────────────────────────────────────
//  แฉกที่ 1 (ฝั่งบวกเซนเซอร์) : สายสีน้ำเงิน → P0.29 (Power Gate)
//    - ควบคุมไฟเลี้ยงเซนเซอร์ผ่านโค้ด (HIGH = เปิด, LOW = ปิด)
//    - ไม่มีตัวต้านทานกั้น เชื่อมตรงกับ GPIO ได้เลย
//
//  แฉกที่ 2 (ฝั่งสัญญาณเซนเซอร์) : สายสีม่วง → P0.31 (Signal Input = AIN7)
//    - มีตัวต้านทาน 10 kΩ จั๊มคร่อมจากสายสัญญาณลง GND (Pull-down ภายนอก)
//    - ใช้ SAADC AIN7 อ่านตรง ๆ (ไม่พึ่ง Arduino pin number เพราะ mapping ต่างบอร์ด)
//
// หมายเหตุ: nRF52840 ใช้ FreeRTOS tickless idle ระหว่าง delay()
//   → CPU เข้า WFI อัตโนมัติ กินไฟต่ำ
// ─────────────────────────────────────────────────────────────────────────────

#include <Arduino.h>
#include <bluefruit.h>

// ─── Hardware constants ────────────────────────────────────────────────────────
// ใช้ bit position ใน NRF_P0 register ตรง ๆ แทน Arduino pin number
#define SENSOR_POWER_BIT   29U   // P0.29 — Power Gate (bit 29 ใน NRF_P0->OUT)
// P0.31 = SAADC AIN7 — กำหนดผ่าน SAADC_CH_PSELP_PSELP_AnalogInput7 ด้านล่าง

// ─── ค่าคงที่ ────────────────────────────────────────────────────────────────
const uint32_t ADVERTISE_DURATION_MS = 5000;   // ส่ง BLE 5 วินาที
const uint32_t SLEEP_DURATION_MS     = 60000;  // หลับ 1 นาที (FreeRTOS WFI)
const uint32_t SENSOR_WARMUP_MS      = 100;    // รอให้เซนเซอร์เสถียรหลังจ่ายไฟ (ms)
const uint8_t  SENSOR_SAMPLES        = 8;      // จำนวนครั้งที่ sample เพื่อ average

// ─── ตัวแปร ──────────────────────────────────────────────────────────────────
uint8_t count_number = 0;
char    id_str[13]   = {0};

// ─── อ่านค่า ADC ผ่าน SAADC AIN7 (P0.31) โดยตรง ────────────────────────────
// เหตุผล: analogRead(31) บน nRF52840 Arduino BSP ไม่ map ตรงกับ P0.31
//         ต้องโปรแกรม SAADC peripheral ตรง ๆ เพื่อความถูกต้อง 100%
static int16_t saadc_read_ain7() {
  // ตั้งค่า SAADC
  NRF_SAADC->RESOLUTION   = SAADC_RESOLUTION_VAL_12bit;    // 12-bit (0–4095)
  NRF_SAADC->OVERSAMPLE   = SAADC_OVERSAMPLE_OVERSAMPLE_Bypass;
  NRF_SAADC->ENABLE       = SAADC_ENABLE_ENABLE_Enabled;

  // ช่อง 0: P0.31 = AIN7, single-ended
  NRF_SAADC->CH[0].PSELP  = SAADC_CH_PSELP_PSELP_AnalogInput7;  // P0.31
  NRF_SAADC->CH[0].PSELN  = SAADC_CH_PSELN_PSELN_NC;             // ไม่มีขา negative
  NRF_SAADC->CH[0].CONFIG =
      (SAADC_CH_CONFIG_RESP_Bypass     << SAADC_CH_CONFIG_RESP_Pos)   |
      (SAADC_CH_CONFIG_RESN_Bypass     << SAADC_CH_CONFIG_RESN_Pos)   |
      (SAADC_CH_CONFIG_GAIN_Gain1_6    << SAADC_CH_CONFIG_GAIN_Pos)   |
      (SAADC_CH_CONFIG_REFSEL_Internal << SAADC_CH_CONFIG_REFSEL_Pos) |
      (SAADC_CH_CONFIG_TACQ_10us       << SAADC_CH_CONFIG_TACQ_Pos)   |
      (SAADC_CH_CONFIG_MODE_SE         << SAADC_CH_CONFIG_MODE_Pos);
  NRF_SAADC->CH[0].LIMIT = 0;

  // ตั้ง result buffer
  volatile int16_t result = 0;
  NRF_SAADC->RESULT.PTR    = (uint32_t)&result;
  NRF_SAADC->RESULT.MAXCNT = 1;

  // START → SAMPLE → STOP
  NRF_SAADC->EVENTS_STARTED = 0;
  NRF_SAADC->TASKS_START    = 1;
  while (!NRF_SAADC->EVENTS_STARTED) {}
  NRF_SAADC->EVENTS_STARTED = 0;

  NRF_SAADC->EVENTS_END    = 0;
  NRF_SAADC->TASKS_SAMPLE  = 1;
  while (!NRF_SAADC->EVENTS_END) {}
  NRF_SAADC->EVENTS_END    = 0;

  NRF_SAADC->EVENTS_STOPPED = 0;
  NRF_SAADC->TASKS_STOP     = 1;
  while (!NRF_SAADC->EVENTS_STOPPED) {}
  NRF_SAADC->EVENTS_STOPPED = 0;

  // ปิด SAADC หลังใช้งาน (ประหยัดไฟ)
  NRF_SAADC->ENABLE = SAADC_ENABLE_ENABLE_Disabled;

  return (result < 0) ? 0 : result;
}

// ─── อ่านเซนเซอร์จริง (Power Gate + SAADC) ──────────────────────────────────
int readSoilSensor() {
  // เปิดไฟเลี้ยงเซนเซอร์ผ่าน P0.29 (NRF GPIO ตรงๆ)
  NRF_P0->DIRSET = (1UL << SENSOR_POWER_BIT);  // ตั้งเป็น output (ถ้ายังไม่ได้ตั้ง)
  NRF_P0->OUTSET = (1UL << SENSOR_POWER_BIT);  // P0.29 = HIGH → จ่ายไฟ

  // รอให้วงจรเซนเซอร์เสถียร
  delay(SENSOR_WARMUP_MS);

  // อ่านค่าหลายครั้งแล้วเฉลี่ยเพื่อลด noise
  uint32_t sum = 0;
  for (uint8_t i = 0; i < SENSOR_SAMPLES; i++) {
    sum += (uint32_t)saadc_read_ain7();
    delay(5);
  }
  int soil_value = (int)(sum / SENSOR_SAMPLES);

  // ปิดไฟเลี้ยงเซนเซอร์ทันทีหลังอ่านเสร็จ
  NRF_P0->OUTCLR = (1UL << SENSOR_POWER_BIT);  // P0.29 = LOW → ตัดไฟ

  return soil_value;
}

// ─── ฟังก์ชัน BLE ────────────────────────────────────────────────────────────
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
  // timeout หน่วย = วินาที → BLE auto-stop เอง
  Bluefruit.Advertising.start(ADVERTISE_DURATION_MS / 1000);
}

// ─── setup ───────────────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  // รอ Serial พร้อม (สูงสุด 2 วิ) เพื่อให้เห็น debug ตั้งแต่ต้น
  for (int i = 0; i < 20 && !Serial; i++) delay(100);

  Serial.println("=== SoilSensor boot ===");

  // ─ P0.29 Power Gate: ตั้งเป็น output + ปิดไว้ก่อน
  NRF_P0->DIRSET = (1UL << SENSOR_POWER_BIT);
  NRF_P0->OUTCLR = (1UL << SENSOR_POWER_BIT);

  // ─ P0.31 Analog Input: ตัด digital input buffer (จำเป็นสำหรับ SAADC บน nRF52840)
  //   ป้องกัน latch-up และ floating ผิดพลาดเมื่ออ่าน ADC
  NRF_P0->PIN_CNF[31] =
      (GPIO_PIN_CNF_DIR_Input          << GPIO_PIN_CNF_DIR_Pos)   |
      (GPIO_PIN_CNF_INPUT_Disconnect   << GPIO_PIN_CNF_INPUT_Pos) |  // disconnect buffer
      (GPIO_PIN_CNF_PULL_Disabled      << GPIO_PIN_CNF_PULL_Pos)  |  // pull-down ภายนอกแล้ว
      (GPIO_PIN_CNF_SENSE_Disabled     << GPIO_PIN_CNF_SENSE_Pos);

  // อ่าน boot counter จาก GPREGRET (รอดจาก reset)
  count_number = (uint8_t)NRF_POWER->GPREGRET;
  Serial.print("Boot count: ");
  Serial.println(count_number);

  setupBLE();
  Serial.println("BLE ready.");
}

// ─── loop ────────────────────────────────────────────────────────────────────
void loop() {
  // STEP 1: อ่านค่าจากเซนเซอร์จริง (Power Gate: P0.29, Signal: P0.31 AIN7)
  int soil_value = readSoilSensor();

  // Debug: แสดงค่า ADC ดิบผ่าน Serial Monitor
  Serial.print("[Sensor] ADC raw (0-4095): ");
  Serial.print(soil_value);
  Serial.print("  → BLE pkt[2..3]: 0x");
  Serial.print((soil_value >> 8) & 0xFF, HEX);
  Serial.println((soil_value & 0xFF) < 0x10 ? "0" + String(soil_value & 0xFF, HEX)
                                             : String(soil_value & 0xFF, HEX));

  // STEP 2: ส่ง BLE — start() จะ auto-stop หลังครบ ADVERTISE_DURATION_MS
  advertiseOnce(soil_value);
  Serial.println("[BLE] Advertising...");

  // รอให้ส่งครบ + buffer 500ms ให้ BLE stack ปิดสนิท
  delay(ADVERTISE_DURATION_MS + 500);
  Serial.println("[BLE] Done.");

  // STEP 3: บันทึก counter
  count_number++;
  NRF_POWER->GPREGRET = count_number;

  // STEP 4: หลับ 1 นาที (FreeRTOS WFI, BLE radio ปิดแล้ว)
  Serial.println("[Sleep] Sleeping 60s...");
  Serial.flush();  // flush ก่อนหลับ ไม่งั้น buffer หาย
  delay(SLEEP_DURATION_MS);
}
