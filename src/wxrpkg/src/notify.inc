/* notify.inc - tells running apps that a package was installed or removed (PackageCatalog's events). Included by wxrpkg.c.
   Each listener has a queue key; the layer's wxrpkgnotify.inc makes and reads them. A notification is
     <event><package full name>|<package type>|<percent>|<HRESULT>|<activity id>|<other package>|<its type>|
   event: C/D installing, G/H uninstalling (the second letter: complete). Windows also has A/B staging, E/F updating, I
   status changed, J/K content groups; not sent here. type: 1 main, 2 framework, 4 resource. */
#define NOTIFY_KEY L"Software\\WXR\\Machine\\Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Deployment\\Package\\*"
static int notify_listener_gone(HKEY k)
{
    DWORD pid = 0, cb = sizeof pid;
    ULONGLONG started = 0;
    FILETIME start, x;
    HANDLE p;
    int gone = 1;
    RegGetValueW(k, NULL, L"Pid", RRF_RT_REG_DWORD, NULL, &pid, &cb);
    cb = sizeof started;
    RegGetValueW(k, NULL, L"Started", RRF_RT_REG_QWORD, NULL, &started, &cb);
    p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) {
        return GetLastError() == ERROR_INVALID_PARAMETER; /* no such process; any other error: it may be running */
    }
    if (WaitForSingleObject(p, 0) != WAIT_OBJECT_0 && GetProcessTimes(p, &start, &x, &x, &x)) {
        gone = memcmp(&start, &started, sizeof start) != 0; /* the id was given to a newer process */
    }
    CloseHandle(p);
    return gone;
}
static void notify_packages(WCHAR event, const WCHAR *full, int type)
{
    HKEY all, user, k;
    WCHAR sid[200], id[100], text[600], name[32], g[64] = L"", root[MAX_PATH];
    GUID activity;
    DWORD i, j, n, cb;
    HANDLE lock;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, NOTIFY_KEY, 0, KEY_READ, &all) != ERROR_SUCCESS) {
        return; /* nobody has listened yet */
    }
    if (FAILED(CoCreateGuid(&activity)) || !StringFromGUID2(&activity, g, 64)) {
        RegCloseKey(all);
        return;
    }
    g[37] = 0;  /* without the braces */
    _wcslwr(g); /* Windows' parser takes lower-case digits only */
    _snwprintf(text, 600, L"%c%ls|%d|%d|0|%ls|0|0|", event, full, type, event == 'D' || event == 'H' ? 100 : 0, g + 1);
    text[599] = 0;
    lock = CreateMutexW(NULL, FALSE, L"Local\\wxrpkg-notify");
    if (lock) {
        WaitForSingleObject(lock, 5000);
    }
    for (i = 0; n = 200, RegEnumKeyExW(all, i, sid, &n, NULL, NULL, NULL, NULL) == ERROR_SUCCESS; i++) {
        if (RegOpenKeyExW(all, sid, 0, KEY_ALL_ACCESS, &user) != ERROR_SUCCESS) {
            continue;
        }
        for (j = 0; n = 100, RegEnumKeyExW(user, j, id, &n, NULL, NULL, NULL, NULL) == ERROR_SUCCESS; j++) {
            ULONGLONG version = 0;
            if (RegOpenKeyExW(user, id, 0, KEY_ALL_ACCESS, &k) != ERROR_SUCCESS) {
                continue;
            }
            if (notify_listener_gone(k)) {
                RegCloseKey(k);
                if (RegDeleteKeyW(user, id) == ERROR_SUCCESS) {
                    j--;
                }
                continue;
            }
            root[0] = 0;
            cb = sizeof root;
            RegGetValueW(k, NULL, L"Root", RRF_RT_REG_SZ, NULL, root, &cb);
            if (!root[0] || !_wcsicmp(root, g_root)) {
                cb = sizeof version;
                RegGetValueW(k, NULL, L"Version", RRF_RT_REG_QWORD, NULL, &version, &cb);
                version++;
                _snwprintf(name, 32, L"#%016I64x", version);
                RegSetValueExW(k, name, 0, REG_SZ, (const BYTE *)text, (DWORD)(wcslen(text) + 1) * sizeof(WCHAR));
                RegSetValueExW(k, L"Version", 0, REG_QWORD, (const BYTE *)&version, sizeof version);
            }
            RegCloseKey(k);
        }
        RegCloseKey(user);
    }
    if (lock) {
        ReleaseMutex(lock);
        CloseHandle(lock);
    }
    RegCloseKey(all);
}
