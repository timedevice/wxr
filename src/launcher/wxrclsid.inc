/* wxrclsid.inc - names derived from a root path, shared by wxr.exe (wxr sync) and the broker. Each root gets its own
   handler CLSID and ProgIDs, so two roots (a test root beside C:\WXR) never take over each other's registrations. */
static unsigned long long wxr_fnv(const WCHAR *s, unsigned long long h)
{
    for (; *s; s++) {
        WCHAR c = *s >= L'A' && *s <= L'Z' ? (WCHAR)(*s + 32) : *s;
        if (c == L'/') {
            c = L'\\';
        }
        h = (h ^ (c & 0xFF)) * 1099511628211ull;
        h = (h ^ (c >> 8)) * 1099511628211ull;
    }
    return h;
}
/* the root as a key: no trailing backslash */
static void wxr_root_key(const WCHAR *root, WCHAR *out, int cap)
{
    int n;
    lstrcpynW(out, root, cap);
    n = lstrlenW(out);
    while (n > 3 && (out[n - 1] == L'\\' || out[n - 1] == L'/')) {
        out[--n] = 0;
    }
}
/* the CLSID of this root's DelegateExecute handler (served by its broker) */
static void wxr_handler_clsid(const WCHAR *root, GUID *g)
{
    WCHAR k[MAX_PATH];
    unsigned long long a, b;
    wxr_root_key(root, k, MAX_PATH);
    a = wxr_fnv(k, wxr_fnv(L"WXR.ExecuteCommand|", 14695981039346656037ull));
    b = wxr_fnv(k, a ^ 0x9E3779B97F4A7C15ull);
    g->Data1 = (unsigned long)(a >> 32);
    g->Data2 = (unsigned short)(a >> 16);
    g->Data3 = (unsigned short)((a & 0x0FFF) | 0x5000); /* name-based */
    memcpy(g->Data4, &b, 8);
    g->Data4[0] = (unsigned char)((g->Data4[0] & 0x3F) | 0x80);
}
