#!/bin/bash
# UAMouse Pi setup — Raspberry Pi Zero W as a real USB HID mouse.
# Run ONCE on a fresh Raspberry Pi OS Lite install (as pi, with sudo):
#   curl -sSL <this-file-url> | bash   -- OR copy setup.sh over and:
#   chmod +x setup.sh && ./setup.sh
#
# What it does:
#   1. Enables the dwc2 USB-device overlay (the Zero's USB port becomes a
#      gadget port; use the port labeled USB, NOT the one labeled PWR).
#   2. Installs a boot-time HID gadget (real USB mouse: VID 046D PID C08B —
#      the same class of IDs as common gaming mice) via libcomposite.
#   3. Installs + enables the uamouse daemon (TCP 7331 -> /dev/hidg0).
#
# After this: connect the Pi's USB port to the PC with a DATA cable, power
# the Pi via the PWR port, join WiFi, and the PC app talks to it.
set -e

sudo apt-get update
sudo apt-get install -y python3

# 1. USB device mode.
if ! grep -q "^dtoverlay=dwc2" /boot/firmware/config.txt 2>/dev/null; then
    if [ -f /boot/firmware/config.txt ]; then
        echo "dtoverlay=dwc2" | sudo tee -a /boot/firmware/config.txt
    else
        echo "dtoverlay=dwc2" | sudo tee -a /boot/config.txt
    fi
fi
if ! grep -q "^dwc2" /etc/modules 2>/dev/null; then
    echo "dwc2" | sudo tee -a /etc/modules
fi
if ! grep -q "^libcomposite" /etc/modules 2>/dev/null; then
    echo "libcomposite" | sudo tee -a /etc/modules
fi

# 2. Gadget bring-up script.
sudo cp "$(dirname "$0")/uamouse-gadget.sh" /usr/local/sbin/uamouse-gadget.sh
sudo chmod +x /usr/local/sbin/uamouse-gadget.sh

# 3. Daemon + service.
sudo cp "$(dirname "$0")/uamouse.py" /usr/local/sbin/uamouse.py
sudo chmod +x /usr/local/sbin/uamouse.py
sudo cp "$(dirname "$0")/uamouse.service" /etc/systemd/system/uamouse.service
sudo systemctl daemon-reload
sudo systemctl enable uamouse.service

echo "Setup done. Reboot, then connect the Pi USB port to the PC."
