#include "web_ui.h"

#include <WebServer.h>

#include "../display_config.h"
#include "local_settings.h"
#include "logbuf.h"
#include "master_link.h"
#include "master_settings.h"
#include "net.h"
#include "panel.h"
#include "results.h"

static WebServer gServer(80);

static String htmlEscape(const String& in) {
  String out = in;
  out.replace("&", "&amp;");
  out.replace("<", "&lt;");
  out.replace(">", "&gt;");
  out.replace("'", "&#39;");
  out.replace("\"", "&quot;");
  return out;
}

// Short codes in the redirect URL, shown as text on the page.
static const char* const kNotes[][2] = {
    {"saved", "Saved"},
    {"sent", "Sent to the master"},
    {"nochange", "Nothing changed"},
    {"sync", "Comparing with the master - see the log"},
    {"pushed", "All settings sent"},
    {"refresh", "Refreshing"},
    {"resend", "All results will be sent again"},
    {"cleared", "Results deleted"},
    {"pwsaved", "Password saved - takes effect after a restart"},
    {"pwshort", "The access point password must be 8-63 characters - nothing changed"},
};

static uint32_t gRestartAtMs = 0;  // 0 = no restart requested

static void redirectHome(const char* code) {
  gServer.sendHeader("Location", String("/?msg=") + code);
  gServer.send(303);
}

static String noteText(const String& code) {
  for (const auto& note : kNotes) {
    if (code == note[0]) return note[1];
  }
  return "";
}

// ---------- Page ----------

static const char kHead[] = R"HTML(<!DOCTYPE html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>FUTT Display</title>
<style>
body{font-family:monospace;background:#111;color:#ddd;margin:0;padding:16px;}
h1{color:#6f6;font-size:1.2em;}
h2{color:#9cf;border-bottom:1px solid #444;padding-bottom:4px;margin-top:26px;}
h3{color:#8a8;font-size:0.95em;margin:14px 0 4px 0;text-transform:uppercase;letter-spacing:0.5px;}
table{border-collapse:collapse;width:100%;max-width:680px;}
td,th{padding:4px 8px;vertical-align:middle;text-align:left;}
th{color:#999;font-weight:normal;border-bottom:1px solid #333;}
input[type=text],input[type=number],select{background:#222;color:#eee;border:1px solid #555;padding:4px;width:140px;}
.ok{color:#6f6;}.err{color:#f66;}.small{color:#888;font-size:0.85em;}.note{color:#6f6;}
button{background:#2a6;color:#fff;border:0;padding:8px 16px;margin:10px 6px 0 0;cursor:pointer;border-radius:4px;}
button.danger{background:#a33;}
a{color:#9cf;}
.box{border:1px solid #555;border-radius:4px;padding:12px;background:#1a1a1a;max-width:680px;}
.box.danger{border-color:#a33;background:#2a1010;}
#log{background:#000;border:1px solid #333;padding:8px;height:260px;overflow-y:scroll;white-space:pre-wrap;font-size:0.82em;line-height:1.5;}
#bar{display:flex;flex-wrap:wrap;align-items:center;gap:10px;padding:6px 0;font-size:0.82em;}
#bar select{width:auto;}#bar button{margin:0;padding:3px 8px;background:#333;}
.t-sys{color:#ccc}.t-wifi{color:#7bd6ff}.t-ota{color:#c99bff}.t-web{color:#ffc978}.t-in{color:#59d0ff}
.t-out{color:#ffd35c}.t-dbg{color:#777}.t-sheets{color:#9f9}.t-ack-ok{color:#6f6}.t-ack-err{color:#f66;font-weight:bold}
.t-warn{color:#ff9800;font-weight:bold;background:#3a2200}
</style></head><body>
<h1>FUTT Display</h1>
)HTML";

static const char kLogSection[] = R"HTML(
<h2>Log</h2>
<div id="bar">
<label>Show: <select id="filter" onchange="render()">
<option value="all">All</option><option value="nodbg">All except master log</option>
<option value="sys">System</option><option value="in">From master</option><option value="out">To master</option>
<option value="ack">ACK</option><option value="warn">Warnings</option><option value="dbg">Master log (DBG)</option>
<option value="sheets">Sheets</option><option value="wifi">WiFi</option><option value="ota">OTA</option><option value="web">Web</option>
</select></label>
<label><input type="checkbox" id="auto" checked> Follow</label>
<button type="button" onclick="copyLog()" id="copy">Copy</button>
<a href="/log-download">Download</a>
</div>
<div id="log"></div>
<script>
function tagOf(l){const m=l.match(/^\[[0-9:]+\] \[([A-Z-]+)\]/);if(!m)return 'sys';const t=m[1].toLowerCase();
 return t==='ack'?(l.includes('ERR')?'ack-err':'ack-ok'):t;}
function esc(s){return s.replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;');}
async function copyLog(){const b=document.getElementById('copy');
 try{await navigator.clipboard.writeText(document.getElementById('log').innerText);b.textContent='Copied';}
 catch(e){b.textContent='Failed';}setTimeout(()=>b.textContent='Copy',1500);}
let lines=[],next=0,busy=false;
async function refresh(){if(busy)return;busy=true;try{const r=await fetch('/log?from='+next);
 const got=(await r.text()).split('\n').filter(l=>l);const [n,first]=got.shift().split(' ').map(Number);
 const isNew=got.length>0||first!==next;
 if(first!==next)lines=[];
 lines=lines.concat(got).slice(-500);next=n;if(isNew)render();}catch(e){}busy=false;}
function render(){
 const el=document.getElementById('log');const f=document.getElementById('filter').value;
 const atEnd=el.scrollTop+el.clientHeight>=el.scrollHeight-5;
 el.innerHTML=lines.map(l=>{const t=tagOf(l);const g=t.startsWith('ack')?'ack':t;
  if(f==='nodbg'?g==='dbg':(f!=='all'&&f!==g))return '';return '<div class="t-'+t+'">'+esc(l)+'</div>';}).join('');
 if(document.getElementById('auto').checked&&atEnd)el.scrollTop=el.scrollHeight;}
setInterval(refresh,2000);refresh();
</script></body></html>
)HTML";

static void sendDisplaySection() {
  String h = "<h2>Display</h2><form method='POST' action='/save-display'><table>";
  h += "<tr><td>Brightness (0-255)</td><td><input type='number' name='brightness' min='0' "
       "max='255' value='" +
       String(gLocal.brightness) + "'></td></tr>";
  h += "<tr><td>Rotation</td><td><select name='rotation'>";
  for (int r = 0; r < 4; r++) {
    h += "<option value='" + String(r) + "'" + (r == gLocal.rotation ? " selected" : "") + ">" +
         String(r * 90) + "°</option>";
  }
  h += "</select></td></tr>";
  h += "<tr><td>Baud rate to master</td><td><input type='number' name='baud' value='" +
       String(gLocal.masterBaud) + "'></td></tr>";
  h += "<tr><td>Show unconfirmed results (*)</td><td><input type='checkbox' name='flagged' "
       "value='1'" +
       String(gLocal.showFlagged ? " checked" : "") +
       "> <span class='small'>always stored either way</span></td></tr>";
  h += "<tr><td>Show running time</td><td><input type='checkbox' name='running' value='1'" +
       String(gLocal.showRunning ? " checked" : "") +
       "> <span class='small'>top row: the racer closest to the finish (standard "
       "timing)</span></td></tr>";
  h += "</table><button type='submit'>Save</button></form>";
  gServer.sendContent(h);
}

static void sendPasswordSection() {
  String h = "<h2>Passwords</h2>";
  if (gLocal.apPassword == dcfg::kDefaultPassword || gLocal.otaPassword == dcfg::kDefaultPassword) {
    h += "<p class='err'>The default password \"" + String(dcfg::kDefaultPassword) +
         "\" is still in use - change it.</p>";
  }
  h += "<form method='POST' action='/save-passwords'><table>";
  h += "<tr><td>Access point " + String(dcfg::kApName) +
       "</td><td><input type='password' name='ap' autocomplete='new-password' "
       "placeholder='unchanged'> <span class='small'>8-63 characters</span></td></tr>";
  h += "<tr><td>Upload over WiFi (OTA)</td><td><input type='password' name='ota' "
       "autocomplete='new-password' placeholder='unchanged'></td></tr>";
  h += "</table><p class='small'>Empty field = keep the current one. Takes effect after a "
       "restart.</p>"
       "<button type='submit'>Save passwords</button></form>";
  h += "<form method='POST' action='/restart' onsubmit=\"return confirm('Restart "
       "the display?')\"><button>Restart display</button></form>";
  gServer.sendContent(h);
}

static void sendMasterSettingsSection() {
  String h = "<h2>Master settings</h2>";
  h += "<p class='small'>Changes are sent to the master at once. When the master starts, the "
       "display compares settings and sends whatever differs.</p>";
  h += "<form method='POST' action='/save-master'>";
  String group;
  for (int i = 0; i < msCount(); i++) {
    if (group != msGroup(i)) {
      if (group.length() > 0) h += "</table>";
      group = msGroup(i);
      h += "<h3>" + group + "</h3><table>";
    }
    String name = msName(i);
    h += "<tr><td>" + name + "</td><td>";
    if (msKind(i) == SettingKind::Choice) {
      h += "<select name='" + name + "'>";
      String choices = msChoices(i);
      int start = 0;
      while (start <= (int)choices.length()) {
        int bar = choices.indexOf('|', start);
        String opt = bar < 0 ? choices.substring(start) : choices.substring(start, bar);
        h += "<option" + String(opt == msValue(i) ? " selected" : "") + ">" + opt + "</option>";
        if (bar < 0) break;
        start = bar + 1;
      }
      h += "</select>";
    } else {
      h += "<input type='text' name='" + name + "' value='" + htmlEscape(msValue(i)) + "'>";
    }
    h += "</td><td class='" + String(msAckFailed(i) ? "err" : "small") + "'>" +
         htmlEscape(msAckMessage(i)) + "</td></tr>";
    if (h.length() > 3000) {  // keep chunks small
      gServer.sendContent(h);
      h = "";
    }
  }
  h += "</table><button type='submit'>Save and send</button></form>";
  h += "<form method='POST' action='/sync' style='display:inline'><button type='submit'>Compare "
       "with master</button></form>";
  h += "<form method='POST' action='/push-all' style='display:inline'><button "
       "type='submit'>Send all</button></form>";
  if (netConnected()) {
    h += "<p><a href='http://" + netAddress() + ":8080' target='_blank'>WiFi settings</a></p>";
  } else {
    h += String("<p class='small'>Running own access point (") + dcfg::kApName +
         "). WiFi is set up on port 8080.</p>";
  }
  gServer.sendContent(h);
}

static void sendResultsSection() {
  long total = resultsTotal();
  long uploaded = resultsUploaded();
  String h = "<h2>Results</h2><table>";
  h += "<tr><td>Stored</td><td>" + String(total) + "</td></tr>";
  h += "<tr><td>Uploaded to Sheets</td><td>" + String(uploaded) + "</td></tr>";
  h += "<tr><td>Waiting</td><td>" + String(total - uploaded) + "</td></tr></table>";
  h += "<p><a href='/results.csv'>Download all results (CSV)</a></p>";
  h += "<form method='POST' action='/save-sheets'><table>";
  h += "<tr><td>Upload to Google Sheets</td><td><input type='checkbox' name='enabled' "
       "value='1'" +
       String(gSheets.enabled ? " checked" : "") + "></td></tr>";
  h += "<tr><td>Apps Script URL</td><td><input type='text' name='url' style='width:300px' "
       "value='" +
       htmlEscape(gSheets.url) + "'></td></tr>";
  h += "<tr><td>Secret</td><td><input type='text' name='secret' value='" +
       htmlEscape(gSheets.secret) + "'></td></tr>";
  h += "</table><button type='submit'>Save</button></form>";
  h += "<form method='POST' action='/results-resend' style='display:inline'><button "
       "type='submit'>Send everything to Sheets again</button></form>";
  h += "<form method='POST' action='/results-clear' style='display:inline' onsubmit=\"return "
       "confirm('Delete all stored results? This cannot be undone.')\"><button "
       "class='danger' type='submit'>Delete stored results</button></form>";
  gServer.sendContent(h);
}

static void sendStatusSection() {
  String h = "<h2>Master</h2><div class='box'>";
  h += "<p class='small'>Version: " + htmlEscape(linkMasterVersion()) +
       " <a href='/refresh'>(refresh)</a></p>";
  h += "<p class='small'>Racers on course: " + String(linkRacersOnCourse()) + "</p>";
  if (linkPeerCount() == 0) {
    h += "<p class='small'>No START/SPLIT units known yet.</p>";
  } else {
    h += "<table><tr><th>Unit</th><th>Role</th><th>Status</th><th>Heard</th><th>FW</th><th>Config"
         "</th><th>Battery</th></tr>";
    for (int i = 0; i < linkPeerCount(); i++) {
      const PeerRow& p = linkPeer(i);
      long ago = p.lastSeenMs.toInt() / 1000;
      h += "<tr><td>" + htmlEscape(p.mac) + "</td><td>" + htmlEscape(p.role) + "</td><td class='" +
           String(p.online ? "ok'>online" : "err'>offline") + "</td><td>" + String(ago) +
           " s ago</td><td>" + htmlEscape(p.firmware) + "</td><td class='" +
           String(p.config == "OK" ? "ok" : "err") + "'>" + htmlEscape(p.config) + "</td><td" +
           (p.batteryMv <= 0 ? String(">-")
                             : String(p.batteryMv < dcfg::kBatteryLowMv ? " class='err'>" : ">") +
                                   String(p.batteryMv / 1000.0, 2) + " V (" +
                                   String(batteryPercent(p.batteryMv)) + " %)") +
           "</td></tr>";
    }
    h += "</table>";
  }
  h += "</div>";
  gServer.sendContent(h);
}

static const char kMaintenanceSection[] = R"HTML(
<h2>SUPERDEBUG</h2><div class="box">
<p class="small">Every unit keeps its last 200 log lines at all times (level 1 = events, 2 = everything, 0 = off).
The fetched lines arrive as DBG lines in the log below and take a few minutes per unit.</p>
<form method="POST" action="/action" style="display:inline"><input type="hidden" name="name" value="SUPERDEBUG"><input type="hidden" name="value" value="0"><button>Level 0</button></form>
<form method="POST" action="/action" style="display:inline"><input type="hidden" name="name" value="SUPERDEBUG"><input type="hidden" name="value" value="1"><button>Level 1</button></form>
<form method="POST" action="/action" style="display:inline"><input type="hidden" name="name" value="SUPERDEBUG"><input type="hidden" name="value" value="2"><button>Level 2</button></form>
<form method="POST" action="/action"><input type="hidden" name="name" value="SUPERDEBUGFETCH"><input type="hidden" name="value" value="1"><button>Fetch logs from all units</button></form>
</div>
<h2>Master maintenance</h2><div class="box danger">
<p class="small">Update over WiFi: the master stops timing until new firmware has been uploaded or the power is cycled.</p>
<form method="POST" action="/action" onsubmit="return confirm('Put the master in update mode? Timing stops.')"><input type="hidden" name="name" value="OTAMODE"><input type="hidden" name="value" value="1"><button class="danger">Update master firmware (OTAMODE)</button></form>
<p class="small">Factory reset deletes the settings saved on the master. The display sends its settings again once the master has started.</p>
<form method="POST" action="/action" onsubmit="return confirm('Delete all settings saved on the master?')"><input type="hidden" name="name" value="FACTORYRESET"><input type="hidden" name="value" value="1"><button class="danger">Factory reset master</button></form>
</div>
)HTML";

static void handleRoot() {
  gServer.setContentLength(CONTENT_LENGTH_UNKNOWN);
  gServer.send(200, "text/html", "");
  gServer.sendContent(kHead);
  String note = noteText(gServer.arg("msg"));
  if (note.length() > 0) gServer.sendContent("<p class='note'>" + note + "</p>");
  sendStatusSection();
  sendDisplaySection();
  sendPasswordSection();
  sendMasterSettingsSection();
  sendResultsSection();
  gServer.sendContent(kMaintenanceSection);
  gServer.sendContent(kLogSection);
  gServer.sendContent("");  // end of chunked response
}

// ---------- Actions ----------

static void handleSaveDisplay() {
  int brightness = constrain((int)gServer.arg("brightness").toInt(), 0, 255);
  int rotation = constrain((int)gServer.arg("rotation").toInt(), 0, 3);
  long baud = gServer.arg("baud").toInt();
  bool flagged = gServer.arg("flagged") == "1";

  if (brightness != gLocal.brightness) panelSetBrightness(brightness);
  if (rotation != gLocal.rotation) panelSetRotation(rotation);
  if (baud > 0 && baud != gLocal.masterBaud) linkSetBaud(baud);
  gLocal.brightness = brightness;
  gLocal.rotation = rotation;
  if (baud > 0) gLocal.masterBaud = baud;
  gLocal.showFlagged = flagged;
  gLocal.showRunning = gServer.arg("running") == "1";
  localSettingsSave();
  logLine("WEB", "Display settings saved");
  redirectHome("saved");
}

// Empty fields keep the current password. Nothing is saved if either new
// value is invalid.
static void handleSavePasswords() {
  String ap = gServer.arg("ap");
  String ota = gServer.arg("ota");
  if (ap.length() > 0 && !localValidApPassword(ap)) {
    redirectHome("pwshort");
    return;
  }
  if (ap.length() == 0 && ota.length() == 0) {
    redirectHome("nochange");
    return;
  }
  if (ap.length() > 0) gLocal.apPassword = ap;
  if (ota.length() > 0) gLocal.otaPassword = ota;
  localSettingsSave();
  logLine("WEB", String("Password changed:") + (ap.length() > 0 ? " access point" : "") +
                     (ota.length() > 0 ? " OTA" : ""));
  redirectHome("pwsaved");
}

static void handleSaveMaster() {
  int changed = 0;
  for (int i = 0; i < msCount(); i++) {
    if (!gServer.hasArg(msName(i))) continue;
    String value = msNormalize(i, gServer.arg(msName(i)));
    if (value == msValue(i)) continue;
    logLine("WEB", String(msName(i)) + ": " + msValue(i) + " -> " + value);
    msStore(i, value);
    linkSendSetting(i);
    changed++;
  }
  redirectHome(changed > 0 ? "sent" : "nochange");
}

static void handleAction() {
  String name = gServer.arg("name");
  int value = (int)gServer.arg("value").toInt();
  static const char* const kAllowed[] = {"OTAMODE", "FACTORYRESET", "SUPERDEBUG",
                                         "SUPERDEBUGFETCH"};
  for (const char* allowed : kAllowed) {
    if (name == allowed) {
      logLine("WEB", "Action " + name + "=" + String(value));
      linkSendAction(allowed, value);
      redirectHome("sent");
      return;
    }
  }
  gServer.send(400, "text/plain", "unknown action");
}

static void handleSaveSheets() {
  gSheets.enabled = gServer.arg("enabled") == "1";
  gSheets.url = gServer.arg("url");
  gSheets.url.trim();
  gSheets.secret = gServer.arg("secret");
  sheetsSave();
  logLine("WEB", String("Sheets upload ") + (gSheets.enabled ? "on" : "off"));
  redirectHome("saved");
}

static void handleResultsCsv() {
  gServer.sendHeader("Content-Disposition", "attachment; filename=results.csv");
  gServer.send(200, "text/csv", resultsCsv());
}

void webInit() {
  gServer.on("/", HTTP_GET, handleRoot);
  gServer.on("/save-display", HTTP_POST, handleSaveDisplay);
  gServer.on("/save-master", HTTP_POST, handleSaveMaster);
  gServer.on("/save-passwords", HTTP_POST, handleSavePasswords);
  gServer.on("/restart", HTTP_POST, []() {
    logLine("WEB", "Restart requested");
    gServer.send(200, "text/html",
                 "<meta charset='utf-8'><meta http-equiv='refresh' content='10;url=/'>"
                 "Restarting...");
    gRestartAtMs = millis() + 1000;  // let the reply go out first
    if (gRestartAtMs == 0) gRestartAtMs = 1;
  });
  gServer.on("/sync", HTTP_POST, []() {
    linkSyncSettings();
    redirectHome("sync");
  });
  gServer.on("/push-all", HTTP_POST, []() {
    linkPushAllSettings();
    redirectHome("pushed");
  });
  gServer.on("/refresh", HTTP_GET, []() {
    linkRequestVersion();
    linkRequestPeers();
    redirectHome("refresh");
  });
  gServer.on("/action", HTTP_POST, handleAction);
  gServer.on("/save-sheets", HTTP_POST, handleSaveSheets);
  gServer.on("/results.csv", HTTP_GET, handleResultsCsv);
  gServer.on("/results-resend", HTTP_POST, []() {
    resultsResendAll();
    redirectHome("resend");
  });
  gServer.on("/results-clear", HTTP_POST, []() {
    resultsClear();
    redirectHome("cleared");
  });
  gServer.on("/log", HTTP_GET, []() {
    gServer.send(200, "text/plain", logTextFrom(strtoul(gServer.arg("from").c_str(), nullptr, 10)));
  });
  gServer.on("/log-download", HTTP_GET, []() {
    gServer.sendHeader("Content-Disposition", "attachment; filename=log.txt");
    gServer.send(200, "text/plain", logText());
  });
  gServer.begin();
  logLine("WEB", "Web page on http://" + netAddress());
}

void webTick() {
  gServer.handleClient();
  if (gRestartAtMs != 0 && (int32_t)(millis() - gRestartAtMs) >= 0) ESP.restart();
}
