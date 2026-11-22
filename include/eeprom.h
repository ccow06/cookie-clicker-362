#ifndef EEPROM_H
#define EEPROM_H

#include <stdint.h>
#include <stddef.h>

void eeprom_init(void);

int eeprom_read_byte(uint16_t address);

int eeprom_write_byte(uint16_t address, uint8_t data);

int eeprom_write_data(uint16_t address, const uint8_t* data, size_t num);

int eeprom_read_data(uint16_t address, uint8_t* data, size_t num);

int eeprom_write_buffer(uint16_t address, const uint8_t* data, size_t num);

#endif