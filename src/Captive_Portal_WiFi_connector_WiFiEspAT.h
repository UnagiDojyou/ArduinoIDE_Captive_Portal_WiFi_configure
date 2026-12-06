/*
  Captive_Portal_WiFi_connector_WiFiEspAT.h
  Created by UnagiDojyou
  https://github.com/UnagiDojyou/ArduinoIDE_Captive_Portal_WiFi_configure

  ESP8266-over-AT (WiFiEspAT) backend: the module works as the WiFi radio over a
  UART, for boards without native WiFi (Raspberry Pi Pico, Arduino MEGA, R4, ...).
  The class is CPWiFiConfigureWiFiEspAT, separate from the native
  CPWiFiConfigure.
  The implementation (Captive_Portal_WiFi_connector_WiFiEspAT.cpp) is compiled
  on all boards except the ESP32 (see the guard at the top of both files):
  the WiFiEspAT driver does not compile on the ESP32 (global-namespace classes
  and the OK/STATUS constants collide with the core WiFi stack / ROM headers),
  which would also drag WiFiEspAT into every build of this library on the
  ESP32. A blacklist (rather than a board whitelist) so that new boards are
  supported automatically.
*/

#ifndef CPWiFiConfigureWiFiEspAT_h
#define CPWiFiConfigureWiFiEspAT_h

#include "Arduino.h"

//The AT backend is available on all boards except the ESP32 and the ESP8266
//(the same guard as in Captive_Portal_WiFi_connector_WiFiEspAT.cpp); on those
//boards this header declares nothing, so a use of the class fails to compile
//with a clear error. The two are excluded because the WiFiEspAT driver itself
//does not compile on them: on the ESP32 its EspAtDrv.cpp declares the
//file-scope constants OK/STATUS, which collide with the ROM header
//rom/ets_sys.h, and on the ESP8266 its enum names (CLOSED/LISTEN/...
//WIFI_MODEM_SLEEP) collide with the core lwIP headers. A blacklist (rather
//than a board whitelist) so that new boards are supported automatically.
//Note: on a board with native WiFi (Pico W, R4 Mini/CYW43, ...) the AT
//backend can be used as the only radio, but one sketch cannot include both
//the native and the AT header: WiFiEspAT's global-namespace classes collide
//with the core WiFi stack in one translation unit
#if !defined(ESP32) && !defined(ESP8266)

//WiFiWebServer: use the WiFi classes provided by WiFiEspAT
#define USE_WIFI_NINA 0
#define USE_WIFI_CUSTOM 1
//WiFiEspAT.h pulls in its own WiFiClient/WiFiServer/WiFiUdp (the UDP listener for
//the captive portal DNS, see handleDns()) - do NOT include the core <WiFiUdp.h>
//here: on boards with native WiFi (e.g. ESP32) it would resolve to the core
//header and conflict with WiFiEspAT's global-namespace classes
#include <WiFiEspAT.h>
#include <utility/EspAtDrv.h>  //the driver singleton (begin() queries its init state)
//the declaration header only (the .h also defines the methods; it must be included
//once in the sketch, see the example)
#include <WiFiWebServer.hpp>

class CPWiFiConfigureWiFiEspAT {
  public:
    //atSerial is the serial connected to the ESP8266 AT module (e.g. Serial1),
    //port is the debug Serial. If the driver is not initialized yet, begin() forces
    //the proper module mode (AT+CWMODE) and initializes the driver (WiFi.init /
    //AT+RST); otherwise it uses the already initialized driver (the caller can
    //initialize the driver itself before begin()).
    //port=Serial, internet=false (the DNS and default gateway fields are not shown)
    CPWiFiConfigureWiFiEspAT(int _buttonPin, int _ledPin, Stream& atSerial);
    //port is the debug Serial; internet=false (the DNS and default gateway fields are not shown)
    CPWiFiConfigureWiFiEspAT(int _buttonPin, int _ledPin, Stream& atSerial, Stream& port);
    //port=Serial; internet=true shows the DNS and default gateway fields,
    //internet=false hides them (local network use: the subnet mask field is still shown, no DNS is set)
    CPWiFiConfigureWiFiEspAT(int _buttonPin, int _ledPin, Stream& atSerial, bool _internet);
    //port is the debug Serial; internet=true shows the DNS and default gateway fields,
    //internet=false hides them (local network use: the subnet mask field is still shown, no DNS is set)
    CPWiFiConfigureWiFiEspAT(int _buttonPin, int _ledPin, Stream& atSerial, Stream& port, bool _internet);
    bool internet; //true: the form has DNS and default gateway fields; false: they are hidden

    bool ledPullup; //If led is pulluped, _ledPin is the GPIO number with the sign reversed ,or CPWiFi.ledPullup = true.
    bool buttonPulldown; //If is pulldowned, _buttonPin is the GPIO number with the sign reversed ,or CPWiFi.buttonPulldown = true.
    bool softAP = true;
    bool ledStatus;
    bool begin();
    //kept for backward compatibility; return the values loaded by begin()
    String readSSID();
    String readPASS();
    typedef WiFiWebServer CPWebServer;
    WiFiWebServer server;
    bool handleSetting(const char* pageUrl = "/setting.html");
    bool handleSetting(CPWebServer* srv, const char* pageUrl);

    bool readButton();
    //Settings loaded from the wifi_config storage by begin() (LittleFS on boards
    //with a flash filesystem, otherwise an EEPROM-based store, see the .cpp)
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
    //captive portal DNS for a board without WiFi: UDP port 53 on the SoftAP, every
    //A query is answered with the AP IP (the module's own IP, e.g. 192.168.4.1), so
    //the client's captive portal check reaches the settings page
    WiFiUDP dnsUdp;
    void handleDns();
    Stream* atSerial = nullptr; //the serial to the ESP8266 AT module (set by the constructor)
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

#endif //ESP32 blacklist

#endif
