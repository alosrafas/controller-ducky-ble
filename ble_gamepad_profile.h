#pragma once

#include <furi_ble/profile_interface.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CD_BLE_REPORT_SIZE 16

typedef struct {
    volatile bool connected;
    volatile bool secured; // link is encrypted, so the host holds our bond
    volatile uint32_t generation; // bumps on every new connection
    volatile uint32_t secured_at;
    volatile uint32_t cccd_at; // last notification-enabling report CCCD write
    volatile uint32_t link_change_at; // last link change away from fast discovery interval
    volatile bool fast_interval;
} CdBleLink;

extern const FuriHalBleProfileTemplate* cd_ble_profile;

CdBleLink* cd_ble_profile_link(FuriHalBleProfileBase* base);

bool cd_ble_profile_send_report(FuriHalBleProfileBase* base, const uint8_t report[CD_BLE_REPORT_SIZE]);

#ifdef __cplusplus
}
#endif
