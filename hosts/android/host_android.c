/* Android host: NativeActivity + ANativeWindow software blit + AAudio output.
 *
 * All platform specifics live here; the recompiled runtime only sees host.h.
 * Data flow: assets/<game>/... is unpacked to internalDataPath/<game>/ on
 * first launch, then game_main() loads ds.exe from there as on desktop.
 */
#include "host.h"
#include "games.h"
#include "netplay.h"

#include <android/asset_manager.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android/looper.h>
#include <android/log.h>
#include <android/native_activity.h>
#include <android/native_window.h>
#include <aaudio/AAudio.h>

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

extern const char *g_game_id;

#define LOG_TAG "demonstar"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

static ANativeActivity *g_act;
static ANativeWindow *g_win;
static pthread_mutex_t g_win_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_in_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_audio_mtx = PTHREAD_MUTEX_INITIALIZER;
static volatile int g_stop;
static char g_files[512];
static int g_geom_w, g_geom_h;
static uint64_t g_t0;

static uint64_t now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000ull + (uint64_t)t.tv_nsec / 1000ull;
}

/* ---------------- logging / timing ---------------- */
void host_vlog(const char *fmt, va_list ap) {
    __android_log_vprint(ANDROID_LOG_INFO, LOG_TAG, fmt, ap);
}
void host_fatal(const char *msg) {
    LOGI("FATAL: %s", msg);
    g_stop = 1;
    if (g_act) ANativeActivity_finish(g_act);
    exit(1);
}
uint64_t host_ticks_us(void) { return now_us() - g_t0; }
uint32_t host_ticks_ms(void) { return (uint32_t)(host_ticks_us() / 1000ull); }
void host_sleep_ms(uint32_t ms) { usleep(ms ? ms * 1000 : 100); }

void *host_alloc_guest(uint32_t size) {
    void *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? NULL : p;
}

/* ---------------- paths ---------------- */
const char *host_game_dir(void) {
    static char b[640];
    snprintf(b, sizeof b, "%s/%s", g_files, g_game_id);
    return b;
}
const char *host_save_dir(void) {
    static char b[640];
    snprintf(b, sizeof b, "%s/save/%s", g_files, g_game_id);
    mkdir(b, 0700);
    return b;
}
const char *host_soundfont_path(void) {
    static char b[640];
    snprintf(b, sizeof b, "%s/%s/GeneralUser-GS.sf2", g_files, g_game_id);
    /* the soundfont is packed once (under ds1) and shared by both games */
    if (access(b, R_OK) != 0) {
        static char shared[640];
        snprintf(shared, sizeof shared, "%s/ds1/GeneralUser-GS.sf2", g_files);
        if (access(shared, R_OK) == 0) return shared;
    }
    return b;
}

/* ---------------- video ---------------- */
void host_video_init(int w, int h) { (void)w; (void)h; }

void host_present(const uint8_t *pix, int w, int h, int pitch, const uint32_t *pal) {
    /* mod hook: per-presented-frame callback (weak, absent without the mod layer) */
    {
        extern void mod_frame_tick(uint64_t) __attribute__((weak));
        static uint64_t ds_frame_no = 0;
        if (&mod_frame_tick) mod_frame_tick(ds_frame_no++);
    }
    static uint32_t pal32[256];
    if (!pix || !pal || w <= 0 || h <= 0) return;

    pthread_mutex_lock(&g_win_mtx);
    ANativeWindow *win = g_win;
    if (!win) {
        pthread_mutex_unlock(&g_win_mtx);
        return;
    }
    if (w != g_geom_w || h != g_geom_h) {
        ANativeWindow_setBuffersGeometry(win, w, h, WINDOW_FORMAT_RGBA_8888);
        g_geom_w = w;
        g_geom_h = h;
    }
    for (int k = 0; k < 256; k++) pal32[k] = pal[k] & 0xffffffu;

    ANativeWindow_Buffer buf;
    if (ANativeWindow_lock(win, &buf, NULL) == 0) {
        uint8_t *base = (uint8_t *)buf.bits;
        int cw = buf.width < w ? buf.width : w;
        int ch = buf.height < h ? buf.height : h;
        for (int y = 0; y < ch; y++) {
            uint8_t *dst = base + (size_t)y * (size_t)buf.stride * 4u;
            const uint8_t *src = pix + (size_t)y * (size_t)pitch;
            for (int x = 0; x < cw; x++) {
                uint32_t c = pal32[src[x]];
                dst[x * 4 + 0] = (uint8_t)(c >> 16);
                dst[x * 4 + 1] = (uint8_t)(c >> 8);
                dst[x * 4 + 2] = (uint8_t)c;
                dst[x * 4 + 3] = 0xff;
            }
        }
        ANativeWindow_unlockAndPost(win);
    }
    pthread_mutex_unlock(&g_win_mtx);
}

/* ---------------- audio ---------------- */
void host_audio_lock(void) { pthread_mutex_lock(&g_audio_mtx); }
void host_audio_unlock(void) { pthread_mutex_unlock(&g_audio_mtx); }

static aaudio_data_callback_result_t audio_cb(AAudioStream *st, void *user, void *data, int32_t frames) {
    (void)st;
    (void)user;
    if (g_stop) {
        memset(data, 0, (size_t)frames * 4u);
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
    audio_mix((int16_t *)data, frames);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

static void audio_err_cb(AAudioStream *st, void *user, aaudio_result_t error) {
    (void)st;
    (void)user;
    LOGI("audio stream error %d", (int)error);
}

void host_audio_init(void) {
    static int started;
    if (started) return;
    started = 1;

    AAudioStreamBuilder *b = NULL;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK || !b) {
        LOGI("audio: cannot create builder, music disabled");
        return;
    }
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setSampleRate(b, HOST_AUDIO_RATE);
    AAudioStreamBuilder_setDataCallback(b, audio_cb, NULL);
    AAudioStreamBuilder_setErrorCallback(b, audio_err_cb, NULL);

    AAudioStream *s = NULL;
    aaudio_result_t r = AAudioStreamBuilder_openStream(b, &s);
    AAudioStreamBuilder_delete(b);
    if (r != AAUDIO_OK || !s) {
        LOGI("audio open failed %d, music disabled", (int)r);
        return;
    }
    if (AAudioStream_requestStart(s) != AAUDIO_OK) LOGI("audio start failed");
    else LOGI("audio started at %d Hz", HOST_AUDIO_RATE);
}

/* ---------------- input ---------------- */
static uint32_t g_btn;
static int g_ax, g_ay;
static int g_touch_zone;   /* 0 none, 1 stick, 2 fire */
static int g_touch_ox, g_touch_oy;

static uint32_t key_to_btn(int32_t kc) {
    switch (kc) {
    case AKEYCODE_DPAD_UP: return HB_UP;
    case AKEYCODE_DPAD_DOWN: return HB_DOWN;
    case AKEYCODE_DPAD_LEFT: return HB_LEFT;
    case AKEYCODE_DPAD_RIGHT: return HB_RIGHT;
    case AKEYCODE_SPACE:
    case AKEYCODE_BUTTON_A: return HB_FIRE;
    case AKEYCODE_BUTTON_B: return HB_BOMB;
    case AKEYCODE_BUTTON_X: return HB_SQUARE;
    case AKEYCODE_BUTTON_Y: return HB_TRIANGLE;
    case AKEYCODE_ENTER:
    case AKEYCODE_DPAD_CENTER:
    case AKEYCODE_BUTTON_START: return HB_START;
    case AKEYCODE_BACK:
    case AKEYCODE_BUTTON_SELECT: return HB_SELECT;
    case AKEYCODE_TAB:
    case AKEYCODE_BUTTON_L1: return HB_L;
    case AKEYCODE_BUTTON_R1: return HB_R;
    default: return 0;
    }
}

static void handle_key(AInputEvent *ev) {
    int32_t kc = AKeyEvent_getKeyCode(ev);
    int32_t action = AKeyEvent_getAction(ev);
    if (kc == AKEYCODE_BACK) {
        /* back acts as SELECT/ESC; holding it for a while quits */
        if (action == AKEY_EVENT_ACTION_DOWN && AKeyEvent_getRepeatCount(ev) >= 20) g_stop = 1;
        return;
    }
    uint32_t bit = key_to_btn(kc);
    if (!bit) return;
    pthread_mutex_lock(&g_in_mtx);
    if (action == AKEY_EVENT_ACTION_DOWN) g_btn |= bit;
    else if (action == AKEY_EVENT_ACTION_UP) g_btn &= ~bit;
    pthread_mutex_unlock(&g_in_mtx);
}

static void handle_motion(AInputEvent *ev) {
    int32_t action = AMotionEvent_getAction(ev) & AMOTION_EVENT_ACTION_MASK;
    float x = AMotionEvent_getX(ev, 0);
    float y = AMotionEvent_getY(ev, 0);

    pthread_mutex_lock(&g_win_mtx);
    int32_t w = g_win ? ANativeWindow_getWidth(g_win) : 0;
    int32_t h = g_win ? ANativeWindow_getHeight(g_win) : 0;
    pthread_mutex_unlock(&g_win_mtx);
    if (w <= 0 || h <= 0) return;

    pthread_mutex_lock(&g_in_mtx);
    switch (action) {
    case AMOTION_EVENT_ACTION_DOWN:
        if (x < (float)w * 0.4f) {
            g_touch_zone = 1;          /* left 40%: virtual stick */
            g_touch_ox = (int)x;
            g_touch_oy = (int)y;
            g_ax = g_ay = 0;
        } else {
            g_touch_zone = 2;          /* right side: fire */
            g_btn |= HB_FIRE;
        }
        break;
    case AMOTION_EVENT_ACTION_MOVE:
        if (g_touch_zone == 1) {
            int r = (int)((float)h * 0.12f) + 1;
            int ax = ((int)x - g_touch_ox) * 127 / r;
            int ay = ((int)y - g_touch_oy) * 127 / r;
            if (ax > 127) ax = 127;
            if (ax < -128) ax = -128;
            if (ay > 127) ay = 127;
            if (ay < -128) ay = -128;
            g_ax = ax;
            g_ay = ay;
        }
        break;
    case AMOTION_EVENT_ACTION_UP:
    case AMOTION_EVENT_ACTION_CANCEL:
        if (g_touch_zone == 1) g_ax = g_ay = 0;
        if (g_touch_zone == 2) g_btn &= ~HB_FIRE;
        g_touch_zone = 0;
        break;
    default: break;
    }
    pthread_mutex_unlock(&g_in_mtx);
}

static void handle_event(AInputEvent *ev) {
    int32_t type = AInputEvent_getType(ev);
    if (type == AINPUT_EVENT_TYPE_KEY) handle_key(ev);
    else if (type == AINPUT_EVENT_TYPE_MOTION) handle_motion(ev);
}

void host_poll(host_input_t *in) {
    pthread_mutex_lock(&g_in_mtx);
    uint32_t b = g_btn;
    int ax = g_ax, ay = g_ay;
    pthread_mutex_unlock(&g_in_mtx);

    memset(in, 0, sizeof *in);
    in->buttons = b;
    in->ax = ax;
    in->ay = ay;
    in->quit = g_stop;
}

/* ---------------- asset unpack ---------------- */
static void mkdir_p(const char *path) {
    char tmp[640];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            mkdir(tmp, 0700);
            *p = '/';
        }
    }
    mkdir(tmp, 0700);
}

static int copy_asset(AAssetManager *am, const char *name, const char *dst) {
    AAsset *a = AAssetManager_open(am, name, AASSET_MODE_STREAMING);
    if (!a) return -1;
    off_t len = AAsset_getLength(a);
    struct stat st;
    if (stat(dst, &st) == 0 && (off_t)st.st_size == len) {
        AAsset_close(a);
        return 0;
    }
    FILE *f = fopen(dst, "wb");
    if (!f) {
        AAsset_close(a);
        return -1;
    }
    char buf[65536];
    int n;
    int ok = 1;
    while ((n = AAsset_read(a, buf, sizeof buf)) > 0) {
        if (fwrite(buf, 1, (size_t)n, f) != (size_t)n) {
            ok = 0;
            break;
        }
    }
    if (n < 0) ok = 0;
    fclose(f);
    AAsset_close(a);
    return ok ? 0 : -1;
}

static int extract_dir(AAssetManager *am, const char *sub) {
    char out[640];
    snprintf(out, sizeof out, "%s/%s", g_files, sub);
    mkdir_p(out);
    AAssetDir *d = AAssetManager_openDir(am, sub);
    if (!d) return 0;
    int n = 0;
    const char *fn;
    while ((fn = AAssetDir_getNextFileName(d)) != NULL) {
        char name[640];
        char dst[1024];
        snprintf(name, sizeof name, "%s/%s", sub, fn);
        snprintf(dst, sizeof dst, "%s/%s/%s", g_files, sub, fn);
        if (copy_asset(am, name, dst) == 0) n++;
        else LOGI("unpack failed: %s", name);
    }
    AAssetDir_close(d);
    return n;
}

/* ---------------- window / activity callbacks ---------------- */
static void on_window_created(ANativeActivity *act, ANativeWindow *win) {
    (void)act;
    pthread_mutex_lock(&g_win_mtx);
    if (g_win) ANativeWindow_release(g_win);
    g_win = win;
    ANativeWindow_acquire(win);
    ANativeWindow_setBuffersGeometry(win, 0, 0, WINDOW_FORMAT_RGBA_8888);
    g_geom_w = g_geom_h = 0;
    pthread_mutex_unlock(&g_win_mtx);
    LOGI("window created %dx%d", ANativeWindow_getWidth(win), ANativeWindow_getHeight(win));
}

static void on_window_resized(ANativeActivity *act, ANativeWindow *win) {
    (void)act;
    (void)win;
    pthread_mutex_lock(&g_win_mtx);
    g_geom_w = g_geom_h = 0;
    pthread_mutex_unlock(&g_win_mtx);
}

static void on_window_destroyed(ANativeActivity *act, ANativeWindow *win) {
    (void)act;
    pthread_mutex_lock(&g_win_mtx);
    if (g_win == win) {
        ANativeWindow_release(g_win);
        g_win = NULL;
    }
    pthread_mutex_unlock(&g_win_mtx);
}

static void on_redraw(ANativeActivity *act, ANativeWindow *win) {
    (void)act;
    (void)win;
    pthread_mutex_lock(&g_win_mtx);
    g_geom_w = g_geom_h = 0;
    pthread_mutex_unlock(&g_win_mtx);
}

static AInputQueue *g_queue;

static int input_cb(int fd, int events, void *data) {
    (void)fd;
    (void)events;
    (void)data;
    AInputQueue *q = g_queue;
    if (!q) return 1;
    AInputEvent *ev = NULL;
    while (AInputQueue_getEvent(q, &ev) >= 0) {
        if (AInputQueue_preDispatchEvent(q, ev)) continue;
        handle_event(ev);
        AInputQueue_finishEvent(q, ev, 1);
    }
    return 1;
}

static void *input_thread(void *arg) {
    (void)arg;
    AInputQueue *q = g_queue;
    if (!q) return NULL;
    ALooper *looper = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
    AInputQueue_attachLooper(q, looper, ALOOPER_POLL_CALLBACK, input_cb, NULL);
    while (!g_stop) ALooper_pollOnce(200, NULL, NULL, NULL);
    AInputQueue_detachLooper(q);
    return NULL;
}

static void on_input_queue_created(ANativeActivity *act, AInputQueue *q) {
    (void)act;
    g_queue = q;
    pthread_t t;
    if (pthread_create(&t, NULL, input_thread, NULL) == 0) pthread_detach(t);
}

static void on_input_queue_destroyed(ANativeActivity *act, AInputQueue *q) {
    (void)act;
    if (g_queue == q) g_queue = NULL;
}

/* ---------------- game thread ---------------- */
static volatile int g_started;

static void *game_thread(void *arg) {
    (void)arg;
    AAssetManager *am = g_act->assetManager;
    int nd = extract_dir(am, "ds1");
    int nm = extract_dir(am, "sm1");
    LOGI("unpacked assets: ds1=%d sm1=%d", nd, nm);

    if (nd <= 0) host_fatal("no game data in assets/ds1 (add ds.exe to games/ds1)");

    host_audio_init();

    launch_opts o;
    memset(&o, 0, sizeof o);
    o.aspect = 2;          /* original square pixels */
    o.ds1_difficulty = -1; /* keep the saved setting */

    int r = game_main(0, &o);
    LOGI("game_main returned %d", r);

    g_stop = 1;
    if (g_act) ANativeActivity_finish(g_act);
    return NULL;
}

static void on_start(ANativeActivity *act) {
    (void)act;
    if (g_started) return;
    g_started = 1;
    pthread_t t;
    if (pthread_create(&t, NULL, game_thread, NULL) == 0) pthread_detach(t);
}

static void on_pause(ANativeActivity *act) {
    (void)act;
    pthread_mutex_lock(&g_in_mtx);
    g_btn = 0;
    g_ax = g_ay = 0;
    pthread_mutex_unlock(&g_in_mtx);
}

static void on_destroy(ANativeActivity *act) {
    (void)act;
    g_stop = 1;
}

void ANativeActivity_onCreate(ANativeActivity *activity, void *savedState, size_t savedStateSize) {
    (void)savedState;
    (void)savedStateSize;
    g_act = activity;
    g_t0 = now_us();
    const char *dir = activity->internalDataPath ? activity->internalDataPath : "/data/local/tmp";
    snprintf(g_files, sizeof g_files, "%s", dir);
    mkdir_p(g_files);

    activity->callbacks->onStart = on_start;
    activity->callbacks->onPause = on_pause;
    activity->callbacks->onDestroy = on_destroy;
    activity->callbacks->onNativeWindowCreated = on_window_created;
    activity->callbacks->onNativeWindowResized = on_window_resized;
    activity->callbacks->onNativeWindowDestroyed = on_window_destroyed;
    activity->callbacks->onNativeWindowRedrawNeeded = on_redraw;
    activity->callbacks->onInputQueueCreated = on_input_queue_created;
    activity->callbacks->onInputQueueDestroyed = on_input_queue_destroyed;
    LOGI("activity created, data dir %s", g_files);
}

/* ---------------- netplay: no transport on Android (yet) ---------------- */
int host_net_send(const void *buf, int len) {
    (void)buf;
    (void)len;
    return -1;
}
int host_net_recv(void *buf, int max) {
    (void)buf;
    (void)max;
    return 0;
}
int host_net_cancelled(void) { return 1; }
void host_net_status(const char *msg, int ms) {
    (void)ms;
    if (msg) LOGI("net: %s", msg);
}
void host_net_end(const char *why) {
    if (why) LOGI("net over: %s", why);
}
