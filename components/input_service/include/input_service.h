#pragma once

/* Call once after board_i2c_init() and app_bus_init(); startup errors fail fast. */
void input_service_start(void);
