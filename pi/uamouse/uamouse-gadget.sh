#!/bin/bash
# Creates the USB HID mouse gadget (libcomposite / configfs). Called at boot
# by the uamouse.service unit, before the daemon starts.
set -e

G=/sys/kernel/config/usb_gadget/uamouse
mkdir -p "$G"
cd "$G"

echo 0x046D > idVendor    # gaming-mouse class ID
echo 0xC08B > idProduct
echo 0x0100 > bcdDevice
echo 0x0200 > bcdUSB

mkdir -p strings/0x409
echo "UAMouse" > strings/0x409/manufacturer
echo "UAMouse HID" > strings/0x409/product
echo "0001" > strings/0x409/serialnumber

mkdir -p configs/c.1/strings/0x409
echo 250 > configs/c.1/MaxPower
echo "HID" > configs/c.1/strings/0x409/configuration

mkdir -p functions/hid.usb0
# Boot-protocol mouse: buttons + rel X/Y (3-byte reports, no report ID).
echo 1 > functions/hid.usb0/protocol
echo 1 > functions/hid.usb0/subclass
echo 3 > functions/hid.usb0/report_length
printf '%b' '\x05\x01\x09\x02\xA1\x01\x09\x01\xA1\x00\x05\x09\x19\x01\x29\x03\x15\x00\x25\x01\x75\x01\x95\x03\x81\x02\x75\x05\x95\x01\x81\x01\x05\x01\x09\x30\x09\x31\x15\x81\x25\x7F\x75\x08\x95\x02\x81\x06\xC0\xC0' > functions/hid.usb0/report_desc
ln -sf functions/hid.usb0 configs/c.1/

# Bind to the first UDC (the Zero has exactly one).
UDC=$(ls /sys/class/udc | head -n 1)
echo "$UDC" > UDC
