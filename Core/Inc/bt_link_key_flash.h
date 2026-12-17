/**
 * @file    bt_link_key_flash.h
 * @brief   Persistent STM32L476 internal Flash link-key database for BTstack.
 *
 * Uses the last 2 KB Flash page (Bank 2, Page 255 @ 0x080FF800) so paired
 * Bluetooth link keys survive power cycles and firmware re-flashes.
 */

#ifndef BT_LINK_KEY_FLASH_H
#define BT_LINK_KEY_FLASH_H

#ifdef __cplusplus
extern "C" {
#endif

#include "classic/btstack_link_key_db.h"

const btstack_link_key_db_t *bt_link_key_flash_instance(void);

#ifdef __cplusplus
}
#endif

#endif /* BT_LINK_KEY_FLASH_H */
