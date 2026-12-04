/*
  Captive_Portal_connector.h
  Created by UnagiDojyou
  https://github.com/UnagiDojyou/ArduinoIDE_Captive_Portal_WiFi_configure
*/

#ifndef CPWiFiConfigure_h
#define CPWiFiConfigure_h

#include "Arduino.h"
#if defined  ESP8266
  #include <ESP8266WiFi.h>
  #include <ESP8266WebServer.h>
#elif defined(PICO_RP2040) && !defined(PICO_CYW43_SUPPORTED)
  //board without WiFi: an ESP8266 over UART (AT commands) is the WiFi radio
  //(works on any UART board: RP2040/Pico now; MEGA/R4 would extend this list).
  //The backend is selected by the board macro (not a sketch macro): the library
  //compiles to one backend per build, consistently in every translation unit.
  #define CPWIFI_AT 1
  #define USE_WIFI_NINA 0   //WiFiWebServer: use the WiFi classes provided by WiFiEspAT
  #define USE_WIFI_CUSTOM 1
  #include <WiFiEspAT.h>
  #include <WiFiUdp.h>  //UDP listener for the captive portal DNS (see handleDns())
  #include <utility/EspAtDrv.h>  //the driver singleton (begin() queries its init state)
  //the declaration header only (the .h also defines the methods; it must be included
  //once in the sketch, see the example)
  #include <WiFiWebServer.hpp>
#else
  #include <WiFi.h>
  #include <WebServer.h>
#endif
#if !defined(CPWIFI_AT)
  #include <DNSServer.h>
#endif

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
#if defined(CPWIFI_AT)
    //AT mode (board without WiFi, an ESP8266 over AT commands): atSerial is the
    //serial connected to the module (e.g. Serial1), port is the debug Serial. If the
    //driver is not initialized yet, begin() forces the proper module mode
    //(AT+CWMODE) and initializes the driver (WiFi.init / AT+RST); otherwise it uses
    //the already initialized driver. (A constructor without the atSerial parameter
    //keeps the native signatures above; in that case the caller must initialize the
    //driver itself before begin().)
    //internet=true shows the DNS and default gateway fields,
    //internet=false hides them (same as above)
    CPWiFiConfigure(int _buttonPin, int _ledPin, Stream& atSerial, Stream& port, bool _internet);
#endif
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
#elif defined(CPWIFI_AT)
    typedef WiFiWebServer CPWebServer;
    WiFiWebServer server;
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
#if !defined(CPWIFI_AT)
    DNSServer dnsServer;
#else
    //captive portal DNS for a board without WiFi: UDP port 53 on the SoftAP, every
    //A query is answered with the AP IP (the module's own IP, e.g. 192.168.4.1), so
    //the client's captive portal check reaches the settings page
    WiFiUDP dnsUdp;
    void handleDns();
    Stream* atSerial = nullptr; //the serial to the ESP8266 AT module (set by the AT constructors)
#endif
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

#endif