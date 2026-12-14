#include <Arduino.h>
#include "pio_usb.h"  // before TinyUSB, see Myschine.ino
#include "Adafruit_TinyUSB.h"
#include "host/usbh_pvt.h"  // usbh_class_driver_t, usbh_edpt_xfer, usbh_driver_set_config_complete
#include "host/hcd.h"       // hcd_event_device_remove / _attach, for a clean reconnect

#include "mikro_driver.h"
#include "mikro_hw.h"

namespace {

uint8_t host_rhport = 0;
volatile bool reconnecting = false;
uint32_t reconnect_ms = 0;
uint32_t last_auto_reconnect_ms = 0;
bool auto_reconnected = false;

struct {
  volatile bool mounted;
  uint8_t daddr;      // 0 = no Mikro
  uint8_t itf;
  uint8_t ep_in, ep_out;
  uint16_t ep_in_size;
  volatile bool out_busy;
  uint32_t out_started_ms;
} dev;

MikroStats stats;

__attribute__((aligned(4))) uint8_t in_buf[MIKRO_IN_MAX];
__attribute__((aligned(4))) uint8_t out_buf[MIKRO_OUT_MAX];
tusb_control_request_t ctrl_req;

// Small ring of received input reports, filled in the transfer callback and
// drained by the application loop (same core, so no locking needed).
constexpr int RING = 16;
struct Report { uint16_t len; uint8_t data[MIKRO_IN_MAX]; };
Report ring[RING];
volatile uint8_t ring_head, ring_tail;

void reset_state() {
  dev = {};
  ring_head = ring_tail = 0;
}

bool arm_in() {
  if (!dev.daddr || !dev.ep_in) return false;
  uint16_t len = dev.ep_in_size < MIKRO_IN_MAX ? dev.ep_in_size : MIKRO_IN_MAX;
  return usbh_edpt_xfer(dev.daddr, dev.ep_in, in_buf, len);
}

// ---- class driver callbacks -------------------------------------------------

bool mk_init() { reset_state(); return true; }
bool mk_deinit() { return true; }

uint16_t mk_open(uint8_t rhport, uint8_t daddr, const tusb_desc_interface_t *itf, uint16_t max_len) {
  host_rhport = rhport;
  uint16_t vid, pid;
  if (!tuh_vid_pid_get(daddr, &vid, &pid)) return 0;
  if (vid != MIKRO_VID || pid != MIKRO_PID) return 0;
  if (itf->bInterfaceClass != TUSB_CLASS_HID) return 0;
  if (dev.daddr != 0) return 0;  // already have one Mikro interface

  // Walk this interface's descriptors (HID + endpoints) up to the next interface.
  const uint8_t *p = (const uint8_t *)itf;
  const uint8_t *end = p + max_len;
  uint16_t used = tu_desc_len(p);
  p = tu_desc_next(p);
  uint8_t ep_in = 0, ep_out = 0;
  uint16_t ep_in_size = 0;
  while (p < end && tu_desc_len(p) != 0 &&
         tu_desc_type(p) != TUSB_DESC_INTERFACE &&
         tu_desc_type(p) != TUSB_DESC_INTERFACE_ASSOCIATION) {
    if (tu_desc_type(p) == TUSB_DESC_ENDPOINT) {
      const tusb_desc_endpoint_t *ep = (const tusb_desc_endpoint_t *)p;
      if (!tuh_edpt_open(daddr, ep)) return 0;
      if (tu_edpt_dir(ep->bEndpointAddress) == TUSB_DIR_IN) {
        ep_in = ep->bEndpointAddress;
        ep_in_size = tu_edpt_packet_size(ep);
      } else {
        ep_out = ep->bEndpointAddress;
      }
    }
    used += tu_desc_len(p);
    p = tu_desc_next(p);
  }
  if (!ep_in) return 0;

  dev.daddr = daddr;
  dev.itf = itf->bInterfaceNumber;
  dev.ep_in = ep_in;
  dev.ep_out = ep_out;
  dev.ep_in_size = ep_in_size;
  stats.has_ep_out = ep_out != 0;
  return used;
}

bool mk_set_config(uint8_t daddr, uint8_t itf_num) {
  // Nothing to configure; tell the stack we're done, then start listening.
  usbh_driver_set_config_complete(daddr, itf_num);
  if (daddr == dev.daddr) {
    dev.mounted = true;
    reconnecting = false;
    arm_in();
  }
  return true;
}

bool mk_xfer_cb(uint8_t daddr, uint8_t ep_addr, xfer_result_t result, uint32_t xferred) {
  if (daddr != dev.daddr) return false;
  if (ep_addr == dev.ep_in) {
    if (result == XFER_RESULT_SUCCESS && xferred > 0) {
      uint8_t next = (ring_head + 1) % RING;
      if (next != ring_tail) {
        ring[ring_head].len = (uint16_t)xferred;
        memcpy(ring[ring_head].data, in_buf, xferred);
        ring_head = next;
        stats.reports_in++;
      } else {
        stats.reports_dropped++;
      }
    }
    arm_in();
  } else if (ep_addr == dev.ep_out) {
    if (result != XFER_RESULT_SUCCESS) stats.out_failed++;
    dev.out_busy = false;
  }
  return true;
}

void mk_close(uint8_t daddr) {
  if (daddr == dev.daddr) reset_state();
}

const usbh_class_driver_t mikro_class_driver = {
  .name = "MIKRO",
  .init = mk_init,
  .deinit = mk_deinit,
  .open = mk_open,
  .set_config = mk_set_config,
  .xfer_cb = mk_xfer_cb,
  .close = mk_close,
};

// Completion of the SET_REPORT fallback (used when there's no OUT endpoint)
void ctrl_done(tuh_xfer_t *xfer) {
  if (xfer->result != XFER_RESULT_SUCCESS) stats.out_failed++;
  dev.out_busy = false;
}

}  // namespace

// TinyUSB asks for application drivers here; they get first pick of interfaces.
usbh_class_driver_t const *usbh_app_driver_get_cb(uint8_t *driver_count) {
  *driver_count = 1;
  return &mikro_class_driver;
}

// ---- public API ---------------------------------------------------------------

bool mikro_connected() { return dev.mounted; }

bool mikro_pop_report(uint8_t *buf, uint16_t *len) {
  if (ring_tail == ring_head) return false;
  *len = ring[ring_tail].len;
  memcpy(buf, ring[ring_tail].data, *len);
  ring_tail = (ring_tail + 1) % RING;
  return true;
}

bool mikro_out_ready() { return dev.mounted && !dev.out_busy; }

bool mikro_send(const uint8_t *data, uint16_t len) {
  if (!mikro_out_ready() || len == 0 || len > MIKRO_OUT_MAX) return false;
  memcpy(out_buf, data, len);
  dev.out_busy = true;
  dev.out_started_ms = millis();

  bool ok;
  if (dev.ep_out) {
    // Interrupt OUT transfer of the whole report, ID byte included (what hidapi does).
    ok = usbh_edpt_xfer(dev.daddr, dev.ep_out, out_buf, len);
  } else {
    // No OUT endpoint: HID SET_REPORT over the control pipe.
    ctrl_req.bmRequestType_bit.recipient = TUSB_REQ_RCPT_INTERFACE;
    ctrl_req.bmRequestType_bit.type = TUSB_REQ_TYPE_CLASS;
    ctrl_req.bmRequestType_bit.direction = TUSB_DIR_OUT;
    ctrl_req.bRequest = HID_REQ_CONTROL_SET_REPORT;
    ctrl_req.wValue = tu_htole16((uint16_t)((HID_REPORT_TYPE_OUTPUT << 8) | data[0]));
    ctrl_req.wIndex = tu_htole16(dev.itf);
    ctrl_req.wLength = tu_htole16(len);
    tuh_xfer_t xfer = {};
    xfer.daddr = dev.daddr;
    xfer.ep_addr = 0;
    xfer.setup = &ctrl_req;
    xfer.buffer = out_buf;
    xfer.complete_cb = ctrl_done;
    xfer.user_data = 0;
    ok = tuh_control_xfer(&xfer);
  }
  if (ok) stats.out_sent++;
  else { dev.out_busy = false; stats.out_failed++; }
  return ok;
}

MikroStats mikro_stats() { return stats; }

void mikro_reconnect() {
  if (!dev.daddr || reconnecting) return;
  // Same events the USB port raises on unplug + plug: the stack closes the
  // device (our mk_close runs), then enumerates it again, which starts with a
  // USB bus reset. Unlike cancelling a half-sent report, this leaves the Mikro
  // in a clean state.
  reconnecting = true;
  reconnect_ms = millis();
  stats.reconnects++;
  hcd_event_device_remove(host_rhport, false);
  hcd_event_device_attach(host_rhport, false);
}

bool mikro_reconnecting() {
  if (reconnecting && millis() - reconnect_ms > 3000) reconnecting = false;
  return reconnecting;
}

bool mikro_out_watchdog(uint32_t timeout_ms) {
  if (!dev.mounted || !dev.out_busy || millis() - dev.out_started_ms < timeout_ms) return false;
  // The transfer never finished (the Mikro kept answering NAK). Reset it, but
  // at most every 10 s: if a reset doesn't help, the pads shouldn't keep
  // dropping out for nothing.
  if (auto_reconnected && millis() - last_auto_reconnect_ms < 10000) return false;
  stats.out_timeouts++;
  auto_reconnected = true;
  last_auto_reconnect_ms = millis();
  mikro_reconnect();
  return true;
}
