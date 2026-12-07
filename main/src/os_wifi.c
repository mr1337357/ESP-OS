#include <string.h>

#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_wifi_types.h"
#include "esp_wifi_types_generic.h"

#define WIFI_FAIL_BIT (1<<0)
#define WIFI_CONNECTED_BIT (1<<1)

static uint32_t my_ip = 0;

static int wifi_init = 0;
static wifi_mode_t wifi_mode = WIFI_MODE_NULL;

static EventGroupHandle_t s_wifi_event_group;

esp_netif_t *wifi_netif = 0;

static void event_handler(void* arg, esp_event_base_t event_base,
                                int32_t event_id, void* event_data)
{
    if(event_base == WIFI_EVENT)
    {
        switch(event_id)
        {
            case WIFI_EVENT_STA_START:
                esp_wifi_connect();
                break;
            case WIFI_EVENT_STA_DISCONNECTED:
                xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
                break;
        }
    }
    if(event_base == IP_EVENT)
    {
        switch(event_id)
        {
            case IP_EVENT_STA_GOT_IP:
                ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
                my_ip = event->ip_info.ip.addr;
                //ESP_LOGI(TAG, "got ip:" IPSTR, IP2STR(&event->ip_info.ip));
                xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
        }
    }
}

void os_wifi_init()
{
    if(wifi_init)
    {
        return;
    }
    
    s_wifi_event_group = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_netif_init());
    
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &event_handler,
                                                        0,
                                                        &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT,
                                                        IP_EVENT_STA_GOT_IP,
                                                        &event_handler,
                                                        0,
                                                        &instance_got_ip));

    wifi_init = 1;
}

int os_wifi_get_status(uint32_t *ip)
{
    if(wifi_mode != WIFI_MODE_NULL)
    {
        if(ip != 0)
        {
            *ip = my_ip;
        }
    }
    return wifi_mode;
}

int os_wifi_stop()
{
    int rv = esp_wifi_stop();
    wifi_mode = WIFI_MODE_NULL;
    my_ip = 0;
    if(wifi_netif != 0)
    {
        esp_netif_destroy_default_wifi(wifi_netif);
        wifi_netif = 0;
    }
    return rv;
}

int os_wifi_init_scan()
{
    os_wifi_init();
    if(wifi_mode != WIFI_MODE_NULL)
    {
        wifi_netif = esp_netif_create_default_wifi_sta();
        assert(wifi_netif);
        wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
        //cfg.nvs_enable = 0;
        ESP_ERROR_CHECK(esp_wifi_init(&cfg));
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        ESP_ERROR_CHECK(esp_wifi_start());
    }
    esp_wifi_clear_ap_list();
    esp_wifi_scan_start(NULL, true);
    wifi_mode = WIFI_MODE_STA;
    return 0;
}

int os_wifi_scan_next(wifi_ap_record_t *record)
{
    int rv = esp_wifi_scan_get_ap_record(record);
    if(rv == ESP_OK)
    {
        return 1;
    }
    if(rv == ESP_FAIL)
    {
        return 0;
    }
    return -1;
}

int os_wifi_init_sta(char *ssid, char *pass)
{
    os_wifi_init();
    if(wifi_mode != WIFI_MODE_NULL)
    {
        return -1;
    }

    wifi_netif = esp_netif_create_default_wifi_sta();
    assert(wifi_netif);

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    //cfg.nvs_enable = 0;
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));



    wifi_config_t wifi_config = {
        .sta = {
            /* Authmode threshold resets to WPA2 as default if auth mode threshold equals WIFI_AUTH_OPEN
             * and password matches WPA2 standards (password len => 8).
             * If you want to connect the device to deprecated WEP/WPA networks, Please set the threshold value
             * to WIFI_AUTH_WEP/WIFI_AUTH_WPA_PSK and set the password with length and format matching to
             * WIFI_AUTH_WEP/WIFI_AUTH_WPA_PSK standards.
             */
            .threshold.authmode = WIFI_AUTH_OPEN,//ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD,
            .sae_pwe_h2e = WPA3_SAE_PWE_UNSPECIFIED, //ESP_WIFI_SAE_MODE,
            //.sae_h2e_identifier = EXAMPLE_H2E_IDENTIFIER,
        },
    };
    strcpy((char *)wifi_config.sta.ssid,ssid);
    strcpy((char *)wifi_config.sta.password,pass);
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA) );
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config) );
    ESP_ERROR_CHECK(esp_wifi_start() );


    /* Waiting until either the connection is established (WIFI_CONNECTED_BIT) or connection failed for the maximum
     * number of re-tries (WIFI_FAIL_BIT). The bits are set by event_handler() (see above) */
    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
            WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
            pdFALSE,
            pdFALSE,
            portMAX_DELAY);

    /* xEventGroupWaitBits() returns the bits before the call returned, hence we can test which event actually
     * happened. */
    wifi_mode = WIFI_MODE_STA;
    if (bits & WIFI_CONNECTED_BIT)
    {
        return 0;
    }
    else if (bits & WIFI_FAIL_BIT)
    {
        return -1;
    }
    else
    {
        return -1;
    }

}