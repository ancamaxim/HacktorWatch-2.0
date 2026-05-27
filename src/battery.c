#include "battery.h"

#include <zephyr/device.h>
#include <zephyr/drivers/fuel_gauge.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/printk.h>

#define FUEL_GAUGE_NODE DT_NODELABEL(max17048)

static const struct device *const fg_dev = DEVICE_DT_GET(FUEL_GAUGE_NODE);

int battery_init(void)
{
	if (!device_is_ready(fg_dev)) {
		printk("Fuel gauge device not ready\n");
		return -ENODEV;
	}

	printk("Fuel gauge (MAX17048) ready\n");
	return 0;
}

int battery_read_soc(uint8_t *soc_pct)
{
	union fuel_gauge_prop_val val;
	int ret;

	ret = fuel_gauge_get_prop(fg_dev, FUEL_GAUGE_RELATIVE_STATE_OF_CHARGE, &val);
	if (ret < 0) {
		return ret;
	}

	*soc_pct = val.relative_state_of_charge;
	return 0;
}

int battery_read_voltage(int *voltage_mv)
{
	union fuel_gauge_prop_val val;
	int ret;

	ret = fuel_gauge_get_prop(fg_dev, FUEL_GAUGE_VOLTAGE, &val);
	if (ret < 0) {
		return ret;
	}

	*voltage_mv = val.voltage / 1000;
	return 0;
}

static int cmd_battery(const struct shell *sh, size_t argc, char **argv)
{
	uint8_t soc;
	int voltage_mv;
	int ret;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	ret = battery_read_soc(&soc);
	if (ret < 0) {
		shell_error(sh, "SOC read failed: %d", ret);
		return ret;
	}

	ret = battery_read_voltage(&voltage_mv);
	if (ret < 0) {
		shell_error(sh, "Voltage read failed: %d", ret);
		return ret;
	}

	shell_print(sh, "Battery: %u%% (%d mV)", soc, voltage_mv);
	return 0;
}
SHELL_CMD_REGISTER(battery, NULL, "Read battery status", cmd_battery);
