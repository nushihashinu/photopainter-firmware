/*****************************************************************************
* | File        :   EPD_7in3e.c
* | Author      :   Waveshare team
* | Function    :   7.3inch e-Paper (F) Driver
* | Info        :
*----------------
* | This version:   V1.0
* | Date        :   2022-10-20
* | Info        :
* -----------------------------------------------------------------------------
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documnetation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to  whom the Software is
# furished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS OR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
# THE SOFTWARE.
#
******************************************************************************/
// Adapted from Waveshare EPD_7in3e.c for ESP-IDF, with bounded waits.
#include "board.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

enum { DC=8, CS=9, CLK=10, MOSI=11, RST=12, BUSY=13 };
static spi_device_handle_t spi;

static bool ready(void) {
    int64_t end=esp_timer_get_time()+60000000;
    vTaskDelay(pdMS_TO_TICKS(20));
    while (!gpio_get_level(BUSY)) {
        if (esp_timer_get_time()>=end) return false;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return true;
}

static bool send_bytes(int data, const uint8_t *p, size_t size) {
    spi_transaction_t tr={.length=size*8, .tx_buffer=p};
    gpio_set_level(DC,data);
    return spi_device_transmit(spi,&tr)==ESP_OK;
}

#define CMD(...) do { const uint8_t a[]={__VA_ARGS__}; \
    if (!send_bytes(0,a,1) || (sizeof a>1 && !send_bytes(1,a+1,sizeof a-1))) \
        return false; } while (0)

static bool refresh(const uint8_t *frame) {
    gpio_set_level(RST,1);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(RST,0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(RST,1);
    if (!ready()) return false;
    vTaskDelay(pdMS_TO_TICKS(50));
    CMD(0xaa,0x49,0x55,0x20,0x08,0x09,0x18);
    CMD(1,0x3f);
    CMD(0,0x5f,0x69);
    CMD(3,0,0x54,0,0x44);
    CMD(5,0x40,0x1f,0x1f,0x2c);
    CMD(6,0x6f,0x1f,0x17,0x49);
    CMD(8,0x6f,0x1f,0x1f,0x22);
    CMD(0x30,3);
    CMD(0x50,0x3f);
    CMD(0x60,2,0);
    CMD(0x61,3,0x20,1,0xe0);
    CMD(0x84,1);
    CMD(0xe3,0x2f);
    CMD(4);
    if (!ready()) return false;
    CMD(0x10);
    for (int i=0;i<FRAME_BYTES;i+=400) {
        if (!send_bytes(1,frame+i,400)) return false;
    }
    CMD(4);
    if (!ready()) return false;
    CMD(6,0x6f,0x1f,0x17,0x49);
    CMD(0x12,0);
    if (!ready()) return false;
    CMD(2,0);
    if (!ready()) return false;
    CMD(7,0xa5);
    vTaskDelay(pdMS_TO_TICKS(100));
    return true;
}

bool display(const uint8_t *frame) {
    spi_bus_config_t bus={.mosi_io_num=MOSI,.miso_io_num=-1,.sclk_io_num=CLK,
        .quadwp_io_num=-1,.quadhd_io_num=-1};
    spi_device_interface_config_t dev={.clock_speed_hz=4000000,.spics_io_num=CS,.queue_size=1};
    gpio_config_t out={.pin_bit_mask=(1ULL<<DC)|(1ULL<<RST),.mode=GPIO_MODE_OUTPUT};
    gpio_config_t in={.pin_bit_mask=1ULL<<BUSY,.mode=GPIO_MODE_INPUT};
    if (!panel_supply(true)) return false;
    vTaskDelay(pdMS_TO_TICKS(200));
    bool ok=false;
    if (gpio_config(&out)==ESP_OK && gpio_config(&in)==ESP_OK &&
        spi_bus_initialize(SPI2_HOST,&bus,SPI_DMA_CH_AUTO)==ESP_OK) {
        if (spi_bus_add_device(SPI2_HOST,&dev,&spi)==ESP_OK) {
            ok=refresh(frame);
            spi_bus_remove_device(spi);
        }
        spi_bus_free(SPI2_HOST);
    }
    for (int pin=DC;pin<=BUSY;pin++) gpio_set_direction(pin,GPIO_MODE_DISABLE);
    panel_supply(false);
    return ok;
}
