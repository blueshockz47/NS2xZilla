/*
 * OunceMTP - usb:ds transport (Switch / Switch 2 via libounce).
 * SPDX-License-Identifier: ISC
 *
 * Presents the console as a standard MTP device: one interface, class
 * 0x06/0x01/0x01 (Still Image / PTP) with the string "MTP", bulk IN + bulk
 * OUT + interrupt IN. Windows, macOS (via OpenMTP / Android File Transfer)
 * and Linux (libmtp / gvfs / KIO) bind their built-in MTP drivers to that
 * without any driver install, which is the point of using MTP over a
 * custom usbComms protocol.
 *
 * VID:PID 057e:201d is the one Atmosphère's "haze" MTP server uses, and is
 * in libmtp's device table, so Linux applies the right quirk flags.
 *
 * Every wait is sliced (WAIT_SLICE_NS) so the worker notices the stop flag
 * and cable pulls promptly instead of blocking forever inside usb:ds.
 *
 * This integration uses only the Ounce SDK registration path from
 * NS2xUSBDirect RC1. It does not probe or retry undocumented IPC shapes.
 */
#include "transport.h"
#include "status.h"

#include <stdio.h>
#include <string.h>
#include <switch.h>

#define MTP_VID 0x057e
#define MTP_PID 0x201d
#define WAIT_SLICE_NS 100000000ull   /* 100 ms */

static UsbDsInterface *g_intf;
static UsbDsEndpoint  *g_ep_in, *g_ep_out, *g_ep_irq;
static bool     g_rd_posted, g_wr_posted;
static u32      g_rd_urb, g_wr_urb;
static u32      g_mps = 512;
static Result   g_last_rc;
static const char *g_fail_step = "";
static volatile int *g_stop;
static char     g_serial[32] = "OUNCEMTP0001";

void tp_set_stop_flag(volatile int *flag) { g_stop = flag; }
void tp_set_serial(const char *serial)
{
    if (serial && serial[0]) {
        strncpy(g_serial, serial, sizeof(g_serial) - 1);
        g_serial[sizeof(g_serial) - 1] = 0;
    }
}
u32 tp_last_result(void) { return g_last_rc; }
const char *tp_last_step(void) { return g_fail_step; }

static bool stopping(void) { return g_stop && __atomic_load_n(g_stop,__ATOMIC_ACQUIRE); }

/* A fatal setup step: records which call failed, for the error screen. */
#define TRY(step, x) do { Result _rc = (x); if (R_FAILED(_rc)) { g_last_rc = _rc; g_fail_step = (step); return TP_ERROR; } } while (0)

static const u8 k_bos[0x16] = {
    0x05, USB_DT_BOS, 0x16, 0x00, 0x02,
    0x07, USB_DT_DEVICE_CAPABILITY, 0x02, 0x02, 0x00, 0x00, 0x00,
    0x0A, USB_DT_DEVICE_CAPABILITY, 0x03, 0x00, 0x0E, 0x00, 0x03, 0x00, 0x00, 0x00,
};

/*
 * SDK registration sequence adapted from Kai-MTP v3.0.0 (b0a3b72).
 * Copyright (c) 2026 OunceMTP contributors. ISC.
 * See licenses/Kai-MTP-ISC.txt.
 */
static bool g_usb_initialized;
static Result append_sdk_speed_config(UsbDeviceSpeed speed,
                                  const struct usb_interface_descriptor *intf,
                                  const struct usb_endpoint_descriptor *eps,
                                  const struct usb_ss_endpoint_companion_descriptor *comp)
{
    Result rc = usbDsInterface_AppendConfigurationData(g_intf, speed, intf, USB_DT_INTERFACE_SIZE);
    if (R_FAILED(rc)) return rc;
    for (int i = 0; i < 3; i++) {
        rc = usbDsInterface_AppendConfigurationData(g_intf, speed, &eps[i], USB_DT_ENDPOINT_SIZE);
        if (R_FAILED(rc)) return rc;
        if (comp) {
            rc = usbDsInterface_AppendConfigurationData(g_intf, speed, &comp[i], USB_DT_SS_ENDPOINT_COMPANION_SIZE);
            if (R_FAILED(rc)) return rc;
        }
    }
    return 0;
}

static int setup_sdk_device(void)
{
    g_fail_step = "";
    g_last_rc = 0;

    TRY("open usb:ds", usbDsInitialize());
    g_usb_initialized = true;

    static const u16 langs[1] = { 0x0409 }; /* en-US */
    u8 iManufacturer = 0, iProduct = 0, iSerial = 0, iInterface = 0;
    TRY("language string",    usbDsAddUsbLanguageStringDescriptor(NULL, langs, 1));
    TRY("manufacturer str",   usbDsAddUsbStringDescriptor(&iManufacturer, "Nintendo"));
    TRY("product str",        usbDsAddUsbStringDescriptor(&iProduct, "NS2xZilla"));
    TRY("serial str",         usbDsAddUsbStringDescriptor(&iSerial, g_serial));
    TRY("interface str",      usbDsAddUsbStringDescriptor(&iInterface, "MTP"));

    struct usb_device_descriptor dev = {
        .bLength            = USB_DT_DEVICE_SIZE,
        .bDescriptorType    = USB_DT_DEVICE,
        .bcdUSB             = 0x0110,
        .bDeviceClass       = 0x00,
        .bDeviceSubClass    = 0x00,
        .bDeviceProtocol    = 0x00,
        .bMaxPacketSize0    = 0x40,
        .idVendor           = MTP_VID,
        .idProduct          = MTP_PID,
        .bcdDevice          = 0x0100,
        .iManufacturer      = iManufacturer,
        .iProduct           = iProduct,
        .iSerialNumber      = iSerial,
        .bNumConfigurations = 0x01,
    };
    TRY("USB 1 device desc",  usbDsSetUsbDeviceDescriptor(UsbDeviceSpeed_Full, &dev));
    dev.bcdUSB = 0x0200;
    TRY("USB 2 device desc",  usbDsSetUsbDeviceDescriptor(UsbDeviceSpeed_High, &dev));
    dev.bcdUSB = 0x0300;
    dev.bMaxPacketSize0 = 0x09; /* 2^9 = 512 bytes for SuperSpeed EP0 */
    TRY("USB 3 device desc",  usbDsSetUsbDeviceDescriptor(UsbDeviceSpeed_Super, &dev));
    TRY("USB 3 BOS desc",     usbDsSetBinaryObjectStore(k_bos, sizeof(k_bos)));

    TRY("register interface", usbDsRegisterInterface(&g_intf));
    u8 num = g_intf->interface_index;

    struct usb_interface_descriptor intf = {
        .bLength            = USB_DT_INTERFACE_SIZE,
        .bDescriptorType    = USB_DT_INTERFACE,
        .bInterfaceNumber   = num,
        .bNumEndpoints      = 3,
        .bInterfaceClass    = 0x06, /* Still Image / PTP / MTP */
        .bInterfaceSubClass = 0x01,
        .bInterfaceProtocol = 0x01,
        .iInterface         = iInterface,
    };

    u8 addr_in   = (u8)(USB_ENDPOINT_IN  | (num + 1));
    u8 addr_out  = (u8)(USB_ENDPOINT_OUT | (num + 1));
    u8 addr_intr = (u8)(USB_ENDPOINT_IN  | (num + 2));

    struct usb_endpoint_descriptor eps[3] = {
        { USB_DT_ENDPOINT_SIZE, USB_DT_ENDPOINT, addr_in,   USB_TRANSFER_TYPE_BULK,      0x0040, 0 },
        { USB_DT_ENDPOINT_SIZE, USB_DT_ENDPOINT, addr_out,  USB_TRANSFER_TYPE_BULK,      0x0040, 0 },
        { USB_DT_ENDPOINT_SIZE, USB_DT_ENDPOINT, addr_intr, USB_TRANSFER_TYPE_INTERRUPT, 0x001C, 6 },
    };
    TRY("USB 1 config", append_sdk_speed_config(UsbDeviceSpeed_Full, &intf, eps, NULL));

    eps[0].wMaxPacketSize = eps[1].wMaxPacketSize = 0x0200;
    TRY("USB 2 config", append_sdk_speed_config(UsbDeviceSpeed_High, &intf, eps, NULL));

    eps[0].wMaxPacketSize = eps[1].wMaxPacketSize = 0x0400;
    struct usb_ss_endpoint_companion_descriptor comp[3] = {
        { sizeof(comp[0]), USB_DT_SS_ENDPOINT_COMPANION, 0x0F, 0, 0 },    /* 16-packet SuperSpeed bursts */
        { sizeof(comp[0]), USB_DT_SS_ENDPOINT_COMPANION, 0x0F, 0, 0 },
        { sizeof(comp[0]), USB_DT_SS_ENDPOINT_COMPANION, 0x00, 0, 0x1C },
    };
    TRY("USB 3 config", append_sdk_speed_config(UsbDeviceSpeed_Super, &intf, eps, comp));

    TRY("register EP IN",   usbDsInterface_RegisterEndpoint(g_intf, &g_ep_in,  addr_in));
    TRY("register EP OUT",  usbDsInterface_RegisterEndpoint(g_intf, &g_ep_out, addr_out));
    TRY("register EP IRQ",  usbDsInterface_RegisterEndpoint(g_intf, &g_ep_irq, addr_intr));
    TRY("enable interface", usbDsInterface_EnableInterface(g_intf));

    /* Multi-chunk data phases are posted across separate buffers: do not let
     * the controller auto-append a ZLP after every buffer! */
    (void)usbDsEndpoint_SetZlt(g_ep_in, false);

    TRY("enable usb:ds",    usbDsEnable());
    g_rd_posted = g_wr_posted = false;
    return TP_OK;
}

int tp_init(void)
{
    int r = setup_sdk_device();
    if (r != TP_OK) tp_exit();
    return r;
}

void tp_exit(void)
{
    tp_abort();
    if (g_usb_initialized) usbDsExit();
    g_usb_initialized = false;
    g_intf = NULL;
    g_ep_in = g_ep_out = g_ep_irq = NULL;
}

int tp_reconnect(void)
{
    /* A bulk endpoint abort alone doesn't invalidate Windows' MTP session.
     * Close and reopen the same USB device after a short detach interval.
     * No disk operations here: the MTP worker already closed its staging fd. */
    tp_exit();
    svcSleepThread(500000000ull);
    return stopping() ? TP_STOPPED : tp_init();
}

int tp_is_configured(void)
{
    UsbState s;
    return R_SUCCEEDED(usbDsGetState(&s)) && s == UsbState_Configured;
}

static void refresh_speed(void)
{
    UsbDeviceSpeed sp;
    if (R_FAILED(usbDsGetSpeed(&sp))) { g_mps = 512; return; }
    g_mps = (u32)sp >= (u32)UsbDeviceSpeed_Super ? 1024 : sp == UsbDeviceSpeed_Full ? 64 : 512;
}

int tp_wait_configured(uint32_t timeout_ms)
{
    u64 waited = 0, limit = (u64)timeout_ms * 1000000ull;
    for (;;) {
        if (stopping()) return TP_STOPPED;
        if (tp_is_configured()) { refresh_speed(); return TP_OK; }
        if (timeout_ms && waited >= limit) return TP_TIMEOUT;
        Event *ev = usbDsGetStateChangeEvent();
        if (R_SUCCEEDED(eventWait(ev, WAIT_SLICE_NS))) eventClear(ev);
        waited += WAIT_SLICE_NS;
    }
}

uint32_t tp_max_packet(void) { return g_mps; }

/* Cancels the URB on `ep` and waits (bounded) for its completion so the
 * buffer is no longer owned by the controller when we return. */
static void cancel_ep(UsbDsEndpoint *ep, bool *posted)
{
    if (!*posted || !ep) return;
    usbDsEndpoint_Cancel(ep);
    eventWait(&ep->CompletionEvent, 500000000ull);
    eventClear(&ep->CompletionEvent);
    *posted = false;
}

void tp_abort(void)
{
    cancel_ep(g_ep_out, &g_rd_posted);
    cancel_ep(g_ep_in, &g_wr_posted);
}

static int post(UsbDsEndpoint *ep, const void *buf, uint32_t size, u32 *urb, bool *posted)
{
    if (!tp_is_configured()) return TP_DISCONNECTED;
    /* usb:ds DMA needs page-aligned buffers; the cast drops const because
     * PostBufferAsync is used for both directions. */
    Result rc = usbDsEndpoint_PostBufferAsync(ep, (void *)buf, size, urb);
    if (R_FAILED(rc)) { g_last_rc = rc; return tp_is_configured() ? TP_ERROR : TP_DISCONNECTED; }
    *posted = true;
    return TP_OK;
}

static int complete(UsbDsEndpoint *ep, u32 urb, bool *posted, uint32_t *transferred, uint32_t timeout_ms)
{
    u64 waited = 0, limit = (u64)timeout_ms * 1000000ull;
    *transferred = 0;
    for (;;) {
        if (R_SUCCEEDED(eventWait(&ep->CompletionEvent, WAIT_SLICE_NS))) break;
        waited += WAIT_SLICE_NS;
        int why = stopping() ? TP_STOPPED
                : !tp_is_configured() ? TP_DISCONNECTED
                : (timeout_ms && waited >= limit) ? TP_TIMEOUT : TP_OK;
        if (why != TP_OK) { cancel_ep(ep, posted); return why; }
    }
    eventClear(&ep->CompletionEvent);
    *posted = false;

    UsbDsReportData rep;
    u32 got = 0;
    Result rc = usbDsEndpoint_GetReportData(ep, &rep);
    if (R_SUCCEEDED(rc)) rc = usbDsParseReportData(&rep, urb, NULL, &got);
    if (R_FAILED(rc)) { g_last_rc = rc; return tp_is_configured() ? TP_ERROR : TP_DISCONNECTED; }
    *transferred = got;
    return TP_OK;
}

int tp_read_begin(void *buf, uint32_t size)            { return post(g_ep_out, buf, size, &g_rd_urb, &g_rd_posted); }
int tp_write_begin(const void *buf, uint32_t size)     { return post(g_ep_in, buf, size, &g_wr_urb, &g_wr_posted); }
int tp_read_end(uint32_t *n, uint32_t timeout_ms)      { return complete(g_ep_out, g_rd_urb, &g_rd_posted, n, timeout_ms); }
int tp_write_end(uint32_t *n, uint32_t timeout_ms)     { return complete(g_ep_in, g_wr_urb, &g_wr_posted, n, timeout_ms); }
