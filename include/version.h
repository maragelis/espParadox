#pragma once
// Firmware version - bump on every change.
//   1.0.0  Paradox serial driver, display, web UI / API, USB console
//   1.1.0  Runtime settings page (WiFi, login, panel serial, time) stored in flash
//   1.2.0  Read-only panel configuration read + cache, local zone names / enable
//   1.3.0  Version number on the web pages, display, API and console
//   1.4.0  Display on/off setting for other ESP32 boards; BOOT-button (5 s) factory reset
//   1.5.0  MQTT (Homebridge mqttthing / Homey), configurable base topic,
//          OTA: firmware upload on the Settings page + PlatformIO network upload
//   1.6.0  Home Assistant MQTT discovery; per-zone sensor type (contact / motion)
//   1.6.1  Reboot button in the top bar of both web pages
//   1.6.2  HA discovery: publish area 1 + diagnostics before the panel answers;
//          entities unavailable while the panel link is down
//   1.6.3  Settings button to force HA discovery publish; WiFi join retries + disconnect reason log
//   1.6.4  HA discovery: publish enabled zones without waiting for the panel
//   1.6.5  Disconnect / connect panel button (web top bar, console 'panel ...')
//   1.6.6  Zone definitions only used for product IDs in the protocol doc (0x1A reads garbage)
//   1.6.7  Frame counters reset every 10 minutes
//   1.6.8  PGM outputs card collapsible (remembered per browser)
//   1.6.9  mDNS service _paradox._tcp (TXT id, version, api) for Homey discovery
//   1.7.0  Read user labels (read-only); events name the user ("Armed by Maria"), JSON 'user'
//   1.7.1  Retry config EEPROM reads (lost answers) instead of skipping the block
//   1.8.0  AC failure: event on change, acFailure in status, MQTT panel/ac_power, HA sensor
//   1.8.1  Low battery: event on change, batteryLow in status, MQTT panel/battery_low, HA sensor
//   1.9.0  Settings pinned in flash (firmware updates never change them), backup / restore,
//          PC password [911] how-to, user ID as plain number
//   1.10.0 MQTT settings: retain zone states / retain panel status (each on/off)
//   1.11.0 WiFi IP address: DHCP or static (IP, mask, gateway, DNS) in Settings
//   1.12.0 Change password section (current / new / confirm, no reboot); factory-password warning
//   1.12.1 Settings page split into tabs (Network, Panel, Zones, MQTT, Security, System)
//   1.12.2 Settings: one global Save (settings + zones + password), RX/TX pins and Time on System tab
//   1.13.0 Login method: PC password [911] or user code (NEware-style), comparison table in Settings
//   1.13.1 User-code login tries both code layouts once; stops retrying after refusals (Connect resumes)
//   1.13.2 Source ID / user ID removed from settings - derived from the login method
//   1.13.3 Login refusals show the panel's error code
//   1.13.4 Login: 0x13 (old session open) -> close it and retry; invalid user code -> other code layout once
//   1.14.0 Apple HomeKit (HomeSpan): areas as security systems, zones as contact/motion sensors;
//          Smart home = none / MQTT / HomeKit (one at a time); 1.9 MB app partitions (USB once)
//   1.14.1 HomeKit off: HomeSpan data (pairings, keys, setup code, WiFi copy) removed at boot
//   1.15.0 Built-in user manual at /manual (no login needed), linked from the page headers
//   1.15.1 HomeKit: AC power + panel battery sensors, Fault on the area alarms
//   1.15.2 Free RAM badge at the top of the main page; memory / settings storage / firmware details
//   1.15.3 MQTT: find + delete old Paradox Home Assistant discovery entries (keeps this bridge's)
//   1.16.0 BabyWare serial pass-through (TCP, RFC 2217 or raw), switched on for a time window
//   1.16.1 Pass-through: drain the old session's last panel answer before handing over
//   1.17.0 BabyWare mode: everything except the web page stops; only a reboot restores normal operation
//   1.17.1 Pass-through diagnostics: first bytes of each direction shown in status / Panel tab
//   1.18.0 IP150 emulation: BabyWare's "IP150 / Static IP" connection works directly (AES-256, PAI protocol)
//   1.18.1 main page: BabyWare badge hidden when BabyWare mode is off
//   1.19.0 Display: HomeKit page with the setup QR code and code (when HomeKit is enabled)
//   1.19.1 Factory reset button: only at start-up (press within 5 s of power-on, hold 10 s)
//   1.19.2 Generic factory defaults (no WiFi / MQTT / PC password); T-Display build keeps the display on
//   1.20.0 Network name = hostname + last IP number (paradox-84.local) so two bridges never clash
//   1.20.1 MQTT base topic gets the IP number too; network name shown on the main page / display / settings
//   1.20.2 Boot log: free memory after each start-up step ([mem] lines)
//   1.20.3 /api/status streamed in 1 KB pieces (was one 18 KB String: ~40 KB RAM peak per request)
//   1.20.4 Display frame buffer 8-bit (32 KB instead of 65 KB RAM)
//   1.20.5 Manual: fixed garbled bridge address lines
//   1.20.6 Live panel events were ignored while logged in (same fix as 1.29.1)
//   1.22.0 SIM800L GSM modem (Settings -> SMS): SMS alerts, call on alarm, status and
//          arm / disarm by SMS. (1.21.0 = ESP32-C5 build, branch esp32-c5)
//   1.23.0 Panel link + SMS modem in their own higher-priority task; 2 KB panel serial buffer
//   1.23.1 Settings: the SMS tab opens (it jumped back to Network)
//   1.24.0 Second WiFi network: used when the main one fails, returns to the main one by itself.
//          The bridge does the WiFi reconnects also with HomeKit on
//   1.25.0 ESP32-S3 build (DevKitC-1 style boards, N16R8: 16 MB flash, 8 MB PSRAM, no display);
//          restoring a backup from another board type keeps this board's pins
//   1.26.0 First set-up page: joining ParadoxBridge opens a page with only the WiFi settings
//          (captive portal, no login until the bridge has joined a network)
//   1.27.0 Set-up page tries the network before saving it (no reboot) and shows the bridge's new
//          address; also reachable as http://paradox.local (first bridge on the network)
//   1.28.0 ESP32-S3: RGB status LED (Settings -> System: off / without armed state / everything)
//   1.28.1 Status LED: separate on/off checkbox
//   1.29.0 Zones the panel gave no information about are hidden (Auto); Auto shows named zones on
//          panels without readable zone definitions
//   1.29.1 Live panel events were ignored while logged in (message type 0xE1 / 0xE2 instead of 0xE0):
//          event list, MQTT events and SMS alerts work now
//   1.30.0 Changing from one arm mode to another no longer shows "disarmed" in between: the old mode
//          stays until the exit delay ends; new mode shown as targetMode (web page, MQTT, HomeKit)
//   1.30.1 Settings, Smart home tab: only the chosen connection's block is shown, also after switching tabs;
//          MQTT status and zone list update without a refresh; hidden fields can't block Save
//   1.31.0 Re-read panel configuration: overlay with progress and result
//   1.32.0 PGM outputs: only those the panel has are shown (Auto / Always / Never and a name on
//          Settings, Zones); on / off state on panels that report it (firmware 6 or newer);
//          console: pgms, read
//   1.32.1 PGM on / off state also on the SP4000 (firmware 5.32)
//   1.32.2 Settings, Zones: re-read and reset buttons at the top
//   1.33.0 Main page: modules (no contact, tamper, AC loss, low battery, signal) below the troubles
//   1.34.0 The bridge shows up in Windows Explorer under Network (UPnP / SSDP); can be switched off
#define FW_VERSION "1.34.0"
