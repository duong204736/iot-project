/*
 * SPDX-FileCopyrightText: 2010-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include <stdio.h>
#include <inttypes.h>
#include <string.h>
#include <ctype.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_system.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "esp_now.h"
#include "nvs_flash.h"
#include "mdns.h"
#include "driver/ledc.h"
#include "driver/gpio.h"
#include <stdbool.h>
#include "cJSON.h"
#include "http_server.h"
#include "mqtt.h"

#define LED_GPIO 4
#define RELAY_GPIO 16
#define GPIO2_PIN 2
#define RESET_WIFI_GPIO 0
#define LEDC_TIMER_RESOLUTION LEDC_TIMER_13_BIT
#define LEDC_MAX_DUTY ((1 << LEDC_TIMER_RESOLUTION) - 1)

#define MAX_SSID_LEN 32
#define MAX_PASS_LEN 64
#define MAX_AP_SCAN_RESULTS 8
// #define PROV_AP_SSID "esp-provision"
#define DEVICES_NAME "controller-g12"
static wifi_ap_record_t s_scan_results[MAX_AP_SCAN_RESULTS];
static uint16_t s_scan_count = 0;

static esp_err_t nvs_load_wifi(char *ssid, size_t ssid_len, char *pass, size_t pass_len)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("wifi", NVS_READONLY, &nvs);
    if (err != ESP_OK)
    {
        return err;
    }
    size_t s_len = ssid_len;
    size_t p_len = pass_len;
    err = nvs_get_str(nvs, "ssid", ssid, &s_len);
    if (err == ESP_OK)
    {
        err = nvs_get_str(nvs, "pass", pass, &p_len);
    }
    nvs_close(nvs);
    return err;
}

esp_err_t nvs_save_wifi(const char *ssid, const char *pass)
{
    nvs_handle_t nvs;
    ESP_ERROR_CHECK(nvs_open("wifi", NVS_READWRITE, &nvs));
    ESP_ERROR_CHECK(nvs_set_str(nvs, "ssid", ssid));
    ESP_ERROR_CHECK(nvs_set_str(nvs, "pass", pass));
    ESP_ERROR_CHECK(nvs_commit(nvs));
    nvs_close(nvs);
    return ESP_OK;
}

static esp_err_t wifi_scan_store(void)
{
    wifi_scan_config_t scan_cfg = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = false,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_scan_start(&scan_cfg, true));
    s_scan_count = MAX_AP_SCAN_RESULTS;
    ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&s_scan_count, s_scan_results));
    return ESP_OK;
}

static volatile bool s_wifi_connected = false;
static volatile uint8_t s_led_brightness_percent = 0;

static QueueHandle_t s_gpio0_queue = NULL;

/* Forward declarations for functions used in espnow_recv_cb */
void set_led_brightness_percent(uint8_t percent);
uint8_t get_led_brightness_percent(void);

static void IRAM_ATTR gpio0_isr_handler(void *arg)
{
    uint32_t gpio_num = (uint32_t)arg;
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    xQueueSendFromISR(s_gpio0_queue, &gpio_num, &xHigherPriorityTaskWoken);
    if (xHigherPriorityTaskWoken)
    {
        portYIELD_FROM_ISR();
    }
}

static void gpio0_task(void *arg)
{
    (void)arg;
    uint32_t io_num;
    for (;;)
    {
        if (xQueueReceive(s_gpio0_queue, &io_num, portMAX_DELAY) == pdTRUE)
        {
            // Debounce
            vTaskDelay(pdMS_TO_TICKS(50));
            int level = gpio_get_level(io_num);
            // Active-low button (pressed == 0)
            if (level == 0)
            {
                printf("GPIO%" PRIu32 " pressed: clearing WiFi credentials and restarting...\n", io_num);
                nvs_handle_t nvs;
                if (nvs_open("wifi", NVS_READWRITE, &nvs) == ESP_OK)
                {
                    nvs_erase_key(nvs, "ssid");
                    nvs_erase_key(nvs, "pass");
                    nvs_commit(nvs);
                    nvs_close(nvs);
                }
                // Small delay to flush logs
                vTaskDelay(pdMS_TO_TICKS(200));
                esp_restart();
            }
        }
    }
}

static void gpio2_blink_task(void *arg)
{
    (void)arg;
    for (;;)
    {
        uint32_t period_ms = s_wifi_connected ? 2000 : 500;
        TickType_t half = pdMS_TO_TICKS(period_ms / 2);
        gpio_set_level(GPIO2_PIN, 1);
        vTaskDelay(half);
        gpio_set_level(GPIO2_PIN, 0);
        vTaskDelay(half);
    }
}

void start_sta(const char *ssid, const char *pass)
{
    wifi_config_t sta_cfg = {0};
    strncpy((char *)sta_cfg.sta.ssid, ssid, sizeof(sta_cfg.sta.ssid));
    strncpy((char *)sta_cfg.sta.password, pass, sizeof(sta_cfg.sta.password));
    sta_cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    sta_cfg.sta.pmf_cfg.capable = true;
    sta_cfg.sta.pmf_cfg.required = false;

    // Restart Wi-Fi cleanly before switching to STA-only
    esp_wifi_stop();
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_connect());
}

static void start_provision_ap(void)
{
    wifi_config_t ap_cfg = {0};
    snprintf((char *)ap_cfg.ap.ssid, sizeof(ap_cfg.ap.ssid), "%s-%06X", DEVICES_NAME, (unsigned)esp_random() & 0xFFFFFF);
    ap_cfg.ap.ssid_len = strlen((char *)ap_cfg.ap.ssid);
    ap_cfg.ap.channel = 1;
    ap_cfg.ap.max_connection = 4;
    ap_cfg.ap.authmode = WIFI_AUTH_OPEN;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());

    printf("Provisioning AP started: %s\n", ap_cfg.ap.ssid);
    printf("Connect to this network and visit http://192.168.4.1\n");
    http_server_start(s_scan_results, s_scan_count);
}

static void espnow_recv_cb(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len)
{
    printf("ESP-NOW received %d bytes from MAC: %02X:%02X:%02X:%02X:%02X:%02X\n",
           len,
           recv_info->src_addr[0], recv_info->src_addr[1], recv_info->src_addr[2],
           recv_info->src_addr[3], recv_info->src_addr[4], recv_info->src_addr[5]);
    // Make a null-terminated copy for JSON parsing/logging
    char *buf = (char *)malloc(len + 1);
    if (!buf)
    {
        printf("Alloc fail for incoming data copy\n");
        return;
    }
    memcpy(buf, data, len);
    buf[len] = '\0';

    printf("Data: %s\n", buf);

    // (No longer used) GPIO2 is now a WiFi status indicator handled by a blink task.

    cJSON *root = cJSON_Parse(buf);
    if (root)
    {
        cJSON *btn1 = cJSON_GetObjectItemCaseSensitive(root, "btn1");
        if (cJSON_IsNumber(btn1) && btn1->valuedouble == 1)
        {
            // Toggle LED: if off -> set to 100%, else turn off
            uint8_t cur = get_led_brightness_percent();
            uint8_t new_bri = (cur == 0) ? 100 : 0;
            set_led_brightness_percent(new_bri);
            printf("Toggled LED (GPIO %d) to %d%% due to btn1=1\n", LED_GPIO, new_bri);
        }

        cJSON *btn2 = cJSON_GetObjectItemCaseSensitive(root, "btn2");
        if (cJSON_IsNumber(btn2) && btn2->valuedouble == 1)
        {
            // Decrease brightness by 10%, clamp to 0
            int cur = get_led_brightness_percent();
            int new_bri = cur - 10;
            if (new_bri < 0)
                new_bri = 0;
            set_led_brightness_percent((uint8_t)new_bri);
            printf("Decreased LED (GPIO %d) to %d%% due to btn2=1\n", LED_GPIO, new_bri);
        }

        cJSON *btn3 = cJSON_GetObjectItemCaseSensitive(root, "btn3");
        if (cJSON_IsNumber(btn3) && btn3->valuedouble == 1)
        {
            // Increase brightness by 10%, clamp to 100
            int cur = get_led_brightness_percent();
            int new_bri = cur + 10;
            if (new_bri > 100)
                new_bri = 100;
            set_led_brightness_percent((uint8_t)new_bri);
            printf("Increased LED (GPIO %d) to %d%% due to btn3=1\n", LED_GPIO, new_bri);
        }
        cJSON_Delete(root);
    }
    else
    {
        // Not JSON or parse error; ignore
    }

    free(buf);
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED)
    {
        s_wifi_connected = false;
        esp_wifi_connect();
    }
    if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP)
    {
        s_wifi_connected = true;
        wifi_ap_record_t ap_info = {0};
        if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK)
        {
            printf("WiFi connected: SSID=%s, BSSID=%02X:%02X:%02X:%02X:%02X:%02X, RSSI=%d, Channel=%d\n",
                   ap_info.ssid,
                   ap_info.bssid[0], ap_info.bssid[1], ap_info.bssid[2],
                   ap_info.bssid[3], ap_info.bssid[4], ap_info.bssid[5],
                   ap_info.rssi, ap_info.primary);
        }

        // Initialize and start mDNS
        ESP_ERROR_CHECK(mdns_init());
        ESP_ERROR_CHECK(mdns_hostname_set(DEVICES_NAME));
        ESP_ERROR_CHECK(mdns_instance_name_set("ESP32 Controller"));
        // Advertise HTTP service
        ESP_ERROR_CHECK(mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0));
        printf("mDNS started - accessible at http://%s.local\n", DEVICES_NAME);
    }
}

static void wifi_provision_or_connect(void)
{
    esp_err_t nvs_ret = nvs_flash_init();
    if (nvs_ret == ESP_ERR_NVS_NO_FREE_PAGES || nvs_ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_ret);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

    // Initialize ESP-NOW (works in parallel with WiFi STA mode)
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(espnow_recv_cb));
    printf("ESP-NOW initialized, ready to receive broadcasts\n");

    char ssid[MAX_SSID_LEN + 1] = {0};
    char pass[MAX_PASS_LEN + 1] = {0};
    if (nvs_load_wifi(ssid, sizeof(ssid), pass, sizeof(pass)) == ESP_OK && strlen(ssid) > 0)
    {
        printf("Found saved WiFi credentials, connecting...\n");
        start_sta(ssid, pass);
        // Start HTTP server even when already connected
        vTaskDelay(pdMS_TO_TICKS(3000)); // Wait for connection
        http_server_start(NULL, 0);
    }
    else
    {
        printf("No WiFi credentials found, starting provisioning...\n");
        wifi_scan_store();
        start_provision_ap();
    }
}

void led_fade_init(void)
{
    // Configure LEDC timer
    ledc_timer_config_t ledc_timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_RESOLUTION,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 5000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ledc_timer_config(&ledc_timer);

    // Configure LEDC channel
    ledc_channel_config_t ledc_channel = {
        .gpio_num = LED_GPIO,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0,
        .flags.output_invert = 0,
    };
    ledc_channel_config(&ledc_channel);

    // Install fade function
    ledc_fade_func_install(0);
}

void led_set_brightness(uint8_t brightness, uint32_t fade_duration)
{
    // brightness: 0-100 (percentage), fade_duration: milliseconds
    if (brightness >= 100)
    {
        brightness = 100;
    }
    // Calculate duty value based on brightness percentage
    uint32_t duty = (LEDC_MAX_DUTY * brightness) / 100;
    ledc_set_fade_with_time(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty, fade_duration);
    ledc_fade_start(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, LEDC_FADE_NO_WAIT);

    // remember current brightness
    s_led_brightness_percent = brightness;
}

// Expose control helpers to HTTP server
void set_relay_gpio(int level)
{
    gpio_set_level(RELAY_GPIO, level ? 1 : 0);
}

void set_led_brightness_percent(uint8_t percent)
{
    // change brightness with a 1 second fade
    led_set_brightness(percent, 1000);
}

int get_relay_gpio_level(void)
{
    return gpio_get_level(RELAY_GPIO);
}

uint8_t get_led_brightness_percent(void)
{
    return s_led_brightness_percent;
}

void led_fade_loop(void)
{
    while (true)
    {
        // Fade in to 100% brightness over 1 second
        led_set_brightness(100, 1000);
        vTaskDelay(pdMS_TO_TICKS(1000));

        // Fade out to 0% brightness over 1 second
        led_set_brightness(0, 1000);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void app_main(void)
{
    printf("Controller starting!\n");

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

    wifi_provision_or_connect();

    // Initialize GPIO4 as output for relay control via ESPNOW command
    gpio_config_t io_conf = {
        .pin_bit_mask = 1ULL << RELAY_GPIO,
        .mode = GPIO_MODE_INPUT_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
    gpio_set_level(RELAY_GPIO, 0);

    // Configure GPIO2 as output and set default high
    gpio_config_t io_conf2 = {
        .pin_bit_mask = 1ULL << GPIO2_PIN,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf2);
    // Default low; each ESP-NOW message will set high for 500ms
    gpio_set_level(GPIO2_PIN, 0);

    // Start GPIO2 blink task to indicate WiFi status
    xTaskCreate(gpio2_blink_task, "gpio2_blink", 2048, NULL, 5, NULL);

    // Configure GPIO0 (button) to clear WiFi creds when pressed
    gpio_config_t io_conf0 = {
        .pin_bit_mask = 1ULL << RESET_WIFI_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE,
    };
    gpio_config(&io_conf0);

    // Create queue and task for handling GPIO0 press
    s_gpio0_queue = xQueueCreate(1, sizeof(uint32_t));
    if (s_gpio0_queue)
    {
        xTaskCreate(gpio0_task, "gpio0_task", 2048, NULL, 10, NULL);
        gpio_install_isr_service(0);
        gpio_isr_handler_add(RESET_WIFI_GPIO, gpio0_isr_handler, (void *)RESET_WIFI_GPIO);
    }

    // Initialize and run LED fade
    led_fade_init();
    // Start MQTT client (will retry until network available)
    mqtt_app_start();
    // led_fade_loop();
}
