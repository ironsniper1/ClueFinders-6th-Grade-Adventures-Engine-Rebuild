/* Windows platform layer (Windows 7 to 11, 64-bit), and the program's entry point.
 *   Picture  a resizable window that shows the 640x480 8-bit frame with GDI (StretchDIBits, nearest neighbour),
 *            always 4:3. Alt+Enter or F11: borderless full screen. DPI aware, so Windows doesn't blur it.
 *   Input    mouse and keyboard, as the original. The game draws its own cursor, so Windows' is hidden over the picture.
 *   Sound    waveOut, 16-bit stereo, fed by the game loop. Without a sound device the game runs silently.
 *   Files    --data <folder>, else the program's folder or one above it, else the folder picked last time, else any
 *            drive with the game's CD, else a folder picked in a dialog (kept in CF6.ini). The CD has them in Data.
 *   Saves    the players' files as the original's, beside the program, or in %LOCALAPPDATA%\ClueFinders6 if that
 *            folder can't be written to (Program Files). CF6.ini and CF6.log go there too. */
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../platform.h"
#include "../../game.h"
#include "../../script/natives.h"

#define APP_TITLE "ClueFinders 6th Grade Adventures"
#define FRAME_US 16667  /* 60 pictures a second */

static HINSTANCE inst;
static HWND hwnd;
static HICON icon;
static RECT view;                  /* where the picture is in the window */
static int fullscreen, closing;
static WINDOWPLACEMENT before_full;
static char exe_dir[MAX_PATH], save_dir[MAX_PATH], data_root[MAX_PATH];
static char want_data[MAX_PATH];
static LARGE_INTEGER qpf, qp0;
static uint64_t held_us, hold_start;  /* the clock stands still while the window is moved or resized */

static uint8_t fb[CF6_SCREEN_W * CF6_SCREEN_H];     /* the game draws here */
static uint8_t shown[CF6_SCREEN_W * CF6_SCREEN_H];  /* the last finished picture, for WM_PAINT */
static struct { BITMAPINFOHEADER h; RGBQUAD pal[256]; } bmi;
static RGBQUAD next_pal[256];

/* ---------------------------------------------------------------- time */

static uint64_t real_us(void)
{
    LARGE_INTEGER t;
    uint64_t d;
    QueryPerformanceCounter(&t);
    d = (uint64_t)(t.QuadPart - qp0.QuadPart);
    return d / (uint64_t)qpf.QuadPart * 1000000u + d % (uint64_t)qpf.QuadPart * 1000000u / (uint64_t)qpf.QuadPart;
}

uint32_t plat_ticks_ms(void) { return (uint32_t)((real_us() - held_us) / 1000); }

uint32_t plat_seed(void)
{
    LARGE_INTEGER t;
    uint32_t s;
    QueryPerformanceCounter(&t);
    s = GetTickCount() * 2654435761u ^ (uint32_t)t.QuadPart ^ GetCurrentProcessId();
    return s ? s : 1;
}

/* ---------------------------------------------------------------- input */

enum { EV_MOVE, EV_DOWN, EV_UP };
#define EVENTS 256
static struct { int type, x, y; } events[EVENTS];
static unsigned ev_head, ev_tail;
#define KEYS 64
static char keys[KEYS][12];
static unsigned key_head, key_tail;

static void push_event(int type, LPARAM lp)
{
    int w = view.right - view.left, h = view.bottom - view.top, x, y;
    if (w <= 0 || h <= 0) return;
    x = (int)((long long)((short)LOWORD(lp) - view.left) * CF6_SCREEN_W / w);
    y = (int)((long long)((short)HIWORD(lp) - view.top) * CF6_SCREEN_H / h);
    x = x < 0 ? 0 : x >= CF6_SCREEN_W ? CF6_SCREEN_W - 1 : x;
    y = y < 0 ? 0 : y >= CF6_SCREEN_H ? CF6_SCREEN_H - 1 : y;
    /* one move after another: only the last counts */
    if (type == EV_MOVE && ev_head != ev_tail && events[(ev_head - 1) % EVENTS].type == EV_MOVE) ev_head--;
    if (ev_head - ev_tail >= EVENTS) return;
    events[ev_head % EVENTS].type = type;
    events[ev_head % EVENTS].x = x;
    events[ev_head % EVENTS].y = y;
    ev_head++;
}

static void push_key(const char *name)
{
    if (key_head - key_tail >= KEYS) return;
    snprintf(keys[key_head++ % KEYS], sizeof keys[0], "%s", name);
}

static void pump(void)
{
    MSG m;
    while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
}

void plat_poll_input(plat_pointer *out)
{
    static int x = CF6_SCREEN_W / 2, y = CF6_SCREEN_H / 2;
    static unsigned buttons;
    static char key[12];
    pump();
    memset(out, 0, sizeof *out);
    /* A frame ends at a press or release: the game sees it where it happened, whatever the mouse did next, and a
     * quick click as both. */
    while (ev_tail != ev_head && !out->pressed && !out->released) {
        int type = events[ev_tail % EVENTS].type;
        x = events[ev_tail % EVENTS].x;
        y = events[ev_tail % EVENTS].y;
        ev_tail++;
        if (type == EV_DOWN) { out->pressed = PLAT_BUTTON_LEFT; buttons = PLAT_BUTTON_LEFT; }
        if (type == EV_UP && buttons) { out->released = PLAT_BUTTON_LEFT; buttons = 0; }
    }
    out->x = x;
    out->y = y;
    out->buttons = buttons;
    if (key_tail != key_head) {
        strcpy(key, keys[key_tail++ % KEYS]);
        out->key = key;
        if (strcmp(key, " ") == 0) out->keys = PLAT_KEY_SPACE;
        if (strcmp(key, "Return") == 0 || strcmp(key, "Enter") == 0) out->keys = PLAT_KEY_RETURN;
    }
    out->quit = closing;
    closing = 0;
}

/* ---------------------------------------------------------------- the window */

static void layout_view(HWND h)
{
    RECT rc;
    int cw, ch, w, x;
    GetClientRect(h, &rc);
    cw = rc.right;
    ch = rc.bottom;
    w = cw * CF6_SCREEN_H >= ch * CF6_SCREEN_W ? ch * CF6_SCREEN_W / CF6_SCREEN_H : cw;
    x = w % CF6_SCREEN_W;
    if (w >= CF6_SCREEN_W && x < 16) w -= x;  /* a whole multiple when it is close, so all pixels are the same size */
    view.left = (cw - w) / 2;
    view.right = view.left + w;
    view.top = (ch - w * CF6_SCREEN_H / CF6_SCREEN_W) / 2;
    view.bottom = view.top + w * CF6_SCREEN_H / CF6_SCREEN_W;
}

static void draw(HDC dc)
{
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, view.left, view.top, view.right - view.left, view.bottom - view.top,
                  0, 0, CF6_SCREEN_W, CF6_SCREEN_H, shown, (BITMAPINFO *)&bmi, DIB_RGB_COLORS, SRCCOPY);
}

static void draw_bars(HDC dc)
{
    HBRUSH b = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RECT rc, r;
    GetClientRect(hwnd, &rc);
    r = rc; r.bottom = view.top; FillRect(dc, &r, b);
    r = rc; r.top = view.bottom; FillRect(dc, &r, b);
    r = rc; r.right = view.left; FillRect(dc, &r, b);
    r = rc; r.left = view.right; FillRect(dc, &r, b);
}

static void set_fullscreen(int on)
{
    LONG style = GetWindowLongA(hwnd, GWL_STYLE);
    if (on == fullscreen) return;
    if (on) {
        MONITORINFO mi;
        mi.cbSize = sizeof mi;
        before_full.length = sizeof before_full;
        if (!GetWindowPlacement(hwnd, &before_full) ||
            !GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) return;
        SetWindowLongA(hwnd, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    } else {
        SetWindowLongA(hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(hwnd, &before_full);
        SetWindowPos(hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    fullscreen = on;
}

/* the keys the game knows by name; a printable character comes with WM_CHAR */
static void key_down(WPARAM vk, LPARAM lp)
{
    int ctrl = GetKeyState(VK_CONTROL) < 0;
    char b[12];
    switch (vk) {
    case VK_F11:    set_fullscreen(!fullscreen); return;
    case VK_ESCAPE:
        if (fullscreen && GetKeyState(VK_SHIFT) < 0) set_fullscreen(0);
        else push_key("Esc");
        return;
    case VK_SPACE:  push_key(" "); return;
    case VK_RETURN: push_key(lp & 1 << 24 ? "Enter" : "Return"); return;  /* Enter: the number pad's */
    case VK_BACK:   push_key("Backspace"); return;
    case VK_DELETE: push_key("Delete"); return;
    case VK_PRIOR:  push_key("PageUp"); return;
    case VK_NEXT:   push_key("PageDown"); return;
    case VK_UP:     push_key("Up"); return;
    case VK_DOWN:   push_key("Down"); return;
    case VK_LEFT:   push_key("Left"); return;
    case VK_RIGHT:  push_key("Right"); return;
    case VK_HOME:   push_key("Home"); return;
    case VK_END:    push_key("End"); return;
    }
    if (ctrl && GetKeyState(VK_MENU) >= 0 && vk >= 'A' && vk <= 'Z') {
        snprintf(b, sizeof b, "Ctrl-%c", (int)vk);
        push_key(b);
    }
}

static int held;  /* the button, by the messages so far */

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_CLOSE: closing = 1; return 0;  /* the script asks the player, and saves */
    case WM_ENDSESSION:
        if (wp) natives_save();  /* Windows is closing */
        return 0;
    case WM_SIZE: layout_view(h); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        draw_bars(dc);
        draw(dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ENTERSIZEMOVE: hold_start = real_us(); return 0;
    case WM_EXITSIZEMOVE:
        if (hold_start) held_us += real_us() - hold_start;
        hold_start = 0;
        return 0;
    case WM_GETMINMAXINFO: {
        RECT r = { 0, 0, CF6_SCREEN_W / 2, CF6_SCREEN_H / 2 };
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        ((MINMAXINFO *)lp)->ptMinTrackSize.x = r.right - r.left;
        ((MINMAXINFO *)lp)->ptMinTrackSize.y = r.bottom - r.top;
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(h, &p);
            SetCursor(PtInRect(&view, p) ? NULL : LoadCursor(NULL, IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE: push_event(EV_MOVE, lp); return 0;
    case WM_LBUTTONDOWN: SetCapture(h); held = 1; push_event(EV_DOWN, lp); return 0;
    case WM_LBUTTONUP: if (held) push_event(EV_UP, lp); held = 0; ReleaseCapture(); return 0;
    case WM_CAPTURECHANGED: {
        /* another window took the mouse away: let go of what is held */
        POINT p;
        if (!held) return 0;
        held = 0;
        GetCursorPos(&p);
        ScreenToClient(h, &p);
        push_event(EV_UP, MAKELPARAM(p.x, p.y));
        return 0;
    }
    case WM_SYSKEYDOWN:
        if (wp == VK_RETURN) { if (!(lp & 1 << 30)) set_fullscreen(!fullscreen); return 0; }
        if (wp == VK_F4) break;
        return 0;  /* no window menu on Alt or F10: it would stop the game */
    case WM_SYSKEYUP: case WM_SYSCHAR: return 0;
    case WM_KEYDOWN: key_down(wp, lp); return 0;
    case WM_CHAR:
        if (wp > 32 && wp < 127) { char b[2] = { (char)wp, 0 }; push_key(b); }
        return 0;
    }
    return DefWindowProcA(h, m, wp, lp);
}

static int create_window(void)
{
    WNDCLASSEXA wc;
    RECT work, r;
    int scale = 1, w, h;
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndproc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = icon ? icon : LoadIcon(NULL, IDI_APPLICATION);
    wc.lpszClassName = "CF6EngineWindow";
    if (!RegisterClassExA(&wc)) return -1;
    /* the largest whole multiple that fits the desktop */
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    for (;; scale++) {
        SetRect(&r, 0, 0, CF6_SCREEN_W * (scale + 1), CF6_SCREEN_H * (scale + 1));
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        if (r.right - r.left > work.right - work.left || r.bottom - r.top > work.bottom - work.top) break;
    }
    SetRect(&r, 0, 0, CF6_SCREEN_W * scale, CF6_SCREEN_H * scale);
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    w = r.right - r.left;
    h = r.bottom - r.top;
    hwnd = CreateWindowExA(0, wc.lpszClassName, APP_TITLE, WS_OVERLAPPEDWINDOW, work.left + (work.right - work.left - w) / 2,
                           work.top + (work.bottom - work.top - h) / 2, w, h, NULL, NULL, inst, NULL);
    if (!hwnd) return -1;
    layout_view(hwnd);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    return 0;
}

/* ---------------------------------------------------------------- picture */

uint8_t *plat_framebuffer(void) { return fb; }

void plat_set_palette(int first, int count, const plat_rgb *colors)
{
    for (int i = 0; i < count && first + i < 256; i++) {
        next_pal[first + i].rgbRed = colors[i].r;
        next_pal[first + i].rgbGreen = colors[i].g;
        next_pal[first + i].rgbBlue = colors[i].b;
    }
}

static void audio_flush(void);

/* shows the picture and waits until its time is up, so a frame takes 1/60 s however long its work took */
void plat_present(void)
{
    static uint64_t next;
    static uint32_t log_ms;
    uint64_t now;
    memcpy(shown, fb, sizeof shown);
    memcpy(bmi.pal, next_pal, sizeof bmi.pal);
    if (!IsIconic(hwnd)) {
        HDC dc = GetDC(hwnd);
        draw(dc);
        ReleaseDC(hwnd, dc);
    }
    audio_flush();
    if (plat_ticks_ms() - log_ms > 1000) { fflush(stdout); log_ms = plat_ticks_ms(); }

    now = real_us();
    next += FRAME_US;
    if (next < now || next > now + 2 * FRAME_US) next = now;  /* behind, or the first time */
    while ((now = real_us()) + 500 < next) {
        MsgWaitForMultipleObjects(0, NULL, FALSE, (DWORD)((next - now + 500) / 1000), QS_ALLINPUT);
        pump();
    }
}

/* ---------------------------------------------------------------- sound */

#define BUFS 8
#define BUF_FRAMES 512  /* 23 ms each at 22050 Hz, 186 ms in all */
static HWAVEOUT wo;
static WAVEHDR hdr[BUFS];
static int16_t pcm[BUFS][BUF_FRAMES * 2];
static int fill, head, queued, idle;  /* frames in the buffer being filled; its number; buffers playing */
static int silent;                    /* no sound device: the sound goes nowhere, at the right speed */
static uint32_t rate_hz;
static uint64_t silent_from, silent_taken;

int plat_audio_open(int rate, int channels)
{
    WAVEFORMATEX f;
    if (channels != 2) return -1;
    rate_hz = (uint32_t)rate;
    memset(&f, 0, sizeof f);
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 2;
    f.nSamplesPerSec = rate_hz;
    f.wBitsPerSample = 16;
    f.nBlockAlign = 4;
    f.nAvgBytesPerSec = rate_hz * 4;
    if (waveOutOpen(&wo, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        printf("cf6: no sound device, playing without sound\n");
        wo = NULL;
        silent = 1;
        return 0;
    }
    for (int i = 0; i < BUFS; i++) {
        hdr[i].lpData = (LPSTR)pcm[i];
        hdr[i].dwBufferLength = sizeof pcm[i];
        waveOutPrepareHeader(wo, &hdr[i], sizeof hdr[i]);
    }
    return 0;
}

static void submit(void)
{
    MMRESULT r = waveOutWrite(wo, &hdr[head], sizeof hdr[head]);
    fill = 0;
    if (r != MMSYSERR_NOERROR) {
        printf("cf6: the sound device stopped working (%u), playing on without sound\n", (unsigned)r);
        silent = 1;
        return;
    }
    head = (head + 1) % BUFS;
    queued++;
}

int plat_audio_room(void)
{
    if (silent) {
        /* what a device would have played by now; time with nothing to play is gone */
        uint64_t due = real_us() * rate_hz / 1000000u;
        if (due > silent_from + silent_taken + BUFS * BUF_FRAMES) silent_from = due - silent_taken - BUFS * BUF_FRAMES;
        return due > silent_from + silent_taken ? (int)(due - silent_from - silent_taken) : 0;
    }
    if (!wo) return 0;
    while (queued && hdr[(head + BUFS - queued) % BUFS].dwFlags & WHDR_DONE) queued--;
    return (BUFS - queued) * BUF_FRAMES - fill;
}

int plat_audio_write(const int16_t *samples, size_t frames)
{
    size_t done = 0;
    if ((size_t)plat_audio_room() < frames) frames = (size_t)plat_audio_room();
    if (silent) { silent_taken += frames; return (int)frames; }
    while (done < frames && !silent) {
        size_t n = BUF_FRAMES - (size_t)fill;
        if (n > frames - done) n = frames - done;
        memcpy(pcm[head] + fill * 2, samples + done * 2, n * 4);
        fill += (int)n;
        done += n;
        if (fill == BUF_FRAMES) submit();
    }
    idle = 0;
    return (int)frames;
}

/* the mixer stops writing when all is quiet: the last sound's end must not wait in a buffer that isn't full */
static void audio_flush(void)
{
    if (!wo || silent || !fill || ++idle < 3) return;
    memset(pcm[head] + fill * 2, 0, (size_t)(BUF_FRAMES - fill) * 4);
    submit();
}

void plat_audio_close(void)
{
    if (!wo) return;
    waveOutReset(wo);
    for (int i = 0; i < BUFS; i++) waveOutUnprepareHeader(wo, &hdr[i], sizeof hdr[i]);
    waveOutClose(wo);
    wo = NULL;
}

/* ---------------------------------------------------------------- the player's files */

const char *plat_user_dir(void)
{
    static char dir[MAX_PATH + 2];
    snprintf(dir, sizeof dir, "%s\\", save_dir);
    return dir;
}

/* ---------------------------------------------------------------- the game's files */

const char *plat_data_root(void) { return data_root; }

/* Windows reads ahead by itself */
plat_ahead *plat_ahead_open(FILE *f) { (void)f; return NULL; }
int    plat_ahead_ready(plat_ahead *a, size_t n) { (void)a; (void)n; return 1; }
size_t plat_ahead_read(plat_ahead *a, void *buf, size_t n) { (void)a; (void)buf; (void)n; return 0; }
void   plat_ahead_close(plat_ahead *a) { (void)a; }

static int is_file(const char *dir, const char *name)
{
    char p[MAX_PATH + 40];
    DWORD a;
    snprintf(p, sizeof p, "%s\\%s", dir, name);
    a = GetFileAttributesA(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* The other ClueFinders games have RSC and Scripts folders too, so two of this one's own files are looked for. */
static int is_game(const char *dir)
{
    return *dir && is_file(dir, "Scripts\\StartUp.mps") && is_file(dir, "Scripts\\growth.mps") && is_file(dir, "RSC\\Com.rsc");
}

/* dir, or the Data folder in it as on the CD */
static int use_folder(const char *dir)
{
    char sub[MAX_PATH + 8];
    size_t n;
    if (!*dir) return 0;
    snprintf(sub, sizeof sub, "%s", dir);
    n = strlen(sub);
    if (!is_game(sub)) {
        snprintf(sub + n, sizeof sub - n, "%sData", sub[n - 1] == '\\' || sub[n - 1] == '/' ? "" : "\\");
        if (!is_game(sub)) return 0;
    }
    snprintf(data_root, sizeof data_root - 1, "%s", sub);
    for (char *s = data_root; *s; s++) if (*s == '\\') *s = '/';
    n = strlen(data_root);
    if (data_root[n - 1] != '/') strcpy(data_root + n, "/");
    return 1;
}

static void ini_path(char *out, size_t n) { snprintf(out, n, "%s\\CF6.ini", save_dir); }

static int find_game(void)
{
    char p[MAX_PATH], ini[MAX_PATH + 16];
    if (use_folder(want_data)) return 1;
    snprintf(p, sizeof p, "%s", exe_dir);
    for (int i = 0; i < 4; i++) {
        char *s;
        if (use_folder(p)) return 1;
        if (!(s = strrchr(p, '\\'))) break;
        *s = 0;
    }
    ini_path(ini, sizeof ini);
    if (GetPrivateProfileStringA("CF6", "DataFolder", "", p, sizeof p, ini) && use_folder(p)) return 1;
    for (int pass = 0; pass < 2; pass++) {  /* CD drives first */
        DWORD drives = GetLogicalDrives();
        for (int i = 2; i < 26; i++) {
            char root[4] = { (char)('A' + i), ':', '\\', 0 };
            UINT t;
            if (!(drives & 1u << i)) continue;
            t = GetDriveTypeA(root);
            if ((pass == 0) != (t == DRIVE_CDROM) || t == DRIVE_REMOTE || t == DRIVE_NO_ROOT_DIR) continue;
            root[2] = 0;
            if (use_folder(root)) return 1;
        }
    }
    return 0;
}

static int pick_game(void)
{
    for (;;) {
        BROWSEINFOA bi;
        LPITEMIDLIST id;
        char p[MAX_PATH] = "", ini[MAX_PATH + 16];
        memset(&bi, 0, sizeof bi);
        bi.lpszTitle = "Where is the ClueFinders 6th Grade Adventures CD?\n"
                       "Pick the CD drive, or a folder with a copy of the CD (its Data folder has RSC, Scripts and Movies).";
        bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
        if (!(id = SHBrowseForFolderA(&bi))) return 0;
        SHGetPathFromIDListA(id, p);
        CoTaskMemFree(id);
        if (use_folder(p)) {
            ini_path(ini, sizeof ini);
            WritePrivateProfileStringA("CF6", "DataFolder", p, ini);
            return 1;
        }
        if (MessageBoxA(NULL, "That folder doesn't hold the game: it needs the Data folder from the "
                              "ClueFinders 6th Grade Adventures CD.\n\nTry another folder?",
                        APP_TITLE, MB_RETRYCANCEL | MB_ICONEXCLAMATION) != IDRETRY) return 0;
    }
}

static int can_write(const char *dir)
{
    char p[MAX_PATH + 32];
    HANDLE f;
    snprintf(p, sizeof p, "%s\\cf6_write_test.tmp", dir);
    f = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    CloseHandle(f);
    return 1;
}

static void choose_save_dir(void)
{
    char p[MAX_PATH];
    snprintf(save_dir, sizeof save_dir, "%s", exe_dir);
    if (can_write(exe_dir)) return;
    if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE, NULL, 0, p))) {
        snprintf(save_dir, sizeof save_dir, "%.240s\\ClueFinders6", p);
        CreateDirectoryA(save_dir, NULL);
    }
}

/* ---------------------------------------------------------------- start and end */

int plat_init(const char *self)
{
    char p[MAX_PATH + 32];
    (void)self;
    if (!find_game() && !pick_game()) {
        MessageBoxA(NULL, "The game's files weren't found.\n\nPut the ClueFinders 6th Grade Adventures CD in the drive, or copy "
                          "its Data folder next to this program, and start it again.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return -1;
    }
    printf("cf6: game files in %s, saves in %s\n", data_root, save_dir);
    /* the original's icon, from the player's own copy: the CD keeps it beside Data */
    snprintf(p, sizeof p, "%s../INSTALL/HD/CF6.ICO", data_root);
    icon = (HICON)LoadImageA(NULL, p, IMAGE_ICON, 32, 32, LR_LOADFROMFILE);

    bmi.h.biSize = sizeof bmi.h;
    bmi.h.biWidth = CF6_SCREEN_W;
    bmi.h.biHeight = -CF6_SCREEN_H;  /* top line first */
    bmi.h.biPlanes = 1;
    bmi.h.biBitCount = 8;
    bmi.h.biClrUsed = 256;
    if (create_window() != 0) {
        MessageBoxA(NULL, "The game's window could not be opened.", APP_TITLE, MB_OK | MB_ICONERROR);
        return -1;
    }
    return 0;
}

void plat_shutdown(void)
{
    plat_audio_close();
    if (hwnd) DestroyWindow(hwnd);
    hwnd = NULL;
}

int main(int argc, char **argv)
{
    const char *script = "StartUp.mps";
    char p[MAX_PATH + 16], *s;
    int full = 0, r = 1;
    HANDLE once;

    inst = GetModuleHandleA(NULL);
    QueryPerformanceFrequency(&qpf);
    QueryPerformanceCounter(&qp0);
    GetModuleFileNameA(NULL, exe_dir, sizeof exe_dir);
    if ((s = strrchr(exe_dir, '\\'))) *s = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--data") == 0 && i + 1 < argc) snprintf(want_data, sizeof want_data, "%s", argv[++i]);
        else if (strcmp(argv[i], "--script") == 0 && i + 1 < argc) script = argv[++i];
        else if (strcmp(argv[i], "--fullscreen") == 0) full = 1;
        else if (strcmp(argv[i], "--trace") == 0) vm_trace = 1;
        else {
            MessageBoxA(NULL, "CF6.exe [--data folder] [--fullscreen] [--script NAME.mps] [--trace]", APP_TITLE, MB_OK | MB_ICONINFORMATION);
            return 2;
        }
    }

    /* two at once would write over each other's saves */
    once = CreateMutexA(NULL, FALSE, "CF6EngineRunning");
    if (once && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowA("CF6EngineWindow", NULL);
        if (other) { ShowWindow(other, IsIconic(other) ? SW_RESTORE : SW_SHOW); SetForegroundWindow(other); }
        return 0;
    }
    choose_save_dir();
    snprintf(p, sizeof p, "%s\\CF6.log", save_dir);
    if (!freopen(p, "w", stdout)) freopen("NUL", "w", stdout);

    timeBeginPeriod(1);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (plat_init(argv[0]) == 0) {
        if (full) set_fullscreen(1);
        r = game_run(script);
        if (r != 0) MessageBoxA(hwnd, "The game could not start. CF6.log says why.", APP_TITLE, MB_OK | MB_ICONERROR);
        plat_shutdown();
    }
    CoUninitialize();
    timeEndPeriod(1);
    fflush(stdout);
    return r;
}
