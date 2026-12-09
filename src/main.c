#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <hardware/gpio.h>
#include "pico/stdlib.h"
#include "hardware/timer.h"
#include "hardware/uart.h"
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "hardware/adc.h"
#include "hardware/pwm.h"
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "bignumber.h"
#include "eeprom.h"
#include "game_save.h"
#include "TFT_display.h"
#include "TFT_font.h"
#include "chardisp.h"
#include "PWM_soundeffects.h"

#define COOKIE_BUTTON_GPIO 23
#define BUTTON_INTERRUPT_TYPE GPIO_IRQ_EDGE_FALL
#define XAXIS_ADC_GPIO 40
#define YAXIS_ADC_GPIO 41
#define JOYSTICK_SEL_GPIO 42
#define RESET_GPIO 21
#define SAVE_GPIO 26
#define AUDIO_GPIO 36

#define NUM_BUILDINGS 8
// update_hz: how many times (per second) cookies should run updates
#define UPDATE_HZ 100
// ADC_hz: how many times (per second) ADC should run new trials (default: update_hz)
#define ADC_HZ UPDATE_HZ

// joystick_sensitivity: out of 4096, what value should the joystick reach to be considered a full "flick"
#define JOYSTICK_SENS 300
// joystick_buffer: how much additional room is afforded on the backswing, AKA when joystick is triggered one direction, how much
//                  room must it go the other direction to "un-trigger"
#define JOYSTICK_BUFF 300

// index_X_max: how many horizontal selections (i.e. slots for buy, buy10, sell, etc.) are there total
#define INDX_MAX 1
// index_Y_max: how many vertical selections (i.e. buildings, cookie, upgrade, etc.) are there total
#define INDY_MAX NUM_BUILDINGS-1

// (mult, and all other needed arrs) indices for each purchase (generator)
#define IDX_CLICKER 0
#define IDX_GRANDMA 1
#define IDX_FARM 2
#define IDX_MINE 3
#define IDX_FACTORY 4
#define IDX_BANK 5
#define IDX_TEMPLE 6
#define IDX_WIZARD 7
// cont for each gen ...

#define NUM_CLICK_UPG 6

// for testing
#define START_Q 0

#define TFT_TEXT_SPACING 20

void print_display();

const int Backlight_CTRL = 6;
const int RESET_gpio = 5;
const int DCRS_gpio = 4;

const int SPI_DISP_SCK = 2;
const int SPI_DISP_CSn = 17;
const int SPI_DISP_TX = 3;
const int SPI_DISP_RX = 16;

const int SPI_CDISP_SCK = 30; // Replace with your SCK pin number for the LCD/OLED display
const int SPI_CDISP_CSn = 25; // Replace with your CSn pin number for the LCD/OLED display
const int SPI_CDISP_TX = 27; // Replace with your TX pin number for the LCD/OLED display


int selector_line_num = 5;

// bro I gotta make them BIG NUMBERS
BigNumber cookies = {0,1}; // total num of cookies in "bank" idk **
BigNumber cookieQ = {0,1}; // cookie Queue, hahaha how clever
int num[NUM_BUILDINGS]; // number of each cookie generator purchased **
BigNumber baseCPS[NUM_BUILDINGS]; // num of cookies each cookie gen generates (per second)
BigNumber xtraCPS[NUM_BUILDINGS]; // extra CPS (from upgrades)
int numUpg[NUM_BUILDINGS]; // **
// double crossUpg[NUM_BUILDINGS]; // probably just grandmas
int numClickUpg = 0; // **
double clickUpg[NUM_CLICK_UPG] = {1.00, 1.01, 1.02, 1.05, 1.10, 1.15}; // click upgrades, for interfacing with numClickUpg
char expText[5] = {0x8, 0x8, 'M', 'B', 'T'};

uint64_t last_save_time;
uint64_t reset_press_start;
bool reset_triggered;
uint64_t last_display_time;

char building_names[NUM_BUILDINGS][16] = {
    "Clicker",
    "Grandma",
    "Farm",
    "Mine",
    "Factory",
    "Bank",
    "Temple",
    "Wizard"
};

BigNumber* bonusCPS = NULL; // extra CPS for cross-upgrades? (may not use?)
BigNumber totalCPS = {0,0}  ; // total CPS (may not use?)

BigNumber baseCost[NUM_BUILDINGS]; // base price of each building, to be scaled
BigNumber upgCost[NUM_BUILDINGS]; // base price of each upgrade, to be scaled

int selX = 0; // -1 if left, 0 if center, 1 if right (used for selections)
int selY = 0; // -1 if down, 0 if center, 1 if up (used for selections)
int selS = 0; // 1 if pressed, 0 if released (used for selections)
int indX = 0; // used for current selection
int indY = 0; // used for current selection

void init_arrays() {
    // num = calloc(NUM_BUILDINGS, sizeof(*num));
    // baseCPS = calloc(NUM_BUILDINGS, sizeof(*baseCPS));
    // xtraCPS = calloc(NUM_BUILDINGS, sizeof(*xtraCPS));
    // cookieQ = (BigNumber){2,9}; // test

    for (int i = 0; i < NUM_BUILDINGS; i++)
    {
        num[i] = START_Q;
        xtraCPS[i] = (BigNumber){0,0};
        numUpg[i] = 0;
    }
    // numUpg[0] = 10; // for testing
    baseCPS[IDX_CLICKER] = (BigNumber){0.1,0};
    baseCPS[IDX_GRANDMA] = (BigNumber){1,0};
    baseCPS[IDX_FARM] = (BigNumber){8,0};
    baseCPS[IDX_MINE] = (BigNumber){47,0};
    baseCPS[IDX_FACTORY] = (BigNumber){260,0};
    baseCPS[IDX_BANK] = (BigNumber){1400,0};
    baseCPS[IDX_TEMPLE] = (BigNumber){7800,0};
    baseCPS[IDX_WIZARD] = (BigNumber){44000,0};

    baseCost[IDX_CLICKER] = (BigNumber){15,0};
    baseCost[IDX_GRANDMA] = (BigNumber){100,0};
    baseCost[IDX_FARM] = (BigNumber){1100,0};
    baseCost[IDX_MINE] = (BigNumber){12000,0};
    baseCost[IDX_FACTORY] = (BigNumber){130000,0};
    baseCost[IDX_BANK] = (BigNumber){1.4,6};
    baseCost[IDX_TEMPLE] = (BigNumber){20,6};
    baseCost[IDX_WIZARD] = (BigNumber){330,6};
    
    for (int i = 0; i < NUM_BUILDINGS; i++)
    {
        upgCost[i] = (BigNumber){1, (2*i)+3};
    }

}

void update_TFT_row(int bdgSel) {
    char string[12] = "           ";
    if (indX == 0)
        snprintf(string, 12, "%-7s%4d", building_names[bdgSel], num[bdgSel]);
    if (indX == 1)
        snprintf(string, 12, "%-7s%4d", building_names[bdgSel], numUpg[bdgSel]);
    display_write_line(string, 5 - (bdgSel%4), TFT_TEXT_SPACING);
}

void updateCPS() {

    BigNumber temp;
    BigNumber temp2;
    totalCPS = (BigNumber){0,0};

    for (int i = 0; i < NUM_BUILDINGS; i++)
    {
        if (num[i])
        {
            multBN((BigNumber){num[i],0}, baseCPS[i], &temp);
            powToBN(2, numUpg[i], &temp2);
            multBN(temp, temp2, &temp);
            addBN(temp, xtraCPS[i], &temp);
            divBN(temp, (BigNumber){UPDATE_HZ,0}, &temp);
            addBN(totalCPS, temp, &totalCPS);
        }
    }
}

void purchase_upgrade() {
    BigNumber scaling;

    multBN(upgCost[indY], (BigNumber){1,numUpg[indY]*2}, &scaling);

    if (compBN(cookies, scaling) >= 0)
    {
        numUpg[indY]++;
        subBN(cookies, scaling, &cookies);
        sound_play(SFX_PURCHASE);
    }
    else
        sound_play(SFX_DENIED);
    updateCPS();
}

void purchase_building() {
    
    BigNumber scaling;
    // scaling is set to multiplicative value of 1.15 ^ nUpgrades
    powToBN(1.15, num[indY], &scaling);
    // scaling is set to the scaling value (1.15 ^ n) times base cost
    multBN(scaling, baseCost[indY], &scaling);

    if (compBN(cookies, scaling) >= 0)
    {
        num[indY] += 1;
        subBN(cookies, scaling, &cookies);
        sound_play(SFX_PURCHASE);
        update_TFT_row(indY);
    }
    else
        sound_play(SFX_DENIED);
    updateCPS();    
}

void isr_joystick_check() {
    timer0_hw->intr = 1u << 1;

    // channel 0 (x-axis)
    adc_hw->cs &= (0xffff0fff); // enable channel 0
    adc_hw->cs |= 0x4; // init single-shot conversion
    while((adc_hw->cs & 0x100) != 0x100); // wait until the ready bit is enabled
    uint16_t adcX_results = adc_hw->result & 0xffff;
    // channel 1 (y-axis)
    adc_hw->cs |= (1u << 12); // enable channel 1
    adc_hw->cs |= 0x4; // init single-shot conversion
    while((adc_hw->cs & 0x100) != 0x100); // wait until the ready bit is enabled
    uint16_t adcY_results = adc_hw->result & 0xffff;
    // channel 2 (sel) (because button interrupts DON'T WORK!!!!)
    adc_hw->cs &= (0xffff0fff); // clear channel
    adc_hw->cs |= (2u << 12); // enable channel 2
    adc_hw->cs |= 0x4; // init single-shot conversion
    while((adc_hw->cs & 0x100) != 0x100); // wait until the ready bit is enabled
    uint16_t adcS_results = adc_hw->result & 0xffff;


    // X movement
    /// when X is selected and is at far left or right (being triggered)
    if (selX)
    {
        if (adcX_results < (4096 - (JOYSTICK_SENS + JOYSTICK_BUFF)) && adcX_results > (JOYSTICK_SENS + JOYSTICK_BUFF))
        {
            selX = 0;
            print_display();
        }
    }
    // when X is not selected
    else 
    {
        if (adcX_results < JOYSTICK_SENS)
        {
            selX = -1;
            display_write_line("BUILDINGS", 1, 40);
        }
        else if (adcX_results > (4096 - JOYSTICK_SENS))
        {
            selX = 1;
            display_write_line("UPGRADES", 1, 40);
        }
        // else, keep at 0

        // do something with the selection
        indX += selX;
        if (indX < 0)
            indX = 0;
        else if (indX > INDX_MAX)
            indX = INDX_MAX;
        
        if (selX)
        {
            for (int i = (indY/4)*4; i < (indY/4+1)*4; i++)
            {
                update_TFT_row(i);
            }
        }
    }
    // Y movement
    if (selY)
    {
        if (adcY_results < (4096 - (JOYSTICK_SENS + JOYSTICK_BUFF)) && adcY_results > (JOYSTICK_SENS + JOYSTICK_BUFF))
        {
            selY = 0;
            print_display();
        }
    }
    else 
    {
        if (adcY_results < JOYSTICK_SENS)
        {
            selY = -1;
            line_set_selector(5 - (indY%4), false);
        }
        else if (adcY_results > (4096 - JOYSTICK_SENS))
        {
            selY = 1;
            line_set_selector(5 - (indY%4), false);
        }
        // else, keep at 0

        // do something WITH the selection
        indY += selY;
        if (indY < 0)
            indY = 0;
        else if (indY > INDY_MAX)
            indY = INDY_MAX;

        if (indY == 4 && selY == 1)
        {
            for (int i = 4; i < 8; i++)
            {
                update_TFT_row(i);
            }
        }
        else if (indY == 3 && selY == -1)
        {
            for (int i = 0; i < 4; i++)
            {
                update_TFT_row(i);
            }
        }

        if (selY)
            line_set_selector(5 - (indY%4), true);
        selector_line_num = 5 - (indY%4); 
        // if (selY) // if an update was made this cycle
        // {
        //     for (int i = 0; i < NUM_BUILDINGS; i++)
        //     {
        //         line_set_selector(selector_line_num, (i == indY));
        //     }
        //     printf("line: %d\n", selector_line_num);
        // }
    }
    if (selS)
    {
        if (adcS_results > JOYSTICK_SENS)
        {
            selS = 0;
            // printf("Released!\n");
            if (indX == 0)
                purchase_building();
            if (indX == 1)
                purchase_upgrade();
            print_display();
        }
    }
    else
    {
        if (adcS_results < JOYSTICK_SENS)
        {
            selS = 1;
            // printf("Pressed...\n");
        }
    }
    // printf("SELX: %d - SELY: %d\n", selX, selY); // for testing
    // printf("ADC-X: %d - ADX-Y: %d\n", adcX_results, adcY_results); // for testing
    // printf("%d\n", adcS_results);

    timer0_hw->alarm[1] = timer0_hw->timerawl + (1000000u / ADC_HZ);

    // building/upgrade
}

void init_adc_program() {

    adc_init();
    gpio_init(XAXIS_ADC_GPIO);
    gpio_init(YAXIS_ADC_GPIO);
    gpio_init(JOYSTICK_SEL_GPIO);

    resets_hw->reset = RESET_ADC; // reset ADC
    adc_hw->cs = ADC_CS_EN_BITS; // enable ADC

    gpio_set_function(XAXIS_ADC_GPIO, GPIO_FUNC_NULL);
    gpio_set_function(YAXIS_ADC_GPIO, GPIO_FUNC_NULL);
    gpio_set_function(JOYSTICK_SEL_GPIO, GPIO_FUNC_NULL);

    // enable timer0_1
    timer0_hw->inte |= 1u << 1;
    irq_set_exclusive_handler(TIMER0_IRQ_1, isr_joystick_check);
    irq_set_enabled(TIMER0_IRQ_1, true);

    nvic_hw->icpr[0] |= 1u << 1;
    nvic_hw->iser[0] |= 1u << 1;
    uint32_t temp = timer0_hw->timerawl + (1000000u / ADC_HZ) + 10u;
    timer0_hw->alarm[1] = temp; // 1M us = 1s, divided by updates per sec

    pads_bank0_hw->io[XAXIS_ADC_GPIO] = 0; // gpio_disable_pulls
    pads_bank0_hw->io[YAXIS_ADC_GPIO] = 0; // gpio_disable_pulls
    pads_bank0_hw->io[JOYSTICK_SEL_GPIO] = 0;

}

void init_spi_program() {

}


// updates cookieQ and adds to total cookie count, then resets cookieQ
void isr_cookie_update() {
    timer0_hw->intr = 1u;
    // gpio_acknowledge_irq(COOKIE_BUTTON_GPIO, BUTTON_INTERRUPT_TYPE)

    addBN(totalCPS, cookieQ, &cookieQ);
    addBN(cookies, cookieQ, &cookies);
    
    cookieQ = (BigNumber){0,0};
    // printf("cookie!\n");

    timer0_hw->alarm[0] = timer0_hw->timerawl + (1000000 / UPDATE_HZ); // 1M us = 1s, divided by updates per sec
}

void init_timer_irq() {
    timer0_hw->inte |= 1u;
    irq_set_exclusive_handler(TIMER0_IRQ_0, isr_cookie_update);
    irq_set_enabled(TIMER0_IRQ_0, true);

    nvic_hw->icpr[0] |= 1u;
    nvic_hw->iser[0] |= 1u;
    uint32_t temp = timer0_hw->timerawl + (1000000u / UPDATE_HZ);
    timer0_hw->alarm[0] = temp; // 1M us = 1s, divided by updates per sec
    // timer0_hw->armed = 1u;
}

void isr_button_click() {
    gpio_acknowledge_irq(COOKIE_BUTTON_GPIO, BUTTON_INTERRUPT_TYPE);
    // gpio_acknowledge_irq(JOYSTICK_SEL_GPIO, BUTTON_INTERRUPT_TYPE);
    BigNumber temp;
    BigNumber temp2;

    sound_play(SFX_CLICK);
    powToBN(2.0,numUpg[IDX_CLICKER],&temp2);
    multBN((BigNumber){clickUpg[numClickUpg], 0}, totalCPS, &temp);
    addBN(temp, temp2, &temp);
    addBN(cookieQ, temp, &cookieQ);
}

void init_buttonirq() {
    // turn on GPIO pin connected to cookie button, set function to SIO, direction input
    gpio_init(COOKIE_BUTTON_GPIO);
    gpio_set_function(COOKIE_BUTTON_GPIO, GPIO_FUNC_SIO);
    gpio_set_dir(COOKIE_BUTTON_GPIO, GPIO_IN);

    // // same thing as above but for joystick
    // gpio_init(JOYSTICK_SEL_GPIO);
    // gpio_set_function(JOYSTICK_SEL_GPIO, GPIO_FUNC_SIO);
    // gpio_set_dir(JOYSTICK_SEL_GPIO, GPIO_IN);

    // enable irq for button and set handler for 
    irq_set_exclusive_handler(IO_IRQ_BANK0, isr_button_click);
    gpio_set_irq_enabled(COOKIE_BUTTON_GPIO, BUTTON_INTERRUPT_TYPE, true);
    // gpio_set_irq_enabled(JOYSTICK_SEL_GPIO, BUTTON_INTERRUPT_TYPE, true);
    nvic_hw->iser[0] = (1 << 21);
}

// mostly for consolidated testing, generally nothing bad comes of simply printing to the console it's fine
void print_display() {
    
    char string1[17] = "                ";
    char string2[17] = "                ";
    if (cookies.exponent < 6)
        snprintf(string1, 17, "%-8d Cookies ", (int)cookies.mantissa);
    else
        snprintf(string1, 17, "%-6.2f %c Cookies ", cookies.mantissa, expText[cookies.exponent/3]);
    printf("CPS: %.1f\n", totalCPS.mantissa * UPDATE_HZ);
    // printf("Option (x,y): %d, %d\n", indX, indY);
    BigNumber scaling;

    if (time_us_64() - last_save_time >= 1000000ull)
    {
        if (indX == 0)
        {
            // scaling is set to multiplicative value of 1.15 ^ nUpgrades
            powToBN(1.15, num[indY], &scaling);
            // scaling is set to the scaling value (1.15 ^ n) times base cost
            multBN(scaling, baseCost[indY], &scaling);
            if (scaling.exponent < 6)
                snprintf(string2, 17,"Cost: %d Cookies",(int)scaling.mantissa);
                // printf("Cost: %d %c Cookies\n", (int)scaling.mantissa, expText[scaling.exponent/3]);
            else
                snprintf(string2, 17, "Cost: %.2f %c Cookies", scaling.mantissa, expText[scaling.exponent/3]);
        }
        else if (indX == 1)
        {
            multBN(upgCost[indY], (BigNumber){1,numUpg[indY]*2}, &scaling);
            if (scaling.exponent < 6)
                snprintf(string2, 17,"UCst: %d Cookies",(int)scaling.mantissa);
                // printf("Cost: %d %c Cookies\n", (int)scaling.mantissa, expText[scaling.exponent/3]);
            else
                snprintf(string2, 17,"UCst: %.2f %c Cookies\n", scaling.mantissa, expText[scaling.exponent/3]);
            //printf("Cost: %.2f %c Cookies\n", scaling.mantissa, expText[scaling.exponent/3]);
            // printf("Upgrade ");
        }
    }
    else
    {
        if (reset_triggered)
            snprintf(string2, 17, "  GAME   RESET  ");
        else
            snprintf(string2, 17, "  GAME   SAVED  ");
    }
    // printf("Selection: %s\n", building_names[indY]);
    
    // printf("Num: %d %d %d %d\n", num[0], num[1], num[2], num[3]);

    string1[16] = '\0';
    string2[16] = '\0';
    cd_display1(string1);
    cd_display2(string2);
    // display_write_line("Clicker", 1);
    // display_write_line("Clicker", 1);
    // display_write_line("Clicker", 1);


    // --- TFT ---

}

void capture_game_state(GameState* state) {
    uint32_t irq_state = save_and_disable_interrupts();
    state->cookie_mantissa = cookies.mantissa;
    state->cookie_exponent = cookies.exponent;

    for (int i = 0; i < NUM_BUILDINGS; i++) {
        state->cookie_gens[i] = num[i];
        state->upgrades[i] = numUpg[i];
    }

    state->click_upgrade = numClickUpg;
    restore_interrupts(irq_state);
}

void init_reset_button() {
    gpio_init(RESET_GPIO);
    gpio_set_dir(RESET_GPIO, GPIO_IN);
}

void init_save_button() {
    gpio_init(SAVE_GPIO);
    gpio_set_dir(SAVE_GPIO, GPIO_IN);
}

int main () {
    // gotta
    stdio_init_all();

    
    // maybe loading happens here? no idea how EEPROM works

    
    // a bunch of inits down here
    init_arrays();
        // init SPI
    display_init();
    init_chardisp_pins();
    cd_init();
        // init I2C
    eeprom_init();
    init_reset_button();
    init_save_button();
    GameState loaded_state = {0};

    if (load_game(&loaded_state) == 0) {
        printf("Saved game found!\n");
        cookies.mantissa = loaded_state.cookie_mantissa;
        cookies.exponent = loaded_state.cookie_exponent;
        for (int i = 0; i < NUM_BUILDINGS; i++) {
            num[i] = loaded_state.cookie_gens[i];
            numUpg[i] = loaded_state.upgrades[i];
        }
        if (loaded_state.click_upgrade < NUM_CLICK_UPG) {
            numClickUpg = loaded_state.click_upgrade;
        }
    }
    else {
        printf("No valid save found. Starting new game.\n");
    }

    updateCPS();
        // init interrupts
    init_timer_irq();
    init_buttonirq();
        // init PWM/sound stuff
    sound_init(AUDIO_GPIO);
        // init ADC
    init_adc_program();
    
    for (int i = 0; i < 4; i++)
        update_TFT_row(i);

    // display_write_line("Clicker   0", 5);
    // display_write_line("Grandma   0", 4);
    // display_write_line("Farm      0", 3);
    // display_write_line("Mine      0", 2);
    display_write_line("BUILDINGS", 1, 40);
    line_set_selector(5, true);
    display_set_backlight(true);

    // main loop
        // update cookies (maybe put on interrupt?)
            // separate func for click?
        // update display
    last_save_time = time_us_64();
    reset_press_start = 0;
    reset_triggered = false;
    last_display_time = time_us_64();


    for (;;) {
        if (time_us_64() - last_display_time >= 100000ULL) {
            updateCPS();
            print_display();
            last_display_time = time_us_64();
        }

        if(time_us_64() - last_save_time >= 30000000ULL) {
            GameState current_state;
            capture_game_state(&current_state);
            if (save_game(&current_state) == 0) {
                printf("Game autosaved successfully!\n");
            }
            else {
                printf("ERROR: Game autosave failed!\n");
            }
            last_save_time = time_us_64();
        }

        if (gpio_get(RESET_GPIO)) {
            if (reset_press_start == 0) {
                reset_press_start = time_us_64();
            }
            else if (!reset_triggered &&
                    time_us_64() - reset_press_start >= 3000000ULL) {
                reset_triggered = true;
                if(eeprom_write_byte(0x0100, 0x00) == 0) {
                    uint32_t irq_state = save_and_disable_interrupts();
                    init_arrays();
                    cookies = (BigNumber){0, 1};
                    cookieQ = (BigNumber){0, 1};
                    totalCPS = (BigNumber){0, 0};
                    numClickUpg = 0;
                    restore_interrupts(irq_state);
                    last_save_time = time_us_64();
                    display_write_line("Clicker   0", 5, TFT_TEXT_SPACING);
                    display_write_line("Grandma   0", 4, TFT_TEXT_SPACING);
                    display_write_line("Farm      0", 3, TFT_TEXT_SPACING);
                    display_write_line("Mine      0", 2, TFT_TEXT_SPACING);
                    printf("Game reset successfully!\n");
                }
                else {
                    printf("ERROR: EEPROM reset failed!\n");
                }
            }
        }
        else {
            reset_press_start = 0;
            reset_triggered = false;
        }

        if (gpio_get(SAVE_GPIO))
        {
            if (time_us_64() - last_save_time >= 1000000ULL)
            {
                GameState current_state;
                capture_game_state(&current_state);
                if (save_game(&current_state) == 0) {
                    printf("Game saved successfully!\n");
                }
                else {
                    printf("ERROR: Game save failed!\n");
                }
                last_save_time = time_us_64();
            }
        }
        

        sleep_ms(50);
    }
}