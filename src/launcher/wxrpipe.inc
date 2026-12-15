/* wxrpipe.inc - the names of a root's broker objects: per session and per root, so the brokers of two roots (the
   Claude app in C:\WXR2 beside a development root) run side by side and wxr.exe, wxrsvc stop and the layer each
   reach their own. Shared by wxr.exe, wxrsvc.exe and wxrsys.dll. */
#ifndef WXR_PIPE_INC
#define WXR_PIPE_INC
/* FNV-1a of the root, case-insensitive, '/' = '\', without trailing backslashes */
static unsigned long long wxr_root_tag(const WCHAR *root)
{
    unsigned long long h = 14695981039346656037ull;
    int n = lstrlenW(root), i;
    while (n > 3 && (root[n - 1] == L'\\' || root[n - 1] == L'/')) {
        n--;
    }
    for (i = 0; i < n; i++) {
        WCHAR c = root[i] >= L'A' && root[i] <= L'Z' ? (WCHAR)(root[i] + 32) : root[i];
        if (c == L'/') {
            c = L'\\';
        }
        h = (h ^ (c & 0xFF)) * 1099511628211ull;
        h = (h ^ (c >> 8)) * 1099511628211ull;
    }
    return h;
}
static unsigned long long wxr_root_tag_a(const char *root)
{
    WCHAR w[MAX_PATH];
    MultiByteToWideChar(CP_ACP, 0, root, -1, w, MAX_PATH);
    w[MAX_PATH - 1] = 0;
    return wxr_root_tag(w);
}
/* \\.\pipe\wxr.broker.<session>.<root tag>: activation requests and activation records */
static void wxr_broker_pipe_w(const WCHAR *root, WCHAR *out, int cap)
{
    DWORD sid = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &sid);
    _snwprintf(out, cap, L"\\\\.\\pipe\\wxr.broker.%lu.%016llX", (unsigned long)sid, wxr_root_tag(root));
    out[cap - 1] = 0;
}
static void wxr_broker_pipe_a(const char *root, char *out, int cap)
{
    DWORD sid = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &sid);
    _snprintf(out, cap, "\\\\.\\pipe\\wxr.broker.%lu.%016llX", (unsigned long)sid, wxr_root_tag_a(root));
    out[cap - 1] = 0;
}
/* Local\wxrsvc.stop.<root tag>: the broker's stop event, also its one-per-root marker */
static void wxr_broker_stop_event(const char *root, char *out, int cap)
{
    _snprintf(out, cap, "Local\\wxrsvc.stop.%016llX", wxr_root_tag_a(root));
    out[cap - 1] = 0;
}
#endif
