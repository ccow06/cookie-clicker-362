#include "game_save.h"
#include "eeprom.h"
#include <stdint.h>
#include <string.h>

#define SAVE_ADDRESS 0x0100

int save_game(const GameState* state) {
    if (state == NULL) {
        return -1;
    }
    uint8_t save_data[51+32];
    save_data[0] = 'C'; save_data[1] = 'C';
    save_data[82] = 0;
    uint64_t mantissa_bits;
    memcpy(&mantissa_bits, &state->cookie_mantissa, sizeof(mantissa_bits));
    for (int i = 0; i < 8; i++) {
        save_data[i+2] = (mantissa_bits >> (56 - 8 * i)) & 0xFF; // 2 - 9
    }
    for (int i = 0; i < 4; i++) {
        save_data[i+10] = (state->cookie_exponent >> (24 - 8 * i)) & 0xFF; // 10 - 13
    }
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 4; j++) { // 14 - 29
            save_data[4 * (i + 1) + j + 10] = (state->cookie_gens[i] >> (24 - 8 * j)) & 0xFF;
        }
    }
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 4; j++) { // 30 - 45
            save_data[4 * (i + 1) + j + 42] = (state->upgrades[i] >> (24 - 8 * j)) & 0xFF;
        }
    }
    for (int i = 0; i < 4; i++) {
        save_data[i+78] = (state->click_upgrade >> (24 - 8 * i)) & 0xFF; // 46 - 49
    }
    for (int i = 2; i < 50; i++) {
        save_data[82] += save_data[i];
    }
    return eeprom_write_buffer(SAVE_ADDRESS, save_data, 51+32);
}

int load_game(GameState* state) {
    if (state == NULL) {
        return -1;
    }
    uint8_t saved_data[83];
    if (eeprom_read_data(SAVE_ADDRESS, saved_data, 83) != 0) {
        return -1;
    }
    if (saved_data[0] != 'C' || saved_data[1] != 'C') {
        return -1;
    }
    uint8_t checksum = 0;
    for (int i = 2; i < 50+32; i++) {
        checksum += saved_data[i];
    }
    if (saved_data[82] != checksum) {
        return -1;
    }
    memset(state, 0, sizeof(*state));
     uint64_t mantissa_bits = 0;
     for (int i = 0; i < 8; i++) {
        mantissa_bits |= ((uint64_t)saved_data[i+2] << (56 - 8 * i)); // 2 - 9
    }
    memcpy(&state->cookie_mantissa, &mantissa_bits, sizeof(state->cookie_mantissa));
    for (int i = 0; i < 4; i++) {
        state->cookie_exponent |= ((uint32_t)saved_data[i+10] << (24 - 8 * i)); // 10 - 13
    }
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 4; j++) { // 14 - 29
            state->cookie_gens[i] |= ((uint32_t)saved_data[4 * (i + 1) + j + 10] << (24 - 8 * j));
        }
    }
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 4; j++) { // 30 - 45
            state->upgrades[i] |= ((uint32_t)saved_data[4 * (i + 1) + j + 42] << (24 - 8 * j));
        }
    }
    for (int i = 0; i < 4; i++) {
        state->click_upgrade |= ((uint32_t)saved_data[i+78] << (24 - 8 * i)); // 46 - 49
    }
    return 0;
}