#include "product_flash.h"
#include "board.h"
#include "stm32f4xx_hal.h"
#include <stddef.h>
#include <string.h>

/* Reserve the last two 4 KiB sectors of the W25Q16 for settings. */
enum { SLOT_A = 0x1fe000, SLOT_B = 0x1ff000, SIGNATURE = 0x4d415131 };

typedef struct {
    uint32_t magic;
    ProductSettings settings;
    uint32_t checksum;
} Record;

static void command(uint8_t opcode)
{
    board_flash_select(true);
    board_flash_byte(opcode);
    board_flash_select(false);
}

static void addressed(uint8_t opcode, uint32_t address)
{
    board_flash_select(true);
    board_flash_byte(opcode);
    board_flash_byte(address >> 16);
    board_flash_byte(address >> 8);
    board_flash_byte(address);
}

static bool wake(void)
{
    command(0xab);
    HAL_Delay(1);
    board_flash_select(true);
    board_flash_byte(0x9f);
    uint8_t manufacturer = board_flash_byte(0xff);
    board_flash_byte(0xff);
    uint8_t size = board_flash_byte(0xff);
    board_flash_select(false);
    return manufacturer == 0xef && size == 0x15;
}

static bool wait_ready(uint32_t limit)
{
    uint32_t started = HAL_GetTick();
    do {
        board_flash_select(true);
        board_flash_byte(0x05);
        uint8_t status = board_flash_byte(0xff);
        board_flash_select(false);
        if (!(status & 1u)) return true;
        HAL_Delay(1);
    } while (HAL_GetTick() - started < limit);
    return false;
}

static uint32_t checksum(const Record *record)
{
    const uint8_t *bytes = (const uint8_t *)record;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < offsetof(Record, checksum); ++i) hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

static bool read_record(uint32_t address, Record *record)
{
    uint8_t *bytes = (uint8_t *)record;
    addressed(0x03, address);
    for (size_t i = 0; i < sizeof *record; ++i) bytes[i] = board_flash_byte(0xff);
    board_flash_select(false);
    return record->magic == SIGNATURE && record->checksum == checksum(record) &&
           record->settings.inversion <= 2 &&
           memchr(record->settings.radio_id, 0, sizeof record->settings.radio_id);
}

bool product_flash_load(ProductSettings *settings)
{
    Record a, b;
    bool ready = wake();
    bool have_a = ready && read_record(SLOT_A, &a);
    bool have_b = ready && read_record(SLOT_B, &b);
    command(0xb9);
    if (have_a || have_b) {
        *settings = have_b && (!have_a || (int32_t)(b.settings.sequence - a.settings.sequence) > 0)
                    ? b.settings : a.settings;
    }
    return ready;
}

bool product_flash_save(ProductSettings *settings)
{
    bool saved = false;
    if (wake() && wait_ready(500)) {
        Record record = { .magic = SIGNATURE, .settings = *settings };
        record.settings.sequence++;
        record.checksum = checksum(&record);
        uint32_t address = record.settings.sequence & 1u ? SLOT_A : SLOT_B;
        command(0x06);
        addressed(0x20, address);
        board_flash_select(false);
        if (wait_ready(500)) {
            command(0x06);
            addressed(0x02, address);
            const uint8_t *bytes = (const uint8_t *)&record;
            for (size_t i = 0; i < sizeof record; ++i) board_flash_byte(bytes[i]);
            board_flash_select(false);
            Record verified;
            saved = wait_ready(20) && read_record(address, &verified) &&
                    verified.checksum == record.checksum;
            if (saved) settings->sequence = record.settings.sequence;
        }
    }
    command(0xb9);
    return saved;
}
