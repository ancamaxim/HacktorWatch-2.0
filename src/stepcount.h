#ifndef STEPCOUNT_H_
#define STEPCOUNT_H_

#include <stdint.h>

void stepcount_start(void);
uint32_t stepcount_get_steps(void);
uint32_t stepcount_get_distance_m(void);
uint32_t stepcount_get_calories(void);
void stepcount_reset(void);

#endif /* STEPCOUNT_H_ */
