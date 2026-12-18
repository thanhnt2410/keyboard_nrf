#include <zephyr/kernel.h>
#include <zephyr/usb/usbd.h>
#include <zephyr/usb/class/usbd_hid.h>
#include "protocol.h"

/* Prototype identifiers. Assign your own VID/PID before distribution. */
USBD_DEVICE_DEFINE(pad_usb, DEVICE_DT_GET(DT_NODELABEL(zephyr_udc0)), 0x1209, 0x0001);
USBD_DESC_LANG_DEFINE(lang);
USBD_DESC_PRODUCT_DEFINE(product, "ThanhPad");
USBD_DESC_CONFIG_DEFINE(label, "Keyboard");
USBD_CONFIGURATION_DEFINE(cfg, 0, 100, &label);
static const struct device *hid = DEVICE_DT_GET_ONE(zephyr_hid_device);
static const uint8_t desc[] = HID_KEYBOARD_REPORT_DESC();
static atomic_t ready, generation;
static uint32_t idle;
UDC_STATIC_BUF_DEFINE(report, 8);
struct job { struct pad_macro macro; atomic_val_t epoch; };
K_MSGQ_DEFINE(jobs, sizeof(struct job), 8, 4);

void keyboard_cancel(void) { atomic_inc(&generation); k_msgq_purge(&jobs); }
void keyboard_send(const struct pad_macro *m)
{
    struct job j = {*m, atomic_get(&generation)};
    if (atomic_get(&ready)) k_msgq_put(&jobs, &j, K_NO_WAIT);
}
static void iface(const struct device *d, bool on)
{
    atomic_set(&ready, on);
    if (!on) keyboard_cancel();
}
static int get(const struct device *d, uint8_t t, uint8_t id, uint16_t n, uint8_t *b)
{
    if (id || t != HID_REPORT_TYPE_INPUT || n < 8) return -ENOTSUP;
    memset(b, 0, 8);
    return 8;
}
static int set(const struct device *d, uint8_t t, uint8_t id, uint16_t n, const uint8_t *b)
{
    return !id && t == HID_REPORT_TYPE_OUTPUT && n == 1 ? 0 : -ENOTSUP;
}
static void set_idle(const struct device *d, uint8_t id, uint32_t ms) { idle = ms; }
static uint32_t get_idle(const struct device *d, uint8_t id) { return idle; }
static void protocol(const struct device *d, uint8_t p) {}
static struct hid_device_ops ops = {
    .iface_ready=iface, .get_report=get, .set_report=set, .get_idle=get_idle,
    .set_idle=set_idle, .set_protocol=protocol,
};
static void usb_event(struct usbd_context *ctx, const struct usbd_msg *msg)
{
    if (msg->type == USBD_MSG_VBUS_READY) usbd_enable(ctx);
    if (msg->type == USBD_MSG_VBUS_REMOVED) usbd_disable(ctx);
}
int keyboard_start(void)
{
    if (!device_is_ready(hid) || hid_device_register(hid, desc, sizeof(desc), &ops) ||
        usbd_add_descriptor(&pad_usb, &lang) || usbd_add_descriptor(&pad_usb, &product) ||
        usbd_add_configuration(&pad_usb, USBD_SPEED_FS, &cfg) ||
        usbd_register_class(&pad_usb, "hid_0", USBD_SPEED_FS, 1) ||
        usbd_msg_register_cb(&pad_usb, usb_event) || usbd_init(&pad_usb)) return -EIO;
    return usbd_can_detect_vbus(&pad_usb) ? 0 : usbd_enable(&pad_usb);
}
static void run(void *a, void *b, void *c)
{
    struct job j;
    while (true) {
        k_msgq_get(&jobs, &j, K_FOREVER);
        for (int i=0; i<j.macro.count && atomic_get(&ready) && j.epoch==atomic_get(&generation); i++) {
            struct pad_macro_step s = j.macro.step[i];
            report[0]=s.modifier;
            report[2]=s.key;
            int err = hid_device_submit_report(hid, 8, report);
            if (!err) k_msleep(10*s.hold);
            memset(report, 0, 8);
            while (atomic_get(&ready) && hid_device_submit_report(hid, 8, report)) k_msleep(10);
            if (err) break;
            k_msleep(10*s.gap);
        }
    }
}
K_THREAD_DEFINE(hid_worker, 2048, run, NULL,NULL,NULL, 6, 0, 0);
