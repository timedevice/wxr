/* wxrldr.inc - the WXR loader: runs Microsoft's unmodified Windows 10 files from a WXR root (WXR_LOADER=1, set by
   the launcher). The launcher starts the app suspended with wxrsys.dll as the exe's only import, so wxr_start runs
   first. It hooks NtMapViewOfSection: every image mapped from <root>\Windows, <root>\WindowsApps or
   <root>\Layer\override (a "WXR module") gets its imports emptied and its entry point redirected to wxr_entry, which
   binds the imports and then calls the real entry. A DLL name binds to the file in the package graph, Layer\override
   or the image's System32 when there is one, else to the host's DLL. A function goes to wxrsys when it is on the
   forced list, else to the module's export, wxrsys, the classic Win7 DLLs, or a logging thunk (WxrUnimpl). Ordinal
   imports are named from Layer\ordmap\<dll>.txt. WXR_LDRLOG=1 logs every binding. */

typedef struct {
    USHORT Length, MaximumLength;
    WCHAR *Buffer;
} WXRUS_;
typedef struct WXRLDRE_ {
    LIST_ENTRY InLoad, InMem, InInit;
    void *DllBase, *EntryPoint;
    ULONG SizeOfImage;
    WXRUS_ FullDllName, BaseDllName;
} WXRLDRE_;
typedef struct {
    BYTE *base;
    DWORD size, entry, imp, impsz;
    int done, ntls;
    DWORD tls[8];
    WCHAR path[MAX_PATH];
} WxrMod_;
typedef struct {
    char name[96];
    HMODULE m;
    int wxr, tried, imported;
} WxrDll_;
typedef LONG(NTAPI *PFN_NtMapView_)(HANDLE, HANDLE, PVOID *, ULONG_PTR, SIZE_T, PLARGE_INTEGER, PSIZE_T, DWORD, ULONG,
                                    ULONG);
typedef LONG(NTAPI *PFN_NtQVM_)(HANDLE, PVOID, int, PVOID, SIZE_T, PSIZE_T);

static int g_wxr_on, g_wxr_log;
static WCHAR g_wxr_root[MAX_PATH], g_wxr_rootnt[MAX_PATH], g_wxr_img[MAX_PATH], g_wxr_ovr[MAX_PATH],
        g_wxr_layer[MAX_PATH], g_wxr_sys7[MAX_PATH];
static CRITICAL_SECTION g_wxr_cs;
static WxrMod_ g_wm[1024];
static int g_nwm;
static WxrDll_ g_wd[1024];
static int g_nwd;
static PFN_NtMapView_ g_map_orig;
static PFN_NtQVM_ g_qvm;
static HMODULE(WINAPI *r_LoadLibraryExW)(LPCWSTR, HANDLE, DWORD);
static HMODULE(WINAPI *r_LoadLibraryA)(LPCSTR);
static HMODULE g_wxr_self;
/* stub chunks (64 KB) near module bases */
static BYTE *g_near[64];
static DWORD g_near_used[64];
static int g_nnear;
/* logging thunks */
static BYTE *g_thk;
static DWORD g_thk_used;
static volatile LONG g_wxr_nthunk, g_wxr_nbind;

/* the forced list: wxrsys's version wins over the host's for WXR modules */
static const char *const g_wxr_forced[] = {
        /* theme animations (wxrtheme.inc) */
        "OpenThemeData", "CloseThemeData", "GetThemeAnimationProperty", "GetThemeAnimationTransform",
        "GetThemeTimingFunction",
        "InternetSetOptionW", "HttpAddRequestHeadersA", "HttpAddRequestHeadersW", "CoCreateFreeThreadedMarshaler",
        "GetRestrictedErrorInfo", "AppPolicyGetWindowingModel", "PSLookupPropertyHandlerCLSIDAndPath",
        "PSLookupPropertyHandlerCLSID", "RoGetActivationFactory", "RoActivateInstance", "CreateUri",
        "PrivateCoInternetCombineIUri", "UpdateScalingInfoCache", "RegisterWindowMonitorChangeListener",
        "RegisterCurrentWindowChangeListener", "GetCurrentWindow", "UnregisterWindowMonitorChangeListener",
        "UnregisterCurrentWindowChangeListener", "GetDpiForMonitorInternal", "GetScaleFactorForWindow",
        "GetSystemScaleFactorForWindow", "GetOverrideScaleFactorForWindow", "RelativeRectFromPhysicalRectWithScales",
        "PhysicalRectFromRelativeRectWithScales", "GetScaleFactorForDevice", "RegisterServiceCtrlHandlerExW",
        "SetServiceStatus", "StartServiceW", "OpenSCManagerW", "OpenServiceW", "CloseServiceHandle",
        "QueryServiceStatus", "RaiseFailFastException", "NtAlpcCreatePort", "NtAlpcConnectPort", "CreateDXGIFactory1",
        "CreateDXGIFactory2", "PowerSettingRegisterNotification", "PowerSettingUnregisterNotification",
        "CreateWindowExW", "LoadLibraryW", "DwmSetWindowAttribute", "SetWindowCompositionAttribute",
        "SetLayeredWindowAttributes", "WaitForMultipleObjectsEx", "OpenProcess", "CoCreateInstance",
        "CoCreateInstanceFromApp", "CoGetClassObject", "RoRegisterActivationFactories", "RoRevokeActivationFactories",
        "RoGetAgileReference", "CreateFileW", "GetFileInformationByHandleEx", "SetThreadDescription",
        "GetThreadDescription", "RtlSubscribeWnfStateChangeNotification", "RtlUnsubscribeWnfStateChangeNotification",
        "RtlUnsubscribeWnfNotificationWaitForCompletion", "NtUpdateWnfStateData", "RtlPublishWnfStateData", "RtlGetDeviceFamilyInfoEnum",
        "ApiSetQueryApiSetPresence", "ApiSetQueryApiSetPresenceEx", "GetProcessMitigationPolicy",
        "SetProcessMitigationPolicy", "SetProcessValidCallTargets", "CoMarshalInterface", "CoUnmarshalInterface",
        "CoGetMarshalSizeMax", "CoGetInterfaceAndReleaseStream", "CoMarshalInterThreadInterfaceInStream",
        "CoGetStandardMarshal", "CoGetStdMarshalEx", "SHManagedCreateStreamOnFile", "GetProcAddress", "LoadLibraryExW",
        "GetModuleHandleW", "NtQueryInformationToken", "GetTokenInformation", "D3D11CreateDevice",
        "D3DKMTOpenAdapterFromLuid", "D3DKMTQueryAdapterInfo", "RegGetValueW", "CreateWindowExW", "CreateFileMappingW",
        "OpenFileMappingW", "RegOpenKeyExW", "RegOpenKeyW", "RegCreateKeyExW", "RpcBindingSetAuthInfoExW", "WTSQueryUserToken", "PrivilegeCheck", "LoadUserProfileW", "UnloadUserProfile", "WindowsPreallocateStringBuffer", "WindowsPromoteStringBuffer",
        "WindowsDeleteStringBuffer", "EnumSystemGeoID", "GetLocaleInfoEx", "RoReportUnhandledError",
        "RoGetMatchingRestrictedErrorInfo", "RtlQueryWnfStateData", "GetPointerInfo", "GetPointerType",
        "GetPointerCursorId", "GetPointerFrameInfo", "GetPointerInfoHistory", "GetPointerFrameInfoHistory",
        "SkipPointerFrameMessages", "EnableMouseInPointer", "IsMouseInPointerEnabled", "WindowsConcatString",
        "WindowsDuplicateString", "WindowsIsStringEmpty", "CoIncrementMTAUsage", "CoGetApartmentType", "DisableThreadLibraryCalls", "DisplayConfigGetDeviceInfo", "CoGetCallContext", "OpenProcessToken", "DuplicateTokenEx", "OutputDebugStringW", "IsDebuggerPresent", "OpenThreadToken", "ImpersonateLoggedOnUser", "SetThreadToken",
        "CreateProcessAsUserW", "CreateProcessW", "CM_Register_Notification", "CM_Unregister_Notification", "SHCoCreateInstance",
        "CoCreateInstanceEx", "CoWaitForMultipleHandles", "MFCreateAudioRenderer", "MFCreateAudioRendererActivate",
        "ActivateAudioInterfaceAsync", "SetThreadpoolTimer", "WaitForThreadpoolWorkCallbacks",
        "WaitForThreadpoolTimerCallbacks", "WaitForThreadpoolWaitCallbacks", "WaitForThreadpoolIoCallbacks",
        "CloseThreadpoolWork", "CloseThreadpoolTimer", "CloseThreadpoolWait", "CloseThreadpoolIo", "SetThreadpoolWait",
        "LoadStringW", "FindResourceW", "FindResourceExW", "LoadResource", "SizeofResource", "GetSystemDirectoryW",
        "GetSystemWindowsDirectoryW", "ConvertStringSecurityDescriptorToSecurityDescriptorW", "CreateWaitableTimerExW",
        "EnumDynamicTimeZoneInformation", "GetDynamicTimeZoneInformationEffectiveYears", "GetCalendarInfoEx",
        "EnumCalendarInfoExEx", "EnumTimeFormatsEx", "RoOriginateError", "RoOriginateErrorW",
        "RoOriginateLanguageException", "GetPointerDevice", "GetPointerDevices", "GetPointerDeviceRects",
        "GetPointerInputTransform", "QuirkIsEnabled", "IsWow64Process2", "GetCurrentPackageFullName",
        "GetCurrentPackageFamilyName", "GetCurrentPackagePath", "GetCurrentPackageId", "GetCurrentPackageInfo",
        "GetCurrentApplicationUserModelId", "GetPackageFullName", "GetPackageFamilyName", "GetPackageId",
        "GetApplicationUserModelId", "RtlQueryPackageClaims", "RtlQueryPackageIdentity",
        "GetCurrentPackageInfo2", "GetCurrentPackageInfo3",
        "GetPackagePathByFullName", "GetPackagePathByFullName2", "GetStagedPackagePathByFullName",
        "GetStagedPackagePathByFullName2", "PackageFamilyNameFromFullName", "PackageIdFromFullName", "GetPackagePath",
        "FindPackagesByPackageFamily", "GetPackagesByPackageFamily", "GetCurrentPackageContext",
        "GetCurrentPackageApplicationContext", "GetCurrentPackageResourcesContext",
        "GetCurrentPackageApplicationResourcesContext", "GetCurrentPackageGlobalizationContext",
        "AppXGetOSMaxVersionTested", "GetStringValueForManifestField", "GetProcessDpiAwarenessInternal",
        "SetProcessDpiAwarenessInternal", "GetWindowDpiAwarenessContext", "AreDpiAwarenessContextsEqual",
        "GetAwarenessFromDpiAwarenessContext", "LoadPackagedLibrary",
        /* delay loads of WXR modules bind through these rules */
        "ResolveDelayLoadedAPI", "ResolveDelayLoadsFromDll", "LoadLibraryExA",
        /* Windows 10's ntdll exports these C runtime functions, Windows 7's does not (ATL's CString::Format sizes its output
           with _vscprintf: the generated thunk's 0 made wlidsvc's user agent lose every formatted part) */
        "_vscprintf", "_wcslwr_s", "_wcsupr_s", "GetVersionExW", "BCryptOpenAlgorithmProvider",
        "BCryptCloseAlgorithmProvider", "BCryptGenerateSymmetricKey", "BCryptDestroyKey", "BCryptKeyDerivation",
"NgcEnumContainers", "MsaDevice_UseXTokenBasedSessionKey",
        "MsaDevice_UseXTokenBasedRequestSigning", "MsaDevice_GenerateEcsdaP256Signature", "MsaDevice_GetDeviceAuthXToken",
        "MsaDevice_IsDeviceProvisionedDuringAuthentication", "MsaDevice_OverrideTokenPersistence",
        "MsaDevice_IsRstrUnencryptedInServiceRequestReponseOverSSL", "MsaDevice_FreeDeviceAuthXToken", 0};
static int wxr_forced(const char *n)
{
    int i;
    for (i = 0; g_wxr_forced[i]; i++) {
        if (g_wxr_forced[i][0] == n[0] && !strcmp(g_wxr_forced[i], n)) {
            return 1;
        }
    }
    return 0;
}
/* Win10-only api sets whose host DLL is in the image (Win7 has no schema entry for them) */
static const char *const g_wxr_apisib[][2] = {
        {"ext-ms-win-rometadata-dispenser-l1-1-0.dll", "rometadata.dll"},
        /* the Microsoft account user/UI contracts: Windows 10's apiset schema hosts them in msauserext.dll (wlidsvc's
           MsaUser_GetDeviceTypeParameterValue, GetDeviceTelemetryInformation, FormatUserDisplayName...: logging thunks
           returned 0 with no output) */
        {"ext-ms-win-msa-user-l1-1-0.dll", "msauserext.dll"},
        {"ext-ms-win-msa-user-l1-1-1.dll", "msauserext.dll"},
        {"ext-ms-win-msa-ui-l1-1-0.dll", "msauserext.dll"},
        {"api-ms-win-shell-namespace-l1-1-0.dll", "windows.storage.dll"},
        /* CStorageItem_GetValidatedStorageItemObject: efswrt.dll takes a StorageFile apart with it */
        {"ext-ms-win-winrt-storage-l1-1-0.dll", "windows.storage.dll"},
        /* the resource-manager apiset forwards to MrmCoreR's export: a logging thunk turned resource references into
           empty strings */
        {"ext-ms-win-mrmcorer-resmanager-l1-1-0.dll", "mrmcorer.dll"},
        /* SearchFolder.dll imports the search set; with logging thunks every indexer query came back empty */
        {"api-ms-win-winrt-search-folder-l1-1-0.dll", "windows.storage.search.dll"},
        {"ext-ms-win-search-folder-l1-1-0.dll", "searchfolder.dll"},
        /* the UserManager service's client (UMgrQueryUserContext...): RPC to the service the broker hosts */
        {"ext-ms-win-session-usermgr-l1-1-0.dll", "usermgrcli.dll"},
        /* usermgr.dll lists the logged-on users with WTSEnumerateSessions/WTSQueryUserToken */
        {"ext-ms-win-session-wtsapi32-l1-1-0.dll", "wtsapi32.dll"},
        /* RoCreatePropertySetSerializer (vaultcli's account and token-request serializer): a logging thunk answered
           success with no serializer and the caller crashed */
        {"api-ms-win-core-winrt-propertysetprivate-l1-1-0.dll", "wintypes.dll"},
        {"api-ms-win-core-winrt-propertysetprivate-l1-1-1.dll", "wintypes.dll"},
        /* RoGetBufferMarshaler: an IBuffer passed to another process (VxKex's answers E_NOTIMPL) */
        {"api-ms-win-core-winrt-robuffer-l1-1-0.dll", "wintypes.dll"},
        /* the identity providers list (EnumerateIdentityProviders, GetDefaultIdentityProvider...: the Microsoft account extension of the token
           provider asks it which providers there are, and without one reports ERROR_NO_SUCH_USER): Windows 10's sechost.dll answers from its
           own cache of HKLM\SOFTWARE\Microsoft\IdentityStore. It is bound from an api set only: sechost.dll stays Win7's for every direct import */
        {"api-ms-win-security-lsalookup-l1-1-1.dll", "sechost.dll"}};
/* never bound to the image's copy: Win7's own core DLLs */
static const char *const g_wxr_never[] = {"kernelbase.dll", "kernel32.dll", "ntdll.dll",   "user32.dll",
                                          "gdi32.dll",      "advapi32.dll", "msvcrt.dll",  "ole32.dll",
                                          "oleaut32.dll",   "rpcrt4.dll",   "sechost.dll", "shell32.dll",
                                          "shlwapi.dll",    "comctl32.dll", "wxrsys.dll",  0};
static const char *const g_wxr_classic[] = {
        "user32.dll",   "gdi32.dll",   "kernel32.dll", "advapi32.dll", "shell32.dll",  "shlwapi.dll", "ole32.dll",
        "oleaut32.dll", "imm32.dll",   "uxtheme.dll",  "dwmapi.dll",   "comctl32.dll", "msctf.dll",   "rpcrt4.dll",
        "ws2_32.dll",   "version.dll", "winmm.dll",    "urlmon.dll",   "propsys.dll",  "ntdll.dll",   0};

static void wxr_lock(int on)
{
    if (on) {
        EnterCriticalSection(&g_wxr_cs);
    } else {
        LeaveCriticalSection(&g_wxr_cs);
    }
}

/* ---- small PE helpers (in-memory images) ---- */
static IMAGE_NT_HEADERS64 *wxr_nt(BYTE *b)
{
    IMAGE_DOS_HEADER *d = (IMAGE_DOS_HEADER *)b;
    if (!b || d->e_magic != IMAGE_DOS_SIGNATURE) {
        return NULL;
    }
    return (IMAGE_NT_HEADERS64 *)(b + d->e_lfanew);
}
static void wxr_lower(const char *s, char *o, int cap)
{
    int i;
    for (i = 0; s[i] && i < cap - 1; i++) {
        o[i] = (s[i] >= 'A' && s[i] <= 'Z') ? s[i] + 32 : s[i];
    }
    o[i] = 0;
}

/* RVA -> string read from a file on disk (import DLL names: VxKex may rewrite them in memory). The names sit together,
   so the file is read in 16 KB windows, not one seek and read per name. */
#define WXR_FILE_WIN 16384
typedef struct {
    HANDLE f;
    IMAGE_SECTION_HEADER sec[96];
    int ns;
    BYTE *win;
    LONGLONG woff;
    DWORD wlen;
} WxrFile_;
static int wxr_file_open(WxrFile_ *wf, const WCHAR *path)
{
    BYTE h[4096];
    DWORD n;
    IMAGE_NT_HEADERS64 *nt;
    wf->ns = 0;
    wf->win = NULL;
    wf->wlen = 0;
    wf->f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (wf->f == INVALID_HANDLE_VALUE) {
        return 0;
    }
    if (!ReadFile(wf->f, h, sizeof h, &n, NULL) || n < 512 || (nt = wxr_nt(h)) == NULL || (BYTE *)nt - h > 3000) {
        CloseHandle(wf->f);
        wf->f = INVALID_HANDLE_VALUE;
        return 0;
    }
    wf->ns = nt->FileHeader.NumberOfSections;
    if (wf->ns > 96) {
        wf->ns = 96;
    }
    if ((BYTE *)IMAGE_FIRST_SECTION(nt) + wf->ns * sizeof(IMAGE_SECTION_HEADER) > h + n) {
        CloseHandle(wf->f);
        wf->f = INVALID_HANDLE_VALUE;
        return 0;
    }
    memcpy(wf->sec, IMAGE_FIRST_SECTION(nt), wf->ns * sizeof(IMAGE_SECTION_HEADER));
    return 1;
}
static int wxr_file_str(WxrFile_ *wf, DWORD rva, char *out, int cap)
{
    int i;
    out[0] = 0;
    if (wf->f == INVALID_HANDLE_VALUE) {
        return 0;
    }
    for (i = 0; i < wf->ns; i++) {
        DWORD va = wf->sec[i].VirtualAddress, sz = wf->sec[i].SizeOfRawData;
        if (rva >= va && rva < va + sz) {
            LARGE_INTEGER o;
            DWORD n;
            o.QuadPart = wf->sec[i].PointerToRawData + (rva - va);
            if (!wf->win) {
                wf->win = (BYTE *)HeapAlloc(GetProcessHeap(), 0, WXR_FILE_WIN);
            }
            if (wf->win && (o.QuadPart < wf->woff || o.QuadPart + cap > wf->woff + wf->wlen)) {
                wf->wlen = 0;
                wf->woff = o.QuadPart;
                if (!SetFilePointerEx(wf->f, o, NULL, FILE_BEGIN) ||
                    !ReadFile(wf->f, wf->win, WXR_FILE_WIN, &wf->wlen, NULL)) {
                    wf->wlen = 0;
                    return 0;
                }
            }
            if (wf->win) {
                n = (DWORD)(wf->woff + wf->wlen - o.QuadPart);
                n = n < (DWORD)cap - 1 ? n : (DWORD)cap - 1;
                memcpy(out, wf->win + (o.QuadPart - wf->woff), n);
            } else if (!SetFilePointerEx(wf->f, o, NULL, FILE_BEGIN) || !ReadFile(wf->f, out, cap - 1, &n, NULL)) {
                return 0;
            }
            out[n] = 0;
            out[cap - 1] = 0;
            return out[0] != 0;
        }
    }
    return 0;
}
static void wxr_file_close(WxrFile_ *wf)
{
    if (wf->f != INVALID_HANDLE_VALUE) {
        CloseHandle(wf->f);
    }
    if (wf->win) {
        HeapFree(GetProcessHeap(), 0, wf->win);
    }
}

/* ---- ordinal maps (<root>\Layer\ordmap\<dll>.txt: "ordinal name") ---- */
/* read once per process: opening the map for every ordinal import (and failing to, for the DLLs without one) took
   about 25 ms of each launch */
typedef struct {
    char base[64];
    char *text;
} WxrOrdMap_;
static WxrOrdMap_ g_om[64];
static int g_nom;
static INIT_ONCE g_om_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK wxr_ordmap_load(PINIT_ONCE once, PVOID param, PVOID *ctx)
{
    WCHAR pat[MAX_PATH], p[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE f;
    (void)once;
    (void)param;
    (void)ctx;
    _snwprintf(pat, MAX_PATH, L"%ls\\ordmap\\*.txt", g_wxr_layer);
    f = FindFirstFileW(pat, &fd);
    if (f == INVALID_HANDLE_VALUE) {
        return TRUE;
    }
    do {
        HANDLE h;
        DWORD sz, n = 0;
        char *t;
        WCHAR *dot;
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || g_nom >= 64 || lstrlenW(fd.cFileName) >= 64) {
            continue;
        }
        _snwprintf(p, MAX_PATH, L"%ls\\ordmap\\%ls", g_wxr_layer, fd.cFileName);
        h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            continue;
        }
        sz = GetFileSize(h, NULL);
        t = sz < (1u << 20) ? (char *)HeapAlloc(GetProcessHeap(), 0, sz + 1) : NULL;
        if (t && ReadFile(h, t, sz, &n, NULL)) {
            t[n] = 0;
            dot = wcsrchr(fd.cFileName, L'.');
            if (dot) {
                *dot = 0;
            }
            WideCharToMultiByte(CP_ACP, 0, fd.cFileName, -1, g_om[g_nom].base, 64, NULL, NULL);
            g_om[g_nom++].text = t;
        } else if (t) {
            HeapFree(GetProcessHeap(), 0, t);
        }
        CloseHandle(h);
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    return TRUE;
}
static int wxr_ordmap(const char *dll, int ord, char *out, int cap, int *have)
{
    char base[128], line[600], *dot;
    const char *t = NULL;
    int i;
    *have = 0;
    lstrcpynA(base, dll, 127);
    dot = strrchr(base, '.');
    if (dot) {
        *dot = 0;
    }
    InitOnceExecuteOnce(&g_om_once, wxr_ordmap_load, NULL, NULL);
    for (i = 0; i < g_nom; i++) {
        if (!_stricmp(g_om[i].base, base)) {
            t = g_om[i].text;
            break;
        }
    }
    if (!t) {
        return 0;
    }
    *have = 1;
    while (*t) {
        const char *e = strchr(t, '\n');
        size_t l = e ? (size_t)(e - t) : strlen(t);
        int o;
        char nm[500];
        if (l >= sizeof line) {
            l = sizeof line - 1;
        }
        memcpy(line, t, l);
        line[l] = 0;
        t = e ? e + 1 : t + strlen(t);
        if (sscanf(line, "%d %499s", &o, nm) == 2 && o == ord) {
            if (nm[0] == '?' || nm[0] == '=') {
                return 0;
            }
            lstrcpynA(out, nm, cap);
            return 1;
        }
    }
    return 0;
}

/* ---- logging thunks for functions nobody implements ---- */
static FARPROC wxr_thunk(const char *dll, const char *name, int ord)
{
    BYTE *t;
    char *s;
    size_t l;
    FARPROC unimpl = GetProcAddress(g_wxr_self, "WxrUnimpl");
    char nm[200];
    if (name) {
        _snprintf(nm, sizeof nm - 1, "%s!%s", dll, name);
    } else {
        _snprintf(nm, sizeof nm - 1, "%s!#%d", dll, ord);
    }
    nm[sizeof nm - 1] = 0;
    l = strlen(nm) + 1;
    s = (char *)HeapAlloc(GetProcessHeap(), 0, l);
    if (!s) {
        return NULL;
    }
    memcpy(s, nm, l);
    wxr_lock(1);
    if (!g_thk || g_thk_used + 32 > 0x10000) {
        g_thk = (BYTE *)VirtualAlloc(NULL, 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
        g_thk_used = 0;
    }
    t = g_thk ? g_thk + g_thk_used : NULL;
    if (t) {
        g_thk_used += 32;
    }
    wxr_lock(0);
    if (!t) {
        return NULL;
    }
    t[0] = 0x49;
    t[1] = 0xBB;
    /* mov r11, name */
    *(void **)(t + 2) = s;
    t[10] = 0x48;
    t[11] = 0xB8;
    /* mov rax, WxrUnimpl */
    *(void **)(t + 12) = (void *)unimpl;
    t[20] = 0xFF;
    /* jmp rax */
    t[21] = 0xE0;
    InterlockedIncrement(&g_wxr_nthunk);
    slog("[ldr] THUNK %s (nobody implements it; returns 0)", nm);
    return (FARPROC)t;
}

/* ---- module lookup ---- */
static int wxr_file_exists(const WCHAR *p)
{
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
/* The DLLs of the folders an import is looked for in (the override folder, the package graph, the image), listed once
   per process: probing every folder for every import name took about 90 ms of each launch. A name keeps its first
   folder in that order. */
#define WXR_FF_BITS 11
typedef struct {
    WCHAR name[64];
    int dir; /* 0 override, 1..g_nent package graph, g_nent + 1 image */
} WxrFf_;
static WxrFf_ *g_ff;
static int *g_ffslot, g_nff, g_ffcap;
static INIT_ONCE g_ff_once = INIT_ONCE_STATIC_INIT;
static unsigned wxr_ff_hash(const WCHAR *n)
{
    unsigned h = 2166136261u;
    for (; *n; n++) {
        h = (h ^ (WCHAR)(*n >= 'A' && *n <= 'Z' ? *n + 32 : *n)) * 16777619u;
    }
    return h & ((1u << WXR_FF_BITS) - 1);
}
static int wxr_ff_find(const WCHAR *n)
{
    unsigned h = wxr_ff_hash(n);
    while (g_ffslot[h]) {
        if (!_wcsicmp(g_ff[g_ffslot[h] - 1].name, n)) {
            return g_ffslot[h] - 1;
        }
        h = (h + 1) & ((1u << WXR_FF_BITS) - 1);
    }
    return -1;
}
static void wxr_ff_list(const WCHAR *dir, int idx)
{
    WCHAR pat[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE f;
    _snwprintf(pat, MAX_PATH, L"%ls\\*.dll", dir);
    f = FindFirstFileExW(pat, FindExInfoBasic, &fd, FindExSearchNameMatch, NULL, 2 /* LARGE_FETCH */);
    if (f == INVALID_HANDLE_VALUE) {
        return;
    }
    do {
        unsigned h;
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || lstrlenW(fd.cFileName) >= 64 ||
            wxr_ff_find(fd.cFileName) >= 0) {
            continue;
        }
        if (g_nff == g_ffcap || g_nff >= (1 << WXR_FF_BITS) / 2) {
            WxrFf_ *n;
            if (g_nff >= (1 << WXR_FF_BITS) / 2) {
                break;
            }
            n = (WxrFf_ *)HeapAlloc(GetProcessHeap(), 0, (g_ffcap + 256) * sizeof *n);
            if (!n) {
                break;
            }
            if (g_ff) {
                memcpy(n, g_ff, g_nff * sizeof *n);
                HeapFree(GetProcessHeap(), 0, g_ff);
            }
            g_ff = n;
            g_ffcap += 256;
        }
        lstrcpyW(g_ff[g_nff].name, fd.cFileName);
        g_ff[g_nff].dir = idx;
        for (h = wxr_ff_hash(fd.cFileName); g_ffslot[h]; h = (h + 1) & ((1u << WXR_FF_BITS) - 1))
            ;
        g_ffslot[h] = ++g_nff;
    } while (FindNextFileW(f, &fd));
    FindClose(f);
}
static BOOL CALLBACK wxr_ff_build(PINIT_ONCE once, PVOID param, PVOID *ctx)
{
    int i;
    (void)once;
    (void)param;
    (void)ctx;
    g_ffslot = (int *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(int) << WXR_FF_BITS);
    if (!g_ffslot) {
        return TRUE;
    }
    pkg_load();
    wxr_ff_list(g_wxr_ovr, 0);
    for (i = 0; i < g_nent; i++) {
        if (g_ent[i].path[0]) {
            wxr_ff_list(g_ent[i].path, i + 1);
        }
    }
    wxr_ff_list(g_wxr_img, g_nent + 1);
    slog("[ldr] %d DLLs in the override folder, the package graph and the image", g_nff);
    return TRUE;
}
static int wxr_find_file(const char *name, WCHAR *out)
{
    WCHAR wn[128];
    const WCHAR *dir;
    int i, d;
    MultiByteToWideChar(CP_ACP, 0, name, -1, wn, 128);
    InitOnceExecuteOnce(&g_ff_once, wxr_ff_build, NULL, NULL);
    if (!g_ffslot || (i = wxr_ff_find(wn)) < 0) {
        return 0;
    }
    d = g_ff[i].dir;
    dir = !d ? g_wxr_ovr : d <= g_nent ? g_ent[d - 1].path : g_wxr_img;
    _snwprintf(out, MAX_PATH, L"%ls\\%ls", dir, wn);
    return 1;
}
/* A name for the host (Win7, or VxKex for the contracts it serves) is looked for in System32 and the API set map
   first. Only a DLL that is not a contract goes on to the full search path, which here is 20 or more folders: walked
   for each of the many contracts Win7 has no DLL for, it took about 100 ms of each launch. With WXR_LDRLOG the full
   search also runs for contracts, and a contract it finds is logged. */
static HMODULE wxr_host_load(const char *name)
{
    WCHAR wn[128];
    HMODULE m;
    int contract = !_strnicmp(name, "api-", 4) || !_strnicmp(name, "ext-", 4);
    MultiByteToWideChar(CP_ACP, 0, name, -1, wn, 128);
    m = r_LoadLibraryExW(wn, NULL, 0x800 /* LOAD_LIBRARY_SEARCH_SYSTEM32 */);
    if (m || (contract && !g_wxr_log)) {
        return m;
    }
    m = r_LoadLibraryA(name);
    if (m && contract) {
        slog("[ldr] %s: found only on the full search path", name);
    }
    return m;
}
/* the module an import name binds to (cached) */
static WxrDll_ *wxr_dll(const char *name0)
{
    char name[96], tgt[96];
    int i, k;
    WxrDll_ *d = NULL;
    WCHAR path[MAX_PATH];
    HMODULE m = NULL;
    int wxr = 0;
    wxr_lower(name0, name, sizeof name);
    {
        size_t l = strlen(name);
        if (l < 4 || strcmp(name + l - 4, ".dll")) {
            lstrcatA(name, ".dll");
        }
    }
    wxr_lock(1);
    for (i = 0; i < g_nwd; i++) {
        if (!strcmp(g_wd[i].name, name)) {
            d = &g_wd[i];
            break;
        }
    }
    if (!d && g_nwd < 1024) {
        d = &g_wd[g_nwd++];
        memset(d, 0, sizeof *d);
        lstrcpynA(d->name, name, sizeof d->name);
    }
    wxr_lock(0);
    if (!d) {
        return NULL;
    }
    d->imported = 1;
    if (d->tried) {
        return d;
    }
    lstrcpyA(tgt, name);
    for (k = 0; k < (int)(sizeof g_wxr_apisib / sizeof g_wxr_apisib[0]); k++) {
        if (!strcmp(g_wxr_apisib[k][0], name)) {
            lstrcpyA(tgt, g_wxr_apisib[k][1]);
        }
    }
    for (k = 0; g_wxr_never[k]; k++) {
        if (!strcmp(g_wxr_never[k], tgt)) {
            break;
        }
    }
    /* (an api set's image host is taken whatever it is called) */
    if ((!g_wxr_never[k] || strcmp(tgt, name)) && wxr_find_file(tgt, path)) {
        m = r_LoadLibraryExW(path, NULL, 0);
        wxr = 1;
        if (!m) {
            slog("[ldr] LoadLibrary %ls FAILED %lu", path, GetLastError());
        }
    } else {
        /* a mapped set whose host is Win7's own DLL (wtsapi32.dll): load that */
        m = wxr_host_load(tgt);
    }
    /* pinned as Windows pins static imports: WinUI 3's Windowing frees Windowing.Core after GetModuleHandleW, which
       unloaded it under live objects */
    if (m) {
        HMODULE pinned;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)m, &pinned);
    }
    d->m = m;
    d->wxr = wxr && m;
    d->tried = 1;
    if (g_wxr_log || !m) {
        slog("[ldr] %s -> %s %p", name, !m ? "NOT LOADABLE" : wxr ? "WXR" : "host", (void *)m);
    }
    return d;
}

static FARPROC wxr_proc(WxrDll_ *d, const char *name, int ord, int depth);
/* an export of a WXR module, forwarders bound through our rules */
static FARPROC wxr_export(HMODULE m, const char *name, int ord, int depth)
{
    BYTE *b = (BYTE *)m;
    IMAGE_NT_HEADERS64 *nt = wxr_nt(b);
    IMAGE_DATA_DIRECTORY dd;
    IMAGE_EXPORT_DIRECTORY *e;
    DWORD *fn, *nm, rva = 0;
    WORD *no;
    if (!nt) {
        return NULL;
    }
    dd = nt->OptionalHeader.DataDirectory[0];
    if (!dd.VirtualAddress) {
        return NULL;
    }
    e = (IMAGE_EXPORT_DIRECTORY *)(b + dd.VirtualAddress);
    fn = (DWORD *)(b + e->AddressOfFunctions);
    nm = (DWORD *)(b + e->AddressOfNames);
    no = (WORD *)(b + e->AddressOfNameOrdinals);
    if (!name) {
        if (ord < (int)e->Base || ord >= (int)(e->Base + e->NumberOfFunctions)) {
            return NULL;
        }
        rva = fn[ord - e->Base];
    } else {
        int lo = 0, hi = (int)e->NumberOfNames - 1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2, c = strcmp((const char *)(b + nm[mid]), name);
            if (!c) {
                rva = fn[no[mid]];
                break;
            }
            if (c < 0) {
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        }
    }
    if (!rva) {
        return NULL;
    }
    /* forwarder "Module.Function" / "Module.#ord" */
    if (rva >= dd.VirtualAddress && rva < dd.VirtualAddress + dd.Size) {
        const char *s = (const char *)(b + rva), *dot = strrchr(s, '.');
        char mod[96];
        WxrDll_ *t;
        if (!dot || dot - s > 90 || depth > 8) {
            return NULL;
        }
        memcpy(mod, s, dot - s);
        mod[dot - s] = 0;
        lstrcatA(mod, ".dll");
        if (!(t = wxr_dll(mod))) {
            return NULL;
        }
        return dot[1] == '#' ? wxr_proc(t, NULL, atoi(dot + 2), depth + 1) : wxr_proc(t, dot + 1, 0, depth + 1);
    }
    return (FARPROC)(b + rva);
}

/* one function of an imported DLL: see the binding rules at the top */
static FARPROC wxr_proc(WxrDll_ *d, const char *name, int ord, int depth)
{
    char mn[160];
    int have = 0, mapped = 0;
    FARPROC p = NULL;
    int k;
    /* the image's own DLL: its ordinals are right - unless the ordinal's name is on the forced list */
    if (!name && ord && d->wxr) {
        if (wxr_ordmap(d->name, ord, mn, sizeof mn, &have) && mn[0] != '#' && wxr_forced(mn) &&
            (p = GetProcAddress(g_wxr_self, mn)) != NULL) {
            return p;
        }
        p = wxr_export(d->m, NULL, ord, depth);
        return p ? p : wxr_thunk(d->name, NULL, ord);
    }
    if (!name && ord) {
        if (wxr_ordmap(d->name, ord, mn, sizeof mn, &have)) {
            if (mn[0] == '#') {
                if (d->m && !d->wxr) {
                    p = GetProcAddress(d->m, MAKEINTRESOURCEA(atoi(mn + 1)));
                }
                if (p) {
                    return p;
                }
            } else {
                name = mn;
                mapped = 1;
            }
        }
    }
    if (name && wxr_forced(name) && (p = GetProcAddress(g_wxr_self, name)) != NULL) {
        return p;
    }
    if (d->m) {
        if (d->wxr) {
            p = name && !mapped ? wxr_export(d->m, name, 0, depth)
                                : (!name ? wxr_export(d->m, NULL, ord, depth) : NULL);
        } else if (name) {
            p = GetProcAddress(d->m, name);
        }
        /* a map that does not know this ordinal: the host's numbering would be wrong */
        else if (!have) {
            p = GetProcAddress(d->m, MAKEINTRESOURCEA(ord));
        }
        if (p) {
            return p;
        }
    }
    if (name && (p = GetProcAddress(g_wxr_self, name)) != NULL) {
        return p;
    }
    if (name) {
        /* the classic DLLs stay loaded once they are (this load is never freed): their handles are kept */
        static HMODULE classic[sizeof g_wxr_classic / sizeof g_wxr_classic[0]];
        for (k = 0; g_wxr_classic[k]; k++) {
            HMODULE hm = classic[k];
            if (!hm) {
                hm = GetModuleHandleA(g_wxr_classic[k]);
                if (!hm) {
                    hm = r_LoadLibraryA(g_wxr_classic[k]);
                }
                if (hm) {
                    HMODULE pinned;
                    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                       (LPCWSTR)hm, &pinned);
                    classic[k] = hm;
                }
            }
            if (hm && (p = GetProcAddress(hm, name)) != NULL) {
                return p;
            }
        }
    }
    return wxr_thunk(d->name, name, ord);
}

/* binds the import descriptors at rva of the image at base; path = its file (DLL names are read from there) */
static void wxr_bind(BYTE *base, const WCHAR *path, DWORD rva)
{
    IMAGE_IMPORT_DESCRIPTOR *id;
    WxrFile_ wf;
    int nd = 0, nf = 0, ndr = 0;
    if (!rva) {
        return;
    }
    wxr_file_open(&wf, path);
    for (id = (IMAGE_IMPORT_DESCRIPTOR *)(base + rva); id->Name; id++) {
        char dn[128], fdn[128];
        WxrDll_ *d;
        ULONGLONG *ilt, *iat;
        int n, i;
        DWORD old;
        lstrcpynA(dn, (const char *)(base + id->Name), sizeof dn);
        if (wxr_file_str(&wf, id->Name, fdn, sizeof fdn) && lstrcmpiA(fdn, dn)) {
            slog("[ldr] import name changed in memory: %s (file: %s) - using the file's", dn, fdn);
            lstrcpyA(dn, fdn);
        }
        d = wxr_dll(dn);
        if (!d) {
            continue;
        }
        nd++;
        ilt = (ULONGLONG *)(base + (id->OriginalFirstThunk ? id->OriginalFirstThunk : id->FirstThunk));
        iat = (ULONGLONG *)(base + id->FirstThunk);
        for (n = 0; ilt[n]; n++)
            ;
        if (!VirtualProtect(iat, n * 8, PAGE_READWRITE, &old)) {
            slog("[ldr] cannot unprotect the IAT of %s in %ls", dn, path);
            continue;
        }
        for (i = 0; i < n; i++) {
            ULONGLONG v = ilt[i];
            FARPROC p;
            if (v >> 63) {
                p = wxr_proc(d, NULL, (int)(v & 0xFFFF), 0);
            } else {
                const char *fn = (const char *)(base + (DWORD)v + 2);
                p = psm_import(path, fn, wxr_proc(d, fn, 0, 0));
                if (!strncmp(fn, "NdrClientCall", 13) || !strncmp(fn, "NdrServerCall", 13) ||
                    !strncmp(fn, "ObjectStublessClient", 20) || !strcmp(fn, "NdrDllGetClassObject")) {
                    ndr = 1;
                }
            }
            if (g_wxr_log) {
                slog("[ldr]   %s!%s%s -> %p", dn, (v >> 63) ? "#" : (const char *)(base + (DWORD)v + 2),
                     (v >> 63) ? "" : "", (void *)p);
            }
            iat[i] = (ULONGLONG)p;
            nf++;
        }
        VirtualProtect(iat, n * 8, old, &old);
    }
    wxr_file_close(&wf);
    /* RPC clients, servers and proxy DLLs: their stub descriptors say a newer NDR than Win7's rpcrt4 takes */
    if (ndr) {
        ndr_compat((HMODULE)base);
    }
    InterlockedExchangeAdd(&g_wxr_nbind, nf);
    slog("[ldr] bound %ls: %d DLLs, %d functions", wcsrchr(path, L'\\') ? wcsrchr(path, L'\\') + 1 : path, nd, nf);
}

/* ---- module records ---- */
static WxrMod_ *wxr_mod(BYTE *base)
{
    int i;
    WxrMod_ *r = NULL;
    wxr_lock(1);
    for (i = 0; i < g_nwm; i++) {
        if (g_wm[i].base == base) {
            r = &g_wm[i];
            break;
        }
    }
    wxr_lock(0);
    return r;
}
/* Win7 binds static imports by base name: a WXR module whose name Win7 also has (dwrite, d2d1, propsys ...) is
   renamed "w10_<name>" in the loader's list, so Win7 DLLs keep getting Win7's. Loads by full path still find it. */
static void wxr_hide_name(WxrMod_ *r)
{
    BYTE *peb = (BYTE *)__readgsqword(0x60);
    LIST_ENTRY *head = (LIST_ENTRY *)(*(BYTE **)(peb + 0x18) + 0x10), *e;
    const WCHAR *bn = wcsrchr(r->path, L'\\');
    WCHAR p[MAX_PATH];
    bn = bn ? bn + 1 : r->path;
    _snwprintf(p, MAX_PATH, L"%ls\\%ls", g_wxr_sys7, bn);
    if (!wxr_file_exists(p)) {
        return;
    }
    for (e = head->Flink; e != head; e = e->Flink) {
        WXRLDRE_ *le = (WXRLDRE_ *)e;
        if (le->DllBase == r->base) {
            int n = lstrlenW(bn) + 5;
            WCHAR *b = (WCHAR *)HeapAlloc(GetProcessHeap(), 0, n * sizeof(WCHAR));
            if (!b) {
                return;
            }
            _snwprintf(b, n, L"w10_%ls", bn);
            b[n - 1] = 0;
            le->BaseDllName.Buffer = b;
            le->BaseDllName.Length = (USHORT)(lstrlenW(b) * 2);
            le->BaseDllName.MaximumLength = (USHORT)(n * 2);
            slog("[ldr] %ls: Win7 has a DLL of this name; listed as %ls", bn, b);
            return;
        }
    }
}
static void wxr_fixups(WxrMod_ *r);
static void wxr_note_delay(BYTE *b);
/* once bound, the import directory goes back into the header, so code that walks imports to patch them sees a normal
   module */
static void wxr_restore_imports(WxrMod_ *r)
{
    IMAGE_NT_HEADERS64 *h = wxr_nt(r->base);
    DWORD old;
    if (!h || !r->imp || !VirtualProtect(r->base, h->OptionalHeader.SizeOfHeaders, PAGE_READWRITE, &old)) {
        return;
    }
    h->OptionalHeader.DataDirectory[1].VirtualAddress = r->imp;
    h->OptionalHeader.DataDirectory[1].Size = r->impsz;
    VirtualProtect(r->base, h->OptionalHeader.SizeOfHeaders, old, &old);
}
static void wxr_first_attach(WxrMod_ *r)
{
    if (r->done) {
        return;
    }
    r->done = 1;
    wxr_hide_name(r);
    wxr_bind(r->base, r->path, r->imp);
    wxr_restore_imports(r);
    wxr_note_delay(r->base);
    wxr_fixups(r);
}
static BOOL WINAPI wxr_entry(HINSTANCE h, DWORD reason, LPVOID res)
{
    WxrMod_ *r = wxr_mod((BYTE *)h);
    if (!r) {
        return TRUE;
    }
    if (reason == DLL_PROCESS_ATTACH) {
        wxr_first_attach(r);
    }
    if (r->entry) {
        return ((BOOL(WINAPI *)(HINSTANCE, DWORD, LPVOID))(r->base + r->entry))(h, reason, res);
    }
    return TRUE;
}
/* TLS callbacks run before the entry point: the module's first callback slot points here (the others at
   wxr_tls_nop); this binds the imports on process attach and then calls the module's real callbacks in order */
static VOID NTAPI wxr_tls_nop(PVOID h, DWORD reason, PVOID res)
{
    (void)h;
    (void)reason;
    (void)res;
}
static VOID NTAPI wxr_tls_cb(PVOID h, DWORD reason, PVOID res)
{
    WxrMod_ *r = wxr_mod((BYTE *)h);
    int i;
    if (!r) {
        return;
    }
    if (reason == DLL_PROCESS_ATTACH) {
        wxr_first_attach(r);
    }
    for (i = 0; i < r->ntls; i++) {
        ((PIMAGE_TLS_CALLBACK)(r->base + r->tls[i]))(h, reason, res);
    }
}
/* 16-byte stub `mov rax, wxr_entry; jmp rax` within 4 GB above base (AddressOfEntryPoint is an unsigned 32-bit RVA) */
static BYTE *wxr_near_stub(BYTE *base, DWORD size)
{
    int i;
    BYTE *s = NULL;
    for (i = 0; i < g_nnear; i++) {
        if (g_near[i] > base && (ULONG_PTR)(g_near[i] - base) < 0xFFF00000ull && g_near_used[i] + 16 <= 0x10000) {
            s = g_near[i] + g_near_used[i];
            g_near_used[i] += 16;
            break;
        }
    }
    if (!s && g_nnear < 64) {
        ULONG_PTR a = ((ULONG_PTR)base + size + 0xFFFF) & ~(ULONG_PTR)0xFFFF;
        int k;
        for (k = 0; k < 4096 && !s; k++, a += 0x10000) {
            BYTE *c = (BYTE *)VirtualAlloc((void *)a, 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
            if (c) {
                if (c > base && (ULONG_PTR)(c - base) < 0xFFF00000ull) {
                    g_near[g_nnear] = c;
                    g_near_used[g_nnear] = 16;
                    g_nnear++;
                    s = c;
                } else {
                    VirtualFree(c, 0, MEM_RELEASE);
                }
            }
        }
    }
    if (!s) {
        return NULL;
    }
    s[0] = 0x48;
    s[1] = 0xB8;
    *(void **)(s + 2) = (void *)wxr_entry;
    s[10] = 0xFF;
    s[11] = 0xE0;
    s[12] = s[13] = s[14] = s[15] = 0xCC;
    return s;
}

/* a new image view: is it a WXR module? then take over its imports and entry point */
static void wxr_on_map(BYTE *base, LONG st)
{
    MEMORY_BASIC_INFORMATION mbi;
    BYTE fnb[1200];
    WXRUS_ *us = (WXRUS_ *)fnb;
    SIZE_T got = 0;
    WCHAR nt[MAX_PATH], rel[MAX_PATH], path[MAX_PATH];
    IMAGE_NT_HEADERS64 *h;
    int rl;
    DWORD old;
    BYTE *stub;
    WxrMod_ *r;
    int i;
    if (!VirtualQuery(base, &mbi, sizeof mbi) || mbi.Type != MEM_IMAGE) {
        return;
    }
    if (!g_qvm ||
        g_qvm(GetCurrentProcess(), base, 2 /* MemoryMappedFilenameInformation */, fnb, sizeof fnb - 2, &got) < 0 ||
        !us->Buffer) {
        return;
    }
    lstrcpynW(nt, us->Buffer, (us->Length / 2 + 1) < MAX_PATH ? us->Length / 2 + 1 : MAX_PATH);
    rl = lstrlenW(g_wxr_rootnt);
    if (_wcsnicmp(nt, g_wxr_rootnt, rl) || nt[rl] != L'\\') {
        return;
    }
    lstrcpynW(rel, nt + rl, MAX_PATH);
    /* <root>\Program Files\: Win10 components WXR installs into the root (GameInputRedist.dll), loaded by full path */
    if (_wcsnicmp(rel, L"\\Windows\\", 9) && _wcsnicmp(rel, L"\\WindowsApps\\", 13) &&
        _wcsnicmp(rel, L"\\Layer\\override\\", 16) && _wcsnicmp(rel, L"\\Program Files\\", 15)) {
        return;
    }
    if (!(h = wxr_nt(base)) || h->OptionalHeader.Magic != 0x20b || !(h->FileHeader.Characteristics & IMAGE_FILE_DLL)) {
        return;
    }
    _snwprintf(path, MAX_PATH, L"%ls%ls", g_wxr_root, rel);
    wxr_lock(1);
    /* a view at the address of an unmapped one */
    for (r = NULL, i = 0; i < g_nwm; i++) {
        if (g_wm[i].base == base) {
            r = &g_wm[i];
            break;
        }
    }
    if (!r && g_nwm < 1024) {
        r = &g_wm[g_nwm++];
    }
    stub = r ? wxr_near_stub(base, h->OptionalHeader.SizeOfImage) : NULL;
    if (r && stub) {
        memset(r, 0, sizeof *r);
        r->base = base;
        r->size = h->OptionalHeader.SizeOfImage;
        r->entry = h->OptionalHeader.AddressOfEntryPoint;
        r->imp = h->OptionalHeader.DataDirectory[1].VirtualAddress;
        r->impsz = h->OptionalHeader.DataDirectory[1].Size;
        lstrcpynW(r->path, path, MAX_PATH);
    }
    wxr_lock(0);
    if (!r || !stub) {
        slog("[ldr] no room to track %ls", path);
        return;
    }
    if (VirtualProtect(base, h->OptionalHeader.SizeOfHeaders, PAGE_READWRITE, &old)) {
        h->OptionalHeader.DataDirectory[1].VirtualAddress = 0;
        h->OptionalHeader.DataDirectory[1].Size = 0;
        h->OptionalHeader.DataDirectory[11].VirtualAddress = 0;
        /* bound imports */
        h->OptionalHeader.DataDirectory[11].Size = 0;
        h->OptionalHeader.AddressOfEntryPoint = (DWORD)(stub - base);
        VirtualProtect(base, h->OptionalHeader.SizeOfHeaders, old, &old);
    } else {
        slog("[ldr] cannot unprotect the headers of %ls", path);
    }
    /* TLS callbacks: the array holds VAs. When the loader still has to relocate the image (STATUS_IMAGE_NOT_AT_BASE)
       the values are preferred-base VAs and will get the delta added, so ours are written minus that delta. */
    {
        IMAGE_DATA_DIRECTORY t = h->OptionalHeader.DataDirectory[9];
        if (t.VirtualAddress) {
            IMAGE_TLS_DIRECTORY64 *td = (IMAGE_TLS_DIRECTORY64 *)(base + t.VirtualAddress);
            ULONGLONG pend = st == 0x40000003 ? (ULONGLONG)base - h->OptionalHeader.ImageBase : 0,
                      orgb = st == 0x40000003 ? h->OptionalHeader.ImageBase : (ULONGLONG)base;
            ULONGLONG *cb = td->AddressOfCallBacks ? (ULONGLONG *)(td->AddressOfCallBacks + pend) : NULL;
            int n;
            if (cb && cb[0]) {
                for (n = 0; cb[n] && n < 8; n++) {
                    r->tls[n] = (DWORD)(cb[n] - orgb);
                }
                if (cb[n]) {
                    slog("[ldr] WARNING %ls has more than 8 TLS callbacks", path);
                } else if (VirtualProtect(cb, n * 8, PAGE_READWRITE, &old)) {
                    int i;
                    r->ntls = n;
                    for (i = 0; i < n; i++) {
                        cb[i] = (i ? (ULONGLONG)wxr_tls_nop : (ULONGLONG)wxr_tls_cb) - pend;
                    }
                    VirtualProtect(cb, n * 8, old, &old);
                    if (g_wxr_log) {
                        slog("[ldr] %ls: %d TLS callback(s) wrapped", path, n);
                    }
                } else {
                    slog("[ldr] WARNING cannot unprotect the TLS callbacks of %ls", path);
                }
            }
        }
    }
    if (g_wxr_log) {
        slog("[ldr] mapped %ls at %p", path, (void *)base);
    }
}
static LONG NTAPI wxr_map_hook(HANDLE sec, HANDLE proc, PVOID *base, ULONG_PTR zb, SIZE_T commit, PLARGE_INTEGER off,
                               PSIZE_T vsize, DWORD inh, ULONG at, ULONG prot)
{
    LONG st = g_map_orig(sec, proc, base, zb, commit, off, vsize, inh, at, prot);
    if (st >= 0 && base && *base && (proc == GetCurrentProcess() || GetProcessId(proc) == GetCurrentProcessId())) {
        DWORD le = GetLastError();
        wxr_on_map((BYTE *)*base, st);
        SetLastError(le);
    }
    return st;
}
/* inline hook of the ntdll syscall stub (mov r10,rcx; mov eax,N; syscall; ret; 5-byte nop) or of a hook someone
   already put there */
static int wxr_hook_map(void)
{
    BYTE *f = (BYTE *)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtMapViewOfSection"), *o;
    DWORD old;
    if (!f) {
        return 0;
    }
    o = (BYTE *)VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!o) {
        return 0;
    }
    /* plain stub: copy it */
    if (f[0] == 0x4C && f[1] == 0x8B && f[2] == 0xD1 && f[3] == 0xB8 && f[8] == 0x0F && f[9] == 0x05 && f[10] == 0xC3) {
        memcpy(o, f, 11);
    }
    /* mov rax, x; jmp rax */
    else if (f[0] == 0x48 && f[1] == 0xB8 && f[10] == 0xFF && f[11] == 0xE0) {
        memcpy(o, f, 12);
    } else if (f[0] == 0xE9) {
        BYTE *t = f + 5 + *(INT32 *)(f + 1);
        o[0] = 0x48;
        o[1] = 0xB8;
        *(void **)(o + 2) = t;
        o[10] = 0xFF;
        o[11] = 0xE0;
    } else {
        slog("[ldr] NtMapViewOfSection has unknown code (%02x %02x %02x %02x): loader layer OFF", f[0], f[1], f[2],
             f[3]);
        return 0;
    }
    g_map_orig = (PFN_NtMapView_)o;
    if (!VirtualProtect(f, 12, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    f[0] = 0x48;
    f[1] = 0xB8;
    *(void **)(f + 2) = (void *)wxr_map_hook;
    f[10] = 0xFF;
    f[11] = 0xE0;
    VirtualProtect(f, 12, old, &old);
    FlushInstructionCache(GetCurrentProcess(), f, 12);
    return 1;
}

/* ---- delay loads (Win8+ ResolveDelayLoadedAPI), for WXR modules only (forced) ---- */
typedef struct {
    DWORD Attributes, DllNameRVA, ModuleHandleRVA, ImportAddressTableRVA, ImportNameTableRVA,
            BoundImportAddressTableRVA, UnloadInformationTableRVA, TimeDateStamp;
} WXRDLY_;
static FARPROC wxr_delay_one(BYTE *base, const WXRDLY_ *dd, ULONGLONG *thunk)
{
    WxrDll_ *d = wxr_dll((const char *)(base + dd->DllNameRVA));
    HMODULE *slot = (HMODULE *)(base + dd->ModuleHandleRVA);
    ULONGLONG *iat = (ULONGLONG *)(base + dd->ImportAddressTableRVA),
              *intb = (ULONGLONG *)(base + dd->ImportNameTableRVA), v;
    FARPROC p;
    DWORD old;
    if (!d) {
        return NULL;
    }
    v = intb[thunk - iat];
    p = (v >> 63) ? wxr_proc(d, NULL, (int)(v & 0xFFFF), 0) : wxr_proc(d, (const char *)(base + (DWORD)v + 2), 0, 0);
    if (!(v >> 63)) {
        /* an RPC client that delay-loads rpcrt4 (MicrosoftAccountWAMExtension's wlidsvc client): its stub descriptors say a
           newer NDR than Win7's rpcrt4 takes (as for static imports, above), before its first call goes out */
        const char *fn = (const char *)(base + (DWORD)v + 2);
        if (!strncmp(fn, "Ndr", 3) || !strncmp(fn, "ObjectStublessClient", 20)) {
            ndr_compat((HMODULE)base);
        }
        p = winacct_delay((HMODULE)base, fn, p);
    }
    if (d->m && dd->ModuleHandleRVA && VirtualProtect(slot, 8, PAGE_READWRITE, &old)) {
        *slot = d->m;
        VirtualProtect(slot, 8, old, &old);
    }
    if (VirtualProtect(thunk, 8, PAGE_READWRITE, &old)) {
        *thunk = (ULONGLONG)p;
        VirtualProtect(thunk, 8, old, &old);
    }
    if (g_wxr_log) {
        slog("[ldr] delay %s!%s -> %p", d->name, (v >> 63) ? "#ord" : (const char *)(base + (DWORD)v + 2), (void *)p);
    }
    return p;
}
__declspec(dllexport) FARPROC WINAPI ResolveDelayLoadedAPI(void *parent, const void *desc, void *fdll, void *fsys,
                                                           void *thunk, ULONG flags)
{
    (void)fdll;
    (void)fsys;
    (void)flags;
    return wxr_delay_one((BYTE *)parent, (const WXRDLY_ *)desc, (ULONGLONG *)thunk);
}
__declspec(dllexport) LONG WINAPI ResolveDelayLoadsFromDll(void *parent, const char *target, ULONG flags)
{
    BYTE *b = (BYTE *)parent;
    IMAGE_NT_HEADERS64 *nt = wxr_nt(b);
    const WXRDLY_ *dd;
    (void)flags;
    if (!nt || !nt->OptionalHeader.DataDirectory[13].VirtualAddress) {
        return (LONG)0xC0000135;
    }
    for (dd = (const WXRDLY_ *)(b + nt->OptionalHeader.DataDirectory[13].VirtualAddress); dd->DllNameRVA; dd++) {
        if (!lstrcmpiA((const char *)(b + dd->DllNameRVA), target)) {
            ULONGLONG *iat = (ULONGLONG *)(b + dd->ImportAddressTableRVA),
                      *intb = (ULONGLONG *)(b + dd->ImportNameTableRVA);
            int i;
            for (i = 0; intb[i]; i++) {
                wxr_delay_one(b, dd, &iat[i]);
            }
            return 0;
        }
    }
    return (LONG)0xC0000135;
} /* STATUS_DLL_NOT_FOUND */

/* The module an api-set name stands for, for GetModuleHandleW (Win10 code probes api sets this way). A contract
   counts as present when a WXR module imports it; one Win7 cannot load is answered with wxrsys, whose GetProcAddress
   also searches the classic DLLs. */
static void wxr_note(const char *name0)
{
    char name[96];
    int i;
    wxr_lower(name0, name, sizeof name);
    {
        size_t l = strlen(name);
        if (l < 4 || strcmp(name + l - 4, ".dll")) {
            lstrcatA(name, ".dll");
        }
    }
    wxr_lock(1);
    for (i = 0; i < g_nwd; i++) {
        if (!strcmp(g_wd[i].name, name)) {
            break;
        }
    }
    if (i == g_nwd && g_nwd < 1024) {
        memset(&g_wd[g_nwd], 0, sizeof g_wd[0]);
        lstrcpynA(g_wd[g_nwd].name, name, sizeof g_wd[0].name);
        g_wd[g_nwd].imported = 1;
        g_nwd++;
    }
    wxr_lock(0);
}
static void wxr_note_delay(BYTE *b)
{
    IMAGE_NT_HEADERS64 *nt = wxr_nt(b);
    const WXRDLY_ *dd;
    if (!nt || !nt->OptionalHeader.DataDirectory[13].VirtualAddress) {
        return;
    }
    for (dd = (const WXRDLY_ *)(b + nt->OptionalHeader.DataDirectory[13].VirtualAddress); dd->DllNameRVA; dd++) {
        const char *dn = (const char *)(b + dd->DllNameRVA);
        WxrDll_ *d;
        wxr_note(dn);
        /* A contract Win7 cannot load: bind its delay slots now. Left lazy, the CRT delay helper could not resolve
           ordinals through the stand-in handle (0xC06D007F). */
        if ((!_strnicmp(dn, "api-", 4) || !_strnicmp(dn, "ext-", 4)) && (d = wxr_dll(dn)) != NULL && !d->m &&
            dd->ImportNameTableRVA) {
            ULONGLONG *iat = (ULONGLONG *)(b + dd->ImportAddressTableRVA),
                      *intb = (ULONGLONG *)(b + dd->ImportNameTableRVA);
            int i;
            for (i = 0; intb[i]; i++) {
                wxr_delay_one(b, dd, &iat[i]);
            }
            {
                HMODULE *slot = (HMODULE *)(b + dd->ModuleHandleRVA);
                DWORD old;
                if (dd->ModuleHandleRVA && VirtualProtect(slot, 8, PAGE_READWRITE, &old)) {
                    *slot = g_wxr_self;
                    VirtualProtect(slot, 8, old, &old);
                }
            }
            if (g_wxr_log) {
                slog("[ldr] delay contract %s bound up front (%d functions)", dn, i);
            }
        }
    }
}
static HMODULE wxr_module_for(const char *name0)
{
    char name[96];
    int i, known = 0;
    WxrDll_ *d;
    wxr_lower(name0, name, sizeof name);
    {
        size_t l = strlen(name);
        if (l < 4 || strcmp(name + l - 4, ".dll")) {
            lstrcatA(name, ".dll");
        }
    }
    wxr_lock(1);
    for (i = 0; i < g_nwd; i++) {
        if (!strcmp(g_wd[i].name, name)) {
            known = g_wd[i].imported;
            break;
        }
    }
    wxr_lock(0);
    if (!known || !(d = wxr_dll(name))) {
        return NULL;
    }
    return d->m ? d->m : g_wxr_self;
}

/* Plain-name LoadLibraryW/ExW of a DLL Win7's System32 does not have (WinUI 3 loads CoreMessaging.dll): the image's
   copy, through the binding rules. Names Win7 has keep Win7's behaviour (NULL = not handled here). */
static HMODULE wxr_plain_loadw(const WCHAR *n, HANDLE file, DWORD fl)
{
    char a[96];
    WCHAR sp[MAX_PATH];
    UINT l;
    WxrDll_ *d;
    if (!g_wxr_on || !n || file || (fl & 0x6A) || wcschr(n, L'\\') || wcschr(n, L'/') || wcslen(n) > 90) {
        return NULL;
    }
    l = GetSystemDirectoryW(sp, MAX_PATH);
    if (!l || l > MAX_PATH - 100) {
        return NULL;
    }
    sp[l] = L'\\';
    lstrcpyW(sp + l + 1, n);
    if (!wcschr(n, L'.')) {
        lstrcatW(sp, L".dll");
    }
    WideCharToMultiByte(CP_ACP, 0, n, -1, a, sizeof a, NULL, NULL);
    if (GetFileAttributesW(sp) != INVALID_FILE_ATTRIBUTES) {
        /* Win7 has one too: Win7's, unless the image's copy is already loaded for Win10 modules; then they share it
           (AppxPackaging loads OpcServices.dll at run time). */
        if ((d = wxr_dll(a)) == NULL || !d->m || !d->wxr) {
            return NULL;
        }
        {
            static volatile LONG nl2;
            if (InterlockedIncrement(&nl2) <= 20) {
                slog("[ldr] LoadLibraryW(%ls) -> image copy %s (already bound for Win10 modules; not Win7's)", n,
                     d->name);
            }
        }
        return d->m;
    }
    if ((d = wxr_dll(a)) == NULL || !d->m || !d->wxr) {
        return NULL;
    }
    {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 20) {
            slog("[ldr] LoadLibraryW(%ls) -> image copy %s (Win7 has none)", n, d->name);
        }
    }
    return d->m;
}

/* LoadLibraryExA (forced, WXR modules only): the CRT delay-load helper loads DLLs by their original import names,
   which go through the binding rules. Data-file and path loads go to Win7 unchanged. */
__declspec(dllexport) HMODULE WINAPI LoadLibraryExA(LPCSTR n, HANDLE file, DWORD fl)
{
    static HMODULE(WINAPI * real)(LPCSTR, HANDLE, DWORD);
    HMODULE m;
    WxrDll_ *d;
    if (!real) {
        real = (HMODULE(WINAPI *)(LPCSTR, HANDLE, DWORD))GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                                        "LoadLibraryExA");
    }
    /* 0x6A: datafile / image resource / as-is */
    if (!g_wxr_on || !n || file || (fl & 0x6A) || strchr(n, '\\') || strchr(n, '/')) {
        return real(n, file, fl);
    }
    if ((d = wxr_dll(n)) != NULL && (d->m || !_strnicmp(n, "api-", 4) || !_strnicmp(n, "ext-", 4))) {
        m = d->m ? d->m : g_wxr_self;
        if (g_wxr_log || !d->m) {
            slog("[ldr] LoadLibraryExA(%s) -> %s", n, d->m ? d->name : "wxrsys (contract stand-in)");
        }
        return m;
    }
    return real(n, file, fl);
}

/* The app window as the Win10 shell shows it, from <root>\ProgramData\Shell\<AUMID>.ini: title, icon, AppUserModelID
   (taskbar grouping and pinning) and RelaunchCommand (wxr.exe activate <AUMID>). */
static void wxr_pv_set(void *ps, DWORD pid, const WCHAR *s)
{
    static const GUID fmt = {0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}};
    struct {
        GUID f;
        DWORD p;
    } key;
    PROPVARIANT v;
    key.f = fmt;
    key.p = pid;
    memset(&v, 0, sizeof v);
    v.vt = VT_LPWSTR;
    v.pwszVal = (LPWSTR)s;
    /* IPropertyStore::SetValue */
    wxr_propstore_SetValue(ps, &key, &v);
}
static void wxr_shell_ini(const WCHAR *aumid, WCHAR *ini)
{
    WCHAR fn[400], *c;
    lstrcpynW(fn, aumid, 400);
    for (c = fn; *c; c++) {
        if (wcschr(L"\\/:*?\"<>|", *c)) {
            *c = L'_';
        }
    }
    _snwprintf(ini, MAX_PATH, L"%ls\\ProgramData\\Shell\\%ls.ini", g_wxr_root, fn);
}
/* also the early frame's (wxrshell.inc), before the package is loaded */
static void wxr_window_identity(HWND h, const WCHAR *aumid, const WCHAR *fallback_title)
{
    WCHAR ini[MAX_PATH], title[260] = L"", ico[MAX_PATH] = L"";
    HICON big, small;
    wxr_shell_ini(aumid, ini);
    if (!GetEnvironmentVariableW(L"WXR_WINDOW_TITLE", title, 260)) {
        GetPrivateProfileStringW(L"app", L"DisplayName", fallback_title, title, 260, ini);
    }
    SetWindowTextW(h, title);
    GetPrivateProfileStringW(L"app", L"Icon", L"", ico, MAX_PATH, ini);
    if (ico[0]) {
        big = (HICON)LoadImageW(NULL, ico, IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON),
                                LR_LOADFROMFILE);
        small = (HICON)LoadImageW(NULL, ico, IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                  LR_LOADFROMFILE);
        if (big) {
            SendMessageW(h, WM_SETICON, ICON_BIG, (LPARAM)big);
        }
        if (small) {
            SendMessageW(h, WM_SETICON, ICON_SMALL, (LPARAM)small);
        }
    }
    { /* taskbar identity (shell32 SHGetPropertyStoreForWindow, Win7+) */
        typedef HRESULT(WINAPI * PGPS)(HWND, REFIID, void **);
        static const GUID iid_ps = {0x886d8eeb, 0x8cf2, 0x4446, {0x8d, 0x02, 0xcd, 0xba, 0x1d, 0xbd, 0xcf, 0x99}};
        typedef HRESULT(WINAPI * PSAI)(PCWSTR);
        HMODULE s32 = LoadLibraryA("shell32.dll");
        PGPS gps = s32 ? (PGPS)GetProcAddress(s32, "SHGetPropertyStoreForWindow") : NULL;
        PSAI sai = s32 ? (PSAI)GetProcAddress(s32, "SetCurrentProcessExplicitAppUserModelID") : NULL;
        void *ps = NULL;
        if (sai) {
            sai(aumid);
        }
        if (gps && SUCCEEDED(gps(h, &iid_ps, &ps)) && ps) {
            WCHAR cmd[MAX_PATH + 450], icr[MAX_PATH + 4];
            _snwprintf(cmd, MAX_PATH + 450, L"\"%ls\\wxr.exe\" activate %ls", g_wxr_layer, aumid);
            wxr_pv_set(ps, 5, aumid); /* System.AppUserModel.ID */
            wxr_pv_set(ps, 2, cmd);   /* RelaunchCommand */
            wxr_pv_set(ps, 4, title); /* RelaunchDisplayNameResource */
            /* RelaunchIconResource */
            if (ico[0]) {
                _snwprintf(icr, MAX_PATH + 4, L"%ls,0", ico);
                wxr_pv_set(ps, 3, icr);
            }
            wxr_Release(ps);
        }
    }
    slog("[shell] window %p: \"%ls\", icon %ls, AUMID %ls", (void *)h, title, ico[0] ? ico : L"(none)", aumid);
}
static void wxr_window_decorate(HWND h)
{
    if (!g_wxr_on || !h) {
        return;
    }
    pkg_load();
    if (g_aumid[0]) {
        wxr_window_identity(h, g_aumid, HEAD_->name);
    }
}

#include "../common/wxr_mica.h"
/* Splash screen until the app's first frame: an owned popup over the CoreWindow's client area paints SplashColor and
   SplashImage, centred, as Win10's shell does. It goes at the second frame dcomp presents after activation, or after
   20 s. "transparent" (Win10: the accent colour) is Win7's Window Color, read at each paint so a change in
   Personalization shows at once; no colour at all gives a light tint of the wallpaper. The broker's early frame
   (wxrshell.inc) paints the same through wxr_splash_paint, with a WxrSplash_ of its own per app. */
typedef struct {
    void *img;
    UINT iw, ih;
    int scale, tint, accent;
    COLORREF bg;
} WxrSplash_;
static WxrSplash_ g_splash_data;
static HWND g_splash, g_splash_parent;
static volatile LONG g_splash_ready, g_splash_frames;
static LONG g_splash_wallpaper_generation;
static SRWLOCK g_splash_lock = SRWLOCK_INIT; /* GDI+ is set up once, and an image is not for two threads at once */
typedef struct {
    UINT32 ver;
    void *cb;
    BOOL nobg, nocodecs;
} WxrGdipIn_;
static int(WINAPI *p_GdipCreateFromHDC)(HDC, void **);
static int(WINAPI *p_GdipDrawImageRectI)(void *, void *, int, int, int, int);
static int(WINAPI *p_GdipDeleteGraphics)(void *);
static int(WINAPI *p_GdipSetInterpolationMode)(void *, int);
static int(WINAPI *p_GdipLoadImageFromFile)(const WCHAR *, void **);
static int(WINAPI *p_GdipGetImageWidth)(void *, UINT *);
static int(WINAPI *p_GdipGetImageHeight)(void *, UINT *);
static int(WINAPI *p_GdipDisposeImage)(void *);
static BOOL wxr_gdiplus(void) /* Win7's GDI+, which decodes the PNG; under g_splash_lock */
{
    static int state; /* 1 ready, -1 not available */
    if (!state) {
        HMODULE gp = LoadLibraryA("gdiplus.dll");
        int(WINAPI * start)(ULONG_PTR *, const WxrGdipIn_ *, void *) = NULL;
        ULONG_PTR token;
        WxrGdipIn_ in = {1, NULL, FALSE, FALSE};
        state = -1;
        if (gp) {
            start = (void *)GetProcAddress(gp, "GdiplusStartup");
            p_GdipLoadImageFromFile = (void *)GetProcAddress(gp, "GdipLoadImageFromFile");
            p_GdipGetImageWidth = (void *)GetProcAddress(gp, "GdipGetImageWidth");
            p_GdipGetImageHeight = (void *)GetProcAddress(gp, "GdipGetImageHeight");
            p_GdipDisposeImage = (void *)GetProcAddress(gp, "GdipDisposeImage");
            p_GdipCreateFromHDC = (void *)GetProcAddress(gp, "GdipCreateFromHDC");
            p_GdipDrawImageRectI = (void *)GetProcAddress(gp, "GdipDrawImageRectI");
            p_GdipDeleteGraphics = (void *)GetProcAddress(gp, "GdipDeleteGraphics");
            p_GdipSetInterpolationMode = (void *)GetProcAddress(gp, "GdipSetInterpolationMode");
        }
        if (start && p_GdipLoadImageFromFile && p_GdipGetImageWidth && p_GdipGetImageHeight && p_GdipDisposeImage &&
            p_GdipCreateFromHDC && p_GdipDrawImageRectI && p_GdipDeleteGraphics && p_GdipSetInterpolationMode &&
            !start(&token, &in, NULL)) {
            state = 1;
        }
    }
    return state > 0;
}
/* the manifest's splash screen of aumid (wxr sync wrote it to the shell data); FALSE when it has none */
static BOOL wxr_splash_read(WxrSplash_ *sd, const WCHAR *aumid)
{
    WCHAR ini[MAX_PATH], img[MAX_PATH] = L"", col[40] = L"";
    memset(sd, 0, sizeof *sd);
    wxr_shell_ini(aumid, ini);
    GetPrivateProfileStringW(L"app", L"SplashImage", L"", img, MAX_PATH, ini);
    GetPrivateProfileStringW(L"app", L"SplashColor", L"", col, 40, ini);
    sd->scale = GetPrivateProfileIntW(L"app", L"SplashScale", 100, ini);
    if (sd->scale < 25) {
        sd->scale = 100;
    }
    if (!img[0] && !col[0]) {
        return FALSE;
    }
    if (col[0] == L'#' && lstrlenW(col) >= 7) {
        unsigned v = (unsigned)wcstoul(col + 1, NULL, 16);
        if (lstrlenW(col) >= 9) {
            v &= 0xFFFFFF;
        }
        sd->bg = RGB((v >> 16) & 255, (v >> 8) & 255, v & 255);
    } else if (!_wcsicmp(col, L"transparent")) {
        sd->accent = 1;
    } else {
        sd->tint = 1;
    }
    if (img[0]) {
        AcquireSRWLockExclusive(&g_splash_lock);
        if (!wxr_gdiplus() || p_GdipLoadImageFromFile(img, &sd->img) || !sd->img) {
            sd->img = NULL;
        } else {
            p_GdipGetImageWidth(sd->img, &sd->iw);
            p_GdipGetImageHeight(sd->img, &sd->ih);
        }
        ReleaseSRWLockExclusive(&g_splash_lock);
    }
    slog("[shell] splash screen of %ls: %ls (%ux%u @%d%%), colour %ls", aumid, img[0] ? img : L"(none)", sd->iw, sd->ih,
         sd->scale, col[0] ? col : L"(none)");
    return TRUE;
}
static void wxr_splash_free(WxrSplash_ *sd)
{
    AcquireSRWLockExclusive(&g_splash_lock);
    if (sd->img) {
        p_GdipDisposeImage(sd->img);
        sd->img = NULL;
    }
    ReleaseSRWLockExclusive(&g_splash_lock);
}
static COLORREF wxr_splash_color(const WxrSplash_ *sd)
{
    if (sd->accent) { /* Window Color (wxrwin8.inc) */
        DWORD pref[2];
        if (SUCCEEDED(GetUserColorPreference(pref, FALSE))) {
            return (COLORREF)pref[1];
        }
        return GetSysColor(COLOR_ACTIVECAPTION);
    }
    if (sd->tint) {
        DWORD rgb = wxr_mica_rgb(0xF9F9F9, g_splash_wallpaper_generation);
        return RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
    }
    return sd->bg;
}
/* the colour over area, the image centred in it (shrunk to fit narrow windows such as Calculator's) */
static void wxr_splash_paint(HDC dc, const RECT *area, const WxrSplash_ *sd)
{
    HBRUSH background = CreateSolidBrush(wxr_splash_color(sd));
    void *g = NULL;
    int aw = area->right - area->left, ah = area->bottom - area->top;
    FillRect(dc, area, background ? background : GetSysColorBrush(COLOR_WINDOW));
    if (background) {
        DeleteObject(background);
    }
    AcquireSRWLockExclusive(&g_splash_lock);
    if (sd->img && !p_GdipCreateFromHDC(dc, &g) && g) {
        float s = (float)GetDeviceCaps(dc, LOGPIXELSX) / 96.0f;
        int w = (int)(sd->iw * 100.0f / sd->scale * s), h = (int)(sd->ih * 100.0f / sd->scale * s);
        if (w > aw && w > 0) {
            h = h * aw / w;
            w = aw;
        }
        p_GdipSetInterpolationMode(g, 7 /* HighQualityBicubic */);
        p_GdipDrawImageRectI(g, sd->img, area->left + (aw - w) / 2, area->top + (ah - h) / 2, w, h);
        p_GdipDeleteGraphics(g);
    }
    ReleaseSRWLockExclusive(&g_splash_lock);
}
static void sh_splash_dismissed(void); /* wxrshell.inc */
static LRESULT CALLBACK wxr_splash_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
    case WM_DWMCOLORIZATIONCOLORCHANGED:
        g_splash_wallpaper_generation++;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        if (dc) {
            wxr_splash_paint(dc, &rc, &g_splash_data);
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_TIMER:
        sh_splash_dismissed();
        /* fall through */
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_DESTROY:
        if (g_splash == h) {
            g_splash = NULL;
            slog("[shell] splash screen removed");
        }
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
/* follows the owner's client area (move, size) and its window region (in the control-only frame, the hole that keeps
   the caption buttons visible); shown once the owner is */
static void wxr_splash_resize(HWND parent)
{
    RECT rc;
    POINT o = {0, 0};
    if (g_splash && parent == g_splash_parent && GetClientRect(parent, &rc) && ClientToScreen(parent, &o)) {
        HRGN region = CreateRectRgn(0, 0, 0, 0);
        if (region && GetWindowRgn(parent, region) == ERROR) {
            DeleteObject(region);
            region = NULL;
        }
        SetWindowRgn(g_splash, region, FALSE); /* the window owns the region from here */
        SetWindowPos(g_splash, NULL, o.x, o.y, rc.right, rc.bottom,
                     SWP_NOACTIVATE | SWP_NOZORDER |
                             (IsWindowVisible(parent) && !IsIconic(parent) ? SWP_SHOWWINDOW : 0));
    }
}
static void wxr_splash_create(HWND parent)
{
    WNDCLASSW wc;
    RECT rc;
    if (!g_wxr_on || !parent || g_splash) {
        return;
    }
    pkg_load();
    if (!g_aumid[0] || !wxr_splash_read(&g_splash_data, g_aumid)) {
        return;
    }
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = wxr_splash_proc;
    wc.hInstance = g_wxr_self;
    wc.lpszClassName = L"WXR.SplashScreen";
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_APPSTARTING);
    RegisterClassW(&wc);
    GetClientRect(parent, &rc);
    g_splash_parent = parent;
    g_splash = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"WXR.SplashScreen", L"", WS_POPUP, 0, 0, rc.right,
                               rc.bottom, parent /* owner */, NULL, g_wxr_self, NULL);
    if (g_splash) {
        wxr_splash_resize(parent);
        SetTimer(g_splash, 1, 20000, NULL);
    }
    slog("[shell] splash screen over %p -> %p", (void *)parent, (void *)g_splash);
}
static void wxr_titlebar_verify(void);
static void sh_quiet_end(void); /* wxrshell.inc */
static void wxr_splash_activated(void)
{
    InterlockedExchange(&g_splash_ready, 1);
}
/* dcomp, after every Present to a window: the splash leaves at the second frame after activation */
__declspec(dllexport) void WINAPI WxrFramePresented(HWND h)
{
    HWND s = g_splash;
    static volatile LONG nall;
    if (InterlockedIncrement(&nall) <= 3) {
        slog("[shell] frame presented to %p (splash %p, app activated %ld)", (void *)h, (void *)s, g_splash_ready);
    }
    if (g_splash_ready && InterlockedIncrement(&g_splash_frames) == 2) {
        wxr_titlebar_verify();
        sh_quiet_end();
        if (s) {
            slog("[shell] app frames arrived: splash screen leaves");
            PostMessageW(s, WM_CLOSE, 0, 0);
        }
        sh_splash_dismissed();
    }
}

/* ---- start (wxrsys DllMain, process attach) ---- */
static void wxr_start(HINSTANCE self)
{
    WCHAR v[16], dev[MAX_PATH], drv[3], exe[MAX_PATH], *s;
    BYTE *eb = (BYTE *)GetModuleHandleW(NULL);
    IMAGE_NT_HEADERS64 *ent = wxr_nt(eb);
    if (!GetEnvironmentVariableW(L"WXR_LOADER", v, 16) || v[0] != L'1') {
        return;
    }
    g_wxr_self = self;
    InitializeCriticalSection(&g_wxr_cs);
    g_wxr_log = GetEnvironmentVariableA("WXR_LDRLOG", NULL, 0) != 0;
    wxr_configure_dpi_awareness();
    GetModuleFileNameW(self, g_wxr_layer, MAX_PATH);
    if ((s = wcsrchr(g_wxr_layer, L'\\'))) {
        *s = 0;
    }
    if (!GetEnvironmentVariableW(L"WXR_ROOT", g_wxr_root, MAX_PATH)) {
        lstrcpyW(g_wxr_root, g_wxr_layer);
        if ((s = wcsrchr(g_wxr_root, L'\\'))) {
            *s = 0;
        }
    }
    _snwprintf(g_wxr_img, MAX_PATH, L"%ls\\Windows\\System32", g_wxr_root);
    _snwprintf(g_wxr_ovr, MAX_PATH, L"%ls\\Layer\\override", g_wxr_root);
    {
        UINT(WINAPI * gsd)(LPWSTR, UINT) =
                (UINT(WINAPI *)(LPWSTR, UINT))GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetSystemDirectoryW");
        gsd(g_wxr_sys7, MAX_PATH);
    }
    drv[0] = g_wxr_root[0];
    drv[1] = L':';
    drv[2] = 0;
    if (g_wxr_root[1] != L':' || !QueryDosDeviceW(drv, dev, MAX_PATH)) {
        slog("[ldr] root %ls: no drive letter, loader layer OFF", g_wxr_root);
        return;
    }
    _snwprintf(g_wxr_rootnt, MAX_PATH, L"%ls%ls", dev, g_wxr_root + 2);
    r_LoadLibraryExW = (HMODULE(WINAPI *)(LPCWSTR, HANDLE, DWORD))GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                                                 "LoadLibraryExW");
    r_LoadLibraryA = (HMODULE(WINAPI *)(LPCSTR))GetProcAddress(GetModuleHandleA("kernel32.dll"), "LoadLibraryA");
    g_qvm = (PFN_NtQVM_)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryVirtualMemory");
    if (!wxr_hook_map()) {
        slog("[ldr] could not hook NtMapViewOfSection: loader layer OFF");
        return;
    }
    g_wxr_on = 1;
    slog("[ldr] WXR loader layer on: root %ls (%ls), image %ls", g_wxr_root, g_wxr_rootnt, g_wxr_img);
    /* the exe: its real import directory is in the file (the launcher replaced the in-memory one with a single
       import of wxrsys) */
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (ent) {
        HANDLE f = CreateFileW(exe, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
        BYTE hb[4096];
        DWORD n = 0;
        IMAGE_NT_HEADERS64 *fnt;
        if (f != INVALID_HANDLE_VALUE) {
            ReadFile(f, hb, sizeof hb, &n, NULL);
            CloseHandle(f);
        }
        if (n >= 1024 && (fnt = wxr_nt(hb)) && (BYTE *)fnt - hb < 3000 &&
            fnt->OptionalHeader.DataDirectory[1].VirtualAddress !=
                    ent->OptionalHeader.DataDirectory[1].VirtualAddress) {
            DWORD irva = fnt->OptionalHeader.DataDirectory[1].VirtualAddress,
                  isz = fnt->OptionalHeader.DataDirectory[1].Size, old;
            wxr_bind(eb, exe, irva);
            wxr_note_delay(eb);
            if (VirtualProtect(eb, ent->OptionalHeader.SizeOfHeaders, PAGE_READWRITE, &old)) {
                ent->OptionalHeader.DataDirectory[1].VirtualAddress = irva;
                ent->OptionalHeader.DataDirectory[1].Size = isz;
                VirtualProtect(eb, ent->OptionalHeader.SizeOfHeaders, old, &old);
            }
        } else {
            slog("[ldr] the exe's imports were not redirected by a launcher: only modules loaded from now on are "
                 "WXR-bound");
        }
    }
    slog("[ldr] start done: %ld functions bound, %ld thunks", g_wxr_nbind, g_wxr_nthunk);
    crash_log_install();
}

/* Module fixups, each applied only when the bytes match. Windows.UI.Xaml 19041.3803: alpha masks (GetAlphaMask,
   DropShadow.Mask) are rasterised with D2D on a WARP device, which on Win7 cannot do everything asked (0x88990024),
   and AlphaMask::Impl::Ensure fail-fasts on any error. UpdateIfAvailable (RVA 0x133D70) is wrapped so a failure
   becomes S_OK and that mask stays as it was. Applied only when it and RasterizeElement (0x8C0110) match. */
typedef HRESULT (*PAMUPD_)(void *, void *, void *, void *);
static PAMUPD_ g_amupd_real;
static HRESULT am_update_hook(void *impl, void *elem, void *a3, void *a4)
{
    static volatile LONG nlog;
    HRESULT hr = g_amupd_real(impl, elem, a3, a4);
    if (FAILED(hr)) {
        if (InterlockedIncrement(&nlog) <= 20) {
            slog("[xaml] alpha mask of element %p failed 0x%08lX: mask left as is, fail-fast avoided", elem,
                 (unsigned long)hr);
        }
        return S_OK;
    }
    return hr;
}
static void wxr_fix_alphamask(WxrMod_ *r)
{
    static const BYTE upd[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57},
                      ras[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x20, 0x55};
    BYTE *f = r->base + 0x133D70, *t;
    DWORD old;
    if (r->size < 0x8C0200 || memcmp(f, upd, sizeof upd) || memcmp(r->base + 0x8C0110, ras, sizeof ras)) {
        slog("[ldr] XAML alpha masks: unknown Windows.UI.Xaml build, not patched");
        return;
    }
    /* trampoline: the 12 prologue bytes (no RIP-relative operands) + jmp to f+12 */
    t = (BYTE *)VirtualAlloc(NULL, 64, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!t) {
        slog("[ldr] XAML alpha masks: no trampoline memory");
        return;
    }
    memcpy(t, upd, 12);
    t[12] = 0x48;
    t[13] = 0xB8;
    *(BYTE **)(t + 14) = f + 12;
    t[22] = 0xFF;
    /* mov rax, f+12; jmp rax */
    t[23] = 0xE0;
    g_amupd_real = (PAMUPD_)t;
    if (!VirtualProtect(f, 12, PAGE_EXECUTE_READWRITE, &old)) {
        slog("[ldr] XAML alpha masks: VirtualProtect failed %lu", GetLastError());
        return;
    }
    f[0] = 0x48;
    f[1] = 0xB8;
    *(void **)(f + 2) = (void *)am_update_hook;
    f[10] = 0xFF;
    /* mov rax, hook; jmp rax */
    f[11] = 0xE0;
    VirtualProtect(f, 12, old, &old);
    FlushInstructionCache(GetCurrentProcess(), f, 12);
    slog("[ldr] XAML alpha masks: AlphaMask::Impl::UpdateIfAvailable wrapped (failures -> S_OK, no fail-fast)");
    /* RasterizeElement's other fail-fast: XAML's EndDraw wrapper (0x62B910) fail-fasts on every error but device
       lost. Its je at 0x62B945 (74 09) now goes to the success exit (74 3B): other EndDraw errors count as drawn. */
    {
        static const BYTE ed[] = {0x8B, 0xD8, 0x85, 0xC0, 0x79, 0x46, 0x8B, 0xC8, 0xE8,
                                  0x75, 0x02, 0xB8, 0xFF, 0x84, 0xC0, 0x74, 0x09, 0xE8};
        BYTE *e = r->base + 0x62B936;
        if (memcmp(e, ed, sizeof ed) || r->base[0x62B982] != 0x48) {
            slog("[ldr] XAML EndDraw: unexpected code, not patched");
        } else if (VirtualProtect(e + 16, 1, PAGE_EXECUTE_READWRITE, &old)) {
            e[16] = 0x3B;
            VirtualProtect(e + 16, 1, old, &old);
            FlushInstructionCache(GetCurrentProcess(), e + 16, 1);
            slog("[ldr] XAML EndDraw: non-device-lost D2D errors no longer fail-fast");
        }
    }
}

/* Windows.UI.Xaml 19041.3803: OnFailure<423> (RVA 0x26B130) is XAML's failure tracer, called with each failing
   HRESULT. Logged with the caller (each site at most 3 times), then the original runs; its RIP-relative stack-cookie
   load at +9 becomes an absolute load in the trampoline. */
static void (*g_xfail_real)(HRESULT);
static void xfail_hook(HRESULT hr)
{
    static void *site[512];
    static volatile LONG seen[512];
    static BYTE *base;
    void *ra = __builtin_return_address(0);
    unsigned h = (unsigned)(((ULONG_PTR)ra >> 2) ^ (unsigned)hr) & 511;
    if (!base) {
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)ra, (HMODULE *)&base);
    }
    /* a colliding site restarts the slot's count: at worst a few more lines */
    if (site[h] != ra) {
        site[h] = ra;
        seen[h] = 0;
    }
    if (InterlockedIncrement(&seen[h]) <= 3) {
        slog("[xamlfail] 0x%08lX at Windows.UI.Xaml.dll+0x%llx", (unsigned long)hr,
             (unsigned long long)((BYTE *)ra - base));
    }
    g_xfail_real(hr);
}
static void wxr_hook_xaml_failures(WxrMod_ *r)
{
    static const BYTE pro[] = {0x40, 0x53, 0x48, 0x81, 0xEC, 0x00, 0x05, 0x00, 0x00, 0x48, 0x8B, 0x05};
    BYTE *f = r->base + 0x26B130, *t;
    DWORD old;
    LONG disp;
    if (r->size < 0x26B200 || memcmp(f, pro, sizeof pro)) {
        slog("[ldr] XAML failure log: unknown code, not hooked");
        return;
    }
    disp = *(LONG *)(f + 12); /* mov rax, [rip+disp] ends at f+16 */
    t = (BYTE *)VirtualAlloc(NULL, 64, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!t) {
        return;
    }
    memcpy(t, pro, 9); /* push rbx; sub rsp, 0x500 */
    t[9] = 0x48;
    t[10] = 0xB8;
    *(BYTE **)(t + 11) = f + 16 + disp;
    t[19] = 0x48;
    t[20] = 0x8B;
    /* mov rax, &cookie; mov rax, [rax] */
    t[21] = 0x00;
    t[22] = 0x49;
    t[23] = 0xBB;
    *(BYTE **)(t + 24) = f + 16;
    t[32] = 0x41;
    t[33] = 0xFF;
    /* mov r11, f+16; jmp r11 */
    t[34] = 0xE3;
    g_xfail_real = (void (*)(HRESULT))t;
    if (!VirtualProtect(f, 12, PAGE_EXECUTE_READWRITE, &old)) {
        return;
    }
    f[0] = 0x48;
    f[1] = 0xB8;
    *(void **)(f + 2) = (void *)xfail_hook;
    f[10] = 0xFF;
    /* mov rax, hook; jmp rax */
    f[11] = 0xE0;
    VirtualProtect(f, 12, old, &old);
    FlushInstructionCache(GetCurrentProcess(), f, 12);
    slog("[ldr] XAML failure log: OnFailure hooked");
}

/* generic inline hook: the first n prologue bytes (n >= 12, whole instructions, nothing RIP-relative) must equal
   `pro`; returns the trampoline that runs the original, or NULL (logged by the caller) */
static void *wxr_hook(BYTE *f, const BYTE *pro, int n, void *hook)
{
    BYTE *t;
    DWORD old;
    if (n < 12 || memcmp(f, pro, n)) {
        return NULL;
    }
    t = (BYTE *)VirtualAlloc(NULL, 64, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!t) {
        return NULL;
    }
    memcpy(t, pro, n);
    t[n] = 0x48;
    t[n + 1] = 0xB8;
    *(BYTE **)(t + n + 2) = f + n;
    t[n + 10] = 0xFF;
    /* mov rax, f+n; jmp rax */
    t[n + 11] = 0xE0;
    if (!VirtualProtect(f, 12, PAGE_EXECUTE_READWRITE, &old)) {
        return NULL;
    }
    f[0] = 0x48;
    f[1] = 0xB8;
    *(void **)(f + 2) = hook;
    f[10] = 0xFF;
    f[11] = 0xE0;
    VirtualProtect(f, 12, old, &old);
    FlushInstructionCache(GetCurrentProcess(), f, 12);
    return t;
}

/* twinapi.appcore 19041: CoreApplicationViewTitleBar::get_Height (RVA 0x18F00) asks the frame host, which does not
   exist here, and returns 0; apps that size their own title bar from it laid it out 0 high. 0 -> 32, Win10's caption
   height at 100 %. */
typedef HRESULT (*PTBH_)(void *, double *);
static PTBH_ g_tbh_real;
static HRESULT (*g_tb_visible_real)(void *, unsigned char *);
static BOOL wxr_titlebar_host_visible(void);
static void wxr_titlebar_set_extended(BOOL extended);
static HRESULT (*g_tb_extend_real)(void *, unsigned char);
static HRESULT tb_extend_hook(void *self, unsigned char extended)
{
    HRESULT result = g_tb_extend_real(self, extended);
    if (SUCCEEDED(result)) {
        wxr_titlebar_set_extended(extended != 0);
    }
    return result;
}
static HRESULT tb_visible_hook(void *self, unsigned char *out)
{
    HRESULT result = g_tb_visible_real(self, out);
    if (SUCCEEDED(result) && out && !((BYTE *)self)[0x7a] && !*out) {
        *out = wxr_titlebar_host_visible();
    }
    return result;
}
static HRESULT tb_height_hook(void *self, double *out)
{
    HRESULT hr = g_tbh_real(self, out);
    if (SUCCEEDED(hr) && out && *out <= 0.0) {
        *out = 32.0;
    }
    return hr;
}
static void wxr_fix_titlebar(WxrMod_ *r)
{
    static const BYTE pro[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xFA};
    if (r->size < 0x19000 ||
        !(g_tbh_real = (PTBH_)wxr_hook(r->base + 0x18F00, pro, sizeof pro, (void *)tb_height_hook))) {
        slog("[ldr] twinapi.appcore: title bar height not patched (unknown build)");
        return;
    }
    g_tb_visible_real = (void *)wxr_hook(r->base + 0x16860, pro, sizeof pro, (void *)tb_visible_hook);
    {
        static const BYTE extend_pro[] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x84, 0xd2,
                                          0xc6, 0x41, 0x78, 0x01, 0x0f, 0x95, 0xc2};
        if (r->size > 0x44920) {
            g_tb_extend_real =
                    (void *)wxr_hook(r->base + 0x44910, extend_pro, sizeof extend_pro, (void *)tb_extend_hook);
        }
    }
    slog("[ldr] twinapi.appcore: CoreApplicationViewTitleBar.Height 0 -> 32");
}

/* twinapi.appcore 19041: CoreApplication::RunInternal returns the last WIL failure its thread callback saw on the
   main thread while the app ran (CoreApplication+0x250) in place of the run loop's own result. Here those are logged,
   handled misses of what Win7 lacks: the token's WIN://SYSAPPID attribute (TokenSecurityAttributes, read by
   CoreRegisterWindowService: E_INVALIDARG) and the shell's view brokers (Store: full-screen broker, CLSID 228826AF
   not registered: E_NOINTERFACE). XAML's Application.Start hands it back, and .NET Native fail-fasts on it
   (0x57422211), the Store __fastfails: on every close. The load of that field at RVA 0x277F3 becomes xor eax, eax,
   so Run returns the run loop's result. */
/* twinapi.appcore 19041: CallerIdentity::GetProcessAppId(process, CoTaskMem app id) reads the token's WIN://SYSAPPID,
   which Win7 tokens lack, so CoreRegisterWindowService failed (Photos Legacy fail-fasts on it). For this process the
   package's own AUMID is returned. Hooked here only: a synthesized token attribute broke other readers (Minecraft). */
typedef HRESULT (*PGPA_)(HANDLE, WCHAR **);
static PGPA_ g_gpa_real;
static HRESULT gpa_hook(HANDLE process, WCHAR **id)
{
    HRESULT hr = g_gpa_real(process, id);
    UINT32 n = 0;
    WCHAR *s;
    if (SUCCEEDED(hr) || !id || (process != GetCurrentProcess() && GetProcessId(process) != GetCurrentProcessId()) ||
        GetCurrentApplicationUserModelId(&n, NULL) != ERROR_INSUFFICIENT_BUFFER ||
        !(s = (WCHAR *)CoTaskMemAlloc(n * sizeof(WCHAR)))) {
        return hr;
    }
    if (GetCurrentApplicationUserModelId(&n, s)) {
        CoTaskMemFree(s);
        return hr;
    }
    *id = s;
    return S_OK;
}
static void wxr_fix_app_id(WxrMod_ *r)
{
    static const BYTE pro[] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x55, 0x57, 0x41, 0x54,
                               0x41, 0x56, 0x41, 0x57};
    if (r->size < 0x29000 || !(g_gpa_real = (PGPA_)wxr_hook(r->base + 0x28CF4, pro, sizeof pro, (void *)gpa_hook))) {
        slog("[ldr] twinapi.appcore: app id not patched (unknown build)");
    }
}
static void wxr_fix_run_result(WxrMod_ *r)
{
    static const BYTE was[] = {0x48, 0x8B, 0xCE, 0xE8, 0xD5, 0x37, 0x04, 0x00, 0x8B,
                               0x86, 0x50, 0x02, 0x00, 0x00, 0x85, 0xC0, 0x0F, 0x88};
    static const BYTE now[] = {0x31, 0xC0, 0x0F, 0x1F, 0x40, 0x00}; /* xor eax, eax; 4-byte nop */
    BYTE *f = r->base + 0x277EB;
    DWORD old;
    if (r->size < 0x27900 || memcmp(f, was, sizeof was) ||
        !VirtualProtect(f + 8, sizeof now, PAGE_EXECUTE_READWRITE, &old)) {
        slog("[ldr] twinapi.appcore: Run result not patched (unknown build)");
        return;
    }
    memcpy(f + 8, now, sizeof now);
    VirtualProtect(f + 8, sizeof now, old, &old);
    FlushInstructionCache(GetCurrentProcess(), f + 8, sizeof now);
    slog("[ldr] twinapi.appcore: CoreApplication.Run returns its run loop's result");
}

/* threadpoolwinrt: WRL's inlined ActivationFactory::Release calls the module object (Module::module_) when the
   count falls to 1, NULL-checked on one branch and not on the other. Win7 detaches threadpoolwinrt (loaded later)
   before Windows.UI.Xaml, ~Module clears the pointer, and XAML's exit-time ~ThreadPoolService then releases its
   factory into the NULL (Store: access violation on every close). Each unchecked load
       48 8B 0D <module_>   mov rcx, [module_]   (after: cmp ebx, 1; jne)
   becomes a jump back to the checked load of the same function: test rcx, rcx; je out. */
static void wxr_fix_wrl_release(WxrMod_ *r)
{
    static const BYTE tail[] = {0x48, 0x85, 0xC9, 0x74}; /* after the checked load: test rcx, rcx; je */
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(r->base + ((IMAGE_DOS_HEADER *)r->base)->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    int i, n = 0;
    for (i = 0; i < nt->FileHeader.NumberOfSections; i++, s++) {
        BYTE *p, *end;
        if (!(s->Characteristics & IMAGE_SCN_MEM_EXECUTE)) {
            continue;
        }
        p = r->base + s->VirtualAddress;
        end = p + s->Misc.VirtualSize - 0x30;
        for (; p < end; p++) {
            /* checked: 48 8B 0D d32 | 48 85 C9 74 xx | EB 10 | 85 FF 75 xx | 83 FB 01 75 xx | unchecked: 48 8B 0D d32
               | 48 8B 01 48 8B 40 10 */
            BYTE *u = p + 23;
            DWORD old;
            if (p[0] != 0x48 || p[1] != 0x8B || p[2] != 0x0D || memcmp(p + 7, tail, sizeof tail) || p[12] != 0xEB ||
                p[14] != 0x85 || p[15] != 0xFF || p[16] != 0x75 || p[18] != 0x83 || p[19] != 0xFB || p[20] != 0x01 ||
                p[21] != 0x75 || u[0] != 0x48 || u[1] != 0x8B || u[2] != 0x0D || u[7] != 0x48 || u[8] != 0x8B ||
                u[9] != 0x01 || (p + 7 + *(LONG *)(p + 3)) != (u + 7 + *(LONG *)(u + 3))) {
                continue;
            }
            if (VirtualProtect(u, 2, PAGE_EXECUTE_READWRITE, &old)) {
                u[0] = 0xEB;
                u[1] = (BYTE)(p - (u + 2));
                VirtualProtect(u, 2, old, &old);
                FlushInstructionCache(GetCurrentProcess(), u, 2);
                n++;
            }
        }
    }
    slog("[ldr] threadpoolwinrt: %d factory Release sites NULL-check the WRL module", n);
}

/* Microsoft.UI.Input: InputSiteWinRT::IsPointerInputOnUIThread is asked before the input site is attached and
   answers false, which picks input-thread mode; that needs Win10's composition input sinks, so clicks were ignored.
   Forced true: the observer then emulates pointer input from the mouse messages wxrinput.inc forwards. Exact
   prologue match per build: WinAppSDK 2.5 experimental (Gallery) RVA 0x216D0, Windows App Runtime 2.7 (Notepad,
   Paint) 0x1CB00. Runtime 1.8 (App Installer) decides inline in PointerInputObserverWinRT::RuntimeClassInitialize
   from the site's input-thread object (+0xD8): the load reads NULL instead (UI-thread mode, emulation on). */
static void wxr_fix_winui_input(WxrMod_ *r)
{
    static const BYTE pro_gallery[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0xC7, 0x44, 0x24, 0x20, 0xFE,
                                       0xFF, 0xFF, 0xFF, 0x48, 0x8B, 0xD9, 0xE8, 0x8D, 0xD7, 0xFF, 0xFF, 0x84};
    static const BYTE pro_war27[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9,
                                     0xE8, 0x82, 0x14, 0x00, 0x00, 0x84, 0xC0, 0x74, 0x4B};
    /* mov rcx, [r15+0xD8]; mov eax, r13d; test rcx, rcx; sete al; mov [rdi+0x328], eax */
    static const BYTE pro_war18[] = {0x49, 0x8B, 0x8F, 0xD8, 0x00, 0x00, 0x00, 0x41, 0x8B, 0xC5, 0x48,
                                     0x85, 0xC9, 0x0F, 0x94, 0xC0, 0x89, 0x87, 0x28, 0x03, 0x00, 0x00};
    /* mov al, 1; ret */
    static const BYTE ret1[] = {0xB0, 0x01, 0xC3};
    /* xor ecx, ecx; nop dword [rax+rax] */
    static const BYTE null_rcx[] = {0x31, 0xC9, 0x0F, 0x1F, 0x44, 0x00, 0x00};
    static const struct {
        DWORD rva;
        const BYTE *pro;
        DWORD len;
        const BYTE *patch;
        DWORD plen;
        const char *what;
    } builds[] = {{0x216D0, pro_gallery, sizeof pro_gallery, ret1, sizeof ret1, "WinUI Gallery build"},
                  {0x1CB00, pro_war27, sizeof pro_war27, ret1, sizeof ret1, "Windows App Runtime 2.7"},
                  {0x4CEC4, pro_war18, sizeof pro_war18, null_rcx, sizeof null_rcx, "Windows App Runtime 1.8"}};
    unsigned i;
    DWORD old;
    for (i = 0; i < sizeof builds / sizeof builds[0]; i++) {
        BYTE *f = r->base + builds[i].rva;
        if (r->size < builds[i].rva + 0x40 || memcmp(f, builds[i].pro, builds[i].len)) {
            continue;
        }
        if (!VirtualProtect(f, builds[i].plen, PAGE_EXECUTE_READWRITE, &old)) {
            return;
        }
        memcpy(f, builds[i].patch, builds[i].plen);
        VirtualProtect(f, builds[i].plen, old, &old);
        FlushInstructionCache(GetCurrentProcess(), f, builds[i].plen);
        slog("[ldr] Microsoft.UI.Input (%s): pointer input on the UI thread (mouse input emulated)", builds[i].what);
        return;
    }
    slog("[ldr] Microsoft.UI.Input: unknown build, pointer input stays on the input thread (clicks will not work)");
}
/* every IAT slot of a WXR module that holds fn_old gets fn_new (matches by bound address: name and ordinal imports
   alike); delay-load slots count once bound (ResolveDelayLoadsFromDll first) */
static int wxr_iat_swap1(ULONGLONG *ft, void *fn_old, void *fn_new)
{
    int n = 0;
    for (; *ft; ft++) {
        DWORD old;
        if (*ft != (ULONGLONG)fn_old) {
            continue;
        }
        if (VirtualProtect(ft, sizeof *ft, PAGE_READWRITE, &old)) {
            *ft = (ULONGLONG)fn_new;
            VirtualProtect(ft, sizeof *ft, old, &old);
            n++;
        }
    }
    return n;
}
static int wxr_iat_swap(WxrMod_ *r, void *fn_old, void *fn_new)
{
    IMAGE_NT_HEADERS64 *nt = wxr_nt(r->base);
    IMAGE_DATA_DIRECTORY dd;
    IMAGE_IMPORT_DESCRIPTOR *id;
    const WXRDLY_ *dl;
    int n = 0;
    if (!nt) {
        return 0;
    }
    dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (id = (IMAGE_IMPORT_DESCRIPTOR *)(r->base + dd.VirtualAddress); dd.VirtualAddress && id->Name; id++) {
        n += wxr_iat_swap1((ULONGLONG *)(r->base + id->FirstThunk), fn_old, fn_new);
    }
    dd = nt->OptionalHeader.DataDirectory[13];
    for (dl = (const WXRDLY_ *)(r->base + dd.VirtualAddress); dd.VirtualAddress && dl->DllNameRVA; dl++) {
        n += wxr_iat_swap1((ULONGLONG *)(r->base + dl->ImportAddressTableRVA), fn_old, fn_new);
    }
    return n;
}
/* <root>\Users\<user>\AppData\Local (created): the local appdata of Win10 components whose caches would otherwise
   collide with Win7's */
static int wxr_user_localappdata(WCHAR *p)
{
    static const WCHAR *const sub[] = {L"", L"\\AppData", L"\\AppData\\Local"};
    WCHAR user[128];
    DWORD un = 128;
    int k;
    if (!GetUserNameW(user, &un)) {
        return 0;
    }
    for (k = 0; k < 3; k++) {
        _snwprintf(p, MAX_PATH, L"%ls\\Users\\%ls%ls", g_wxr_root, user, sub[k]);
        p[MAX_PATH - 1] = 0;
        CreateDirectoryW(p, NULL);
    }
    return 1;
}
/* Win10 propsys keeps its schema cache in %ProgramData%\Microsoft\Windows\Caches with Global\ objects named after
   that path, the same names Win7's propsys uses; it took Win7's cache as its own and Win10-only properties did not
   resolve. For the image's propsys only: its ProgramData is <root>\ProgramData, and its shared objects are Local\ (a
   user process may not create Global\ mappings): GetObjectNamePrefix's `and ecx, 1` -> `or ecx, 1` (19041.3803,
   bytes checked). */
static DWORD WINAPI wxr_propsys_getenv(LPCWSTR name, LPWSTR buf, DWORD n)
{
    WCHAR p[MAX_PATH];
    DWORD l;
    if (!name || lstrcmpiW(name, L"ProgramData")) {
        return GetEnvironmentVariableW(name, buf, n);
    }
    _snwprintf(p, MAX_PATH, L"%ls\\ProgramData", g_wxr_root);
    p[MAX_PATH - 1] = 0;
    l = (DWORD)lstrlenW(p);
    if (!buf || n <= l) {
        return l + 1;
    }
    lstrcpyW(buf, p);
    return l;
}
static BOOL WINAPI storage_tryenter(CRITICAL_SECTION *cs);
static int threaduse_follow_flag(BYTE *base, DWORD size, DWORD flag, const DWORD *site, int n);
/* propsys has its own copy of windows.storage's thread use detection (see storage_noaffinity): a property store used
   off its creating apartment answered RPC_E_WRONG_THREAD (StorageFolder.Path from a worker: Photos Legacy never
   scanned its libraries). As there: mode 2 objects obey the process flag, the flag is 2 (off), and a busy object is
   waited for. 19041.3636 (code bytes checked). */
static void wxr_fix_propsys_threads(WxrMod_ *r)
{
    static const DWORD use[] = {0x0D307, 0x0E798, 0x0E8B9, 0x0EC20, 0x23145, 0x27FF2, 0x2A068, 0x2AB17, 0x2AC47};
    const int want = (int)(sizeof use / sizeof use[0]);
    volatile LONG *flag = (volatile LONG *)(r->base + 0xE3C50);
    DWORD old;
    int got = threaduse_follow_flag(r->base, r->size, 0xE3C50, use, want);
    if (got != want) {
        slog("[ldr] propsys: %d of %d thread-use checks follow the process flag", got, want);
    }
    if (!got) {
        return; /* another build: the flag is elsewhere */
    }
    if (VirtualProtect((void *)flag, 4, PAGE_READWRITE, &old)) {
        *flag = 2;
        VirtualProtect((void *)flag, 4, old, &old);
    }
    wxr_iat_swap(r, (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "TryEnterCriticalSection"),
                 (void *)storage_tryenter);
}
static void wxr_fix_propsys(WxrMod_ *r)
{
    /* GetObjectNamePrefix, RVA 0x138F0 */
    static const BYTE pfx[] = {0x83, 0xE1, 0x01, 0x48, 0x8D, 0x15, 0xB2, 0xC7, 0x0A, 0x00, 0x84, 0xC9, 0x74, 0x09};
    BYTE *f = r->base + 0x138F0;
    DWORD old;
    int a, local = 0;
    if (_wcsnicmp(r->path, g_wxr_img, lstrlenW(g_wxr_img))) {
        return; /* the image's propsys only */
    }
    wxr_fix_propsys_threads(r);
    if (r->size > 0x13900 && !memcmp(f, pfx, sizeof pfx) && VirtualProtect(f, 3, PAGE_EXECUTE_READWRITE, &old)) {
        f[1] = 0xC9;
        VirtualProtect(f, 3, old, &old);
        FlushInstructionCache(GetCurrentProcess(), f, 3);
        local = 1;
    }
    if (!local) {
        slog("[ldr] propsys: unknown build, schema cache left as it is (shared with Win7's)");
        return;
    }
    a = wxr_iat_swap(r, (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetEnvironmentVariableW"),
                     (void *)wxr_propsys_getenv);
    if (GetModuleHandleA("kernelbase.dll")) {
        a += wxr_iat_swap(r, (void *)GetProcAddress(GetModuleHandleA("kernelbase.dll"), "GetEnvironmentVariableW"),
                          (void *)wxr_propsys_getenv);
    }
    slog("[ldr] propsys: own schema cache in %ls\\ProgramData, Local\\ objects (%d import(s))", g_wxr_root, a);
}
/* Win10 StructuredQuery (the AQS parser) read the compiled schema Win7's writes in local appdata, so Win10-only
   properties were unknown. Its local appdata is <root>\Users\<user>\AppData\Local, where it builds its own. */
static HRESULT WINAPI wxr_sq_profpath(DWORD type, HANDLE tok, WCHAR *buf, DWORD cch)
{
    WCHAR p[MAX_PATH];
    if (type == 8 && wxr_user_localappdata(p)) {
        if (!buf || (DWORD)lstrlenW(p) + 1 > cch) {
            return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
        }
        lstrcpyW(buf, p);
        return S_OK;
    }
    return GetBasicProfileFolderPath(type, tok, buf, cch);
}
static void wxr_fix_structuredquery(WxrMod_ *r)
{
    int n;
    if (_wcsnicmp(r->path, g_wxr_img, lstrlenW(g_wxr_img))) {
        return;
    }
    /* GetBasicProfileFolderPath is a delay import (profapi #104) */
    ResolveDelayLoadsFromDll(r->base, "profapi.dll", 0);
    n = wxr_iat_swap(r, (void *)GetBasicProfileFolderPath, (void *)wxr_sq_profpath);
    slog("[ldr] StructuredQuery: schema binary under %ls\\Users\\<user>\\AppData\\Local (%d import(s))", g_wxr_root, n);
}
/* Win10 thumbcache keeps its cache where Win7's does (%LOCALAPPDATA%\Microsoft\Windows\Explorer\thumbcache_*.db), in
   its own format: it rewrote the user's Win7 thumbnail cache. Its folder is under <root>\Users instead. */
static HRESULT WINAPI wxr_thumb_folder(HWND w, int csidl, HANDLE tok, DWORD flags, LPCWSTR sub, LPWSTR path)
{
    static const WCHAR *const dirs[] = {L"\\Microsoft", L"\\Windows", L"\\Explorer"};
    int k;
    (void)w;
    (void)tok;
    (void)flags;
    (void)csidl;
    if (!path || !sub || lstrcmpiW(sub, L"Microsoft\\Windows\\Explorer") || !wxr_user_localappdata(path)) {
        return E_ACCESSDENIED; /* never the user's own folder */
    }
    for (k = 0; k < 3 && lstrlenW(path) + lstrlenW(dirs[k]) < MAX_PATH; k++) {
        lstrcatW(path, dirs[k]);
        CreateDirectoryW(path, NULL);
    }
    return S_OK;
}
/* puts fn in the slots of the named import; names and ft are parallel thunk tables */
static int wxr_name_swap(BYTE *base, ULONGLONG *names, ULONGLONG *ft, const char *name, void *fn)
{
    int n = 0;
    for (; *names; names++, ft++) {
        DWORD old;
        if ((*names & IMAGE_ORDINAL_FLAG64) || strcmp(((IMAGE_IMPORT_BY_NAME *)(base + (DWORD)*names))->Name, name) ||
            !VirtualProtect(ft, sizeof *ft, PAGE_READWRITE, &old)) {
            continue;
        }
        *ft = (ULONGLONG)fn;
        VirtualProtect(ft, sizeof *ft, old, &old);
        n++;
    }
    return n;
}
/* EdpGetIsManaged: Win7 has no enterprise data protection. Its missing API set gave the delay load's error value,
   read as "managed", and every extraction failed with WTS_E_FAILEDEXTRACTION. */
static BOOL WINAPI wxr_edp_unmanaged(void)
{
    return FALSE;
}
/* a memory stream (at position 0) holding all of src */
static HRESULT wxr_stream_copy(IStream *src, IStream **out)
{
    IStream *c = NULL;
    LARGE_INTEGER zero;
    BYTE buf[4096];
    ULONG got, put;
    HRESULT hr;
    zero.QuadPart = 0;
    *out = NULL;
    hr = CreateStreamOnHGlobal(NULL, TRUE, &c);
    if (FAILED(hr)) {
        return hr;
    }
    hr = src->lpVtbl->Seek(src, zero, STREAM_SEEK_SET, NULL);
    while (SUCCEEDED(hr)) {
        got = 0;
        hr = src->lpVtbl->Read(src, buf, sizeof buf, &got);
        if (FAILED(hr) || !got) {
            break;
        }
        hr = c->lpVtbl->Write(c, buf, got, &put);
    }
    if (SUCCEEDED(hr)) {
        hr = c->lpVtbl->Seek(c, zero, STREAM_SEEK_SET, NULL);
    }
    if (FAILED(hr)) {
        c->lpVtbl->Release(c);
        return hr;
    }
    *out = c;
    return S_OK;
}
/* thumbcache hands a thumbnail out as a clone of its bitmap stream; Win7's ole32 stream there has no Clone
   (E_NOTIMPL), so the picture never reached the app. This replaces that function: clone, or else copy. */
static HRESULT WINAPI wxr_thumb_clone(void *unused, IStream *src, const IID *riid, void **out)
{
    IStream *c = NULL;
    LARGE_INTEGER zero;
    HRESULT hr;
    (void)unused;
    zero.QuadPart = 0;
    *out = NULL;
    hr = src->lpVtbl->Clone(src, &c);
    if (hr == E_NOTIMPL) {
        hr = wxr_stream_copy(src, &c);
    }
    if (SUCCEEDED(hr)) {
        hr = c->lpVtbl->Seek(c, zero, STREAM_SEEK_SET, NULL);
    }
    if (SUCCEEDED(hr)) {
        hr = c->lpVtbl->QueryInterface(c, riid, out);
    }
    if (c) {
        c->lpVtbl->Release(c);
    }
    return SUCCEEDED(hr) ? S_OK : hr;
}
/* shcore #1 (named via ordmap): a memory stream of the next size bytes of src. thumbcache and windows.storage hand
   thumbnails out in one; unimplemented it returned S_OK and no stream. */
__declspec(dllexport) HRESULT WINAPI SHCreateReadOnlySharedMemoryStream(IStream *src, DWORD size, REFIID riid, void **out)
{
    IStream *c = NULL;
    LARGE_INTEGER zero;
    BYTE buf[4096];
    ULONG got, put;
    HRESULT hr;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (!src) {
        return E_INVALIDARG;
    }
    zero.QuadPart = 0;
    hr = CreateStreamOnHGlobal(NULL, TRUE, &c);
    while (SUCCEEDED(hr) && size) {
        got = 0;
        hr = src->lpVtbl->Read(src, buf, size < sizeof buf ? size : (DWORD)sizeof buf, &got);
        if (SUCCEEDED(hr) && !got) {
            hr = E_FAIL; /* the source ends early */
        }
        if (SUCCEEDED(hr)) {
            hr = c->lpVtbl->Write(c, buf, got, &put);
            size -= got;
        }
    }
    if (SUCCEEDED(hr)) {
        hr = c->lpVtbl->Seek(c, zero, STREAM_SEEK_SET, NULL);
    }
    if (SUCCEEDED(hr)) {
        hr = c->lpVtbl->QueryInterface(c, riid, out);
    }
    if (c) {
        c->lpVtbl->Release(c);
    }
    return hr;
}
/* 19041: thumbcache's clone function (wxr_thumb_clone replaces it) at RVA 0x3FC4, prologue checked */
static int wxr_patch_thumb_clone(WxrMod_ *r)
{
    static const BYTE was[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x30};
    BYTE jmp[sizeof was] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0}; /* mov rax, fn; jmp rax */
    void *fn = (void *)wxr_thumb_clone;
    BYTE *p = r->base + 0x3FC4;
    DWORD old;
    if (r->size < 0x4000 || memcmp(p, was, sizeof was) || !VirtualProtect(p, sizeof jmp, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    memcpy(jmp + 2, &fn, sizeof fn);
    memcpy(p, jmp, sizeof jmp);
    VirtualProtect(p, sizeof jmp, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, sizeof jmp);
    return 1;
}
__declspec(dllexport) HRESULT WINAPI CreateRandomAccessStreamOverStream(IStream *s, int opts, REFIID iid, void **o);
static void wxr_fix_thumbcache(WxrMod_ *r)
{
    static const char *const fn = "SHGetFolderPathAndSubDirW";
    IMAGE_NT_HEADERS64 *nt = wxr_nt(r->base);
    IMAGE_DATA_DIRECTORY dd;
    IMAGE_IMPORT_DESCRIPTOR *id;
    const WXRDLY_ *dl;
    int n = 0, edp = 0, streams = 0;
    if (!nt || _wcsnicmp(r->path, g_wxr_img, lstrlenW(g_wxr_img))) {
        return;
    }
    dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (id = (IMAGE_IMPORT_DESCRIPTOR *)(r->base + dd.VirtualAddress); dd.VirtualAddress && id->Name; id++) {
        if (id->OriginalFirstThunk) {
            n += wxr_name_swap(r->base, (ULONGLONG *)(r->base + id->OriginalFirstThunk),
                               (ULONGLONG *)(r->base + id->FirstThunk), fn, (void *)wxr_thumb_folder);
            /* the stream shcore wraps for the app: this one fails (E_INVALIDARG), the layer's works */
            streams += wxr_name_swap(r->base, (ULONGLONG *)(r->base + id->OriginalFirstThunk),
                                     (ULONGLONG *)(r->base + id->FirstThunk),
                                     "CreateRandomAccessStreamOverStream", (void *)CreateRandomAccessStreamOverStream);
        }
    }
    dd = nt->OptionalHeader.DataDirectory[13];
    for (dl = (const WXRDLY_ *)(r->base + dd.VirtualAddress); dd.VirtualAddress && dl->DllNameRVA; dl++) {
        n += wxr_name_swap(r->base, (ULONGLONG *)(r->base + dl->ImportNameTableRVA),
                           (ULONGLONG *)(r->base + dl->ImportAddressTableRVA), fn, (void *)wxr_thumb_folder);
        edp += wxr_name_swap(r->base, (ULONGLONG *)(r->base + dl->ImportNameTableRVA),
                             (ULONGLONG *)(r->base + dl->ImportAddressTableRVA), "EdpGetIsManaged",
                             (void *)wxr_edp_unmanaged);
    }
    if (!wxr_patch_thumb_clone(r)) {
        slog("[ldr] thumbcache: unknown build, stream clone left as it is");
    }
    slog("[ldr] thumbcache: own cache under %ls\\Users\\<user>\\AppData\\Local (%d import(s), %d EDP, %d stream)", g_wxr_root, n, edp, streams);
}
/* Windows.Devices.Custom (Media Player's CD access): logs device opens and IOCTLs - the first 60 calls, then
   failures other than pending I/O, and every open and cancel */
static BOOL WINAPI wxr_cd_ioctl(HANDLE h, DWORD code, void *in, DWORD nin, void *out, DWORD nout, DWORD *ret,
                                OVERLAPPED *ov)
{
    static volatile LONG n;
    BOOL ok = DeviceIoControl(h, code, in, nin, out, nout, ret, ov);
    DWORD le = GetLastError();
    LONG k = InterlockedIncrement(&n);
    if (k <= 60 || (!ok && le != ERROR_IO_PENDING)) {
        slog("[cdio] #%ld IOCTL 0x%08lX in %lu out %lu -> %d err %lu", k, code, nin, nout, ok, ok ? 0 : le);
    }
    SetLastError(le);
    return ok;
}
static HANDLE WINAPI wxr_cd_open(LPCWSTR p, DWORD acc, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD fl,
                                 HANDLE t)
{
    HANDLE h = CreateFileW(p, acc, share, sa, disp, fl, t);
    DWORD le = GetLastError();
    slog("[cdio] open %ls access 0x%lX share 0x%lX flags 0x%lX -> %p err %lu", p ? p : L"(null)", acc, share, fl,
         (void *)h, h == INVALID_HANDLE_VALUE ? le : 0);
    SetLastError(le);
    return h;
}
static BOOL WINAPI wxr_cd_cancel(HANDLE h, OVERLAPPED *ov)
{
    BOOL ok = CancelIoEx(h, ov);
    DWORD le = GetLastError();
    slog("[cdio] CancelIoEx -> %d err %lu", ok, ok ? 0 : le);
    SetLastError(le);
    return ok;
}
typedef void(WINAPI *PCDCB_)(void *, void *, void *, ULONG, ULONG_PTR, void *);
static PCDCB_ g_cd_cb;
/* CustomDeviceServer::ThreadpoolCallback */
static void WINAPI wxr_cd_done(void *inst, void *ctx, void *ov, ULONG res, ULONG_PTR bytes, void *io)
{
    static volatile LONG n;
    LONG k = InterlockedIncrement(&n);
    if (k <= 60 || res) {
        slog("[cdio] completion #%ld result %lu bytes %Iu", k, res, bytes);
    }
    g_cd_cb(inst, ctx, ov, res, bytes, io);
}
static void wxr_fix_customdevice(WxrMod_ *r)
{
    static const char *const mods[2] = {"kernel32.dll", "kernelbase.dll"};
    int a = 0, b = 0, c = 0, k;
    /* 19041.3803, RVA 0x1290 */
    static const BYTE pro[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x41, 0x8B, 0x40, 0x20};
    if (r->size > 0x1300) {
        g_cd_cb = (PCDCB_)wxr_hook(r->base + 0x1290, pro, sizeof pro, (void *)wxr_cd_done);
    }
    slog("[ldr] Windows.Devices.Custom: completion callback %s", g_cd_cb ? "logged" : "not hooked (unknown build)");
    for (k = 0; k < 2; k++) {
        HMODULE m = GetModuleHandleA(mods[k]);
        if (!m) {
            continue;
        }
        a += wxr_iat_swap(r, (void *)GetProcAddress(m, "DeviceIoControl"), (void *)wxr_cd_ioctl);
        c += wxr_iat_swap(r, (void *)GetProcAddress(m, "CancelIoEx"), (void *)wxr_cd_cancel);
    }
    b = wxr_iat_swap(r, (void *)CreateFileW, (void *)wxr_cd_open); /* the layer's (forced) CreateFileW */
    slog("[ldr] Windows.Devices.Custom: device I/O logged (%d/%d/%d import(s))", a, b, c);
}
/* CoreMessaging 19041 schedules its lowest-priority work with SetTimer(adapter, 1, 0) (helper at RVA 0x137C4). Win7
   delivers it at the next timer tick, 10-16 ms later, one item per round (Calculator's mode switch took 4-5 s). The
   zero-elapse request is noted here and the pump (CoMsgWaitInProcessEvents) posts the WM_TIMER as soon as nothing
   else is queued, paced so that rounds with nothing to do go back to the real timer (CmPace in wxrpump.inc). */
WXR_THREAD_VAR(HWND, t_cmzero)
#define t_cmzero (*t_cmzero_ptr())
typedef UINT_PTR (*PCMST_)(HWND, UINT);
/* the one place in a module's executable sections where pro occurs, or NULL (none, or more than one) */
static BYTE *wxr_find_unique(WxrMod_ *r, const BYTE *pro, DWORD n)
{
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(r->base + ((IMAGE_DOS_HEADER *)r->base)->e_lfanew);
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    BYTE *hit = NULL;
    WORD i;
    for (i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
        BYTE *p, *end;
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) || sec->VirtualAddress + sec->Misc.VirtualSize > r->size ||
            sec->Misc.VirtualSize < n) {
            continue;
        }
        end = r->base + sec->VirtualAddress + sec->Misc.VirtualSize - n;
        for (p = r->base + sec->VirtualAddress; p <= end; p++) {
            if (*p == pro[0] && !memcmp(p, pro, n)) {
                if (hit) {
                    return NULL;
                }
                hit = p;
            }
        }
    }
    return hit;
}
/* the same SetTimer(hwnd, 1, elapse) wrapper in Windows 10's CoreMessaging (UWP) and in the Windows App SDK's
   CoreMessagingXP (WinUI 3: App Installer stayed on "Loading..." and redrew only on input or a move without it); found
   by its prologue, as its place differs per build. Each module has its own trampoline. */
static PCMST_ g_cm_settimer, g_cmxp_settimer;
static UINT_PTR wxr_cm_settimer(HWND h, UINT el)
{
    t_cmzero = el ? NULL : h;
    return g_cm_settimer(h, el);
}
static UINT_PTR wxr_cmxp_settimer(HWND h, UINT el)
{
    t_cmzero = el ? NULL : h;
    return g_cmxp_settimer(h, el);
}
static void wxr_fix_coremessaging(WxrMod_ *r, int xp)
{
    /* sub rsp, 28h; xor r9d, r9d; mov r8d, edx; lea edx, [r9+1] (then call SetTimer) */
    static const BYTE pro[] = {0x48, 0x83, 0xEC, 0x28, 0x45, 0x33, 0xC9, 0x44, 0x8B, 0xC2, 0x41, 0x8D, 0x51, 0x01};
    PCMST_ *tramp = xp ? &g_cmxp_settimer : &g_cm_settimer;
    BYTE *f;
    if (!*tramp && (f = wxr_find_unique(r, pro, sizeof pro))) {
        *tramp = (PCMST_)wxr_hook(f, pro, sizeof pro, xp ? (void *)wxr_cmxp_settimer : (void *)wxr_cm_settimer);
    }
    slog("[ldr] %s: zero-delay dispatch timer %s", xp ? "CoreMessagingXP" : "CoreMessaging",
         *tramp ? "run by the pump" : "not hooked (unknown build)");
}
/* Windows.UI's CKeyEventArgs::Initialize starts every key event with Handled = true. On the CoreWindow's own key path
   (no input redirection object from Windows 10's input host, as here) nothing clears it, so CoreWindow.KeyDown/KeyUp
   handlers that check args.Handled first ignored every key: Calculator's Backspace, Enter, Ctrl+C/V. Found by the
   function's whole body; the patch makes Handled start false. */
static void wxr_fix_key_handled(WxrMod_ *r)
{
    /* mov eax,[r8+8]; movsd xmm0,[r8]; movsd [rcx+2Ch],xmm0; mov [rcx+34h],eax; xor eax,eax;
       mov byte [rcx+38h],1; mov [rcx+28h],edx; ret */
    static const BYTE body[] = {0x41, 0x8B, 0x40, 0x08, 0xF2, 0x41, 0x0F, 0x10, 0x00, 0xF2, 0x0F, 0x11, 0x41, 0x2C,
                                0x89, 0x41, 0x34, 0x33, 0xC0, 0xC6, 0x41, 0x38, 0x01, 0x89, 0x51, 0x28, 0xC3};
    BYTE *f = wxr_find_unique(r, body, sizeof body);
    DWORD old;
    if (f && VirtualProtect(f + 22, 1, PAGE_EXECUTE_READWRITE, &old)) {
        f[22] = 0;
        VirtualProtect(f + 22, 1, old, &old);
        FlushInstructionCache(GetCurrentProcess(), f + 22, 1);
    }
    slog("[ldr] Windows.UI: key events start unhandled %s", f ? "(patched)" : "- not patched (unknown build)");
}
/* module fixups that used to be file patches or fixed-address code elsewhere */
static void wxr_fixups(WxrMod_ *r)
{
    const WCHAR *n = r->path, *p;
    for (p = r->path; *p; p++) {
        if (*p == L'\\' || *p == L'/') {
            n = p + 1;
        }
    }
    if (!lstrcmpiW(n, L"Windows.UI.Xaml.dll")) {
        wxr_fix_alphamask(r);
        wxr_hook_xaml_failures(r);
    } else if (!lstrcmpiW(n, L"twinapi.appcore.dll")) {
        wxr_fix_titlebar(r);
        wxr_fix_run_result(r);
        wxr_fix_app_id(r);
    } else if (!lstrcmpiW(n, L"Windows.UI.dll")) {
        wxr_fix_key_handled(r);
    } else if (!lstrcmpiW(n, L"threadpoolwinrt.dll")) {
        wxr_fix_wrl_release(r);
    } else if (!lstrcmpiW(n, L"CoreMessaging.dll") || !lstrcmpiW(n, L"CoreMessagingXP.dll")) {
        wxr_fix_coremessaging(r, !lstrcmpiW(n, L"CoreMessagingXP.dll"));
    } else if (!lstrcmpiW(n, L"Microsoft.UI.Input.dll")) {
        wxr_fix_winui_input(r);
    } else if (!lstrcmpiW(n, L"propsys.dll")) {
        wxr_fix_propsys(r);
    } else if (!lstrcmpiW(n, L"windows.storage.dll") && !_wcsnicmp(r->path, g_wxr_img, lstrlenW(g_wxr_img))) {
        storage_noaffinity((HMODULE)r->base);
    } else if (!lstrcmpiW(n, L"thumbcache.dll")) {
        wxr_fix_thumbcache(r);
    } else if (!lstrcmpiW(n, L"StructuredQuery.dll")) {
        wxr_fix_structuredquery(r);
    } else if (!lstrcmpiW(n, L"Windows.Devices.Custom.dll") && GetEnvironmentVariableA("WXR_CDIOLOG", NULL, 0)) {
        wxr_fix_customdevice(r);
    }
}

