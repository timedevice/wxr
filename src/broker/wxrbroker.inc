/* wxrbroker.inc - app activation in the WXR broker (wxrsvc --wxr). Included by wxrsvc.c after L(). Role: what
   Windows 10's activation service does for ApplicationActivationManager::ActivateApplication. wxr.exe (or any local
   client of the same user) sends "activate\t<AUMID>\t<arguments>" over the pipe \\.\pipe\wxr.broker.<session>.<root tag>; the
   broker looks the AUMID up in the root's registered packages and starts the app (wxrlaunch.inc). Reply: "ok <pid>"
   or "error <message>". Only packages registered in the root can be started; remote clients are refused; the pipe
   keeps the default DACL (this user, SYSTEM, administrators). Apps started here inherit VxKex from the broker. */
#include <stddef.h>
#define WXR_OUT(...) L(__VA_ARGS__)
#include "../launcher/wxrlaunch.inc"

#include "../launcher/wxrpipe.inc"

static char g_broker_root[MAX_PATH];
static void broker_pipe_name(char *out, size_t cap)
{
    wxr_broker_pipe_a(g_broker_root, out, (int)cap);
}
/* The stand-in frame and splash screen of a starting UWP app (wxrsys WxrEarlyFrame, one thread per app). wxrsys is
   loaded with WXR_LOADER cleared, so the loader layer stays off in the broker. */
typedef void(WINAPI *PEarlyFrame)(const WCHAR *, DWORD, HANDLE);
typedef struct {
    WCHAR aumid[400];
    DWORD pid;
    HANDLE process;
} BrokerEarly;
static PEarlyFrame g_early_frame;
static void broker_load_layer(void)
{
    char path[MAX_PATH], loader[8];
    DWORD had = GetEnvironmentVariableA("WXR_LOADER", loader, sizeof loader);
    HMODULE layer;
    _snprintf(path, MAX_PATH, "%s\\Layer\\wxrsys.dll", g_broker_root);
    SetEnvironmentVariableA("WXR_LOADER", NULL);
    layer = LoadLibraryA(path);
    if (had && had < sizeof loader) {
        SetEnvironmentVariableA("WXR_LOADER", loader);
    }
    g_early_frame = layer ? (PEarlyFrame)GetProcAddress(layer, "WxrEarlyFrame") : NULL;
    if (!g_early_frame) {
        L("%s: no WxrEarlyFrame (%lu): apps show their frame when their window comes", path, GetLastError());
    }
}
static DWORD WINAPI broker_early_thread(LPVOID x)
{
    BrokerEarly *e = (BrokerEarly *)x;
    g_early_frame(e->aumid, e->pid, e->process);
    CloseHandle(e->process);
    free(e);
    return 0;
}
static int broker_early_frame(const char *aumid, DWORD pid, HANDLE process)
{
    BrokerEarly *e;
    HANDLE thread;
    if (!g_early_frame || !(e = (BrokerEarly *)calloc(1, sizeof *e))) {
        return 0;
    }
    MultiByteToWideChar(CP_UTF8, 0, aumid, -1, e->aumid, 400);
    e->pid = pid;
    e->process = process;
    thread = CreateThread(NULL, 0, broker_early_thread, e, 0, NULL);
    if (!thread) {
        free(e);
        return 0;
    }
    CloseHandle(thread);
    return 1;
}
#include "wxract.inc" /* activation records, running apps, single instance */
static WCHAR *broker_wdup(const char *s, int len, UINT cp)
{
    int n = MultiByteToWideChar(cp, 0, s, len, NULL, 0);
    WCHAR *w = (WCHAR *)malloc((n + 1) * sizeof(WCHAR));
    if (w) {
        MultiByteToWideChar(cp, 0, s, len, w, n);
        w[n] = 0;
    }
    return w;
}
/* requests (one per pipe message; replies "ok ..." or "error <message>"):
     act\t<AUMID>\t<kind>\t<verb>\t<args>[\t<item>]...   UTF-8: an activation (wxr.exe)
     getact\t<id>                                          the record an app was started with (its layer)
     factory\t<class>\t<iid>                               a hosted service's factory, marshaled (wxroop.inc)
     activate\t<AUMID>\t<arguments>                        ANSI, older wxr.exe: one quoted existing path = a file */
static void broker_request(char *req, char *reply, int cap)
{
    if (!strncmp(req, "getact\t", 7)) {
        act_reply(strtoul(req + 7, NULL, 10), reply, cap);
        return;
    }
    if (!strncmp(req, "factory\t", 8)) {
        oop_factory_reply(req + 8, reply, cap);
        return;
    }
    if (!strncmp(req, "act\t", 4)) {
        char *f[5], *p = req + 4;
        WCHAR *w[5] = {0}, **items = NULL;
        int k, n = 0, cap2 = 0;
        /* aumid, kind, verb, args; the items follow the args field only when there are some */
        for (k = 0; k < 4; k++) {
            f[k] = p;
            if ((p = strchr(p, '\t'))) {
                *p++ = 0;
            } else if (k == 3) {
                p = f[3] + strlen(f[3]);
            } else {
                _snprintf(reply, cap, "error malformed request");
                return;
            }
        }
        f[4] = p;
        for (k = 0; k < 4; k++) {
            w[k] = broker_wdup(f[k], -1, CP_UTF8);
        }
        for (p = f[4]; *p;) {
            char *e = strchr(p, '\t');
            int len = e ? (int)(e - p) : (int)strlen(p);
            if (n == cap2) {
                cap2 = cap2 ? cap2 * 2 : 8;
                items = (WCHAR **)realloc(items, cap2 * sizeof *items);
            }
            if (len && (items[n] = broker_wdup(p, len, CP_UTF8))) {
                n++;
            }
            p += len + (e ? 1 : 0);
        }
        broker_activate_w(w[0] ? w[0] : L"", atoi(f[1]), w[2], w[3], n, (const WCHAR *const *)items, reply, cap);
        while (n > 0) {
            free(items[--n]);
        }
        free(items);
        for (k = 0; k < 4; k++) {
            free(w[k]);
        }
        return;
    }
    if (!strncmp(req, "activate\t", 9)) {
        char *t1 = req + 9, *t2 = strchr(t1, '\t');
        WCHAR *au, *args;
        if (t2) {
            *t2++ = 0;
        }
        au = broker_wdup(t1, -1, CP_ACP);
        args = broker_wdup(t2 ? t2 : "", -1, CP_ACP);
        if (au && args) {
            WCHAR path[MAX_PATH * 2];
            size_t l = lstrlenW(args);
            /* "path" */
            if (l > 2 && l < MAX_PATH * 2 && args[0] == L'"' && args[l - 1] == L'"' &&
                wcschr(args + 1, L'"') == args + l - 1) {
                const WCHAR *one = path;
                lstrcpynW(path, args + 1, (int)l - 1);
                if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
                    broker_activate_w(au, 3, L"open", L"", 1, &one, reply, cap);
                    free(au);
                    free(args);
                    return;
                }
            }
            broker_activate_w(au, 0, L"", args, 0, NULL, reply, cap);
        } else {
            _snprintf(reply, cap, "error out of memory");
        }
        free(au);
        free(args);
        return;
    }
    _snprintf(reply, cap, "error unknown request");
}
static HANDLE broker_pipe(const char *name)
{
    HANDLE p;
    while ((p = CreateNamedPipeA(name, PIPE_ACCESS_DUPLEX,
                                 PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT |
                                         0x8 /* PIPE_REJECT_REMOTE_CLIENTS */,
                                 PIPE_UNLIMITED_INSTANCES, 65536, 65536, 0, NULL)) == INVALID_HANDLE_VALUE) {
        L("CreateNamedPipe failed %lu", GetLastError());
        Sleep(1000);
    }
    return p;
}
static DWORD WINAPI broker_thread(LPVOID x)
{
    char name[100];
    HANDLE p;
    (void)x;
    broker_load_layer();
    broker_pipe_name(name, sizeof name);
    L("activation endpoint %s", name);
    p = broker_pipe(name);
    for (;;) {
        static char req[65536], reply[65536];
        HANDLE next;
        DWORD n = 0;
        if (ConnectNamedPipe(p, NULL) || GetLastError() == ERROR_PIPE_CONNECTED) {
            if (ReadFile(p, req, sizeof req - 1, &n, NULL)) {
                req[n] = 0;
                broker_request(req, reply, sizeof reply);
                WriteFile(p, reply, (DWORD)strlen(reply), &n, NULL);
                FlushFileBuffers(p);
            }
        }
        /* the next instance before this one goes: a client calling with none there gets "file not found" at once
           instead of waiting its turn */
        next = broker_pipe(name);
        DisconnectNamedPipe(p);
        CloseHandle(p);
        p = next;
    }
    return 0;
}
/* idle exit: once no process from <root>\WindowsApps has run for 60 s (and the broker itself is older than that),
   the broker stops, wxr.exe starts it again on the next activation. Counts every WXR app, also the ones wxrrun
   starts. WXR_BROKER_STAY=1 keeps it running. */
#include <tlhelp32.h>
static int broker_apps_running(void)
{
    char dir[MAX_PATH + 16];
    size_t dl;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 pe;
    int n = 0;
    BOOL(WINAPI * qfp)(HANDLE, DWORD, LPSTR, PDWORD) = (BOOL(WINAPI *)(HANDLE, DWORD, LPSTR, PDWORD))GetProcAddress(
            GetModuleHandleA("kernel32.dll"), "QueryFullProcessImageNameA");
    if (s == INVALID_HANDLE_VALUE || !qfp) {
        return 1; /* cannot tell: stay */
    }
    _snprintf(dir, sizeof dir, "%s\\WindowsApps\\", g_broker_root);
    dl = strlen(dir);
    pe.dwSize = sizeof pe;
    if (Process32First(s, &pe)) {
        do {
            HANDLE p;
            char img[MAX_PATH];
            DWORD il = MAX_PATH;
            if (pe.th32ProcessID == GetCurrentProcessId() ||
                !(p = OpenProcess(0x1000 /* PROCESS_QUERY_LIMITED_INFORMATION */, FALSE, pe.th32ProcessID))) {
                continue;
            }
            if (qfp(p, 0, img, &il) && !_strnicmp(img, dir, dl)) {
                n++;
            }
            CloseHandle(p);
        } while (!n && Process32Next(s, &pe));
    }
    CloseHandle(s);
    return n;
}
static DWORD WINAPI broker_idle_thread(LPVOID x)
{
    DWORD idle = 0;
    (void)x;
    for (;;) {
        Sleep(10000);
        if (broker_apps_running()) {
            idle = 0;
            continue;
        }
        if ((idle += 10) < 60) {
            continue;
        }
        {
            char ev[80];
            HANDLE e;
            wxr_broker_stop_event(g_broker_root, ev, sizeof ev);
            e = OpenEventA(EVENT_MODIFY_STATE, FALSE, ev);
            L("no WXR app running for %lu s: broker exits", (unsigned long)idle);
            if (e) {
                SetEvent(e);
                CloseHandle(e);
            }
            return 0;
        }
    }
}
static void broker_start(const char *root)
{
    lstrcpynA(g_broker_root, root, MAX_PATH);
    InitializeCriticalSection(&g_act_cs);
    CloseHandle(CreateThread(NULL, 0, broker_thread, NULL, 0, NULL));
    if (!GetEnvironmentVariableA("WXR_BROKER_STAY", NULL, 0)) {
        CloseHandle(CreateThread(NULL, 0, broker_idle_thread, NULL, 0, NULL));
    }
}
