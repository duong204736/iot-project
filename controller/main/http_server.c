/*
 * HTTP Server for WiFi Provisioning
 */

#include "http_server.h"
#include <string.h>
#include <stdio.h>
#include <inttypes.h>
#include <stdlib.h>
#include "esp_http_server.h"
#include "driver/gpio.h"
#include <ctype.h>

// forward to main control functions
extern void led_set_brightness(uint8_t brightness, uint32_t fade_duration);
extern void set_relay_gpio(int level);
extern int get_relay_gpio_level(void);
extern uint8_t get_led_brightness_percent(void);
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "nvs_flash.h"

#define MAX_SSID_LEN 32
#define MAX_PASS_LEN 64

static const char *TAG = "http_server";
static httpd_handle_t s_httpd = NULL;
static wifi_ap_record_t *s_scan_results = NULL;
static uint16_t s_scan_count = 0;

// Forward declarations
extern void start_sta(const char *ssid, const char *pass);
extern esp_err_t nvs_save_wifi(const char *ssid, const char *pass);

static void parse_kv(const char *data, const char *key, char *out, size_t out_len)
{
    size_t key_len = strlen(key);
    const char *p = strstr(data, key);
    if (!p)
    {
        out[0] = '\0';
        return;
    }
    p += key_len;
    size_t i = 0;
    while (*p && *p != '&' && i + 1 < out_len)
    {
        char c = *p;
        if (c == '+')
        {
            c = ' ';
        }
        else if (c == '%' && *(p + 1) && *(p + 2))
        {
            // Basic URL decoding for %XX
            char hex[3] = {*(p + 1), *(p + 2), 0};
            c = (char)strtol(hex, NULL, 16);
            p += 2;
        }
        out[i++] = c;
        p++;
    }
    out[i] = '\0';
}

// Control page served at /
static esp_err_t http_root_get(httpd_req_t *req)
{
    static char body[4096]; // Increased buffer for larger HTML

    // Get current WiFi information
    wifi_ap_record_t ap_info = {0};
    esp_netif_ip_info_t ip_info = {0};
    uint8_t mac[6] = {0};
    bool is_connected = false;

    if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK)
    {
        is_connected = true;
        esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
        if (netif)
        {
            esp_netif_get_ip_info(netif, &ip_info);
        }
        esp_wifi_get_mac(WIFI_IF_STA, mac);
    }

    // current control values
    int cur_bri = get_led_brightness_percent();
    int cur_tog = get_relay_gpio_level();

    int len = snprintf(body, sizeof(body),
                       "<!DOCTYPE html>"
                       "<html>"
                       "<head>"
                       "<meta name='viewport' content='width=device-width, initial-scale=1'>"
                       "<style>"
                       "body{font-family:Arial;margin:20px;background:#f0f0f0;}"
                       ".container{background:white;padding:20px;border-radius:8px;max-width:400px;margin:auto;}"
                       "label{display:block;margin:10px 0 5px;color:#555;}"
                       "input[type=range]{width:100%%;}"
                       ".row{display:flex;align-items:center;justify-content:space-between;margin:10px 0;}"
                       "button{padding:8px 12px;background:#007bff;color:white;border:none;border-radius:4px;cursor:pointer;}"
                       "/* switch style */"
                       ".switch{position:relative;display:inline-block;width:50px;height:28px;}"
                       ".switch input{display:none;}"
                       ".slider{position:absolute;cursor:pointer;top:0;left:0;right:0;bottom:0;background:#ccc;transition:.4s;border-radius:28px;}"
                       ".slider:before{position:absolute;content:\"\";height:22px;width:22px;left:3px;bottom:3px;background:white;transition:.4s;border-radius:50%%;}"
                       "input:checked + .slider{background:#4caf50;}"
                       "input:checked + .slider:before{transform:translateX(22px);}"
                       "</style>"
                       "</head>"
                       "<body>"
                       "<div class='container'>"
                       "<h3>Device Control</h3>"
                       "<div class='row'><label for='brightness'>LED Brightness</label><span id='bval'>%d</span></div>"
                       "<input id='brightness' type='range' min='0' max='100' value='%d'/>"
                       "<div style='margin-top:15px;' class='row'><label for='relay'>Relay Output</label>"
                       "<label class=\"switch\"><input id='relay' type='checkbox' %s><span class=\"slider\"></span></label></div>"
                       "<div style='margin-top:20px;display:flex;gap:10px;justify-content:space-between;'><a href='/wifi'>WiFi Setup</a></div>"
                       "</div>"
                       "<script>"
                       "const bri=document.getElementById('brightness');"
                       "const bval=document.getElementById('bval');"
                       "const tog=document.getElementById('relay');"
                       "let debounceTimer=null;"
                       "function sendControl(br, t){"
                       "  const body=`brightness=${encodeURIComponent(br)}&relay=${t?1:0}`;"
                       "  fetch('/control',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});"
                       "}"
                       "bri.oninput=()=>{ bval.textContent=bri.value; clearTimeout(debounceTimer); debounceTimer=setTimeout(()=>sendControl(bri.value,tog.checked),150); };"
                       "tog.onchange=()=>{ sendControl(bri.value,tog.checked); };"
                       "// Poll server for external changes and update UI"
                       "setInterval(async ()=>{ try{ let r=await fetch('/status'); if(!r.ok) return; let j=await r.json(); if(parseInt(bri.value)!==j.brightness){ bri.value=j.brightness; bval.textContent=j.brightness; } if(tog.checked!==(j.relay==1)){ tog.checked = (j.relay==1); } }catch(e){} },2000);"
                       "</script>"
                       "</body></html>",
                       cur_bri, cur_bri, (cur_tog ? "checked" : ""));

    httpd_resp_send(req, body, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

// Status endpoint used by UI to poll current state
static esp_err_t http_status_get(httpd_req_t *req)
{
    char body[64];
    int tog = get_relay_gpio_level();
    int bri = get_led_brightness_percent();
    int len = snprintf(body, sizeof(body), "{\"brightness\":%d,\"relay\":%d}", bri, tog);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, body, len);
    return ESP_OK;
}

// WiFi setup page moved to /wifi (was previously at /)
static esp_err_t http_wifi_get(httpd_req_t *req)
{
    // reuse existing root UI generation by copying code from previous implementation
    static char body[4096]; // Increased buffer for larger HTML

    // Get current WiFi information
    wifi_ap_record_t ap_info = {0};
    esp_netif_ip_info_t ip_info = {0};
    uint8_t mac[6] = {0};
    bool is_connected = false;

    if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK)
    {
        is_connected = true;
        esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
        if (netif)
        {
            esp_netif_get_ip_info(netif, &ip_info);
        }
        esp_wifi_get_mac(WIFI_IF_STA, mac);
    }

    int len = snprintf(body, sizeof(body),
                       "<!DOCTYPE html>"
                       "<html>"
                       "<head>"
                       "<meta name='viewport' content='width=device-width, initial-scale=1'>"
                       "<style>"
                       "body{font-family:Arial;margin:20px;background:#f0f0f0;}"
                       ".container{background:white;padding:20px;border-radius:8px;max-width:600px;margin:auto;}"
                       "</style>"
                       "</head>"
                       "<body>"
                       "<div class='container'>");

    if (is_connected)
    {
        len += snprintf(body + len, sizeof(body) - len,
                        "<h3>Connected</h3>"
                        "<div>SSID: %s</div>"
                        "<div>BSSID: %02X:%02X:%02X:%02X:%02X:%02X</div>"
                        "<div>RSSI: %d dBm</div>"
                        "<div>Channel: %d</div>"
                        "<div>IP: " IPSTR "</div>",
                        ap_info.ssid,
                        ap_info.bssid[0], ap_info.bssid[1], ap_info.bssid[2],
                        ap_info.bssid[3], ap_info.bssid[4], ap_info.bssid[5],
                        ap_info.rssi, ap_info.primary,
                        IP2STR(&ip_info.ip));
    }
    else
    {
        len += snprintf(body + len, sizeof(body) - len,
                        "<h3>Not Connected</h3>"
                        "<p>Configure WiFi below</p>");
    }

    len += snprintf(body + len, sizeof(body) - len,
                    "<form method='POST' action='/configure'>"
                    "<h3>WiFi Setup</h3>"
                    "<label for='ssid'>Network:</label>"
                    "<select name='ssid' id='ssid'>");

    for (int i = 0; i < s_scan_count && len < (int)sizeof(body) - 120; i++)
    {
        int written = snprintf(body + len, sizeof(body) - len,
                               "<option>%s</option>",
                               s_scan_results[i].ssid);
        len += written > 0 ? written : 0;
    }

    len += snprintf(body + len, sizeof(body) - len,
                    "</select>"
                    "<label for='pass'>Password:</label>"
                    "<input name='pass' id='pass' type='password'/>"
                    "<button type='submit'>Connect</button>"
                    "</form>"
                    "</div>"
                    "</body>"
                    "</html>");

    httpd_resp_send(req, body, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

// Handle control POST (brightness and relay)
static esp_err_t http_control_post(httpd_req_t *req)
{
    char buf[256];
    int total = req->content_len;
    if (total <= 0 || total >= (int)sizeof(buf))
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid payload");
        return ESP_FAIL;
    }
    int received = httpd_req_recv(req, buf, total);
    if (received <= 0)
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "No payload");
        return ESP_FAIL;
    }
    buf[received] = '\0';

    char brightness_s[8] = {0};
    char toggle_s[8] = {0};
    parse_kv(buf, "brightness=", brightness_s, sizeof(brightness_s));
    parse_kv(buf, "relay=", toggle_s, sizeof(toggle_s));

    int bri = atoi(brightness_s);
    int tog = atoi(toggle_s);
    if (bri < 0)
        bri = 0;
    if (bri > 100)
        bri = 100;

    led_set_brightness((uint8_t)bri, 100);
    set_relay_gpio(tog ? 1 : 0);

    const char *resp = "OK";
    httpd_resp_send(req, resp, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static esp_err_t http_configure_post(httpd_req_t *req)
{
    char buf[256];
    int total = req->content_len;
    if (total >= (int)sizeof(buf))
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Payload too large");
        return ESP_FAIL;
    }
    int received = httpd_req_recv(req, buf, total);
    if (received <= 0)
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "No payload");
        return ESP_FAIL;
    }
    buf[received] = '\0';

    char ssid[MAX_SSID_LEN + 1];
    char pass[MAX_PASS_LEN + 1];
    parse_kv(buf, "ssid=", ssid, sizeof(ssid));
    parse_kv(buf, "pass=", pass, sizeof(pass));

    if (strlen(ssid) == 0)
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Missing SSID");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Received credentials - SSID: %s", ssid);
    nvs_save_wifi(ssid, pass);

    const char *response = "<!DOCTYPE html>"
                           "<html>"
                           "<head><meta name='viewport' content='width=device-width, initial-scale=1'></head>"
                           "<body style='font-family:Arial;text-align:center;margin-top:50px;'>"
                           "<h2>✓ Saved</h2>"
                           "<p>Connecting to network...</p>"
                           "</body>"
                           "</html>";
    httpd_resp_sendstr(req, response);

    // Start connection in background
    start_sta(ssid, pass);
    return ESP_OK;
}

void http_server_start(wifi_ap_record_t *scan_results, uint16_t scan_count)
{
    if (s_httpd)
    {
        ESP_LOGW(TAG, "HTTP server already running");
        return;
    }

    s_scan_results = scan_results;
    s_scan_count = scan_count;

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;
    config.max_uri_handlers = 8;
    config.stack_size = 6144; // Increase from default 4096 to prevent overflow

    if (httpd_start(&s_httpd, &config) == ESP_OK)
    {
        httpd_uri_t root = {
            .uri = "/",
            .method = HTTP_GET,
            .handler = http_root_get,
            .user_ctx = NULL,
        };
        httpd_register_uri_handler(s_httpd, &root);

        httpd_uri_t wifi = {
            .uri = "/wifi",
            .method = HTTP_GET,
            .handler = http_wifi_get,
            .user_ctx = NULL,
        };
        httpd_register_uri_handler(s_httpd, &wifi);

        httpd_uri_t control = {
            .uri = "/control",
            .method = HTTP_POST,
            .handler = http_control_post,
            .user_ctx = NULL,
        };
        httpd_register_uri_handler(s_httpd, &control);

        httpd_uri_t status = {
            .uri = "/status",
            .method = HTTP_GET,
            .handler = http_status_get,
            .user_ctx = NULL,
        };
        httpd_register_uri_handler(s_httpd, &status);

        httpd_uri_t cfg = {
            .uri = "/configure",
            .method = HTTP_POST,
            .handler = http_configure_post,
            .user_ctx = NULL,
        };
        httpd_register_uri_handler(s_httpd, &cfg);

        ESP_LOGI(TAG, "HTTP server started on port %d", config.server_port);
    }
    else
    {
        ESP_LOGE(TAG, "Failed to start HTTP server");
    }
}

void http_server_stop(void)
{
    if (s_httpd)
    {
        httpd_stop(s_httpd);
        s_httpd = NULL;
        ESP_LOGI(TAG, "HTTP server stopped");
    }
}

bool http_server_is_running(void)
{
    return s_httpd != NULL;
}
