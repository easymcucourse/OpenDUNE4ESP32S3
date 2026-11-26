/* SPDX-License-Identifier: GPL-2.0-only AND BSD-3-Clause */
/*
 * I2S audio output.
 *
 * I2S channel setup derived from tiny386hen src/esp/main/i2s.c
 *   (https://github.com/easymcucourse/tiny386hen)
 *   Copyright (c) 2024-2025, Chunhui He. BSD-3-Clause, see
 *   copyright/TINY386HEN-LICENSE.txt.
 * Modifications Copyright (C) 2026 OpenDUNE4ESP32S3 contributors, GPL-2.0-only:
 *   no splash/beep/ES8311 paths; the audio task pulls 16-bit stereo frames
 *   from the OpenDUNE mixer (OpenDUNE_Audio_Mix) instead of tiny386's.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2s_std.h"
#include "esp_log.h"

#include "opendune_port.h"
#include "audio_i2s.h"

static const char *TAG = "audio";

#define AUDIO_FRAMES      256   /* frames per mixer call (~11.6ms at 22050Hz) */
/* Core 1 with the engine: OPL2 synthesis is heavy, and core 0 already
 * runs the display conversion and USB. The engine task (priority 5)
 * mostly sleeps between 120Hz ticks, so the audio task can preempt it. */
#define AUDIO_TASK_CORE   1
#define AUDIO_TASK_PRIO   6

#if I2S_MCLK_GPIO < 0
#define AUDIO_MCLK I2S_GPIO_UNUSED
#else
#define AUDIO_MCLK I2S_MCLK_GPIO
#endif

static i2s_chan_handle_t s_tx_chan = NULL;
static volatile int s_volume = 100;

void audio_set_volume(int percent)
{
	if (percent < 0) percent = 0;
	if (percent > 100) percent = 100;
	s_volume = percent;
}

static void audio_task(void *arg)
{
	static int16_t buf[AUDIO_FRAMES * 2];

	(void)arg;

	for (;;) {
		size_t written;
		int i, vol = s_volume;

		OpenDUNE_Audio_Mix(buf, AUDIO_FRAMES);
		if (vol != 100) {
			for (i = 0; i < AUDIO_FRAMES * 2; i++) buf[i] = (int16_t)(buf[i] * vol / 100);
		}
		/* blocks until DMA has room: this paces the task to the sample rate */
		i2s_channel_write(s_tx_chan, buf, sizeof(buf), &written, portMAX_DELAY);
	}
}

bool audio_init(void)
{
	i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
	i2s_std_config_t std_cfg = {
		.clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_SAMPLE_RATE),
		.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
		.gpio_cfg = {
			.mclk = AUDIO_MCLK,
			.bclk = I2S_BCLK_GPIO,
			.ws   = I2S_WS_GPIO,
			.dout = I2S_DOUT_GPIO,
			.din  = I2S_GPIO_UNUSED,
			.invert_flags = {
				.mclk_inv = false,
				.bclk_inv = false,
				.ws_inv   = false,
			},
		},
	};
	esp_err_t ret;

	chan_cfg.auto_clear = true;   /* send silence on underrun */

	ret = i2s_new_channel(&chan_cfg, &s_tx_chan, NULL);
	if (ret == ESP_OK) ret = i2s_channel_init_std_mode(s_tx_chan, &std_cfg);
	if (ret == ESP_OK) ret = i2s_channel_enable(s_tx_chan);
	if (ret != ESP_OK) {
		ESP_LOGE(TAG, "I2S init failed: %s", esp_err_to_name(ret));
		return false;
	}

	OpenDUNE_Audio_SetOutputRate(AUDIO_SAMPLE_RATE);

	if (xTaskCreatePinnedToCore(audio_task, "audio", 4096, NULL, AUDIO_TASK_PRIO,
	                            NULL, AUDIO_TASK_CORE) != pdPASS) {
		ESP_LOGE(TAG, "cannot create audio task");
		return false;
	}

	ESP_LOGI(TAG, "I2S %d Hz 16-bit stereo, BCLK=%d WS=%d DOUT=%d",
	         AUDIO_SAMPLE_RATE, I2S_BCLK_GPIO, I2S_WS_GPIO, I2S_DOUT_GPIO);
	return true;
}
