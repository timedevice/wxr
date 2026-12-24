/* wxract.inc - activations in the broker (included by wxrbroker.inc). What Windows 10's activation service does
   between the shell and an app:
   - an activation record holds what the activation carries (ActivationKind, verb, launch arguments, items) in UTF-16,
     so any characters and any number of items get through. The app is started with WXR_ACTIVATION=<id> in its
     environment; its layer fetches the record once ("getact\t<id>", wxrshell.inc act_fetch).
   - a UWP app (CoreApplication, has a -ServerName) runs once: unless its manifest says SupportsMultipleInstances,
     a new activation goes to the running process (its layer listens on \\.\pipe\wxr.app.<pid>), which raises
     OnFileActivated / OnLaunched there.
   - a desktop app (Windows.FullTrustApplication) gets each file in its own process with the path on its command
     line, as Explorer starts a "%1" command for a multiple selection (at most 15).
   Kinds as ActivationKind: 0 Launch, 3 File, 4 Protocol; and WXR's 100: the caller's own args object marshaled (its
   OBJREF in hex as the item, the contract as the verb), for the shell's modal launch (layer\wxrmodal.inc). */
typedef struct WxAct {
    struct WxAct *next;
    DWORD id, made;
    int kind, n;
    WCHAR *verb, *args, **items;
} WxAct;
typedef struct WxRun {
    struct WxRun *next;
    WCHAR aumid[400];
    DWORD pid;
    HANDLE process;
} WxRun;
static CRITICAL_SECTION g_act_cs;
static WxAct *g_acts;
static WxRun *g_runs;
static DWORD g_act_seq;

static WCHAR *act_dup(const WCHAR *s)
{
    return _wcsdup(s ? s : L"");
}
static void act_free(WxAct *a)
{
    while (a->n > 0) {
        free(a->items[--a->n]);
    }
    free(a->items);
    free(a->verb);
    free(a->args);
    free(a);
}
/* a new record (records nobody fetched within 10 minutes are dropped) */
static WxAct *act_new(int kind, const WCHAR *verb, const WCHAR *args, int n, const WCHAR *const *items)
{
    WxAct *a = (WxAct *)calloc(1, sizeof *a), **pp;
    int k;
    DWORD now = GetTickCount();
    for (pp = &g_acts; *pp;) {
        if (now - (*pp)->made > 600000) {
            WxAct *old = *pp;
            *pp = old->next;
            act_free(old);
        } else {
            pp = &(*pp)->next;
        }
    }
    if (!a) {
        return NULL;
    }
    a->id = ++g_act_seq;
    a->made = now;
    a->kind = kind;
    a->verb = act_dup(verb);
    a->args = act_dup(args);
    if (n > 0 && (a->items = (WCHAR **)calloc(n, sizeof *a->items))) {
        for (k = 0; k < n; k++) {
            if ((a->items[a->n] = act_dup(items[k]))) {
                a->n++;
            }
        }
    }
    a->next = g_acts;
    g_acts = a;
    return a;
}
static WxAct *act_take(DWORD id)
{
    WxAct **pp;
    for (pp = &g_acts; *pp; pp = &(*pp)->next) {
        if ((*pp)->id == id) {
            WxAct *a = *pp;
            *pp = a->next;
            return a;
        }
    }
    return NULL;
}
/* "getact\t<id>" -> "ok\t<kind>\t<verb>\t<args>[\t<item>]..." in UTF-8 */
static void act_reply(DWORD id, char *reply, int cap)
{
    WxAct *a;
    int o, k;
    EnterCriticalSection(&g_act_cs);
    a = act_take(id);
    LeaveCriticalSection(&g_act_cs);
    if (!a) {
        _snprintf(reply, cap, "error no activation %lu", (unsigned long)id);
        return;
    }
    o = _snprintf(reply, cap, "ok\t%d\t", a->kind);
    o += WideCharToMultiByte(CP_UTF8, 0, a->verb, -1, reply + o, cap - o - 2, NULL, NULL) - 1;
    reply[o++] = '\t';
    o += WideCharToMultiByte(CP_UTF8, 0, a->args, -1, reply + o, cap - o - 2, NULL, NULL) - 1;
    for (k = 0; k < a->n && o < cap - 8; k++) {
        int w;
        reply[o++] = '\t';
        w = WideCharToMultiByte(CP_UTF8, 0, a->items[k], -1, reply + o, cap - o - 2, NULL, NULL);
        if (w <= 0) {
            break;
        }
        o += w - 1;
    }
    reply[o] = 0;
    L("activation %lu handed to its app (kind %d, %d item(s))", (unsigned long)id, a->kind, a->n);
    act_free(a);
}

/* a running process the broker started for this AUMID (dead ones are dropped) */
static WxRun *run_find(const WCHAR *aumid)
{
    WxRun **pp;
    for (pp = &g_runs; *pp;) {
        if (WaitForSingleObject((*pp)->process, 0) != WAIT_TIMEOUT) {
            WxRun *dead = *pp;
            *pp = dead->next;
            CloseHandle(dead->process);
            free(dead);
            continue;
        }
        if (!lstrcmpiW((*pp)->aumid, aumid)) {
            return *pp;
        }
        pp = &(*pp)->next;
    }
    return NULL;
}
static void run_add(const WCHAR *aumid, DWORD pid, HANDLE process)
{
    WxRun *r = (WxRun *)calloc(1, sizeof *r);
    if (!r || !DuplicateHandle(GetCurrentProcess(), process, GetCurrentProcess(), &r->process, SYNCHRONIZE, FALSE, 0)) {
        free(r);
        return;
    }
    lstrcpynW(r->aumid, aumid, 400);
    r->pid = pid;
    r->next = g_runs;
    g_runs = r;
}
/* <Application Id="appid" ... SupportsMultipleInstances="true"> in the package's manifest (the package folder holds
   the exe, perhaps in a subfolder) */
static int act_multi_instance(const char *exe, const char *appid)
{
    char dir[MAX_PATH], man[MAX_PATH], *s, *mx = NULL, *ap;
    int up, multi = 0;
    HANDLE f;
    lstrcpynA(dir, exe, MAX_PATH);
    for (up = 0; up < 4 && (s = strrchr(dir, '\\')); up++) {
        *s = 0;
        _snprintf(man, MAX_PATH, "%s\\AppxManifest.xml", dir);
        if (GetFileAttributesA(man) != INVALID_FILE_ATTRIBUTES) {
            break;
        }
        man[0] = 0;
    }
    if (!man[0] ||
        (f = CreateFileA(man, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL)) == INVALID_HANDLE_VALUE) {
        return 0;
    }
    {
        DWORD sz = GetFileSize(f, NULL), rd = 0;
        if (sz < 16 * 1048576 && (mx = (char *)malloc(sz + 1)) && ReadFile(f, mx, sz, &rd, NULL)) {
            mx[rd] = 0;
        }
    }
    CloseHandle(f);
    for (ap = mx; ap && (ap = strstr(ap, "<Application ")); ap += 12) {
        char want[140], *gt = strchr(ap, '>');
        _snprintf(want, sizeof want, "Id=\"%s\"", appid);
        if (gt && strstr(ap, want) && strstr(ap, want) < gt) {
            char *m = strstr(ap, "SupportsMultipleInstances=\"true\"");
            multi = m && m < gt;
            break;
        }
    }
    free(mx);
    return multi;
}
/* hands record id to the running app; 1 = it took it */
static int act_redirect(DWORD pid, DWORD id)
{
    char pn[64], req[40], rep[16];
    DWORD n = 0;
    int tries;
    _snprintf(pn, sizeof pn, "\\\\.\\pipe\\wxr.app.%lu", (unsigned long)pid);
    _snprintf(req, sizeof req, "activate\t%lu", (unsigned long)id);
    /* an app that is still starting opens its pipe after its first activation: wait for it a while, as Windows 10
       queues an activation for an app that is starting */
    for (tries = 0; !CallNamedPipeA(pn, req, (DWORD)strlen(req), rep, sizeof rep - 1, &n, 3000); tries++) {
        HANDLE h;
        if (GetLastError() != ERROR_FILE_NOT_FOUND || tries >= 60 || !(h = OpenProcess(SYNCHRONIZE, FALSE, pid))) {
            return 0;
        }
        if (WaitForSingleObject(h, 250) != WAIT_TIMEOUT) {
            CloseHandle(h);
            return 0; /* it ended */
        }
        CloseHandle(h);
    }
    rep[n] = 0;
    return !strncmp(rep, "ok", 2);
}
/* the manifest of an installed system package (its identity for a process started in its name: WXR_PACKAGE_MANIFEST) */
static int act_system_manifest(const WCHAR *name, const WCHAR *pub, WCHAR *man)
{
    WCHAR wroot[MAX_PATH];
    MultiByteToWideChar(CP_UTF8, 0, g_broker_root, -1, wroot, MAX_PATH);
    _snwprintf(man, MAX_PATH, L"%ls\\Windows\\SystemApps\\%ls_%ls\\AppxManifest.xml", wroot, name, pub);
    return GetFileAttributesW(man) != INVALID_FILE_ATTRIBUTES;
}/* starts exe with record a (WXR_ACTIVATION=<id> for the child only: the broker's activations are serialized by
   g_act_cs) */
static DWORD act_start(const WCHAR *aumid, const char *exe, const WCHAR *cmdargs, WxAct *a, int uwp, char *err,
                       int ecap)
{
    PROCESS_INFORMATION pi;
    WCHAR v[16];
    DWORD pid;
    char au8[400];
    _snwprintf(v, 16, L"%lu", (unsigned long)a->id);
    WCHAR man[MAX_PATH];
    int sysapp = strstr(exe, "wxrmsaui.exe") && act_system_manifest(L"Microsoft.Windows.CloudExperienceHost", L"cw5n1h2txyewy", man);
    SetEnvironmentVariableW(L"WXR_ACTIVATION", v);
    if (sysapp) {
        SetEnvironmentVariableW(L"WXR_PACKAGE_MANIFEST", man); /* the sign-in window runs under CloudExperienceHost's identity */
    }
    pid = wxr_start_exe_w(g_broker_root, exe, cmdargs, 0, &pi, err, ecap);
    if (sysapp) {
        SetEnvironmentVariableW(L"WXR_PACKAGE_MANIFEST", NULL);
    }
    SetEnvironmentVariableW(L"WXR_ACTIVATION", NULL);
    if (!pid) {
        return 0;
    }
    CloseHandle(pi.hThread);
    if (uwp) {
        run_add(aumid, pid, pi.hProcess);
    }
    /* a UWP app: its frame and splash screen at once, as Win10's shell shows them */
    WideCharToMultiByte(CP_UTF8, 0, aumid, -1, au8, sizeof au8, NULL, NULL);
    if (!(uwp && broker_early_frame(au8, pid, pi.hProcess))) {
        CloseHandle(pi.hProcess);
    }
    AllowSetForegroundWindow(pid);
    return pid;
}
/* a desktop app's command line for a URI: its uap3:Protocol Parameters with %1 = the URI (wxr sync records them in
   ProgramData\Shell\Assoc\<aumid>.ini [protocolparams]); without them the quoted URI, as Windows 10 does. malloc'd. */
static WCHAR *act_protocol_cmd(const WCHAR *aumid, const WCHAR *uri)
{
    WCHAR ini[MAX_PATH], wroot[MAX_PATH], fn[400], scheme[100], par[600], *cmd, *s;
    const WCHAR *p;
    size_t cl;
    int i, o = 0;
    for (i = 0; uri[i] && uri[i] != L':' && i < 99; i++) {
        scheme[i] = uri[i];
    }
    scheme[i] = 0;
    lstrcpynW(fn, aumid, 400);
    for (s = fn; *s; s++) {
        if (wcschr(L"\\/:*?\"<>|", *s)) {
            *s = L'_';
        }
    }
    MultiByteToWideChar(CP_ACP, 0, g_broker_root, -1, wroot, MAX_PATH);
    _snwprintf(ini, MAX_PATH, L"%ls\\ProgramData\\Shell\\Assoc\\%ls.ini", wroot, fn);
    ini[MAX_PATH - 1] = 0;
    if (uri[i] != L':' || !GetPrivateProfileStringW(L"protocolparams", scheme, L"", par, 600, ini)) {
        lstrcpyW(par, L"\"%1\"");
    }
    cl = lstrlenW(par) + 1;
    for (p = par; (p = wcsstr(p, L"%1")); p += 2) {
        cl += lstrlenW(uri);
    }
    if (!(cmd = (WCHAR *)malloc(cl * sizeof(WCHAR)))) {
        return NULL;
    }
    for (p = par; *p;) {
        if (p[0] == L'%' && p[1] == L'1') {
            lstrcpyW(cmd + o, uri);
            o += lstrlenW(uri);
            p += 2;
        } else {
            cmd[o++] = *p++;
        }
    }
    cmd[o] = 0;
    return cmd;
}
/* Photos Legacy opens a file that reaches it while running in a second view (CoreApplication.CreateNewViewFromMainView),
   and a WXR process has one view: its window. Each file gets a process of its own instead, which looks the same. */
static int act_new_window_per_file(const WCHAR *aumid, int kind)
{
    return kind == 3 /* File */ && !lstrcmpiW(aumid, L"Microsoft.PhotosLegacy_8wekyb3d8bbwe!App");
}
/* one activation: start the app or hand it to the running one. reply "ok <pid>" or "error <message>" */
static void broker_activate_w(const WCHAR *aumid, int kind, const WCHAR *verb, const WCHAR *args, int n,
                              const WCHAR *const *items, char *reply, int cap)
{
    char au[400], exe[MAX_PATH], server[200], err[600] = "out of memory";
    WCHAR ws[260], *cmd;
    WxAct *a;
    WxRun *run;
    DWORD pid = 0;
    int uwp, k;
    WideCharToMultiByte(CP_ACP, 0, aumid, -1, au, sizeof au, NULL, NULL);
    EnterCriticalSection(&g_act_cs);
    if (!wxr_resolve_aumid(g_broker_root, au, exe, server, err, sizeof err)) {
        L("activate %s: %s", au, err);
        _snprintf(reply, cap, "error %s", err);
        goto out;
    }
    uwp = server[0] != 0;
    MultiByteToWideChar(CP_ACP, 0, server, -1, ws, 260);
    if (uwp) {
        /* a running single-instance app gets the activation */
        if ((run = run_find(aumid)) && !act_multi_instance(exe, strchr(au, '!') + 1) &&
            !act_new_window_per_file(aumid, kind)) {
            a = act_new(kind, verb, args, n, items);
            if (a && act_redirect(run->pid, a->id)) {
                AllowSetForegroundWindow(run->pid);
                L("activate %s (kind %d, %d item(s)) -> running pid %lu", au, kind, n, (unsigned long)run->pid);
                _snprintf(reply, cap, "ok %lu", (unsigned long)run->pid);
                goto out;
            }
            L("activate %s: pid %lu did not take it, starting another process", au, (unsigned long)run->pid);
            if (a) {
                act_free(act_take(a->id));
            }
        }
        /* everything goes through the record: the command line is the -ServerName alone, as on Windows 10 */
        a = act_new(kind, verb, args, n, items);
        pid = a ? act_start(aumid, exe, ws, a, 1, err, sizeof err) : 0;
        if (!pid && a) {
            act_free(act_take(a->id));
        }
    } else {
        /* a desktop app: each file in its own process, its path on the command line; launch arguments as given */
        int count = kind == 3 && n > 0 ? (n < 15 ? n : 15) : 1;
        for (k = 0; k < count; k++) {
            const WCHAR *one = kind == 3 && n > 0 ? items[k] : NULL;
            size_t cl = (one ? lstrlenW(one) : 0) + (args ? lstrlenW(args) : 0) +
                        (kind == 4 && n ? lstrlenW(items[0]) : 0) + 8;
            DWORD p1;
            if (!(cmd = (WCHAR *)malloc(cl * sizeof(WCHAR)))) {
                break;
            }
            if (one) {
                _snwprintf(cmd, cl, L"\"%ls\"", one);
            } else if (kind == 4 && n) {
                free(cmd);
                if (!(cmd = act_protocol_cmd(aumid, items[0]))) {
                    break;
                }
                cl = lstrlenW(cmd) + 1;
            } else {
                _snwprintf(cmd, cl, L"%ls", args ? args : L"");
            }
            cmd[cl - 1] = 0;
            a = act_new(kind, verb, args, one ? 1 : n, one ? &one : items);
            p1 = a ? act_start(aumid, exe, cmd, a, 0, err, sizeof err) : 0;
            if (!p1 && a) {
                act_free(act_take(a->id));
            }
            free(cmd);
            if (!p1) {
                break;
            }
            if (!pid) {
                pid = p1;
            }
        }
    }
    if (!pid) {
        L("activate %s: %s", au, err);
        _snprintf(reply, cap, "error %s", err);
        goto out;
    }
    L("activate %s (kind %d, %d item(s)) -> %s (pid %lu)", au, kind, n, exe, (unsigned long)pid);
    _snprintf(reply, cap, "ok %lu", (unsigned long)pid);
out:
    LeaveCriticalSection(&g_act_cs);
}

/* A WinRT background task of an installed package, run the way the OnDemandBrokerClient stand-in (src\msa\ondemand) is asked
   to: wxrbgtask.exe in the layer, started under the package's identity (WXR_PACKAGE_MANIFEST). Exported so the stand-in
   DLL, loaded into this process by TokenBroker, finds it. pkgfull = the package full name; returns the process id or 0. */
__declspec(dllexport) DWORD WINAPI WxrBrokerStartTask(const WCHAR *pkgfull, const WCHAR *args)
{
    WCHAR man[MAX_PATH], name[200], pub[40], *u, wroot[MAX_PATH];
    char exe[MAX_PATH], err[200] = "";
    PROCESS_INFORMATION pi;
    DWORD pid;
    MultiByteToWideChar(CP_UTF8, 0, g_broker_root, -1, wroot, MAX_PATH);
    lstrcpynW(name, pkgfull, 200);
    if ((u = wcschr(name, L'_'))) {
        *u = 0;
    }
    u = wcsrchr(pkgfull, L'_');
    lstrcpynW(pub, u ? u + 1 : L"", 40);
    _snwprintf(man, MAX_PATH, L"%ls\\Windows\\SystemApps\\%ls_%ls\\AppxManifest.xml", wroot, name, pub);
    if (GetFileAttributesW(man) == INVALID_FILE_ATTRIBUTES) {
        WIN32_FIND_DATAW fd;
        WCHAR pat[MAX_PATH];
        HANDLE h;
        man[0] = 0;
        _snwprintf(pat, MAX_PATH, L"%ls\\WindowsApps\\%ls_*_%ls", wroot, name, pub);
        h = FindFirstFileW(pat, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            _snwprintf(man, MAX_PATH, L"%ls\\WindowsApps\\%ls\\AppxManifest.xml", wroot, fd.cFileName);
            FindClose(h);
        }
    }
    if (!man[0]) {
        L("background task: package %ls is not installed", pkgfull);
        return 0;
    }
    _snprintf(exe, MAX_PATH, "%s\\Layer\\wxrbgtask.exe", g_broker_root);
    EnterCriticalSection(&g_act_cs);
    SetEnvironmentVariableW(L"WXR_PACKAGE_MANIFEST", man);
    pid = wxr_start_exe_w(g_broker_root, exe, args, 0, &pi, err, sizeof err);
    SetEnvironmentVariableW(L"WXR_PACKAGE_MANIFEST", NULL);
    LeaveCriticalSection(&g_act_cs);
    if (pid) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    L("background task %ls (%ls): pid %lu %s", pkgfull, args, (unsigned long)pid, err);
    return pid;
}
