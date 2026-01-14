// Simple MQTT interface for controller
#pragma once

#include <stdint.h>

// Broker configuration - edit as needed
#define MQTT_BROKER_HOST "broker.hivemq.com"
#define MQTT_BROKER_PORT 1883
#define MQTT_USERNAME "admin"
#define MQTT_PASSWORD "verysafepwd0A"

// Topics
#define MQTT_TOPIC_BRIGHTNESS "g23/device-123/brightness"
#define MQTT_TOPIC_RELAY "g23/device-123/relay"

// Public API
void mqtt_app_start(void);
void mqtt_app_stop(void);
