/*
 * Sends the keyboard's live state to the computer over Raw HID (zzeneg/zmk-raw-hid),
 * so the laptop's on-screen keyboard can follow the layers, which live only in here.
 *
 * Report (32 bytes, the rest zero):
 *   [0]    'T'  [1] version 1
 *   [2..5] active layer bitmask, little endian
 *   [6]    highest active layer
 *   [7]    held modifiers (HID bits: LCtrl LShift LAlt LGui RCtrl RShift RAlt RGui)
 *   [8..12] held key positions, bitmask, position 0 = bit 0 of byte 8
 *   [13]   1 while J K L are plain keys (src/move_keys.c)
 * Sent on every layer, position or modifier change. Runs on the left half (central),
 * which also sees the right half's positions.
 */
#include <zephyr/kernel.h>
#include <zmk/event_manager.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/keymap.h>
#include <dt-bindings/zmk/hid_usage_pages.h>
#include <raw_hid/events.h>

#define POS_BYTES 5

static uint8_t mods;
static uint8_t held[POS_BYTES];
static uint8_t report[14];

bool totem_moving(void);

static void send_state(void) {
    zmk_keymap_layers_state_t layers = zmk_keymap_layer_state();
    report[0] = 'T';
    report[1] = 1;
    report[2] = layers & 0xff;
    report[3] = (layers >> 8) & 0xff;
    report[4] = (layers >> 16) & 0xff;
    report[5] = (layers >> 24) & 0xff;
    report[6] = zmk_keymap_highest_layer_active();
    report[7] = mods;
    memcpy(&report[8], held, POS_BYTES);
    report[13] = IS_ENABLED(CONFIG_TOTEM_MOVE_KEYS) && totem_moving();
    raise_raw_hid_sent_event((struct raw_hid_sent_event){.data = report, .length = sizeof(report)});
}

static int totem_report_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos) {
        if (pos->position < POS_BYTES * 8) {
            uint8_t bit = 1 << (pos->position % 8);
            if (pos->state) {
                held[pos->position / 8] |= bit;
            } else {
                held[pos->position / 8] &= ~bit;
            }
            send_state();
        }
        return ZMK_EV_EVENT_BUBBLE;
    }

    const struct zmk_keycode_state_changed *kc = as_zmk_keycode_state_changed(eh);
    if (kc) {
        if (kc->usage_page == HID_USAGE_KEY && kc->keycode >= 0xE0 && kc->keycode <= 0xE7) {
            uint8_t bit = 1 << (kc->keycode - 0xE0);
            uint8_t before = mods;
            if (kc->state) {
                mods |= bit;
            } else {
                mods &= ~bit;
            }
            if (mods != before) {
                send_state();
            }
        }
        return ZMK_EV_EVENT_BUBBLE;
    }

    if (as_zmk_layer_state_changed(eh)) {
        send_state();
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(totem_report, totem_report_listener);
ZMK_SUBSCRIPTION(totem_report, zmk_position_state_changed);
ZMK_SUBSCRIPTION(totem_report, zmk_keycode_state_changed);
ZMK_SUBSCRIPTION(totem_report, zmk_layer_state_changed);
