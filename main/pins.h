#pragma once

#define DEVICE_ID           "mcclurejr-esp32s3"

/* Relay that switches mag-lock power */
#define RELAY_GPIO          13

/* 1 = GPIO high energizes relay / locks (change if your module is active-low) */
#define RELAY_ACTIVE_LEVEL  0

/* MQTT topics — change "maglock" for a new project name */
#define MQTT_TOPIC_CMD      "maglock/" DEVICE_ID "/cmd"
#define MQTT_TOPIC_STATUS   "maglock/" DEVICE_ID "/status"

#define NVS_NAMESPACE       "maglock"
#define NVS_KEY_WIFI_SSID   "wifi_ssid"
#define NVS_KEY_WIFI_PASS   "wifi_pass"