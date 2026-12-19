// SPDX-License-Identifier: GPL-3.0-only
#include "sdkconfig.h"
#if !CONFIG_IDF_TARGET_ESP32 || !CONFIG_BT_ENABLED || !CONFIG_BT_CONTROLLER_ENABLED || !CONFIG_BT_CONTROLLER_ONLY || !CONFIG_BTDM_CTRL_MODE_BR_EDR_ONLY
#error "WiiWaker needs the original ESP32 in controller-only Classic Bluetooth mode."
#endif
#if !CONFIG_AUTOSTART_ARDUINO || CONFIG_FREERTOS_HZ != 1000
#error "Arduino autostart and 1000 Hz FreeRTOS tick required."
#endif
#include "../WiiWaker.ino"
