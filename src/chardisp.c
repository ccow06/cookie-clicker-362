#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "chardisp.h"

// Make sure to set these in main.c
extern const int SPI_CDISP_SCK; extern const int SPI_CDISP_CSn; extern const int SPI_CDISP_TX;

/***************************************************************** */

// "chardisp" stands for character display, which can be an LCD or OLED
void init_chardisp_pins() {
    // fill in
    spi_init(spi1, 10000);
    spi_set_format(spi1, 9, 0, 0, SPI_MSB_FIRST);
    gpio_set_function(SPI_CDISP_CSn, GPIO_FUNC_SPI); // inits pin 25 to CSn
    gpio_set_function(SPI_CDISP_SCK, GPIO_FUNC_SPI); // inits pin 26 to SCK
    gpio_set_function(SPI_CDISP_TX, GPIO_FUNC_SPI); // inits pin 27 to TX
}

void send_spi_cmd(spi_inst_t* spi, uint16_t value) {
    // fill in
    while (spi_is_busy(spi))
        tight_loop_contents();
    spi1_hw->dr = value;
}

void send_spi_data(spi_inst_t* spi, uint16_t value) {
    // fill in
    send_spi_cmd(spi, value | 0x100);
}

void cd_init() {
    // fill in
    sleep_ms(1);
    // peform function set cmd:
    //     8-bit interface
    //     2 line display mode
    //     11 dots/char
    send_spi_cmd(spi1, 0x3F);
    sleep_ms(40);
    // Display On/Off cmd (turn on display, turn off cursor, turn off cursor blink)
    send_spi_cmd(spi1, 0x0C);
    sleep_ms(40);
    // Clear Display cmd
    send_spi_cmd(spi1, 0x01);
    sleep_ms(2);
    // Entry Mode Set cmd (move cursor to right and incrememnt DDRAM by 1, do not shift display)
    send_spi_cmd(spi1, 0x06);
    sleep_ms(40);
}

void cd_display1(const char *str) {
    // fill in
    send_spi_cmd(spi1, 0x02);
    for (int i = 0; i < 16; i++)
    {
        send_spi_data(spi1, str[i]);
    }
}

void cd_display2(const char *str) {
    // fill in
    send_spi_cmd(spi1, 0x02);
    send_spi_cmd(spi1, 0x80 | 0x40); // DDRAM address = 2nd line
    for (int i = 0; i < 16; i++)
    {
        send_spi_data(spi1, str[i]);
    }
}

/***************************************************************** */