#include "ui.h"
#include "stepcount.h"
#include "battery.h"
#include "weather.h"

#include <math.h>
#include <stdlib.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/printk.h>
#include <lvgl.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ── Layout ─────────────────────────────────────────────── */
#define CX              120     /* center x */
#define CY              120     /* center y */
#define TICK_OUTER_R    112     /* outer edge of tick marks */
#define TICK_MAJOR_LEN  12      /* hour tick length */
#define TICK_MINOR_LEN  5       /* minute tick length */
#define NUM_R           90      /* radius for hour numbers */
#define HAND_HOUR_LEN   52
#define HAND_MIN_LEN    72
#define HAND_SEC_LEN    82
#define CENTER_DOT_R    5

/* ── Colors ─────────────────────────────────────────────── */
#define COL_BG          0x000000
#define COL_TICK        0xCCCCCC
#define COL_TICK_CARD   0x0000FF  /* cardinal ticks (12,3,6,9) — displays as red */
#define COL_NUM         0xFFFFFF
#define COL_HAND        0x00FF00
#define COL_SEC_HAND    0x00FF00  /* gold/amber second hand */
#define COL_CENTER      0x0000FF
#define COL_CAL         0xFF8A65
#define COL_BATT_HIGH   0x00E676
#define COL_BATT_MID    0xFFD740
#define COL_BATT_LOW    0xFF5252
#define COL_DATA_DIM    0x999999

/* ── Software clock ─────────────────────────────────────── */
static uint8_t clock_hour = 12;
static uint8_t clock_min;
static uint8_t clock_sec;
static int64_t clock_base_ms;

static void clock_set(uint8_t h, uint8_t m, uint8_t s)
{
	clock_hour = h;
	clock_min = m;
	clock_sec = s;
	clock_base_ms = k_uptime_get();
}

static void clock_now(uint8_t *h, uint8_t *m, uint8_t *s)
{
	int64_t elapsed_s = (k_uptime_get() - clock_base_ms) / 1000;
	uint32_t total = (uint32_t)(clock_hour * 3600 + clock_min * 60
				    + clock_sec + elapsed_s);
	total %= 86400;
	*h = total / 3600;
	*m = (total % 3600) / 60;
	*s = total % 60;
}

/* ── Helpers ────────────────────────────────────────────── */
static void angle_to_xy(double angle_deg, int radius, int *x, int *y)
{
	double rad = (angle_deg - 90.0) * M_PI / 180.0;
	*x = CX + (int)(radius * cos(rad));
	*y = CY + (int)(radius * sin(rad));
}

/* ── LVGL objects ───────────────────────────────────────── */
static lv_obj_t *hour_hand;
static lv_obj_t *min_hand;
static lv_obj_t *sec_hand;
static lv_obj_t *center_dot;
static lv_obj_t *cal_label;
static lv_obj_t *batt_label;
static lv_obj_t *batt_body;
static lv_obj_t *batt_fill;
static lv_obj_t *batt_tip;
static lv_obj_t *step_label;
static lv_obj_t *weather_label;

/* Line points (static storage for lv_line) */
static lv_point_precise_t hour_pts[2];
static lv_point_precise_t min_pts[2];
static lv_point_precise_t sec_pts[2];

/* ── Static storage for all 60 tick mark points ─────────── */
static lv_point_precise_t tick_pts[60][2];

static void create_tick(lv_obj_t *parent, int idx, int angle, int len,
			int width, uint32_t color)
{
	int x1, y1, x2, y2;
	int inner_r = TICK_OUTER_R - len;

	angle_to_xy(angle, TICK_OUTER_R, &x1, &y1);
	angle_to_xy(angle, inner_r, &x2, &y2);

	tick_pts[idx][0].x = x1; tick_pts[idx][0].y = y1;
	tick_pts[idx][1].x = x2; tick_pts[idx][1].y = y2;

	lv_obj_t *line = lv_line_create(parent);
	lv_line_set_points(line, tick_pts[idx], 2);
	lv_obj_set_style_line_color(line, lv_color_hex(color), 0);
	lv_obj_set_style_line_width(line, width, 0);
	lv_obj_set_style_line_rounded(line, true, 0);
}

static void create_face(lv_obj_t *scr)
{
	/* Minute ticks (every 6 degrees) */
	for (int i = 0; i < 60; i++) {
		int angle = i * 6;
		if (i % 5 == 0) {
			/* Cardinal positions (12,3,6,9) = indices 0,15,30,45 */
			bool cardinal = (i == 0 || i == 15 || i == 30 || i == 45);
			uint32_t col = cardinal ? COL_TICK_CARD : COL_TICK;
			create_tick(scr, i, angle, TICK_MAJOR_LEN, 2, col);
		} else {
			create_tick(scr, i, angle, TICK_MINOR_LEN, 1, COL_TICK);
		}
	}

	/* Hour numbers — 12, 3, 6, 9 are larger */
	static const char *nums[] = {
		"12", "1", "2", "3", "4", "5",
		"6", "7", "8", "9", "10", "11"
	};
	for (int i = 0; i < 12; i++) {
		int angle = i * 30;
		int x, y;
		bool cardinal = (i == 0 || i == 3 || i == 6 || i == 9);
		const lv_font_t *font = cardinal
			? &lv_font_montserrat_24 : &lv_font_montserrat_18;
		int off_x = cardinal ? 14 : 12;
		int off_y = cardinal ? 13 : 10;

		angle_to_xy(angle, NUM_R, &x, &y);

		lv_obj_t *lbl = lv_label_create(scr);
		lv_label_set_text(lbl, nums[i]);
		lv_obj_set_style_text_font(lbl, font, 0);
		lv_obj_set_style_text_color(lbl, lv_color_hex(COL_NUM), 0);
		lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
		lv_obj_set_pos(lbl, x - off_x, y - off_y);
	}
}

/* ── Create a hand (line widget) ────────────────────────── */
static lv_obj_t *create_hand(lv_obj_t *parent, lv_point_precise_t *pts,
			     uint32_t color, int width)
{
	pts[0].x = CX; pts[0].y = CY;
	pts[1].x = CX; pts[1].y = CY;

	lv_obj_t *line = lv_line_create(parent);
	lv_line_set_points(line, pts, 2);
	lv_obj_set_style_line_color(line, lv_color_hex(color), 0);
	lv_obj_set_style_line_width(line, width, 0);
	lv_obj_set_style_line_rounded(line, true, 0);
	return line;
}

static void update_hand(lv_obj_t *hand, lv_point_precise_t *pts,
			double angle_deg, int length)
{
	int x, y;

	angle_to_xy(angle_deg, length, &x, &y);
	pts[0].x = CX; pts[0].y = CY;
	pts[1].x = x;  pts[1].y = y;
	lv_line_set_points(hand, pts, 2);
}

/* ── Public API ─────────────────────────────────────────── */
void ui_init(void)
{
	lv_obj_t *scr = lv_screen_active();

	lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), 0);
	lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

	clock_set(12, 0, 0);

	/* Static face: ticks + numbers */
	create_face(scr);

	/* Data overlays — small text on the dial */
	/* Steps at 12 o'clock area */
	step_label = lv_label_create(scr);
	lv_obj_set_style_text_font(step_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(step_label, lv_color_hex(COL_DATA_DIM), 0);
	lv_obj_set_style_text_align(step_label, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_align(step_label, LV_ALIGN_CENTER, 0, -42);
	lv_label_set_text(step_label, "0 steps");

	/* Calories at 6 o'clock area */
	cal_label = lv_label_create(scr);
	lv_obj_set_style_text_font(cal_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(cal_label, lv_color_hex(COL_CAL), 0);
	lv_obj_set_style_text_align(cal_label, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_align(cal_label, LV_ALIGN_CENTER, 0, 42);
	lv_label_set_text(cal_label, "0 cal");

	/* Weather at 9 o'clock area */
	weather_label = lv_label_create(scr);
	lv_obj_set_style_text_font(weather_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(weather_label, lv_color_hex(COL_DATA_DIM), 0);
	lv_obj_set_style_text_align(weather_label, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_align(weather_label, LV_ALIGN_CENTER, -46, 0);
	lv_label_set_text(weather_label, "--");

	/* Battery icon at 3 o'clock area — drawn as rectangles */
	/* Battery body outline (20x10) */
	batt_body = lv_obj_create(scr);
	lv_obj_remove_style_all(batt_body);
	lv_obj_set_size(batt_body, 20, 10);
	lv_obj_set_style_border_color(batt_body, lv_color_hex(COL_BATT_HIGH), 0);
	lv_obj_set_style_border_width(batt_body, 1, 0);
	lv_obj_set_style_radius(batt_body, 2, 0);
	lv_obj_set_style_bg_opa(batt_body, LV_OPA_TRANSP, 0);
	lv_obj_align(batt_body, LV_ALIGN_CENTER, 42, -6);

	/* Battery tip (small nub on right) */
	batt_tip = lv_obj_create(scr);
	lv_obj_remove_style_all(batt_tip);
	lv_obj_set_size(batt_tip, 3, 5);
	lv_obj_set_style_bg_color(batt_tip, lv_color_hex(COL_BATT_HIGH), 0);
	lv_obj_set_style_bg_opa(batt_tip, LV_OPA_COVER, 0);
	lv_obj_set_style_radius(batt_tip, 1, 0);
	lv_obj_align_to(batt_tip, batt_body, LV_ALIGN_OUT_RIGHT_MID, 0, 0);

	/* Battery fill bar (inside body) */
	batt_fill = lv_obj_create(scr);
	lv_obj_remove_style_all(batt_fill);
	lv_obj_set_size(batt_fill, 16, 6);
	lv_obj_set_style_bg_color(batt_fill, lv_color_hex(COL_BATT_HIGH), 0);
	lv_obj_set_style_bg_opa(batt_fill, LV_OPA_COVER, 0);
	lv_obj_set_style_radius(batt_fill, 1, 0);
	lv_obj_align_to(batt_fill, batt_body, LV_ALIGN_LEFT_MID, 2, 0);

	/* Battery percentage text below icon */
	batt_label = lv_label_create(scr);
	lv_obj_set_style_text_font(batt_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(batt_label, lv_color_hex(COL_BATT_HIGH), 0);
	lv_obj_set_style_text_align(batt_label, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_align(batt_label, LV_ALIGN_CENTER, 46, 6);
	lv_label_set_text(batt_label, "--%");

	/* Clock hands (drawn on top of everything) */
	hour_hand = create_hand(scr, hour_pts, COL_HAND, 5);
	min_hand  = create_hand(scr, min_pts, COL_HAND, 3);
	sec_hand  = create_hand(scr, sec_pts, COL_SEC_HAND, 1);

	/* Center dot */
	center_dot = lv_obj_create(scr);
	lv_obj_remove_style_all(center_dot);
	lv_obj_set_size(center_dot, CENTER_DOT_R * 2, CENTER_DOT_R * 2);
	lv_obj_set_style_radius(center_dot, LV_RADIUS_CIRCLE, 0);
	lv_obj_set_style_bg_color(center_dot, lv_color_hex(COL_CENTER), 0);
	lv_obj_set_style_bg_opa(center_dot, LV_OPA_COVER, 0);
	lv_obj_align(center_dot, LV_ALIGN_CENTER, 0, 0);
}

void ui_update(void)
{
	char buf[32];
	uint8_t h, m, s;
	uint32_t steps, cal;
	uint8_t soc = 0;

	clock_now(&h, &m, &s);

	/* ── Update hands ── */
	/* Hour hand: 360/12 = 30 deg/hr + 0.5 deg/min */
	double hour_angle = ((h % 12) * 30.0) + (m * 0.5);
	/* Minute hand: 360/60 = 6 deg/min */
	double min_angle = m * 6.0 + s * 0.1;
	/* Second hand: 6 deg/sec */
	double sec_angle = s * 6.0;

	update_hand(hour_hand, hour_pts, hour_angle, HAND_HOUR_LEN);
	update_hand(min_hand, min_pts, min_angle, HAND_MIN_LEN);
	update_hand(sec_hand, sec_pts, sec_angle, HAND_SEC_LEN);

	/* ── Steps ── */
	steps = stepcount_get_steps();
	snprintk(buf, sizeof(buf), "%u steps", steps);
	lv_label_set_text(step_label, buf);

	/* ── Calories ── */
	cal = stepcount_get_calories();
	snprintk(buf, sizeof(buf), "%u cal", cal);
	lv_label_set_text(cal_label, buf);

	/* ── Battery ── */
	if (battery_read_soc(&soc) == 0) {
		snprintk(buf, sizeof(buf), "%u%%", soc);
		lv_label_set_text(batt_label, buf);

		lv_color_t col;
		if (soc > 40) {
			col = lv_color_hex(COL_BATT_HIGH);
		} else if (soc > 15) {
			col = lv_color_hex(COL_BATT_MID);
		} else {
			col = lv_color_hex(COL_BATT_LOW);
		}
		lv_obj_set_style_text_color(batt_label, col, 0);

		/* Update battery icon fill width (0-16px based on %) */
		int fill_w = (soc * 16) / 100;
		if (fill_w < 1 && soc > 0) {
			fill_w = 1;
		}
		lv_obj_set_width(batt_fill, fill_w);
		lv_obj_set_style_bg_color(batt_fill, col, 0);
		lv_obj_set_style_border_color(batt_body, col, 0);
		lv_obj_set_style_bg_color(batt_tip, col, 0);
	}

	/* ── Weather ── */
	if (weather_has_data()) {
		snprintk(buf, sizeof(buf), "%d°%s", weather_get_temp(),
			 weather_get_condition());
		lv_label_set_text(weather_label, buf);
		lv_obj_set_style_text_color(weather_label,
					    lv_color_hex(COL_NUM), 0);
	}
}

/* ── Shell: set time ── */
static int cmd_time_set(const struct shell *sh, size_t argc, char **argv)
{
	unsigned int h, m;

	if (argc < 3) {
		shell_print(sh, "Usage: time_set <hour> <min>");
		return -EINVAL;
	}

	h = strtoul(argv[1], NULL, 10);
	m = strtoul(argv[2], NULL, 10);

	if (h > 23 || m > 59) {
		shell_error(sh, "Invalid time");
		return -EINVAL;
	}

	clock_set(h, m, 0);
	shell_print(sh, "Time set to %02u:%02u", h, m);
	return 0;
}
SHELL_CMD_REGISTER(time_set, NULL, "Set time: time_set <hour> <min>", cmd_time_set);
