#include "product_radio.h"
#include "board.h"
#include <stdio.h>
#include <string.h>

static void sleep_radio(ProductRadio *radio, uint32_t now)
{
    board_radio_send("AT+LOWPOWER\r\n");
    radio->phase = RADIO_CONFIRM;
    radio->deadline = now + 600;
}

void product_radio_request(ProductRadio *radio, uint32_t now, bool join, bool startup)
{
    if (radio->phase != RADIO_SLEEP) return;
    uint8_t ignored;
    while (board_radio_byte(&ignored)) {}
    *radio = (ProductRadio){ .phase = RADIO_WAKE, .deadline = now + 40,
                              .join = join, .startup = startup };
    board_radio_send("\xff");
}

static RadioResult response(ProductRadio *radio, uint32_t now, ProductSettings *settings)
{
    if (radio->phase == RADIO_CONFIRM && strstr(radio->line, "+LOWPOWER: SLEEP")) {
        radio->phase = RADIO_SLEEP;
    } else if (radio->phase == RADIO_MODE && strstr(radio->line, "+MODE: LWOTAA")) {
        board_radio_send("AT+JOIN\r\n");
        radio->phase = RADIO_JOIN;
        radio->deadline = now + 45000;
    } else if (radio->phase == RADIO_JOIN) {
        if (strstr(radio->line, "+JOIN: NetID") || strstr(radio->line, "Network joined")) {
            radio->fields = 1;
            const char *address = strstr(radio->line, "DevAddr ");
            if (address) snprintf(radio->joined_status, sizeof radio->joined_status,
                                  "Joined %.16s", address + 8);
        }
        if (strstr(radio->line, "+JOIN: Done") || strstr(radio->line, "Join failed")) {
            sleep_radio(radio, now);
            return radio->fields ? RADIO_JOINED : RADIO_JOIN_FAILED;
        }
    } else if (radio->phase == RADIO_ID && !strncmp(radio->line, "+ID: ", 5)) {
        unsigned bit = strstr(radio->line, "DevAddr") ? 1 :
                       strstr(radio->line, "DevEui") ? 2 :
                       strstr(radio->line, "AppEui") ? 4 : 0;
        if (bit && !(radio->fields & bit)) {
            size_t used = strlen(radio->identity);
            int count = snprintf(radio->identity + used, sizeof radio->identity - used,
                                 "%s\n", radio->line + 5);
            if (count < 0 || (size_t)count >= sizeof radio->identity - used) {
                sleep_radio(radio, now);
                return RADIO_ID_FAILED;
            }
            radio->fields |= bit;
        }
        if (radio->fields == 7) {
            memcpy(settings->radio_id, radio->identity, sizeof settings->radio_id);
            sleep_radio(radio, now);
            return RADIO_ID_READ;
        }
    }
    return RADIO_NO_RESULT;
}

RadioResult product_radio_step(ProductRadio *radio, uint32_t now, ProductSettings *settings)
{
    if (radio->phase == RADIO_SLEEP) return RADIO_NO_RESULT;
    uint8_t byte;
    while (board_radio_byte(&byte)) {
        if (byte == '\n') {
            radio->line[radio->length] = 0;
            RadioResult result = response(radio, now, settings);
            radio->length = 0;
            if (result != RADIO_NO_RESULT) return result;
        } else if (byte >= ' ' && byte <= '~' && radio->length < sizeof radio->line - 1) {
            radio->line[radio->length++] = (char)byte;
        }
    }
    if (radio->phase == RADIO_SLEEP || (int32_t)(now - radio->deadline) < 0) return RADIO_NO_RESULT;
    switch (radio->phase) {
    case RADIO_WAKE:
        if (radio->startup) {
            sleep_radio(radio, now);
        } else {
            board_radio_send(radio->join ? "AT+MODE=LWOTAA\r\n" : "AT+ID\r\n");
            radio->phase = radio->join ? RADIO_MODE : RADIO_ID;
            radio->deadline = now + 1500;
        }
        break;
    case RADIO_ID:
        sleep_radio(radio, now);
        return RADIO_ID_FAILED;
    case RADIO_MODE:
    case RADIO_JOIN:
        sleep_radio(radio, now);
        return RADIO_JOIN_FAILED;
    case RADIO_CONFIRM:
        radio->phase = RADIO_SLEEP;
        return RADIO_SLEEP_FAILED;
    case RADIO_SLEEP:
        break;
    }
    return RADIO_NO_RESULT;
}
