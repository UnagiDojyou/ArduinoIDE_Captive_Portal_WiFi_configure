//Example of using Captive_Portal_WiFi_connector
//https://github.com/UnagiDojyou/ArduinoIDE_Captive_Portal_WiFi_configure
//What can this code do?
//Could control LED_BUILTIN via http or BOOT_SW
//If you want to trun on LED_BUILTIN, access to http://IPADDRESS/on
//Off, access to http://IPADDRESS/on
//want to kown now status, access to http://IPADDRESS/status
//The WiFi settings page is at http://IPADDRESS/setting.html (CPWiFi.handleSetting() in loop())
//
//This example uses the application's OWN web server (server, port 80):
//the settings page shares it via CPWiFi.handleSetting(&server, "/setting.html"),
//so the library's own server is not started in STA mode and there is no port 80 conflict.
//During the AP phase (no settings) the library uses its own server, your instance is not started yet.

#include <Captive_Portal_WiFi_connector.h>
#include <LittleFS.h>

#define BOOT_SW 0

#if defined ESP8266
  #include <ESP8266WebServer.h>
  #define LED_BUILTIN_ON LOW  //GPIO2 of ESP12 or ESP8266mod is pulluped
  #define LED_BUILTIN_OFF HIGH
  CPWiFiConfigure CPWiFi(BOOT_SW, -LED_BUILTIN, Serial); //GPIO2 of ESP12 or ESP8266mod is pulluped
  //the application's own web server (port 80); the ESP8266 core's class is ESP8266WebServer
  ESP8266WebServer server(80);
#else
  #include <WebServer.h>
  #define LED_BUILTIN_ON HIGH
  #define LED_BUILTIN_OFF LOW
  CPWiFiConfigure CPWiFi(BOOT_SW, LED_BUILTIN, Serial);
  //the application's own web server (port 80)
  WebServer server(80);
#endif

void restart(){
#if defined PICO_RP2040
  rp2040.reboot();
#else
  ESP.restart();
#endif
}

bool led = false;

//Connect (or reconnect) to the saved WiFi settings: apply the settings, start the
//association and wait up to 40 seconds (the LED blinks while waiting).
//Returns true when connected, false on timeout.
bool connectWiFi() {
  if (CPWiFi.staHostname.length() > 0) {
    WiFi.setHostname(CPWiFi.staHostname.c_str());
  }
  if (CPWiFi.staIPMode == "static") {
    //the library defaults staDNS to 8.8.8.8 when static IP is set without a DNS
#if defined PICO_RP2040
    //the Pico core's config() order is (ip, dns, gateway, subnet), unlike the ESP cores
    WiFi.config(CPWiFi.staIP, CPWiFi.staDNS, CPWiFi.staGateway, CPWiFi.staSubnet);
#else
    WiFi.config(CPWiFi.staIP, CPWiFi.staGateway, CPWiFi.staSubnet, CPWiFi.staDNS);
#endif
  }
  WiFi.begin(CPWiFi.staSSID.c_str(), CPWiFi.staPassword.c_str());
  int count = 0;
  bool blink = false;
  while (WiFi.status() != WL_CONNECTED) {
    if (count > 40) {
      Serial.println("WiFi connect Fail.");
      return false;
    }
    delay(1000);  //1second
    if (CPWiFi.readButton()) {
      restart(); //hold BOOT: erase the settings and reboot (AP mode)
    }
    Serial.print(".");
    if (!blink) {
      digitalWrite(LED_BUILTIN, LED_BUILTIN_ON);
      blink = true;
    } else {
      digitalWrite(LED_BUILTIN, LED_BUILTIN_OFF);
      blink = false;
    }
    count++;
  }
  //keep the WiFi radio awake (disable power save mode): in the default PS mode the STA
  //wakes on the DTIM beacon, which adds tens of ms of latency and packet loss on a busy channel
#if defined(ESP32) || defined(ESP8266)
  WiFi.setSleep(false);
#endif
#if !defined(ESP8266)
  //note: the ESP8266 core has no WiFi.setDNS()
  if (CPWiFi.staIPMode != "static" && CPWiFi.staDNS != IPAddress(0, 0, 0, 0)) {
    WiFi.setDNS(CPWiFi.staDNS); //override DNS in DHCP mode
  }
#endif
  digitalWrite(LED_BUILTIN, LED_BUILTIN_OFF); //connected: LED off
  return true;
}

void handleOn() {
  digitalWrite(LED_BUILTIN, LED_BUILTIN_ON);
  led = true;
  server.send(200, "text/plain", "1\r\n");
  Serial.println("on");
}

void handleOff() {
  digitalWrite(LED_BUILTIN, LED_BUILTIN_OFF);
  led = false;
  server.send(200, "text/plain", "0\r\n");
  Serial.println("off");
}

void handleStatus() {
  if (led) {
    server.send(200, "text/plain", "1\r\n");
  } else {
    server.send(200, "text/plain", "0\r\n");
  }
  Serial.println("status");
}

void handleNotFound() {
  server.send(404, "text/plain", "This is HTTP_switch. To turn on is access to /on, off is /off, To get staus is /status.\r\n");
  Serial.println("404");
}

void setup() {
  Serial.begin(115200);
  sprintf(CPWiFi.boardName, "CPWiFiSampleSwitch");
  sprintf(CPWiFi.htmlTitle, "Capitive_Portal_WiFi_configure sample code");
#if defined ESP32
  if (!LittleFS.begin(true)) {
    Serial.println("Fail to start LittleFS");
  }
#endif
  if (!CPWiFi.begin()) {
    Serial.println("Fail to start Capitive_Portal_WiFi_configure");
    while (true) {}
  }
  if (!connectWiFi()) {
    Serial.println("reboot.");
    restart();
  }
  Serial.println("");
  Serial.println("WiFi connected.");
  Serial.print("IP is ");
  Serial.println(WiFi.localIP());
  //register the app's routes on the own server and start it;
  //CPWiFi.handleSetting(&server, "/setting.html") in loop() keeps it running
  server.on("/on", handleOn);
  server.on("/off", handleOff);
  server.on("/status", handleStatus);
  server.onNotFound(handleNotFound); //the custom 404 page for unknown URLs (in AP mode the captive portal redirect takes precedence)
  server.begin();
  Serial.println("HTTP server started");
}

bool Button_flag = true;
bool oldButton_flag = true;

void loop() {
  //reconnect if the link was lost (no board reboot needed);
  //connectWiFi() blocks while it waits, on timeout the next loop() iteration retries
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi disconnected. reconnecting...");
    WiFi.disconnect();
    connectWiFi();
  }
  //serve the settings page and the app's routes (the same server, server);
  //returns true when new settings were submitted: reboot to apply them
  if (CPWiFi.handleSetting(&server, "/setting.html")) {
    Serial.println("WiFi settings changed. reboot.");
    restart();
  }
  if (led) {
    digitalWrite(LED_BUILTIN, LED_BUILTIN_ON);
  } else {
    digitalWrite(LED_BUILTIN, LED_BUILTIN_OFF);
  }
  oldButton_flag = Button_flag;
  Button_flag = digitalRead(BOOT_SW);
  if (!Button_flag && oldButton_flag) {
    if (CPWiFi.readButton()) {
      restart();
    }
    led = !led;
  }
}
