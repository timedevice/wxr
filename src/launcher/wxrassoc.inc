/* wxrassoc.inc - file type associations of the registered apps, part of wxr sync. Included by wxr.c.
   Windows 10 writes, per <uap:FileTypeAssociation> of an app (HKCU\Software\Classes):
     <ProgID>                              (default) = the association's display name
     <ProgID>\DefaultIcon                  the association's logo
     <ProgID>\Application                  AppUserModelId, ApplicationName, ApplicationIcon
     <ProgID>\Shell\open                   PackageId, ActivatableClassId (the app id), ContractId = Windows.File
     <ProgID>\Shell\open\command           DelegateExecute = the activation handler's CLSID
     .<ext>\OpenWithProgids                <ProgID> (empty): the app is offered in "Open with"
   WXR writes the same, with this root's handler CLSID (the broker, wxrexec.inc), plus what Windows 7 needs:
     - command (default) = "<root>\ProgramData\Shell\Handlers\<AUMID>.exe" activate <AUMID> "%1": Windows 7 names and
       draws "Open with" entries from that exe (its FileDescription and icon), so each app has its own copy of
       Layer\wxrhandler.exe with the app's name and icon. DelegateExecute still does the launch.
     - .<ext> (default) = <ProgID> only while nothing else owns the extension (.msix on Windows 7): an app never
       takes a file type away from another program, as Windows 10 asks the user first.
   Bookkeeping: ProgramData\Shell\Assoc\<AUMID>.ini lists each app's ProgIDs and extensions; an association or app
   that is gone is undone on the next sync (every wxrpkg add/remove runs one). Everything outside the root is also in
   footprint.txt, so purging the environment undoes it; REGVALUEIF / REGKEYEMPTY entries remove a shared extension
   key's values only while they are still WXR's, and the key only once it is empty. */
#define AS_CLASSES  L"Software\\Classes"
#define AS_MUICACHE L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\Shell\\MuiCache"

static int as_set(const WCHAR *sub, const WCHAR *name, DWORD type, const WCHAR *val)
{
    HKEY k;
    LONG r;
    WCHAR p[600];
    _snwprintf(p, 600, L"%ls\\%ls", AS_CLASSES, sub);
    p[599] = 0;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, p, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL)) {
        return 0;
    }
    r = RegSetValueExW(k, name, 0, type, (const BYTE *)val, val ? (DWORD)(lstrlenW(val) + 1) * sizeof(WCHAR) : 0);
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}
static int as_get(HKEY hive, const WCHAR *sub, const WCHAR *name, WCHAR *out, DWORD cap)
{
    HKEY k;
    DWORD t, n = cap * sizeof(WCHAR);
    LONG r;
    out[0] = 0;
    if (RegOpenKeyExW(hive, sub, 0, KEY_QUERY_VALUE, &k)) {
        return 0;
    }
    r = RegQueryValueExW(k, name, NULL, &t, (BYTE *)out, &n);
    RegCloseKey(k);
    if (r || (t != REG_SZ && t != REG_EXPAND_SZ)) {
        out[0] = 0;
        return 0;
    }
    out[cap - 1] = 0;
    return out[0] != 0;
}
/* deletes sub's empty subkeys, then sub itself if it has no values and no subkeys left; never deletes data */
static void as_remove_if_empty(HKEY hive, const WCHAR *sub)
{
    HKEY k;
    DWORD nsub = 0, nval = 0, i;
    WCHAR names[16][256];
    int nn = 0;
    if (RegOpenKeyExW(hive, sub, 0, KEY_READ, &k)) {
        return;
    }
    for (i = 0; nn < 16; i++) {
        DWORD l = 256;
        if (RegEnumKeyExW(k, i, names[nn], &l, NULL, NULL, NULL, NULL)) {
            break;
        }
        nn++;
    }
    RegCloseKey(k);
    for (i = 0; i < (DWORD)nn; i++) {
        WCHAR c[600];
        _snwprintf(c, 600, L"%ls\\%ls", sub, names[i]);
        c[599] = 0;
        as_remove_if_empty(hive, c);
    }
    if (RegOpenKeyExW(hive, sub, 0, KEY_READ, &k)) {
        return;
    }
    RegQueryInfoKeyW(k, NULL, NULL, NULL, &nsub, NULL, NULL, &nval, NULL, NULL, NULL, NULL);
    RegCloseKey(k);
    if (!nsub && !nval) {
        RegDeleteKeyW(hive, sub);
    }
}
/* the footprint line for a registry value: HKCU\<key>|<name> */
static void as_fp_value(const WCHAR *root, const char *type, const WCHAR *key, const WCHAR *name, const WCHAR *expect)
{
    WCHAR d[1200];
    if (expect) {
        _snwprintf(d, 1200, L"HKCU\\%ls|%ls|%ls", key, name, expect);
    } else {
        _snwprintf(d, 1200, L"HKCU\\%ls|%ls", key, name);
    }
    d[1199] = 0;
    footprint(root, type, d);
}

/* takes one association away: its ProgID, its Open-with entries, the extensions it owns, empty keys left behind */
static void as_undo(const WCHAR *progid, const WCHAR *exts)
{
    WCHAR p[600], cur[200], e[64];
    const WCHAR *s = exts;
    _snwprintf(p, 600, L"%ls\\%ls", AS_CLASSES, progid);
    RegDeleteTreeW(HKEY_CURRENT_USER, p);
    RegDeleteKeyW(HKEY_CURRENT_USER, p);
    while (*s) {
        int n = 0;
        while (*s && *s != L';' && n < 63) {
            e[n++] = *s++;
        }
        e[n] = 0;
        if (*s == L';') {
            s++;
        }
        if (!e[0]) {
            continue;
        }
        _snwprintf(p, 600, L"%ls\\%ls\\OpenWithProgids", AS_CLASSES, e);
        RegDeleteKeyValueW(HKEY_CURRENT_USER, p, progid);
        _snwprintf(p, 600, L"%ls\\%ls", AS_CLASSES, e);
        if (as_get(HKEY_CURRENT_USER, p, NULL, cur, 200) && !lstrcmpiW(cur, progid)) {
            RegDeleteKeyValueW(HKEY_CURRENT_USER, p, NULL);
        }
        as_remove_if_empty(HKEY_CURRENT_USER, p);
    }
}
/* a key under HKCU\Software\Classes that WXR may (re)write: nobody has it in HKEY_CLASSES_ROOT, or it is already
   this root's (its WXR value holds the root's handler CLSID). The key is marked and recorded (REGKEYIF: purge removes
   it only while it is still marked). */
static int as_claim(const WCHAR *root, const WCHAR *sub, const WCHAR *cls)
{
    WCHAR p[600], cur[64], fp[700];
    HKEY k;
    _snwprintf(p, 600, L"%ls\\%ls", AS_CLASSES, sub);
    p[599] = 0;
    if (as_get(HKEY_CURRENT_USER, p, L"WXR", cur, 64)) {
        if (lstrcmpiW(cur, cls)) {
            return 0;
        }
    } else if (!RegOpenKeyExW(HKEY_CLASSES_ROOT, sub, 0, KEY_READ, &k)) {
        RegCloseKey(k);
        return 0;
    }
    _snwprintf(fp, 700, L"HKCU\\%ls|WXR|%ls", p, cls);
    fp[699] = 0;
    footprint(root, "REGKEYIF", fp);
    return as_set(sub, L"WXR", REG_SZ, cls);
}
/* takes a protocol away while its key is still this root's (WXR = the root's handler CLSID) and this app's */
static void as_undo_protocol(const WCHAR *scheme, const WCHAR *cls, const WCHAR *aumid)
{
    WCHAR p[600], cur[400];
    _snwprintf(p, 600, L"%ls\\%ls", AS_CLASSES, scheme);
    p[599] = 0;
    if (!as_get(HKEY_CURRENT_USER, p, L"WXR", cur, 400) || lstrcmpiW(cur, cls)) {
        return;
    }
    _snwprintf(p, 600, L"%ls\\%ls\\Application", AS_CLASSES, scheme);
    if (as_get(HKEY_CURRENT_USER, p, L"AppUserModelId", cur, 400) && lstrcmpiW(cur, aumid)) {
        return;
    }
    _snwprintf(p, 600, L"%ls\\%ls", AS_CLASSES, scheme);
    RegDeleteTreeW(HKEY_CURRENT_USER, p);
    RegDeleteKeyW(HKEY_CURRENT_USER, p);
}
static int as_listed(const WCHAR *list, const WCHAR *s)
{
    for (; *list; list += lstrlenW(list) + 1) {
        if (!lstrcmpiW(list, s)) {
            return 1;
        }
    }
    return 0;
}
/* undoes everything an app's bookkeeping file lists, except the ProgIDs in keep and the protocols in keepp ("" =
   none kept) */
static void as_undo_app(const WCHAR *ini, const WCHAR *keep, const WCHAR *keepp)
{
    WCHAR *ids = (WCHAR *)malloc(32768 * sizeof(WCHAR)), *id, cls[64], aumid[400];
    if (!ids) {
        return;
    }
    GetPrivateProfileStringW(L"handler", L"Clsid", L"", cls, 64, ini);
    GetPrivateProfileStringW(L"handler", L"Aumid", L"", aumid, 400, ini);
    GetPrivateProfileStringW(L"protocols", NULL, L"", ids, 32768, ini);
    for (id = ids; *id; id += lstrlenW(id) + 1) {
        if (!as_listed(keepp, id)) {
            as_undo_protocol(id, cls, aumid);
            WritePrivateProfileStringW(L"protocols", id, NULL, ini);
            WritePrivateProfileStringW(L"protocolparams", id, NULL, ini);
        }
    }
    GetPrivateProfileStringW(L"progids", NULL, L"", ids, 32768, ini);
    for (id = ids; *id; id += lstrlenW(id) + 1) {
        WCHAR exts[4096];
        if (as_listed(keep, id)) {
            continue;
        }
        GetPrivateProfileStringW(L"progids", id, L"", exts, 4096, ini);
        as_undo(id, exts);
        WritePrivateProfileStringW(L"progids", id, NULL, ini);
    }
    free(ids);
}
static void as_undo_handler(const WCHAR *ini)
{
    WCHAR h[MAX_PATH], ico[MAX_PATH];
    GetPrivateProfileStringW(L"handler", L"Exe", L"", h, MAX_PATH, ini);
    GetPrivateProfileStringW(L"handler", L"Icon", L"", ico, MAX_PATH, ini);
    if (h[0]) {
        DeleteFileW(h);
        RegDeleteKeyValueW(HKEY_CURRENT_USER, AS_MUICACHE, h);
    }
    if (ico[0]) {
        DeleteFileW(ico);
    }
}

/* ---- the handler exe: a copy of Layer\wxrhandler.exe with the app's icon and name ---- */
static BYTE g_vb[4096];
static int g_vn;
static int vi_node(const WCHAR *key, WORD type, const void *val, WORD vlen, int vbytes)
{
    int at;
    while (g_vn & 3) {
        g_vb[g_vn++] = 0;
    }
    at = g_vn;
    g_vn += 6;
    memcpy(g_vb + g_vn, key, (lstrlenW(key) + 1) * sizeof(WCHAR));
    g_vn += (lstrlenW(key) + 1) * sizeof(WCHAR);
    while (g_vn & 3) {
        g_vb[g_vn++] = 0;
    }
    if (vbytes) {
        memcpy(g_vb + g_vn, val, vbytes);
        g_vn += vbytes;
    }
    ((WORD *)(g_vb + at))[1] = vlen;
    ((WORD *)(g_vb + at))[2] = type;
    return at;
}
static void vi_close(int at)
{
    ((WORD *)(g_vb + at))[0] = (WORD)(g_vn - at);
}
static void vi_string(const WCHAR *key, const WCHAR *v)
{
    vi_close(vi_node(key, 1, v, (WORD)(lstrlenW(v) + 1), (lstrlenW(v) + 1) * sizeof(WCHAR)));
}
/* VS_VERSIONINFO with FileDescription and ProductName = name (en-US, Unicode) */
static int vi_build(const WCHAR *name)
{
    VS_FIXEDFILEINFO ff;
    DWORD tr = 0x04B00409;
    int root, sfi, st, vfi;
    if (lstrlenW(name) > 200) {
        return 0;
    }
    memset(&ff, 0, sizeof ff);
    ff.dwSignature = 0xFEEF04BD;
    ff.dwStrucVersion = 0x00010000;
    ff.dwFileVersionMS = ff.dwProductVersionMS = 0x00010000;
    ff.dwFileFlagsMask = 0x3F;
    ff.dwFileOS = VOS_NT_WINDOWS32;
    ff.dwFileType = VFT_APP;
    g_vn = 0;
    root = vi_node(L"VS_VERSION_INFO", 0, &ff, sizeof ff, sizeof ff);
    sfi = vi_node(L"StringFileInfo", 1, NULL, 0, 0);
    st = vi_node(L"040904B0", 1, NULL, 0, 0);
    vi_string(L"FileDescription", name);
    vi_string(L"ProductName", name);
    vi_close(st);
    vi_close(sfi);
    vfi = vi_node(L"VarFileInfo", 1, NULL, 0, 0);
    vi_close(vi_node(L"Translation", 0, &tr, 4, 4));
    vi_close(vfi);
    vi_close(root);
    return g_vn;
}
/* RT_ICON frames + RT_GROUP_ICON 1 from an .ico file */
static int as_put_icon(HANDLE u, const WCHAR *ico)
{
    DWORD len = 0;
    BYTE *b = (BYTE *)read_all(ico, &len), grp[6 + 14 * 16];
    WORD n, i;
    if (!b || len < 6 || (n = *(WORD *)(b + 4)) == 0 || n > 16 || len < 6u + 16u * n) {
        free(b);
        return 0;
    }
    memcpy(grp, b, 6);
    for (i = 0; i < n; i++) {
        const BYTE *e = b + 6 + 16 * i;
        DWORD sz = *(DWORD *)(e + 8), off = *(DWORD *)(e + 12);
        if (off > len || sz > len - off) {
            free(b);
            return 0;
        }
        UpdateResourceW(u, MAKEINTRESOURCEW(3) /* RT_ICON */, MAKEINTRESOURCEW(i + 1),
                        MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL), b + off, sz);
        memcpy(grp + 6 + 14 * i, e, 12);
        *(WORD *)(grp + 6 + 14 * i + 12) = (WORD)(i + 1);
    }
    UpdateResourceW(u, MAKEINTRESOURCEW(14) /* RT_GROUP_ICON */, MAKEINTRESOURCEW(1),
                    MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL), grp, 6 + 14 * n);
    free(b);
    return 1;
}
static int as_make_handler(const WCHAR *tmpl, const WCHAR *exe, const WCHAR *name, const WCHAR *ico)
{
    HANDLE u;
    int vl;
    if (!CopyFileW(tmpl, exe, FALSE)) {
        return 0;
    }
    if (!(u = BeginUpdateResourceW(exe, FALSE))) {
        return 0;
    }
    if (ico && ico[0]) {
        as_put_icon(u, ico);
    }
    if ((vl = vi_build(name)) > 0) {
        UpdateResourceW(u, MAKEINTRESOURCEW(16) /* RT_VERSION */, MAKEINTRESOURCEW(1),
                        MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), g_vb, vl);
    }
    return EndUpdateResourceW(u, FALSE) != 0;
}

/* ---- manifest reading ---- */
/* the next element inside [p, end): its local name (prefix dropped) and where its text starts; 0 = none left */
static const char *as_next_tag(const char *p, const char *end, char *name, int cap, const char **text)
{
    while (p && p < end && (p = strchr(p, '<')) && p < end) {
        const char *n = p + 1, *c, *gt;
        int l = 0;
        if (*n == '/' || *n == '!' || *n == '?') {
            p = n;
            continue;
        }
        while (n[l] && n[l] != ' ' && n[l] != '>' && n[l] != '/' && n[l] != '\r' && n[l] != '\n' && n[l] != '\t') {
            l++;
        }
        c = memchr(n, ':', l);
        if (c) {
            l -= (int)(c + 1 - n);
            n = c + 1;
        }
        if (l >= cap) {
            l = cap - 1;
        }
        memcpy(name, n, l);
        name[l] = 0;
        gt = strchr(p, '>');
        *text = gt ? gt + 1 : end;
        return p;
    }
    return NULL;
}
static void as_text(const char *t, char *out, int cap)
{
    int n = 0;
    while (*t == ' ' || *t == '\r' || *t == '\n' || *t == '\t') {
        t++;
    }
    while (t[n] && t[n] != '<' && n < cap - 1) {
        out[n] = t[n];
        n++;
    }
    while (n && (out[n - 1] == ' ' || out[n - 1] == '\r' || out[n - 1] == '\n' || out[n - 1] == '\t')) {
        n--;
    }
    out[n] = 0;
}
/* an .ico from a manifest logo path ("Assets\X.png": targetsize PNGs of X in Assets of each package folder) */
static int as_logo_ico(const WCHAR dirs[][MAX_PATH], int nd, const char *logo8, const WCHAR *ico)
{
    WCHAR rel[MAX_PATH], bd[8][MAX_PATH], sub[MAX_PATH] = L"", leaf[MAX_PATH], *sl, *dot;
    int d;
    if (!logo8[0]) {
        return 0;
    }
    MultiByteToWideChar(CP_UTF8, 0, logo8, -1, rel, MAX_PATH);
    if ((dot = wcsrchr(rel, L'.'))) {
        *dot = 0;
    }
    if ((sl = wcsrchr(rel, L'\\'))) {
        *sl = 0;
        lstrcpyW(sub, rel);
        lstrcpyW(leaf, sl + 1);
    } else {
        lstrcpyW(leaf, rel);
    }
    for (d = 0; d < nd; d++) {
        if (sub[0]) {
            _snwprintf(bd[d], MAX_PATH, L"%ls\\%ls", dirs[d], sub);
        } else {
            lstrcpyW(bd[d], dirs[d]);
        }
    }
    return write_ico(ico, (const WCHAR(*)[MAX_PATH])bd, nd, leaf);
}

/* XML entities of an attribute value, in place */
static void as_unescape(char *s)
{
    static const char *const ent[][2] = {{"&quot;", "\""}, {"&apos;", "'"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&amp;", "&"}};
    char *o = s;
    int i;
    while (*s) {
        for (i = 0; i < 5; i++) {
            size_t l = strlen(ent[i][0]);
            if (!strncmp(s, ent[i][0], l)) {
                *o++ = ent[i][1][0];
                s += l;
                break;
            }
        }
        if (i == 5) {
            *o++ = *s++;
        }
    }
    *o = 0;
}

/* HKCU\Software\Classes\<scheme> written by the package itself: its open command runs an exe inside the package
   (Electron's setAsDefaultProtocolClient - the Claude app writes "<pkg>\app\Claude.exe" -- "%1" on its first run). That
   command starts the exe without the layer, so WXR takes the scheme over. Not when HKLM has the scheme too. */
static int as_self_registered(const WCHAR *scheme, const WCHAR *pkgdir)
{
    WCHAR key[600], cmd[1200], *exe = cmd;
    int n = lstrlenW(pkgdir);
    HKEY k;
    _snwprintf(key, 600, L"Software\\Classes\\%ls", scheme);
    key[599] = 0;
    if (!RegOpenKeyExW(HKEY_LOCAL_MACHINE, key, 0, KEY_READ, &k)) {
        RegCloseKey(k);
        return 0;
    }
    _snwprintf(key, 600, L"%ls\\%ls\\shell\\open\\command", AS_CLASSES, scheme);
    key[599] = 0;
    if (!n || !as_get(HKEY_CURRENT_USER, key, NULL, cmd, 1200)) {
        return 0;
    }
    if (*exe == L'"') {
        exe++;
    }
    return !_wcsnicmp(exe, pkgdir, n) && exe[n] == L'\\';
}

/* one <uap:Protocol Name="scheme"> of an app ([p, end) is the element). Windows 10 writes the scheme's own key
   (HKCU\Software\Classes\<scheme>) in the shape of a file ProgID, with "URL Protocol" and ContractId =
   Windows.Protocol; WXR does the same, plus a WXR value (the root's handler CLSID) that marks the key as WXR's, and
   only takes a scheme nobody else has (Windows 10 would ask; Windows 7 has no Open-with for protocols). 1 = written. */
static int as_protocol(const WCHAR *root, const char *p, const char *text, const char *end,
                       const WCHAR dirs[][MAX_PATH], int nd, const WCHAR *full, const WCHAR *aumid, const WCHAR *appid,
                       const WCHAR *appname, const WCHAR *appico, const WCHAR *cls, const WCHAR *handler,
                       const WCHAR *assocd, const WCHAR *fn, WCHAR *scheme)
{
    char name8[100] = "", logo8[400] = "", ttag[64];
    const char *q, *tt;
    WCHAR key[600], cur[400], ico[MAX_PATH], cmd[1200], fpk[700];
    int i;
    xml_attr(p, "Name", name8, sizeof name8);
    if (!name8[0]) {
        return 0;
    }
    MultiByteToWideChar(CP_UTF8, 0, name8, -1, scheme, 100);
    CharLowerW(scheme);
    for (i = 0; scheme[i]; i++) { /* RFC 3986 scheme characters only: it becomes a key name */
        if (!iswalnum(scheme[i]) && scheme[i] != L'-' && scheme[i] != L'+' && scheme[i] != L'.') {
            return 0;
        }
    }
    /* taken by someone else (a program, another root, another app here)? */
    _snwprintf(key, 600, L"%ls\\%ls", AS_CLASSES, scheme);
    if (as_get(HKEY_CURRENT_USER, key, L"WXR", cur, 400)) {
        if (lstrcmpiW(cur, cls)) {
            return 0;
        }
        _snwprintf(key, 600, L"%ls\\%ls\\Application", AS_CLASSES, scheme);
        if (as_get(HKEY_CURRENT_USER, key, L"AppUserModelId", cur, 400) && lstrcmpiW(cur, aumid)) {
            return 0;
        }
    } else {
        HKEY k;
        if (!RegOpenKeyExW(HKEY_CLASSES_ROOT, scheme, 0, KEY_READ, &k)) {
            RegCloseKey(k);
            if (!as_self_registered(scheme, dirs[0])) {
                return 0;
            }
        }
    }
    for (q = text; q < end && (q = as_next_tag(q, end, ttag, sizeof ttag, &tt)); q = tt) {
        if (!strcmp(ttag, "Logo") && !logo8[0]) {
            as_text(tt, logo8, sizeof logo8);
        }
    }
    _snwprintf(ico, MAX_PATH, L"%ls\\%ls.%016llX.ico", assocd, fn, wxr_fnv(scheme, 0));
    if (!as_logo_ico(dirs, nd, logo8, ico)) {
        lstrcpyW(ico, appico);
    }
    /* a fresh tree each time; purge removes it only while it is still marked as WXR's */
    _snwprintf(key, 600, L"%ls\\%ls", AS_CLASSES, scheme);
    RegDeleteTreeW(HKEY_CURRENT_USER, key);
    _snwprintf(fpk, 700, L"HKCU\\%ls|WXR|%ls", key, cls);
    footprint(root, "REGKEYIF", fpk);
    _snwprintf(cmd, 1200, L"URL:%ls", scheme);
    as_set(scheme, NULL, REG_SZ, cmd);
    as_set(scheme, L"URL Protocol", REG_SZ, L"");
    as_set(scheme, L"WXR", REG_SZ, cls);
    _snwprintf(key, 600, L"%ls\\DefaultIcon", scheme);
    as_set(key, NULL, REG_SZ, ico);
    _snwprintf(key, 600, L"%ls\\Application", scheme);
    as_set(key, L"AppUserModelId", REG_SZ, aumid);
    as_set(key, L"ApplicationName", REG_SZ, appname);
    as_set(key, L"ApplicationIcon", REG_SZ, appico);
    _snwprintf(key, 600, L"%ls\\Shell", scheme);
    as_set(key, NULL, REG_SZ, L"open");
    _snwprintf(key, 600, L"%ls\\Shell\\open", scheme);
    as_set(key, L"PackageId", REG_SZ, full);
    as_set(key, L"ActivatableClassId", REG_SZ, appid);
    as_set(key, L"ContractId", REG_SZ, L"Windows.Protocol");
    _snwprintf(key, 600, L"%ls\\Shell\\open\\command", scheme);
    as_set(key, L"DelegateExecute", REG_SZ, cls);
    _snwprintf(cmd, 1200, L"\"%ls\" activate %ls \"%%1\"", handler, aumid);
    as_set(key, NULL, REG_SZ, cmd);
    return 1;
}

/* one app: its file type associations, written and recorded; old ones it no longer declares undone */
static int as_app(const WCHAR *root, const WCHAR *self, const GUID *clsid, const WCHAR *full, const WCHAR *aumid,
                  const WCHAR *appid, const WCHAR dirs[][MAX_PATH], int nd, const char *ap, const char *apend,
                  const WCHAR *appname, const char *applogo, const WCHAR *assocd, const WCHAR *handd)
{
    WCHAR ini[MAX_PATH], fn[400], exe[MAX_PATH], appico[MAX_PATH], tmpl[MAX_PATH], cls[64], keep[8192], stamp[1200],
            old[1200], keepp[4096];
    int nkeep = 0, nassoc = 0, nkeepp = 0;
    const char *p = ap, *text;
    char tag[64];
    WIN32_FILE_ATTRIBUTE_DATA ta;
    lstrcpynW(fn, aumid, 400);
    clean_name(fn);
    _snwprintf(ini, MAX_PATH, L"%ls\\%ls.ini", assocd, fn);
    _snwprintf(exe, MAX_PATH, L"%ls\\%ls.exe", handd, fn);
    _snwprintf(appico, MAX_PATH, L"%ls\\%ls.ico", assocd, fn);
    _snwprintf(tmpl, MAX_PATH, L"%ls\\Layer\\wxrhandler.exe", root);
    StringFromGUID2(clsid, cls, 64);
    keep[0] = keepp[0] = 0;
    WritePrivateProfileStringW(L"handler", L"Clsid", cls, ini);
    WritePrivateProfileStringW(L"handler", L"Aumid", aumid, ini);
    while ((p = as_next_tag(p, apend, tag, sizeof tag, &text))) {
        char name8[200] = "", dn8[400] = "", logo8[400] = "", ft[64], ttag[64];
        const char *q, *aend, *tt;
        WCHAR progid[40], tname[260], aname[200], exts[4096] = L"", ftico[MAX_PATH], cmd[1200], key[600];
        int nexts = 0;
        if (!strcmp(tag, "Protocol")) {
            WCHAR scheme[100];
            const char *gt = text - 1, *pend;
            pend = gt > p && gt[-1] == '/' ? text : strstr(text, "Protocol>");
            if (!pend || pend > apend) {
                pend = apend;
            }
            if (as_protocol(root, p, text, pend, dirs, nd, full, aumid, appid, appname, appico, cls,
                            GetFileAttributesW(tmpl) != INVALID_FILE_ATTRIBUTES ? exe : self, assocd, fn, scheme) &&
                nkeepp + 100 < 4090) {
                char par8[600];
                WCHAR par[600];
                WritePrivateProfileStringW(L"protocols", scheme, L"1", ini);
                /* uap3:Protocol Parameters: a desktop app's command line for the URI (the broker puts the URI in
                   for %1). Quoted, because GetPrivateProfileString strips one pair of outer quotes. */
                if (xml_attr(p, "Parameters", par8, sizeof par8) && par8[0]) {
                    WCHAR q[604];
                    as_unescape(par8);
                    MultiByteToWideChar(CP_UTF8, 0, par8, -1, par, 600);
                    _snwprintf(q, 604, L"\"%ls\"", par);
                    q[603] = 0;
                    WritePrivateProfileStringW(L"protocolparams", scheme, q, ini);
                } else {
                    WritePrivateProfileStringW(L"protocolparams", scheme, NULL, ini);
                }
                lstrcpyW(keepp + nkeepp, scheme);
                nkeepp += lstrlenW(scheme) + 1;
                keepp[nkeepp] = 0;
                nassoc++;
            }
            p = pend;
            continue;
        }
        if (strcmp(tag, "FileTypeAssociation")) {
            p = text;
            continue;
        }
        xml_attr(p, "Name", name8, sizeof name8);
        aend = strstr(text, "FileTypeAssociation>");
        if (!aend || aend > apend) {
            aend = apend;
        }
        for (q = text; (q = as_next_tag(q, aend, ttag, sizeof ttag, &tt)); q = tt) {
            if (!strcmp(ttag, "FileType")) {
                as_text(tt, ft, sizeof ft);
                if (ft[0] == '.' && nexts < 64) {
                    WCHAR w[64];
                    MultiByteToWideChar(CP_UTF8, 0, ft, -1, w, 64);
                    CharLowerW(w);
                    lstrcatW(exts, w);
                    lstrcatW(exts, L";");
                    nexts++;
                }
            } else if (!strcmp(ttag, "DisplayName") && !dn8[0]) {
                as_text(tt, dn8, sizeof dn8);
            } else if (!strcmp(ttag, "Logo") && !logo8[0]) {
                as_text(tt, logo8, sizeof logo8);
            }
        }
        p = aend;
        if (!name8[0] || !nexts) {
            continue;
        }
        /* ProgID: WXR + 16 hex digits of root|AUMID|name, so it is the same on every sync and per root */
        {
            WCHAR rk[MAX_PATH], nw[200];
            unsigned long long h;
            wxr_root_key(root, rk, MAX_PATH);
            MultiByteToWideChar(CP_UTF8, 0, name8, -1, nw, 200);
            h = wxr_fnv(nw, wxr_fnv(aumid, wxr_fnv(rk, 14695981039346656037ull)));
            _snwprintf(progid, 40, L"WXR%016llX", h);
        }
        if (!dn8[0] || !wxr_pri_text(dirs[0], dn8, tname, 260)) {
            if (dn8[0] && strncmp(dn8, "ms-resource:", 12)) {
                MultiByteToWideChar(CP_UTF8, 0, dn8, -1, tname, 260);
            } else {
                _snwprintf(tname, 260, L"%ls file", appname);
            }
        }
        lstrcpynW(aname, appname, 200);
        /* the association's icon, else the app's */
        _snwprintf(ftico, MAX_PATH, L"%ls\\%ls.%016llX.ico", assocd, fn, wxr_fnv(progid, 0));
        if (!as_logo_ico(dirs, nd, logo8, ftico)) {
            lstrcpyW(ftico, appico);
        }
        /* a fresh ProgID tree each time: nothing stale stays in it */
        _snwprintf(key, 600, L"%ls\\%ls", AS_CLASSES, progid);
        RegDeleteTreeW(HKEY_CURRENT_USER, key);
        footprint(root, "REGKEY", (_snwprintf(cmd, 1200, L"HKCU\\%ls", key), cmd));
        as_set(progid, NULL, REG_SZ, tname);
        _snwprintf(key, 600, L"%ls\\DefaultIcon", progid);
        as_set(key, NULL, REG_SZ, ftico);
        _snwprintf(key, 600, L"%ls\\Application", progid);
        as_set(key, L"AppUserModelId", REG_SZ, aumid);
        as_set(key, L"ApplicationName", REG_SZ, aname);
        as_set(key, L"ApplicationIcon", REG_SZ, appico);
        _snwprintf(key, 600, L"%ls\\Shell", progid);
        as_set(key, NULL, REG_SZ, L"open");
        _snwprintf(key, 600, L"%ls\\Shell\\open", progid);
        as_set(key, L"PackageId", REG_SZ, full);
        as_set(key, L"ActivatableClassId", REG_SZ, appid);
        as_set(key, L"ContractId", REG_SZ, L"Windows.File");
        _snwprintf(key, 600, L"%ls\\Shell\\open\\command", progid);
        as_set(key, L"DelegateExecute", REG_SZ, cls);
        _snwprintf(cmd, 1200, L"\"%ls\" activate %ls \"%%1\"",
                   GetFileAttributesW(tmpl) != INVALID_FILE_ATTRIBUTES ? exe : self, aumid);
        as_set(key, NULL, REG_SZ, cmd);
        /* the extensions: Open with, and the default where nobody has one */
        {
            const WCHAR *s = exts;
            while (*s) {
                WCHAR e[64], ek[600], cur[200];
                int n = 0;
                while (*s && *s != L';') {
                    if (n < 63) {
                        e[n++] = *s;
                    }
                    s++;
                }
                e[n] = 0;
                if (*s) {
                    s++;
                }
                _snwprintf(ek, 600, L"%ls\\%ls", AS_CLASSES, e);
                footprint(root, "REGKEYEMPTY", (_snwprintf(cmd, 1200, L"HKCU\\%ls", ek), cmd));
                _snwprintf(key, 600, L"%ls\\OpenWithProgids", e);
                as_set(key, progid, REG_NONE, NULL);
                _snwprintf(cmd, 1200, L"%ls\\OpenWithProgids", ek);
                as_fp_value(root, "REGVALUE", cmd, progid, NULL);
                /* HKEY_CLASSES_ROOT: the machine's and the user's classes together */
                if (!as_get(HKEY_CLASSES_ROOT, e, NULL, cur, 200) || !lstrcmpiW(cur, progid)) {
                    as_set(e, NULL, REG_SZ, progid);
                    as_fp_value(root, "REGVALUEIF", ek, L"", progid);
                }
            }
        }
        WritePrivateProfileStringW(L"progids", progid, exts, ini);
        if (nkeep + 40 < 8190) {
            lstrcpyW(keep + nkeep, progid);
            nkeep += lstrlenW(progid) + 1;
            keep[nkeep] = 0;
        }
        nassoc++;
    }
    /* associations this app no longer declares */
    as_undo_app(ini, keep, keepp);
    if (!nassoc) {
        as_undo_handler(ini);
        DeleteFileW(ini);
        return 0;
    }
    /* the handler exe, rebuilt when the name, icon or template changed */
    as_logo_ico(dirs, nd, applogo, appico);
    ta.ftLastWriteTime.dwLowDateTime = ta.ftLastWriteTime.dwHighDateTime = 0;
    GetFileAttributesExW(tmpl, GetFileExInfoStandard, &ta);
    _snwprintf(stamp, 1200, L"%ls|%lx%08lx", appname, ta.ftLastWriteTime.dwHighDateTime,
               ta.ftLastWriteTime.dwLowDateTime);
    GetPrivateProfileStringW(L"handler", L"Stamp", L"", old, 1200, ini);
    if (GetFileAttributesW(tmpl) != INVALID_FILE_ATTRIBUTES &&
        (lstrcmpW(old, stamp) || GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES)) {
        footprint(root, "DIR", handd);
        CreateDirectoryW(handd, NULL);
        if (as_make_handler(tmpl, exe, appname, appico)) {
            WritePrivateProfileStringW(L"handler", L"Stamp", stamp, ini);
        }
        /* Windows 7 caches the name per exe path */
        RegDeleteKeyValueW(HKEY_CURRENT_USER, AS_MUICACHE, exe);
    }
    WritePrivateProfileStringW(L"handler", L"Exe", exe, ini);
    WritePrivateProfileStringW(L"handler", L"Icon", appico, ini);
    WritePrivateProfileStringW(L"handler", L"Aumid", aumid, ini);
    as_fp_value(root, "REGVALUE", AS_MUICACHE, exe, NULL);
    return nassoc;
}

/* all registered apps (keys = the user's registered package full names) */
static int as_sync(const WCHAR *root, const WCHAR *self, const WCHAR *keys)
{
    WCHAR shelld[MAX_PATH], assocd[MAX_PATH], handd[MAX_PATH], cls[64], key[600], srv[MAX_PATH * 2];
    static WCHAR kept[200][MAX_PATH];
    GUID clsid;
    const WCHAR *k;
    int nkept = 0, total = 0;
    _snwprintf(shelld, MAX_PATH, L"%ls\\ProgramData\\Shell", root);
    _snwprintf(assocd, MAX_PATH, L"%ls\\Assoc", shelld);
    _snwprintf(handd, MAX_PATH, L"%ls\\Handlers", shelld);
    CreateDirectoryW(assocd, NULL);
    /* this root's activation handler: its broker (COM adds -Embedding to the command line) */
    wxr_handler_clsid(root, &clsid);
    StringFromGUID2(&clsid, cls, 64);
    _snwprintf(key, 600, L"CLSID\\%ls", cls);
    {
        WCHAR fpk[700];
        _snwprintf(fpk, 700, L"HKCU\\%ls\\%ls", AS_CLASSES, key);
        footprint(root, "REGKEY", fpk);
    }
    as_set(key, NULL, REG_SZ, L"WXR Association Launch Execute Command");
    _snwprintf(key, 600, L"CLSID\\%ls\\LocalServer32", cls);
    _snwprintf(srv, MAX_PATH * 2, L"\"%ls\\Layer\\wxrsvc.exe\" --wxr \"%ls\"", root, root);
    as_set(key, NULL, REG_SZ, srv);
    /* ApplicationActivationManager (the broker serves it, wxrexec.inc) and its interface's proxy (Layer\wxrps.dll):
       Windows 7 has neither, so they are only taken while nobody else has them */
    {
        WCHAR ps[MAX_PATH];
        _snwprintf(ps, MAX_PATH, L"%ls\\Layer\\wxrps.dll", root);
        if (as_claim(root, L"CLSID\\{45BA127D-10A8-46EA-8AB7-56EA9078943C}", cls)) {
            as_set(L"CLSID\\{45BA127D-10A8-46EA-8AB7-56EA9078943C}", NULL, REG_SZ, L"Application Activation Manager");
            as_set(L"CLSID\\{45BA127D-10A8-46EA-8AB7-56EA9078943C}\\LocalServer32", NULL, REG_SZ, srv);
        }
        if (GetFileAttributesW(ps) != INVALID_FILE_ATTRIBUTES &&
            as_claim(root, L"Interface\\{2E941141-7F97-4756-BA1D-9DECDE894A3D}", cls) &&
            as_claim(root, L"CLSID\\{2E941141-7F97-4756-BA1D-9DECDE894A3D}", cls)) {
            as_set(L"Interface\\{2E941141-7F97-4756-BA1D-9DECDE894A3D}", NULL, REG_SZ,
                   L"IApplicationActivationManager");
            as_set(L"Interface\\{2E941141-7F97-4756-BA1D-9DECDE894A3D}\\ProxyStubClsid32", NULL, REG_SZ,
                   L"{2E941141-7F97-4756-BA1D-9DECDE894A3D}");
            as_set(L"CLSID\\{2E941141-7F97-4756-BA1D-9DECDE894A3D}", NULL, REG_SZ, L"PSFactoryBuffer");
            as_set(L"CLSID\\{2E941141-7F97-4756-BA1D-9DECDE894A3D}\\InprocServer32", NULL, REG_SZ, ps);
            as_set(L"CLSID\\{2E941141-7F97-4756-BA1D-9DECDE894A3D}\\InprocServer32", L"ThreadingModel", REG_SZ,
                   L"Both");
        }
    }
    /* UserMarshal (usermgrproxy.dll, msa component): Windows.System.User objects from the UserManager service the
       broker hosts marshal themselves, and the receiving side creates this class to unmarshal them. Win7's ole32 looks
       for a custom unmarshaler in the registry only (a registered class object is not used). The layer has loaded
       the DLL by then (the service's proxy), so ole32 gets that bound copy. */
    {
        WCHAR um[MAX_PATH];
        _snwprintf(um, MAX_PATH, L"%ls\\Windows\\System32\\UserMgrProxy.dll", root);
        if (GetFileAttributesW(um) != INVALID_FILE_ATTRIBUTES &&
            as_claim(root, L"CLSID\\{99B29D3B-368A-4BE6-B675-805A69114497}", cls)) {
            as_set(L"CLSID\\{99B29D3B-368A-4BE6-B675-805A69114497}", NULL, REG_SZ, L"UserMarshal");
            as_set(L"CLSID\\{99B29D3B-368A-4BE6-B675-805A69114497}\\InprocServer32", NULL, REG_SZ, um);
            as_set(L"CLSID\\{99B29D3B-368A-4BE6-B675-805A69114497}\\InprocServer32", L"ThreadingModel", REG_SZ,
                   L"Both");
        }
    }
    /* the token broker's custom marshalers (msa component): the WAM objects (Web.Core.dll) and the vault's (vaultcli.dll);
       the receiving side of a marshaled object creates the class its OBJREF names, which Win7's ole32 finds in the
       registry only. The layer binds the DLL in the process first (WxrBindClass). */
    {
        static const struct {
            const WCHAR *clsid, *dll;
        } mc[] = {{L"{FE3C02B0-B9FF-4A45-AE19-E9A8D4893511}", L"Windows.Security.Authentication.Web.Core.dll"},
                  {L"{DB5286F5-C166-4032-95E2-70D62C8D26DA}", L"vaultcli.dll"},
                  {L"{CCC63AE1-56A5-4F9C-ABE8-E55674F0C0A6}", L"windows.storage.dll"},
                  {L"{F6C29334-47DC-4397-9150-F549CF1D4861}", L"WinTypes.dll"},
                  {L"{A64CAF32-08CD-4054-BFD5-983BEDA9264A}", L"Windows.Security.Authentication.Web.Core.dll"},
                  {L"{2CD39202-3A2F-4935-9A86-65B919919A7F}", L"Windows.Security.Authentication.Web.Core.dll"},
                  {L"{6B0182CC-5D01-4AA2-B295-B99C1451ECA0}", L"Windows.Security.Authentication.Web.Core.dll"},
                  {L"{6B127DF8-E5D6-42CA-B6A8-2FDA5F7FAB17}", L"Windows.Security.Authentication.Web.Core.dll"},
                  {L"{95CABCC9-BC57-4C12-B8DF-BA193232AA01}", L"vaultcli.dll"},
                  {L"{D593A7D5-658F-4FE1-9D05-0B13E10D1A12}", L"Windows.Security.Authentication.Web.Core.dll"}}; /* the WinRT objects Web.Core and vaultcli marshal by value */
        int q;
        for (q = 0; q < (int)(sizeof mc / sizeof mc[0]); q++) {
            WCHAR dll[MAX_PATH], key[100];
            _snwprintf(dll, MAX_PATH, L"%ls\\Windows\\System32\\%ls", root, mc[q].dll);
            _snwprintf(key, 100, L"CLSID\\%ls", mc[q].clsid);
            if (GetFileAttributesW(dll) != INVALID_FILE_ATTRIBUTES && as_claim(root, key, cls)) {
                as_set(key, NULL, REG_SZ, L"WXR marshaler");
                _snwprintf(key, 100, L"CLSID\\%ls\\InprocServer32", mc[q].clsid);
                as_set(key, NULL, REG_SZ, dll);
                as_set(key, L"ThreadingModel", REG_SZ, L"Both");
            }
        }
    }
    for (k = keys; *k; k += lstrlenW(k) + 1) {
        WCHAR rec[MAX_PATH], is[16], loc[MAX_PATH], fam[200], name[200], man[MAX_PATH], apps[4096], dirs[8][MAX_PATH],
                *a;
        char *mx;
        int nd = 0;
        _snwprintf(rec, MAX_PATH, L"%ls\\ProgramData\\Packages\\%ls.ini", root, k);
        GetPrivateProfileStringW(L"package", L"IsFramework", L"", is, 16, rec);
        if (!lstrcmpiW(is, L"True")) {
            continue;
        }
        GetPrivateProfileStringW(L"package", L"IsResourcePackage", L"", is, 16, rec);
        if (!lstrcmpiW(is, L"True")) {
            continue;
        }
        GetPrivateProfileStringW(L"package", L"InstallLocation", L"", loc, MAX_PATH, rec);
        GetPrivateProfileStringW(L"package", L"PackageFamilyName", L"", fam, 200, rec);
        GetPrivateProfileStringW(L"package", L"Name", L"", name, 200, rec);
        if (!loc[0] || !fam[0]) {
            continue;
        }
        _snwprintf(man, MAX_PATH, L"%ls\\AppxManifest.xml", loc);
        if (!(mx = read_all(man, NULL))) {
            continue;
        }
        /* icon and string folders: the package, then its registered resource packs */
        lstrcpyW(dirs[nd++], loc);
        {
            const WCHAR *k2;
            size_t nl = lstrlenW(name);
            for (k2 = keys; *k2 && nd < 8; k2 += lstrlenW(k2) + 1) {
                WCHAR r2[MAX_PATH], l2[MAX_PATH], is2[16];
                if (_wcsnicmp(k2, name, nl) || k2[nl] != L'_' || !lstrcmpiW(k2, k)) {
                    continue;
                }
                _snwprintf(r2, MAX_PATH, L"%ls\\ProgramData\\Packages\\%ls.ini", root, k2);
                GetPrivateProfileStringW(L"package", L"IsResourcePackage", L"", is2, 16, r2);
                GetPrivateProfileStringW(L"package", L"InstallLocation", L"", l2, MAX_PATH, r2);
                if (!lstrcmpiW(is2, L"True") && l2[0]) {
                    lstrcpyW(dirs[nd++], l2);
                }
            }
        }
        GetPrivateProfileStringW(L"applications", NULL, L"", apps, 4096, rec);
        for (a = apps; *a; a += lstrlenW(a) + 1) {
            char id8[100], dn8[400] = "", logo8[400] = "", *ap = mx, *end;
            WCHAR aumid[400], appname[260];
            WideCharToMultiByte(CP_UTF8, 0, a, -1, id8, sizeof id8, NULL, NULL);
            while ((ap = strstr(ap, "<Application "))) {
                char v[100];
                if (xml_attr(ap, "Id", v, sizeof v) && !strcmp(v, id8)) {
                    break;
                }
                ap += 12;
            }
            if (!ap) {
                continue;
            }
            end = strstr(ap, "</Application>");
            if (!end) {
                end = ap + strlen(ap);
            }
            {
                char *ve = strstr(ap, "VisualElements ");
                if (ve && ve < end) {
                    xml_attr(ve, "DisplayName", dn8, sizeof dn8);
                    xml_attr(ve, "Square44x44Logo", logo8, sizeof logo8);
                }
            }
            _snwprintf(aumid, 400, L"%ls!%ls", fam, a);
            if (!dn8[0] || !wxr_pri_text(loc, dn8, appname, 260)) {
                pretty_pkg_name(name, appname);
            }
            if (as_app(root, self, &clsid, k, aumid, a, (const WCHAR(*)[MAX_PATH])dirs, nd, ap, end, appname, logo8,
                       assocd, handd) &&
                nkept < 200) {
                WCHAR fn[400];
                lstrcpynW(fn, aumid, 400);
                clean_name(fn);
                _snwprintf(kept[nkept++], MAX_PATH, L"%ls\\%ls.ini", assocd, fn);
                total++;
            }
        }
        free(mx);
    }
    /* apps that are gone */
    {
        WIN32_FIND_DATAW fd;
        HANDLE h;
        WCHAR pat[MAX_PATH];
        _snwprintf(pat, MAX_PATH, L"%ls\\*.ini", assocd);
        if ((h = FindFirstFileW(pat, &fd)) != INVALID_HANDLE_VALUE) {
            do {
                WCHAR p[MAX_PATH];
                int i, isk = 0;
                _snwprintf(p, MAX_PATH, L"%ls\\%ls", assocd, fd.cFileName);
                for (i = 0; i < nkept; i++) {
                    if (!lstrcmpiW(kept[i], p)) {
                        isk = 1;
                    }
                }
                if (!isk) {
                    as_undo_app(p, L"", L"");
                    as_undo_handler(p);
                    DeleteFileW(p);
                }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
    return total;
}


