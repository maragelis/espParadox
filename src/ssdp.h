#pragma once
#include <Arduino.h>

// Makes the bridge show up in Windows Explorer under Network, "Other Devices" (UPnP / SSDP).
// A double-click opens the web page. Settings -> Network, on by default.

void ssdpLoop(bool connected);                   // call often
void ssdpBye();                                         // tell the network we are gone
String ssdpDescription(const String& hostname);         // XML for /description.xml
