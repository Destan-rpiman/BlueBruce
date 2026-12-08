#ifndef BRUCE_HAL_INPUTS_BUTTONS_H
#define BRUCE_HAL_INPUTS_BUTTONS_H

#include "../device.h"
#include <carousel_input.h>

// Only the main carousel opts in. Legacy single/double/hold handlers stay intact elsewhere.
bool hal_buttons_carousel_begin(int count, int index, uint32_t enabled);
void hal_buttons_carousel_end();
bool hal_buttons_carousel_active();
bool hal_buttons_carousel_sampling();
bool hal_buttons_carousel_pending();
carousel_input::Event hal_buttons_carousel_take();
void hal_buttons_carousel_sync(int index);

void hal_buttons_init(const DeviceButtons &cfg, uint8_t count);

void hal_buttons_poll_1(const DeviceButtons &cfg);

void hal_buttons_init_2(const DeviceButtons &cfg, uint16_t long_press_ms = 600);

void hal_buttons_poll_2();

void hal_buttons_poll_3(const DeviceButtons &cfg);

void hal_buttons_poll_5(const DeviceButtons &cfg);

void hal_buttons_poll_6(const DeviceButtons &cfg, bool esc_on_combo_too = false);

#endif
