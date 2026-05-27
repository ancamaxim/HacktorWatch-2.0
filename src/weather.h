#ifndef WEATHER_H_
#define WEATHER_H_

#include <stdbool.h>
#include <stdint.h>

int weather_ble_init(void);

/* Get last received weather data */
const char *weather_get_condition(void);
int weather_get_temp(void);
bool weather_has_data(void);

#endif /* WEATHER_H_ */
