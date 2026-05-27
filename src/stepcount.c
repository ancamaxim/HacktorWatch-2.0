#include "stepcount.h"

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/printk.h>

/*
 * Hardware pedometer using LSM6DSL embedded step counter.
 *
 * The LSM6DSL has a built-in pedometer that runs autonomously in hardware.
 * We enable it by setting the appropriate bits in CTRL10_C and TAP_CFG,
 * then periodically read the 16-bit step count from registers 0x4B/0x4C.
 *
 * The step detector interrupt is routed to INT1 (GPIO17) so we can also
 * react to each step event if needed.
 *
 * Register setup:
 *   CTRL10_C (0x19): FUNC_EN=1, PEDO_EN=1  — enable embedded funcs + pedometer
 *   TAP_CFG  (0x58): INTERRUPTS_ENABLE=1    — master interrupt enable
 *   INT1_CTRL(0x0D): STEP_DETECTOR=1        — route step event to INT1
 */

#include "lsm6dsl/lsm6dsl.h"

#define IMU_NODE DT_NODELABEL(lsm6dsl)

/* LSM6DSL register addresses and masks from the driver header */
#define REG_INT1_CTRL       0x0D
#define REG_CTRL10_C        0x19
#define REG_STEP_COUNTER_L  0x4B
#define REG_STEP_COUNTER_H  0x4C
#define REG_FUNC_SRC1       0x53
#define REG_TAP_CFG         0x58

#define MASK_PEDO_EN        BIT(4)
#define MASK_FUNC_EN        BIT(2)
#define MASK_PEDO_RST       BIT(1)
#define MASK_INT_ENABLE     BIT(7)
#define MASK_STEP_DETECTOR  BIT(7)
#define MASK_STEP_DETECTED  BIT(4)

/* Distance and calorie constants */
#define STRIDE_M            0.75
#define CALORIES_PER_STEP   0.04

/* Polling interval for reading hw step counter */
#define POLL_INTERVAL_MS    500

static const struct device *const imu_dev = DEVICE_DT_GET(IMU_NODE);
static volatile uint32_t step_offset;  /* subtracted on reset */
static volatile uint32_t hw_steps;     /* last read from hardware */

/* Thread stack and object */
#define STEP_STACK_SIZE 1024
#define STEP_PRIORITY   5
K_THREAD_STACK_DEFINE(step_stack, STEP_STACK_SIZE);
static struct k_thread step_thread_data;

static int reg_read(uint8_t reg, uint8_t *val)
{
	struct lsm6dsl_data *data = imu_dev->data;

	return data->hw_tf->read_reg(imu_dev, reg, val);
}

static int reg_update(uint8_t reg, uint8_t mask, uint8_t val)
{
	struct lsm6dsl_data *data = imu_dev->data;

	return data->hw_tf->update_reg(imu_dev, reg, mask, val);
}

static int pedometer_enable(void)
{
	int ret;

	/* Enable embedded functions */
	ret = reg_update(REG_CTRL10_C, MASK_FUNC_EN, MASK_FUNC_EN);
	if (ret < 0) {
		printk("Failed to enable embedded functions: %d\n", ret);
		return ret;
	}

	/* Enable pedometer */
	ret = reg_update(REG_CTRL10_C, MASK_PEDO_EN, MASK_PEDO_EN);
	if (ret < 0) {
		printk("Failed to enable pedometer: %d\n", ret);
		return ret;
	}

	/* Enable master interrupt routing */
	ret = reg_update(REG_TAP_CFG, MASK_INT_ENABLE, MASK_INT_ENABLE);
	if (ret < 0) {
		printk("Failed to enable interrupts: %d\n", ret);
		return ret;
	}

	/* Route step detector to INT1 */
	ret = reg_update(REG_INT1_CTRL, MASK_STEP_DETECTOR, MASK_STEP_DETECTOR);
	if (ret < 0) {
		printk("Failed to route step interrupt: %d\n", ret);
		return ret;
	}

	printk("LSM6DSL hardware pedometer enabled\n");
	return 0;
}

static uint16_t pedometer_read(void)
{
	uint8_t lo, hi;

	if (reg_read(REG_STEP_COUNTER_L, &lo) < 0) {
		return 0;
	}
	if (reg_read(REG_STEP_COUNTER_H, &hi) < 0) {
		return 0;
	}

	return (uint16_t)((hi << 8) | lo);
}

static void pedometer_reset_hw(void)
{
	reg_update(REG_CTRL10_C, MASK_PEDO_RST, MASK_PEDO_RST);
	/* The reset bit auto-clears, but give it a moment */
	k_sleep(K_MSEC(10));
}

static void step_thread_fn(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	while (1) {
		hw_steps = pedometer_read();
		k_sleep(K_MSEC(POLL_INTERVAL_MS));
	}
}

void stepcount_start(void)
{
	if (!device_is_ready(imu_dev)) {
		printk("IMU not ready, step counter disabled\n");
		return;
	}

	if (pedometer_enable() < 0) {
		return;
	}

	/* Reset must happen after embedded functions are enabled */
	pedometer_reset_hw();
	step_offset = 0;
	hw_steps = 0;

	k_thread_create(&step_thread_data, step_stack,
			K_THREAD_STACK_SIZEOF(step_stack),
			step_thread_fn, NULL, NULL, NULL,
			STEP_PRIORITY, 0, K_NO_WAIT);

	printk("Step counter started (hardware pedometer)\n");
}

uint32_t stepcount_get_steps(void)
{
	uint32_t s = hw_steps;

	return s > step_offset ? s - step_offset : 0;
}

uint32_t stepcount_get_distance_m(void)
{
	return (uint32_t)(stepcount_get_steps() * STRIDE_M);
}

uint32_t stepcount_get_calories(void)
{
	return (uint32_t)(stepcount_get_steps() * CALORIES_PER_STEP);
}

void stepcount_reset(void)
{
	pedometer_reset_hw();
	step_offset = 0;
	hw_steps = 0;
}

static int cmd_steps(const struct shell *sh, size_t argc, char **argv)
{
	uint8_t src;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	uint32_t steps = stepcount_get_steps();
	uint32_t dist = stepcount_get_distance_m();
	uint32_t cal = stepcount_get_calories();

	shell_print(sh, "Steps: %u  Distance: %u m  Calories: %u kcal",
		    steps, dist, cal);

	/* Show raw hardware state */
	shell_print(sh, "HW step register: %u", (unsigned)hw_steps);

	if (reg_read(REG_FUNC_SRC1, &src) == 0) {
		shell_print(sh, "FUNC_SRC1: 0x%02x (step_detected=%u)",
			    src, (src & MASK_STEP_DETECTED) ? 1 : 0);
	}

	return 0;
}
SHELL_CMD_REGISTER(steps, NULL, "Show step counter stats", cmd_steps);

static int cmd_steps_reset(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	stepcount_reset();
	shell_print(sh, "Step counter reset");
	return 0;
}
SHELL_CMD_REGISTER(steps_reset, NULL, "Reset step counter", cmd_steps_reset);
