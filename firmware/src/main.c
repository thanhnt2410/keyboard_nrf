#include <stdlib.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/settings/settings.h>
#include <zephyr/dfu/flash_img.h>
#include <zephyr/dfu/mcuboot.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/sys/printk.h>
#include "protocol.h"

int key_leds_write(uint8_t mask);
static atomic_t physical_leds;
int keyboard_start(void);
void keyboard_send(const struct pad_macro *);
void keyboard_cancel(void);
int display_start(const struct pad_state *);
int display_edge_test(struct pad_state *);
int display_draw(const struct pad_state *, enum pad_effect);
static struct pad_state pad;
K_MUTEX_DEFINE(mapping);
static const struct gpio_dt_spec keys[] = {
#define KEY(i) GPIO_DT_SPEC_GET_BY_IDX(DT_PATH(zephyr_user), keys_gpios, i)
    KEY(0), KEY(1), KEY(2), KEY(3), KEY(4), KEY(5), KEY(6)
};
#define UUID(i) BT_UUID_128_ENCODE(0xbaf00000+i,0xcade,0x4f01,0x9000,0x112233445566)
struct packet { uint8_t bytes[PAD_PACKET_MAX]; uint16_t len; atomic_val_t session; };
K_MSGQ_DEFINE(rx, sizeof(struct packet), 4, 4);
static atomic_t session, pin, online;
static ssize_t receive(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                       const void *buf, uint16_t len, uint16_t off, uint8_t flags)
{
    if (off || len < 3 || len > PAD_PACKET_MAX) return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    struct packet p = {.len=len, .session=atomic_get(&session)};
    memcpy(p.bytes, buf, len);
    return k_msgq_put(&rx, &p, K_NO_WAIT) ? BT_GATT_ERR(BT_ATT_ERR_INSUFFICIENT_RESOURCES) : len;
}
BT_GATT_SERVICE_DEFINE(service,
    BT_GATT_PRIMARY_SERVICE(BT_UUID_DECLARE_128(UUID(0))),
    BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(UUID(1)), BT_GATT_CHRC_WRITE,
                           BT_GATT_PERM_WRITE_AUTHEN, NULL, receive, NULL),
    BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(UUID(2)), BT_GATT_CHRC_NOTIFY,
                           BT_GATT_PERM_NONE, NULL, NULL, NULL),
    BT_GATT_CCC(NULL, BT_GATT_PERM_READ_AUTHEN | BT_GATT_PERM_WRITE_AUTHEN));
static const struct bt_data ad[] = {
    BT_DATA_BYTES(BT_DATA_FLAGS, BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR),
    BT_DATA_BYTES(BT_DATA_UUID128_ALL, UUID(0)),
};
static const struct bt_data sd[] = {BT_DATA(BT_DATA_NAME_COMPLETE, "ThanhPad", 8)};
static int advertise(void)
{
    return bt_le_adv_start(BT_LE_ADV_CONN_FAST_1, ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));
}
static void restart(struct k_work *work) { advertise(); }
K_WORK_DEFINE(adv_work, restart);
static void recycled(void) { k_work_submit(&adv_work); }
static void disconnected(struct bt_conn *c, uint8_t reason)
{
    atomic_clear(&online);
    atomic_inc(&session);
    atomic_set(&pin, -1);
}
static void security(struct bt_conn *c, bt_security_t level, enum bt_security_err err)
{
    atomic_set(&online, !err && level >= BT_SECURITY_L4);
    atomic_set(&pin, -1);
}
static void connected(struct bt_conn *c, uint8_t err)
{
    if (!err) bt_conn_set_security(c, BT_SECURITY_L4);
}
BT_CONN_CB_DEFINE(callbacks) = {
    .connected=connected, .disconnected=disconnected, .recycled=recycled, .security_changed=security,
};
static void passkey(struct bt_conn *c, unsigned int code) { atomic_set(&pin, code+1); }
static void cancel(struct bt_conn *c) { atomic_set(&pin, -1); }
static struct bt_conn_auth_cb auth = {.passkey_display=passkey, .cancel=cancel};
static void send_event(uint8_t type, uint8_t key, uint8_t value)
{
    uint8_t msg[] = {1,type,key,value};
    if (atomic_get(&online)) bt_gatt_notify(NULL, &service.attrs[4], msg, sizeof(msg));
}
static void input_event(int slot, bool down)
{
    if (slot < 5) send_event(PAD_BUTTON_EVENT, slot, down);
    else send_event(PAD_ENCODER_EVENT, slot, slot == 5 ? 255 : 1);
    k_mutex_lock(&mapping, K_FOREVER);
    if (down && pad.macros_enabled) keyboard_send(&pad.macros[slot]);
    k_mutex_unlock(&mapping);
}
static atomic_t edges_a, edges_b, skipped;
static int phase(void)
{
    return (gpio_pin_get_dt(&keys[5]) << 1) | gpio_pin_get_dt(&keys[6]);
}
static void scan(void *a, void *b, void *c)
{
    static const int8_t delta[] = {0,1,-1,0,-1,0,0,1,1,0,0,-1,0,-1,1,0};
    uint8_t stable[5]={0}, ticks[5]={0};
    int old=phase(), total=0;
    while (true) {
        for (int i=0; i<5; i++) {
            int value=gpio_pin_get_dt(&keys[i]);
            if (value<0 || value==stable[i]) ticks[i]=0;
            else if (++ticks[i]>=8) {
                ticks[i]=0;
                stable[i]=value;
                if (i<4) atomic_set_bit_to(&physical_leds,i,value);
                input_event(i,value);
            }
        }
        int now=phase();
        if ((old ^ now)&2) atomic_inc(&edges_a);
        if ((old ^ now)&1) atomic_inc(&edges_b);
        if ((old ^ now)==3) { total=0; atomic_inc(&skipped); }
        else total+=delta[old*4+now];
        old=now;
        if (abs(total)>=2) {
            input_event(total<0 ? 5 : 6, true);
            total=0;
        }
        k_msleep(1);
    }
}
K_THREAD_DEFINE(scanner, 2048, scan, NULL,NULL,NULL, 5, 0, -1);

static struct flash_img_context image;
static size_t expected, written;
static void abort_image(void)
{
    if (expected) flash_area_close(image.flash_area);
    expected=0;
}
static int update(const uint8_t *p, int n)
{
    if (p[1]==0x30 && n==7) {
        uint32_t size=sys_get_le32(p+3);
        if (size<512 || size>0x57000 || !boot_is_img_confirmed()) return PAD_BAD_VALUE;
        abort_image();
        if (flash_img_init(&image)) return PAD_BUSY;
        expected=size;
        written=0;
        return PAD_OK;
    }
    if (p[1]==0x31 && n>7 && expected) {
        if (sys_get_le32(p+3)!=written || written+n-7>expected) return PAD_BAD_OFFSET;
        if (flash_img_buffered_write(&image,p+7,n-7,false)) {
            abort_image();
            return PAD_BUSY;
        }
        written+=n-7;
        return PAD_OK;
    }
    if (p[1]==0x32 && n==3 && expected && written==expected) {
        expected=0;
        if (flash_img_buffered_write(&image,NULL,0,true) || boot_request_upgrade(BOOT_UPGRADE_TEST))
            return PAD_BUSY;
        return PAD_OK;
    }
    if (p[1]==0x33 && n==3) return boot_write_img_confirmed() ? PAD_BUSY : PAD_OK;
    return PAD_BAD_PACKET;
}
#define PANEL_TEST_REV 2
static uint8_t tested_panel;
static int load(const char *name, size_t len, settings_read_cb read, void *arg)
{
    if (!strcmp(name,"panel") && len==1)
        return read(arg,&tested_panel,1)==1 ? 0 : -EIO;
    if (strcmp(name,"map") || len!=sizeof(pad.macros)) return -ENOENT;
    struct pad_macro tmp[PAD_MACRO_SLOTS];
    if (read(arg,tmp,len)!=len) return -EIO;
    for (int i=0;i<PAD_MACRO_SLOTS;i++) if (tmp[i].count>PAD_MACRO_STEPS) return -EINVAL;
    memcpy(pad.macros,tmp,len);
    return 0;
}
SETTINGS_STATIC_HANDLER_DEFINE(pad_settings,"pad",NULL,load,NULL,NULL);
int main(void)
{
    pad_state_init(&pad);
    if (display_start(&pad)) return -EIO;
    for (int i=0;i<ARRAY_SIZE(keys);i++)
        if (!gpio_is_ready_dt(&keys[i]) || gpio_pin_configure_dt(&keys[i],GPIO_INPUT | (i>=5 ? GPIO_PULL_UP : 0))) return -EIO;
    if (bt_conn_auth_cb_register(&auth) || bt_enable(NULL) || settings_load()) return -EIO;
    if (tested_panel != PANEL_TEST_REV || gpio_pin_get_dt(&keys[4]) == 1) {
        if (display_edge_test(&pad)) return -EIO;
        if (tested_panel != PANEL_TEST_REV) {
            tested_panel=PANEL_TEST_REV;
            settings_save_one("pad/panel",&tested_panel,1);
        }
    }
    if (gpio_pin_get_dt(&keys[0]) && gpio_pin_get_dt(&keys[3])) bt_unpair(BT_ID_DEFAULT,NULL);
    if (keyboard_start() || advertise()) return -EIO;
    k_thread_priority_set(k_current_get(), 8);
    k_thread_start(scanner);
    atomic_val_t current=0;
    uint8_t remote=0, shown=0;
    int64_t expires=0;
    while (true) {
        if (current!=atomic_get(&session) || !atomic_get(&online) || k_uptime_get()>=expires)
            remote=0;
        uint8_t wanted=atomic_get(&physical_leds) | remote;
        if (wanted!=shown && !key_leds_write(wanted)) shown=wanted;
        int code=atomic_set(&pin,0);
        if (code) {
            pad.foreground=0xffff;
            pad.background=0;
            if (code>0) snprintk(pad.text,sizeof(pad.text),"%06d",code-1);
            else strcpy(pad.text,"ThanhPad");
            pad.backlight=1;
            display_draw(&pad,PAD_EFFECT_BACKLIGHT);
            display_draw(&pad,PAD_EFFECT_TEXT);
        }
        struct packet pkt;
        if (k_msgq_get(&rx,&pkt,K_MSEC(10))) continue;
        if (pkt.session!=atomic_get(&session) || !atomic_get(&online)) continue;
        if (current!=pkt.session) {
            current=pkt.session;
            pad.uploading=false;
            memset(pad.edit_target,0,sizeof(pad.edit_target));
            abort_image();
        }
        uint8_t *p=pkt.bytes;
        enum pad_effect effect=PAD_EFFECT_NONE;
        int status;
        if (p[0]==PAD_VERSION && p[1]==PAD_KEY_LEDS) {
            if (pkt.len!=4) status=PAD_BAD_PACKET;
            else {
                remote=p[3];
                expires=k_uptime_get()+900;
                uint8_t mask=atomic_get(&physical_leds) | remote;
                status=PAD_OK;
                if (mask!=shown) {
                    if (key_leds_write(mask)) status=PAD_BUSY;
                    else shown=mask;
                }
            }
        } else if (p[0]==1 && p[1]==0x0b && pkt.len==3) {
            uint8_t diag[9]={1,0x84,phase()};
            sys_put_le16(atomic_get(&edges_a),diag+3);
            sys_put_le16(atomic_get(&edges_b),diag+5);
            sys_put_le16(atomic_get(&skipped),diag+7);
            status=bt_gatt_notify(NULL,&service.attrs[4],diag,sizeof(diag)) ? PAD_BUSY : PAD_OK;
        } else if (p[0]==1 && p[1]>=0x30) status=update(p,pkt.len);
        else {
            k_mutex_lock(&mapping,K_FOREVER);
            status=pad_apply(&pad,p,pkt.len,&effect);
            if (!status && p[1]==PAD_MACRO_ENABLE && !pad.macros_enabled) keyboard_cancel();
            k_mutex_unlock(&mapping);
            if (!status && p[1]==PAD_MACRO_STEP && p[4]+1==p[5] &&
                settings_save_one("pad/map",pad.macros,sizeof(pad.macros))) status=PAD_BUSY;
            if (!status && effect && display_draw(&pad,effect)) status=PAD_BUSY;
        }
        if (!status && p[1]==PAD_PING && current==atomic_get(&session)) {
            const char *ver=CONFIG_MCUBOOT_IMGTOOL_SIGN_VERSION;
            uint8_t info[20]={1,0x83,boot_is_img_confirmed(),pad.macros_enabled,pad.backlight};
            size_t n=MIN(strlen(ver),sizeof(info)-5);
            memcpy(info+5,ver,n);
            bt_gatt_notify(NULL,&service.attrs[4],info,5+n);
        }
        if (current==atomic_get(&session)) send_event(PAD_ACK,p[2],status);
        if (!status && p[1]==0x32) {
            k_msleep(500);
            sys_reboot(SYS_REBOOT_COLD);
        }
    }
}
