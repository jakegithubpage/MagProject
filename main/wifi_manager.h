#pragma once

/** Connect using NVS creds, or start SoftAP captive portal until user saves WiFi.
 *  Blocks until STA has an IP.
 */
void wifi_manager_start(void);