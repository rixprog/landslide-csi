#include <stdio.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_system.h"
#include "esp_log.h"
#include "esp_event.h"

#include "nvs_flash.h"
#include "esp_netif.h"
#include "esp_wifi.h"

/* ================= USER CONFIG ================= */
#define WIFI_SSID     "Axiom"
#define WIFI_PASS     "riswanraihan@6633"
#define WIFI_CHANNEL  6
/* =============================================== */

#define CSI_WINDOW 50

static float csi_energy_buf[CSI_WINDOW];
static int csi_index = 0;
static bool buffer_full = false;


static const char *TAG = "CSI";

static void print_human_readable(double value)
{
    if (value >= 1e9) {
        printf("%.2fB\n", value / 1e9);
    } else if (value >= 1e6) {
        printf("%.2fM\n", value / 1e6);
    } else if (value >= 1e3) {
        printf("%.2fK\n", value / 1e3);
    } else {
        printf("%.2f\n", value);
    }
}


/* ---------- CSI CALLBACK ---------- */
static void wifi_csi_rx_cb(void *ctx, wifi_csi_info_t *info)
{
    if (!info || !info->buf) return;

    int16_t *csi = (int16_t *)info->buf;
    int len = info->len;

    float energy = 0;

    for (int i = 0; i < len / 2; i += 2) {
        float I = csi[i];
        float Q = csi[i + 1];
        energy += (I * I + Q * Q);
    }

    csi_energy_buf[csi_index++] = energy;

    if (csi_index >= CSI_WINDOW) {
        csi_index = 0;
        buffer_full = true;
    }

    if (!buffer_full) return;

    // --- Variance ---
    float mean = 0;
    for (int i = 0; i < CSI_WINDOW; i++)
        mean += csi_energy_buf[i];
    mean /= CSI_WINDOW;

    float variance = 0;
    for (int i = 0; i < CSI_WINDOW; i++) {
        float d = csi_energy_buf[i] - mean;
        variance += d * d;
    }
    variance /= CSI_WINDOW;

    printf("CSI_VAR: ");
print_human_readable(variance);

}

/* ---------- ENABLE CSI ---------- */
static void csi_enable(void)
{
    wifi_csi_config_t cfg = {
        .lltf_en = true,
        .htltf_en = true,
        .stbc_htltf2_en = true,
        .ltf_merge_en = true,
        .channel_filter_en = true,
        .manu_scale = false,
        .shift = false,
    };

    ESP_ERROR_CHECK(esp_wifi_set_csi_config(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_csi_rx_cb(wifi_csi_rx_cb, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_csi(true));

    ESP_LOGI(TAG, "CSI ENABLED");
}

/* ---------- WIFI EVENT HANDLER ---------- */
static void wifi_event_handler(void *arg,
                               esp_event_base_t event_base,
                               int32_t event_id,
                               void *event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        ESP_LOGI(TAG, "WiFi started, locking channel");
       
        esp_wifi_connect();
    }

    if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ESP_LOGI(TAG, "Got IP, enabling CSI");
        csi_enable();
    }
}

/* ---------- WIFI INIT ---------- */
static void wifi_init_sta(void)
{
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID,
        &wifi_event_handler, NULL, NULL));

    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP,
        &wifi_event_handler, NULL, NULL));

    wifi_config_t wifi_config = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASS,
        },
    };

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));


    ESP_LOGI(TAG, "WiFi init done");
}

/* ---------- MAIN ---------- */
void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_sta();
}
