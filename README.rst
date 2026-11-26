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
