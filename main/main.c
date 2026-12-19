#include <stdlib.h>
#include <sys/time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "esp_attr.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "driver/rtc_io.h"
#include "nvs_flash.h"
#include "board.h"

#if __has_include("wifi_local.h")
#include "wifi_local.h"
#else
#define PHOTO_SSID {0}
#define PHOTO_PASS {0}
#endif

#define URL "https://raw.githubusercontent.com/nushihashinu/muse-daily/main/today.bmp"
#define ALARM GPIO_NUM_6
#define BOOT GPIO_NUM_0
#define CAPACITY (BMP_BYTES+4096)
static const char *TAG="photo";
static RTC_DATA_ATTR bool retry;
static RTC_DATA_ATTR time_t armed_for;
static EventGroupHandle_t events;
static bool wifi_started;

static void got_ip(void *ctx, esp_event_base_t base, int32_t id, void *event) {
    xEventGroupSetBits(events,1);
}

static bool connect_wifi(void) {
    wifi_config_t cfg={.sta={.ssid=PHOTO_SSID,.password=PHOTO_PASS,
        .threshold.authmode=WIFI_AUTH_WPA2_PSK,
        .scan_method=WIFI_ALL_CHANNEL_SCAN,.failure_retry_cnt=2}};
    if (!cfg.sta.ssid[0]) {
        ESP_LOGE(TAG,"run wifi.py before building");
        return false;
    }
    events=xEventGroupCreate();
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable=0;
    if (!events || esp_netif_init()!=ESP_OK ||
        esp_event_loop_create_default()!=ESP_OK || !esp_netif_create_default_wifi_sta() ||
        esp_wifi_init(&init)!=ESP_OK ||
        esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,got_ip,NULL)!=ESP_OK ||
        esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK ||
        esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK ||
        esp_wifi_set_config(WIFI_IF_STA,&cfg)!=ESP_OK ||
        esp_wifi_start()!=ESP_OK) return false;
    wifi_started=true;
    return esp_wifi_connect()==ESP_OK &&
        (xEventGroupWaitBits(events,1,pdFALSE,pdFALSE,pdMS_TO_TICKS(25000))&1);
}

static bool sync_time(void) {
    esp_sntp_config_t cfg=ESP_NETIF_SNTP_DEFAULT_CONFIG("ntp.nict.jp");
    if (esp_netif_sntp_init(&cfg)!=ESP_OK) return false;
    bool ok=esp_netif_sntp_sync_wait(pdMS_TO_TICKS(15000))==ESP_OK;
    esp_netif_sntp_deinit();
    return ok;
}

static bool download(uint8_t *bmp, size_t *used) {
    esp_http_client_config_t cfg={.url=URL,.crt_bundle_attach=esp_crt_bundle_attach,
        .timeout_ms=12000,.buffer_size=4096,.disable_auto_redirect=true};
    esp_http_client_handle_t h=esp_http_client_init(&cfg);
    if (!h) return false;
    bool ok=false;
    *used=0;
    int64_t end=esp_timer_get_time()+90000000;
    if (esp_http_client_open(h,0)!=ESP_OK) goto done;
    int64_t length=esp_http_client_fetch_headers(h);
    int status=esp_http_client_get_status_code(h);
    ESP_LOGI(TAG,"HTTP %d",status);
    if (status!=200 || length<0 || length>CAPACITY ||
        (!esp_http_client_is_chunked_response(h) && length<BMP_BYTES)) goto done;
    while (*used<CAPACITY+1 && esp_timer_get_time()<end) {
        int left=CAPACITY+1-*used;
        int n=esp_http_client_read(h,(char *)bmp+*used,left>4096 ? 4096 : left);
        if (n<0) goto done;
        if (!n) break;
        *used+=n;
        if (esp_http_client_is_complete_data_received(h)) break;
    }
    ok=*used<=CAPACITY && esp_http_client_is_complete_data_received(h);
done:
    esp_http_client_cleanup(h);
    return ok;
}

static bool update(bool *valid) {
    if (!connect_wifi()) {
        ESP_LOGW(TAG,"Wi-Fi failed");
        return false;
    }
    if (sync_time()) {
        ESP_LOGI(TAG,"NTP OK");
        *valid=rtc_set(time(NULL));
        if (!*valid) ESP_LOGW(TAG,"RTC write failed");
    } else {
        ESP_LOGW(TAG,"NTP failed");
        if (!*valid) return false;
    }
    uint8_t *bmp=heap_caps_malloc(CAPACITY+1,MALLOC_CAP_SPIRAM);
    uint8_t *frame=heap_caps_calloc(1,FRAME_BYTES,MALLOC_CAP_SPIRAM);
    size_t n;
    bool ok=bmp && frame && download(bmp,&n);
    if (esp_wifi_stop()==ESP_OK) wifi_started=false;
#ifdef CONFIG_PHOTO_REVERSE
    const bool reverse=true;
#else
    const bool reverse=false;
#endif
    if (ok) {
        ok=decode(bmp,n,frame,reverse,low_battery());
        ESP_LOGI(TAG,"BMP bytes=%u valid=%d",(unsigned)n,ok);
    }
    free(bmp);
    if (ok) ok=display(frame);
    free(frame);
    return ok;
}

static void input_pullup(gpio_num_t pin) {
    rtc_gpio_init(pin);
    rtc_gpio_set_direction(pin,RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pulldown_dis(pin);
    rtc_gpio_pullup_en(pin);
}

static void sleep_until(time_t target, int seconds, bool valid) {
    bool armed=valid && rtc_alarm(target);
    input_pullup(ALARM);
    input_pullup(BOOT);
    for (int i=0;i<100 && !rtc_gpio_get_level(BOOT);i++) vTaskDelay(pdMS_TO_TICKS(20));
    uint64_t pins=rtc_gpio_get_level(BOOT) ? 1ULL<<BOOT : 0;
    if (valid) {
        time_t remaining=target-time(NULL);
        if (remaining<seconds) seconds=remaining>0 ? remaining : 1;
        if (remaining<=0) armed=false;
    }
    if (armed && rtc_gpio_get_level(ALARM)) pins|=1ULL<<ALARM;
    else armed=false;
    if (pins && esp_sleep_enable_ext1_wakeup_io(pins,ESP_EXT1_WAKEUP_ANY_LOW)!=ESP_OK) {
        armed=false;
        pins=0;
    }
    armed_for=armed ? target : 0;
    char stamp[32];
    struct tm a;
    localtime_r(&target,&a);
    strftime(stamp,sizeof stamp,"%F %T",&a);
    ESP_LOGI(TAG,"next JST=%s delay=%d RTC=%d BOOT=%d",valid ? stamp : "unknown",
        seconds,armed,(int)(pins&1));
    // Fallback only. If ESP's RC clock runs fast, recheck the external clock on wake.
    esp_sleep_enable_timer_wakeup((seconds+(armed ? 60 : 0))*1000000ULL);
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_deep_sleep_start();
}

void app_main(void) {
    setenv("TZ","JST-9",1);
    tzset();
    esp_log_level_set("wifi",ESP_LOG_WARN);
    uint64_t pins=esp_sleep_get_ext1_wakeup_status();
    bool timer=esp_sleep_get_wakeup_cause()==ESP_SLEEP_WAKEUP_TIMER;
    board_init();
    time_t now;
    bool valid=rtc_read(&now);
    if (valid) {
        struct timeval tv={.tv_sec=now};
        settimeofday(&tv,NULL);
    }
    const char *reason=pins&1 ? "BOOT" : pins&(1ULL<<ALARM) ?
        "RTC" : timer ? "timer" : "start";
    ESP_LOGI(TAG,"wake=%s retry=%d",reason,retry);
    if (timer && valid && armed_for>now && armed_for-now<=86400)
        sleep_until(armed_for,armed_for-now,true);

    esp_err_t err=nvs_flash_init();
    bool success=err==ESP_OK && update(&valid);
    if (err!=ESP_OK) ESP_LOGE(TAG,"NVS %s",esp_err_to_name(err));
    if (wifi_started) esp_wifi_stop();
    if (!valid || !rtc_read(&now)) {
        valid=false;
        now=time(NULL);
    }
    struct tm a;
    localtime_r(&now,&a);
    int seconds=delay_seconds(success,retry,CONFIG_PHOTO_MINUTES,
                              a.tm_hour*3600+a.tm_min*60+a.tm_sec);
    retry=!success;
    ESP_LOGI(TAG,"update=%s wake=%s",success ? "OK" : "FAILED",reason);
    sleep_until(now+seconds,seconds,valid);
}
