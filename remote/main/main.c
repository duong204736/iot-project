/*
 * SPDX-FileCopyrightText: 2010-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include <stdio.h>
#include <inttypes.h>
#include <string.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_now.h"
#include "esp_mac.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "driver/gpio.h"

#define ESPNOW_CHANNEL 11
#define GPIO_BUTTON_PIN_1 9
#define GPIO_BUTTON_PIN_2 4
#define GPIO_BUTTON_PIN_3 1
#define ESP_INTR_FLAG_DEFAULT 0

static uint8_t broadcast_mac[ESP_NOW_ETH_ALEN] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static uint32_t message_count = 0;
static QueueHandle_t gpio_evt_queue = NULL;

// ESP-NOW send callback
static void espnow_send_cb(const wifi_tx_info_t *tx_info, esp_now_send_status_t status)
{
    if (status == ESP_NOW_SEND_SUCCESS)
    {
        printf("ESP-NOW: Message sent successfully\n");
    }
    else
    {
        printf("ESP-NOW: Message send failed\n");
    }
}

// Initialize WiFi for ESP-NOW
static void wifi_init(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    // Set WiFi channel to 11
    ESP_ERROR_CHECK(esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE));

    printf("WiFi initialized on channel %d\n", ESPNOW_CHANNEL);
}

// Initialize ESP-NOW
static void espnow_init(void)
{
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_send_cb(espnow_send_cb));

    // Add broadcast peer
    esp_now_peer_info_t peer_info = {};
    memcpy(peer_info.peer_addr, broadcast_mac, ESP_NOW_ETH_ALEN);
    peer_info.channel = ESPNOW_CHANNEL;
    peer_info.ifidx = WIFI_IF_STA;
    peer_info.encrypt = false;

    ESP_ERROR_CHECK(esp_now_add_peer(&peer_info));

    printf("ESP-NOW initialized\n");
}

// GPIO interrupt handler
static void IRAM_ATTR gpio_isr_handler(void *arg)
{
    uint32_t gpio_num = (uint32_t)arg;
    xQueueSendFromISR(gpio_evt_queue, &gpio_num, NULL);
}

// Initialize GPIO button
static void gpio_init(void)
{
    gpio_config_t io_conf = {};
    // Interrupt on falling edge (button press - pull down)
    io_conf.intr_type = GPIO_INTR_NEGEDGE;
    // Bit mask of the pin
    io_conf.pin_bit_mask = (1ULL << GPIO_BUTTON_PIN_1) | (1ULL << GPIO_BUTTON_PIN_2) | (1ULL << GPIO_BUTTON_PIN_3);
    // Set as input mode
    io_conf.mode = GPIO_MODE_INPUT;
    // Enable pull-up resistor
    io_conf.pull_up_en = GPIO_PULLUP_ENABLE;
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    gpio_config(&io_conf);

    // Create queue for GPIO events
    gpio_evt_queue = xQueueCreate(10, sizeof(uint32_t));

    // Install GPIO ISR service
    gpio_install_isr_service(ESP_INTR_FLAG_DEFAULT);
    // Hook ISR handler for specific GPIO pins
    gpio_isr_handler_add(GPIO_BUTTON_PIN_1, gpio_isr_handler, (void *)GPIO_BUTTON_PIN_1);
    gpio_isr_handler_add(GPIO_BUTTON_PIN_2, gpio_isr_handler, (void *)GPIO_BUTTON_PIN_2);
    gpio_isr_handler_add(GPIO_BUTTON_PIN_3, gpio_isr_handler, (void *)GPIO_BUTTON_PIN_3);

    printf("GPIOs %d, %d, %d configured with interrupt\n", GPIO_BUTTON_PIN_1, GPIO_BUTTON_PIN_2, GPIO_BUTTON_PIN_3);
}

// Task to handle button press and send ESP-NOW message
static void button_task(void *pvParameter)
{
    uint32_t io_num;

    while (1)
    {
        if (xQueueReceive(gpio_evt_queue, &io_num, portMAX_DELAY))
        {
            char json_message[32];
            if (io_num == GPIO_BUTTON_PIN_1)
            {
                snprintf(json_message, sizeof(json_message), "{\"btn1\":1}");
            }
            else if (io_num == GPIO_BUTTON_PIN_2)
            {
                snprintf(json_message, sizeof(json_message), "{\"btn2\":1}");
            }
            else if (io_num == GPIO_BUTTON_PIN_3)
            {
                snprintf(json_message, sizeof(json_message), "{\"btn3\":1}");
            }
            else
            {
                // Unknown pin, ignore
                continue;
            }

            printf("Button pressed on GPIO%lu, sending %s\n", io_num, json_message);
            message_count++;

            esp_err_t result = esp_now_send(broadcast_mac, (uint8_t *)json_message, strlen(json_message) + 1);

            if (result == ESP_OK)
            {
                printf("Sending ESP-NOW message: %s\n", json_message);
            }
            else
            {
                printf("Error sending ESP-NOW message: %s\n", esp_err_to_name(result));
            }

            // Small delay to debounce
            vTaskDelay(pdMS_TO_TICKS(200));
        }
    }
}

void app_main(void)
{
    printf("Remote starting !\n");

    /* Print chip information */
    esp_chip_info_t chip_info;
    uint32_t flash_size;
    esp_chip_info(&chip_info);
    printf("This is %s chip with %d CPU core(s), %s%s%s%s, ",
           CONFIG_IDF_TARGET,
           chip_info.cores,
           (chip_info.features & CHIP_FEATURE_WIFI_BGN) ? "WiFi/" : "",
           (chip_info.features & CHIP_FEATURE_BT) ? "BT" : "",
           (chip_info.features & CHIP_FEATURE_BLE) ? "BLE" : "",
           (chip_info.features & CHIP_FEATURE_IEEE802154) ? ", 802.15.4 (Zigbee/Thread)" : "");

    unsigned major_rev = chip_info.revision / 100;
    unsigned minor_rev = chip_info.revision % 100;
    printf("silicon revision v%d.%d, ", major_rev, minor_rev);
    if (esp_flash_get_size(NULL, &flash_size) != ESP_OK)
    {
        printf("Get flash size failed");
        return;
    }

    printf("%" PRIu32 "MB %s flash\n", flash_size / (uint32_t)(1024 * 1024),
           (chip_info.features & CHIP_FEATURE_EMB_FLASH) ? "embedded" : "external");

    printf("Minimum free heap size: %" PRIu32 " bytes\n", esp_get_minimum_free_heap_size());

    // Initialize NVS (required for WiFi)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // Initialize GPIO button
    gpio_init();

    // Initialize WiFi and ESP-NOW
    wifi_init();
    espnow_init();

    // Create task to handle button press
    xTaskCreate(button_task, "button_task", 4096, NULL, 5, NULL);

    // Test only
    // xTaskCreate(periodic_broadcast_task, "periodic_bcast", 4096, NULL, 5, NULL);

    printf("ESP-NOW ready. Press buttons on GPIO%d/GPIO%d/GPIO%d to send messages on channel %d\n", GPIO_BUTTON_PIN_1, GPIO_BUTTON_PIN_2, GPIO_BUTTON_PIN_3, ESPNOW_CHANNEL);
}
