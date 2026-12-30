/* Win32 host backend: GDI software blit + waveOut audio + keyboard/gamepad input.
 *
 * This is the Windows counterpart of host_linux.c. It implements exactly the
 * contract in host.h, so the recompiled core, the debug library and the mod
 * layer are byte-identical to the Linux/Android/Vita builds; only this file
 * changes. Cross compiled with cmake/toolchain-mingw.cmake.
 */
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "games.h"

extern const char *g_game_id;

/* ------------------------------------------------------------------ logging */
static FILE *g_logf;
static CRITICAL_SECTION g_log_lock;
static int g_log_ready;

void host_vlog(const char *fmt, va_list ap) {
    char line[2048];
    vsnprintf(line, sizeof line, fmt, ap);
    fputs(line, stderr);
    OutputDebugStringA(line);
    if (g_log_ready) {
        EnterCriticalSection(&g_log_lock);
        if (g_logf) { fputs(line, g_logf); fflush(g_logf); }
        LeaveCriticalSection(&g_log_lock);
    }
}

void host_fatal(const char *msg) {
    fprintf(stderr, "FATAL: %s\n", msg);
    OutputDebugStringA("FATAL: ");
    OutputDebugStringA(msg);
    MessageBoxA(NULL, msg, "DemonStar - fatal error", MB_ICONERROR | MB_OK);
    exit(1);
}

/* --------------------------------------------------------------------- time */
static LARGE_INTEGER g_qpc_freq, g_qpc_zero;

uint64_t host_ticks_us(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (uint64_t)((now.QuadPart - g_qpc_zero.QuadPart) * 1000000ull / g_qpc_freq.QuadPart);
}

uint32_t host_ticks_ms(void) { return (uint32_t)(host_ticks_us() / 1000ull); }
void host_sleep_ms(uint32_t ms) { Sleep(ms ? ms : 1); }

/* ---------------------------------------------------------------- file system */
const char *host_game_dir(void) {
    static char b[MAX_PATH];
    const char *s = getenv("DS_GAMEDIR");
    if (s && *s) return s;
    snprintf(b, sizeof b, "games\\%s", g_game_id);
    return b;
}

const char *host_save_dir(void) {
    static char b[MAX_PATH];
    const char *s = getenv("DS_SAVEDIR");
    if (s && *s) return s;
    const char *appdata = getenv("APPDATA");
    if (appdata && *appdata)
        snprintf(b, sizeof b, "%s\\DemonStar\\%s", appdata, g_game_id);
    else
        snprintf(b, sizeof b, "save\\%s", g_game_id);
    CreateDirectoryA(b, NULL);
    return b;
}

void *host_alloc_guest(uint32_t size) {
    void *p = VirtualAlloc(NULL, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    return p;
}

/* -------------------------------------------------------------------- video */
static HWND  g_hwnd;
static HDC   g_memdc;
static HBITMAP g_dib;
static uint8_t *g_bits;
static int   g_w, g_h;
static int   g_quit;
static int   g_presented;

static void ensure_dib(int w, int h) {
    if (g_bits && g_w == w && g_h == h) return;
    if (g_memdc) { DeleteDC(g_memdc); g_memdc = NULL; }
    if (g_dib) { DeleteObject(g_dib); g_dib = NULL; }
    BITMAPINFO bi;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;          /* top-down */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 8;
    bi.bmiHeader.biCompression = BI_RGB;
    bi.bmiHeader.biClrUsed = 256;
    void *bits = NULL;
    g_dib = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!g_dib) host_fatal("CreateDIBSection failed");
    g_bits = (uint8_t *)bits;
    g_memdc = CreateCompatibleDC(NULL);
    SelectObject(g_memdc, g_dib);
    g_w = w; g_h = h;
}

static LRESULT CALLBACK wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CLOSE:
    case WM_DESTROY:
        g_quit = 1;
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (g_memdc && g_bits) {
            RECT r;
            GetClientRect(h, &r);
            SetStretchBltMode(dc, COLORONCOLOR);
            StretchBlt(dc, 0, 0, r.right, r.bottom, g_memdc, 0, 0, g_w, g_h, SRCCOPY);
        }
        EndPaint(h, &ps);
        return 0;
    }
    default:
        return DefWindowProcA(h, msg, wp, lp);
    }
}

void host_video_init(int w, int h) {
    if (g_hwnd) { ensure_dib(w, h); return; }

    WNDCLASSA wc;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "DemonStarWindow";
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassA(&wc);

    /* pick the largest integer scale that still fits the desktop */
    int dw = GetSystemMetrics(SM_CXSCREEN), dh = GetSystemMetrics(SM_CYSCREEN);
    int scale = 1;
    while ((w * (scale + 1) <= dw - 40) && (h * (scale + 1) <= dh - 80)) scale++;
    RECT r = { 0, 0, w * scale, h * scale };
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    g_hwnd = CreateWindowExA(0, wc.lpszClassName, "DemonStar", WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT, CW_USEDEFAULT,
                             r.right - r.left, r.bottom - r.top, NULL, NULL, wc.hInstance, NULL);
    if (!g_hwnd) host_fatal("CreateWindow failed");
    ensure_dib(w, h);
    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);
    fprintf(stderr, "video init %dx%d (scale %d)\n", w, h, scale);
}

void host_present(const uint8_t *pix, int w, int h, int pitch, const uint32_t *pal) {
    if (!g_hwnd) host_video_init(w, h);
    ensure_dib(w, h);

    for (int y = 0; y < h; y++)
        memcpy(g_bits + (size_t)y * w, pix + (size_t)y * pitch, (size_t)w);

    /* the palette is a 0x00RRGGBB array, GDI wants 0x00BBGGRR entries */
    RGBQUAD q[256];
    for (int i = 0; i < 256; i++) {
        uint32_t c = pal[i];
        q[i].rgbRed = (BYTE)(c >> 16);
        q[i].rgbGreen = (BYTE)(c >> 8);
        q[i].rgbBlue = (BYTE)c;
        q[i].rgbReserved = 0;
    }
    SetDIBColorTable(g_memdc, 0, 256, q);

    HDC dc = GetDC(g_hwnd);
    RECT r;
    GetClientRect(g_hwnd, &r);
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchBlt(dc, 0, 0, r.right, r.bottom, g_memdc, 0, 0, w, h, SRCCOPY);
    ReleaseDC(g_hwnd, dc);
    g_presented++;
}

/* -------------------------------------------------------------------- audio */
#define AUDIO_FRAMES 1024
#define AUDIO_BUFS   3

static HWAVEOUT g_wo;
static WAVEHDR  g_hdr[AUDIO_BUFS];
static short    g_pcm[AUDIO_BUFS][AUDIO_FRAMES * 2];
static CRITICAL_SECTION g_audio_lock;
static HANDLE g_audio_thread;
static int g_audio_started, g_audio_stop;

static void audio_fill(WAVEHDR *h) {
    EnterCriticalSection(&g_audio_lock);
    audio_mix((int16_t *)h->lpData, AUDIO_FRAMES);
    LeaveCriticalSection(&g_audio_lock);
}

static DWORD WINAPI audio_loop(LPVOID arg) {
    (void)arg;
    for (int i = 0; i < AUDIO_BUFS; i++) {
        memset(&g_hdr[i], 0, sizeof g_hdr[i]);
        g_hdr[i].lpData = (LPSTR)g_pcm[i];
        g_hdr[i].dwBufferLength = AUDIO_FRAMES * 2 * sizeof(short);
        waveOutPrepareHeader(g_wo, &g_hdr[i], sizeof g_hdr[i]);
        audio_fill(&g_hdr[i]);
        waveOutWrite(g_wo, &g_hdr[i], sizeof g_hdr[i]);
    }
    while (!g_audio_stop) {
        for (int i = 0; i < AUDIO_BUFS && !g_audio_stop; i++) {
            if (g_hdr[i].dwFlags & WHDR_DONE) {
                audio_fill(&g_hdr[i]);
                waveOutWrite(g_wo, &g_hdr[i], sizeof g_hdr[i]);
            }
        }
        Sleep(2);
    }
    return 0;
}

void host_audio_init(void) {
    if (g_audio_started) return;
    g_audio_started = 1;

    WAVEFORMATEX wf;
    memset(&wf, 0, sizeof wf);
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 2;
    wf.nSamplesPerSec = HOST_AUDIO_RATE;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = (WORD)(wf.nChannels * wf.wBitsPerSample / 8);
    wf.nAvgBytesPerSec = wf.nSamplesPerSec * wf.nBlockAlign;

    MMRESULT rc = waveOutOpen(&g_wo, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL);
    if (rc != MMSYSERR_NOERROR) {
        fprintf(stderr, "audio: waveOutOpen failed (%u), running silent\n", (unsigned)rc);
        g_wo = NULL;
        return;
    }
    g_audio_thread = CreateThread(NULL, 0, audio_loop, NULL, 0, NULL);
}

void host_audio_lock(void) { EnterCriticalSection(&g_audio_lock); }
void host_audio_unlock(void) { LeaveCriticalSection(&g_audio_lock); }

/* -------------------------------------------------------------------- input */
static unsigned char g_keys[256];

static uint32_t poll_buttons(void) {
    uint32_t b = 0;
    if (g_keys[VK_UP] || g_keys['W']) b |= HB_UP;
    if (g_keys[VK_DOWN] || g_keys['S']) b |= HB_DOWN;
    if (g_keys[VK_LEFT] || g_keys['A']) b |= HB_LEFT;
    if (g_keys[VK_RIGHT] || g_keys['D']) b |= HB_RIGHT;
    if (g_keys['Z'] || g_keys[VK_SPACE] || g_keys['J']) b |= HB_FIRE;
    if (g_keys['X'] || g_keys['K']) b |= HB_BOMB;
    if (g_keys[VK_RETURN]) b |= HB_START;
    if (g_keys[VK_TAB]) b |= HB_SELECT;
    if (g_keys['Q']) b |= HB_L;
    if (g_keys['E']) b |= HB_R;
    if (g_keys['R']) b |= HB_TRIANGLE;
    if (g_keys['F']) b |= HB_SQUARE;
    return b;
}

/* minimal gamepad support: first attached device, POV hat + 4 buttons */
static uint32_t poll_gamepad(int *present, int *ax, int *ay) {
    JOYINFOEX ji;
    memset(&ji, 0, sizeof ji);
    ji.dwSize = sizeof ji;
    ji.dwFlags = JOY_RETURNALL;
    *present = 0; *ax = 0; *ay = 0;
    if (joyGetPosEx(JOYSTICKID1, &ji) != JOYERR_NOERROR) return 0;

    *present = 1;
    uint32_t b = 0;
    if (ji.dwPOV != JOY_POVCENTERED) {
        DWORD p = ji.dwPOV;
        if (p > 31500 || p < 4500) b |= HB_UP;
        else if (p < 13500) b |= HB_RIGHT;
        else if (p < 22500) b |= HB_DOWN;
        else b |= HB_LEFT;
    }
    if (ji.dwButtons & 1) b |= HB_FIRE;
    if (ji.dwButtons & 2) b |= HB_BOMB;
    if (ji.dwButtons & 4) b |= HB_L;
    if (ji.dwButtons & 8) b |= HB_R;
    if (ji.dwButtons & 16) b |= HB_START;
    if (ji.dwButtons & 32) b |= HB_SELECT;
    *ax = (int)((int)ji.dwXpos - 32767) * 127 / 32767;
    *ay = (int)((int)ji.dwYpos - 32767) * 127 / 32767;
    return b;
}

static uint32_t g_max_time_ms;

void host_poll(host_input_t *in) {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) g_quit = 1;
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    if (g_hwnd && !IsWindowVisible(g_hwnd)) g_quit = 1;

    for (int i = 0; i < 256; i++) g_keys[i] = (unsigned char)((GetAsyncKeyState(i) >> 15) & 1);
    if (g_keys[VK_ESCAPE]) g_quit = 1;

    int pad_present = 0, ax = 0, ay = 0;
    uint32_t pad = poll_gamepad(&pad_present, &ax, &ay);

    memset(in, 0, sizeof *in);
    in->buttons = poll_buttons() | pad;
    in->ax = ax;
    in->ay = ay;
    if (pad_present) in->p2_present = 0;   /* one pad drives player 1 */
    if (g_quit) in->quit = 1;
    if (g_max_time_ms && host_ticks_ms() > g_max_time_ms) in->quit = 1;
}

/* ------------------------------------------------------------------ netplay */
int host_net_send(const void *buf, int len) { (void)buf; (void)len; return -1; }
int host_net_recv(void *buf, int max) { (void)buf; (void)max; return 0; }
int host_net_cancelled(void) { return 0; }
void host_net_status(const char *msg, int ms) { (void)ms; if (msg) fprintf(stderr, "[net] %s\n", msg); }
void host_net_end(const char *why) { fprintf(stderr, "[net] session over: %s\n", why); }
const char *host_soundfont_path(void) {
    const char *s = getenv("DS_SF2");
    return s && *s ? s : "GeneralUser-GS.sf2";
}

/* --------------------------------------------------------------------- main */
int main(int argc, char **argv) {
    (void)argc; (void)argv;

    QueryPerformanceFrequency(&g_qpc_freq);
    QueryPerformanceCounter(&g_qpc_zero);
    InitializeCriticalSection(&g_log_lock);
    InitializeCriticalSection(&g_audio_lock);
    g_log_ready = 1;

    g_logf = fopen(getenv("DS_LOG") ? getenv("DS_LOG") : "ds.log", "w");
    if (getenv("DS_MAXTIME")) g_max_time_ms = (uint32_t)atoi(getenv("DS_MAXTIME"));

    { extern int rt_trace; rt_trace = getenv("DS_TRACE") != NULL; }

    int idx = (getenv("DS_GAME") && !strcmp(getenv("DS_GAME"), "sm1")) ? 1 : 0;
    launch_opts o = { 0, -1, 0 };
    if (getenv("DS_DIFF")) o.ds1_difficulty = atoi(getenv("DS_DIFF"));

    int rc = game_main(idx, &o);

    g_audio_stop = 1;
    if (g_audio_thread) { WaitForSingleObject(g_audio_thread, 2000); CloseHandle(g_audio_thread); }
    if (g_wo) waveOutClose(g_wo);
    if (g_logf) fclose(g_logf);
    if (g_hwnd) DestroyWindow(g_hwnd);
    return rc;
}
