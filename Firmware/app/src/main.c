/*
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/lora.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);
#if defined(CONFIG_LORA)
static const struct device *const lora = DEVICE_DT_GET(DT_ALIAS(lora0));
#endif

int main(void)
{
	LOG_INF("acer-core demarre sur %s", CONFIG_BOARD_TARGET);

	if (!gpio_is_ready_dt(&led) ||
	    gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE) < 0) {
		LOG_ERR("LED indisponible");
		return 0;
	}

#if defined(CONFIG_LORA)
	if (device_is_ready(lora)) {
		LOG_INF("Radio %s prete", lora->name);
	} else {
		LOG_ERR("Radio LoRa non initialisee");
	}
#endif

	while (1) {
		gpio_pin_toggle_dt(&led);
		k_sleep(K_MSEC(500));
	}

	return 0;
}
