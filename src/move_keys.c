/*
 * &mvr MOD KEY: a home-row mod that turns into a plain KEY while the program on the
 * laptop's screen wants movement keys (nvim normal mode, yazi), so a held j repeats.
 *
 * The laptop says so over Raw HID: 'M', 1, on (0 or 1). An "on" runs out after
 * MOVE_TTL_MS, so the laptop repeats it while it holds; if the laptop goes away or
 * another Bluetooth slot is picked, the home-row mods come back by themselves.
 * The choice is made at the press; the release follows it even if the mode changed.
 */
#define DT_DRV_COMPAT zmk_behavior_move_keys

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <drivers/behavior.h>
#include <zmk/behavior.h>
#include <zmk/event_manager.h>

#define MOVE_TTL_MS 30000
#define MAX_POS 40

static atomic_t move_on;
static atomic_t move_since;

bool totem_moving(void) {
    return atomic_get(&move_on) &&
           (uint32_t)(k_uptime_get_32() - (uint32_t)atomic_get(&move_since)) < MOVE_TTL_MS;
}

#if IS_ENABLED(CONFIG_RAW_HID)
#include <raw_hid/events.h>

static int move_keys_listener(const zmk_event_t *eh) {
    const struct raw_hid_received_event *ev = as_raw_hid_received_event(eh);
    if (ev) {
        const uint8_t *d = ev->data;
        int len = ev->length;
        /* Over Bluetooth the report-ID byte (0) can come along. */
        if (len > 0 && d[0] == 0) {
            d++;
            len--;
        }
        if (len >= 3 && d[0] == 'M' && d[1] == 1) {
            atomic_set(&move_since, (atomic_val_t)k_uptime_get_32());
            atomic_set(&move_on, d[2] == 1);
        }
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(move_keys, move_keys_listener);
ZMK_SUBSCRIPTION(move_keys, raw_hid_received_event);
#endif

struct move_keys_config {
    const char *normal;
    const char *plain;
};

static ATOMIC_DEFINE(pressed_plain, MAX_POS);

static int invoke(struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event event,
                  bool plain, bool pressed) {
    const struct move_keys_config *cfg =
        zmk_behavior_get_binding(binding->behavior_dev)->config;
    struct zmk_behavior_binding b = {
        .behavior_dev = plain ? cfg->plain : cfg->normal,
        .param1 = plain ? binding->param2 : binding->param1,
        .param2 = plain ? 0 : binding->param2,
    };
    return zmk_behavior_invoke_binding(&b, event, pressed);
}

static int on_pressed(struct zmk_behavior_binding *binding,
                      struct zmk_behavior_binding_event event) {
    bool plain = event.position < MAX_POS && totem_moving();
    if (event.position < MAX_POS) {
        atomic_set_bit_to(pressed_plain, event.position, plain);
    }
    return invoke(binding, event, plain, true);
}

static int on_released(struct zmk_behavior_binding *binding,
                       struct zmk_behavior_binding_event event) {
    bool plain = event.position < MAX_POS && atomic_test_bit(pressed_plain, event.position);
    return invoke(binding, event, plain, false);
}

static const struct behavior_driver_api move_keys_api = {
    .binding_pressed = on_pressed,
    .binding_released = on_released,
};

#define MOVE_KEYS_INST(n)                                                                          \
    static const struct move_keys_config move_keys_config_##n = {                                  \
        .normal = DEVICE_DT_NAME(DT_INST_PHANDLE_BY_IDX(n, bindings, 0)),                          \
        .plain = DEVICE_DT_NAME(DT_INST_PHANDLE_BY_IDX(n, bindings, 1)),                           \
    };                                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, &move_keys_config_##n, POST_KERNEL,               \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &move_keys_api);

DT_INST_FOREACH_STATUS_OKAY(MOVE_KEYS_INST)
