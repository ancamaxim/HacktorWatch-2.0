#include "panel.h"
#include "ui.h"

#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/printk.h>
#include <lvgl.h>
#include <lvgl_zephyr.h>

#define DISPLAY_NODE DT_CHOSEN(zephyr_display)
#define BACKLIGHT_NODE DT_NODELABEL(lcd_backlight)
#define TOUCH_NODE DT_CHOSEN(zephyr_touch)
#define DISPLAY_WIDTH DT_PROP(DISPLAY_NODE, width)
#define DISPLAY_HEIGHT DT_PROP(DISPLAY_NODE, height)
static const struct gpio_dt_spec lcd_backlight = GPIO_DT_SPEC_GET(BACKLIGHT_NODE, gpios);
static const struct device *const touch_dev = DEVICE_DT_GET(TOUCH_NODE);

static atomic_t touch_x;
static atomic_t touch_y;
static atomic_t touch_pressed;
static atomic_t touch_dirty;

static struct display_capabilities display_cap = {
	.x_resolution = DISPLAY_WIDTH,
	.y_resolution = DISPLAY_HEIGHT,
	.current_orientation = DISPLAY_ORIENTATION_NORMAL,
};

/* UI update counter — refresh fitness data every ~1 second */
static uint32_t ui_update_counter;

/* Display wake state */
static bool display_awake;
static int64_t last_wake_time;
#define DISPLAY_TIMEOUT_MS  10000  /* auto-sleep after 10 seconds */

static int clamp_coord(int value, int limit)
{
	if (value < 0) {
		return 0;
	}

	if (value > limit) {
		return limit;
	}

	return value;
}

static void transform_touch_point(int raw_x, int raw_y, int *screen_x, int *screen_y)
{
	switch (display_cap.current_orientation) {
	case DISPLAY_ORIENTATION_NORMAL:
		*screen_x = raw_x;
		*screen_y = raw_y;
		break;
	case DISPLAY_ORIENTATION_ROTATED_90:
		*screen_x = raw_y;
		*screen_y = display_cap.y_resolution - raw_x;
		break;
	case DISPLAY_ORIENTATION_ROTATED_180:
		*screen_x = display_cap.x_resolution - raw_x;
		*screen_y = display_cap.y_resolution - raw_y;
		break;
	case DISPLAY_ORIENTATION_ROTATED_270:
		*screen_x = display_cap.x_resolution - raw_y;
		*screen_y = raw_x;
		break;
	default:
		*screen_x = raw_x;
		*screen_y = raw_y;
		break;
	}

	*screen_x = clamp_coord(*screen_x, display_cap.x_resolution - 1);
	*screen_y = clamp_coord(*screen_y, display_cap.y_resolution - 1);
}

static void touch_event_callback(struct input_event *evt, void *user_data)
{
	ARG_UNUSED(user_data);

	switch (evt->code) {
	case INPUT_ABS_X:
		atomic_set(&touch_x, evt->value);
		break;
	case INPUT_ABS_Y:
		atomic_set(&touch_y, evt->value);
		break;
	case INPUT_BTN_TOUCH:
		atomic_set(&touch_pressed, evt->value);
		break;
	default:
		break;
	}

	if (evt->sync) {
		atomic_set(&touch_dirty, 1);
	}
}
INPUT_CALLBACK_DEFINE(touch_dev, touch_event_callback, NULL);

static const struct device *display_dev_ref;

static void display_set_awake(bool awake)
{
	if (awake == display_awake) {
		return;
	}
	display_awake = awake;
	gpio_pin_set_dt(&lcd_backlight, awake ? 1 : 0);
	if (awake) {
		last_wake_time = k_uptime_get();
		display_blanking_off(display_dev_ref);
		/* Force an immediate UI refresh on wake */
		ui_update();
	} else {
		display_blanking_on(display_dev_ref);
	}
}

static void check_touch_wake(void)
{
	bool pressed;

	if (!atomic_cas(&touch_dirty, 1, 0)) {
		return;
	}

	pressed = atomic_get(&touch_pressed) != 0;

	if (pressed) {
		if (!display_awake) {
			/* Single tap wakes the display */
			display_set_awake(true);
		}
		/* Any touch resets the sleep timer */
		last_wake_time = k_uptime_get();
	}
}

static void update_fitness_ui(void)
{
	check_touch_wake();

	/* Auto-sleep after timeout */
	if (display_awake &&
	    k_uptime_get() - last_wake_time >= DISPLAY_TIMEOUT_MS) {
		display_set_awake(false);
	}

	/* Only update LVGL widgets when display is on */
	if (!display_awake) {
		return;
	}

	ui_update_counter++;
	if (ui_update_counter % 10 == 0) {
		ui_update();
	}
}

static int cmd_app_status(const struct shell *sh, size_t argc, char **argv)
{
	int raw_x;
	int raw_y;
	int screen_x;
	int screen_y;
	bool pressed;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	raw_x = atomic_get(&touch_x);
	raw_y = atomic_get(&touch_y);
	pressed = atomic_get(&touch_pressed) != 0;
	transform_touch_point(raw_x, raw_y, &screen_x, &screen_y);

	shell_print(sh, "display: %ux%u orientation=%u",
		    display_cap.x_resolution,
		    display_cap.y_resolution,
		    display_cap.current_orientation);
	shell_print(sh, "touch: %s raw=%d,%d screen=%d,%d",
		    pressed ? "pressed" : "released",
		    raw_x, raw_y, screen_x, screen_y);

	return 0;
}
SHELL_CMD_REGISTER(app, NULL, "Show current app and touch status", cmd_app_status);

static int init_display(const struct device **display_dev)
{
	const struct device *display = DEVICE_DT_GET(DISPLAY_NODE);
	int ret;

	if (!gpio_is_ready_dt(&lcd_backlight)) {
		printk("LCD backlight GPIO is not ready\n");
		return -ENODEV;
	}

	ret = gpio_pin_configure_dt(&lcd_backlight, GPIO_OUTPUT_INACTIVE);
	if (ret < 0) {
		printk("Backlight GPIO setup failed: %d\n", ret);
		return ret;
	}

	if (!device_is_ready(display)) {
		k_sleep(K_MSEC(250));
		ret = device_init(display);
		if (ret < 0) {
			printk("Display init failed: %d\n", ret);
			return ret;
		}
	}

	if (!device_is_ready(display)) {
		printk("Display device is not ready\n");
		return -ENODEV;
	}

	display_get_capabilities(display, &display_cap);

	*display_dev = display;
	return 0;
}

static int init_ui_widgets(void)
{
	ui_init();
	return 0;
}

int panel_run(void)
{
	const struct device *display;
	uint32_t sleep_ms;
	int ret;

	if (!device_is_ready(touch_dev)) {
		printk("Touch device is not ready\n");
		return 0;
	}

	ret = init_display(&display);
	if (ret < 0) {
		return 0;
	}

	ret = lvgl_init();
	if (ret < 0) {
		printk("LVGL init failed: %d\n", ret);
		return 0;
	}

	lvgl_lock();
	ret = init_ui_widgets();
	if (ret == 0) {
		lv_timer_handler();
	}
	lvgl_unlock();

	if (ret < 0) {
		return 0;
	}

	/* Store ref for wake/sleep and start asleep */
	display_dev_ref = display;
	display_awake = false;

	while (1) {
		lvgl_lock();
		update_fitness_ui();
		sleep_ms = lv_timer_handler();
		lvgl_unlock();

		if (sleep_ms == LV_NO_TIMER_READY || sleep_ms > 100U) {
			sleep_ms = 100U;
		}
		if (sleep_ms < 10U) {
			sleep_ms = 10U;
		}

		k_sleep(K_MSEC(sleep_ms));
	}
}
