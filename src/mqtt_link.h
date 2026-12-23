#pragma once
// Optional MQTT connection with Home Assistant discovery (mqtt_link.cpp).

void mqttService();            // called by the network worker
void mqttSettingsChanged();    // reconnects with the new settings
const char *mqttStateText();
