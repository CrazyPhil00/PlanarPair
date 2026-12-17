/**
 * @file    bt_link_key_flash.c
 * @brief   Persistent STM32L476 internal Flash link-key database (Bank 2, Page 255 @ 0x080FF800).
 */

#include "bt_link_key_flash.h"
#include "stm32l4xx_hal.h"

#include <stdint.h>
#include <string.h>

#define LINK_KEY_FLASH_ADDR     0x080FF800UL /* STM32L476RG: Bank 2, Page 255 (last 2 KB page) */
#define LINK_KEY_FLASH_BANK     FLASH_BANK_2
#define LINK_KEY_FLASH_PAGE     255U
#define LINK_KEY_FLASH_MAGIC    0x50504C4BUL /* "PPLK" */
#define LINK_KEY_MAX_ENTRIES    8U

typedef struct {
    uint8_t bd_addr[6];
    uint8_t link_key_type;
    uint8_t valid;
    uint8_t link_key[16];
} link_key_slot_t; /* 24 bytes */

typedef struct {
    uint32_t        magic;
    uint32_t        version;
    link_key_slot_t slots[LINK_KEY_MAX_ENTRIES];
} link_key_store_t; /* 8 + 8 * 24 = 200 bytes (25 x 64-bit doublewords) */

static link_key_store_t s_store;
static uint8_t          s_loaded = 0U;

static void flash_load(void)
{
    const link_key_store_t *flash_ptr = (const link_key_store_t *)LINK_KEY_FLASH_ADDR;
    if ((flash_ptr->magic == LINK_KEY_FLASH_MAGIC) && (flash_ptr->version == 1U)) {
        memcpy(&s_store, flash_ptr, sizeof(s_store));
    } else {
        memset(&s_store, 0, sizeof(s_store));
        s_store.magic   = LINK_KEY_FLASH_MAGIC;
        s_store.version = 1U;
    }
    s_loaded = 1U;
}

static void flash_save(void)
{
    s_store.magic   = LINK_KEY_FLASH_MAGIC;
    s_store.version = 1U;

    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);

    FLASH_EraseInitTypeDef erase = {0};
    erase.TypeErase = FLASH_TYPEERASE_PAGES;
    erase.Banks     = LINK_KEY_FLASH_BANK;
    erase.Page      = LINK_KEY_FLASH_PAGE;
    erase.NbPages   = 1U;

    uint32_t page_error = 0U;
    if (HAL_FLASHEx_Erase(&erase, &page_error) == HAL_OK) {
        const uint64_t *src = (const uint64_t *)&s_store;
        uint32_t num_dw     = sizeof(s_store) / sizeof(uint64_t);
        uint32_t addr       = LINK_KEY_FLASH_ADDR;
        for (uint32_t i = 0U; i < num_dw; i++) {
            if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr, src[i]) != HAL_OK) {
                break;
            }
            addr += 8U;
        }
    }

    HAL_FLASH_Lock();
}

static void db_open(void)
{
    if (!s_loaded) {
        flash_load();
    }
}

static void db_set_local_bd_addr(bd_addr_t bd_addr)
{
    (void)bd_addr;
}

static void db_close(void)
{
}

static int db_get_link_key(bd_addr_t bd_addr, link_key_t link_key, link_key_type_t *link_key_type)
{
    if (!s_loaded) {
        flash_load();
    }
    for (uint32_t i = 0U; i < LINK_KEY_MAX_ENTRIES; i++) {
        if (s_store.slots[i].valid && (memcmp(s_store.slots[i].bd_addr, bd_addr, 6U) == 0)) {
            memcpy(link_key, s_store.slots[i].link_key, 16U);
            if (link_key_type != NULL) {
                *link_key_type = (link_key_type_t)s_store.slots[i].link_key_type;
            }
            return 1;
        }
    }
    return 0;
}

static void db_put_link_key(bd_addr_t bd_addr, link_key_t link_key, link_key_type_t link_key_type)
{
    if (!s_loaded) {
        flash_load();
    }

    int slot = -1;
    /* Update existing entry if present */
    for (uint32_t i = 0U; i < LINK_KEY_MAX_ENTRIES; i++) {
        if (s_store.slots[i].valid && (memcmp(s_store.slots[i].bd_addr, bd_addr, 6U) == 0)) {
            /* Skip Flash write if key & type are already identical */
            if ((s_store.slots[i].link_key_type == (uint8_t)link_key_type) &&
                (memcmp(s_store.slots[i].link_key, link_key, 16U) == 0)) {
                return;
            }
            slot = (int)i;
            break;
        }
    }
    /* Otherwise pick first empty slot */
    if (slot < 0) {
        for (uint32_t i = 0U; i < LINK_KEY_MAX_ENTRIES; i++) {
            if (!s_store.slots[i].valid) {
                slot = (int)i;
                break;
            }
        }
    }
    /* If full, overwrite oldest slot (0) after shifting */
    if (slot < 0) {
        memmove(&s_store.slots[0], &s_store.slots[1], (LINK_KEY_MAX_ENTRIES - 1U) * sizeof(link_key_slot_t));
        slot = (int)(LINK_KEY_MAX_ENTRIES - 1U);
    }

    memcpy(s_store.slots[slot].bd_addr, bd_addr, 6U);
    memcpy(s_store.slots[slot].link_key, link_key, 16U);
    s_store.slots[slot].link_key_type = (uint8_t)link_key_type;
    s_store.slots[slot].valid         = 1U;
    flash_save();
}

static void db_delete_link_key(bd_addr_t bd_addr)
{
    if (!s_loaded) {
        flash_load();
    }
    for (uint32_t i = 0U; i < LINK_KEY_MAX_ENTRIES; i++) {
        if (s_store.slots[i].valid && (memcmp(s_store.slots[i].bd_addr, bd_addr, 6U) == 0)) {
            memset(&s_store.slots[i], 0, sizeof(link_key_slot_t));
            flash_save();
            return;
        }
    }
}

static int db_iterator_init(btstack_link_key_iterator_t *it)
{
    if (!s_loaded) {
        flash_load();
    }
    it->context = (void *)(uintptr_t)0U;
    return 1;
}

static int db_iterator_get_next(btstack_link_key_iterator_t *it, bd_addr_t bd_addr,
                                link_key_t link_key, link_key_type_t *link_key_type)
{
    uintptr_t idx = (uintptr_t)it->context;
    while (idx < LINK_KEY_MAX_ENTRIES) {
        if (s_store.slots[idx].valid) {
            memcpy(bd_addr, s_store.slots[idx].bd_addr, 6U);
            memcpy(link_key, s_store.slots[idx].link_key, 16U);
            if (link_key_type != NULL) {
                *link_key_type = (link_key_type_t)s_store.slots[idx].link_key_type;
            }
            it->context = (void *)(idx + 1U);
            return 1;
        }
        idx++;
    }
    it->context = (void *)idx;
    return 0;
}

static void db_iterator_done(btstack_link_key_iterator_t *it)
{
    (void)it;
}

static const btstack_link_key_db_t s_bt_link_key_flash_db = {
    .open              = db_open,
    .set_local_bd_addr = db_set_local_bd_addr,
    .close             = db_close,
    .get_link_key      = db_get_link_key,
    .put_link_key      = db_put_link_key,
    .delete_link_key   = db_delete_link_key,
    .iterator_init     = db_iterator_init,
    .iterator_get_next = db_iterator_get_next,
    .iterator_done     = db_iterator_done,
};

const btstack_link_key_db_t *bt_link_key_flash_instance(void)
{
    return &s_bt_link_key_flash_db;
}
