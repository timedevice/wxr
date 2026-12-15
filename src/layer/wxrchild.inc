/* wxrchild.inc - packaged exes a WXR app starts itself get the layer too. Included by wxrsys.c (after wxrldr.inc).
   Without the broker in between, a child started from <root>\WindowsApps runs bare: Win10 imports on Win7, no
   package identity. Notepad 11 relaunches itself with CreateProcessAsUserW (its own token, its own environment
   block) and quits; the child died unseen. Here such a child is created suspended, its imports are replaced by the
   layer exactly as the broker does (wxrlaunch.inc), and the WXR variables (WXR_LOADER, WXR_ROOT, WXR_PACKAGE_STORE,
   PATH) are carried into an environment block the caller passes. */
#define WXR_OUT(...) slog(__VA_ARGS__)
#include "../launcher/wxrlaunch.inc"

/* the exe a CreateProcess call starts: lpApplicationName, else the first token of the command line */
static void child_target(LPCWSTR app, LPCWSTR cmd, WCHAR *out, int cap)
{
    const WCHAR *s, *e;
    int n;
    out[0] = 0;
    if (app && *app) {
        lstrcpynW(out, app, cap);
        return;
    }
    if (!cmd) {
        return;
    }
    for (s = cmd; *s == L' ' || *s == L'\t'; s++)
        ;
    if (*s == L'"') {
        s++;
        e = wcschr(s, L'"');
        if (!e) {
            e = s + lstrlenW(s);
        }
    } else {
        e = s;
        while (*e && *e != L' ' && *e != L'\t') {
            e++;
        }
    }
    n = (int)(e - s);
    if (n >= cap) {
        n = cap - 1;
    }
    memcpy(out, s, n * sizeof(WCHAR));
    out[n] = 0;
}
static int child_is_packaged(const WCHAR *exe)
{
    WCHAR store[MAX_PATH];
    int n;
    if (!g_wxr_on || !g_wxr_root[0] || !exe[0]) {
        return 0;
    }
    n = _snwprintf(store, MAX_PATH, L"%ls\\WindowsApps\\", g_wxr_root);
    if (n <= 0) {
        return 0;
    }
    return !_wcsnicmp(exe, store, n);
}
/* can this system (Win7, plus VxKex when this process runs under it - children inherit it) bind the exe's static
   imports? An x64 exe with a named import nobody exports dies in the loader with 0xC0000139 before its first
   instruction. The Claude app's Claude Code CLI (downloaded to %APPDATA%) imports kernel32!GetAppContainerNamedObjectPath;
   on Windows 10 it would run in the package's context, here it gets the layer, whose loader binds it. Delay imports
   are left out: they fail later, one call at a time. why: the first missing import. */
static int child_needs_layer(const WCHAR *exe, char *why, int cap)
{
    static const char *const kx[] = {"kxbase.dll", "kxnt.dll",  "kxcryp.dll", "kxcom.dll", "kxadvapi.dll",
                                     "kxnet.dll",  "kxuser.dll", "kxdx.dll",   "kxmi.dll",  0};
    static HMODULE(WINAPI * sys_load)(LPCSTR, HANDLE, DWORD);
    HANDLE f, map;
    const BYTE *b;
    DWORD size;
    int need = 0;
    why[0] = 0;
    if (!g_wxr_on || !exe[0] || child_is_packaged(exe)) {
        return 0;
    }
    f = CreateFileW(exe, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        return 0;
    }
    size = GetFileSize(f, NULL);
    map = size > 0x400 ? CreateFileMappingA(f, NULL, PAGE_READONLY, 0, 0, NULL) : NULL;
    CloseHandle(f);
    if (!map) {
        return 0;
    }
    b = (const BYTE *)MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0);
    CloseHandle(map);
    if (!b) {
        return 0;
    }
#define CHILD_IN(o, n) ((DWORD)(o) < size && (DWORD)(n) <= size - (DWORD)(o))
    {
        const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)b;
        const IMAGE_NT_HEADERS64 *nt;
        const IMAGE_SECTION_HEADER *sec;
        const IMAGE_IMPORT_DESCRIPTOR *d;
        DWORD irva, ioff = 0;
        int ns;
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || !CHILD_IN(dos->e_lfanew, sizeof *nt)) {
            goto done;
        }
        nt = (const IMAGE_NT_HEADERS64 *)(b + dos->e_lfanew);
        /* only what this layer can be injected into: x64 */
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
            nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
            nt->OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_IMPORT) {
            goto done;
        }
        irva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
        sec = IMAGE_FIRST_SECTION(nt);
        ns = nt->FileHeader.NumberOfSections;
        if (!irva || !CHILD_IN((const BYTE *)sec - b, ns * sizeof *sec)) {
            goto done;
        }
/* rva -> file offset (0: not in a section) */
#define CHILD_OFF(rva, out)                                                                                           \
    do {                                                                                                              \
        int s_;                                                                                                       \
        (out) = 0;                                                                                                    \
        for (s_ = 0; s_ < ns; s_++) {                                                                                 \
            if ((rva) >= sec[s_].VirtualAddress && (rva) < sec[s_].VirtualAddress + sec[s_].SizeOfRawData) {        \
                (out) = (rva) - sec[s_].VirtualAddress + sec[s_].PointerToRawData;                                  \
                break;                                                                                                \
            }                                                                                                         \
        }                                                                                                             \
    } while (0)
        CHILD_OFF(irva, ioff);
        for (d = (const IMAGE_IMPORT_DESCRIPTOR *)(b + ioff); ioff && CHILD_IN((const BYTE *)d - b, sizeof *d) &&
                                                               d->Name && !need;
             d++) {
            DWORD noff, toff;
            const char *dll;
            const ULONGLONG *t;
            HMODULE m;
            CHILD_OFF(d->Name, noff);
            CHILD_OFF(d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk, toff);
            if (!noff || !toff || !CHILD_IN(noff, 1)) {
                continue;
            }
            dll = (const char *)(b + noff);
            /* the system's view, not the layer's binding rules (its LoadLibraryExA). A DLL the system cannot load
               at all is the loader's own error (0xC0000135), not this one's. */
            if (!sys_load) {
                sys_load = (HMODULE(WINAPI *)(LPCSTR, HANDLE, DWORD))GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                                                  "LoadLibraryExA");
            }
            if (!(m = GetModuleHandleA(dll)) && !(m = sys_load(dll, NULL, DONT_RESOLVE_DLL_REFERENCES))) {
                continue;
            }
            for (t = (const ULONGLONG *)(b + toff); CHILD_IN((const BYTE *)t - b, 8) && *t && !need; t++) {
                DWORD hoff;
                const char *fn;
                int k, found;
                if (*t & IMAGE_ORDINAL_FLAG64) {
                    continue;
                }
                CHILD_OFF((DWORD)*t + 2, hoff);
                if (!hoff || !CHILD_IN(hoff, 1)) {
                    continue;
                }
                fn = (const char *)(b + hoff);
                found = GetProcAddress(m, fn) != NULL;
                for (k = 0; !found && kx[k]; k++) {
                    HMODULE x = GetModuleHandleA(kx[k]);
                    found = x && GetProcAddress(x, fn);
                }
                if (!found) {
                    _snprintf(why, cap, "%s!%s", dll, fn);
                    why[cap - 1] = 0;
                    need = 1;
                }
            }
        }
#undef CHILD_OFF
    }
#undef CHILD_IN
done:
    UnmapViewOfFile(b);
    return need;
}
/* a copy of a Unicode environment block with this process's WXR variables (and PATH) in place of the block's own */
static WCHAR *child_env(const WCHAR *env)
{
    static const WCHAR *const keys[] = {L"PATH", L"WXR_LOADER", L"WXR_ROOT", L"WXR_PACKAGE_STORE", 0};
    WCHAR *blk, *w;
    const WCHAR *p;
    SIZE_T total = 0, cap;
    int k;
    for (p = env; *p; p += lstrlenW(p) + 1) {
        total += lstrlenW(p) + 1;
    }
    cap = total + 4 * 32768 + 2;
    blk = (WCHAR *)HeapAlloc(GetProcessHeap(), 0, cap * sizeof(WCHAR));
    if (!blk) {
        return NULL;
    }
    w = blk;
    for (p = env; *p; p += lstrlenW(p) + 1) {
        int skip = 0;
        for (k = 0; keys[k]; k++) {
            int kl = lstrlenW(keys[k]);
            if (!_wcsnicmp(p, keys[k], kl) && p[kl] == L'=') {
                skip = 1;
            }
        }
        if (!skip) {
            int l = lstrlenW(p) + 1;
            memcpy(w, p, l * sizeof(WCHAR));
            w += l;
        }
    }
    for (k = 0; keys[k]; k++) {
        int kl = lstrlenW(keys[k]);
        DWORD vl;
        memcpy(w, keys[k], kl * sizeof(WCHAR));
        w[kl] = L'=';
        vl = GetEnvironmentVariableW(keys[k], w + kl + 1, 32767);
        /* not set here: left out */
        if (!vl || vl >= 32767) {
            continue;
        }
        w += kl + 1 + vl + 1;
    }
    *w = 0;
    return blk;
}

typedef BOOL(WINAPI *ChildCreate)(HANDLE, LPCWSTR, LPWSTR, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD,
                                  LPVOID, LPCWSTR, LPSTARTUPINFOW, LPPROCESS_INFORMATION);
/* kernel32's CreateProcessW in CreateProcessAsUserW's shape (tok unused) */
static BOOL WINAPI child_cpw(HANDLE tok, LPCWSTR app, LPWSTR cmd, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta,
                             BOOL inh, DWORD fl, LPVOID env, LPCWSTR dir, LPSTARTUPINFOW si, LPPROCESS_INFORMATION pi)
{
    static BOOL(WINAPI * f)(LPCWSTR, LPWSTR, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD, LPVOID, LPCWSTR,
                            LPSTARTUPINFOW, LPPROCESS_INFORMATION);
    (void)tok;
    if (!f) {
        f = (BOOL(WINAPI *)(LPCWSTR, LPWSTR, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD, LPVOID, LPCWSTR,
                            LPSTARTUPINFOW, LPPROCESS_INFORMATION))GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                                                  "CreateProcessW");
    }
    if (!f) {
        SetLastError(ERROR_PROC_NOT_FOUND);
        return FALSE;
    }
    return f(app, cmd, pa, ta, inh, fl, env, dir, si, pi);
}
/* a child that gets the layer: a packaged exe (any), or one the system cannot start on its own (child_needs_layer).
   Created suspended, the layer attached, the WXR variables carried into a caller's environment block. */
static BOOL child_create(ChildCreate f, const char *api, HANDLE tok, LPCWSTR app, LPWSTR cmd, LPSECURITY_ATTRIBUTES pa,
                         LPSECURITY_ATTRIBUTES ta, BOOL inh, DWORD fl, LPVOID env, LPCWSTR dir, LPSTARTUPINFOW si,
                         LPPROCESS_INFORMATION pi)
{
    WCHAR exe[MAX_PATH], full[MAX_PATH];
    WCHAR *nenv = NULL;
    char dll[MAX_PATH + 16], why[200] = "";
    int packaged;
    BOOL ok;
    DWORD le;
    child_target(app, cmd, exe, MAX_PATH);
    /* a bare name ("git"): the file CreateProcess would find (the child's own directory rules aside) */
    if (exe[0] && !wcschr(exe, L'\\') && SearchPathW(NULL, exe, L".exe", MAX_PATH, full, NULL)) {
        lstrcpynW(exe, full, MAX_PATH);
    }
    packaged = child_is_packaged(exe);
    if (!packaged && !child_needs_layer(exe, why, sizeof why)) {
        return f(tok, app, cmd, pa, ta, inh, fl, env, dir, si, pi);
    }
    if (!packaged) {
        slog("[child] %ls: the system cannot bind %s; it gets the layer", exe, why);
    }
    if (env) {
        if (fl & CREATE_UNICODE_ENVIRONMENT) {
            nenv = child_env((const WCHAR *)env);
        } else {
            slog("[child] %ls: ANSI environment block passed; the WXR variables are not added", exe);
        }
    }
    ok = f(tok, app, cmd, pa, ta, inh, fl | CREATE_SUSPENDED, nenv ? (LPVOID)nenv : env, dir, si, pi);
    le = GetLastError();
    if (nenv) {
        HeapFree(GetProcessHeap(), 0, nenv);
    }
    if (!ok) {
        slog("[child] %s(%ls) failed (%lu)", api, exe, le);
        SetLastError(le);
        return FALSE;
    }
    /* by name, as the broker does: the child's PATH starts with <root>\Layer (inherited, or set in its block above).
       A full path in the import block crashed the child while it loaded (access violation before the layer ran). */
    lstrcpyA(dll, "wxrsys.dll");
    if (!wxr_inject(pi->hProcess, dll)) {
        slog("[child] %ls (pid %lu): the layer could not be attached; it runs without it", exe, pi->dwProcessId);
    } else {
        slog("[child] %ls (pid %lu): started with the layer via %s%ls", exe, pi->dwProcessId, api,
             env ? L" (caller's environment + WXR variables)" : L"");
    }
    {
        BYTE il[64];
        DWORD n = 0;
        DWORD rid = 0;
        if (tok && GetTokenInformation(tok, TokenIntegrityLevel, il, sizeof il, &n)) {
            PSID s = ((TOKEN_MANDATORY_LABEL *)il)->Label.Sid;
            rid = *GetSidSubAuthority(s, *GetSidSubAuthorityCount(s) - 1);
        }
        slog("[child]   token %p integrity 0x%lx | flags 0x%lx | inherit %d | startup cb %lu flags 0x%lx | command "
             "line (%d chars) follows",
             (void *)tok, rid, fl, inh, si ? si->cb : 0, si ? si->dwFlags : 0, cmd ? lstrlenW(cmd) : 0);
        if (cmd) {
            int i, n = lstrlenW(cmd);
            for (i = 0; i < n; i += 200) {
                slog("[child]   cmd> %.200ls", cmd + i);
            }
        }
    }
    if (!(fl & CREATE_SUSPENDED)) {
        ResumeThread(pi->hThread);
    }
    /* A packaged app that relaunches itself (CreateProcessAsUserW with its own token) hands its work to the child
       and quits, and the child confirms the hand-off through a named event the parent created, which dies with the
       parent (Notepad 11: /SESSION:<blob>, event 97d2261a-...). On Win10/11 the child gets there in milliseconds;
       here it starts suspended and the layer binds its imports first, so it arrived after the parent had gone,
       rejected the session and opened "/SESSION:..." as a file. The parent stays here until the child is ready for
       input (at most 5 s); it has no window of its own yet at this point. Not for CreateProcessW: Node's spawns
       must not stall its event loop. */
    if (packaged && f != child_cpw) {
        DWORD t0 = GetTickCount(), w = WaitForInputIdle(pi->hProcess, 5000);
        slog("[child]   waited for the child: %s after %lu ms",
             w == 0              ? "ready"
             : w == WAIT_TIMEOUT ? "timed out"
                                 : "not a GUI process / gone",
             GetTickCount() - t0);
    }
    SetLastError(0);
    return TRUE;
}

__declspec(dllexport) BOOL WINAPI CreateProcessAsUserW(HANDLE tok, LPCWSTR app, LPWSTR cmd, LPSECURITY_ATTRIBUTES pa,
                                                       LPSECURITY_ATTRIBUTES ta, BOOL inh, DWORD fl, LPVOID env,
                                                       LPCWSTR dir, LPSTARTUPINFOW si, LPPROCESS_INFORMATION pi)
{
    static ChildCreate f;
    if (!f) {
        f = (ChildCreate)GetProcAddress(LoadLibraryA("advapi32.dll"), "CreateProcessAsUserW");
    }
    if (!f) {
        SetLastError(ERROR_PROC_NOT_FOUND);
        return FALSE;
    }
    return child_create(f, "CreateProcessAsUserW", tok, app, cmd, pa, ta, inh, fl, env, dir, si, pi);
}
/* CreateProcessW (forced, exported under that name by wxrsys.def): Node/libuv starts processes with it - the Claude
   app's Claude Code CLI. Named apart so wxrlaunch.inc's own CreateProcessW call stays kernel32's. */
BOOL WINAPI WxrCreateProcessW(LPCWSTR app, LPWSTR cmd, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta, BOOL inh,
                              DWORD fl, LPVOID env, LPCWSTR dir, LPSTARTUPINFOW si, LPPROCESS_INFORMATION pi)
{
    return child_create(child_cpw, "CreateProcessW", NULL, app, cmd, pa, ta, inh, fl, env, dir, si, pi);
}
