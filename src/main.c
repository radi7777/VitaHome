#include <string.h>
#include <psp2/apputil.h>
#include <psp2/common_dialog.h>
#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/power.h>
#include <psp2/rtc.h>
#include <psp2/sysmodule.h>
#include <psp2/touch.h>
#include "gfx.h"
#include "dash.h"
#include "ui.h"

#define CONFIG_DIR  "ux0:data/VitaHome"
#define CONFIG_PATH CONFIG_DIR "/config.txt"
#define DASH_PATH   CONFIG_DIR "/dashboards.txt"
#define DIM_AFTER   120.0      /* Sekunden bis zum Abdunkeln (schont das OLED) */

int _newlib_heap_size_user = 64 * 1024 * 1024;

static void net_init(void)
{
    static char mem[1024 * 1024];
    SceNetInitParam p = { mem, sizeof(mem), 0 };

    sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
    if (sceNetShowNetstat() == (int)SCE_NET_ERROR_ENOTINIT) sceNetInit(&p);
    sceNetCtlInit();
}

static void sysinfo(SysInfo *s)
{
    int st = 0;
    SceDateTime d;
    SceUInt64 t = 0;

    s->battery = scePowerGetBatteryLifePercent();
    if (s->battery < 0 || s->battery > 100) s->battery = -1;
    s->charging = scePowerIsPowerOnline();
    s->wifi = sceNetCtlInetGetState(&st) >= 0 && st == SCE_NETCTL_STATE_CONNECTED;
    if (sceRtcGetCurrentClockLocalTime(&d) >= 0) sceRtcConvertDateTimeToTime64_t(&d, &t);
    s->local_time = (long long)t;
}

/* Noetig fuer die Bildschirmtastatur. */
static void dialog_init(void)
{
    SceAppUtilInitParam ip;
    SceAppUtilBootParam bp;
    SceCommonDialogConfigParam c;

    memset(&ip, 0, sizeof(ip));
    memset(&bp, 0, sizeof(bp));
    sceAppUtilInit(&ip, &bp);
    sceCommonDialogConfigParamInit(&c);
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, (int *)&c.language);
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, (int *)&c.enterButtonAssign);
    sceCommonDialogSetConfigParam(&c);
}

/* Digitalkreuz oder linker Stick, mit Wiederholung beim Halten */
static void buttons(double now, int *active)
{
    static const struct { unsigned b; int k; } map[] = {
        { SCE_CTRL_LEFT, K_LEFT }, { SCE_CTRL_RIGHT, K_RIGHT }, { SCE_CTRL_UP, K_UP },
        { SCE_CTRL_DOWN, K_DOWN }, { SCE_CTRL_CROSS, K_OK }, { SCE_CTRL_CIRCLE, K_BACK },
        { SCE_CTRL_SQUARE, K_MINUS }, { SCE_CTRL_TRIANGLE, K_PLUS },
        { SCE_CTRL_LTRIGGER, K_PREV }, { SCE_CTRL_RTRIGGER, K_NEXT }, { SCE_CTRL_START, K_MENU }
    };
    static unsigned old;
    static double repeat;
    SceCtrlData c;
    unsigned b, hit, dir = SCE_CTRL_UP | SCE_CTRL_DOWN | SCE_CTRL_LEFT | SCE_CTRL_RIGHT;

    if (sceCtrlPeekBufferPositive(0, &c, 1) < 0) return;
    b = c.buttons;
    if (c.lx < 50)  b |= SCE_CTRL_LEFT;
    if (c.lx > 205) b |= SCE_CTRL_RIGHT;
    if (c.ly < 50)  b |= SCE_CTRL_UP;
    if (c.ly > 205) b |= SCE_CTRL_DOWN;
    hit = b & ~old;
    if (hit & dir) repeat = now + .4;
    else if ((b & dir) && now > repeat) { hit |= b & dir; repeat = now + .15; }
    old = b;
    if (b) *active = 1;

    for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); i++)
        if (hit & map[i].b) ui_key(map[i].k);
}

static void touch(int *active)
{
    static int x, y;
    SceTouchData t;

    if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &t, 1) < 0) return;
    if (t.reportNum > 0) {
        x = t.report[0].x / 2;
        y = t.report[0].y / 2;
        *active = 1;
    }
    ui_pointer(x, y, t.reportNum > 0);
}

int main(void)
{
    static Model m;
    SysInfo s;
    double last_input, last_info = -10;

    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(CONFIG_DIR, 0777);
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);

    if (gfx_init("app0:fonts")) sceKernelExitProcess(1);
    dialog_init();
    ui_init();
    net_init();
    if (ha_start()) sceKernelExitProcess(2);
    dash_load(DASH_PATH);
    menu_init(CONFIG_PATH, DASH_PATH);
    ui_reload();
    ha_snapshot(&m);
    if (!dash.n) menu_open();        /* erster Start */
    last_input = mono_now();

    for (;;) {                       /* beendet wird ueber die PS-Taste */
        double now = mono_now();
        int active = 0;

        if (now - last_info > 2) { sysinfo(&s); last_info = now; }
        buttons(now, &active);
        touch(&active);
        if (active) last_input = now;

        ha_snapshot(&m);
        ui_draw(&m, &s);
        if (now - last_input > DIM_AFTER)
            gfx_fill(0, 0, SCREEN_W, SCREEN_H, RGBA(0, 0, 0, 170));
        gfx_end();

        /* Am Strom wach bleiben, im Akkubetrieb normal schlafen gehen. */
        if (s.charging) sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
    }
}
