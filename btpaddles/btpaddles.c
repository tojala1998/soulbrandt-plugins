/* btpaddles.c: a native Soulbrandt plugin (docs/143 section 8) that makes a DualSense Edge's back paddles and Fn
 * buttons (and a DualSense's mute button) work over Bluetooth.
 *
 * WHY. Over Bluetooth a DualSense first sends its short input report (0x01), which has no bits for those buttons; it
 * switches to its full report (0x31) once a program asks for it, by reading one of its feature reports. SDL and Steam
 * Input read the calibration report (0x05) when they open the pad, so the buttons work in games that use them. The
 * game's own HID reader (ps3recomp's libs/input/pad_hid_sony.c) reads the buttons from the full report, but the only
 * thing that switches the pad is its first vibration report, so until something vibrates, Bluetooth has no paddles.
 * Over USB there is only the full report, which is why a cable works.
 *
 * WHAT IT DOES. A thread of its own looks for DualSense and DualSense Edge pads (Sony 054C, product 0CE6 / 0DF2)
 * every 3 seconds and reads the calibration report of each one on Bluetooth (an input report longer than 64 bytes),
 * which switches it to the full report. Reading it again changes nothing, so it does that on every pass: a pad that
 * reconnects (or wakes up) gets switched again within 3 seconds. The plugin only reads from the pad; it never writes
 * to it, and touches nothing in the game: no hooks, no game memory. It works on every disc.
 *
 * Free of the C library: kernel32, hid and setupapi only (build.ps1 makes their import libraries). */
#include "des_plugin.h"

#define EXPORT __declspec(dllexport)
#define WINAPI __stdcall
#define IMPORT __declspec(dllimport)

typedef void* HANDLE;
typedef int BOOL;
typedef unsigned long DWORD;
typedef unsigned short USHORT;
typedef unsigned short WCHAR;
typedef struct { DWORD d1; USHORT d2, d3; unsigned char d4[8]; } GUID;
typedef struct { DWORD size; GUID guid; DWORD flags; uintptr_t reserved; } DEVICE_INTERFACE_DATA;
typedef struct { DWORD size; USHORT vid, pid, ver; } HID_ATTRIBUTES;
typedef struct { USHORT usage, usage_page, in_len, out_len, feat_len, reserved[17], other[10]; } HID_CAPS;

IMPORT HANDLE WINAPI CreateThread(void*, uintptr_t, DWORD (WINAPI*)(void*), void*, DWORD, DWORD*);
IMPORT HANDLE WINAPI CreateFileW(const WCHAR*, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
IMPORT BOOL WINAPI CloseHandle(HANDLE);
IMPORT void WINAPI Sleep(DWORD);
IMPORT void WINAPI HidD_GetHidGuid(GUID*);
IMPORT unsigned char WINAPI HidD_GetAttributes(HANDLE, HID_ATTRIBUTES*);
IMPORT unsigned char WINAPI HidD_GetFeature(HANDLE, void*, DWORD);
IMPORT unsigned char WINAPI HidD_GetPreparsedData(HANDLE, void**);
IMPORT unsigned char WINAPI HidD_FreePreparsedData(void*);
IMPORT long WINAPI HidP_GetCaps(void*, HID_CAPS*);
IMPORT HANDLE WINAPI SetupDiGetClassDevsW(const GUID*, const WCHAR*, HANDLE, DWORD);
IMPORT BOOL WINAPI SetupDiEnumDeviceInterfaces(HANDLE, void*, const GUID*, DWORD, DEVICE_INTERFACE_DATA*);
IMPORT BOOL WINAPI SetupDiGetDeviceInterfaceDetailW(HANDLE, DEVICE_INTERFACE_DATA*, void*, DWORD, DWORD*, void*);
IMPORT BOOL WINAPI SetupDiDestroyDeviceInfoList(HANDLE);

#define INVALID_HANDLE ((HANDLE)(intptr_t)-1)
#define DIGCF_PRESENT 0x02
#define DIGCF_DEVICEINTERFACE 0x10
#define HIDP_STATUS_SUCCESS 0x00110000L

/* The compiler may call these for struct copies and clears even in freestanding code. */
void* memset(void* d, int c, size_t n) { unsigned char* p = d; while (n--) *p++ = (unsigned char)c; return d; }
void* memcpy(void* d, const void* s, size_t n) { unsigned char* p = d; const unsigned char* q = s; while (n--) *p++ = *q++; return d; }

static const des_plugin_api* s_api;

/* Pads already named in the log (by their device path's hash), so a pad is logged once, not every 3 seconds. */
static uint32_t s_told[8];

static uint32_t path_hash(const WCHAR* p)
{
    uint32_t h = 2166136261u;
    for (; *p; p++) { h ^= (uint32_t)(*p | 0x20); h *= 16777619u; }
    return h;
}

static void once(const WCHAR* path, USHORT pid)
{
    uint32_t h = path_hash(path);
    for (int i = 0; i < 8; i++) if (s_told[i] == h) return;
    for (int i = 0; i < 8; i++) if (!s_told[i]) { s_told[i] = h; break; }
    s_api->log("btpaddles", "%s on Bluetooth: switched to full input reports (paddles, Fn and mute buttons)",
               pid == 0x0DF2 ? "DualSense Edge" : "DualSense");
}

/* One pass over the HID devices: read the calibration report of each DualSense on Bluetooth. */
static void pass(void)
{
    static unsigned char detail[2048];   /* SP_DEVICE_INTERFACE_DETAIL_DATA_W: cbSize, then the path */
    static unsigned char feature[256];
    GUID hid;
    HidD_GetHidGuid(&hid);
    HANDLE set = SetupDiGetClassDevsW(&hid, 0, 0, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE) return;
    for (DWORD i = 0;; i++) {
        DEVICE_INTERFACE_DATA ifd;
        memset(&ifd, 0, sizeof ifd);
        ifd.size = sizeof ifd;
        if (!SetupDiEnumDeviceInterfaces(set, 0, &hid, i, &ifd)) break;
        DWORD need = 0;
        *(DWORD*)detail = 8;   /* sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W) on x64 */
        if (!SetupDiGetDeviceInterfaceDetailW(set, &ifd, detail, sizeof detail - 2, &need, 0)) continue;
        detail[sizeof detail - 2] = detail[sizeof detail - 1] = 0;
        const WCHAR* path = (const WCHAR*)(detail + 4);
        /* Read and write access, shared, as SDL and the game open it (feature reports want both). */
        HANDLE h = CreateFileW(path, 0xC0000000u, 3, 0, 3, 0, 0);
        if (h == INVALID_HANDLE) continue;
        HID_ATTRIBUTES at;
        memset(&at, 0, sizeof at);
        at.size = sizeof at;
        if (HidD_GetAttributes(h, &at) && at.vid == 0x054C && (at.pid == 0x0CE6 || at.pid == 0x0DF2)) {
            HID_CAPS caps;
            memset(&caps, 0, sizeof caps);
            void* pp = 0;
            if (HidD_GetPreparsedData(h, &pp)) {
                if (HidP_GetCaps(pp, &caps) != HIDP_STATUS_SUCCESS) caps.in_len = 0;
                HidD_FreePreparsedData(pp);
            }
            if (caps.in_len > 64) {   /* Bluetooth (USB's input report is 64 bytes) */
                DWORD len = caps.feat_len > 64 ? caps.feat_len : 64;
                if (len > sizeof feature) len = sizeof feature;
                memset(feature, 0, sizeof feature);
                feature[0] = 0x05;   /* calibration */
                if (HidD_GetFeature(h, feature, len)) once(path, at.pid);
            }
        }
        CloseHandle(h);
    }
    SetupDiDestroyDeviceInfoList(set);
}

static DWORD WINAPI worker(void* arg)
{
    (void)arg;
    for (;;) { pass(); Sleep(3000); }
    return 0;
}

EXPORT int des_plugin_init(const des_plugin_api* api)
{
    if (!api || api->version < 1 || api->size < sizeof(des_plugin_api)) return 1;
    s_api = api;
    HANDLE t = CreateThread(0, 0, worker, 0, 0, 0);
    if (!t) { api->log("btpaddles", "couldn't start its thread; doing nothing"); return 1; }
    CloseHandle(t);
    api->log("btpaddles", "loaded: DualSense pads on Bluetooth get their full input reports");
    return 0;
}
