#include "weather.h"

#include <stdlib.h>
#include <string.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/printk.h>

/*
 * BLE Weather Service
 * ===================
 *
 * Custom GATT service with one writable characteristic.
 * A phone script writes a string like "22 Sunny" (temp in °C + condition).
 * The watch parses it and makes it available via weather_get_*().
 *
 * Service UUID:  0x1830xxxx (custom)
 * Char UUID:     writable, no pairing required
 */

/* Custom 128-bit UUIDs */
#define WEATHER_SVC_UUID BT_UUID_128_ENCODE(0x00010000, 0x4843, 0x4b54, 0x5752, 0x000000000000)
#define WEATHER_CHR_UUID BT_UUID_128_ENCODE(0x00010001, 0x4843, 0x4b54, 0x5752, 0x000000000000)

static struct bt_uuid_128 weather_svc_uuid = BT_UUID_INIT_128(WEATHER_SVC_UUID);
static struct bt_uuid_128 weather_chr_uuid = BT_UUID_INIT_128(WEATHER_CHR_UUID);

/* Weather data */
static int weather_temp;
static char weather_condition[32] = "";
static bool weather_valid;

/* Raw buffer for BLE writes */
#define WEATHER_BUF_SIZE 64
static char weather_buf[WEATHER_BUF_SIZE];

static void parse_weather(const char *data)
{
	/* Expected format: "<temp> <condition>"  e.g. "22 Sunny" or "-5 Snow" */
	char *endptr;
	long temp = strtol(data, &endptr, 10);

	weather_temp = (int)temp;

	/* Skip whitespace after the number */
	while (*endptr == ' ') {
		endptr++;
	}

	if (*endptr != '\0') {
		strncpy(weather_condition, endptr, sizeof(weather_condition) - 1);
		weather_condition[sizeof(weather_condition) - 1] = '\0';
	} else {
		strcpy(weather_condition, "N/A");
	}

	weather_valid = true;
	printk("Weather updated: %d°C %s\n", weather_temp, weather_condition);
}

/* GATT write callback */
static ssize_t weather_write(struct bt_conn *conn,
			     const struct bt_gatt_attr *attr,
			     const void *buf, uint16_t len,
			     uint16_t offset, uint8_t flags)
{
	if (offset + len > WEATHER_BUF_SIZE - 1) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
	}

	memcpy(weather_buf + offset, buf, len);
	weather_buf[offset + len] = '\0';

	parse_weather(weather_buf);
	return len;
}

/* GATT read callback (so phone can verify) */
static ssize_t weather_read(struct bt_conn *conn,
			    const struct bt_gatt_attr *attr,
			    void *buf, uint16_t len, uint16_t offset)
{
	return bt_gatt_attr_read(conn, attr, buf, len, offset,
				weather_buf, strlen(weather_buf));
}

/* Register GATT service */
BT_GATT_SERVICE_DEFINE(weather_svc,
	BT_GATT_PRIMARY_SERVICE(&weather_svc_uuid),
	BT_GATT_CHARACTERISTIC(&weather_chr_uuid.uuid,
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
			       BT_GATT_PERM_READ | BT_GATT_PERM_WRITE,
			       weather_read, weather_write, NULL),
);

/* Advertising data */
static const struct bt_data ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA_BYTES(BT_DATA_UUID128_ALL, WEATHER_SVC_UUID),
};

static const struct bt_data sd[] = {
	BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME,
		sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};

static void connected(struct bt_conn *conn, uint8_t err)
{
	if (err) {
		printk("BLE connection failed (err %u)\n", err);
		return;
	}
	printk("BLE connected\n");
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	printk("BLE disconnected (reason %u)\n", reason);
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
	.connected = connected,
	.disconnected = disconnected,
};

int weather_ble_init(void)
{
	int err;

	err = bt_enable(NULL);
	if (err) {
		printk("BLE init failed: %d\n", err);
		return err;
	}

	err = bt_le_adv_start(BT_LE_ADV_CONN_FAST_1, ad, ARRAY_SIZE(ad),
			      sd, ARRAY_SIZE(sd));
	if (err) {
		printk("BLE advertising failed: %d\n", err);
		return err;
	}

	printk("BLE advertising as \"%s\"\n", CONFIG_BT_DEVICE_NAME);
	return 0;
}

const char *weather_get_condition(void)
{
	return weather_condition;
}

int weather_get_temp(void)
{
	return weather_temp;
}

bool weather_has_data(void)
{
	return weather_valid;
}

static int cmd_weather(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	if (!weather_valid) {
		shell_print(sh, "No weather data received yet");
		return 0;
	}

	shell_print(sh, "Weather: %d°C %s", weather_temp, weather_condition);
	return 0;
}
SHELL_CMD_REGISTER(weather, NULL, "Show weather data", cmd_weather);
