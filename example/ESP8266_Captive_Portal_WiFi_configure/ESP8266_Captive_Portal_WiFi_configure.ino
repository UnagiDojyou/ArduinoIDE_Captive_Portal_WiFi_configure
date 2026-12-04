#include <ESP8266WiFi.h>
#include <Captive_Portal_WiFi_connector.h>

#define BOOT_SW 0

CPWiFiConfigure CPWiFi(BOOT_SW, -LED_BUILTIN, Serial, true); //GPIO2 of ESP12 or ESP8266mod is pulluped

//Connect (or reconnect) to the saved WiFi settings: apply the settings, start the
//association and wait up to 40 seconds (the LED blinks while waiting).
//Returns true when connected, false on timeout.
bool connectWiFi() {
  if (CPWiFi.staHostname.length() > 0) {
    WiFi.setHostname(CPWiFi.staHostname.c_str());
  }
  if (CPWiFi.staIPMode == "static") {
    //the library defaults staDNS to 8.8.8.8 when static IP is set without a DNS
    WiFi.config(CPWiFi.staIP, CPWiFi.staGateway, CPWiFi.staSubnet, CPWiFi.staDNS);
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
      ESP.restart(); //hold BOOT: erase the settings and reboot (AP mode)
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
  //keep the WiFi radio awake (disable power save mode): in the default PS mode the STA
  //wakes on the DTIM beacon, which adds tens of ms of latency and packet loss on a busy channel
  WiFi.setSleep(false);
  //note: the ESP8266 core has no WiFi.setDNS(), so in DHCP mode the DNS from the router is always used (a saved DNS only takes effect in static IP mode)
  digitalWrite(LED_BUILTIN, HIGH); //connected: LED off (GPIO2 of ESP12 or ESP8266mod is pulluped)
  return true;
}

void setup() {
  Serial.begin(115200);
  sprintf(CPWiFi.boardName, "ESP8266");
  sprintf(CPWiFi.htmlTitle, "Capitive_Portal_WiFi_configure sample code on ESP8266");
  if (!CPWiFi.begin()) {
    Serial.println("Fail to start Capitive_Portal_WiFi_configure");
    while (true) {}
  }
  Serial.printf("settings: mode=%s hostname=%s ip=%s/%s gw=%s dns=%s\n",
                CPWiFi.staIPMode.c_str(), CPWiFi.staHostname.c_str(),
                CPWiFi.staIP.toString().c_str(), CPWiFi.staSubnet.toString().c_str(),
                CPWiFi.staGateway.toString().c_str(), CPWiFi.staDNS.toString().c_str());
  if (!connectWiFi()) {
    Serial.println("reboot.");
    ESP.restart();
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
    //new settings were submitted from the settings page; reboot to apply them
    Serial.println("WiFi settings changed. reboot.");
    ESP.restart();
  }
  // write what you want to do using WiFi
}
