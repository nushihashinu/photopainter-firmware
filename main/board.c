/*
 * Copyright (c) 2025 Fabian Blatz <fabianblatz@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */
// Modified PCF85063A time/alarm routines from Zephyr for ESP-IDF, JST, 2000-2099.
#include "board.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include <string.h>

static i2c_master_dev_handle_t clock_dev, power_dev;
static const char *TAG="board";

static bool read_reg(i2c_master_dev_handle_t d,uint8_t reg,uint8_t *p,size_t n) {
    return d && i2c_master_transmit_receive(d,&reg,1,p,n,200)==ESP_OK;
}

static bool write_reg(i2c_master_dev_handle_t d,uint8_t reg,uint8_t val) {
    uint8_t data[]={reg,val};
    return d && i2c_master_transmit(d,data,sizeof data,200)==ESP_OK;
}

static bool update_power(uint8_t reg,uint8_t mask,uint8_t bits) {
    uint8_t val;
    return read_reg(power_dev,reg,&val,1) &&
           write_reg(power_dev,reg,(val&~mask)|bits);
}

bool panel_supply(bool enable) {
    if (enable && !update_power(0x95,31,28)) return false; // ALDO4 3.3V
    return update_power(0x90,8,enable ? 8 : 0);
}

bool low_battery(void) {
    uint8_t status[2],pct;
    if (!read_reg(power_dev,0,status,2) || !(status[0]&8) ||
        !read_reg(power_dev,0xa4,&pct,1) || pct>100) {
        ESP_LOGW(TAG,"battery unknown");
        return false;
    }
    bool charging=(status[1]>>5)==1;
    ESP_LOGI(TAG,"battery=%u%% charging=%d",pct,charging);
    return battery_mark(pct,charging);
}

void board_init(void) {
    i2c_master_bus_handle_t bus;
    i2c_master_bus_config_t cfg={.i2c_port=I2C_NUM_0,.sda_io_num=47,.scl_io_num=48,
        .clk_source=I2C_CLK_SRC_DEFAULT,.glitch_ignore_cnt=7};
    if (i2c_new_master_bus(&cfg,&bus)!=ESP_OK) return;
    i2c_device_config_t dev={.device_address=0x51,.scl_speed_hz=100000};
    uint8_t flags=0;
    if (i2c_master_bus_add_device(bus,&dev,&clock_dev)==ESP_OK) {
        if (read_reg(clock_dev,1,&flags,1)) ESP_LOGI(TAG,"RTC AF=%d",!!(flags&0x40));
        // Disable interrupts, clear AF, disable CLKOUT and countdown timer.
        if (!write_reg(clock_dev,1,7) || !write_reg(clock_dev,0x11,0) ||
            !write_reg(clock_dev,0,0)) clock_dev=NULL;
    }
    dev.device_address=0x34;
    uint8_t id;
    if (i2c_master_bus_add_device(bus,&dev,&power_dev)!=ESP_OK ||
        !read_reg(power_dev,3,&id,1) || id!=0x4a) {
        power_dev=NULL;
        ESP_LOGE(TAG,"AXP2101 unavailable");
        return;
    }
    if (!update_power(0x68,1,1) || !update_power(0x30,1,1) ||
        !update_power(0x18,8,8))
        ESP_LOGW(TAG,"battery measurement unavailable");
    panel_supply(false);
}

static uint8_t bcd(int v) { return (v/10)*16+v%10; }
static int dec(uint8_t v) { return (v>>4)*10+(v&15); }

bool rtc_read(time_t *t) {
    uint8_t r[7];
    if (!read_reg(clock_dev,4,r,7) || (r[0]&0x80)) return false;
    for (int i=0;i<7;i++) if ((r[i]&15)>9 || r[i]>0x99) return false;
    struct tm tm={.tm_sec=dec(r[0]),.tm_min=dec(r[1]),.tm_hour=dec(r[2]),
        .tm_mday=dec(r[3]),.tm_mon=dec(r[5])-1,.tm_year=100+dec(r[6])};
    if (tm.tm_year<124 || tm.tm_sec>59 || tm.tm_min>59 || tm.tm_hour>23 ||
        tm.tm_mday<1 || tm.tm_mon<0 || tm.tm_mon>11) return false;
    *t=mktime(&tm);
    return *t>0 && tm.tm_mday==dec(r[3]);
}

bool rtc_set(time_t t) {
    struct tm a;
    localtime_r(&t,&a);
    uint8_t data[]={4,bcd(a.tm_sec),bcd(a.tm_min),bcd(a.tm_hour),
        bcd(a.tm_mday),a.tm_wday,bcd(a.tm_mon+1),bcd(a.tm_year-100)};
    return clock_dev && a.tm_year>=124 && a.tm_year<200 &&
        i2c_master_transmit(clock_dev,data,sizeof data,200)==ESP_OK;
}

bool rtc_alarm(time_t t) {
    struct tm a;
    localtime_r(&t,&a);
    uint8_t data[]={0x0b,bcd(a.tm_sec),bcd(a.tm_min),bcd(a.tm_hour),
                    bcd(a.tm_mday),0x80}; // ignore weekday
    uint8_t verify[5];
    return clock_dev && i2c_master_transmit(clock_dev,data,sizeof data,200)==ESP_OK &&
        read_reg(clock_dev,0x0b,verify,5) && !memcmp(data+1,verify,5) &&
        write_reg(clock_dev,1,0x87);
}
