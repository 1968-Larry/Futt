/**
 * FUTT - Google Apps Script that receives results from the FUTT display
 * and appends them to a Google Sheet.
 *
 * Setup:
 *  1. In the sheet: Extensions -> Apps Script, paste this file.
 *  2. Set EXPECTED_SECRET to the same secret as on the display's web page.
 *  3. Deploy -> New deployment -> Web app
 *       Execute as: Me
 *       Who has access: Anyone
 *  4. Paste the web app URL into the display's web page ("Apps Script URL").
 *
 * POST body (JSON, one result per request):
 *   { "secret", "rid", "ts", "mode", "id", "value", "id2", "value2", "uncertain" }
 *   mode: STANDARD | SPLIT | PARASLALOM | SPEED
 *   rid:  number that never repeats on that display; used to ignore a row
 *         the display sends again after a timeout.
 *
 * Columns: timestamp | mode | id | value | id2 | value2 | uncertain | rid
 */

var SHEET_NAME = "Results";
var EXPECTED_SECRET = "CHANGE_ME";  // must match the display
var DUPLICATE_SCAN_ROWS = 50;       // how many recent rows are checked for the same rid
var HEADER = ["timestamp", "mode", "id", "value", "id2", "value2", "uncertain", "rid"];

function doPost(e) {
  try {
    var data = JSON.parse(e.postData.contents);
    if (!data.secret || data.secret !== EXPECTED_SECRET) {
      return respond_({ status: "error", message: "wrong secret" });
    }
    var sheet = getOrCreateSheet_();
    var rid = String(data.rid || "");
    if (rid && isRecentRid_(sheet, rid)) {
      // Already stored; answer OK so the display moves on.
      return respond_({ status: "ok", message: "duplicate ignored" });
    }
    appendRow_(sheet, data, rid);
    return respond_({ status: "ok", message: "stored" });
  } catch (err) {
    return respond_({ status: "error", message: String(err) });
  }
}

function getOrCreateSheet_() {
  var ss = SpreadsheetApp.getActiveSpreadsheet();
  var sheet = ss.getSheetByName(SHEET_NAME);
  if (!sheet) {
    sheet = ss.insertSheet(SHEET_NAME);
    sheet.appendRow(HEADER);
  }
  return sheet;
}

function isRecentRid_(sheet, rid) {
  var last = sheet.getLastRow();
  if (last < 2) return false;
  var first = Math.max(2, last - DUPLICATE_SCAN_ROWS + 1);
  var values = sheet.getRange(first, 8, last - first + 1, 1).getValues();
  for (var i = 0; i < values.length; i++) {
    if (String(values[i][0]) === rid) return true;
  }
  return false;
}

function appendRow_(sheet, data, rid) {
  var row = sheet.getLastRow() + 1;
  writeCell_(sheet.getRange(row, 1), String(data.ts || ""), false);
  writeCell_(sheet.getRange(row, 2), String(data.mode || ""), false);
  writeCell_(sheet.getRange(row, 3), String(data.id || ""), false);
  writeCell_(sheet.getRange(row, 4), String(data.value || ""), true);
  writeCell_(sheet.getRange(row, 5), String(data.id2 || ""), false);
  writeCell_(sheet.getRange(row, 6), String(data.value2 || ""), true);
  sheet.getRange(row, 7).setValue(data.uncertain ? "YES" : "");
  sheet.getRange(row, 8).setValue(rid);
}

/**
 * Times ("MM:SS.hh" or "SS.hh", always two decimals) become real time
 * values ([mm]:ss.00) that can be sorted and calculated with. Other numbers
 * (speed "36.0", racer numbers) become numbers; anything else stays text.
 */
function writeCell_(cell, text, mayBeTime) {
  var mLong = text.match(/^(\d+):([0-5]\d)\.(\d\d)$/);
  var mShort = text.match(/^(\d{1,2})\.(\d\d)$/);
  if (mayBeTime && (mLong || mShort)) {
    var seconds = mLong
        ? parseInt(mLong[1], 10) * 60 + parseInt(mLong[2], 10) + parseInt(mLong[3], 10) / 100
        : parseInt(mShort[1], 10) + parseInt(mShort[2], 10) / 100;
    cell.setNumberFormat("[mm]:ss.00");
    cell.setValue(seconds / 86400);
    return;
  }
  if (/^-?\d+(\.\d+)?$/.test(text)) {
    cell.setNumberFormat("General");
    cell.setValue(parseFloat(text));
    return;
  }
  cell.setNumberFormat("@");
  cell.setValue(text);
}

function respond_(obj) {
  return ContentService.createTextOutput(JSON.stringify(obj))
      .setMimeType(ContentService.MimeType.JSON);
}
