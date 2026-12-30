// Bluetooth HID-over-GATT profile that presents Controller Ducky BLE to the
// host as a real Xbox Wireless Controller (Xbox Series X|S model 1914,
// Bluetooth VID 045E / PID 0B13).
//
// macOS GameController, Windows XInput/WGI, Linux xpad and Steam recognise the
// controller from this HID descriptor + the Microsoft PnP ID in the Device
// Information service. The app offers only Xbox controller emulation; all
// Controller/Ducky modes send Xbox input reports.
//
// Input report 1 (16 bytes, Report ID stripped by HOGP):
//   0..1   left stick X    uint16 LE, 0x8000 center, 0xFFFF right
//   2..3   left stick Y    uint16 LE, 0x8000 center, 0xFFFF down
//   4..5   right stick X   uint16 LE, 0x8000 center, 0xFFFF right
//   6..7   right stick Y   uint16 LE, 0x8000 center, 0xFFFF down
//   8..9   left trigger   10-bit 0..1023 (+ 6 pad bits)
//   10..11 right trigger  10-bit 0..1023 (+ 6 pad bits)
//   12     hat switch     low nibble: 0 center, 1 up .. 8 up-left
//   13..14 buttons        15 bits: A, B, X, Y, LB, RB, View, Menu, Guide,
//                          L3, R3 (map below); bit 15 padding
//   15     Share button   bit 0
//
// Output report 3 (8 bytes) carries rumble commands from the host. The
// characteristic exists so hosts see the expected report, but rumble is not
// implemented and the values are ignored.
//
// HID descriptor bytes follow the Xbox One S/Series X Bluetooth descriptor
// reverse-engineered by the Mystfit/ESP32-BLE-CompositeHID and
// lemmingDev/ESP32-BLE-Gamepad projects (MIT).

#include "ble_gamepad_profile.h"

#include <furi.h>
#include <furi_hal_power.h>
#include <furi_hal_version.h>
#include <furi_ble/event_dispatcher.h>
#include <furi_ble/gatt.h>
#include <ble/core/ble_defs.h>
#include <services/battery_service.h>
#include <stdio.h>
#include <string.h>

#define UUID_HID              0x1812
#define UUID_HID_INFO         0x2A4A
#define UUID_REPORT_MAP       0x2A4B
#define UUID_HID_CONTROL      0x2A4C
#define UUID_REPORT           0x2A4D
#define UUID_PROTOCOL_MODE    0x2A4E
#define UUID_REPORT_REFERENCE 0x2908

#define UUID_DEVICE_INFO      0x180A
#define UUID_MANUFACTURER     0x2A29
#define UUID_MODEL_NUMBER     0x2A24
#define UUID_SERIAL_NUMBER    0x2A25
#define UUID_FIRMWARE_REV     0x2A26
#define UUID_HARDWARE_REV     0x2A27
#define UUID_SOFTWARE_REV     0x2A28
#define UUID_PNP_ID           0x2A50

#define CD_XBOX_DEVICE_NAME "Xbox Controller"
#define CD_XBOX_MANUFACTURER "Microsoft"
#define CD_XBOX_MODEL_NUMBER "1.0.0"
#define CD_XBOX_FIRMWARE_REV "0.9.1"
#define CD_XBOX_HARDWARE_REV "1.0.0"
#define CD_XBOX_SOFTWARE_REV "1.0.0"
#define CD_XBOX_SERIAL_NUMBER "3039373130303637313034303231"

// HCI and ST vendor events the profile watches.
#define HCI_EVT_DISCONNECTION_COMPLETE  0x05
#define HCI_EVT_ENCRYPTION_CHANGE       0x08
#define HCI_EVT_LE_META                 0x3E
#define HCI_EVT_VENDOR                  0xFF
#define LE_CONNECTION_COMPLETE          0x01
#define LE_CONNECTION_UPDATE_COMPLETE   0x03
#define LE_ENHANCED_CONNECTION_COMPLETE 0x0A
#define ACI_GATT_ATTRIBUTE_MODIFIED     0x0C01

#define CD_INPUT_REPORT_ID  0x01
#define CD_OUTPUT_REPORT_ID 0x03

// Exact attribute records in our HID service:
// 1 service + 2 Protocol Mode + 2 Report Map + 2 HID Information
// + 2 HID Control Point + 4 Input Report (declaration, value, CCCD,
// Report Reference) + 3 Output Report (declaration, value, Report Reference).
#define CD_HID_ATTR_RECORDS 16

// Compacted Xbox 1914 report descriptor (same fields/ranges as the reference
// 283-byte descriptor, but 220 bytes so it fits Flipper's STM32WB 249-byte
// characteristic update limit).
// clang-format off
static const uint8_t REPORT_MAP[] = {
    0x05, 0x01, 0x09, 0x05, 0xA1, 0x01, 0x85, 0x01, 0x09, 0x01, 0xA1, 0x00,
    0x09, 0x30, 0x09, 0x31, 0x15, 0x00, 0x27, 0xFF, 0xFF, 0x00, 0x00, 0x95,
    0x02, 0x75, 0x10, 0x81, 0x02, 0xC0, 0x09, 0x01, 0xA1, 0x00, 0x09, 0x32,
    0x09, 0x35, 0x81, 0x02, 0xC0, 0x05, 0x02, 0x09, 0xC5, 0x26, 0xFF, 0x03,
    0x95, 0x01, 0x75, 0x0A, 0x81, 0x02, 0x25, 0x00, 0x75, 0x06, 0x81, 0x03,
    0x09, 0xC4, 0x26, 0xFF, 0x03, 0x75, 0x0A, 0x81, 0x02, 0x25, 0x00, 0x75,
    0x06, 0x81, 0x03, 0x05, 0x01, 0x09, 0x39, 0x15, 0x01, 0x25, 0x08, 0x35,
    0x00, 0x46, 0x3B, 0x01, 0x66, 0x14, 0x00, 0x75, 0x04, 0x95, 0x01, 0x81,
    0x42, 0x15, 0x00, 0x25, 0x00, 0x35, 0x00, 0x45, 0x00, 0x65, 0x00, 0x75,
    0x04, 0x95, 0x01, 0x81, 0x03, 0x05, 0x09, 0x19, 0x01, 0x29, 0x0F, 0x25,
    0x01, 0x75, 0x01, 0x95, 0x0F, 0x81, 0x02, 0x25, 0x00, 0x75, 0x01, 0x95,
    0x01, 0x81, 0x03, 0x05, 0x0C, 0x0A, 0xB2, 0x00, 0x25, 0x01, 0x75, 0x01,
    0x95, 0x01, 0x81, 0x02, 0x25, 0x00, 0x75, 0x07, 0x81, 0x03, 0x05, 0x0F,
    0x09, 0x21, 0x85, 0x03, 0xA1, 0x02, 0x09, 0x97, 0x15, 0x00, 0x25, 0x01,
    0x75, 0x04, 0x95, 0x01, 0x91, 0x02, 0x25, 0x00, 0x75, 0x04, 0x91, 0x03,
    0x09, 0x70, 0x25, 0x64, 0x75, 0x08, 0x95, 0x04, 0x91, 0x02, 0x09, 0x50,
    0x66, 0x01, 0x10, 0x55, 0x0E, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x01,
    0x91, 0x02, 0x09, 0xA7, 0x91, 0x02, 0x65, 0x00, 0x55, 0x00, 0x09, 0x7C,
    0x91, 0x02, 0xC0, 0xC0,
};
// clang-format on

// bcdHID 1.11, country 0, RemoteWake | NormallyConnectable.
static const uint8_t HID_INFO[] = {0x11, 0x01, 0x00, 0x03};
static const uint8_t HID_CONTROL[] = {0x00};
static const uint8_t PROTOCOL_MODE[] = {0x01}; // Report Protocol Mode

static const uint8_t INPUT_REPORT_REFERENCE[] = {CD_INPUT_REPORT_ID, 0x01}; // input
static const uint8_t OUTPUT_REPORT_REFERENCE[] = {CD_OUTPUT_REPORT_ID, 0x02}; // output

// Neutral Xbox input report: sticks centered, triggers released, hat 0,
// no buttons/share.
static const uint8_t REPORT_INIT[CD_BLE_REPORT_SIZE] = {
    0x00, 0x80, 0x00, 0x80, 0x00, 0x80, 0x00, 0x80,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const uint8_t OUTPUT_REPORT_INIT[8] = {0};

// PnP ID: Vendor ID Source = USB (0x02), Vendor 0x045E (Microsoft),
// Product 0x0B13 (Xbox Wireless Controller, Bluetooth), version 0x0509.
static const uint8_t PNP_ID[] = {0x02, 0x5E, 0x04, 0x13, 0x0B, 0x09, 0x05};

static bool report_reference_data(const void* context, const uint8_t** data, uint16_t* len) {
    *len = 2;
    if(data) *data = (const uint8_t*)context;
    return false;
}

static BleGattCharacteristicDescriptorParams input_report_reference = {
    .uuid_type = UUID_TYPE_16,
    .uuid.Char_UUID_16 = UUID_REPORT_REFERENCE,
    .data_callback.fn = report_reference_data,
    .data_callback.context = INPUT_REPORT_REFERENCE,
    .max_length = sizeof(INPUT_REPORT_REFERENCE),
    .security_permissions = ATTR_PERMISSION_NONE,
    .access_permissions = ATTR_ACCESS_READ_ONLY,
    .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,
    .is_variable = CHAR_VALUE_LEN_CONSTANT,
};

static BleGattCharacteristicDescriptorParams output_report_reference = {
    .uuid_type = UUID_TYPE_16,
    .uuid.Char_UUID_16 = UUID_REPORT_REFERENCE,
    .data_callback.fn = report_reference_data,
    .data_callback.context = OUTPUT_REPORT_REFERENCE,
    .max_length = sizeof(OUTPUT_REPORT_REFERENCE),
    .security_permissions = ATTR_PERMISSION_NONE,
    .access_permissions = ATTR_ACCESS_READ_ONLY,
    .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,
    .is_variable = CHAR_VALUE_LEN_CONSTANT,
};

#define CHAR(char_name, char_uuid, value, len, props, descriptor) \
    {                                                             \
        .name = (char_name),                                      \
        .descriptor_params = (descriptor),                        \
        .data_prop_type = FlipperGattCharacteristicDataFixed,     \
        .data.fixed.ptr = (const uint8_t*)(value),                \
        .data.fixed.length = (len),                               \
        .uuid.Char_UUID_16 = (char_uuid),                         \
        .uuid_type = UUID_TYPE_16,                                \
        .char_properties = (props),                               \
        .security_permissions = ATTR_PERMISSION_NONE,             \
        .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,                 \
        .is_variable = CHAR_VALUE_LEN_CONSTANT,                   \
    }

typedef enum {
    CdCharProtocolMode,
    CdCharReportMap,
    CdCharHidInfo,
    CdCharHidControl,
    CdCharInputReport,
    CdCharOutputReport,
    CdCharCount,
} CdChar;

static const BleGattCharacteristicParams CHARS[CdCharCount] = {
    [CdCharProtocolMode] = CHAR(
        "Protocol Mode",
        UUID_PROTOCOL_MODE,
        PROTOCOL_MODE,
        sizeof(PROTOCOL_MODE),
        CHAR_PROP_READ | CHAR_PROP_WRITE_WITHOUT_RESP,
        NULL),
    [CdCharReportMap] =
        CHAR(
            "Report Map",
            UUID_REPORT_MAP,
            REPORT_MAP,
            sizeof(REPORT_MAP),
            CHAR_PROP_READ,
            NULL),
    [CdCharHidInfo] =
        CHAR("HID Information", UUID_HID_INFO, HID_INFO, sizeof(HID_INFO), CHAR_PROP_READ, NULL),
    [CdCharHidControl] = CHAR(
        "HID Control Point",
        UUID_HID_CONTROL,
        HID_CONTROL,
        sizeof(HID_CONTROL),
        CHAR_PROP_WRITE_WITHOUT_RESP,
        NULL),
    [CdCharInputReport] = CHAR(
        "Input Report",
        UUID_REPORT,
        REPORT_INIT,
        sizeof(REPORT_INIT),
        CHAR_PROP_READ | CHAR_PROP_NOTIFY,
        &input_report_reference),
    [CdCharOutputReport] = CHAR(
        "Output Report",
        UUID_REPORT,
        OUTPUT_REPORT_INIT,
        sizeof(OUTPUT_REPORT_INIT),
        CHAR_PROP_READ | CHAR_PROP_WRITE | CHAR_PROP_WRITE_WITHOUT_RESP,
        &output_report_reference),
};

// Device Information service values. These mirror the identity a real Xbox
// Series X|S controller exposes over Bluetooth: Microsoft + the Xbox PnP ID
// is what makes macOS/Windows/Linux load their native Xbox controller driver.
#define DEV_INFO_CHAR(label, char_uuid, value, len)       \
    {                                                     \
        .name = (label),                                  \
        .descriptor_params = NULL,                        \
        .data_prop_type = FlipperGattCharacteristicDataFixed, \
        .data.fixed.ptr = (const uint8_t*)(value),        \
        .data.fixed.length = (len),                       \
        .uuid.Char_UUID_16 = (char_uuid),                 \
        .uuid_type = UUID_TYPE_16,                        \
        .char_properties = CHAR_PROP_READ,                \
        .security_permissions = ATTR_PERMISSION_NONE,     \
        .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,         \
        .is_variable = CHAR_VALUE_LEN_CONSTANT,           \
    }

typedef enum {
    CdDevInfoManufacturer,
    CdDevInfoModel,
    CdDevInfoSerial,
    CdDevInfoFirmware,
    CdDevInfoHardware,
    CdDevInfoSoftware,
    CdDevInfoPnpId,
    CdDevInfoCharCount,
} CdDevInfoChar;

#define CD_DEV_INFO_ATTR_RECORDS (1 + 2 * CdDevInfoCharCount)

static const BleGattCharacteristicParams DEV_INFO_CHARS[CdDevInfoCharCount] = {
    [CdDevInfoManufacturer] = DEV_INFO_CHAR(
        "Manufacturer Name",
        UUID_MANUFACTURER,
        CD_XBOX_MANUFACTURER,
        sizeof(CD_XBOX_MANUFACTURER) - 1),
    [CdDevInfoModel] = DEV_INFO_CHAR(
        "Model Number",
        UUID_MODEL_NUMBER,
        CD_XBOX_MODEL_NUMBER,
        sizeof(CD_XBOX_MODEL_NUMBER) - 1),
    [CdDevInfoSerial] = DEV_INFO_CHAR(
        "Serial Number",
        UUID_SERIAL_NUMBER,
        CD_XBOX_SERIAL_NUMBER,
        sizeof(CD_XBOX_SERIAL_NUMBER) - 1),
    [CdDevInfoFirmware] = DEV_INFO_CHAR(
        "Firmware Revision",
        UUID_FIRMWARE_REV,
        CD_XBOX_FIRMWARE_REV,
        sizeof(CD_XBOX_FIRMWARE_REV) - 1),
    [CdDevInfoHardware] = DEV_INFO_CHAR(
        "Hardware Revision",
        UUID_HARDWARE_REV,
        CD_XBOX_HARDWARE_REV,
        sizeof(CD_XBOX_HARDWARE_REV) - 1),
    [CdDevInfoSoftware] = DEV_INFO_CHAR(
        "Software Revision",
        UUID_SOFTWARE_REV,
        CD_XBOX_SOFTWARE_REV,
        sizeof(CD_XBOX_SOFTWARE_REV) - 1),
    [CdDevInfoPnpId] = DEV_INFO_CHAR("PnP ID", UUID_PNP_ID, PNP_ID, sizeof(PNP_ID)),
};

typedef struct {
    FuriHalBleProfileBase base;
    GapSvcEventHandler* event_handler;
    uint16_t svc_handle;
    uint16_t char_svc[CdCharCount];
    BleGattCharacteristicInstance chars[CdCharCount];
    uint16_t dev_info_handle;
    BleGattCharacteristicInstance dev_info_chars[CdDevInfoCharCount];
    BleServiceBattery* battery_svc;
    uint16_t conn_handle;
    CdBleLink link;
} CdBleProfile;

static uint16_t le16(const uint8_t* p) {
    return p[0] | (p[1] << 8);
}

// Runs in the BLE event thread for every event.
static BleEventAckStatus cd_event(void* event, void* context) {
    CdBleProfile* profile = context;
    CdBleLink* link = &profile->link;
    // Transport packet: type, then event code, parameter length, parameters.
    const uint8_t* evt = (const uint8_t*)event + 1;
    const uint8_t* p = evt + 2;
    uint32_t now = furi_get_tick();

    switch(evt[0]) {
    case HCI_EVT_LE_META:
        if((p[0] == LE_CONNECTION_COMPLETE || p[0] == LE_ENHANCED_CONNECTION_COMPLETE) &&
           p[1] == 0) {
            const uint8_t* params = p + (p[0] == LE_CONNECTION_COMPLETE ? 12 : 24);
            profile->conn_handle = le16(p + 2);
            link->secured = false;
            link->cccd_at = 0;
            link->link_change_at = 0;
            link->fast_interval = le16(params) == 6;
            link->generation++;
            link->connected = true;
        } else if(p[0] == LE_CONNECTION_UPDATE_COMPLETE && p[1] == 0) {
            uint16_t interval = le16(p + 4);
            uint16_t latency = le16(p + 6);
            // 7.5 ms: the host is discovering GATT. 20 ms with no latency: the
            // link the host settles on once it has set the device up.
            bool fast = interval == 6;
            if((link->fast_interval && !fast) || (interval == 16 && latency == 0))
                link->link_change_at = now | 1;
            link->fast_interval = fast;
        }
        break;
    case HCI_EVT_ENCRYPTION_CHANGE:
        if(p[0] == 0 && p[3]) {
            link->secured_at = now | 1;
            link->secured = true;
        }
        break;
    case HCI_EVT_DISCONNECTION_COMPLETE:
        if(p[0] == 0 && le16(p + 1) == profile->conn_handle) {
            link->connected = false;
            link->secured = false;
        }
        break;
    case HCI_EVT_VENDOR:
        if(le16(p) == ACI_GATT_ATTRIBUTE_MODIFIED) {
            const uint8_t* d = p + 2;
            uint16_t attr = le16(d + 2);
            // An Input Report characteristic's CCCD follows its value.
            if(attr == (uint16_t)(profile->chars[CdCharInputReport].handle + 2) &&
               le16(d + 6) >= 1 && (d[8] & 0x01))
                link->cccd_at = now | 1;
            // Claim writes to our HID service so they don't stall GATT; other
            // events still go through the normal GAP/app path.
            if(attr > profile->svc_handle &&
               attr < (uint16_t)(profile->svc_handle + CD_HID_ATTR_RECORDS))
                return BleEventAckFlowEnable;
        }
        break;
    default:
        break;
    }
    return BleEventNotAck;
}



static FuriHalBleProfileBase* cd_profile_start(FuriHalBleProfileParams params) {
    UNUSED(params);
    CdBleProfile* profile = malloc(sizeof(CdBleProfile));
    memset(profile, 0, sizeof(CdBleProfile));
    profile->base.config = cd_ble_profile;

    Service_UUID_t hid_uuid = {.Service_UUID_16 = UUID_HID};
    furi_check(ble_gatt_service_add(
        UUID_TYPE_16, &hid_uuid, PRIMARY_SERVICE, CD_HID_ATTR_RECORDS, &profile->svc_handle));

    for(CdChar c = 0; c < CdCharCount; c++) {
        profile->char_svc[c] = profile->svc_handle;
        ble_gatt_characteristic_init(profile->char_svc[c], &CHARS[c], &profile->chars[c]);
        ble_gatt_characteristic_update(profile->char_svc[c], &profile->chars[c], NULL);
    }

    Service_UUID_t dev_info_uuid = {.Service_UUID_16 = UUID_DEVICE_INFO};
    furi_check(ble_gatt_service_add(
        UUID_TYPE_16,
        &dev_info_uuid,
        PRIMARY_SERVICE,
        CD_DEV_INFO_ATTR_RECORDS,
        &profile->dev_info_handle));
    for(CdDevInfoChar c = 0; c < CdDevInfoCharCount; c++) {
        ble_gatt_characteristic_init(
            profile->dev_info_handle, &DEV_INFO_CHARS[c], &profile->dev_info_chars[c]);
        ble_gatt_characteristic_update(
            profile->dev_info_handle, &profile->dev_info_chars[c], NULL);
    }

    profile->event_handler = ble_event_dispatcher_register_svc_handler(cd_event, profile);

    profile->battery_svc = ble_svc_battery_start(true);
    furi_check(profile->battery_svc);
    ble_svc_battery_update_level(profile->battery_svc, furi_hal_power_get_pct());
    ble_svc_battery_update_power_state(profile->battery_svc, furi_hal_power_is_charging());

    return &profile->base;
}

static void cd_profile_stop(FuriHalBleProfileBase* base) {
    furi_check(base && base->config == cd_ble_profile);
    CdBleProfile* profile = (CdBleProfile*)base;
    ble_event_dispatcher_unregister_svc_handler(profile->event_handler);
    ble_svc_battery_stop(profile->battery_svc);
    for(CdChar c = 0; c < CdCharCount; c++) {
        ble_gatt_characteristic_delete(profile->char_svc[c], &profile->chars[c]);
    }
    ble_gatt_service_delete(profile->svc_handle);
    for(CdDevInfoChar c = 0; c < CdDevInfoCharCount; c++) {
        ble_gatt_characteristic_delete(profile->dev_info_handle, &profile->dev_info_chars[c]);
    }
    ble_gatt_service_delete(profile->dev_info_handle);
    free(profile);
}

static void cd_profile_get_gap_config(GapConfig* config, FuriHalBleProfileParams params) {
    UNUSED(params);
    furi_check(config);
    memset(config, 0, sizeof(GapConfig));

    // Standard HOGP advertising: HID service UUID + local name.
    config->adv_service.UUID_Type = UUID_TYPE_16;
    config->adv_service.Service_UUID_16 = UUID_HID;

    // adv_name[0] is the AD type byte; gap.c skips it for the name.
    // adv_name is only 21 bytes on Flipper, so the full retail name
    // "Xbox Wireless Controller" cannot fit; PnP ID identifies the controller.
    _Static_assert(
        sizeof(CD_XBOX_DEVICE_NAME) <= sizeof(((GapConfig*)0)->adv_name) - 1,
        "CD_XBOX_DEVICE_NAME too long for GapConfig.adv_name");
    snprintf(
        config->adv_name,
        sizeof(config->adv_name),
        "%c%s",
        AD_TYPE_COMPLETE_LOCAL_NAME,
        CD_XBOX_DEVICE_NAME);

    config->appearance_char = 0x03C4; // Gamepad
    config->bonding_mode = true;
    // Just Works: hosts pair without needing a PIN dialog on the Flipper.
    config->pairing_method = GapPairingNone;

    // Address of its own, separate from the Flipper's other BLE profiles.
    memcpy(config->mac_address, furi_hal_version_get_ble_mac(), sizeof(config->mac_address));
    config->mac_address[2] += 7;
    config->mac_address[0] ^= 0x6B;

    config->conn_param.conn_int_min = 0x06; // 7.5 ms
    config->conn_param.conn_int_max = 0x18; // 30 ms
    config->conn_param.slave_latency = 0;
    config->conn_param.supervisor_timeout = 0;
}

static const FuriHalBleProfileTemplate cd_profile_template = {
    .start = cd_profile_start,
    .stop = cd_profile_stop,
    .get_gap_config = cd_profile_get_gap_config,
};

const FuriHalBleProfileTemplate* cd_ble_profile = &cd_profile_template;

CdBleLink* cd_ble_profile_link(FuriHalBleProfileBase* base) {
    furi_check(base && base->config == cd_ble_profile);
    return &((CdBleProfile*)base)->link;
}

// ble_gatt_characteristic_update() returns true when it failed.
bool cd_ble_profile_send_report(FuriHalBleProfileBase* base, const uint8_t report[CD_BLE_REPORT_SIZE]) {
    furi_check(base && base->config == cd_ble_profile);
    CdBleProfile* profile = (CdBleProfile*)base;
    return !ble_gatt_characteristic_update(
        profile->char_svc[CdCharInputReport], &profile->chars[CdCharInputReport], report);
}
