/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Test de câblage du Wio-SX1262 en SPI direct (sans le pilote LoRa de Zephyr).
 * Commandes et registres : datasheet Semtech SX1261/2, chapitres 13 et 12.
 */

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include "lora_test.h"

LOG_MODULE_REGISTER(lora_test, LOG_LEVEL_INF);

#define LORA_NODE DT_ALIAS(lora0)

/* Opcodes SX126x */
#define SX126X_CMD_GET_STATUS        0xC0
#define SX126X_CMD_READ_REGISTER     0x1D
#define SX126X_CMD_WRITE_REGISTER    0x0D
#define SX126X_CMD_GET_DEVICE_ERRORS   0x17
#define SX126X_CMD_CLEAR_DEVICE_ERRORS 0x07
#define SX126X_CMD_SET_DIO3_AS_TCXO    0x97
#define SX126X_CMD_CALIBRATE           0x89
#define SX126X_CMD_CALIBRATE_IMAGE     0x98
#define SX126X_CMD_SET_STANDBY         0x80
#define SX126X_NOP                     0x00

/* Paramètres */
#define SX126X_CALIBRATE_ALL     0x7F
#define SX126X_STANDBY_RC        0x00
#define SX126X_STANDBY_XOSC      0x01
/* Calibration image pour la bande 902-928 MHz (datasheet, tableau 9-2) */
#define SX126X_CAL_IMG_902_928   0xE1, 0xE9

/* Bits de GetDeviceErrors */
#define SX126X_ERR_XOSC_START    BIT(5)

/* TCXO : tension et délai de démarrage tirés du devicetree */
#define TCXO_VOLTAGE   DT_PROP(LORA_NODE, dio3_tcxo_voltage)
#define TCXO_DELAY_MS  DT_PROP(LORA_NODE, tcxo_power_startup_delay_ms)
/* Le délai est exprimé en pas de 15,625 us (= 1/64 ms) */
#define TCXO_DELAY_STEPS (TCXO_DELAY_MS * 64)

/* Registre du sync word LoRa (2 octets), valeur au reset : 0x1424 (réseau privé) */
#define SX126X_REG_LORA_SYNC_WORD 0x0740
#define SX126X_SYNC_WORD_RESET    0x1424
#define SX126X_SYNC_WORD_TEST     0x3444

/* Champ "chip mode" du statut (bits 6:4) */
#define SX126X_STATUS_MODE(s)     (((s) >> 4) & 0x7)
#define SX126X_STATUS_CMD(s)      (((s) >> 1) & 0x7)
#define SX126X_MODE_STDBY_RC      0x2
#define SX126X_MODE_STDBY_XOSC    0x3

#define BUSY_TIMEOUT_MS 100

static const struct spi_dt_spec bus =
	SPI_DT_SPEC_GET(LORA_NODE, SPI_WORD_SET(8) | SPI_TRANSFER_MSB | SPI_OP_MODE_MASTER);
static const struct gpio_dt_spec reset_gpio = GPIO_DT_SPEC_GET(LORA_NODE, reset_gpios);
static const struct gpio_dt_spec busy_gpio = GPIO_DT_SPEC_GET(LORA_NODE, busy_gpios);
static const struct gpio_dt_spec dio1_gpio = GPIO_DT_SPEC_GET(LORA_NODE, dio1_gpios);
static const struct gpio_dt_spec rxen_gpio = GPIO_DT_SPEC_GET(LORA_NODE, rx_enable_gpios);

static const char *const mode_names[] = {
	"inutilise", "RFU", "STDBY_RC", "STDBY_XOSC", "FS", "RX", "TX", "RFU",
};

static int wait_not_busy(void)
{
	int64_t deadline = k_uptime_get() + BUSY_TIMEOUT_MS;

	while (gpio_pin_get_dt(&busy_gpio) == 1) {
		if (k_uptime_get() > deadline) {
			return -ETIMEDOUT;
		}
		k_busy_wait(10);
	}
	return 0;
}

static int transceive(const uint8_t *tx, uint8_t *rx, size_t len)
{
	const struct spi_buf tx_buf = {.buf = (void *)tx, .len = len};
	const struct spi_buf rx_buf = {.buf = rx, .len = len};
	const struct spi_buf_set tx_set = {.buffers = &tx_buf, .count = 1};
	const struct spi_buf_set rx_set = {.buffers = &rx_buf, .count = 1};
	int ret = wait_not_busy();

	if (ret < 0) {
		return ret;
	}
	return spi_transceive_dt(&bus, &tx_set, &rx_set);
}

static int get_status(uint8_t *status)
{
	uint8_t tx[2] = {SX126X_CMD_GET_STATUS, SX126X_NOP};
	uint8_t rx[2];
	int ret = transceive(tx, rx, sizeof(tx));

	*status = rx[1];
	return ret;
}

static int read_register_u16(uint16_t addr, uint16_t *value)
{
	uint8_t tx[6] = {SX126X_CMD_READ_REGISTER, addr >> 8, addr & 0xFF, SX126X_NOP};
	uint8_t rx[6];
	int ret = transceive(tx, rx, sizeof(tx));

	*value = ((uint16_t)rx[4] << 8) | rx[5];
	return ret;
}

static int write_register_u16(uint16_t addr, uint16_t value)
{
	uint8_t tx[5] = {SX126X_CMD_WRITE_REGISTER, addr >> 8, addr & 0xFF, value >> 8,
			 value & 0xFF};
	uint8_t rx[5];

	return transceive(tx, rx, sizeof(tx));
}

static int get_device_errors(uint16_t *errors)
{
	uint8_t tx[4] = {SX126X_CMD_GET_DEVICE_ERRORS, SX126X_NOP, SX126X_NOP, SX126X_NOP};
	uint8_t rx[4];
	int ret = transceive(tx, rx, sizeof(tx));

	*errors = ((uint16_t)rx[2] << 8) | rx[3];
	return ret;
}

static int write_command(const uint8_t *cmd, size_t len)
{
	uint8_t rx[8];

	__ASSERT_NO_MSG(len <= sizeof(rx));
	return transceive(cmd, rx, len);
}

static int clear_device_errors(void)
{
	const uint8_t cmd[] = {SX126X_CMD_CLEAR_DEVICE_ERRORS, SX126X_NOP, SX126X_NOP};

	return write_command(cmd, sizeof(cmd));
}

static int set_standby(uint8_t mode)
{
	const uint8_t cmd[] = {SX126X_CMD_SET_STANDBY, mode};

	return write_command(cmd, sizeof(cmd));
}

/*
 * Séquence recommandée par Semtech quand un TCXO est piloté par DIO3 :
 * SetDIO3AsTCXOCtrl, ClearDeviceErrors, Calibrate(all), CalibrateImage.
 */
static int configure_tcxo_and_calibrate(void)
{
	const uint8_t tcxo[] = {SX126X_CMD_SET_DIO3_AS_TCXO, TCXO_VOLTAGE,
				(TCXO_DELAY_STEPS >> 16) & 0xFF, (TCXO_DELAY_STEPS >> 8) & 0xFF,
				TCXO_DELAY_STEPS & 0xFF};
	const uint8_t calib[] = {SX126X_CMD_CALIBRATE, SX126X_CALIBRATE_ALL};
	const uint8_t calib_img[] = {SX126X_CMD_CALIBRATE_IMAGE, SX126X_CAL_IMG_902_928};
	int ret;

	ret = write_command(tcxo, sizeof(tcxo));
	ret = ret ? ret : clear_device_errors();
	ret = ret ? ret : write_command(calib, sizeof(calib));
	/* Calibration complète : BUSY reste haut ~3.5 ms (attendu dans transceive) */
	ret = ret ? ret : write_command(calib_img, sizeof(calib_img));
	ret = ret ? ret : wait_not_busy();
	return ret;
}

static int hard_reset(void)
{
	gpio_pin_set_dt(&reset_gpio, 1); /* NRESET bas */
	k_busy_wait(200);                /* > 100 us requis */
	gpio_pin_set_dt(&reset_gpio, 0);
	k_msleep(1);

	return wait_not_busy();
}

int lora_test_init(void)
{
	int ret;

	if (!spi_is_ready_dt(&bus)) {
		LOG_ERR("Bus SPI non pret");
		return -ENODEV;
	}

	ret = gpio_pin_configure_dt(&reset_gpio, GPIO_OUTPUT_INACTIVE);
	ret = ret ? ret : gpio_pin_configure_dt(&busy_gpio, GPIO_INPUT);
	ret = ret ? ret : gpio_pin_configure_dt(&dio1_gpio, GPIO_INPUT);
	/* Pas d'émission/réception à cette étape : commutateur RF au repos */
	ret = ret ? ret : gpio_pin_configure_dt(&rxen_gpio, GPIO_OUTPUT_INACTIVE);
	if (ret < 0) {
		LOG_ERR("Configuration GPIO LoRa impossible (%d)", ret);
	}
	return ret;
}

#define CHECK(cond, fmt, ...)                                                                  \
	do {                                                                                   \
		if (cond) {                                                                    \
			LOG_INF("  [OK]    " fmt, ##__VA_ARGS__);                                \
		} else {                                                                       \
			LOG_ERR("  [ECHEC] " fmt, ##__VA_ARGS__);                                \
			failures++;                                                            \
		}                                                                              \
	} while (0)

int lora_test_run(void)
{
	int failures = 0;
	uint8_t status = 0;
	uint16_t value = 0;
	uint16_t errors = 0;
	int ret;

	LOG_INF("--- Test SX1262 (SPI direct) ---");

	/* 1. Reset matériel : valide NRESET (IO10) et BUSY (IO11) */
	ret = hard_reset();
	CHECK(ret == 0, "Reset + BUSY relache (%d)", ret);
	if (ret < 0) {
		LOG_ERR("  BUSY reste haut : verifier RESET/BUSY et l'alimentation du module");
		return -EIO;
	}

	/* 2. Statut : valide SCK/MOSI/MISO/NSS. Après reset : STDBY_RC */
	ret = get_status(&status);
	CHECK(ret == 0 && SX126X_STATUS_MODE(status) == SX126X_MODE_STDBY_RC,
	      "GetStatus = 0x%02x (mode %s, cmd %u)", status,
	      mode_names[SX126X_STATUS_MODE(status)], SX126X_STATUS_CMD(status));

	/* 3. Lecture d'un registre à valeur connue */
	ret = read_register_u16(SX126X_REG_LORA_SYNC_WORD, &value);
	CHECK(ret == 0 && value == SX126X_SYNC_WORD_RESET,
	      "Sync word = 0x%04x (attendu 0x%04x)", value, SX126X_SYNC_WORD_RESET);

	/* 4. Écriture puis relecture, puis restauration */
	ret = write_register_u16(SX126X_REG_LORA_SYNC_WORD, SX126X_SYNC_WORD_TEST);
	ret = ret ? ret : read_register_u16(SX126X_REG_LORA_SYNC_WORD, &value);
	CHECK(ret == 0 && value == SX126X_SYNC_WORD_TEST,
	      "Ecriture/relecture = 0x%04x (attendu 0x%04x)", value, SX126X_SYNC_WORD_TEST);
	(void)write_register_u16(SX126X_REG_LORA_SYNC_WORD, SX126X_SYNC_WORD_RESET);

	/* 5. Erreurs au reset : XOSC_START_ERR est normal tant que le TCXO n'est pas configuré */
	ret = get_device_errors(&errors);
	if (ret == 0) {
		LOG_INF("  [INFO]  Device errors apres reset = 0x%04x%s", errors,
			(errors == SX126X_ERR_XOSC_START) ? " (XOSC_START_ERR : attendu avant TCXO)"
							   : "");
	}

	/* 6. TCXO sur DIO3 + calibration : plus aucune erreur attendue */
	ret = configure_tcxo_and_calibrate();
	ret = ret ? ret : get_device_errors(&errors);
	CHECK(ret == 0 && errors == 0,
	      "TCXO %s, %d ms + calibration : device errors = 0x%04x (attendu 0x0000)",
	      TCXO_VOLTAGE == 0x02 ? "1.8 V" : "DIO3", TCXO_DELAY_MS, errors);

	/* 7. Bascule sur l'oscillateur : le chip doit passer en STDBY_XOSC */
	ret = set_standby(SX126X_STANDBY_XOSC);
	ret = ret ? ret : get_status(&status);
	CHECK(ret == 0 && SX126X_STATUS_MODE(status) == SX126X_MODE_STDBY_XOSC,
	      "Passage en STDBY_XOSC : statut 0x%02x (mode %s)", status,
	      mode_names[SX126X_STATUS_MODE(status)]);
	ret = get_device_errors(&errors);
	CHECK(ret == 0 && !(errors & SX126X_ERR_XOSC_START),
	      "TCXO demarre (device errors = 0x%04x)", errors);
	(void)set_standby(SX126X_STANDBY_RC);

	/* 8. État des lignes au repos (informatif) */
	LOG_INF("  [INFO]  BUSY=%d DIO1=%d", gpio_pin_get_dt(&busy_gpio),
		gpio_pin_get_dt(&dio1_gpio));

	if (failures) {
		LOG_ERR("--- SX1262 : %d echec(s) ---", failures);
		return -EIO;
	}

	LOG_INF("--- SX1262 : OK ---");
	return 0;
}
