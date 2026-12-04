#include <Arduino.h>
#include <LittleFS.h>
#if defined(ESP32)
  #include <esp_mac.h>
#endif
//the WiFi and web server headers are included by the library header (core dependent)
#include "Captive_Portal_WiFi_connector.h"

CPWiFiConfigure::CPWiFiConfigure(int _buttonPin, int _ledPin)
  : CPWiFiConfigure(_buttonPin, _ledPin, false) {
  //no Serial, internet=false
}

CPWiFiConfigure::CPWiFiConfigure(int _buttonPin, int _ledPin, Stream& port)
  : CPWiFiConfigure(_buttonPin, _ledPin, port, false) {
  //port=Serial, internet=false
}

CPWiFiConfigure::CPWiFiConfigure(int _buttonPin, int _ledPin, bool _internet)
  : internet(_internet), server(80)
#if !defined(CPWIFI_AT)
  , dnsServer()
#endif
  , CPSerial(Serial) {
  ENSerial = false; //no Serial output
  initPins(_buttonPin, _ledPin);
}

CPWiFiConfigure::CPWiFiConfigure(int _buttonPin, int _ledPin, Stream& port, bool _internet)
  : internet(_internet), server(80)
#if !defined(CPWIFI_AT)
  , dnsServer()
#endif
  , CPSerial(port) {
  ENSerial = true;
  initPins(_buttonPin, _ledPin);
}

#if defined(CPWIFI_AT)
//AT mode: an ESP8266 over AT commands (a board without WiFi); atSerial is the
//serial connected to the module, port the debug Serial. begin() initializes the
//driver (and forces the proper module mode) when it is not initialized yet.
CPWiFiConfigure::CPWiFiConfigure(int _buttonPin, int _ledPin, Stream& atSerial, Stream& port, bool _internet)
  : internet(_internet), server(80), CPSerial(port) {
  this->atSerial = &atSerial;
  ENSerial = true;
  initPins(_buttonPin, _ledPin);
}
#endif

//decode the pin numbers: a negative number means the opposite pull
//(led: pullup, button: pulldown)
void CPWiFiConfigure::initPins(int _buttonPin, int _ledPin) {
  if (_ledPin < 0) {
    ledPin = -_ledPin;
    ledPullup = true;
  } else {
    ledPin = _ledPin;
    ledPullup = false;
  }
  if (_buttonPin < 0) {
    buttonPin = -_buttonPin;
    buttonPulldown = true;
  } else {
    buttonPin = _buttonPin;
    buttonPulldown = false;
  }
}

void CPWiFiConfigure::Serialprintln(String str){
  if(ENSerial){
    CPSerial.println(str);
  }
}

void CPWiFiConfigure::Serialprint(String str){
  if(ENSerial){
    CPSerial.print(str);
  }
}

//read one line (may be empty) from an already-opened file, stripping trailing \r
static String readFileLine(File& file) {
  String s = "";
  if (file.available()) {
    s = file.readStringUntil('\n');
  }
  s.replace("\r", "");
  return s;
}

//read one line from an already-opened file and parse it into an IPAddress (0.0.0.0 when empty or invalid)
static IPAddress readFileLineIP(File& file) {
  IPAddress ip(0, 0, 0, 0);
  ip.fromString(readFileLine(file).c_str());
  return ip;
}

//escape a string for safe use inside an HTML attribute
static void htmlEscape(const String& in, char* out, int outSize) {
  int n = 0;
  out[0] = '\0';
  for (int i = 0; i < in.length() && n + 6 < outSize; i++) {
    char c = in[i];
    if (c == '&') {
      strcpy(out + n, "&amp;"); n += 5;
    } else if (c == '<') {
      strcpy(out + n, "&lt;"); n += 4;
    } else if (c == '>') {
      strcpy(out + n, "&gt;"); n += 4;
    } else if (c == '"') {
      strcpy(out + n, "&quot;"); n += 6;
    } else {
      out[n++] = c;
    }
    out[n] = '\0';
  }
}

//true when both addresses are inside the subnet defined by mask
static bool sameSubnet(const IPAddress& a, const IPAddress& b, const IPAddress& mask) {
  for (int i = 0; i < 4; i++) {
    if ((a[i] & mask[i]) != (b[i] & mask[i])) {
      return false;
    }
  }
  return true;
}

//true when ip is the broadcast address of the subnet defined by mask
static bool isBroadcast(const IPAddress& ip, const IPAddress& mask) {
  for (int i = 0; i < 4; i++) {
    uint8_t hostbits = ~mask[i];
    if ((ip[i] & hostbits) != hostbits) {
      return false;
    }
  }
  return true;
}

bool CPWiFiConfigure::begin() {
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, ledPullup^LOW);
  pinMode(buttonPin, INPUT_PULLUP);
  if (!LittleFS.begin()) {
    Serialprintln("[CPWiFiConfigure] SPIFFS failed, or not present");
    return false;
  }
#if defined(CPWIFI_AT)
  //AT mode: when the caller did not initialize the driver yet (WiFi.init()), force a
  //clean, known module mode and initialize the driver (AT+RST). The module persists
  //its own WiFi mode and AP config across resets (AT+CWMODE= is persistent in the
  //official AT firmware), and the driver's joinAP() keeps the SoftAP on; a module
  //left in AP mode (for example a factory AP) would keep advertising after the board
  //connected to the WiFi. The CWMODE forcing must happen before the driver init, so
  //the module boots with this mode and the driver reads it fresh:
  //  no saved settings (AP phase) -> AT+CWMODE=2 (AP only)
  //  saved settings (STA phase)   -> AT+CWMODE=1 (STA only, AP off)
  //isInitialized(): pure state query (no UART access) - safe before init.
  //Do NOT use staStatus() here: it calls maintain()->readRX(), which
  //dereferences the (still null) serial port and crashes the board
  if (atSerial && !EspAtDrv.isInitialized()) {
    bool haveSettings = LittleFS.exists(wifi_config);
    Serialprintln(haveSettings ? "forcing module to STA-only mode: AT+CWMODE=1"
                               : "forcing module to AP-only mode: AT+CWMODE=2");
    atSerial->println(haveSettings ? "AT+CWMODE=1" : "AT+CWMODE=2");
    delay(700);
    while (atSerial->available()) atSerial->read(); //drain the module's answer (OK/ERROR)
    if (!WiFi.init(*atSerial)) {
      Serialprintln("[CPWiFiConfigure] AT driver init failed (ESP8266 not responding) - check the wiring and baud rate");
      LittleFS.end();
      return false;
    }
  }
#endif
  if (LittleFS.exists(wifi_config)) {
    softAP = false;
    Serialprintln("[CPWiFiConfigure] Config exist");
    File file = LittleFS.open(wifi_config, "r");
    if (file) {
      staSSID = readFileLine(file);      //SSID
      staPassword = readFileLine(file);  //password
      staHostname = readFileLine(file);  //hostname (may be empty)
      staIPMode = readFileLine(file);    //"dhcp" or "static"
      staIP = readFileLineIP(file);      //IP address (0.0.0.0 when dhcp)
      staSubnet = readFileLineIP(file);  //subnet mask (0.0.0.0 when dhcp)
      staGateway = readFileLineIP(file); //default gateway (0.0.0.0 when dhcp)
      staDNS = readFileLineIP(file);     //DNS server (0.0.0.0 when not set)
      file.close();
    }
    if (staIPMode != "static") {
      staIPMode = "dhcp";
      staIP = IPAddress(0, 0, 0, 0);
      staSubnet = IPAddress(0, 0, 0, 0);
      staGateway = IPAddress(0, 0, 0, 0);
    }
    if (internet && staIPMode == "static" && staDNS == IPAddress(0, 0, 0, 0)) {
      staDNS = IPAddress(8, 8, 8, 8); //default DNS when static IP is set without DNS (internet mode only)
    }
    LittleFS.end();
    return true;
  } else {
    softAP = true;
    Serialprintln("[CPWiFiConfigure] start AP");
    // Get MAC address for WiFi station.
    // On ESP32 the WiFi driver is not started yet, so read the factory MAC straight
    // from eFuse (WiFi.macAddress() would return all zeros at this point).
    uint8_t baseMac[6] = { 0 };
#if defined(ESP32)
    esp_efuse_mac_get_default(baseMac);
#else
    WiFi.macAddress(baseMac);
#endif
    sprintf(baseMacChar, "%02X:%02X:%02X:%02X:%02X:%02X", baseMac[0], baseMac[1], baseMac[2], baseMac[3], baseMac[4], baseMac[5]);
    //softSSID member: boardName(24) + "-XXXXXX" + NUL
    sprintf(softSSID, "%s-%02X%02X%02X", boardName, baseMac[3], baseMac[4], baseMac[5]);

    Serialprint("[CPWiFiConfigure] MAC: ");
    Serialprintln(baseMacChar);
    Serialprint("[CPWiFiConfigure] SSID: ");
    Serialprintln(softSSID);

    WiFi.softAP(softSSID);
    Serialprint("[CPWiFiConfigure] AP IP address: ");
    Serialprintln(WiFi.softAPIP().toString());
#if !defined(CPWIFI_AT)
    IPAddress IP = WiFi.softAPIP();

    //the settings page routes are registered by handleSetting() (first call, default URL "/setting.html")

    dnsServer.start(53, "*", IP); //the DNS captive portal (not available on a board without WiFi)
#else
    //captive portal DNS: the client's DNS query is addressed to the module's AP IP, so
    //bind UDP port 53 on the module and answer every A query with that IP (handleDns());
    //the client's captive portal check then reaches the settings page
    bool dnsUp = dnsUdp.begin(53);
    if (!dnsUp && atSerial) {
      //older AT firmware needs UDP enabled explicitly
      Serialprintln("AT+UDP=1");
      atSerial->println("AT+UDP=1");
      delay(300);
      while (atSerial->available()) atSerial->read();
      dnsUp = dnsUdp.begin(53);
    }
    Serialprint("[CPWiFiConfigure] captive portal DNS: ");
    if (dnsUp) {
      Serialprintln("UDP 53 on " + WiFi.softAPIP().toString());
    } else {
      Serialprintln("not started (open the portal by IP: http://" + WiFi.softAPIP().toString() + "/setting.html)");
    }
#endif
    int count = 0;
    unsigned long graceUntil = 0; //the AP stays up for a while after a submission
    while (softAP || millis() < graceUntil) {
#if defined(CPWIFI_AT)
      handleDns(); //answer the captive portal DNS queries (non-blocking)
#endif
      //serves the settings page (the web server is started here on the first call);
      //returns true once after a successful submission
      if (handleSetting() && graceUntil == 0) {
        //keep the AP (web server + DNS) up for a short while so the browser and the
        //OS captive check can finish before the AP goes away; the submit page says
        //the board tries to connect to the WiFi after 10 seconds
        graceUntil = millis() + 10000;
        Serialprintln("[CPWiFiConfigure] settings submitted; closing the AP in 10s");
      }
      count++;
      if (count > blinkTime) {
        if (!ledStatus) {
          ledStatus = true;
          digitalWrite(ledPin, ledPullup^HIGH);
        } else {
          digitalWrite(ledPin, ledPullup^LOW);
          ledStatus = false;
        }
        count = 0;
      }
      delay(1);
    }
    settingChanged = false; //consumed by the blocking loop above
    settingReady = false; //the routes were registered on the library's server; the next
                          //handleSetting() re-registers them (it may use the application's server)
    LittleFS.end();
#if !defined(CPWIFI_AT)
    dnsServer.stop();
#else
    dnsUdp.stop();
#endif
    server.stop(); //handleSetting() in loop() starts the web server again when needed
    serverStarted = false;
#if defined(CPWIFI_AT)
    WiFi.softAPdisconnect();
#else
    WiFi.softAPdisconnect(true);
#endif

    return true;
  }
}

void CPWiFiConfigure::createHTML() {
  //pre-fill the form with the last submitted values
  //on first boot (no submission yet) the hostname defaults to the AP SSID (the DNS field stays empty)
  String hostVal = staHostname;
  if (!hasSubmitted && hostVal.length() == 0) {
    char hostDef[21]; //the hostname field is limited to 20 characters
    snprintf(hostDef, 21, "%s", softSSID);
    hostVal = hostDef;
  }
  char vSSID[80], vHost[48], vDNS[48], vIP[48], vSub[48], vGW[48];
  htmlEscape(staSSID, vSSID, sizeof(vSSID));
  htmlEscape(hostVal, vHost, sizeof(vHost));
  htmlEscape(formDNS, vDNS, sizeof(vDNS));
  htmlEscape(formIP, vIP, sizeof(vIP));
  htmlEscape(formSubnet, vSub, sizeof(vSub));
  htmlEscape(formGateway, vGW, sizeof(vGW));
  const char* dhcpChecked = (staIPMode != "static") ? " checked" : "";
  const char* staticChecked = (staIPMode == "static") ? " checked" : "";
  char errorLine[600];
  if (formErrors[0] != '\0') {
    snprintf(errorLine, 600, "<p style=\"color:red\">%s</p>", formErrors);
  } else {
    errorLine[0] = '\0';
  }
  if (internet) {
    //internet mode: the form has DNS and subnet mask fields
    snprintf(rootHTLM, 2048, "<!DOCTYPE html><html><head><title>%s</title>\
  <meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\"></head><body>\
  <h2>%s</h2>\
  <p>MACaddress<br>%s</p>\
  %s\
  <form action=\"/submit\" method=\"POST\">\
  SSID<br>\
  <input type=\"text\" name=\"SSID\" value=\"%s\" required><br>\
  Password<br>\
  <input type=\"text\" name=\"Password\" required><br>\
  Hostname<br>\
  <input type=\"text\" name=\"Hostname\" value=\"%s\" maxlength=\"20\"><br>\
  IP mode<br>\
  <input type=\"radio\" name=\"IPMode\" value=\"dhcp\"%s> DHCP/DNS only (auto)<br>\
  <input type=\"radio\" name=\"IPMode\" value=\"static\"%s> Manual (static IP)<br>\
  DNS<br>\
  <input type=\"text\" name=\"DNS\" value=\"%s\"><br>\
  IP address<br>\
  <input type=\"text\" name=\"IP\" value=\"%s\"><br>\
  Subnet mask<br>\
  <input type=\"text\" name=\"Subnet\" value=\"%s\"><br>\
  Default gateway<br>\
  <input type=\"text\" name=\"Gateway\" value=\"%s\"><br>\
  <input type=\"submit\" value=\"Connect\">\
  </form></body></html>",
             htmlTitle, htmlTitle, baseMacChar, errorLine, vSSID, vHost, dhcpChecked, staticChecked, vDNS, vIP, vSub, vGW);
  } else {
    //local mode: the DNS and default gateway fields are hidden (the subnet mask field is still shown)
    snprintf(rootHTLM, 2048, "<!DOCTYPE html><html><head><title>%s</title>\
  <meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\"></head><body>\
  <h2>%s</h2>\
  <p>MACaddress<br>%s</p>\
  %s\
  <form action=\"/submit\" method=\"POST\">\
  SSID<br>\
  <input type=\"text\" name=\"SSID\" value=\"%s\" required><br>\
  Password<br>\
  <input type=\"text\" name=\"Password\" required><br>\
  Hostname<br>\
  <input type=\"text\" name=\"Hostname\" value=\"%s\" maxlength=\"20\"><br>\
  IP mode<br>\
  <input type=\"radio\" name=\"IPMode\" value=\"dhcp\"%s> DHCP/DNS only (auto)<br>\
  <input type=\"radio\" name=\"IPMode\" value=\"static\"%s> Manual (static IP)<br>\
  IP address<br>\
  <input type=\"text\" name=\"IP\" value=\"%s\"><br>\
  Subnet mask<br>\
  <input type=\"text\" name=\"Subnet\" value=\"%s\"><br>\
  <input type=\"submit\" value=\"Connect\">\
  </form></body></html>",
             htmlTitle, htmlTitle, baseMacChar, errorLine, vSSID, vHost, dhcpChecked, staticChecked, vIP, vSub);
  }
  if (softAP) {
  snprintf(submitHTML, 1000, "<!DOCTYPE html><html><head><title>%s</title>\
<meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\"></head><body>\
<h2>%s</h2>\
<p>MACaddress<br>%s</p>\
<p>Attempts to connect to WiFi after 10 seconds.</p>\
<p>When LED blinks at 1 second intervals, %s is trying to connect to WiFi.<br>\
If it continues for a long time, press and hold the reset button for more than %d seconds and setting WiFi again.</p>\
</body></html>",  
           htmlTitle, htmlTitle, baseMacChar, boardName, pressTime / 100);  
  } else {
snprintf(submitHTML, 1000, "<!DOCTYPE html><html><head><title>%s</title>\
<meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\"></head><body>\
<h2>%s</h2>\
<p>MACaddress<br>%s</p>\
<p>Settings saved. Reboot the board to apply the new settings.</p>\
</body></html>",  
           htmlTitle, htmlTitle, baseMacChar);  
  }
}

String CPWiFiConfigure::readSSID() {
  return staSSID;
}

String CPWiFiConfigure::readPASS() {
  return staPassword;
}

bool CPWiFiConfigure::readButton() {
  if (buttonPulldown^!digitalRead(buttonPin)) {
    int count = 0;
    digitalWrite(ledPin, ledPullup^LOW);
    ledStatus = false;
    while (buttonPulldown^!digitalRead(buttonPin)) {
      delay(10);
      count++;
      if (count > pressTime) {
        ledStatus = true;
        digitalWrite(ledPin, ledPullup^HIGH);
        Serialprintln("[CPWiFiConfigure] Erase wifi_config");
        LittleFS.begin();
        LittleFS.remove(wifi_config);
        LittleFS.end();
        while (buttonPulldown^!digitalRead(buttonPin)) {
          delay(10);
        }
        return true;
      }
    }
  }
  return false;
}

//handle the settings page; call it from loop() (the AP phase of begin() also calls it).
//pageUrl is used on the first call (default "/setting.html").
//returns true when new values were submitted, like readButton() returns true when the button is pressed.
bool CPWiFiConfigure::handleSetting(const char* pageUrl) {
  return handleSetting(&server, pageUrl); //the library's own server
}

//the same, but with the application's own web server (see the header for the contract)
bool CPWiFiConfigure::handleSetting(CPWebServer* srv, const char* pageUrl) {
  bool internal = (srv == &server); //true: the library's own server (AP phase, legacy use)
  if (!settingReady) {
    if (settingPage.length() == 0) {
      settingPage = (pageUrl && pageUrl[0] != '\0') ? pageUrl : "/setting.html";
    }
    srv->on(settingPage.c_str(), HTTP_GET, [this, srv]() {
      this->createHTML(); //re-render the form with the last submitted values (pre-fill after an error)
      srv->send(200, "text/html", this->rootHTLM);
    });
    srv->on("/submit", HTTP_POST, [this, srv]() {
      this->handleSubmit(srv);
    });
    settingReady = true;
  }
  //the onNotFound slot is single (last call wins): set it per mode on every call.
  //AP mode: the captive portal redirect must stay active.
  //STA mode, library's server: reset to the core's built-in 404 (the AP redirect must not survive).
  //STA mode, the application's server: never touched, the application can register its own 404.
  if (softAP) {
    srv->onNotFound([this, srv]() {
      srv->sendHeader("Location", this->settingPage, true);
      srv->send(302, "text/plain", "");
      srv->client().stop();
    });
  } else if (internal) {
    srv->onNotFound(CPWebServer::THandlerFunction()); //empty handler = the core's built-in 404
  }
  if (internal && !serverStarted) {
    server.begin();
    serverStarted = true;
  }
  srv->handleClient();
  if (softAP) {
#if !defined(CPWIFI_AT)
    dnsServer.processNextRequest();
#endif
  }
  bool changed = settingChanged;
  settingChanged = false;
  return changed;
}

void CPWiFiConfigure::handleSubmit(CPWebServer* srv) {
      if (srv->hasArg("SSID") && srv->hasArg("Password")) {
        String staSSID = srv->arg("SSID");
        String staPassword = srv->arg("Password");
        String staHostname = srv->hasArg("Hostname") ? srv->arg("Hostname") : "";
        String staIPMode = srv->hasArg("IPMode") ? srv->arg("IPMode") : "dhcp";
        String staIP = srv->hasArg("IP") ? srv->arg("IP") : "";
        String staSubnet = srv->hasArg("Subnet") ? srv->arg("Subnet") : "";
        String staGateway = srv->hasArg("Gateway") ? srv->arg("Gateway") : "";
        String staDNS = srv->hasArg("DNS") ? srv->arg("DNS") : "";
        if (staIPMode != "static") {
          staIPMode = "dhcp";
          staIP = "";
          staSubnet = "";
          staGateway = "";
        }
        if (staIPMode == "static") {
          if (!internet) {
            staGateway = "";
            staDNS = "";
          } else if (staDNS.length() == 0) {
            staDNS = "8.8.8.8"; //default DNS when static IP is set without DNS
          }
        }
        // validate the submitted values and collect the problems
        const char* errors[8] = { 0 };
        int nerrors = 0;
        auto appendError = [&](const char* msg) {
          if (nerrors < 8) {
            errors[nerrors++] = msg;
          }
        };
        if (staSSID.length() > 32) {
          appendError("SSID is too long (max 32 characters).");
        }
        if (staPassword.length() > 63) {
          appendError("Password is too long (max 63 characters).");
        }
        if (staHostname.length() > 20) {
          appendError("Hostname is too long (max 20 characters).");
        }
        IPAddress ip, subnet, gateway;
        if (staIPMode == "static") {
          if (!ip.fromString(staIP.c_str()) || ip == IPAddress(0, 0, 0, 0)) {
            appendError("Invalid IP address.");
          }
          if (!subnet.fromString(staSubnet.c_str()) || subnet == IPAddress(0, 0, 0, 0)) {
            appendError("Invalid subnet mask.");
          }
          if (internet) {
            if (!gateway.fromString(staGateway.c_str()) || gateway == IPAddress(0, 0, 0, 0)) {
              appendError("Invalid default gateway.");
            }
          }
          if (ip != IPAddress(0, 0, 0, 0) && subnet != IPAddress(0, 0, 0, 0)) {
            if (internet && gateway != IPAddress(0, 0, 0, 0) && !sameSubnet(ip, gateway, subnet)) {
              appendError("Default gateway is not in the same subnet as the IP address.");
            }
            if (isBroadcast(ip, subnet)) {
              appendError("IP address is the broadcast address of the subnet.");
            }
          }
        }
        if (staDNS.length() > 0) {
          IPAddress dns;
          if (!dns.fromString(staDNS.c_str()) || dns == IPAddress(0, 0, 0, 0)) {
            appendError("Invalid DNS server address.");
          }
        }
        if (nerrors > 0) {
          // keep the submitted values so the form is re-shown pre-filled
          this->staSSID = staSSID;
          this->staHostname = staHostname;
          this->staIPMode = staIPMode;
          this->formIP = staIP;
          this->formSubnet = staSubnet;
          this->formGateway = staGateway;
          this->formDNS = staDNS;
          hasSubmitted = true; //the pre-fill now follows the submitted values, not the defaults
          // join the error messages; they are shown in red under the MAC address
          int elen = 0;
          for (int i = 0; i < nerrors; i++) {
            if (i > 0) {
              elen += snprintf(formErrors + elen, 512 - elen, "<br>");
            }
            elen += snprintf(formErrors + elen, 512 - elen, "%s", errors[i]);
          }
          createHTML(); //re-render the form, errors shown in red under the MAC address
          srv->send(200, "text/html", this->rootHTLM);
        } else {
          formErrors[0] = '\0';
          srv->send(200, "text/html", this->submitHTML);
          LittleFS.begin();
          File file = LittleFS.open(wifi_config, "w");
          file.println(staSSID);      //SSID
          file.println(staPassword);  //password
          file.println(staHostname);  //hostname (may be empty)
          file.println(staIPMode);    //"dhcp" or "static"
          file.println(staIP);        //IP address (empty when dhcp)
          file.println(staSubnet);    //subnet mask (empty when dhcp)
          file.println(staGateway);   //default gateway (empty when dhcp)
          file.println(staDNS);       //DNS server (may be empty)
          file.close();
          LittleFS.end();
          this->staSSID = staSSID;
          this->staPassword = staPassword;
          this->staHostname = staHostname;
          this->staIPMode = staIPMode;
          if (staIPMode == "static") {
            this->staIP.fromString(staIP.c_str());
            this->staSubnet.fromString(staSubnet.c_str());
            this->staGateway.fromString(staGateway.c_str());
          } else {
            this->staIP = IPAddress(0, 0, 0, 0);
            this->staSubnet = IPAddress(0, 0, 0, 0);
            this->staGateway = IPAddress(0, 0, 0, 0);
          }
          if (staDNS.length() > 0) {
            this->staDNS.fromString(staDNS.c_str());
          } else {
            this->staDNS = IPAddress(0, 0, 0, 0);
          }
          this->formIP = staIP;
          this->formSubnet = staSubnet;
          this->formGateway = staGateway;
          this->formDNS = staDNS;
          this->softAP = false;
          this->settingChanged = true; //reported by the next handleSetting() call
        }
      } else {
        srv->send(200, "text/html", this->rootHTLM);
      }
}

#if defined(CPWIFI_AT)
//Captive portal DNS for a board without WiFi (UDP 53 on the SoftAP):
//every A query is answered with the AP IP, so the client's captive portal check
//(e.g. http://example.com) resolves to the settings page. Non-A queries get a
//NOERROR answer without records.
void CPWiFiConfigure::handleDns() {
  if (dnsUdp.parsePacket() <= 0) {
    return; //no query waiting
  }
  int len = dnsUdp.available();
  if (len <= 0 || len > 128) {
    return; //unexpected query size
  }
  uint8_t q[128];
  dnsUdp.read(q, len);
  uint16_t flags = (uint16_t(q[2]) << 8) | q[3];
  uint16_t qdcount = (uint16_t(q[4]) << 8) | q[5];
  if (qdcount == 0) {
    return;
  }
  //walk the question name (from offset 12) to find the QTYPE
  int off = 12;
  while (off < 120) {
    if (q[off] == 0) { off++; break; }
    if (q[off] & 0xC0) { off += 2; break; }
    off += q[off] + 1;
  }
  if (off + 4 > int(sizeof(q))) {
    return; //malformed or truncated question
  }
  uint16_t qtype = (uint16_t(q[off]) << 8) | q[off + 1];
  int qLen = off + 4 - 12;
  if (qLen > 60) {
    return; //name too long to echo back
  }
  uint8_t r[128];
  r[0] = q[0]; r[1] = q[1]; //ID (copy)
  r[2] = uint8_t((flags | 0x8000) >> 8); r[3] = uint8_t(flags | 0x8000); //QR=1 (RD copied)
  bool answer = (qtype == 1); //A records only
  r[4] = 0; r[5] = 1;  //QDCOUNT
  r[6] = uint8_t(answer); r[7] = 0;  //ANCOUNT
  r[8] = 0; r[9] = 0;   //NSCOUNT
  r[10] = 0; r[11] = 0; //ARCOUNT
  memcpy(&r[12], &q[12], qLen); //question (copy)
  int p = 12 + qLen;
  if (answer) {
    IPAddress apIP = WiFi.softAPIP();
    r[p++] = 0xC0; r[p++] = 0x0C; //name = pointer to the question name
    r[p++] = 0; r[p++] = 1;       //type A
    r[p++] = 0; r[p++] = 1;       //class IN
    r[p++] = 0; r[p++] = 0; r[p++] = 0; r[p++] = 60; //TTL 60s
    r[p++] = 0; r[p++] = 4;       //RDLENGTH
    r[p++] = apIP[0]; r[p++] = apIP[1]; r[p++] = apIP[2]; r[p++] = apIP[3];
  }
  //the sender of the query (AT+CIPSTATUS for this UDP link)
  IPAddress remoteIP = dnsUdp.remoteIP();
  uint16_t remotePort = dnsUdp.remotePort();
  dnsUdp.beginPacket(remoteIP, remotePort);
  dnsUdp.write(r, p);
  dnsUdp.endPacket();
}
#endif
