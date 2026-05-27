#ifndef BATTERY_H_
#define BATTERY_H_

#include <stdint.h>

int battery_init(void);
int battery_read_soc(uint8_t *soc_pct);
int battery_read_voltage(int *voltage_mv);

#endif /* BATTERY_H_ */
