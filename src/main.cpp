#include <Arduino.h>
#include <BleKeyboard.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <DNSServer.h>
#include <LittleFS.h>

#define NUM_TOUCH 4
#define FIRMWARE_DATE __DATE__
#define FIRMWARE_TIME __TIME__

int touchPins[NUM_TOUCH]   = {12, 14, 27, 13};
int thresholds[NUM_TOUCH]  = {40, 40, 40, 40};
char keysToSend[NUM_TOUCH] = {'a', 'b', 'c', 'd'};
bool useCmdShift[NUM_TOUCH] = {false, false, false, false};
bool touched[NUM_TOUCH]    = {false};

WebServer server(80);
Preferences preferences;

DNSServer dnsServer;
const byte DNS_PORT = 53;

BleKeyboard* bleKeyboardRef = nullptr;



String getShortDeviceName() {
  String mac = WiFi.macAddress();
  mac.replace(":", "");
  return "CC-Bot-" + mac.substring(mac.length() - 6);
}



String generateTouchHtml() {

  String html = "";

  for (int i = 0; i < NUM_TOUCH; i++) {

    html += "<h3>Touch Pin " + String(touchPins[i]) + "</h3>";

    html += "<div>";
    html += "Aktueller Wert: ";
    html += "<span id='touchVal" + String(i) + "' style='font-weight:bold;'>0</span>";
    html += "</div><br>";

    html += "Empfindlichkeit:<br>";

    html += "<div class='sliderRow'>";
    html += "<span>wenig</span>";
    html += "<input type='range' name='t" + String(i) + "' min='0' max='80' value='" + String(thresholds[i]) + "' oninput='this.nextElementSibling.value=this.value'>";
    html += "<output>" + String(thresholds[i]) + "</output>";
    html += "<span>sehr empfindlich</span>";
    html += "</div><br>";

    html += "Taste:";
    html += "<input type='text' maxlength='1' name='k" + String(i) + "' value='" + String(keysToSend[i]) + "'><br>";

    html += "<label>";
    html += "<input type='checkbox' name='cs" + String(i) + "'";
    if(useCmdShift[i]) html += " checked";
    html += "> Cmd+Shift aktivieren";
    html += "</label><br><br>";
  }

  return html;
}



String getTouchValuesJSON() {

  String json = "{";

  for (int i = 0; i < NUM_TOUCH; i++) {

    int value = touchRead(touchPins[i]);

    json += "\"t" + String(i) + "\":" + String(value);
    json += ",\"thr" + String(i) + "\":" + String(thresholds[i]);

    if (i < NUM_TOUCH - 1) json += ",";
  }

  json += "}";

  return json;
}



String loadHtml() {

  File file = LittleFS.open("/index.html","r");

  if(!file) {
    return "HTML file not found";
  }

  String html = file.readString();
  file.close();

  String deviceName = getShortDeviceName();

  html.replace("%MAC%", WiFi.macAddress());
  html.replace("%DEVICENAME%", deviceName);
  html.replace("%SSID%", deviceName);
  html.replace("%IP%", WiFi.softAPIP().toString());
  html.replace("%BUILD%", String(FIRMWARE_DATE) + " " + String(FIRMWARE_TIME));
  html.replace("%CORES%", String(ESP.getChipCores()));
  html.replace("%CPUFREQ%", String(ESP.getCpuFreqMHz()));

  html.replace("%TOUCH_SETTINGS%", generateTouchHtml());

  return html;
}



void handleRoot() {
  server.send(200, "text/html", loadHtml());
}



void handleTouchValues() {
  server.send(200, "application/json", getTouchValuesJSON());
}



void handleSet() {

  preferences.begin("mySettings", false);

  for (int i = 0; i < NUM_TOUCH; i++) {

    String tName = "t" + String(i);
    String kName = "k" + String(i);
    String csName = "cs" + String(i);

    if (server.hasArg(tName)) {
      thresholds[i] = server.arg(tName).toInt();
      preferences.putInt(("thr" + String(i)).c_str(), thresholds[i]);
    }

    if (server.hasArg(kName)) {
      String keyStr = server.arg(kName);
      if (keyStr.length() > 0) {
        keysToSend[i] = keyStr.charAt(0);
        preferences.putChar(("key" + String(i)).c_str(), keysToSend[i]);
      }
    }

    useCmdShift[i] = server.hasArg(csName);
    preferences.putBool(("cs" + String(i)).c_str(), useCmdShift[i]);
  }

  preferences.end();

  server.sendHeader("Location", "/");
  server.send(303);
}



void handleReset() {

  preferences.begin("mySettings", false);
  preferences.clear();
  preferences.end();

  server.send(200,"text/html","Settings cleared. Rebooting...");
  delay(1000);
  ESP.restart();
}



void setup() {

  Serial.begin(115200);

  LittleFS.begin();

  preferences.begin("mySettings", true);

  for (int i = 0; i < NUM_TOUCH; i++) {
    thresholds[i] = preferences.getInt(("thr" + String(i)).c_str(), thresholds[i]);
    keysToSend[i] = preferences.getChar(("key" + String(i)).c_str(), keysToSend[i]);
    useCmdShift[i] = preferences.getBool(("cs" + String(i)).c_str(), useCmdShift[i]);
  }

  preferences.end();



  Serial.println("=== Loaded Touch Settings ===");

  for (int i = 0; i < NUM_TOUCH; i++) {

    Serial.printf(
      "Pin %d: Threshold=%d Key=%c CmdShift=%s\n",
      touchPins[i],
      thresholds[i],
      keysToSend[i],
      useCmdShift[i] ? "ON":"OFF"
    );

  }

  Serial.println("============================");



  String deviceName = getShortDeviceName();

  static BleKeyboard bleKeyboard(deviceName.c_str(),"CreativeCoding@HFU",100);
  bleKeyboardRef = &bleKeyboard;
  bleKeyboardRef->begin();



  WiFi.softAP(deviceName.c_str());



  server.on("/", handleRoot);
  server.on("/set", handleSet);
  server.on("/reset", handleReset);
  server.on("/touch", handleTouchValues);

  server.begin();



  dnsServer.start(DNS_PORT, "*", WiFi.softAPIP());

  server.onNotFound([]() {
    server.sendHeader("Location", "/", true);
    server.send(302, "text/plain", "");
  });

  server.on("/generate_204", handleRoot);
  server.on("/hotspot-detect.html", handleRoot);
}



void loop() {

  server.handleClient();
  dnsServer.processNextRequest();

  if (!bleKeyboardRef->isConnected()) {
    delay(100);
    return;
  }

  for (int i = 0; i < NUM_TOUCH; i++) {

    int value = touchRead(touchPins[i]);

    if (value < thresholds[i] && !touched[i]) {

      Serial.println("Touched pin " + String(touchPins[i]));

      if (useCmdShift[i]) {

        bleKeyboardRef->press(KEY_LEFT_GUI);
        bleKeyboardRef->press(KEY_LEFT_SHIFT);
        bleKeyboardRef->print(String(keysToSend[i]));
        bleKeyboardRef->releaseAll();

      } else {

        bleKeyboardRef->print(String(keysToSend[i]));

      }

      touched[i] = true;
    }

    if (value >= thresholds[i]) touched[i] = false;
  }

  delay(100);
}