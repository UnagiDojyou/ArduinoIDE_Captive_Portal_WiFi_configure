/*
  Captive_Portal_connector.h
  Created by UnagiDojyou
  https://github.com/UnagiDojyou/ArduinoIDE_Captive_Portal_WiFi_configure

  Native WiFi backend (ESP32, ESP8266, Pico W and any board whose core provides
  the WiFi/WebServer classes).
  For boards without native WiFi (an ESP8266 over UART/AT commands: Raspberry Pi
  Pico, Arduino MEGA, R4, ...) or as the only radio on a board with native WiFi
  (Pico W, R4 Mini, ...), use
  Captive_Portal_WiFi_connector_WiFiEspAT.h (class CPWiFiConfigureWiFiEspAT).
  The two classes are independent (one sketch uses one backend per board; the
  WiFiEspAT backend is not available on the ESP32 / ESP8266).
*/

#ifndef CPWiFiConfigure_h
#define CPWiFiConfigure_h

#include "Arduino.h"
#if defined  ESP8266
  #include <ESP8266WiFi.h>
  #include <ESP8266WebServer.h>
  #define CPWIFI_NATIVE 1
#elif defined(PICO_RP2040) && !defined(PICO_CYW43_SUPPORTED)
  //a plain Pico has no native WiFi; use the WiFiEspAT backend instead
  //(Captive_Portal_WiFi_connector_WiFiEspAT.h)
  #define CPWIFI_NATIVE_UNAVAILABLE 1
#else
  #include <WiFi.h>
  #include <WebServer.h>
  #define CPWIFI_NATIVE 1
#endif

#if defined(CPWIFI_NATIVE)
  #include <DNSServer.h>

  class CPWiFiConfigure {
    public:
      //no Serial (internet=false: the DNS and default gateway fields are not shown)
      CPWiFiConfigure(int _buttonPin, int _ledPin);
      //port=Serial (internet=false: the DNS and default gateway fields are not shown)
      CPWiFiConfigure(int _buttonPin, int _ledPin, Stream& port);
      //no Serial; internet=true shows the DNS and default gateway fields,
      //internet=false hides them (local network use: the subnet mask field is still shown, no DNS is set)
      CPWiFiConfigure(int _buttonPin, int _ledPin, bool _internet);
      //port=Serial; internet=true shows the DNS and default gateway fields,
      //internet=false hides them (local network use: the subnet mask field is still shown, no DNS is set)
      CPWiFiConfigure(int _buttonPin, int _ledPin, Stream& port, bool _internet);
      bool internet; //true: the form has DNS and default gateway fields; false: they are hidden

      bool ledPullup; //If led is pulluped, _ledPin is the GPIO number with the sign reversed ,or CPWiFi.ledPullup = true.
      bool buttonPulldown; //If is pulldowned, _buttonPin is the GPIO number with the sign reversed ,or CPWiFi.buttonPulldown = true.
      bool softAP = true;
      bool ledStatus;
      bool begin();
      //kept for backward compatibility; return the values loaded by begin()
      String readSSID();
      String readPASS();
#if defined  ESP8266
      typedef ESP8266WebServer CPWebServer;
      ESP8266WebServer server;
#else
      typedef WebServer CPWebServer;
      WebServer server;
#endif
      bool handleSetting(const char* pageUrl = "/setting.html");
      bool handleSetting(CPWebServer* srv, const char* pageUrl);

      bool readButton();
      //Settings loaded from the wifi_config file by begin()
      String staSSID;
      String staPassword;
      String staHostname; //empty string if not set
      String staIPMode;   //"dhcp" or "static", "dhcp" if not set
      IPAddress staIP;       //IP address, 0.0.0.0 if dhcp or not set
      IPAddress staSubnet;   //subnet mask, 0.0.0.0 if dhcp or not set
      IPAddress staGateway;  //default gateway, 0.0.0.0 if dhcp or not set
      IPAddress staDNS;      //DNS server, 0.0.0.0 if not set
      const char* wifi_config = "/WiFi.txt";
      int pressTime = 500; //10ms
      int blinkTime = 300; //ms
      char htmlTitle[100] = "Captive Portal WiFi Connector"; //enter CaptivePortal html title
      char boardName[25] = "board"; //enter Boardname to display on CaptivePortal webpage
    private:
      DNSServer dnsServer;
      Stream& CPSerial;
      uint8_t buttonPin;
      uint8_t ledPin;
      bool ENSerial;
      char baseMacChar[18] = { 0 };
      char softSSID[32] = { 0 }; //AP mode SSID (boardName-XXXXXX), also the default hostname
      bool hasSubmitted = false; //true once a form submission was made; the pre-fill then uses the submitted values
      //raw values of the last submission, used to pre-fill the form after an error
      String formIP, formSubnet, formGateway, formDNS;
      char rootHTLM[2048];
      char submitHTML[1000];
      char formErrors[512] = { 0 }; //error text shown in red under the MAC address when the last submission had invalid values
      String settingPage; //URL of the settings page, set on the first handleSetting() call (default "/setting.html")
      bool settingReady = false; //true once the settings page routes are registered
      bool settingChanged = false; //true after a valid submission; cleared by the next handleSetting() call
      bool serverStarted = false; //true while the web server is running (handleSetting() starts it)
      void createHTML();
      void handleSubmit(CPWebServer* srv); //POST /submit handler (on the given server): validate, save and update the settings
      void initPins(int _buttonPin, int _ledPin); //decode the pin numbers (negative = opposite pull)
      void Serialprintln(String str);
      void Serialprint(String str);
  };

#endif //CPWIFI_NATIVE

#endif
