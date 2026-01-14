/*
 * HTTP Server for WiFi Provisioning
 */

#ifndef HTTP_SERVER_H
#define HTTP_SERVER_H

#include "esp_http_server.h"
#include "esp_wifi_types.h"

// Initialize and start HTTP server
void http_server_start(wifi_ap_record_t *scan_results, uint16_t scan_count);

// Stop HTTP server
void http_server_stop(void);

// Check if server is running
bool http_server_is_running(void);

#endif // HTTP_SERVER_H
