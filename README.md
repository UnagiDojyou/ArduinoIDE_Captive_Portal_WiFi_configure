# ArduinoIDE_Captive_Portal_WiFi_configure
Start it as AP mode and use the Captive Portal to direct you to a page that asks you to enter your SSID and password. Once entered, it will automatically connect to the WiFi entered in STA mode.

The library has two backends, as two separate classes (one sketch uses one per board; see "Dual radio" below):

* `CPWiFiConfigure` — the **native WiFi** backend (ESP32, ESP8266, Pico W and any board whose core provides the WiFi/WebServer classes). See `Captive_Portal_WiFi_connector.h`.
* `CPWiFiConfigureWiFiEspAT` — the **ESP8266-over-AT** (WiFiEspAT) backend: an ESP8266 AT module works as the WiFi radio over a UART, for boards without native WiFi (Raspberry Pi Pico, Arduino MEGA, R4, ...) and as the only radio on a board with native WiFi (Pico W, R4 Mini, ...). It is not available on the ESP32 / ESP8266 (the driver does not compile there). See `Captive_Portal_WiFi_connector_WiFiEspAT.h`.

## How to install
* Download Zip and import this library to ArduinoIDE.
* For the native backend: enable littleFS.
* For the WiFiEspAT backend: also install the WiFiEspAT and WiFiWebServer libraries.

## How to use
### Add code
See example code.
You can add code under the two places (setup() and loop()) where "write what you want to do using WiFi" is written in the comment.

### Constructors
Native backend (`CPWiFiConfigure`):
* `CPWiFiConfigure(buttonPin, ledPin);` and `CPWiFiConfigure(buttonPin, ledPin, Serial);`<br>
The DNS and default gateway fields are NOT shown in the form (for boards that only need the local network).
In static IP mode the subnet mask is still entered, and no DNS server is set.
* `CPWiFiConfigure(buttonPin, ledPin, true);` and `CPWiFiConfigure(buttonPin, ledPin, Serial, true);`<br>
The DNS and default gateway fields are shown in the form (the example code uses this).

WiFiEspAT backend (`CPWiFiConfigureWiFiEspAT`):
`atSerial` is the serial connected to the ESP8266 AT module (e.g. Serial1), `port` is the debug Serial.
* `CPWiFiConfigureWiFiEspAT(buttonPin, ledPin, atSerial);` and `CPWiFiConfigureWiFiEspAT(buttonPin, ledPin, atSerial, port);`<br>
`port` is `Serial` (3-arg form); the DNS and default gateway fields are NOT shown in the form (for boards that only need the local network).
* `CPWiFiConfigureWiFiEspAT(buttonPin, ledPin, atSerial, true);` and `CPWiFiConfigureWiFiEspAT(buttonPin, ledPin, atSerial, port, true);`<br>
The DNS and default gateway fields are shown in the form (the example code uses the 5-arg form).
If the WiFiEspAT driver is not initialized yet, `begin()` forces the proper module mode (AT+CWMODE) and initializes the driver; otherwise it uses the already initialized driver.

### How to set up WiFi.
1. Open WiFi settings on any device.
2. Look for the SSID boardName-XXXXXX.<br>
If it cannot be found, there is a high possibility that the FS settings are not configured correctly. Please reset or review the Arduino IDE settings.
3. Connect to boardName-XXXXXX.
4. Captive Portal will display the input fields for SSID, password, hostname, IP mode, DNS, IP address, subnet mask and default gateway.
   (When the constructor was called without `internet=true`, the DNS and default gateway fields are not displayed.)
5. Remember your MAC address. It will be used later to identify the IP address.
6. Enter the SSID and password of the WiFi to which you want to connect board.
   Optional: enter a hostname. (The AP SSID is pre-filled by default.)
   IP mode: select "DHCP/DNS only (auto)" for an IP address from the router, or "Manual (static IP)" to enter the IP address, subnet mask and default gateway.
   Optional: enter a DNS server. If left empty in DHCP mode, the DNS from the router is used. If DHCP is selected and a DNS is entered, it overrides the DNS from the router. If static IP is selected and no DNS is entered, 8.8.8.8 is used.
7. Press "Connect" button.
   The entered values are validated: SSID (max 32 chars), password (max 63 chars), hostname (max 20 chars),
   and in static IP mode the IP address, subnet mask and default gateway must be valid, the gateway must be in
   the same subnet as the IP, and the IP must not be the subnet broadcast address. (When the DNS and default gateway
   fields are hidden, static IP mode only requires a valid IP address and subnet mask.) A DNS server is optional
   (it defaults to 8.8.8.8 in static IP mode when left empty); if entered it must be a valid address. If any value is invalid, the form is re-shown pre-filled with the values you entered and the error messages are
   listed in red below the MAC address.
8. wait 30 second.
9. Check LED status. If the slow blinking continues, please do "Reset WiFi Setting" and review your WiFi settings.

### Change WiFi settings after setup (handleSetting)
1. Access the URL (default is /setting.html)
2. Change settings and press "Connect" button.

### Board without WiFi + ESP8266 (WiFiEspAT backend)
* The ESP8266 (AT firmware, 115200 baud) works as the WiFi radio over a UART (e.g. Pico UART0, GPIO0/1), using the WiFiEspAT and WiFiWebServer libraries. See the RaspberryPiPico_ESP8266 example.
* The sketch must include `<WiFiWebServer.h>` (the WiFiWebServer method definitions) once.
* The AP mode SSID is boardName-XXXXXX (XXXXXX = the module's MAC) and the AP IP is 192.168.4.1.
* The captive portal DNS is served by the library (UDP 53 on the module's SoftAP). If your AT firmware does not answer the UDP listener, open http://192.168.4.1/setting.html directly.
* `begin()` forces the module mode before the driver init (AT+CWMODE=2 in the AP phase, AT+CWMODE=1 when settings exist), because the module persists its mode and AP config across resets.
* The saved settings are stored in LittleFS on boards with a flash filesystem, and in the EEPROM (a small line-based store) on AVR (MEGA).
* The backend is compiled on all boards except the ESP32 and the ESP8266 (see the guard at the top of `Captive_Portal_WiFi_connector_WiFiEspAT.cpp`): the WiFiEspAT driver does not compile on them (its classes and constant/enum names collide with the core network headers), and a blacklist keeps new boards without native WiFi working automatically. On a board with native WiFi (Pico W, R4 Mini/CYW43, ...) it can be used as the only radio.
* Hostname: the driver sends AT+CWHOSTNAME (AT firmware v1.7.6+ or LoBo AT); older official AT firmware has no hostname command, so the hostname is not applied on those.
* The board itself is not reset by the library; the module keeps its WiFi mode, so the example reboots the board (rp2040.reboot()) after a submission or a settings erase.

### Dual radio (native + ESP8266-AT)
The two classes are independent, so the design allows one sketch to use both radios at the same time (e.g. a Pico W with its own CYW43 WiFi plus an ESP8266-AT on a second UART). **This is the design goal, not the current state** - see the limitations below:
```cpp
#include <Captive_Portal_WiFi_connector.h>       //native (e.g. the Pico W's own WiFi)
#include <Captive_Portal_WiFi_connector_WiFiEspAT.h>
CPWiFiConfigure      cpWifiNative(13, 12, Serial, true);
CPWiFiConfigureWiFiEspAT cpWifiAT(14, 13, Serial1, Serial, true); //ESP8266-AT on Serial1
```
**Limitations (upstream driver):** (1) the WiFiEspAT driver does not compile on the ESP32 or the ESP8266 (constant/enum name collisions with the core network headers). (2) On any board, the two headers cannot be included in one translation unit: WiFiEspAT declares its classes (WiFiClient/WiFiServer/WiFiUDP, the WL_* enums) in the global namespace, which collides with the core WiFi stack. So one sketch uses **one** backend per board today: the native class on boards with native WiFi (ESP32, ESP8266, Pico W, ...), the WiFiEspAT class on boards without (Pico, MEGA, R4) - and the AT backend as the only radio on a Pico W / R4 Mini. The two-class split keeps the dual-radio use possible without further changes to this library once a namespaced variant of the AT driver is available.

### Reset WiFi Setting
1. Press and hold the BOOT_SW for more than 5 seconds.<br>
2. Release the BOOT_SW when the LED lights up.

## LED status
### Blink quickly
WiFi settings have not been completed.
### Blink slowly
Try to connect to WiFi.<br>
If the slow blinking continues, please do "Reset WiFi Setting" and review your WiFi settings.
