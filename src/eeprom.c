#include <stdint.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include "eeprom.h"

#define I2C_SDA 28
#define I2C_SCL 29

void eeprom_init() {
    i2c_init(i2c0, 100000);
    gpio_set_function(I2C_SDA, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL, GPIO_FUNC_I2C);
}

int eeprom_write_buffer(uint16_t address, const uint8_t* data, size_t num) {
    if (address > 0x0FFF || data == NULL) {
        return -1;
    }
    if (num == 0 || num > 0x1000 - address) {
        return -1;
    }
    size_t remaining = num;
    size_t offset = 0;
    while (remaining != 0) {
        size_t page_left = 32 - (address % 32);
        size_t chunk;
        if (remaining < page_left) {
            chunk = remaining;
        }
        else {
            chunk = page_left;
        }
        if (eeprom_write_data(address, data + offset, chunk) != 0) {
            return -1;
        }
        remaining = remaining - chunk;
        offset = offset + chunk;
        address = address + chunk;
    }
    return 0;
}

int eeprom_read_data(uint16_t address, uint8_t* data, size_t num) {
    if (address > 0x0FFF || data == NULL) {
        return -1;
    }
    if (num == 0 || num > 0x1000 - address) {
        return -1;
    }
    uint8_t addr_bytes[2];
    addr_bytes[0] = address >> 8;
    addr_bytes[1] = address & 0x00FF;
    if (i2c_write_blocking(i2c0, 0x50, addr_bytes, 2, true) != 2) {
        return -1;
    }
    if (i2c_read_blocking(i2c0, 0x50, data, num, false) != num) {
        return -1;
    }
    return 0;
}

int eeprom_write_data(uint16_t address, const uint8_t* data, size_t num) {
    if (address > 0x0FFF || data == NULL) {
        return -1;
    }
    if (num == 0 || num > 32 || num > 32 - (address % 32)) {
        return -1;
    }
    uint8_t trans_buff[34];
    trans_buff[0] = address >> 8;
    trans_buff[1] = address & 0x00FF;
    for (size_t i = 0; i < num; i++) {
        trans_buff[i + 2] = data[i];
    }
    if (i2c_write_blocking(i2c0, 0x50, trans_buff, num + 2, false) != num + 2) {
        return -1;
    }
    sleep_ms(5);
    return 0;
}

int eeprom_read_byte(uint16_t address) {
    if (address > 0x0FFF) {
        return -1;
    }
    uint8_t bytes[2];
    bytes[0] = address >> 8;
    bytes[1] = address & 0x00FF;
    if (i2c_write_blocking(i2c0, 0x50, bytes, 2, true) != 2) {
        return -1;
    }
    uint8_t byte_read;
    if (i2c_read_blocking(i2c0, 0x50, &byte_read, 1, false) != 1) {
        return -1;
    }
    return byte_read;
}

int eeprom_write_byte(uint16_t address, uint8_t data) {
    if (address > 0x0FFF) {
        return -1;
    }
    uint8_t bytes[3];
    bytes[0] = address >> 8;
    bytes[1] = address & 0x00FF;
    bytes[2] = data;
    if (i2c_write_blocking(i2c0, 0x50, bytes, 3, false) != 3) {
        return -1;
    }
    sleep_ms(5);
    return 0;
}
