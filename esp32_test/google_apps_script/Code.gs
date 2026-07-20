/**
 * Google Apps Script — Soil Sensor Logger
 * ================================================
 * วิธีใช้งาน:
 *   1. เปิด Google Sheets ใหม่
 *   2. ไปที่ Extensions → Apps Script
 *   3. วางโค้ดนี้ทับโค้ดเดิมทั้งหมด
 *   4. กด Save แล้ว Deploy → New deployment
 *      - Type: Web app
 *      - Execute as: Me
 *      - Who has access: Anyone
 *   5. คัดลอก Web App URL ไปใส่ใน SCRIPT_URL ใน ESP32
 * ================================================
 */

// ─── ชื่อ Sheet ที่จะบันทึกข้อมูล (ค่าเริ่มต้นคือ Sheet แรก) ───
var SHEET_NAME = "SoilData";

// ─── หัวตาราง (สร้างครั้งแรกเท่านั้น) ───
var HEADERS = ["Timestamp", "Sensor ID", "Soil Value", "Soil (%)"];

// ─── ช่วงค่า ADC ของ Soil Sensor สำหรับแปลงเป็น % ───
var SOIL_DRY = 3000;  // ค่า ADC ตอนแห้งสนิท  → 0%
var SOIL_WET = 1000;  // ค่า ADC ตอนเปียกสนิท → 100%

/**
 * แปลงค่า raw ADC เป็นเปอร์เซ็นต์ความชื้น
 * @param {number} raw — ค่า ADC จาก ESP32
 * @returns {number} ค่าความชื้น 0–100%
 */
function soilToPercent(raw) {
  var pct = ((SOIL_DRY - raw) / (SOIL_DRY - SOIL_WET)) * 100;
  // จำกัดขอบเขต 0–100
  return Math.min(100, Math.max(0, Math.round(pct)));
}

/**
 * ดึง (หรือสร้าง) Sheet ที่ชื่อ SHEET_NAME
 * @returns {GoogleAppsScript.Spreadsheet.Sheet}
 */
function getOrCreateSheet() {
  var ss    = SpreadsheetApp.getActiveSpreadsheet();
  var sheet = ss.getSheetByName(SHEET_NAME);

  if (!sheet) {
    sheet = ss.insertSheet(SHEET_NAME);
    // ใส่หัวตาราง
    sheet.appendRow(HEADERS);

    // จัดสไตล์หัวตาราง
    var headerRange = sheet.getRange(1, 1, 1, HEADERS.length);
    headerRange.setBackground("#1a73e8");
    headerRange.setFontColor("#ffffff");
    headerRange.setFontWeight("bold");
    headerRange.setHorizontalAlignment("center");

    // ปรับความกว้างคอลัมน์
    sheet.setColumnWidth(1, 200); // Timestamp
    sheet.setColumnWidth(2, 160); // Sensor ID
    sheet.setColumnWidth(3, 110); // Soil Value
    sheet.setColumnWidth(4, 90);  // Soil (%)

    // ตรึงแถวหัว
    sheet.setFrozenRows(1);

    Logger.log("[GAS] สร้าง Sheet ใหม่: " + SHEET_NAME);
  }

  return sheet;
}

/**
 * บันทึกข้อมูล id + soil ลง Google Sheets
 * @param {string} sensorId  — id ของ sensor เช่น "3C8A1F2B4C6D"
 * @param {number} soilRaw   — ค่า soil raw จาก ESP32
 */
function logSoilData(sensorId, soilRaw) {
  var sheet   = getOrCreateSheet();
  var now     = new Date();
  var soilPct = soilToPercent(soilRaw);

  // เพิ่มแถวข้อมูล
  sheet.appendRow([now, sensorId, soilRaw, soilPct]);

  Logger.log("[GAS] บันทึกแล้ว → id=" + sensorId +
             ", soil=" + soilRaw + " (" + soilPct + "%)");
}

// ─────────────────────────────────────────────────────
//  HTTP Handler
// ─────────────────────────────────────────────────────

/**
 * รับ HTTP GET (ใช้สำหรับทดสอบผ่าน Browser)
 * ตัวอย่าง: ?id=3C8A1F2B4C6D&soil=1234
 */
function doGet(e) {
  try {
    var id   = e.parameter.id   || "unknown";
    var soil = parseInt(e.parameter.soil || "0", 10);

    logSoilData(id, soil);

    return ContentService
      .createTextOutput(JSON.stringify({ status: "ok", id: id, soil: soil }))
      .setMimeType(ContentService.MimeType.JSON);

  } catch (err) {
    return ContentService
      .createTextOutput(JSON.stringify({ status: "error", message: err.toString() }))
      .setMimeType(ContentService.MimeType.JSON);
  }
}

/**
 * รับ HTTP POST จาก ESP32
 * Body: { "id": "3C8A1F2B4C6D", "soil": 1234 }
 */
function doPost(e) {
  try {
    var body = JSON.parse(e.postData.contents);
    var id   = body.id   || "unknown";
    var soil = parseInt(body.soil || 0, 10);

    logSoilData(id, soil);

    return ContentService
      .createTextOutput(JSON.stringify({ status: "ok", id: id, soil: soil }))
      .setMimeType(ContentService.MimeType.JSON);

  } catch (err) {
    return ContentService
      .createTextOutput(JSON.stringify({ status: "error", message: err.toString() }))
      .setMimeType(ContentService.MimeType.JSON);
  }
}
