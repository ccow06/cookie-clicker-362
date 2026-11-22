#ifndef GAME_SAVE_H
#define GAME_SAVE_H

#include <stdint.h>

typedef struct {
    double cookie_mantissa;
    uint32_t cookie_exponent;
    uint32_t cookie_gens[4];
    uint32_t upgrades[4];
    uint32_t click_upgrade;
}GameState;

int save_game(const GameState* state);

int load_game(GameState* state);

#endif