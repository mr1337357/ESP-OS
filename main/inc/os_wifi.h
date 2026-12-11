#include <string.h>

#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_wifi_types.h"
#include "esp_wifi_types_generic.h"

void os_wifi_init();

int os_wifi_get_status(uint32_t *ip);

int os_wifi_stop();

int os_wifi_init_scan();

int os_wifi_scan_next(wifi_ap_record_t *record);

int os_wifi_init_sta(char *ssid, char *pass, uint8_t *bssid);

// /dev/wifi
int os_wifi_open(const char *path, int flags, int mode);

int os_wifi_ioctl(int fd, int cmd, va_list args);