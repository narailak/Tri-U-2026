/**
 * Google Apps Script — 7-Channel Soil Sensor & DHT22 Logger
 * =========================================================
 * วิธีใช้งาน:
 *   1. เปิด Google Sheets ใหม่
 *   2. ไปที่ Extensions → Apps Script
 *   3. วางโค้ดนี้ทับโค้ดเดิมทั้งหมด
 *   4. กด Save แล้ว Deploy → New deployment
 *      - Type: Web app
 *      - Execute as: Me
 *      - Who has access: Anyone
 *   5. คัดลอก Web App URL ไปใส่ใน GOOGLE_WEB_APP_URL ใน ESP32
 * =========================================================
 */

// ─── ชื่อ Sheet ที่จะบันทึกข้อมูล ───
var SHEET_NAME = "SoilAndDHTData";

// ─── หัวตาราง (สร้างครั้งแรกเท่านั้น) ───
var HEADERS = [
  "Timestamp", 
  "Device MAC", 
  "S1 (Raw)", 
  "S2 (Raw)", 
  "S3 (Raw)", 
  "S4 (Raw)", 
  "S5 (Raw)", 
  "S6 (Raw)", 
  "S7 (Raw)", 
  "Temperature (°C)", 
  "Humidity (%)"
];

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

    // ปรับความกว้างคอลัมน์ให้อ่านง่าย
    sheet.setColumnWidth(1, 200); // Timestamp
    sheet.setColumnWidth(2, 150); // Device MAC
    for (var i = 3; i <= 9; i++) {
      sheet.setColumnWidth(i, 100); // S1 - S7
    }
    sheet.setColumnWidth(10, 140); // Temperature
    sheet.setColumnWidth(11, 120); // Humidity

    // ตรึงแถวหัวตาราง
    sheet.setFrozenRows(1);

    Logger.log("[GAS] สร้าง Sheet ใหม่: " + SHEET_NAME);
  }

  return sheet;
}

/**
 * บันทึกข้อมูลทั้ง 7 เซนเซอร์และ DHT22 ลง Google Sheets
 */
function logData(mac, s1, s2, s3, s4, s5, s6, s7, temp, humi) {
  var sheet = getOrCreateSheet();
  var now = new Date();

  // เพิ่มแถวข้อมูล
  sheet.appendRow([
    now, 
    mac,
    s1 !== "" ? parseInt(s1, 10) : "",
    s2 !== "" ? parseInt(s2, 10) : "",
    s3 !== "" ? parseInt(s3, 10) : "",
    s4 !== "" ? parseInt(s4, 10) : "",
    s5 !== "" ? parseInt(s5, 10) : "",
    s6 !== "" ? parseInt(s6, 10) : "",
    s7 !== "" ? parseInt(s7, 10) : "",
    temp !== "" && temp !== "null" ? parseFloat(temp) : "",
    humi !== "" && humi !== "null" ? parseFloat(humi) : ""
  ]);

  Logger.log("[GAS] บันทึกแล้ว → MAC=" + mac +
             ", S1=" + s1 + ", S2=" + s2 + ", S3=" + s3 + 
             ", S4=" + s4 + ", S5=" + s5 + ", S6=" + s6 + ", S7=" + s7 + 
             ", Temp=" + temp + ", Humi=" + humi);
}

// ─────────────────────────────────────────────────────
//  HTTP Handler (GET & POST)
// ─────────────────────────────────────────────────────

/**
 * รับ HTTP GET (ใช้สำหรับ ESP32 GET request หรือทดสอบผ่าน Web Browser)
 * ตัวอย่าง URL: ?s1=1200&s2=1300&s3=1400&s4=1500&s5=1600&s6=1700&s7=1800&temp=28.5&humi=65.2
 */
function doGet(e) {
  try {
    var mac  = e.parameter.mac  || "";
    var s1   = e.parameter.s1   || "";
    var s2   = e.parameter.s2   || "";
    var s3   = e.parameter.s3   || "";
    var s4   = e.parameter.s4   || "";
    var s5   = e.parameter.s5   || "";
    var s6   = e.parameter.s6   || "";
    var s7   = e.parameter.s7   || "";
    var temp = e.parameter.temp || "";
    var humi = e.parameter.humi || "";

    logData(mac, s1, s2, s3, s4, s5, s6, s7, temp, humi);

    return ContentService
      .createTextOutput(JSON.stringify({ 
        status: "ok", 
        message: "Data logged successfully" 
      }))
      .setMimeType(ContentService.MimeType.JSON);

  } catch (err) {
    return ContentService
      .createTextOutput(JSON.stringify({ 
        status: "error", 
        message: err.toString() 
      }))
      .setMimeType(ContentService.MimeType.JSON);
  }
}

/**
 * รับ HTTP POST จาก ESP32
 */
function doPost(e) {
  try {
    var body = JSON.parse(e.postData.contents);
    var mac  = body.mac  || "";
    var s1   = body.s1   || "";
    var s2   = body.s2   || "";
    var s3   = body.s3   || "";
    var s4   = body.s4   || "";
    var s5   = body.s5   || "";
    var s6   = body.s6   || "";
    var s7   = body.s7   || "";
    var temp = body.temp || "";
    var humi = body.humi || "";

    logData(mac, s1, s2, s3, s4, s5, s6, s7, temp, humi);

    return ContentService
      .createTextOutput(JSON.stringify({ 
        status: "ok", 
        message: "Data logged successfully (POST)" 
      }))
      .setMimeType(ContentService.MimeType.JSON);

  } catch (err) {
    return ContentService
      .createTextOutput(JSON.stringify({ 
        status: "error", 
        message: err.toString() 
      }))
      .setMimeType(ContentService.MimeType.JSON);
  }
}
