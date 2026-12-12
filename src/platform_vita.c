#include <string.h>
#include <psp2/apputil.h>
#include <psp2/ime_dialog.h>
#include <psp2/kernel/rng.h>
#include <psp2/net/netctl.h>
#include <psp2/system_param.h>
#include "platform.h"
#include "util.h"

static SceWChar16 w_title[64], w_init[520], w_buf[520];

static void to16(SceWChar16 *d, int max, const char *s)
{
    int n = 0;
    while (*s && n < max - 1) {
        unsigned c = (unsigned char)*s++;
        int more = c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        if (more) c &= more == 2 ? 0x0F : 0x1F;
        while (more-- && *s) c = c << 6 | ((unsigned char)*s++ & 0x3F);
        d[n++] = (SceWChar16)c;
    }
    d[n] = 0;
}

static void to8(char *d, int max, const SceWChar16 *s)
{
    int n = 0;
    for (; *s && n < max - 4; s++) {
        unsigned c = *s;
        if (c >= 0xD800 && c < 0xE000) continue;      /* Emojis kann die Schrift nicht */
        if (c < 0x80) d[n++] = (char)c;
        else if (c < 0x800) { d[n++] = (char)(0xC0 | c >> 6); d[n++] = (char)(0x80 | (c & 63)); }
        else {
            d[n++] = (char)(0xE0 | c >> 12);
            d[n++] = (char)(0x80 | (c >> 6 & 63));
            d[n++] = (char)(0x80 | (c & 63));
        }
    }
    d[n] = 0;
}

int text_input_open(const char *title, const char *initial, int max, int type)
{
    SceImeDialogParam p;

    to16(w_title, 64, title);
    to16(w_init, 520, initial);
    memset(w_buf, 0, sizeof(w_buf));
    sceImeDialogParamInit(&p);
    p.type = type == TI_URL ? SCE_IME_TYPE_URL : SCE_IME_TYPE_DEFAULT;
    p.option = SCE_IME_OPTION_NO_AUTO_CAPITALIZATION | SCE_IME_OPTION_NO_ASSISTANCE;
    p.dialogMode = SCE_IME_DIALOG_DIALOG_MODE_WITH_CANCEL;
    p.textBoxMode = type == TI_PASSWORD ? SCE_IME_DIALOG_TEXTBOX_MODE_PASSWORD
                                        : SCE_IME_DIALOG_TEXTBOX_MODE_WITH_CLEAR;
    p.title = w_title;
    p.maxTextLength = max > 510 ? 510 : max;
    p.initialText = w_init;
    p.inputTextBuffer = w_buf;
    return sceImeDialogInit(&p) < 0 ? -1 : 0;
}

int text_input_poll(char *out, int size)
{
    SceImeDialogResult r;
    SceCommonDialogStatus s = sceImeDialogGetStatus();

    if (s == SCE_COMMON_DIALOG_STATUS_RUNNING) return 0;
    if (s != SCE_COMMON_DIALOG_STATUS_FINISHED) return -1;
    memset(&r, 0, sizeof(r));
    sceImeDialogGetResult(&r);
    sceImeDialogTerm();
    if (r.button != SCE_IME_DIALOG_BUTTON_ENTER) return -1;
    to8(out, size, w_buf);
    return 1;
}

int plat_ip(char *out, int size)
{
    SceNetCtlInfo i;
    if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &i) < 0) return -1;
    copy_text(out, size, i.ip_address);
    return 0;
}

unsigned plat_random(void)
{
    unsigned v = 0;
    sceKernelGetRandomNumber(&v, sizeof(v));
    return v;
}

int plat_german(void)
{
    int l = -1;
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &l);
    return l == SCE_SYSTEM_PARAM_LANG_GERMAN;
}
