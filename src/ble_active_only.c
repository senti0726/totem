/*
 * Keep only the selected Bluetooth slot connected.
 *
 * Stock ZMK stays connected to every bonded host and only sends keys to the active one,
 * so a phone on another slot still sees a keyboard and hides its on-screen keyboard.
 * Here, whenever the slot changes or a host connects, every host connection that is not
 * the active slot's is dropped. The link to the right half (where we are central) is left alone.
 * A host connecting while the active slot is still unpaired is kept: it may be pairing into it.
 */
#include <zephyr/kernel.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/logging/log.h>
#include <zmk/ble.h>
#include <zmk/event_manager.h>
#include <zmk/events/ble_active_profile_changed.h>

LOG_MODULE_REGISTER(ble_active_only, CONFIG_ZMK_LOG_LEVEL);

static void drop_if_inactive(struct bt_conn *conn, void *data) {
    struct bt_conn_info info;
    if (bt_conn_get_info(conn, &info) || info.role != BT_CONN_ROLE_PERIPHERAL ||
        info.state != BT_CONN_STATE_CONNECTED) {
        return;
    }
    if (bt_addr_le_cmp(bt_conn_get_dst(conn), zmk_ble_active_profile_addr()) == 0) {
        return;
    }
    LOG_INF("dropping host on an inactive slot");
    bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
}

static void sweep(struct k_work *work) {
    if (zmk_ble_active_profile_is_open()) {
        return;
    }
    bt_conn_foreach(BT_CONN_TYPE_LE, drop_if_inactive, NULL);
}

static K_WORK_DELAYABLE_DEFINE(sweep_work, sweep);

/* A short delay lets the connection settle (and its address resolve) first. */
static void on_connected(struct bt_conn *conn, uint8_t err) {
    if (!err) {
        k_work_reschedule(&sweep_work, K_MSEC(500));
    }
}

BT_CONN_CB_DEFINE(ble_active_only_cb) = {
    .connected = on_connected,
};

static int ble_active_only_listener(const zmk_event_t *eh) {
    k_work_reschedule(&sweep_work, K_MSEC(100));
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(ble_active_only, ble_active_only_listener);
ZMK_SUBSCRIPTION(ble_active_only, zmk_ble_active_profile_changed);
