/* SPDX-License-Identifier: GPL-2.0-only AND BSD-3-Clause */
/*
 * USB host HID mouse/keyboard input.
 *
 * Derived from tiny386hen src/esp/main/usb_input.c
 *   (https://github.com/easymcucourse/tiny386hen)
 *   Copyright (c) 2024-2025, Chunhui He. BSD-3-Clause, see
 *   copyright/TINY386HEN-LICENSE.txt.
 *   Kept: USB host / HID driver setup, interface slots, boot/report protocol
 *   handling, the mouse report format detection and the HID usage table.
 * Modifications Copyright (C) 2026 OpenDUNE4ESP32S3 contributors, GPL-2.0-only:
 *   reports are turned into queued engine events (relative mouse motion +
 *   buttons, PC set-1 scancodes with 0xE0 prefix for extended keys) instead
 *   of tiny386's emulated PS/2 devices; no VID/PID filters; less logging.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_intr_alloc.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "usb/usb_host.h"
#include "usb/hid_host.h"
#include "usb/hid_usage_keyboard.h"

#include "opendune_port.h"
#include "usb_input.h"

static const char *TAG = "usb_input";

/* USB mouse counts per engine pixel (320x200 screen); motion is accumulated
 * with the remainder kept, so slow movements are not lost. */
#ifndef USB_MOUSE_DIVISOR
#define USB_MOUSE_DIVISOR 2
#endif

#define USB_HID_IFACE_MAX 4
#define INPUT_QUEUE_LEN   64

/* ---- engine event queue (USB tasks -> game task) ---- */

typedef enum {
	INPUT_EVT_MOUSE,
	INPUT_EVT_KEY,
} input_evt_type_t;

typedef struct {
	uint8_t type;
	uint8_t buttons;   /* mouse: bit0 left, bit1 right */
	uint8_t code;      /* key: set-1 scancode (bit 7 = release) */
	uint8_t extended;  /* key: needs 0xE0 prefix */
	int16_t dx, dy;    /* mouse: relative motion in USB counts */
} input_evt_t;

static QueueHandle_t s_input_queue;

static void input_push(const input_evt_t *evt)
{
	if (s_input_queue) xQueueSend(s_input_queue, evt, 0);
}

/* ---- USB host / HID class driver state ---- */

typedef struct {
	hid_host_device_handle_t handle;
	hid_host_driver_event_t event;
	void *arg;
} usb_app_event_t;

typedef struct {
	hid_host_device_handle_t handle;
	uint16_t vid;
	uint16_t pid;
	uint8_t proto;
} usb_hid_iface_slot_t;

static QueueHandle_t s_app_event_queue;
static EventGroupHandle_t s_usb_events;
#define USB_EVT_HID_READY BIT0
static usb_hid_iface_slot_t s_hid_ifaces[USB_HID_IFACE_MAX];

static int hid_iface_find(hid_host_device_handle_t hid_dev)
{
	for (int i = 0; i < USB_HID_IFACE_MAX; i++) {
		if (s_hid_ifaces[i].handle == hid_dev) return i;
	}
	return -1;
}

/* ---- recovery: power-cycle the root port when input devices vanish ---- */

/*
 * When a transfer to a hub fails, ESP-IDF marks the hub "not working
 * properly, wait device removal" and drops everything behind it until the
 * hub is physically replugged. Power-cycling the root port makes the host
 * re-enumerate the hub and its devices instead.
 */
#define USB_RECOVER_AFTER_US    (2 * 1000 * 1000)  /* no device for 2s after a loss */
#define USB_RECOVER_RETRY_US    (5 * 1000 * 1000)  /* min. spacing between attempts */
#define USB_RECOVER_MAX_QUICK   3                  /* then back off */
#define USB_RECOVER_SLOW_US     (30 * 1000 * 1000)

static volatile int s_hid_active = 0;              /* ready HID interfaces */
static volatile int64_t s_last_loss_us = 0;        /* when the last one went away, 0 = never had one */
static volatile bool s_boot_check_pending = true;  /* one recovery if nothing shows up after boot */

static void hid_iface_count_update(void);

static int hid_iface_alloc(void)
{
	for (int i = 0; i < USB_HID_IFACE_MAX; i++) {
		if (!s_hid_ifaces[i].handle) return i;
	}
	return -1;
}

static void hid_iface_clear(hid_host_device_handle_t hid_dev)
{
	int slot = hid_iface_find(hid_dev);

	if (slot >= 0) memset(&s_hid_ifaces[slot], 0, sizeof(s_hid_ifaces[slot]));
	hid_iface_count_update();
	if (s_hid_active == 0) s_last_loss_us = esp_timer_get_time();
}

static void hid_iface_count_update(void)
{
	int count = 0;

	for (int i = 0; i < USB_HID_IFACE_MAX; i++) {
		if (s_hid_ifaces[i].handle) count++;
	}
	s_hid_active = count;
}

static void hid_get_id(hid_host_device_handle_t hid_dev, uint16_t *vid, uint16_t *pid)
{
	hid_host_dev_info_t info;

	*vid = 0;
	*pid = 0;
	if (hid_host_get_device_info(hid_dev, &info) == ESP_OK) {
		*vid = info.VID;
		*pid = info.PID;
	}
}

/* ---- keyboard ---- */

/* HID usage -> Linux input keycode (table from tiny386hen) */
static int hid_usage_to_linux_keycode(uint8_t hid)
{
	switch (hid) {
	case 0x04: return 30;  /* A */
	case 0x05: return 48;  /* B */
	case 0x06: return 46;  /* C */
	case 0x07: return 32;  /* D */
	case 0x08: return 18;  /* E */
	case 0x09: return 33;  /* F */
	case 0x0A: return 34;  /* G */
	case 0x0B: return 35;  /* H */
	case 0x0C: return 23;  /* I */
	case 0x0D: return 36;  /* J */
	case 0x0E: return 37;  /* K */
	case 0x0F: return 38;  /* L */
	case 0x10: return 50;  /* M */
	case 0x11: return 49;  /* N */
	case 0x12: return 24;  /* O */
	case 0x13: return 25;  /* P */
	case 0x14: return 16;  /* Q */
	case 0x15: return 19;  /* R */
	case 0x16: return 31;  /* S */
	case 0x17: return 20;  /* T */
	case 0x18: return 22;  /* U */
	case 0x19: return 47;  /* V */
	case 0x1A: return 17;  /* W */
	case 0x1B: return 45;  /* X */
	case 0x1C: return 21;  /* Y */
	case 0x1D: return 44;  /* Z */

	case 0x1E: return 2;   /* 1 */
	case 0x1F: return 3;   /* 2 */
	case 0x20: return 4;   /* 3 */
	case 0x21: return 5;   /* 4 */
	case 0x22: return 6;   /* 5 */
	case 0x23: return 7;   /* 6 */
	case 0x24: return 8;   /* 7 */
	case 0x25: return 9;   /* 8 */
	case 0x26: return 10;  /* 9 */
	case 0x27: return 11;  /* 0 */

	case 0x28: return 28;  /* ENTER */
	case 0x29: return 1;   /* ESC */
	case 0x2A: return 14;  /* BACKSPACE */
	case 0x2B: return 15;  /* TAB */
	case 0x2C: return 57;  /* SPACE */
	case 0x2D: return 12;  /* MINUS */
	case 0x2E: return 13;  /* EQUAL */
	case 0x2F: return 26;  /* LEFTBRACE */
	case 0x30: return 27;  /* RIGHTBRACE */
	case 0x31: return 43;  /* BACKSLASH */
	case 0x32: return 86;  /* NON-US */
	case 0x33: return 39;  /* SEMICOLON */
	case 0x34: return 40;  /* APOSTROPHE */
	case 0x35: return 41;  /* GRAVE */
	case 0x36: return 51;  /* COMMA */
	case 0x37: return 52;  /* DOT */
	case 0x38: return 53;  /* SLASH */
	case 0x39: return 58;  /* CAPSLOCK */

	case 0x3A: return 59;  /* F1 */
	case 0x3B: return 60;  /* F2 */
	case 0x3C: return 61;  /* F3 */
	case 0x3D: return 62;  /* F4 */
	case 0x3E: return 63;  /* F5 */
	case 0x3F: return 64;  /* F6 */
	case 0x40: return 65;  /* F7 */
	case 0x41: return 66;  /* F8 */
	case 0x42: return 67;  /* F9 */
	case 0x43: return 68;  /* F10 */
	case 0x44: return 87;  /* F11 */
	case 0x45: return 88;  /* F12 */

	case 0x46: return 99;   /* SYSRQ */
	case 0x47: return 70;   /* SCROLLLOCK */
	case 0x48: return 119;  /* PAUSE */
	case 0x49: return 110;  /* INSERT */
	case 0x4A: return 102;  /* HOME */
	case 0x4B: return 104;  /* PAGEUP */
	case 0x4C: return 111;  /* DELETE */
	case 0x4D: return 107;  /* END */
	case 0x4E: return 109;  /* PAGEDOWN */
	case 0x4F: return 106;  /* RIGHT */
	case 0x50: return 105;  /* LEFT */
	case 0x51: return 108;  /* DOWN */
	case 0x52: return 103;  /* UP */

	case 0x53: return 69;  /* NUMLOCK */
	case 0x54: return 98;  /* KPSLASH */
	case 0x55: return 55;  /* KPASTERISK */
	case 0x56: return 74;  /* KPMINUS */
	case 0x57: return 78;  /* KPPLUS */
	case 0x58: return 96;  /* KPENTER */
	case 0x59: return 79;  /* KP1 */
	case 0x5A: return 80;  /* KP2 */
	case 0x5B: return 81;  /* KP3 */
	case 0x5C: return 75;  /* KP4 */
	case 0x5D: return 76;  /* KP5 */
	case 0x5E: return 77;  /* KP6 */
	case 0x5F: return 71;  /* KP7 */
	case 0x60: return 72;  /* KP8 */
	case 0x61: return 73;  /* KP9 */
	case 0x62: return 82;  /* KP0 */
	case 0x63: return 83;  /* KPDOT */
	case 0x65: return 139; /* MENU */

	case 0xE0: return 29;   /* LEFTCTRL */
	case 0xE1: return 42;   /* LEFTSHIFT */
	case 0xE2: return 56;   /* LEFTALT */
	case 0xE3: return 125;  /* LEFTMETA */
	case 0xE4: return 97;   /* RIGHTCTRL */
	case 0xE5: return 54;   /* RIGHTSHIFT */
	case 0xE6: return 100;  /* RIGHTALT */
	case 0xE7: return 126;  /* RIGHTMETA */
	default:
		return 0;
	}
}

/**
 * Linux keycode -> PC set-1 scancode. Keycodes 1..88 are the set-1 codes
 * themselves; the extended keys need an 0xE0 prefix (handled by the engine's
 * Input_EventHandler). Returns 0 for keys the engine has no use for.
 */
static uint8_t linux_keycode_to_set1(int keycode, bool *extended)
{
	*extended = false;
	if (keycode >= 1 && keycode <= 88) return (uint8_t)keycode;

	*extended = true;
	switch (keycode) {
	case 96:  return 0x1C; /* KPENTER */
	case 97:  return 0x1D; /* RIGHTCTRL */
	case 98:  return 0x35; /* KPSLASH */
	case 100: return 0x38; /* RIGHTALT */
	case 102: return 0x47; /* HOME */
	case 103: return 0x48; /* UP */
	case 104: return 0x49; /* PAGEUP */
	case 105: return 0x4B; /* LEFT */
	case 106: return 0x4D; /* RIGHT */
	case 107: return 0x4F; /* END */
	case 108: return 0x50; /* DOWN */
	case 109: return 0x51; /* PAGEDOWN */
	case 110: return 0x52; /* INSERT */
	case 111: return 0x53; /* DELETE */
	default:  return 0;
	}
}

static void send_key_event(bool is_down, uint8_t hid_usage)
{
	input_evt_t evt = { .type = INPUT_EVT_KEY };
	bool extended;
	uint8_t code = linux_keycode_to_set1(hid_usage_to_linux_keycode(hid_usage), &extended);

	if (code == 0) return;
	evt.code = (uint8_t)(code | (is_down ? 0 : 0x80));
	evt.extended = extended;
	input_push(&evt);
}

static bool key_found(const uint8_t *src, uint8_t key, unsigned int len)
{
	for (unsigned int i = 0; i < len; i++) {
		if (src[i] == key) return true;
	}
	return false;
}

static void hid_keyboard_report_cb(const uint8_t *data, int length)
{
	static uint8_t prev_keys[HID_KEYBOARD_KEY_MAX];
	static uint8_t prev_mod;
	const hid_keyboard_input_report_boot_t *kb_report;
	uint8_t mod;

	if (length < (int)sizeof(hid_keyboard_input_report_boot_t)) return;

	kb_report = (const hid_keyboard_input_report_boot_t *)data;
	mod = kb_report->modifier.val;

	for (int bit = 0; bit < 8; bit++) {
		bool is_down = ((mod >> bit) & 1) != 0;
		bool was_down = ((prev_mod >> bit) & 1) != 0;

		if (is_down != was_down) send_key_event(is_down, (uint8_t)(0xE0 + bit));
	}

	for (int i = 0; i < HID_KEYBOARD_KEY_MAX; i++) {
		uint8_t old_key = prev_keys[i];
		uint8_t new_key = kb_report->key[i];

		if (old_key > HID_KEY_ERROR_UNDEFINED &&
		    !key_found(kb_report->key, old_key, HID_KEYBOARD_KEY_MAX)) {
			send_key_event(false, old_key);
		}
		if (new_key > HID_KEY_ERROR_UNDEFINED &&
		    !key_found(prev_keys, new_key, HID_KEYBOARD_KEY_MAX)) {
			send_key_event(true, new_key);
		}
	}

	prev_mod = mod;
	memcpy(prev_keys, kb_report->key, HID_KEYBOARD_KEY_MAX);
}

/* ---- mouse ---- */

static bool hid_axis16_has_sign_byte(uint8_t high)
{
	return high == 0x00 || high == 0xff;
}

static void hid_mouse_report_cb(const uint8_t *data, int length)
{
	input_evt_t evt = { .type = INPUT_EVT_MOUSE };
	uint8_t buttons_raw;
	int dx, dy;

	if (length < 3) return;

	/*
	 * Boot mice report buttons, int8 dx, int8 dy. Some report-protocol mice
	 * use buttons, int16 dx, int16 dy without a report ID, others prefix a
	 * report ID 1 (format detection from tiny386hen).
	 */
	if (length >= 5 && hid_axis16_has_sign_byte(data[2]) && hid_axis16_has_sign_byte(data[4])) {
		buttons_raw = data[0];
		dx = (int16_t)((uint16_t)data[1] | ((uint16_t)data[2] << 8));
		dy = (int16_t)((uint16_t)data[3] | ((uint16_t)data[4] << 8));
	} else if (length >= 6 && data[0] == 0x01) {
		buttons_raw = data[1];
		dx = (int16_t)((uint16_t)data[2] | ((uint16_t)data[3] << 8));
		dy = (int16_t)((uint16_t)data[4] | ((uint16_t)data[5] << 8));
	} else {
		buttons_raw = data[0];
		dx = (int8_t)data[1];
		dy = (int8_t)data[2];
	}

	/* Ignore obviously broken packets from unstable adapters. */
	if (dx > 80 || dx < -80 || dy > 80 || dy < -80) return;

	evt.buttons = buttons_raw & 0x03;
	evt.dx = (int16_t)dx;
	evt.dy = (int16_t)dy;
	input_push(&evt);
}

/* ---- HID class driver callbacks ---- */

static void hid_iface_cb(hid_host_device_handle_t hid_dev,
                         const hid_host_interface_event_t event, void *arg)
{
	uint8_t data[64];
	size_t data_len = 0;
	hid_host_dev_params_t dev_params;
	uint16_t vid, pid;

	(void)arg;
	if (hid_host_device_get_params(hid_dev, &dev_params) != ESP_OK) return;

	switch (event) {
	case HID_HOST_INTERFACE_EVENT_INPUT_REPORT:
		if (hid_host_device_get_raw_input_report_data(hid_dev, data, sizeof(data), &data_len) != ESP_OK) {
			return;
		}
		if (dev_params.sub_class != HID_SUBCLASS_BOOT_INTERFACE) return;
		if (dev_params.proto == HID_PROTOCOL_KEYBOARD) {
			hid_keyboard_report_cb(data, (int)data_len);
		} else if (dev_params.proto == HID_PROTOCOL_MOUSE) {
			hid_mouse_report_cb(data, (int)data_len);
		}
		break;
	case HID_HOST_INTERFACE_EVENT_DISCONNECTED:
		hid_get_id(hid_dev, &vid, &pid);
		ESP_LOGI(TAG, "HID device disconnected (vid=%04x pid=%04x proto=%d)", vid, pid, dev_params.proto);
		hid_iface_clear(hid_dev);
		hid_host_device_close(hid_dev);
		break;
	case HID_HOST_INTERFACE_EVENT_TRANSFER_ERROR:
		ESP_LOGW(TAG, "HID transfer error (proto=%d)", dev_params.proto);
		break;
	default:
		break;
	}
}

static void hid_device_event(hid_host_device_handle_t hid_dev,
                             hid_host_driver_event_t event, void *arg)
{
	hid_host_dev_params_t dev_params;
	esp_err_t ret;
	uint16_t vid, pid;
	int slot;
	const hid_host_device_config_t dev_config = {
		.callback = hid_iface_cb,
		.callback_arg = NULL,
	};

	(void)arg;
	if (event != HID_HOST_DRIVER_EVENT_CONNECTED) return;
	if (hid_host_device_get_params(hid_dev, &dev_params) != ESP_OK) return;
	hid_get_id(hid_dev, &vid, &pid);

	ESP_LOGI(TAG, "HID device connected (vid=%04x pid=%04x iface=%u proto=%d subclass=%d)",
	         vid, pid, dev_params.iface_num, dev_params.proto, dev_params.sub_class);

	if (dev_params.proto == HID_PROTOCOL_NONE) return;

	slot = hid_iface_alloc();
	if (slot < 0) {
		ESP_LOGW(TAG, "HID interface list full; skipping vid=%04x pid=%04x", vid, pid);
		return;
	}

	ret = hid_host_device_open(hid_dev, &dev_config);
	if (ret != ESP_OK) {
		ESP_LOGW(TAG, "HID open failed: %s", esp_err_to_name(ret));
		return;
	}
	if (dev_params.sub_class == HID_SUBCLASS_BOOT_INTERFACE) {
		ret = hid_class_request_set_protocol(hid_dev, HID_REPORT_PROTOCOL_BOOT);
		if (ret != ESP_OK) {
			ESP_LOGW(TAG, "HID set boot protocol failed: %s", esp_err_to_name(ret));
			hid_host_device_close(hid_dev);
			return;
		}
		if (dev_params.proto == HID_PROTOCOL_KEYBOARD) {
			ret = hid_class_request_set_idle(hid_dev, 0, 0);
			if (ret != ESP_OK) {
				ESP_LOGW(TAG, "HID set idle failed: %s", esp_err_to_name(ret));
				hid_host_device_close(hid_dev);
				return;
			}
		}
	}
	ret = hid_host_device_start(hid_dev);
	if (ret != ESP_OK) {
		ESP_LOGW(TAG, "HID start failed: %s", esp_err_to_name(ret));
		hid_host_device_close(hid_dev);
		return;
	}
	s_hid_ifaces[slot].handle = hid_dev;
	s_hid_ifaces[slot].vid = vid;
	s_hid_ifaces[slot].pid = pid;
	s_hid_ifaces[slot].proto = dev_params.proto;
	ESP_LOGI(TAG, "HID %s ready (vid=%04x pid=%04x slot=%d)",
	         dev_params.proto == HID_PROTOCOL_MOUSE ? "mouse" : "keyboard", vid, pid, slot);
	hid_iface_count_update();
	s_boot_check_pending = false;
	xEventGroupSetBits(s_usb_events, USB_EVT_HID_READY);
}

static void hid_driver_cb(hid_host_device_handle_t hid_dev,
                          const hid_host_driver_event_t event, void *arg)
{
	usb_app_event_t evt = {
		.handle = hid_dev,
		.event = event,
		.arg = arg,
	};

	if (s_app_event_queue) xQueueSend(s_app_event_queue, &evt, 0);
}

static void usb_lib_task(void *arg)
{
	const usb_host_config_t host_config = {
		.skip_phy_setup = false,
		.intr_flags = ESP_INTR_FLAG_LEVEL1,
	};
	TaskHandle_t notify_task = (TaskHandle_t)arg;

	ESP_ERROR_CHECK(usb_host_install(&host_config));
	xTaskNotifyGive(notify_task);

	for (;;) {
		uint32_t event_flags = 0;
		usb_host_lib_handle_events(portMAX_DELAY, &event_flags);
	}
}

static void usb_event_task(void *arg)
{
	usb_app_event_t evt;

	(void)arg;
	for (;;) {
		if (xQueueReceive(s_app_event_queue, &evt, portMAX_DELAY)) {
			hid_device_event(evt.handle, evt.event, evt.arg);
		}
	}
}

static void usb_recovery_task(void *arg)
{
	const int64_t start = esp_timer_get_time();
	int64_t last_attempt = 0;
	int attempts = 0;

	(void)arg;
	for (;;) {
		int64_t now;
		bool lost, boot_missing;

		vTaskDelay(pdMS_TO_TICKS(250));
		now = esp_timer_get_time();

		if (s_hid_active > 0) {
			attempts = 0;
			continue;
		}

		lost = s_last_loss_us != 0 && now - s_last_loss_us >= USB_RECOVER_AFTER_US;
		boot_missing = s_boot_check_pending && now - start >= 2 * USB_RECOVER_AFTER_US;
		if (!lost && !boot_missing) continue;
		if (last_attempt != 0 &&
		    now - last_attempt < (attempts < USB_RECOVER_MAX_QUICK ? USB_RECOVER_RETRY_US : USB_RECOVER_SLOW_US)) {
			continue;
		}

		attempts++;
		last_attempt = now;
		s_boot_check_pending = false;
		ESP_LOGW(TAG, "no HID device %s; power-cycling the USB root port (attempt %d)",
		         lost ? "since it was lost" : "after boot", attempts);
		if (usb_host_lib_set_root_port_power(false) != ESP_OK) {
			ESP_LOGW(TAG, "root port power off failed");
		}
		vTaskDelay(pdMS_TO_TICKS(300));
		if (usb_host_lib_set_root_port_power(true) != ESP_OK) {
			ESP_LOGW(TAG, "root port power on failed");
		}
	}
}

bool usb_input_init(void)
{
	const hid_host_driver_config_t hid_cfg = {
		.create_background_task = true,
		.task_priority = 5,
		.stack_size = 4096,
		.core_id = 0,
		.callback = hid_driver_cb,
		.callback_arg = NULL,
	};

	s_input_queue = xQueueCreate(INPUT_QUEUE_LEN, sizeof(input_evt_t));
	s_app_event_queue = xQueueCreate(16, sizeof(usb_app_event_t));
	s_usb_events = xEventGroupCreate();
	if (s_input_queue == NULL || s_app_event_queue == NULL || s_usb_events == NULL) {
		ESP_LOGE(TAG, "failed to create queues");
		return false;
	}

	if (xTaskCreatePinnedToCore(usb_lib_task, "usb_lib", 4096, xTaskGetCurrentTaskHandle(),
	                            2, NULL, 0) != pdPASS) {
		ESP_LOGE(TAG, "failed to create usb_lib task");
		return false;
	}
	if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(2000)) == 0) {
		ESP_LOGE(TAG, "USB host install timed out");
		return false;
	}

	if (hid_host_install(&hid_cfg) != ESP_OK) {
		ESP_LOGE(TAG, "HID host install failed");
		return false;
	}

	if (xTaskCreatePinnedToCore(usb_event_task, "usb_hid_events", 4096, NULL, 1, NULL, 0) != pdPASS) {
		ESP_LOGE(TAG, "failed to create usb_hid_events task");
		return false;
	}

	if (xTaskCreatePinnedToCore(usb_recovery_task, "usb_recover", 3072, NULL, 1, NULL, 0) != pdPASS) {
		ESP_LOGW(TAG, "failed to create usb_recover task");
	}

	ESP_LOGI(TAG, "USB host HID enabled (mouse divisor %d)", USB_MOUSE_DIVISOR);
	return true;
}

bool usb_input_wait_ready(int timeout_ms)
{
	if (s_usb_events == NULL) return false;
	return (xEventGroupWaitBits(s_usb_events, USB_EVT_HID_READY, pdFALSE, pdFALSE,
	                            pdMS_TO_TICKS(timeout_ms)) & USB_EVT_HID_READY) != 0;
}

/* ---- engine side: called from Video_Tick() in the game task ---- */

static void mouse_flush(int32_t *acc_x, int32_t *acc_y, uint8_t buttons, bool force)
{
	int32_t dx = *acc_x / USB_MOUSE_DIVISOR;
	int32_t dy = *acc_y / USB_MOUSE_DIVISOR;

	if (dx == 0 && dy == 0 && !force) return;
	*acc_x -= dx * USB_MOUSE_DIVISOR;
	*acc_y -= dy * USB_MOUSE_DIVISOR;
	OpenDUNE_Port_MouseEvent(dx, dy, (buttons & 1) != 0, (buttons & 2) != 0);
}

void OpenDUNE_Port_PollInput(void)
{
	/* remainders and button state persist between calls */
	static int32_t acc_x = 0, acc_y = 0;
	static uint8_t buttons = 0;
	input_evt_t evt;

	if (s_input_queue == NULL) return;

	while (xQueueReceive(s_input_queue, &evt, 0) == pdTRUE) {
		if (evt.type == INPUT_EVT_MOUSE) {
			if (evt.buttons != buttons) {
				/* deliver motion so far at the old button state, then the click */
				mouse_flush(&acc_x, &acc_y, buttons, false);
				acc_x += evt.dx;
				acc_y += evt.dy;
				buttons = evt.buttons;
				mouse_flush(&acc_x, &acc_y, buttons, true);
				ESP_LOGD(TAG, "buttons %c%c", (buttons & 1) ? 'L' : '-', (buttons & 2) ? 'R' : '-');
			} else {
				acc_x += evt.dx;
				acc_y += evt.dy;
			}
		} else {
			if (evt.extended) Input_EventHandler(0xE0);
			Input_EventHandler(evt.code);
		}
	}
	mouse_flush(&acc_x, &acc_y, buttons, false);
}
