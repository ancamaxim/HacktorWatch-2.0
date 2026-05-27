#include "haptics.h"

#include <zephyr/device.h>
#include <zephyr/drivers/haptics.h>
#include <zephyr/drivers/haptics/drv2605.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/printk.h>

#define HAPTICS_NODE DT_NODELABEL(drv2605)

static const struct device *const haptics_dev = DEVICE_DT_GET(HAPTICS_NODE);

int haptics_init(void)
{
	if (!device_is_ready(haptics_dev)) {
		printk("Haptics device not ready\n");
		return -ENODEV;
	}

	printk("Haptics (DRV2605) ready\n");
	return 0;
}

int haptics_buzz(void)
{
	struct drv2605_rom_data rom_data = {
		.trigger = DRV2605_MODE_INTERNAL_TRIGGER,
		.library = DRV2605_LIBRARY_LRA,
		.seq_regs = {1, 0, 0, 0, 0, 0, 0, 0},
		.overdrive_time = 0,
		.sustain_pos_time = 0,
		.sustain_neg_time = 0,
		.brake_time = 0,
	};
	union drv2605_config_data cfg = { .rom_data = &rom_data };
	int ret;

	ret = drv2605_haptic_config(haptics_dev, DRV2605_HAPTICS_SOURCE_ROM, &cfg);
	if (ret < 0) {
		return ret;
	}

	return haptics_start_output(haptics_dev);
}

static int cmd_buzz(const struct shell *sh, size_t argc, char **argv)
{
	int ret;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	ret = haptics_buzz();
	if (ret < 0) {
		shell_error(sh, "Haptics buzz failed: %d", ret);
		return ret;
	}

	shell_print(sh, "Buzz!");
	return 0;
}
SHELL_CMD_REGISTER(buzz, NULL, "Trigger haptic buzz", cmd_buzz);
