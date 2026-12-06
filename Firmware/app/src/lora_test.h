/* SPDX-License-Identifier: Apache-2.0 */
#ifndef APP_LORA_TEST_H_
#define APP_LORA_TEST_H_

/* Configure les GPIO et le bus SPI du SX1262. */
int lora_test_init(void);

/* Vérifie le câblage du SX1262 en SPI direct. Retourne 0 si tout est OK. */
int lora_test_run(void);

#endif /* APP_LORA_TEST_H_ */
