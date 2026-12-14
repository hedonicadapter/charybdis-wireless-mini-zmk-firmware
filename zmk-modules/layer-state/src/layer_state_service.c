/*
 * Active-layer bitmask over BLE GATT (little-endian uint32, bit N = layer N).
 * The host reads it on connect and subscribes for notifications, e.g. the
 * AGS bar in the dotfiles shows a GAME badge and plays a sound on change.
 */

#include <zephyr/kernel.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/sys/byteorder.h>

#include <zmk/event_manager.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/keymap.h>

/* 2b6f4c3a-0d1e-4a5b-9c7d-6e8f1021320{0,1}; the host matches on these */
static const struct bt_uuid_128 service_uuid = BT_UUID_INIT_128(
    BT_UUID_128_ENCODE(0x2b6f4c3a, 0x0d1e, 0x4a5b, 0x9c7d, 0x6e8f10213200));
static const struct bt_uuid_128 state_uuid = BT_UUID_INIT_128(
    BT_UUID_128_ENCODE(0x2b6f4c3a, 0x0d1e, 0x4a5b, 0x9c7d, 0x6e8f10213201));

static void encode_state(uint8_t out[4]) {
    sys_put_le32((uint32_t)zmk_keymap_layer_state(), out);
}

static ssize_t read_state(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
                          uint16_t len, uint16_t offset) {
    uint8_t value[4];
    encode_state(value);
    return bt_gatt_attr_read(conn, attr, buf, len, offset, value, sizeof(value));
}

BT_GATT_SERVICE_DEFINE(layer_state_svc, BT_GATT_PRIMARY_SERVICE(&service_uuid),
                       BT_GATT_CHARACTERISTIC(&state_uuid.uuid,
                                              BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                                              BT_GATT_PERM_READ_ENCRYPT, read_state, NULL,
                                              NULL),
                       BT_GATT_CCC(NULL, BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT));

/* Notify from the system workqueue rather than inside the event dispatch */
static void notify_state(struct k_work *work) {
    uint8_t value[4];
    encode_state(value);
    /* attrs[1] is the characteristic declaration; Zephyr notifies its value.
       -ENOTCONN just means nobody is subscribed; the host reads on connect. */
    bt_gatt_notify(NULL, &layer_state_svc.attrs[1], value, sizeof(value));
}

static K_WORK_DEFINE(notify_work, notify_state);

static int layer_state_listener(const zmk_event_t *eh) {
    k_work_submit(&notify_work);
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(layer_state_service, layer_state_listener);
ZMK_SUBSCRIPTION(layer_state_service, zmk_layer_state_changed);
