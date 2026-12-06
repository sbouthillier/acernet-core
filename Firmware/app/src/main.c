/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Étape 1 : test du bouton, de la LED et du câblage du SX1262.
 *   - appui court  : flash de la LED
 *   - appui long   : relance le test LoRa
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "button.h"
#include "led.h"
#include "lora_test.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

static bool lora_ready;

static void run_lora_test(void)
{
	int ret;

	led_set_pattern(LED_PATTERN_ON);

	ret = lora_ready ? lora_test_run() : -ENODEV;

	led_set_pattern(ret == 0 ? LED_PATTERN_HEARTBEAT : LED_PATTERN_ERROR);
}

int main(void)
{
	enum button_event evt;
	int64_t duration_ms;
	unsigned int presses = 0;

	LOG_INF("acer-core : test materiel (%s)", CONFIG_BOARD_TARGET);

	if (led_init() < 0) {
		return 0;
	}

	lora_ready = (lora_test_init() == 0);
	run_lora_test();

	LOG_INF("Appui court : flash LED / appui long (>= 1 s) : relance du test LoRa");

	while (button_wait_event(&evt, &duration_ms) == 0) {
		presses++;

		if (evt == BUTTON_SHORT_PRESS) {
			LOG_INF("Bouton : appui court #%u (%lld ms)", presses, duration_ms);
			led_flash();
		} else {
			LOG_INF("Bouton : appui long #%u (%lld ms)", presses, duration_ms);
			run_lora_test();
		}
	}

	return 0;
}
