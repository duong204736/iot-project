/* MQTT client for controller
 * Subscribes to:
 *  - controller/brightness  (payload: integer 0-100)
 *  - controller/relay       (payload: 0 or 1)
 *
 * Uses credentials defined in mqtt.h. No TLS (plain TCP).
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "mqtt.h"
#include "mqtt_client.h"
#include "esp_log.h"

extern void led_set_brightness(uint8_t brightness, uint32_t fade_duration);
extern void set_relay_gpio(int level);

static const char *TAG = "mqtt_client";
static esp_mqtt_client_handle_t g_client = NULL;

static esp_err_t mqtt_event_handler_cb(esp_mqtt_event_handle_t event)
{
    esp_mqtt_client_handle_t client = event->client;
    switch (event->event_id)
    {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "MQTT connected");
        esp_mqtt_client_subscribe(client, MQTT_TOPIC_BRIGHTNESS, 0);
        esp_mqtt_client_subscribe(client, MQTT_TOPIC_RELAY, 0);
        break;
    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGI(TAG, "MQTT disconnected");
        break;
    case MQTT_EVENT_DATA:
    {
        char topic[128] = {0};
        char payload[128] = {0};
        size_t tlen = event->topic_len < sizeof(topic) - 1 ? event->topic_len : sizeof(topic) - 1;
        size_t plen = event->data_len < sizeof(payload) - 1 ? event->data_len : sizeof(payload) - 1;
        memcpy(topic, event->topic, tlen);
        topic[tlen] = '\0';
        memcpy(payload, event->data, plen);
        payload[plen] = '\0';

        ESP_LOGI(TAG, "MQTT received on topic='%s' payload='%s'", topic, payload);

        if (strcmp(topic, MQTT_TOPIC_BRIGHTNESS) == 0)
        {
            int val = atoi(payload);
            if (val < 0)
                val = 0;
            if (val > 100)
                val = 100;
            led_set_brightness((uint8_t)val, 100);
        }
        else if (strcmp(topic, MQTT_TOPIC_RELAY) == 0)
        {
            int v = atoi(payload);
            set_relay_gpio(v ? 1 : 0);
        }

        break;
    }
    default:
        break;
    }
    return ESP_OK;
}

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    mqtt_event_handler_cb((esp_mqtt_event_handle_t)event_data);
}

void mqtt_app_start(void)
{
    if (g_client)
        return; // already started

    esp_mqtt_client_config_t cfg = {
        .broker = {
            .address = {
                .hostname = MQTT_BROKER_HOST,
                .port = MQTT_BROKER_PORT,
                .transport = MQTT_TRANSPORT_OVER_TCP,
            },
        },
        .credentials = {
            .username = MQTT_USERNAME,
            .authentication = {
                .password = MQTT_PASSWORD,
            },
        },
    };

    g_client = esp_mqtt_client_init(&cfg);
    if (!g_client)
    {
        ESP_LOGE(TAG, "Failed to init MQTT client");
        return;
    }

    esp_mqtt_client_register_event(g_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    esp_mqtt_client_start(g_client);
}

void mqtt_app_stop(void)
{
    if (!g_client)
        return;
    esp_mqtt_client_stop(g_client);
    esp_mqtt_client_destroy(g_client);
    g_client = NULL;
}
