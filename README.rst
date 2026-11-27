zesht40ble
##########

A Zephyr Bluetooth LE peripheral on an EFR32MG24 (BRD4186C radio board on a
BRD4002B Wireless Pro Kit mainboard). It reads the mainboard's Sensirion SHT40
over I2C every 5 seconds and exposes the values through the standard
Environmental Sensing Service (0x181A):

- Temperature (0x2A6E): sint16, 0.01 degC, read and notify
- Humidity (0x2A6F): uint16, 0.01 %, read and notify

The board overlay disables the Si7021 node from the Zephyr board files (that
sensor is on the older BRD4002A), adds the SHT40 at 0x44 on I2C0 and keeps
SENSOR_ENABLE (PD03) on from boot.

Building and flashing
*********************

From the Zephyr workspace, with the virtual environment active::

   west blobs fetch hal_silabs
   west build -p always -b xg24_rb4186c -d applications\zesht40ble\build applications\zesht40ble
   west flash -d applications\zesht40ble\build

The log is on the mainboard's virtual COM port at 115200 baud.

Run on the board
****************

Tested on 26 and 27 November 2026 with Zephyr v4.4.1, the board powered over
the mainboard's USB.

Boot and sensor
   Bluetooth was up and advertising 9 ms after boot, and the first SHT40
   reading followed 10 ms later. Readings then came every 5 s, steady at about
   29.5 C and 27.6 % RH. The sensor sits on the powered mainboard, so it likely
   reads above the room temperature.

Breath on the sensor
   Humidity rose from 27.4 % to a peak of 52.2 % within 25 s, and temperature
   from 29.6 C to 31.1 C. Both were back at 29.6 C and 27.6 % about two minutes
   later.

Phone (nRF Connect)
   The phone connected and read both characteristics, decoded as Temperature
   and Humidity. After notifications were enabled on both, new values arrived
   every 5 s. On disconnect (reason 0x13, remote user terminated) advertising
   restarted 1 ms later, and the board could be found and connected again.

Linux PC (BlueZ ``bluetoothctl``)
   ``scan on``, ``connect 44:9F:DA:24:77:2A``, then in ``menu gatt``:
   ``select-attribute 00002a6e-0000-1000-8000-00805f9b34fb``, ``read`` and
   ``notify on``, and the same for Humidity (``00002a6f-...``). Both read and
   notified. Values arrive as two little-endian bytes in hundredths, for
   example ``6d 0a`` = 0x0A6D = 26.69 C. ``connect`` only works once the scan
   has listed the device.

Known limitations
*****************

- One connection at a time, and the board does not advertise while connected.
- No pairing or encryption: anyone in range can read the values.
- The sample period is fixed at 5 s, and a notification is sent for every
  sample even when the value has not changed.
- The disconnect reason is logged as a number only; ``CONFIG_BT_HCI_ERR_TO_STR``
  would add the text.
