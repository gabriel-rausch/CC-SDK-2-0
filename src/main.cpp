#include <Arduino.h>
#include <BleKeyboard.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <DNSServer.h>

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

// MAC-basierter Device-Name
String getShortDeviceName() {
  String mac = WiFi.macAddress();
  Serial.println("MAC-Address: " + mac);
  mac.replace(":", "");
  return "CC-Bot-" + mac.substring(mac.length() - 6);
}

// HTML Config-WebApp
String getHtmlPage() {
  String deviceName = getShortDeviceName();
  String html = "<!DOCTYPE html><html><head><title>ESP Settings</title><meta charset='UTF-8'></head>";
  html += "<body style='background: #272727;color: #dadada;font-family: Arial, Helvetica, sans-serif;'>";
  html += "<h1>CC-Bot Settings</h1>";

  html += "<form action=\"/set\" method=\"get\">";

  for (int i = 0; i < NUM_TOUCH; i++) {
    html += "<h3>Touch Pin " + String(touchPins[i]) + "</h3>";

    html += "Empfindlichkeit:<br>";
    html += "<div style='display:flex; align-items:center; gap:10px; width:300px'>";
    html += "<span>wenig</span>";
    html += "<input type='range' style='flex:1' name='t" + String(i) + "' min='0' max='80' value='" + String(thresholds[i]) + "' oninput='this.nextElementSibling.value = this.value'>";
    html += "<output>" + String(thresholds[i]) + "</output>";
    html += "<span>sehr empfindlich</span>";
    html += "</div><br>";

    html += "Taste:";
    html += "<input type=\"text\" maxlength=\"1\" name=\"k" + String(i) + "\" value=\"" + String(keysToSend[i]) + "\"><br>";

    html += "<label>";
    html += "<input type='checkbox' name='cs" + String(i) + "'";
    if (useCmdShift[i]) html += " checked";
    html += "> Cmd+Shift aktivieren";
    html += "</label><br><br>";
  }

  html += "<input type=\"submit\" value=\"Speichern\">";
  html += "<br><hr>";
  html += "<br><a href=\"/reset\">Reset to Defaults</a>";
  html += "</form></body></html>";

  html += "<pre>\n";
  html += " /\\_/\\  \n";
  html += "( o.o ) ESP says hi 😺\n";
  html += " > ^ <\n";
  html += "</pre>\n";
  html += "<div style='background:#333;padding:10px;margin-bottom:20px;border-radius:5px;'>";
  html += "<b>MAC-Adresse:</b> " + WiFi.macAddress() + "<br>";
  html += "<b>Bluetooth-Gerätename:</b> " + deviceName + "<br>";
  html += "<b>WiFi-Netzwerk:</b> " + deviceName + "<br>";
  html += "<b>IP:</b> " + WiFi.softAPIP().toString() + "<br>";
  html += "<b>Firmware: CC-SDK 2.0</b> ";
  html += "<b>Firmware Build:</b> " + String(FIRMWARE_DATE) + " " + String(FIRMWARE_TIME) + "<br>";
  html += "<b>Chip Model:</b> ESP32<br>";
  html += "<b>Cores:</b> " + String(ESP.getChipCores()) + "<br>";
  html += "<b>CPU Frequency:</b> " + String(ESP.getCpuFreqMHz()) + " MHz<br>";
  html += "</div>";
  html += "<br><hr>";

  return html;
}

void handleRoot() {
  server.send(200, "text/html", getHtmlPage());
}

// Settings speichern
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

// reset settings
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
  delay(1000);

  preferences.begin("mySettings", true);
  for (int i = 0; i < NUM_TOUCH; i++) {
    thresholds[i] = preferences.getInt(("thr" + String(i)).c_str(), thresholds[i]);
    keysToSend[i] = preferences.getChar(("key" + String(i)).c_str(), keysToSend[i]);
    useCmdShift[i] = preferences.getBool(("cs" + String(i)).c_str(), useCmdShift[i]);
  }
  preferences.end();

  // Ausgabe der geladenen Werte
  Serial.println("=== Loaded Touch Settings ===");
  for (int i = 0; i < NUM_TOUCH; i++) {
    Serial.printf("Pin %d: Threshold = %d, Key = %c, Cmd+Shift = %s\n",
                  touchPins[i], thresholds[i], keysToSend[i], useCmdShift[i] ? "ON":"OFF");
  }
  Serial.println("============================");

  String deviceName = getShortDeviceName();

  static BleKeyboard bleKeyboard(deviceName.c_str(), "CreativeCoding@HFU", 100);
  bleKeyboardRef = &bleKeyboard;
  bleKeyboardRef->begin();

  WiFi.softAP(deviceName.c_str());

  server.on("/", handleRoot);
  server.on("/set", handleSet);
  server.on("/reset", handleReset);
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
        bleKeyboardRef->press(KEY_LEFT_GUI);    // Cmd
        bleKeyboardRef->press(KEY_LEFT_SHIFT);  // Shift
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