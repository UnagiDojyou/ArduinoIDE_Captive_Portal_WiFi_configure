//Raspberry Pi Pico (no WiFi) + ESP8266 over UART0 (GPIO0/1) as the WiFi radio
//Before running:
//Select Tools->Flash Size->(some size with a FS/filesystem)
//The ESP8266 needs the AT firmware (115200 baud)
//Wiring: the arduino-pico core Serial1 is HW UART0 with TX=GPIO0 and RX=GPIO1 (default), so:
//Pico GPIO0 (UART0 TX) -> ESP8266 RXD, Pico GPIO1 (UART0 RX) <- ESP8266 TXD, 3V3, GND
//(the RP2040+ESP8285 board is wired this way internally)
//The WiFiEspAT and WiFiWebServer libraries are required

//Connect a momentary button between BOOT_SW (GPIO12) and GND; hold it for 5 seconds to
//erase the saved WiFi settings and return to AP mode (works in STA mode and during the
//connection wait). The board's BOOTSEL button is for bootrom entry only and is not
//readable by firmware.
//note: on the arduino-pico core Serial is the USB CDC and Serial1 is the HW UART0 (GPIO0/1)
#include <WiFiEspAT.h>
#include <Captive_Portal_WiFi_connector_WiFiEspAT.h>
#include <WiFiWebServer.h> //the WiFiWebServer method definitions (include it once)
#include <LittleFS.h>

#define BOOT_SW 12 //BOOT button pin (momentary switch between this pin and GND);
                   //GPIO0/1 are used by the ESP8266 and must not be used as GPIOs

//AT mode: Serial1 (HW UART0, GPIO0/1) to the ESP8266, debug output on Serial (USB CDC)
//CPWiFi.begin() forces the proper module mode (AT+CWMODE) and initializes the driver
//when it is not initialized yet
CPWiFiConfigureWiFiEspAT CPWiFi(BOOT_SW, LED_BUILTIN, Serial1, Serial, true);

//Connect (or reconnect) to the saved WiFi settings: apply the settings, start the
//association and wait up to 40 seconds (the LED blinks while waiting).
//Returns true when connected, false on timeout.
bool connectWiFi() {
  bool hostnameSet = false;
  if (CPWiFi.staHostname.length() > 0) {
    //WiFiEspAT sends AT+CWHOSTNAME (AT firmware v1.7.6+ or LoBo AT); older official AT
    //firmware has no hostname command and returns false -> the hostname is not applied
    hostnameSet = WiFi.setHostname(CPWiFi.staHostname.c_str());
    if (!hostnameSet) {
      Serial.println("hostname not applied (AT+CWHOSTNAME unsupported by this AT firmware?)");
    } else {
      Serial.printf("hostname set: %s\n", CPWiFi.staHostname.c_str());
    }
  }
  if (hostnameSet) {
    //reset the module before joining: if the AT firmware stores the hostname, it is
    //applied to the DHCP request made by CWJAP after the reset; if the router still
    //shows the default hostname (ESP-xxxxxx) afterwards, this AT firmware does not
    //apply the STA hostname
    Serial.println("resetting the module to apply the hostname (WiFi.init)");
    if (!WiFi.init(Serial1)) {
      Serial.println("WiFi re-init Fail.");
      return false;
    }
  }
  if (CPWiFi.staIPMode == "static") {
    //the library defaults staDNS to 8.8.8.8 when static IP is set without a DNS
    //note: the AT config() order is (ip, dns, gateway, subnet), like the Pico core
    WiFi.config(CPWiFi.staIP, CPWiFi.staDNS, CPWiFi.staGateway, CPWiFi.staSubnet);
  }
  WiFi.begin(CPWiFi.staSSID.c_str(), CPWiFi.staPassword.c_str());
  int count = 0;
  bool led = false;
  while (WiFi.status() != WL_CONNECTED) {
    if (count > 40) {
      Serial.println("WiFi connect Fail.");
      return false;
    }
    delay(1000);  //1second
    if (CPWiFi.readButton()) {
      rp2040.reboot(); //hold the BOOT button 5s: erase the settings and reboot (AP mode)
    }
    Serial.print(".");
    if (!led) {
      digitalWrite(LED_BUILTIN, HIGH);
      led = true;
    } else {
      digitalWrite(LED_BUILTIN, LOW);
      led = false;
    }
    count++;
  }
  //note: WiFiEspAT has no WiFi.setSleep()
  if (CPWiFi.staIPMode != "static" && CPWiFi.staDNS != IPAddress(0, 0, 0, 0)) {
    WiFi.setDNS(CPWiFi.staDNS); //override DNS in DHCP mode
  }
  digitalWrite(LED_BUILTIN, LOW); //connected: LED off
  return true;
}

void setup() {
  Serial.begin(115200);   //USB CDC for the debug output
  Serial1.begin(115200);  //HW UART0 (GPIO0/1) to the ESP8266
  delay(1000);
  Serial.println("Pico+ESP8266 sample: starting WiFiEspAT");
  if (!LittleFS.begin()) {
    Serial.println("Fail to start LittleFS");
  }
  //the CWMODE forcing and the WiFiEspAT driver init (AT+RST) are done by
  //CPWiFi.begin() (it uses the Serial1 passed to the constructor)
  sprintf(CPWiFi.boardName, "Pico+ESP8266");
  sprintf(CPWiFi.htmlTitle, "Capitive_Portal_WiFi_configure sample code on Raspberry Pi Pico + ESP8266");
  if (!CPWiFi.begin()) {
    Serial.println("Fail to start Capitive_Portal_WiFi_configure");
    while (true) {}
  }
  if (!LittleFS.begin() || !LittleFS.exists(CPWiFi.wifi_config)) {
    //the AP phase ended without settings: restart into AP
    if (LittleFS.begin()) LittleFS.end();
    Serial.println("no settings after AP phase; reboot.");
    rp2040.reboot();
  }
  LittleFS.end();
  Serial.printf("settings: mode=%s hostname=%s ip=%s/%s gw=%s dns=%s\n",
                CPWiFi.staIPMode.c_str(), CPWiFi.staHostname.c_str(),
                CPWiFi.staIP.toString().c_str(), CPWiFi.staSubnet.toString().c_str(),
                CPWiFi.staGateway.toString().c_str(), CPWiFi.staDNS.toString().c_str());
  if (!connectWiFi()) {
    Serial.println("reboot.");
    rp2040.reboot();
  }
  Serial.println("");
  Serial.println("WiFi connected.");
  Serial.print("IP is ");
  Serial.println(WiFi.localIP());
  // write what you want to do using WiFi
}

void loop() {
  //reconnect if the link was lost (no board reboot needed);
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi disconnected. reconnecting...");
    WiFi.disconnect();
    connectWiFi();
  }
  if (CPWiFi.handleSetting("/setting.html") || CPWiFi.readButton()) {
    //new settings were submitted (reboot to apply them), or the BOOT button was held
    //5s (settings erased -> AP mode)
    Serial.println("reboot.");
    rp2040.reboot();
  }
  // write what you want to do using WiFi
}
