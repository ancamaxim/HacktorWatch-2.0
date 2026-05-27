#include "panel.h"
#include "imu.h"
#include "battery.h"
#include "haptics.h"
#include "stepcount.h"
#include "weather.h"

int main(void)
{
	imu_init();
	battery_init();
	haptics_init();
	stepcount_start();
	weather_ble_init();

	return panel_run();
}
