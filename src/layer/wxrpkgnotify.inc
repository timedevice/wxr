/* wxrpkgnotify.inc - package notifications (PackageCatalog's events). Included by wxrsys.c.
   Windows.ApplicationModel.dll's PackageCatalog has one queue per listener under HKLM\<DEPLOY_KEY>\<type>\<filter>\<user
   SID>\<listener id>: it watches the key, and when its "Version" has grown it asks AppXDeploymentClient.dll for the waiting
   notifications. That DLL only passes the call on to the AppX deployment service, which is wxrpkg here. So the client's
   functions (named by data\ordmap\appxdeploymentclient.txt) work on the queue directly: the key is in the per-user machine
   overlay (WxrRegOpenKeyExW finds it there), wxrpkg adds the notifications (notify.inc there has their format), one value
   each, named by its version. */
#define DEPLOY_KEY L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Deployment"
static int pkgn_path(WCHAR *p, size_t cch, LPCWSTR type, LPCWSTR sid, LPCWSTR id, LPCWSTR filter)
{
    int n = type && sid && id && filter
                ? _snwprintf(p, cch, L"Software\\WXR\\Machine\\" DEPLOY_KEY L"\\%ls\\%ls\\%ls\\%ls", type, filter, sid, id)
                : -1;
    return n > 0 && (size_t)n < cch;
}
__declspec(dllexport) HRESULT WINAPI RegisterNotificationForUser(LPCWSTR type, LPCWSTR sid, LPCWSTR id, LPCWSTR filter,
                                                                 int all_users)
{
    WCHAR p[512], root[MAX_PATH] = L"";
    HKEY k;
    LONG r;
    ULONGLONG version = 0;
    FILETIME start, x;
    DWORD pid = GetCurrentProcessId();
    (void)all_users;
    if (!pkgn_path(p, 512, type, sid, id, filter)) {
        return E_INVALIDARG;
    }
    r = RegCreateKeyExW(HKEY_CURRENT_USER, p, 0, NULL, REG_OPTION_VOLATILE, KEY_ALL_ACCESS, NULL, &k, NULL);
    if (r == ERROR_CHILD_MUST_BE_VOLATILE || r == ERROR_SUCCESS) {
        slog("[pkgn] listener %ls %ls %ls -> %ld", type, filter, id, r);
    }
    if (r != ERROR_SUCCESS) {
        return HRESULT_FROM_WIN32(r);
    }
    /* who listens: wxrpkg skips other roots' listeners and drops those whose process has ended */
    GetProcessTimes(GetCurrentProcess(), &start, &x, &x, &x);
    GetEnvironmentVariableW(L"WXR_ROOT", root, MAX_PATH);
    RegSetValueExW(k, L"Root", 0, REG_SZ, (const BYTE *)root, (lstrlenW(root) + 1) * sizeof(WCHAR));
    RegSetValueExW(k, L"Pid", 0, REG_DWORD, (const BYTE *)&pid, sizeof pid);
    RegSetValueExW(k, L"Started", 0, REG_QWORD, (const BYTE *)&start, sizeof start);
    r = RegSetValueExW(k, L"Version", 0, REG_QWORD, (const BYTE *)&version, sizeof version);
    RegCloseKey(k);
    return HRESULT_FROM_WIN32(r);
}
__declspec(dllexport) HRESULT WINAPI UnregisterNotificationForUser(LPCWSTR type, LPCWSTR sid, LPCWSTR id, LPCWSTR filter,
                                                                   int all_users)
{
    WCHAR p[512];
    (void)all_users;
    if (!pkgn_path(p, 512, type, sid, id, filter)) {
        return E_INVALIDARG;
    }
    return HRESULT_FROM_WIN32(RegDeleteKeyW(HKEY_CURRENT_USER, p));
}
/* the oldest waiting notification, taken off the queue; *len counts its terminating 0, and 0 means none is left */
__declspec(dllexport) HRESULT WINAPI GetNotificationPayloadForUser(LPCWSTR type, LPCWSTR sid, LPCWSTR id, LPCWSTR filter,
                                                                   int all_users, DWORD cch, LPWSTR buf, DWORD *len)
{
    WCHAR p[512], name[64], first[64] = L"";
    HKEY k;
    LONG r;
    DWORD i, n, t, cb = cch * sizeof(WCHAR);
    (void)all_users;
    if (!buf || !cch || !len || !pkgn_path(p, 512, type, sid, id, filter)) {
        return E_INVALIDARG;
    }
    *len = 0;
    r = RegOpenKeyExW(HKEY_CURRENT_USER, p, 0, KEY_ALL_ACCESS, &k);
    if (r != ERROR_SUCCESS) {
        return HRESULT_FROM_WIN32(r);
    }
    for (i = 0; n = 64, (r = RegEnumValueW(k, i, name, &n, NULL, &t, NULL, NULL)) != ERROR_NO_MORE_ITEMS; i++) {
        if (r == ERROR_SUCCESS && name[0] == '#' && t == REG_SZ && (!first[0] || lstrcmpW(name, first) < 0)) {
            lstrcpyW(first, name);
        }
    }
    r = ERROR_SUCCESS;
    if (first[0]) {
        r = RegGetValueW(k, NULL, first, RRF_RT_REG_SZ, NULL, buf, &cb);
        RegDeleteValueW(k, first); /* one that cannot be read would block the queue */
        if (r == ERROR_SUCCESS) {
            *len = cb / sizeof(WCHAR);
            slog("[pkgn] %ls", buf);
        }
    }
    RegCloseKey(k);
    return HRESULT_FROM_WIN32(r);
}
/* n capability names; has[i] = the caller holds names[i]; *unrestricted = the caller is no AppContainer, so none is needed.
   No process here is one. Unanswered, PackageCatalog refused its callers' event handlers. */
__declspec(dllexport) HRESULT WINAPI CheckComCallerHasCapabilities(UINT32 n, const LPCWSTR *names, BOOL *has,
                                                                   BOOL *unrestricted)
{
    UINT32 i;
    (void)names;
    for (i = 0; has && i < n; i++) {
        has[i] = TRUE;
    }
    if (unrestricted) {
        *unrestricted = TRUE;
    }
    return S_OK;
}
