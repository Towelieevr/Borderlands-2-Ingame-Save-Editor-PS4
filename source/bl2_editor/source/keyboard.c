#include "Common.h"
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include "keyboard.h"

#define IME_MODULE  0x96
#define IME_NUMBER  4
#define IME_CENTER  1
#define IME_RUNNING 1
#define IME_STOPPED 2
#define MAX_DIGITS  10

typedef struct {
    int32_t user, type;
    uint64_t languages;
    int32_t enter_label, input_method;
    void* filter;
    uint32_t option, max_len;
    uint16_t* buffer;
    float x, y;
    int32_t h_align, v_align;
    const uint16_t* placeholder;
    const uint16_t* title;
    int8_t reserved[16];
} ImeParam;
typedef struct { int32_t end; int8_t reserved[12]; } ImeResult;
_Static_assert(sizeof(ImeParam) == 96, "ImeParam size");
_Static_assert(sizeof(ImeResult) == 16, "ImeResult size");

int32_t sceSysmoduleLoadModule(uint16_t id);
int32_t sceUserServiceGetInitialUser(int32_t* user);

static int32_t (*ime_init)(const ImeParam* param, void* extended);
static int32_t (*ime_status)(void);
static int32_t (*ime_result)(ImeResult* result);
static int32_t (*ime_term)(void);

static uint16_t k_text[MAX_DIGITS + 1], k_title[64], k_hint[32];
static volatile bool k_active;

static void widen(uint16_t* out, int max, const char* s) {
    int i = 0;
    while (s[i] && i < max - 1) { out[i] = (uint8_t)s[i]; i++; }
    out[i] = 0;
}

static int lib_handle(const char* file) {
    char path[128];
    int h = 0;
    snprintf(path, sizeof(path), "/%s/common/lib/%s", sceKernelGetFsSandboxRandomWord(), file);
    return sys_dynlib_load_prx(path, &h) < 0 ? -1 : h;
}

static bool kb_load(void) {
    static bool ready;
    if (ready) return true;
    if (sceSysmoduleLoadModule(IME_MODULE) < 0) return false;
    int common = lib_handle("libSceCommonDialog.sprx"), ime = lib_handle("libSceImeDialog.sprx");
    if (common < 0 || ime < 0) return false;
    int32_t (*common_init)(void) = NULL;
    sys_dynlib_dlsym(common, "sceCommonDialogInitialize", &common_init);
    sys_dynlib_dlsym(ime, "sceImeDialogInit", &ime_init);
    sys_dynlib_dlsym(ime, "sceImeDialogGetStatus", &ime_status);
    sys_dynlib_dlsym(ime, "sceImeDialogGetResult", &ime_result);
    sys_dynlib_dlsym(ime, "sceImeDialogTerm", &ime_term);
    if (common_init) common_init();
    ready = ime_init && ime_status && ime_result && ime_term;
    return ready;
}

bool kb_open(const char* title, int64_t current) {
    if (k_active || !kb_load()) return false;
    int32_t user = 0;
    if (sceUserServiceGetInitialUser(&user) < 0) return false;
    char hint[32];
    snprintf(hint, sizeof(hint), "%lld", (long long)current);
    widen(k_title, 64, title);
    widen(k_hint, 32, hint);
    memset(k_text, 0, sizeof(k_text));
    ImeParam p;
    memset(&p, 0, sizeof(p));
    p.user = user;
    p.type = IME_NUMBER;
    p.max_len = MAX_DIGITS;
    p.buffer = k_text;
    p.x = 960.0f;
    p.y = 540.0f;
    p.h_align = IME_CENTER;
    p.v_align = IME_CENTER;
    p.placeholder = k_hint;
    p.title = k_title;
    if (ime_init(&p, NULL) < 0) return false;
    k_active = true;
    return true;
}

bool kb_active(void) { return k_active; }

static bool parse(int64_t* out) {
    int64_t v = 0;
    int i = 0;
    for (; i < MAX_DIGITS && k_text[i]; i++) {
        if (k_text[i] < '0' || k_text[i] > '9') return false;
        v = v * 10 + (k_text[i] - '0');
    }
    *out = v;
    return i > 0;
}

int kb_poll(int64_t* out) {
    if (!k_active) return 0;
    int32_t st = ime_status();
    if (st == IME_RUNNING) return 0;
    int r = -1;
    if (st == IME_STOPPED) {
        ImeResult res;
        memset(&res, 0, sizeof(res));
        if (ime_result(&res) == 0 && res.end == 0 && parse(out)) r = 1;
    }
    ime_term();
    k_active = false;
    return r;
}
