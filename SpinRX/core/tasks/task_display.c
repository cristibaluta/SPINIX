#include "task_display.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "hal_display.h"
#include "hal_log.h"
#include "hal_os.h"
#include "lvgl.h"
#include "task_phone.h"
#include "task_receiver.h"

APP_LOG_MODULE(display);

#define UPDATE_PERIOD_US   1000000LL
#define FULL_REFRESH_EVERY 100  // partial refreshes leave ghosting: a full one cleans it up
#define W                  HAL_DISPLAY_WIDTH
#define COL_W              (W / 2)

// Screens: the layouts the button cycles through, then the ones the phone brings up
enum {
    SCREEN_RIDE,
    SCREEN_SENSORS,
    LAYOUT_COUNT,
    SCREEN_NOTICE = LAYOUT_COUNT,  // a phone notification
    SCREEN_PAIR,                   // the pairing code
    SCREEN_COUNT,
};

// LVGL renders the whole screen as I1: a palette, then the pixels laid out as
// hal_display wants them (MSB = leftmost, 1 = white).
#define I1_PALETTE_BYTES 8
static uint8_t s_draw_buf[LV_DRAW_BUF_SIZE(HAL_DISPLAY_WIDTH, HAL_DISPLAY_HEIGHT, LV_COLOR_FORMAT_I1)]
    __attribute__((aligned(LV_DRAW_BUF_ALIGN)));
static uint8_t s_frame[HAL_DISPLAY_FRAME_BYTES];
static bool s_frame_ready;

HAL_QUEUE_DEFINE(s_events, sizeof(uint8_t), 4);

typedef struct {
    lv_obj_t *screen;
    lv_obj_t *clock;
    lv_obj_t *status;
} page_t;

static struct {
    page_t page[SCREEN_COUNT];
    // ride
    lv_obj_t *speed, *distance, *cadence, *ascent, *descent;
    // sensors
    lv_obj_t *temperature, *humidity, *pressure, *altitude, *gps_speed, *heart_rate;
    // notice
    lv_obj_t *notice_category, *notice_title, *notice_message;
    uint32_t notice_seq;  // the notification shown
    // pair
    lv_obj_t *passkey;
} ui;

static uint32_t tick_ms(void) {
    return (uint32_t)(hal_now_us() / 1000);
}

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    (void)area;  // full render mode: always the whole screen
    memcpy(s_frame, px_map + I1_PALETTE_BYTES, sizeof(s_frame));
    s_frame_ready = true;
    lv_display_flush_ready(disp);
}

// ---- building the layouts

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, const char *text) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_label_set_text(l, text);
    return l;
}

// Label as wide as the screen, text centered
static lv_obj_t *centered(lv_obj_t *parent, const lv_font_t *font, const char *text, int32_t y) {
    lv_obj_t *l = label(parent, font, text);
    lv_obj_set_width(l, W);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(l, 0, y);
    return l;
}

// Wrapped text in a fixed box, cut with "..." when it doesn't fit
static lv_obj_t *text_box(lv_obj_t *parent, const lv_font_t *font, int32_t y, int32_t h) {
    lv_obj_t *l = label(parent, font, "");
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(l, 4, y);
    lv_obj_set_size(l, W - 8, h);
    return l;
}

static void rect(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h) {
    lv_obj_t *r = lv_obj_create(parent);
    lv_obj_remove_style_all(r);
    lv_obj_set_style_bg_color(r, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_set_pos(r, x, y);
    lv_obj_set_size(r, w, h);
}

// Caption with the value under it, centered in a column. Returns the value label.
static lv_obj_t *cell(lv_obj_t *parent, int32_t x, int32_t y, const char *caption) {
    lv_obj_t *c = label(parent, &lv_font_montserrat_14, caption);
    lv_obj_set_width(c, COL_W);
    lv_obj_set_style_text_align(c, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(c, x, y);
    lv_obj_t *v = label(parent, &lv_font_montserrat_28, "--");
    lv_obj_set_width(v, COL_W);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(v, x, y + 16);
    return v;
}

// Screen with the top bar: clock on the left, link status on the right
static lv_obj_t *new_page(page_t *page) {
    lv_obj_t *s = lv_obj_create(NULL);
    lv_obj_remove_style_all(s);
    lv_obj_set_style_bg_color(s, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(s, lv_color_black(), 0);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);

    page->screen = s;
    page->clock = label(s, &lv_font_montserrat_20, "--:--");
    lv_obj_set_pos(page->clock, 4, 1);
    page->status = label(s, &lv_font_montserrat_14, "");
    lv_obj_align(page->status, LV_ALIGN_TOP_RIGHT, -4, 5);
    rect(s, 0, 24, W, 2);
    return s;
}

static void build_ride(void) {
    lv_obj_t *s = new_page(&ui.page[SCREEN_RIDE]);
    ui.speed = centered(s, &lv_font_montserrat_48, "--", 30);
    lv_obj_t *unit = label(s, &lv_font_montserrat_14, "km/h");
    lv_obj_align(unit, LV_ALIGN_TOP_RIGHT, -4, 64);

    rect(s, 0, 86, W, 2);
    rect(s, COL_W - 1, 88, 2, 112);
    ui.distance = cell(s, 0, 90, "DIST km");
    ui.cadence = cell(s, COL_W, 90, "CAD rpm");
    rect(s, 0, 141, W, 2);
    ui.ascent = cell(s, 0, 145, LV_SYMBOL_UP " m");
    ui.descent = cell(s, COL_W, 145, LV_SYMBOL_DOWN " m");
}

static void build_sensors(void) {
    lv_obj_t *s = new_page(&ui.page[SCREEN_SENSORS]);
    rect(s, COL_W - 1, 26, 2, 174);
    ui.temperature = cell(s, 0, 28, "TEMP \xC2\xB0" "C");  // U+00B0 degree sign
    ui.humidity = cell(s, COL_W, 28, "HUM %");
    rect(s, 0, 81, W, 2);
    ui.pressure = cell(s, 0, 85, "PRESS hPa");
    ui.altitude = cell(s, COL_W, 85, "ALT m");
    rect(s, 0, 138, W, 2);
    ui.gps_speed = cell(s, 0, 142, "GPS km/h");
    ui.heart_rate = cell(s, COL_W, 142, "HR bpm");
}

// Category in a black bar, then the title (2 lines) and the message (6 lines)
static void build_notice(void) {
    lv_obj_t *s = new_page(&ui.page[SCREEN_NOTICE]);
    lv_obj_t *bar = label(s, &lv_font_montserrat_14, "");
    lv_obj_set_style_bg_color(bar, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(bar, lv_color_white(), 0);
    lv_obj_set_style_pad_left(bar, 4, 0);
    lv_obj_set_style_pad_top(bar, 2, 0);
    lv_obj_set_pos(bar, 0, 26);
    lv_obj_set_size(bar, W, 20);
    ui.notice_category = bar;
    ui.notice_title = text_box(s, &lv_font_montserrat_20, 50, 46);
    ui.notice_message = text_box(s, &lv_font_montserrat_14, 98, 100);
}

static void build_pair(void) {
    lv_obj_t *s = new_page(&ui.page[SCREEN_PAIR]);
    centered(s, &lv_font_montserrat_20, "Pair with phone", 40);
    centered(s, &lv_font_montserrat_14, "Enter this code on it:", 74);
    ui.passkey = centered(s, &lv_font_montserrat_48, "", 100);
}

// ---- updating the values

static void set_text(lv_obj_t *l, const char *text) {
    if (strcmp(lv_label_get_text(l), text) != 0) {
        lv_label_set_text(l, text);  // redraws, so only when it changed
    }
}

static void show_num(lv_obj_t *l, bool valid, float value, int decimals) {
    char buf[16] = "--";
    if (valid) {
        snprintf(buf, sizeof(buf), "%.*f", decimals, (double)value);
    }
    set_text(l, buf);
}

static void update(const rx_state_t *st, const phone_state_t *ph) {
    char clock[8] = "--:--";
    if (st->time_valid) {
        time_t t = (time_t)st->time_unix_s;
        struct tm tm;
        localtime_r(&t, &tm);
        snprintf(clock, sizeof(clock), "%02d:%02d", tm.tm_hour, tm.tm_min);
    }
    const char *link = st->link == LINK_SEARCHING ? "SEARCHING"
                     : st->link == LINK_LOST      ? "NO SIGNAL"
                                                  : LV_SYMBOL_BLUETOOTH;
    // SpinTX's battery, with a lightning bolt while it charges
    char battery[12] = "";
    if (st->link == LINK_LIVE && (st->values.flags & SPINIX_BC_F_BATTERY)) {
        snprintf(battery, sizeof(battery), "%s%u%% ",
                 st->values.battery_state == SPINIX_BC_BATTERY_CHARGING ? LV_SYMBOL_CHARGE : "",
                 (unsigned)st->values.battery_percent);
    }
    char status[32];
    snprintf(status, sizeof(status), "%s%s%s", ph->link == PHONE_READY ? LV_SYMBOL_BELL " " : "",
             battery, link);
    for (int i = 0; i < SCREEN_COUNT; i++) {
        set_text(ui.page[i].clock, clock);
        set_text(ui.page[i].status, status);
    }

    // Live values only while fresh; the trip totals stay when the signal is lost.
    const spinix_broadcast_t *v = &st->values;
    bool live = st->link == LINK_LIVE;
    bool trip = st->has_values;
    uint8_t f = live ? v->flags : 0;
    float km = (float)v->distance_m / 1000.0f;

    show_num(ui.speed, live, v->wheel_speed_kmh, 1);
    show_num(ui.cadence, live, v->cadence_rpm, 0);
    show_num(ui.distance, trip, km, km < 100.0f ? 2 : 1);
    show_num(ui.ascent, trip, v->ascent_m, 0);
    show_num(ui.descent, trip, v->descent_m, 0);

    show_num(ui.temperature, f & SPINIX_BC_F_ENV, v->temperature_c, 1);
    show_num(ui.humidity, f & SPINIX_BC_F_ENV, v->humidity_pct, 0);
    show_num(ui.pressure, f & SPINIX_BC_F_BARO, v->pressure_hpa, 0);
    show_num(ui.altitude, f & SPINIX_BC_F_GPS, v->altitude_m, 0);
    show_num(ui.gps_speed, f & SPINIX_BC_F_GPS, v->gps_speed_kmh, 1);
    show_num(ui.heart_rate, f & SPINIX_BC_F_HR, v->heart_rate, 0);

    char code[8];
    snprintf(code, sizeof(code), "%06lu", (unsigned long)ph->passkey);
    set_text(ui.passkey, code);
    // Set once per notification: "..." labels change their text, so set_text can't compare
    if (ph->has_notification && ph->notification_seq != ui.notice_seq) {
        ui.notice_seq = ph->notification_seq;
        lv_label_set_text(ui.notice_category, ancs_category_name(ph->category));
        lv_label_set_text(ui.notice_title, ph->title);
        lv_label_set_text(ui.notice_message, ph->message);
    }
}

// ---- task

void display_init(void) {
    hal_queue_init(&s_events);
}

void display_button_pressed(void) {
    uint8_t evt = 0;
    hal_queue_send(&s_events, &evt, 0);
}

void task_display(void *params) {
    (void)params;
    int err = hal_display_init();
    if (err != HAL_OK) {
        APP_LOGE("no display (%s), task exiting", hal_err_str(err));
        hal_task_exit();
        return;
    }

    lv_init();
    lv_tick_set_cb(tick_ms);
    lv_display_t *disp = lv_display_create(HAL_DISPLAY_WIDTH, HAL_DISPLAY_HEIGHT);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_I1);
    lv_display_set_buffers(disp, s_draw_buf, NULL, sizeof(s_draw_buf), LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(disp, flush_cb);
    build_ride();
    build_sensors();
    build_notice();
    build_pair();

    int layout = SCREEN_RIDE;
    int shown = -1;    // screen on the panel
    bool full = true;  // the first frame clears whatever the panel showed
    int partials = 0;
    int64_t next_us = hal_now_us();
    while (1) {
        rx_state_t st = receiver_state();
        phone_state_t ph = phone_state();
        update(&st, &ph);
        // Pairing and notifications show over the layout (partial refresh: they come
        // and go often), then the layout comes back
        int want = ph.link == PHONE_PAIRING ? SCREEN_PAIR
                 : ph.has_notification      ? SCREEN_NOTICE
                                            : layout;
        if (want != shown) {
            lv_screen_load(ui.page[want].screen);
            shown = want;
        }
        lv_refr_now(disp);  // renders only if something changed
        if (s_frame_ready) {
            s_frame_ready = false;
            if (!full && ++partials >= FULL_REFRESH_EVERY) full = true;
            if (full) partials = 0;
            hal_display_show(s_frame, full ? HAL_DISPLAY_FULL : HAL_DISPLAY_PARTIAL);
            full = false;
        }

        next_us += UPDATE_PERIOD_US;
        int64_t now = hal_now_us();
        if (next_us < now) next_us = now;  // a refresh took longer than the period
        uint8_t evt;
        if (hal_queue_receive(&s_events, &evt, (uint32_t)((next_us - now) / 1000)) == HAL_OK) {
            if (shown == SCREEN_NOTICE) {
                phone_dismiss();
            } else if (shown < LAYOUT_COUNT) {
                layout = (layout + 1) % LAYOUT_COUNT;
                full = true;  // a whole new screen: partial would leave a ghost of the old one
            }
            next_us = hal_now_us();
        }
    }
}
