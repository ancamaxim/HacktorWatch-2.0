#include "imu.h"

#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/printk.h>

#define IMU_NODE DT_NODELABEL(lsm6dsl)

static const struct device *const imu_dev = DEVICE_DT_GET(IMU_NODE);

int imu_init(void)
{
	if (!device_is_ready(imu_dev)) {
		printk("IMU device not ready\n");
		return -ENODEV;
	}

	printk("IMU (LSM6DSL) ready\n");
	return 0;
}

int imu_read_accel(double *x, double *y, double *z)
{
	struct sensor_value accel[3];
	int ret;

	ret = sensor_sample_fetch(imu_dev);
	if (ret < 0) {
		return ret;
	}

	ret = sensor_channel_get(imu_dev, SENSOR_CHAN_ACCEL_XYZ, accel);
	if (ret < 0) {
		return ret;
	}

	*x = sensor_value_to_double(&accel[0]);
	*y = sensor_value_to_double(&accel[1]);
	*z = sensor_value_to_double(&accel[2]);

	return 0;
}

static int cmd_imu(const struct shell *sh, size_t argc, char **argv)
{
	double x, y, z;
	int ret;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	ret = imu_read_accel(&x, &y, &z);
	if (ret < 0) {
		shell_error(sh, "IMU read failed: %d", ret);
		return ret;
	}

	shell_print(sh, "Accel: X=%d.%02d Y=%d.%02d Z=%d.%02d m/s^2",
		    (int)x, abs((int)(x * 100) % 100),
		    (int)y, abs((int)(y * 100) % 100),
		    (int)z, abs((int)(z * 100) % 100));
	return 0;
}
SHELL_CMD_REGISTER(imu, NULL, "Read IMU accelerometer", cmd_imu);
