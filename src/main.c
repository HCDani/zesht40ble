/*
 * BLE Environmental Sensing peripheral: the on-board SHT40 of the BRD4002B
 * mainboard, read over I2C and exposed as the standard Temperature and
 * Humidity characteristics.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <stdlib.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/bluetooth/uuid.h>

LOG_MODULE_REGISTER(zesht40ble, LOG_LEVEL_INF);

#define SAMPLE_PERIOD K_SECONDS(5)

static const struct device *const rht = DEVICE_DT_GET(DT_ALIAS(rht0));

/* GATT formats: Temperature is sint16 in 0.01 degC, Humidity is uint16 in 0.01 %. */
static int16_t temp_centi_c;
static uint16_t rh_centi_pct;

static ssize_t read_temp(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
			 uint16_t len, uint16_t offset)
{
	uint8_t value[2];

	sys_put_le16((uint16_t)temp_centi_c, value);
	return bt_gatt_attr_read(conn, attr, buf, len, offset, value, sizeof(value));
}

static ssize_t read_rh(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
		       uint16_t len, uint16_t offset)
{
	uint8_t value[2];

	sys_put_le16(rh_centi_pct, value);
	return bt_gatt_attr_read(conn, attr, buf, len, offset, value, sizeof(value));
}

static void ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	LOG_INF("Notifications %s", value == BT_GATT_CCC_NOTIFY ? "on" : "off");
}

BT_GATT_SERVICE_DEFINE(ess_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_ESS),
	BT_GATT_CHARACTERISTIC(BT_UUID_TEMPERATURE,
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_READ, read_temp, NULL, NULL),
	BT_GATT_CCC(ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
	BT_GATT_CHARACTERISTIC(BT_UUID_HUMIDITY,
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_READ, read_rh, NULL, NULL),
	BT_GATT_CCC(ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
);

/* Attribute indices in ess_svc: the characteristic values follow their declarations. */
#define ESS_ATTR_TEMP 2
#define ESS_ATTR_RH   5

static const struct bt_data ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA_BYTES(BT_DATA_UUID16_ALL, BT_UUID_16_ENCODE(BT_UUID_ESS_VAL),
		      BT_UUID_16_ENCODE(BT_UUID_DIS_VAL)),
};

static const struct bt_data sd[] = {
	BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME, sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};

static void adv_start(struct k_work *work)
{
	int err = bt_le_adv_start(BT_LE_ADV_CONN_FAST_1, ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));

	if (err == -EALREADY) {
		return;
	}
	if (err) {
		LOG_ERR("Advertising failed to start (err %d)", err);
		return;
	}
	LOG_INF("Advertising");
}

static K_WORK_DEFINE(adv_work, adv_start);

static void connected(struct bt_conn *conn, uint8_t err)
{
	char addr[BT_ADDR_LE_STR_LEN];

	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));
	if (err) {
		LOG_WRN("Connection to %s failed, err 0x%02x %s", addr, err,
			bt_hci_err_to_str(err));
		return;
	}
	LOG_INF("Connected: %s", addr);
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	LOG_INF("Disconnected, reason 0x%02x %s", reason, bt_hci_err_to_str(reason));
}

/* Connectable advertising stops when a connection is made; restart it once
 * the connection object is free again.
 */
static void recycled(void)
{
	k_work_submit(&adv_work);
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
	.connected = connected,
	.disconnected = disconnected,
	.recycled = recycled,
};

static int sample_rht(void)
{
	struct sensor_value temp;
	struct sensor_value rh;
	int64_t rh_milli;
	int err;

	err = sensor_sample_fetch(rht);
	if (err) {
		return err;
	}
	err = sensor_channel_get(rht, SENSOR_CHAN_AMBIENT_TEMP, &temp);
	if (err) {
		return err;
	}
	err = sensor_channel_get(rht, SENSOR_CHAN_HUMIDITY, &rh);
	if (err) {
		return err;
	}

	/* The SHT4x conversion formula can give RH slightly outside 0..100 %. */
	rh_milli = CLAMP(sensor_value_to_milli(&rh), 0, 100000);

	temp_centi_c = (int16_t)(sensor_value_to_milli(&temp) / 10);
	rh_centi_pct = (uint16_t)(rh_milli / 10);

	LOG_INF("T %s%d.%02d C, RH %u.%02u %%", temp_centi_c < 0 ? "-" : "",
		abs(temp_centi_c) / 100, abs(temp_centi_c) % 100, rh_centi_pct / 100,
		rh_centi_pct % 100);
	return 0;
}

static void notify_rht(void)
{
	uint8_t value[2];

	/* bt_gatt_notify() only sends to peers that enabled notifications. */
	sys_put_le16((uint16_t)temp_centi_c, value);
	(void)bt_gatt_notify(NULL, &ess_svc.attrs[ESS_ATTR_TEMP], value, sizeof(value));

	sys_put_le16(rh_centi_pct, value);
	(void)bt_gatt_notify(NULL, &ess_svc.attrs[ESS_ATTR_RH], value, sizeof(value));
}

int main(void)
{
	int err;

	if (!device_is_ready(rht)) {
		LOG_ERR("%s is not ready", rht->name);
		return 0;
	}

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("Bluetooth init failed (err %d)", err);
		return 0;
	}
	LOG_INF("Bluetooth initialized");

	k_work_submit(&adv_work);

	while (true) {
		err = sample_rht();
		if (err) {
			LOG_ERR("SHT40 read failed (err %d)", err);
		} else {
			notify_rht();
		}
		k_sleep(SAMPLE_PERIOD);
	}

	return 0;
}
