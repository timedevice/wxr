/* wxrshell.inc - stand-ins for the Windows shell brokers a packaged app talks to (shapes from wine-uwp).
   CLSID_ActivatableApplicationRegistrar: CoreApplication::RegisterActivatableApplication hands the app's activation
   object here, and IActivatableApplication::Activate is called back with LaunchActivatedEventArgs, as the shell
   does. */

typedef HRESULT(WINAPI *PHsCreate)(const WCHAR *, UINT32, void **);
typedef HRESULT(WINAPI *PHsDup)(void *, void **);
typedef HRESULT(WINAPI *PHsDel)(void *);
static PHsDup p_hsdup;
static PHsDel p_hsdel;
static int hs_full(void)
{
    static int tried;
    if (!hs_init()) {
        return 0;
    }
    if (!tried) {
        HMODULE m = LoadLibraryA("api-ms-win-core-winrt-string-l1-1-0.dll");
        tried = 1;
        if (m) {
            p_hsdup = (PHsDup)GetProcAddress(m, "WindowsDuplicateString");
            p_hsdel = (PHsDel)GetProcAddress(m, "WindowsDeleteString");
        }
    }
    return p_hsdup && p_hsdel;
}
static void *hs_new(const WCHAR *s)
{
    void *h = NULL;
    if (hs_full()) {
        p_create(s, (UINT32)wcslen(s), &h);
    }
    return h;
}

static const GUID SH_IID_IUnknown = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID SH_IID_IInspectable = {0xAF86E2E0, 0xB12D, 0x4C6A, {0x9C, 0x5A, 0xD7, 0xAA, 0x65, 0x10, 0x1E, 0x90}};
static const GUID SH_IID_IAgileObject = {0x94EA2B94, 0xE9CC, 0x49E0, {0xC0, 0xFF, 0xEE, 0x64, 0xCA, 0x8F, 0x5B, 0x90}};
static const GUID SH_IID_IMarshal = {0x00000003, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID SH_IID_IActivatedEventArgs = {
        0xCF651713, 0xCD08, 0x4FD8, {0xB6, 0x97, 0xA2, 0x81, 0xB6, 0x54, 0x4E, 0x2E}};
static const GUID SH_IID_IActivatedEventArgsWithUser = {
        0x1CF09B9E, 0x9962, 0x4936, {0x80, 0xFF, 0xAF, 0xC8, 0xE8, 0xAE, 0x5C, 0x8C}};
static const GUID SH_IID_IApplicationViewActivatedEventArgs = {
        0x930CEF4B, 0xB829, 0x40FC, {0x88, 0xF4, 0x85, 0x13, 0xE8, 0xA6, 0x47, 0x38}};
static const GUID SH_IID_ILaunchActivatedEventArgs = {
        0xFBC93E26, 0xA14A, 0x4B4F, {0x82, 0xB0, 0x33, 0xBE, 0xD9, 0x20, 0xAF, 0x52}};
static const GUID SH_IID_ILaunchActivatedEventArgs2 = {
        0x0FD37EBC, 0x9DC9, 0x46B5, {0x9A, 0xCE, 0xBD, 0x95, 0xD4, 0x56, 0x53, 0x45}};
static const GUID SH_IID_IPrelaunchActivatedEventArgs = {
        0x0C44717B, 0x19F7, 0x48D6, {0xB0, 0x46, 0xCF, 0x22, 0x82, 0x6E, 0xAA, 0x74}};
static const GUID SH_IID_IViewSwitcherProvider = {
        0x33F288A6, 0x5C2C, 0x4D27, {0xBA, 0xC7, 0x75, 0x36, 0x08, 0x8F, 0x12, 0x19}};
static const GUID SH_IID_ISplashScreen = {0xCA4D975C, 0xD4D6, 0x43F0, {0x97, 0xC0, 0x08, 0x33, 0xC6, 0x39, 0x1C, 0x24}};
static const GUID SH_IID_IInitializeActivatedEventArgs = {
        0x99FC44E3, 0xCE9A, 0x4284, {0xBF, 0x04, 0x76, 0x33, 0x1D, 0x1B, 0x17, 0x88}};
/* cloaked; slot 6 = get token (-> UserContextExtSetToken) */
static const GUID SH_IID_IUserTokenArgs = {
        0xEB97821F, 0xF2B3, 0x4129, {0xA7, 0x36, 0x1C, 0xBA, 0xDD, 0xA8, 0x65, 0xE8}};
static const GUID SH_IID_IActivationFactory_ = {0x00000035, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID SH_IID_IActivatableApplication = {
        0x92696C00, 0x7578, 0x48E1, {0xAC, 0x1A, 0x2C, 0xA9, 0x09, 0xE2, 0xC8, 0xCF}};
static const GUID SH_IID_IActivatableApplicationRegistrar = {
        0x036C57FC, 0xE73D, 0x4F3A, {0xB0, 0x95, 0x8B, 0x81, 0x3F, 0xA2, 0xF7, 0x64}};
static const GUID SH_CLSID_ActivatableApplicationRegistrar = {
        0xDEA794E0, 0x1C1D, 0x4363, {0xB1, 0x71, 0x98, 0xD0, 0xB1, 0x70, 0x35, 0x86}};

/* ---------------- LaunchActivatedEventArgs ---------------- */
typedef struct {
    const void *vt_activated, *vt_launch, *vt_launch2, *vt_appview, *vt_prelaunch, *vt_viewswitch, *vt_withuser,
            *vt_init, *vt_utok, *vt_file, *vt_neighbors, *vt_caller, *vt_proto, *vt_proto2;
    IUnknown *splash, *ftm;
    LONG ref;
    void *arguments, *tile_id;
    IUnknown *files, *neighbors, *uri, *data;
    int kind, npaths; /* ActivationKind: 0 Launch, 3 File, 4 Protocol */
    WCHAR **paths, *verb;
    SRWLOCK files_lk;
} LArgs;
/* FileActivatedEventArgs (ActivationKind::File = 3): .Files is an IVectorView<IStorageItem> holding the activated
   file(s). */
static const GUID SH_IID_IFileActivatedEventArgs = {
        0xBB2AFC33, 0x93B1, 0x42ED, {0x8B, 0x26, 0x23, 0x6D, 0xD9, 0xC7, 0x84, 0x96}};
static const GUID SH_IID_IFileActivatedEventArgsWithNeighboringFiles = {
        0x433BA1A4, 0xE1E2, 0x48FD, {0xB7, 0xFC, 0xB5, 0xD6, 0xEE, 0xE6, 0x50, 0x33}};
static const GUID SH_IID_IFileActivatedEventArgsWithCallerPackageFamilyName = {
        0x2D60F06B, 0xD25F, 0x4D25, {0x86, 0x53, 0xE1, 0xC5, 0xE1, 0x10, 0x83, 0x09}};
static const GUID SH_IID_IStorageFolderQueryOperations = {
        0xCB43CCC9, 0x446B, 0x4A4F, {0xBE, 0x97, 0x75, 0x77, 0x71, 0xBE, 0x52, 0x03}};
static const GUID SH_IID_IVectorViewStorage = {
        0x85575A41, 0x06CB, 0x58D0, {0xB9, 0x8A, 0x7C, 0x8F, 0x06, 0xE6, 0xE9, 0xD7}};
static const GUID SH_IID_IIterableStorage = {
        0xBB8B8418, 0x65D1, 0x544B, {0xB0, 0x83, 0x6D, 0x17, 0x2F, 0x56, 0x8C, 0x73}};
static const GUID SH_IID_IIteratorStorage = {
        0x05B487C2, 0x3830, 0x5D3C, {0x98, 0xDA, 0x25, 0xFA, 0x11, 0x54, 0x2D, 0xBD}};
static const GUID SH_IID_IStorageItemX = {0x4207A996, 0xCA2F, 0x42F7, {0xBD, 0xE8, 0x8B, 0x10, 0x45, 0x7A, 0x7F, 0x30}};
/* ProtocolActivatedEventArgs (ActivationKind::Protocol = 4): 6 get_Uri; ...WithCallerPackageFamilyNameAndData:
   6 get_CallerPackageFamilyName, 7 get_Data (a ValueSet) */
static const GUID SH_IID_IProtocolActivatedEventArgs = {
        0x6095F4DD, 0xB7C0, 0x46AB, {0x81, 0xFE, 0xD9, 0x0F, 0x36, 0xD0, 0x0D, 0x24}};
static const GUID SH_IID_IProtocolActivatedEventArgs2 = {
        0xD84A0C12, 0x5C8F, 0x438C, {0x83, 0xCB, 0xC2, 0x8F, 0xCC, 0x0B, 0x2F, 0xDB}};
#define LA_FROM(i, f) ((LArgs *)((char *)(i) - offsetof(LArgs, f)))

/* Each kind answers only the interfaces of its own Win10 class: Photos asks for ILaunchActivatedEventArgs first and
   takes a file activation that has it for a plain launch. */
static HRESULT la_qi(LArgs *a, REFIID iid, void **o)
{
    const void **p = NULL;
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IInspectable, 16) ||
        !memcmp(iid, &SH_IID_IActivatedEventArgs, 16)) {
        p = &a->vt_activated;
    } else if (a->kind == 0 && !memcmp(iid, &SH_IID_ILaunchActivatedEventArgs, 16)) {
        p = &a->vt_launch;
    } else if (a->kind == 0 && !memcmp(iid, &SH_IID_ILaunchActivatedEventArgs2, 16)) {
        p = &a->vt_launch2;
    } else if (!memcmp(iid, &SH_IID_IApplicationViewActivatedEventArgs, 16)) {
        p = &a->vt_appview;
    } else if (a->kind == 0 && !memcmp(iid, &SH_IID_IPrelaunchActivatedEventArgs, 16)) {
        p = &a->vt_prelaunch;
    } else if (!memcmp(iid, &SH_IID_IViewSwitcherProvider, 16)) {
        p = &a->vt_viewswitch;
    } else if (!memcmp(iid, &SH_IID_IActivatedEventArgsWithUser, 16)) {
        p = &a->vt_withuser;
    } else if (!memcmp(iid, &SH_IID_IInitializeActivatedEventArgs, 16)) {
        p = &a->vt_init;
    } else if (!memcmp(iid, &SH_IID_IUserTokenArgs, 16)) {
        p = &a->vt_utok;
    } else if (a->kind == 3 && !memcmp(iid, &SH_IID_IFileActivatedEventArgs, 16)) {
        p = &a->vt_file;
    } else if (a->kind == 3 && !memcmp(iid, &SH_IID_IFileActivatedEventArgsWithNeighboringFiles, 16)) {
        p = &a->vt_neighbors;
    } else if (a->kind == 3 && !memcmp(iid, &SH_IID_IFileActivatedEventArgsWithCallerPackageFamilyName, 16)) {
        p = &a->vt_caller;
    } else if (a->kind == 4 && !memcmp(iid, &SH_IID_IProtocolActivatedEventArgs, 16)) {
        p = &a->vt_proto;
    } else if (a->kind == 4 && !memcmp(iid, &SH_IID_IProtocolActivatedEventArgs2, 16)) {
        p = &a->vt_proto2;
    } else if (!memcmp(iid, &SH_IID_ISplashScreen, 16)) {
        a->splash->lpVtbl->AddRef(a->splash);
        *o = a->splash;
        return S_OK;
    } else if (a->ftm && (!memcmp(iid, &SH_IID_IMarshal, 16) || !memcmp(iid, &SH_IID_IAgileObject, 16))) {
        return a->ftm->lpVtbl->QueryInterface(a->ftm, iid, o);
    } else {
        char g[48];
        guid_str(iid, g);
        slog("[shell] LaunchActivatedEventArgs: no interface %s", g);
        log_callers("args QI");
        *o = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&a->ref);
    *o = (void *)p;
    return S_OK;
}
static ULONG la_addref(LArgs *a)
{
    return InterlockedIncrement(&a->ref);
}
static ULONG la_release(LArgs *a)
{
    LONG r = InterlockedDecrement(&a->ref);
    if (!r) {
        if (p_hsdel) {
            p_hsdel(a->arguments);
            p_hsdel(a->tile_id);
        }
        if (a->files) {
            a->files->lpVtbl->Release(a->files);
        }
        if (a->neighbors) {
            a->neighbors->lpVtbl->Release(a->neighbors);
        }
        if (a->uri) {
            a->uri->lpVtbl->Release(a->uri);
        }
        if (a->data) {
            a->data->lpVtbl->Release(a->data);
        }
        while (a->npaths > 0) {
            free(a->paths[--a->npaths]);
        }
        free(a->paths);
        free(a->verb);
        if (a->splash) {
            a->splash->lpVtbl->Release(a->splash);
        }
        if (a->ftm) {
            a->ftm->lpVtbl->Release(a->ftm);
        }
        free(a);
    }
    return r;
}
#define LA_UNK(f)                                               \
    static HRESULT WINAPI f##_QI(void *i, REFIID iid, void **o) \
    {                                                           \
        return la_qi(LA_FROM(i, f), iid, o);                    \
    }                                                           \
    static ULONG WINAPI f##_AR(void *i)                         \
    {                                                           \
        return la_addref(LA_FROM(i, f));                        \
    }                                                           \
    static ULONG WINAPI f##_RL(void *i)                         \
    {                                                           \
        return la_release(LA_FROM(i, f));                       \
    }                                                           \
    static HRESULT WINAPI f##_CL(void *i, void **hs)            \
    {                                                           \
        return la_class(LA_FROM(i, f), hs);                     \
    }
/* the runtime class by kind: C# projections build the wrapper from it ("args as ProtocolActivatedEventArgs") */
static HRESULT la_class(LArgs *a, void **hs)
{
    *hs = hs_new(a->kind == 4   ? L"Windows.ApplicationModel.Activation.ProtocolActivatedEventArgs"
                 : a->kind == 3 ? L"Windows.ApplicationModel.Activation.FileActivatedEventArgs"
                                : L"Windows.ApplicationModel.Activation.LaunchActivatedEventArgs");
    return *hs ? S_OK : E_FAIL;
}
LA_UNK(vt_activated)
LA_UNK(vt_launch)
LA_UNK(vt_launch2)
LA_UNK(vt_appview)
LA_UNK(vt_prelaunch)
LA_UNK(vt_viewswitch)
LA_UNK(vt_withuser)
LA_UNK(vt_init)
LA_UNK(vt_utok)
LA_UNK(vt_file)
LA_UNK(vt_neighbors)
LA_UNK(vt_caller)
LA_UNK(vt_proto)
LA_UNK(vt_proto2)
static HRESULT WINAPI la_iids(void *i, ULONG *n, GUID **ids)
{
    (void)i;
    *n = 0;
    *ids = NULL;
    return S_OK;
}
static HRESULT WINAPI la_trust(void *i, int *l)
{
    (void)i;
    *l = 0;
    return S_OK;
}
/* ActivationKind: Launch 0, File 3, Protocol 4 */
static HRESULT WINAPI la_kind(void *i, int *k)
{
    *k = LA_FROM(i, vt_activated)->kind;
    slog("[shell] args.Kind -> %d", *k);
    return S_OK;
}
/* NotRunning */
static HRESULT WINAPI la_prevstate(void *i, int *s)
{
    (void)i;
    *s = 0;
    return S_OK;
}
static HRESULT WINAPI la_splash_get(void *i, void **o)
{
    slog("[shell] args.SplashScreen");
    LArgs *a = LA_FROM(i, vt_activated);
    a->splash->lpVtbl->AddRef(a->splash);
    *o = a->splash;
    return S_OK;
}
static HRESULT WINAPI la_get_arguments(void *i, void **o)
{
    slog("[shell] args.Arguments");
    return p_hsdup(LA_FROM(i, vt_launch)->arguments, o);
}
static HRESULT WINAPI la_get_tileid(void *i, void **o)
{
    return p_hsdup(LA_FROM(i, vt_launch)->tile_id, o);
}
static HRESULT WINAPI la_null_out(void *i, void **o)
{
    (void)i;
    *o = NULL;
    return S_OK;
}
#define LA_NULL(n)                                       \
    static HRESULT WINAPI la_null_##n(void *i, void **o) \
    {                                                    \
        (void)i;                                         \
        *o = NULL;                                       \
        slog("[shell] args getter -> NULL (" #n ")");    \
        return S_OK;                                     \
    }
LA_NULL(launch2)
LA_NULL(viewswitch)
LA_NULL(withuser)
LA_NULL(utok)
/* Windows.System.User stand-in for IActivatedEventArgsWithUser::get_User (Calculator dereferences it) */
static const GUID SH_IID_IUser = {0xDF9A26C6, 0xE746, 0x4BCD, {0xB5, 0xD4, 0x12, 0x01, 0x03, 0xC4, 0x20, 0x9B}};
typedef struct {
    const void *vt;
    IUnknown *ftm;
    LONG ref;
} SysUser;
static SysUser g_sysuser;
static HRESULT WINAPI su_qi(void *i, REFIID iid, void **o)
{
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IInspectable, 16) ||
        !memcmp(iid, &SH_IID_IUser, 16)) {
        *o = i;
        InterlockedIncrement(&g_sysuser.ref);
        return S_OK;
    }
    if (g_sysuser.ftm && (!memcmp(iid, &SH_IID_IMarshal, 16) || !memcmp(iid, &SH_IID_IAgileObject, 16))) {
        return g_sysuser.ftm->lpVtbl->QueryInterface(g_sysuser.ftm, iid, o);
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI su_ar(void *i)
{
    (void)i;
    return InterlockedIncrement(&g_sysuser.ref);
}
static ULONG WINAPI su_rl(void *i)
{
    (void)i;
    return InterlockedDecrement(&g_sysuser.ref) + 1;
}
static HRESULT WINAPI su_class(void *i, void **hs)
{
    (void)i;
    *hs = hs_new(L"Windows.System.User");
    return *hs ? S_OK : E_FAIL;
}
static HRESULT WINAPI su_id(void *i, void **hs)
{
    (void)i;
    *hs = hs_new(L"S-1-5-21-1-1-1-1000");
    return *hs ? S_OK : E_FAIL;
}
/* LocallyAuthenticated */
static HRESULT WINAPI su_status(void *i, int *v)
{
    (void)i;
    *v = 1;
    return S_OK;
}
/* LocalUser */
static HRESULT WINAPI su_type(void *i, int *v)
{
    (void)i;
    *v = 0;
    return S_OK;
}
static HRESULT WINAPI su_async(void *i, void *a, void **o)
{
    (void)i;
    (void)a;
    *o = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI su_pic(void *i, int a, int b, void **o)
{
    (void)i;
    (void)a;
    (void)b;
    *o = NULL;
    return E_NOTIMPL;
}
static const void *su_vt[] = {su_qi, su_ar,     su_rl,   la_iids,  su_class, la_trust,
                              su_id, su_status, su_type, su_async, su_async, su_pic};
static HRESULT WINAPI la_user(void *i, void **o)
{
    (void)i;
    if (!g_sysuser.vt) {
        g_sysuser.vt = su_vt;
        g_sysuser.ref = 1;
        CoCreateFreeThreadedMarshaler((IUnknown *)&g_sysuser, &g_sysuser.ftm);
    }
    InterlockedIncrement(&g_sysuser.ref);
    *o = &g_sysuser;
    slog("[shell] args.User -> stand-in Windows.System.User");
    return S_OK;
}
static HRESULT WINAPI la_zero_i32(void *i, int *o)
{
    (void)i;
    *o = 0;
    slog("[shell] args getter -> 0 (appview)");
    return S_OK;
}
static HRESULT WINAPI la_zero_bool(void *i, unsigned char *o)
{
    (void)i;
    *o = 0;
    slog("[shell] args.PrelaunchActivated");
    return S_OK;
}
/* IInitializeActivatedEventArgs::Initialize( UINT64, HSTRING args, state, byte, byte, HSTRING tile, GUID* ) /
   InitializeViewDependent( state, viewId, ISplashScreen*, byte ) */
static HRESULT WINAPI la_init1(void *i, unsigned long long u, void *args, int st, unsigned char f1, unsigned char f2,
                               void *tile, const GUID *id)
{
    LArgs *a = LA_FROM(i, vt_init);
    (void)u;
    (void)st;
    (void)f1;
    (void)f2;
    (void)id;
    if (args) {
        p_hsdel(a->arguments);
        p_hsdup(args, &a->arguments);
    }
    if (tile) {
        p_hsdel(a->tile_id);
        p_hsdup(tile, &a->tile_id);
    }
    return S_OK;
}
static HRESULT WINAPI la_init2(void *i, int st, int view, IUnknown *splash, unsigned char f)
{
    LArgs *a = LA_FROM(i, vt_init);
    (void)st;
    (void)view;
    (void)f;
    if (splash) {
        splash->lpVtbl->AddRef(splash);
        if (a->splash) {
            a->splash->lpVtbl->Release(a->splash);
        }
        a->splash = splash;
    }
    return S_OK;
}
#define LA_HEAD(f) f##_QI, f##_AR, f##_RL, la_iids, f##_CL, la_trust
static const void *const lvt_activated[] = {LA_HEAD(vt_activated), la_kind, la_prevstate, la_splash_get};
static const void *const lvt_launch[] = {LA_HEAD(vt_launch), la_get_arguments, la_get_tileid};
static const void *const lvt_launch2[] = {LA_HEAD(vt_launch2), la_null_launch2};
static const void *const lvt_appview[] = {LA_HEAD(vt_appview), la_zero_i32};
static const void *const lvt_prelaunch[] = {LA_HEAD(vt_prelaunch), la_zero_bool};
static const void *const lvt_viewswitch[] = {LA_HEAD(vt_viewswitch), la_null_viewswitch};
static const void *const lvt_withuser[] = {LA_HEAD(vt_withuser), la_user};
/* IInternalActivatedEventArgs: 6 get_UserContext, 7 put_UserContext, 8 get_IsHolographic (Paint 3D asks through
   HolographicApplicationPreview.IsHolographicActivation) */
static HRESULT WINAPI la_put_usercontext(void *i, void *v)
{
    (void)i;
    (void)v;
    return S_OK;
}
static const void *const lvt_utok[] = {LA_HEAD(vt_utok), la_null_utok, la_put_usercontext, la_zero_bool};
static const void *const lvt_init[] = {LA_HEAD(vt_init), la_init1, la_init2};

/* SplashScreen: separate object (the projection types a wrapper from the canonical IUnknown's class name) */
typedef struct {
    const void *vt;
    IUnknown *ftm;
    LONG ref;
} Splash;
static HRESULT WINAPI sp_qi(void *i, REFIID iid, void **o)
{
    Splash *s = (Splash *)i;
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IInspectable, 16) ||
        !memcmp(iid, &SH_IID_ISplashScreen, 16)) {
        InterlockedIncrement(&s->ref);
        *o = i;
        return S_OK;
    }
    if (s->ftm && (!memcmp(iid, &SH_IID_IMarshal, 16) || !memcmp(iid, &SH_IID_IAgileObject, 16))) {
        return s->ftm->lpVtbl->QueryInterface(s->ftm, iid, o);
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI sp_ar(void *i)
{
    return InterlockedIncrement(&((Splash *)i)->ref);
}
static ULONG WINAPI sp_rl(void *i)
{
    Splash *s = (Splash *)i;
    LONG r = InterlockedDecrement(&s->ref);
    if (!r) {
        if (s->ftm) {
            s->ftm->lpVtbl->Release(s->ftm);
        }
        free(s);
    }
    return r;
}
static HRESULT WINAPI sp_class(void *i, void **hs)
{
    (void)i;
    *hs = hs_new(L"Windows.ApplicationModel.Activation.SplashScreen");
    return *hs ? S_OK : E_FAIL;
}
static HRESULT WINAPI sp_rect(void *i, float *r)
{
    (void)i;
    r[0] = r[1] = 0;
    r[2] = 1280;
    r[3] = 800;
    return S_OK;
}
/* Dismissed: raised once, when the splash window leaves, on a worker thread as Win10 does. Paint 3D finishes its
   launch in the handler (without it no canvas is made and "New" never ends). */
typedef struct SplashSub {
    struct SplashSub *next;
    void *splash;
    IUnknown *handler;
    unsigned long long token;
} SplashSub;
static SplashSub *g_splash_subs;
static unsigned long long g_splash_token;
static SRWLOCK g_splash_subs_lock = SRWLOCK_INIT;
static void sp_sub_free(SplashSub *n)
{
    n->handler->lpVtbl->Release(n->handler);
    sp_rl(n->splash);
    free(n);
}
static HRESULT WINAPI sp_add(void *i, void *h, unsigned long long *tok)
{
    SplashSub *n;
    if (!h || !tok) {
        return E_POINTER;
    }
    n = (SplashSub *)calloc(1, sizeof *n);
    if (!n) {
        return E_OUTOFMEMORY;
    }
    sp_ar(i);
    n->splash = i;
    n->handler = (IUnknown *)h;
    n->handler->lpVtbl->AddRef(n->handler);
    AcquireSRWLockExclusive(&g_splash_subs_lock);
    n->token = *tok = ++g_splash_token;
    n->next = g_splash_subs;
    g_splash_subs = n;
    ReleaseSRWLockExclusive(&g_splash_subs_lock);
    return S_OK;
}
static HRESULT WINAPI sp_remove(void *i, unsigned long long tok)
{
    SplashSub **p, *n = NULL;
    AcquireSRWLockExclusive(&g_splash_subs_lock);
    for (p = &g_splash_subs; *p; p = &(*p)->next) {
        if ((*p)->token == tok && (*p)->splash == i) {
            n = *p;
            *p = n->next;
            break;
        }
    }
    ReleaseSRWLockExclusive(&g_splash_subs_lock);
    if (n) {
        sp_sub_free(n);
    }
    return S_OK;
}
static DWORD WINAPI sp_raise(LPVOID unused)
{
    typedef HRESULT(WINAPI * PInvoke)(void *, void *, void *);
    HRESULT init = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    SplashSub *n, *next, *ordered = NULL;
    (void)unused;
    AcquireSRWLockExclusive(&g_splash_subs_lock);
    n = g_splash_subs;
    g_splash_subs = NULL;
    ReleaseSRWLockExclusive(&g_splash_subs_lock);
    for (; n; n = next) { /* the list is newest first */
        next = n->next;
        n->next = ordered;
        ordered = n;
    }
    for (n = ordered; n; n = next) {
        HRESULT hr = WXR_SLOT(n->handler, 3, PInvoke)(n->handler, n->splash, NULL);
        slog("[shell] SplashScreen.Dismissed -> 0x%08lX", (unsigned long)hr);
        next = n->next;
        sp_sub_free(n);
    }
    if (SUCCEEDED(init)) {
        CoUninitialize();
    }
    return 0;
}
static void sh_splash_dismissed(void)
{
    static volatile LONG raised;
    if (!InterlockedExchange(&raised, 1)) {
        QueueUserWorkItem(sp_raise, NULL, WT_EXECUTEDEFAULT);
    }
}
static const void *const svt_splash[] = {sp_qi, sp_ar, sp_rl, la_iids, sp_class, la_trust, sp_rect, sp_add, sp_remove};

static IUnknown *make_splash(void)
{
    Splash *s = (Splash *)calloc(1, sizeof *s);
    if (!s) {
        return NULL;
    }
    s->vt = svt_splash;
    s->ref = 1;
    CoCreateFreeThreadedMarshaler((IUnknown *)&s->vt, &s->ftm);
    return (IUnknown *)&s->vt;
}
/* ---------------- Files: IVectorView<IStorageItem> (+ IIterable) over the activated items ---------------- */
typedef struct {
    const void *vt_view, *vt_iter;
    IUnknown **items, *ftm;
    unsigned n;
    LONG ref;
} FileVec;
typedef struct {
    const void *vt;
    FileVec *v;
    IUnknown *ftm;
    LONG ref;
    unsigned pos;
} FileIter;
#define FV_FROM(i, f) ((FileVec *)((char *)(i) - offsetof(FileVec, f)))
static HRESULT fv_qi(FileVec *v, REFIID iid, void **o)
{
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IInspectable, 16) ||
        !memcmp(iid, &SH_IID_IVectorViewStorage, 16)) {
        *o = &v->vt_view;
    } else if (!memcmp(iid, &SH_IID_IIterableStorage, 16)) {
        *o = &v->vt_iter;
    } else if (v->ftm && (!memcmp(iid, &SH_IID_IMarshal, 16) || !memcmp(iid, &SH_IID_IAgileObject, 16))) {
        return v->ftm->lpVtbl->QueryInterface(v->ftm, iid, o);
    } else {
        *o = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&v->ref);
    return S_OK;
}
static ULONG fv_rel(FileVec *v)
{
    LONG r = InterlockedDecrement(&v->ref);
    if (!r) {
        unsigned k;
        for (k = 0; k < v->n; k++) {
            v->items[k]->lpVtbl->Release(v->items[k]);
        }
        free(v->items);
        if (v->ftm) {
            v->ftm->lpVtbl->Release(v->ftm);
        }
        free(v);
    }
    return r;
}
static HRESULT WINAPI fvv_qi(void *i, REFIID iid, void **o)
{
    return fv_qi(FV_FROM(i, vt_view), iid, o);
}
static ULONG WINAPI fvv_ar(void *i)
{
    return InterlockedIncrement(&FV_FROM(i, vt_view)->ref);
}
static ULONG WINAPI fvv_rl(void *i)
{
    return fv_rel(FV_FROM(i, vt_view));
}
static HRESULT WINAPI fvi_qi(void *i, REFIID iid, void **o)
{
    return fv_qi(FV_FROM(i, vt_iter), iid, o);
}
static ULONG WINAPI fvi_ar(void *i)
{
    return InterlockedIncrement(&FV_FROM(i, vt_iter)->ref);
}
static ULONG WINAPI fvi_rl(void *i)
{
    return fv_rel(FV_FROM(i, vt_iter));
}
static HRESULT WINAPI fv_class(void *i, void **hs)
{
    (void)i;
    *hs = hs_new(L"Windows.Foundation.Collections.IVectorView`1<Windows.Storage.IStorageItem>");
    return *hs ? S_OK : E_FAIL;
}
static HRESULT WINAPI fv_getat(void *i, unsigned idx, void **o)
{
    FileVec *v = FV_FROM(i, vt_view);
    if (idx >= v->n) {
        *o = NULL;
        return 0x8000000BL /* E_BOUNDS */;
    }
    v->items[idx]->lpVtbl->AddRef(v->items[idx]);
    *o = v->items[idx];
    return S_OK;
}
static HRESULT WINAPI fv_size(void *i, unsigned *n)
{
    *n = FV_FROM(i, vt_view)->n;
    return S_OK;
}
static HRESULT WINAPI fv_indexof(void *i, void *x, unsigned *idx, unsigned char *found)
{
    FileVec *v = FV_FROM(i, vt_view);
    unsigned k;
    *idx = 0;
    *found = 0;
    for (k = 0; k < v->n; k++) {
        if (x == (void *)v->items[k]) {
            *idx = k;
            *found = 1;
            break;
        }
    }
    return S_OK;
}
static unsigned fv_copy(FileVec *v, unsigned start, unsigned cap, void **dst)
{
    unsigned k = 0;
    for (; start + k < v->n && k < cap; k++) {
        v->items[start + k]->lpVtbl->AddRef(v->items[start + k]);
        dst[k] = v->items[start + k];
    }
    return k;
}
static HRESULT WINAPI fv_getmany(void *i, unsigned start, unsigned cap, void **dst, unsigned *actual)
{
    *actual = fv_copy(FV_FROM(i, vt_view), start, cap, dst);
    return S_OK;
}
/* iterator */
static HRESULT WINAPI fit_qi(void *i, REFIID iid, void **o)
{
    FileIter *t = (FileIter *)i;
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IInspectable, 16) ||
        !memcmp(iid, &SH_IID_IIteratorStorage, 16)) {
        InterlockedIncrement(&t->ref);
        *o = i;
        return S_OK;
    }
    if (t->ftm && (!memcmp(iid, &SH_IID_IMarshal, 16) || !memcmp(iid, &SH_IID_IAgileObject, 16))) {
        return t->ftm->lpVtbl->QueryInterface(t->ftm, iid, o);
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI fit_ar(void *i)
{
    return InterlockedIncrement(&((FileIter *)i)->ref);
}
static ULONG WINAPI fit_rl(void *i)
{
    FileIter *t = (FileIter *)i;
    LONG r = InterlockedDecrement(&t->ref);
    if (!r) {
        fv_rel(t->v);
        if (t->ftm) {
            t->ftm->lpVtbl->Release(t->ftm);
        }
        free(t);
    }
    return r;
}
static HRESULT WINAPI fit_class(void *i, void **hs)
{
    (void)i;
    *hs = hs_new(L"Windows.Foundation.Collections.IIterator`1<Windows.Storage.IStorageItem>");
    return *hs ? S_OK : E_FAIL;
}
static HRESULT WINAPI fit_current(void *i, void **o)
{
    FileIter *t = (FileIter *)i;
    if (t->pos < t->v->n) {
        t->v->items[t->pos]->lpVtbl->AddRef(t->v->items[t->pos]);
        *o = t->v->items[t->pos];
        return S_OK;
    }
    *o = NULL;
    return 0x8000000BL;
}
static HRESULT WINAPI fit_has(void *i, unsigned char *b)
{
    FileIter *t = (FileIter *)i;
    *b = t->pos < t->v->n ? 1 : 0;
    return S_OK;
}
static HRESULT WINAPI fit_next(void *i, unsigned char *b)
{
    FileIter *t = (FileIter *)i;
    if (t->pos < t->v->n) {
        t->pos++;
    }
    *b = t->pos < t->v->n ? 1 : 0;
    return S_OK;
}
static HRESULT WINAPI fit_getmany(void *i, unsigned cap, void **dst, unsigned *actual)
{
    FileIter *t = (FileIter *)i;
    *actual = fv_copy(t->v, t->pos, cap, dst);
    t->pos += *actual;
    return S_OK;
}
static const void *const fit_vt[] = {fit_qi,   fit_ar,      fit_rl,  la_iids,  fit_class,
                                     la_trust, fit_current, fit_has, fit_next, fit_getmany};
static HRESULT WINAPI fv_first(void *i, void **o)
{
    FileVec *v = FV_FROM(i, vt_iter);
    FileIter *t = (FileIter *)calloc(1, sizeof *t);
    if (!t) {
        return E_OUTOFMEMORY;
    }
    t->vt = fit_vt;
    t->ref = 1;
    t->v = v;
    InterlockedIncrement(&v->ref);
    CoCreateFreeThreadedMarshaler((IUnknown *)&t->vt, &t->ftm);
    *o = &t->vt;
    return S_OK;
}
static const void *const fvv_view[] = {fvv_qi,   fvv_ar,   fvv_rl,  la_iids,    fv_class,
                                       la_trust, fv_getat, fv_size, fv_indexof, fv_getmany};
static const void *const fvv_iter[] = {fvi_qi, fvi_ar, fvi_rl, la_iids, fv_class, la_trust, fv_first};
/* a real Windows.Storage.StorageFile for a path. It is apartment-bound, so it is built lazily in get_Files, on the
   thread that uses it. */
static IUnknown *make_storage_item(const WCHAR *path, HRESULT *phr)
{
    typedef HRESULT(WINAPI * PCSI)(const WCHAR *, int, REFIID, void **);
    static PCSI csi;
    static int tried;
    void *it = NULL;
    HRESULT hr;
    if (!tried) {
        HMODULE ws = NULL;
        int d;
        alock(1);
        act_init();
        alock(0);
        for (d = 0; d < g_ndll; d++) {
            if (!lstrcmpiW(g_dllname[d], L"windows.storage.dll")) {
                ws = act_load(d);
                break;
            }
        }
        csi = ws ? (PCSI)GetProcAddress(ws, "CreateStorageItemFromPath_FullTrustCaller") : NULL;
        tried = 1;
    }
    if (!csi) {
        slog("[shell] file activation: windows.storage has no CreateStorageItemFromPath_FullTrustCaller");
        *phr = E_NOTIMPL;
        return NULL;
    }
    /* flags 0x20000: an item the user handed to the app. Without it StorageItemHelpers::ValidateItemSatisfiesCondition
       walks the ancestors and refuses anything under the hidden AppData root (%TEMP%: mail attachments, archives);
       its parent folder inherits the flags (GetParentAsync). Windows 10's shell stamps its activation items with
       implicit flags the same way (CStorageItem::s_GetImplicitFlagsAndPackageFamilyName, {4D61FD0A..},100). */
    hr = csi(path, 0x20000, &SH_IID_IStorageItemX, &it);
    /* a worker thread that never joined an apartment: take the MTA */
    if (hr == CO_E_NOTINITIALIZED) {
        CoInitializeEx(NULL, COINIT_MULTITHREADED);
        it = NULL;
        hr = csi(path, 0x20000, &SH_IID_IStorageItemX, &it);
    }
    if (FAILED(hr) || !it) {
        slog("[shell] file activation: could not open %ls -> 0x%08lX (thread %lu)", path, (unsigned long)hr,
             GetCurrentThreadId());
        *phr = FAILED(hr) ? hr : E_FAIL;
        return NULL;
    }
    *phr = S_OK;
    return (IUnknown *)it;
}
/* IFileActivatedEventArgs: get_Files -> IVectorView<IStorageItem> of the activated items (built on first call, on
   the caller's thread; an item that cannot be opened is left out), get_Verb -> the verb ("" when none was given) */
static HRESULT WINAPI fa_get_files(void *i, void **o)
{
    LArgs *a = LA_FROM(i, vt_file);
    HRESULT hr = S_OK;
    *o = NULL;
    slog("[shell] args.Files (thread %lu, %d item(s))", GetCurrentThreadId(), a->npaths);
    AcquireSRWLockExclusive(&a->files_lk);
    if (!a->files && a->npaths) {
        FileVec *v = (FileVec *)calloc(1, sizeof *v);
        IUnknown **items = (IUnknown **)calloc(a->npaths, sizeof *items);
        unsigned n = 0;
        int k;
        if (v && items) {
            for (k = 0; k < a->npaths; k++) {
                if ((items[n] = make_storage_item(a->paths[k], &hr))) {
                    n++;
                }
            }
        }
        if (n) {
            v->vt_view = fvv_view;
            v->vt_iter = fvv_iter;
            v->items = items;
            v->n = n;
            v->ref = 1;
            CoCreateFreeThreadedMarshaler((IUnknown *)&v->vt_view, &v->ftm);
            a->files = (IUnknown *)&v->vt_view;
        } else {
            free(items);
            free(v);
            if (SUCCEEDED(hr)) {
                hr = E_OUTOFMEMORY;
            }
        }
    }
    if (a->files) {
        a->files->lpVtbl->AddRef(a->files);
        *o = a->files;
        hr = S_OK;
    }
    /* never S_OK with no vector: the app dereferences it */
    else if (SUCCEEDED(hr)) {
        hr = E_FAIL;
    }
    ReleaseSRWLockExclusive(&a->files_lk);
    return hr;
}
static HRESULT WINAPI fa_get_verb(void *i, void **o)
{
    LArgs *a = LA_FROM(i, vt_file);
    *o = hs_new(a->verb ? a->verb : L"");
    return S_OK;
}
/* get_NeighboringFilesQuery: a query over the folder of the first activated file (what a viewer's previous/next
   buttons walk). NULL when there is none, as when Win10's caller passed no query. */
static HRESULT WINAPI fa_get_neighbors(void *i, void **o)
{
    LArgs *a = LA_FROM(i, vt_neighbors);
    HRESULT hr = S_OK;
    *o = NULL;
    AcquireSRWLockExclusive(&a->files_lk);
    if (!a->neighbors && a->npaths) {
        WCHAR *folder = _wcsdup(a->paths[0]);
        WCHAR *name = folder ? wcsrchr(folder, L'\\') : NULL;
        IUnknown *item = NULL;
        void *ops = NULL;
        if (name) {
            /* a drive's root keeps its backslash */
            name[name > folder && name[-1] == L':'] = 0;
            item = make_storage_item(folder, &hr);
        }
        if (item) {
            hr = item->lpVtbl->QueryInterface(item, &SH_IID_IStorageFolderQueryOperations, &ops);
            item->lpVtbl->Release(item);
        }
        if (ops) {
            /* CreateFileQuery() */
            hr = WXR_SLOT(ops, 7, HRESULT(WINAPI *)(void *, IUnknown **))(ops, &a->neighbors);
            wxr_Release(ops);
        }
        free(folder);
    }
    if (a->neighbors) {
        a->neighbors->lpVtbl->AddRef(a->neighbors);
        *o = a->neighbors;
    }
    ReleaseSRWLockExclusive(&a->files_lk);
    slog("[shell] args.NeighboringFilesQuery -> %s (0x%08lX)", *o ? "query" : "none", (unsigned long)hr);
    return S_OK;
}
/* get_CallerPackageFamilyName: "" for a desktop caller */
static HRESULT WINAPI fa_get_caller(void *i, void **o)
{
    (void)i;
    *o = NULL;
    return S_OK;
}
static const void *const lvt_file[] = {LA_HEAD(vt_file), fa_get_files, fa_get_verb};
static const void *const lvt_neighbors[] = {LA_HEAD(vt_neighbors), fa_get_neighbors};
static const void *const lvt_caller[] = {LA_HEAD(vt_caller), fa_get_caller};
static IUnknown *make_file_args_n(WCHAR *const *paths, int n, const WCHAR *verb)
{
    LArgs *a;
    int k;
    if (n < 1 || !hs_full() || !(a = (LArgs *)calloc(1, sizeof *a))) {
        return NULL;
    }
    a->vt_activated = lvt_activated;
    a->vt_launch = lvt_launch;
    a->vt_launch2 = lvt_launch2;
    a->vt_appview = lvt_appview;
    a->vt_prelaunch = lvt_prelaunch;
    a->vt_viewswitch = lvt_viewswitch;
    a->vt_withuser = lvt_withuser;
    a->vt_init = lvt_init;
    a->vt_utok = lvt_utok;
    a->vt_file = lvt_file;
    a->vt_neighbors = lvt_neighbors;
    a->vt_caller = lvt_caller;
    a->ref = 1;
    a->splash = make_splash();
    a->arguments = hs_new(L"");
    a->tile_id = hs_new(L"");
    a->kind = 3;
    InitializeSRWLock(&a->files_lk);
    if ((a->paths = (WCHAR **)calloc(n, sizeof *a->paths))) {
        for (k = 0; k < n; k++) {
            if ((a->paths[a->npaths] = _wcsdup(paths[k]))) {
                a->npaths++;
            }
        }
    }
    a->verb = verb && *verb ? _wcsdup(verb) : NULL;
    CoCreateFreeThreadedMarshaler((IUnknown *)&a->vt_activated, &a->ftm);
    slog("[shell] file activation: %d item(s), first %ls, verb '%ls'", n, paths[0], verb ? verb : L"");
    return (IUnknown *)&a->vt_activated;
}
/* IProtocolActivatedEventArgs::get_Uri: a Windows.Foundation.Uri of the activated URI (paths[0]), made on first call */
static const GUID SH_IID_IUriRuntimeClassFactory = {
        0x44A9796F, 0x723E, 0x4FDF, {0xA2, 0x18, 0x03, 0x3E, 0x75, 0xB0, 0xC0, 0x84}};
typedef HRESULT(WINAPI *PCreateUri)(void *self, void *hs, void **out);
static HRESULT WINAPI pa_get_uri(void *i, void **o)
{
    LArgs *a = LA_FROM(i, vt_proto);
    HRESULT hr = S_OK;
    *o = NULL;
    AcquireSRWLockExclusive(&a->files_lk);
    if (!a->uri && a->npaths) {
        IUnknown *af = (IUnknown *)uri_factory();
        void *fac = NULL, *hs = hs_new(a->paths[0]);
        if (SUCCEEDED(hr = af->lpVtbl->QueryInterface(af, &SH_IID_IUriRuntimeClassFactory, &fac)) && fac) {
            hr = WXR_SLOT(fac, 6, PCreateUri)(fac, hs, (void **)&a->uri);
            ((IUnknown *)fac)->lpVtbl->Release((IUnknown *)fac);
        }
        p_hsdel(hs);
        slog("[shell] args.Uri %ls -> 0x%08lX", a->paths[0], (unsigned long)hr);
    }
    if (a->uri) {
        a->uri->lpVtbl->AddRef(a->uri);
        *o = a->uri;
        hr = S_OK;
    } else if (SUCCEEDED(hr)) {
        hr = E_FAIL;
    }
    ReleaseSRWLockExclusive(&a->files_lk);
    return hr;
}
/* ...WithCallerPackageFamilyNameAndData: no caller package (the shell launched it), an empty ValueSet */
static HRESULT WINAPI pa_get_caller(void *i, void **o)
{
    (void)i;
    *o = hs_new(L"");
    return S_OK;
}
static HRESULT WINAPI pa_get_data(void *i, void **o)
{
    LArgs *a = LA_FROM(i, vt_proto2);
    AcquireSRWLockExclusive(&a->files_lk);
    if (!a->data) {
        void *hs = hs_new(L"Windows.Foundation.Collections.ValueSet");
        RoActivateInstance(hs, (void **)&a->data);
        p_hsdel(hs);
    }
    if (a->data) {
        a->data->lpVtbl->AddRef(a->data);
    }
    *o = a->data;
    ReleaseSRWLockExclusive(&a->files_lk);
    return S_OK;
}
static const void *const lvt_proto[] = {LA_HEAD(vt_proto), pa_get_uri};
static const void *const lvt_proto2[] = {LA_HEAD(vt_proto2), pa_get_caller, pa_get_data};
static IUnknown *make_protocol_args(const WCHAR *uri)
{
    LArgs *a;
    if (!uri || !*uri || !hs_full() || !(a = (LArgs *)calloc(1, sizeof *a))) {
        return NULL;
    }
    a->vt_activated = lvt_activated;
    a->vt_launch = lvt_launch;
    a->vt_launch2 = lvt_launch2;
    a->vt_appview = lvt_appview;
    a->vt_prelaunch = lvt_prelaunch;
    a->vt_viewswitch = lvt_viewswitch;
    a->vt_withuser = lvt_withuser;
    a->vt_init = lvt_init;
    a->vt_utok = lvt_utok;
    a->vt_file = lvt_file;
    a->vt_neighbors = lvt_neighbors;
    a->vt_caller = lvt_caller;
    a->vt_proto = lvt_proto;
    a->vt_proto2 = lvt_proto2;
    a->ref = 1;
    a->splash = make_splash();
    a->arguments = hs_new(L"");
    a->tile_id = hs_new(L"");
    a->kind = 4;
    InitializeSRWLock(&a->files_lk);
    if ((a->paths = (WCHAR **)calloc(1, sizeof *a->paths)) && (a->paths[0] = _wcsdup(uri))) {
        a->npaths = 1;
    }
    CoCreateFreeThreadedMarshaler((IUnknown *)&a->vt_activated, &a->ftm);
    {
        char u8[600];
        WideCharToMultiByte(CP_UTF8, 0, uri, -1, u8, sizeof u8, NULL, NULL);
        u8[sizeof u8 - 1] = 0;
        slog("[shell] protocol activation: %s", u8);
    }
    return (IUnknown *)&a->vt_activated;
}
static IUnknown *make_file_args(WCHAR *path)
{
    return make_file_args_n(&path, 1, NULL);
}
/* the file path the app was activated with: the first command-line argument that is not a switch (skips the exe and
   -ServerName) and names an existing file */
static int activation_file_arg(WCHAR *out, int cap)
{
    typedef LPWSTR *(WINAPI * PCLA)(LPCWSTR, int *);
    static PCLA cla;
    static int tried;
    LPWSTR *av = NULL;
    int n = 0, i, got = 0;
    if (!tried) {
        HMODULE h = LoadLibraryA("shell32.dll");
        cla = h ? (PCLA)GetProcAddress(h, "CommandLineToArgvW") : NULL;
        tried = 1;
    }
    if (!cla || !(av = cla(GetCommandLineW(), &n))) {
        return 0;
    }
    for (i = 1; i < n; i++) {
        if (av[i][0] == L'-' || av[i][0] == L'/' || !wcschr(av[i], L'\\')) {
            continue;
        }
        lstrcpynW(out, av[i], cap);
        got = 1;
        break;
    }
    LocalFree(av);
    return got && GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES;
}

static IUnknown *make_launch_args(const WCHAR *arguments)
{
    LArgs *a = (LArgs *)calloc(1, sizeof *a);
    if (!a || !hs_full()) {
        return NULL;
    }
    a->vt_activated = lvt_activated;
    a->vt_launch = lvt_launch;
    a->vt_launch2 = lvt_launch2;
    a->vt_appview = lvt_appview;
    a->vt_prelaunch = lvt_prelaunch;
    a->vt_viewswitch = lvt_viewswitch;
    a->vt_withuser = lvt_withuser;
    a->vt_init = lvt_init;
    a->vt_utok = lvt_utok;
    a->ref = 1;
    a->splash = make_splash();
    a->arguments = hs_new(arguments);
    a->tile_id = hs_new(L"");
    CoCreateFreeThreadedMarshaler((IUnknown *)&a->vt_activated, &a->ftm);
    return (IUnknown *)&a->vt_activated;
}

/* ---------------- activation records (kept by the broker: broker\wxract.inc) ----------------
   The broker keeps what an activation carries (kind, verb, launch arguments, items: any characters, any number) and
   starts the app with WXR_ACTIVATION=<id> in its environment; DllMain takes the variable out again (g_act_id), so the
   app's own child processes do not inherit it. The layer fetches the record once over the broker's pipe. */
typedef struct {
    int kind; /* ActivationKind: 0 Launch, 3 File, 4 Protocol; ACT_KIND_OBJECT (wxrmodal.inc) */
    WCHAR *verb, *args, **items;
    int n;
} ActRec;
static void actrec_free(ActRec *r)
{
    while (r->n > 0) {
        free(r->items[--r->n]);
    }
    free(r->items);
    free(r->verb);
    free(r->args);
    memset(r, 0, sizeof *r);
}
static WCHAR *act_wdup(const char *s, int len)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, len, NULL, 0);
    WCHAR *w = (WCHAR *)malloc((n + 1) * sizeof(WCHAR));
    if (w) {
        MultiByteToWideChar(CP_UTF8, 0, s, len, w, n);
        w[n] = 0;
    }
    return w;
}
/* "getact\t<id>" -> "ok\t<kind>\t<verb>\t<args>[\t<item>]..." (UTF-8) */
static int act_fetch(DWORD id, ActRec *r)
{
    WCHAR pn[96];
    char req[40], *rep = (char *)malloc(65536), *f[4], *p;
    DWORD n = 0;
    int k, cap = 0;
    memset(r, 0, sizeof *r);
    if (!rep) {
        return 0;
    }
    /* this root's broker: the one that started us and set WXR_ROOT */
    wxr_broker_pipe_w(g_wxr_root, pn, 96);
    sprintf(req, "getact\t%lu", (unsigned long)id);
    if (!CallNamedPipeW(pn, req, (DWORD)strlen(req), rep, 65535, &n, 5000)) {
        slog("[shell] activation %lu: broker not reachable (%lu)", (unsigned long)id, GetLastError());
        free(rep);
        return 0;
    }
    rep[n] = 0;
    if (strncmp(rep, "ok\t", 3)) {
        slog("[shell] activation %lu: %s", (unsigned long)id, rep);
        free(rep);
        return 0;
    }
    /* kind, verb, args; the items follow the args field only when there are some */
    p = rep + 3;
    for (k = 0; k < 3; k++) {
        f[k] = p;
        if ((p = strchr(p, '\t'))) {
            *p++ = 0;
        } else if (k == 2) {
            p = f[2] + strlen(f[2]);
        } else {
            free(rep);
            return 0;
        }
    }
    f[3] = p;
    r->kind = atoi(f[0]);
    r->verb = act_wdup(f[1], -1);
    r->args = act_wdup(f[2], -1);
    for (p = f[3]; *p;) {
        char *e = strchr(p, '\t');
        int len = e ? (int)(e - p) : (int)strlen(p);
        if (r->n == cap) {
            cap = cap ? cap * 2 : 8;
            r->items = (WCHAR **)realloc(r->items, cap * sizeof *r->items);
        }
        if (len && (r->items[r->n] = act_wdup(p, len))) {
            r->n++;
        }
        p += len + (e ? 1 : 0);
    }
    free(rep);
    {
        /* UTF-8 (msvcrt's %ls stops at the first character the C locale cannot convert) */
        char v8[64], a8[200], i8[300];
        WideCharToMultiByte(CP_UTF8, 0, r->verb ? r->verb : L"", -1, v8, sizeof v8, NULL, NULL);
        WideCharToMultiByte(CP_UTF8, 0, r->args ? r->args : L"", -1, a8, sizeof a8, NULL, NULL);
        WideCharToMultiByte(CP_UTF8, 0, r->n ? r->items[0] : L"", -1, i8, sizeof i8, NULL, NULL);
        v8[sizeof v8 - 1] = a8[sizeof a8 - 1] = i8[sizeof i8 - 1] = 0;
        slog("[shell] activation %lu: kind %d, %d item(s), verb '%s', args '%s', first '%s'", (unsigned long)id,
             r->kind, r->n, v8, a8, i8);
    }
    return 1;
}
/* ACT_KIND_OBJECT (wxrmodal.inc): the caller's own IActivatedEventArgs, marshaled in hex; NULL when it does not
   unmarshal */
static IUnknown *act_unmarshal(const WCHAR *hex)
{
    SIZE_T len = (SIZE_T)lstrlenW(hex) / 2, k;
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, len ? len : 1);
    BYTE *b = g ? (BYTE *)GlobalLock(g) : NULL;
    IStream *s = NULL;
    IUnknown *o = NULL;
    HRESULT hr = E_OUTOFMEMORY;
    if (!b) {
        if (g) {
            GlobalFree(g);
        }
        return NULL;
    }
    for (k = 0; k < len; k++) {
        unsigned v = 0;
        swscanf(hex + k * 2, L"%2x", &v);
        b[k] = (BYTE)v;
    }
    GlobalUnlock(g);
    if (SUCCEEDED(hr = CreateStreamOnHGlobal(g, TRUE, &s))) {
        ps_ensure();
        hr = CoUnmarshalInterface(s, &mx_iid_actargs, (void **)&o);
        s->lpVtbl->Release(s);
    } else {
        GlobalFree(g);
    }
    slog("[shell] the caller's args object (%u bytes): unmarshal 0x%08lX", (unsigned)len, (unsigned long)hr);
    return SUCCEEDED(hr) ? o : NULL;
}
/* the event args of a record, and its contract */
static IUnknown *act_args(const ActRec *r, void **contract)
{
    if (r->kind == ACT_KIND_OBJECT && r->n) {
        IUnknown *o = act_unmarshal(r->items[0]);
        if (o) {
            *contract = hs_new(r->verb && *r->verb ? r->verb : L"Windows.Launch");
            return o;
        }
    }
    if (r->kind == 3 && r->n) {
        *contract = hs_new(L"Windows.File");
        return make_file_args_n(r->items, r->n, r->verb);
    }
    if (r->kind == 4 && r->n) {
        *contract = hs_new(L"Windows.Protocol");
        return make_protocol_args(r->items[0]);
    }
    *contract = hs_new(L"Windows.Launch");
    return make_launch_args(r->args ? r->args : L"");
}
/* the activation this process was started with (fetched once) */
static ActRec g_first_act;
static int g_first_act_state; /* 0 not asked yet, 1 have it, 2 none */
static SRWLOCK g_first_act_lk = SRWLOCK_INIT;
static ActRec *first_activation(void)
{
    AcquireSRWLockExclusive(&g_first_act_lk);
    if (!g_first_act_state) {
        g_first_act_state = g_act_id && act_fetch(g_act_id, &g_first_act) ? 1 : 2;
    }
    ReleaseSRWLockExclusive(&g_first_act_lk);
    return g_first_act_state == 1 ? &g_first_act : NULL;
}
/* the caller's own args object of an ACT_KIND_OBJECT activation (the sign-in window, src\msa\ui, is started that way by the modal
   launch): the unmarshaled IActivatedEventArgs, S_FALSE when this process was not started with one */
__declspec(dllexport) HRESULT WINAPI WxrGetActivationObject(void **out)
{
    ActRec *r = first_activation();
    IUnknown *o;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (!r || r->kind != ACT_KIND_OBJECT || !r->n || !(o = act_unmarshal(r->items[0]))) {
        return S_FALSE;
    }
    *out = o;
    return S_OK;
}/* AppInstance.GetActivatedEventArgs (the Windows App SDK / packaged-Win32 path, which does not use
   RegisterActivatableApplication; rtstub forwards here): File/ProtocolActivatedEventArgs for those, else S_FALSE
   (plain launch). The broker's record first; a file on the command line (wxrrun, an older broker) otherwise. */
__declspec(dllexport) HRESULT WINAPI WxrGetActivatedEventArgs(void **out)
{
    WCHAR fp[MAX_PATH * 2];
    ActRec *r;
    IUnknown *a = NULL;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if ((r = first_activation())) {
        if (r->kind == 3 && r->n) {
            a = make_file_args_n(r->items, r->n, r->verb);
        } else if (r->kind == 4 && r->n) {
            a = make_protocol_args(r->items[0]);
        }
    } else if (activation_file_arg(fp, MAX_PATH * 2)) {
        a = make_file_args(fp);
    }
    if (!a) {
        return S_FALSE;
    }
    *out = a;
    return S_OK;
}

/* ---------------- ActivatableApplicationRegistrar ---------------- */
typedef struct {
    const void *vt;
    LONG ref;
    IUnknown *app;
} Registrar;
typedef HRESULT(WINAPI *PActivate)(void *self, void *aumid, void *contract, void *actid, void *extra, IUnknown *args,
                                   unsigned long long cookie, UINT32 options);
/* the app's IActivatableApplication (twinapi.appcore, private): 6 Activate */
WXR_INLINE HRESULT app_Activate(void *app, void *aumid, void *contract, void *actid, void *extra, IUnknown *args,
                                unsigned long long cookie, UINT32 options)
{
    return WXR_SLOT(app, 6, PActivate)(app, aumid, contract, actid, extra, args, cookie, options);
}
typedef struct {
    Registrar *r;
    IUnknown *args;
    void *app, *aumid, *contract, *actid, *extra;
    HRESULT hr;
    HANDLE done;
    int later;
} ActCtx;
/* the view thread while it takes a later activation: CoreApplicationViewAgileContainer::ActivateInternal asserts its
   caller is in the MTA (IsMTA, else FailFast_Unexpected), then calls the view directly. On Windows 10 that view
   pointer is a proxy, so the call lands on the view thread; here it is the view itself (CoreWindow's
   CheckThreadAccess refuses other threads). So the activation runs on the view thread, and only twinapi.appcore's
   check on it reads MTA: the app's own code still sees its real apartment. */
static volatile DWORD g_view_as_mta_tid;
HRESULT WINAPI WxrCoGetApartmentType(APTTYPE *t, APTTYPEQUALIFIER *q)
{
    typedef HRESULT(WINAPI * F)(APTTYPE *, APTTYPEQUALIFIER *);
    static F real;
    if (!real) {
        real = (F)GetProcAddress(ole32_mod(), "CoGetApartmentType");
    }
    if (g_view_as_mta_tid && g_view_as_mta_tid == GetCurrentThreadId() && t && q) {
        HMODULE from = NULL;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)__builtin_return_address(0), &from) &&
            from == GetModuleHandleW(L"twinapi.appcore.dll")) {
            *t = APTTYPE_MTA;
            *q = APTTYPEQUALIFIER_NONE;
            return S_OK;
        }
    }
    return real ? real(t, q) : E_NOTIMPL;
}
/* runs on the view thread: CoreApplicationView and DXamlCore are per-thread. Delivered from the view thread's
   dispatcher wait (view_call_poll in CoMsgWaitInProcessEvents); an APC only if the thread never gets there. */
static VOID CALLBACK shell_activate_apc(ULONG_PTR p)
{
    ActCtx *c = (ActCtx *)p;
    slog("[shell] Activate on view thread %lu%s", GetCurrentThreadId(), c->later ? " (running app)" : "");
    if (c->later) {
        g_view_as_mta_tid = GetCurrentThreadId();
    }
    c->hr = app_Activate(c->app, c->aumid, c->contract, c->actid, c->extra, c->args, 0, 0);
    g_view_as_mta_tid = 0;
    SetEvent(c->done);
}
/* hands one activation to the app (IActivatableApplication::Activate on its view thread); later = the app is
   already running (see g_view_as_mta_tid) */
static HRESULT shell_deliver(Registrar *r, IUnknown *args, void *contract, int later)
{
    HRESULT hr;
    ActCtx c;
    int tries;
    WCHAR au[300] = L"App";
    UINT32 n = 300;
    memset(&c, 0, sizeof c);
    c.r = r;
    c.args = args;
    c.contract = contract;
    if (GetCurrentApplicationUserModelId(&n, au)) {
        lstrcpyW(au, L"App");
    }
    hr = r->app->lpVtbl->QueryInterface(r->app, &SH_IID_IActivatableApplication, &c.app);
    if (FAILED(hr)) {
        slog("[shell] app does not expose IActivatableApplication: 0x%08lX", (unsigned long)hr);
        return hr;
    }
    c.aumid = hs_new(au);
    c.actid = hs_new(L"");
    c.extra = hs_new(L"");
    c.later = later;
    c.done = CreateEventW(NULL, FALSE, FALSE, NULL);
    for (tries = 0; tries < 200 && !g_view_tid; tries++) {
        Sleep(50);
    }
    if (g_view_tid) {
        for (tries = 0; tries < 40; tries++) {
            c.hr = E_FAIL;
            ResetEvent(c.done);
            g_view_call_arg = (ULONG_PTR)&c;
            InterlockedExchangePointer((void *volatile *)&g_view_call, (void *)shell_activate_apc);
            /* done is auto-reset: wait again only if this one timed out */
            if (WaitForSingleObject(c.done, 15000) != WAIT_OBJECT_0) {
                if (InterlockedExchangePointer((void *volatile *)&g_view_call, NULL)) {
                    /* not picked up: the view thread is not in its dispatcher wait */
                    HANDLE th = OpenThread(THREAD_SET_CONTEXT, FALSE, g_view_tid);
                    if (!th) {
                        slog("[shell] cannot open view thread %lu: %lu", g_view_tid, GetLastError());
                        break;
                    }
                    slog("[shell] Activate: view thread not in its dispatcher wait, queued as an APC");
                    if (!QueueUserAPC(shell_activate_apc, th, (ULONG_PTR)&c)) {
                        CloseHandle(th);
                        break;
                    }
                    CloseHandle(th);
                }
                if (WaitForSingleObject(c.done, 120000) != WAIT_OBJECT_0) {
                    slog("[shell] Activate did not complete in 120 s");
                    break;
                }
            }
            if (c.hr != E_POINTER) {
                break;
            }
            Sleep(50);
        }
        hr = c.hr;
    } else {
        slog("[shell] no view thread appeared; activating on the MTA thread");
        hr = app_Activate(c.app, c.aumid, c.contract, c.actid, c.extra, c.args, 0, 0);
    }
    slog("[shell] Activate returned 0x%08lX", (unsigned long)hr);
    return hr;
}
/* later activations of this running app: a single-instance UWP app gets them here instead of a second process
   starting. \\.\pipe\wxr.app.<pid>: the broker sends "activate\t<id>" (its record), the reply is "ok". */
static DWORD WINAPI shell_app_pipe_thread(void *arg)
{
    Registrar *r = (Registrar *)arg;
    WCHAR pn[64];
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    _snwprintf(pn, 64, L"\\\\.\\pipe\\wxr.app.%lu", (unsigned long)GetCurrentProcessId());
    for (;;) {
        HANDLE p = CreateNamedPipeW(pn, PIPE_ACCESS_DUPLEX,
                                    PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT |
                                            0x8 /* PIPE_REJECT_REMOTE_CLIENTS */,
                                    1, 512, 512, 0, NULL);
        char req[128];
        DWORD n = 0, id = 0;
        if (p == INVALID_HANDLE_VALUE) {
            slog("[shell] app activation pipe: CreateNamedPipe failed %lu", GetLastError());
            return 0;
        }
        if ((ConnectNamedPipe(p, NULL) || GetLastError() == ERROR_PIPE_CONNECTED) &&
            ReadFile(p, req, sizeof req - 1, &n, NULL)) {
            req[n] = 0;
            if (!strncmp(req, "activate\t", 9)) {
                id = strtoul(req + 9, NULL, 10);
            }
            WriteFile(p, id ? "ok" : "error", id ? 2 : 5, &n, NULL);
            FlushFileBuffers(p);
        }
        DisconnectNamedPipe(p);
        CloseHandle(p);
        if (id) {
            ActRec rec;
            if (act_fetch(id, &rec)) {
                void *contract = NULL;
                IUnknown *args = act_args(&rec, &contract);
                slog("[shell] activation %lu for the running app", (unsigned long)id);
                if (args) {
                    shell_deliver(r, args, contract, 1);
                }
                actrec_free(&rec);
            }
        }
    }
}
static DWORD WINAPI shell_activate_thread(void *arg)
{
    Registrar *r = (Registrar *)arg;
    HRESULT hrc = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IUnknown *args = NULL;
    void *contract = NULL;
    ActRec *rec = first_activation();
    WCHAR fp[MAX_PATH * 2];
    HANDLE t;
    if (rec) {
        args = act_args(rec, &contract);
    } else if (activation_file_arg(fp, MAX_PATH * 2) && (args = make_file_args(fp))) {
        contract = hs_new(L"Windows.File");
    } else {
        args = make_launch_args(L"");
        contract = hs_new(L"Windows.Launch");
    }
    shell_deliver(r, args, contract, 0);
    wxr_splash_activated();
    if ((t = CreateThread(NULL, 0, shell_app_pipe_thread, r, 0, NULL))) {
        CloseHandle(t);
    }
    if (SUCCEEDED(hrc)) {
        CoUninitialize();
    }
    return 0;
}
static HRESULT WINAPI reg_qi(void *i, REFIID iid, void **o)
{
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IActivatableApplicationRegistrar, 16)) {
        InterlockedIncrement(&((Registrar *)i)->ref);
        *o = i;
        return S_OK;
    }
    {
        char g[48];
        guid_str(iid, g);
        slog("[shell] registrar: no interface %s", g);
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI reg_ar(void *i)
{
    return InterlockedIncrement(&((Registrar *)i)->ref);
}
static ULONG WINAPI reg_rl(void *i)
{
    return InterlockedDecrement(&((Registrar *)i)->ref);
}
static HRESULT WINAPI reg_register(void *i, IUnknown *app)
{
    Registrar *r = (Registrar *)i;
    HANDLE t;
    slog("[shell] RegisterActivatableApplication(%p)", (void *)app);
    if (!app) {
        return E_INVALIDARG;
    }
    app->lpVtbl->AddRef(app);
    r->app = app;
    t = CreateThread(NULL, 0, shell_activate_thread, r, 0, NULL);
    if (t) {
        CloseHandle(t);
    }
    return S_OK;
}
static HRESULT WINAPI reg_other(void *i)
{
    (void)i;
    slog("[shell] registrar: unexpected method");
    return E_NOTIMPL;
}
static const void *const rvt_registrar[] = {reg_qi, reg_ar, reg_rl, reg_register, reg_other, reg_other, reg_other};
static Registrar g_registrar = {rvt_registrar, 1, NULL};

/* ---------------- INavigationClient stand-in (slot-for-slot with CoreUIComponents' NavigationClient; 138 slots)
   ---------------- */
typedef struct {
    const void *vt_client, *vt_prepare;
    IUnknown *ftm;
    LONG ref;
} NavClient;
static const GUID SH_IID_INavPrepare = {0x075BE329, 0x825A, 0x4F2A, {0xA8, 0xAF, 0xCD, 0x2F, 0x9A, 0x81, 0x02, 0xEC}};
static const GUID SH_IID_IAsyncActionX = {0x5A648006, 0x843A, 0x4DA9, {0x86, 0x5B, 0x9D, 0x26, 0xE5, 0xDF, 0xAD, 0x7B}};
static const GUID SH_IID_IAsyncInfoX = {0x00000036, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID SH_IID_ICoreWindowNavigation = {
        0xBB4CBBE9, 0x65AF, 0x4730, {0x9E, 0xD2, 0xAB, 0xBD, 0xB5, 0xCC, 0x15, 0xB9}};
static const GUID SH_IID_ICoreWindow = {0x79B9D5F2, 0x879E, 0x4B89, {0xB7, 0x98, 0x79, 0xE4, 0x75, 0x98, 0x03, 0x0C}};
static const GUID SH_IID_ICoreWindowBroker = {
        0x0F4ACCB1, 0xD8F9, 0x4011, {0xBA, 0x37, 0x25, 0x57, 0x92, 0x5A, 0x78, 0xCF}};
static const GUID SH_IID_ICoreWindowFactory = {
        0xCD292360, 0x2763, 0x4085, {0x8A, 0x9F, 0x74, 0xB2, 0x24, 0xA2, 0x91, 0x75}};
static const GUID SH_IID_IConfigureWindowFactory = {
        0x601D51E3, 0x801E, 0x49C9, {0xBB, 0xFA, 0xFE, 0x29, 0xA6, 0x62, 0xAE, 0xAD}};
static const GUID SH_CLSID_CoreWindowBroker = {
        0x3480A401, 0xBDE9, 0x4407, {0xBC, 0x02, 0x79, 0x8A, 0x86, 0x6A, 0xC0, 0x51}};
static NavClient *nav_of_prepare(void *i)
{
    return (NavClient *)((char *)i - offsetof(NavClient, vt_prepare));
}

/* completed IAsyncAction (PrepareToActivate has nothing to wait for) */
typedef struct {
    const void *vt_action, *vt_info;
    IUnknown *ftm;
    LONG ref;
} DoneAction;
static DoneAction *da_of_info(void *i)
{
    return (DoneAction *)((char *)i - offsetof(DoneAction, vt_info));
}
static HRESULT WINAPI da_qi(void *i, REFIID iid, void **o)
{
    DoneAction *a = (DoneAction *)i;
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IInspectable, 16) ||
        !memcmp(iid, &SH_IID_IAsyncActionX, 16)) {
        *o = &a->vt_action;
    } else if (!memcmp(iid, &SH_IID_IAsyncInfoX, 16)) {
        *o = &a->vt_info;
    } else if (a->ftm && (!memcmp(iid, &SH_IID_IMarshal, 16) || !memcmp(iid, &SH_IID_IAgileObject, 16))) {
        return a->ftm->lpVtbl->QueryInterface(a->ftm, iid, o);
    } else {
        *o = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&a->ref);
    return S_OK;
}
static ULONG WINAPI da_ar(void *i)
{
    return InterlockedIncrement(&((DoneAction *)i)->ref);
}
static ULONG WINAPI da_rl(void *i)
{
    DoneAction *a = (DoneAction *)i;
    LONG r = InterlockedDecrement(&a->ref);
    if (!r) {
        if (a->ftm) {
            a->ftm->lpVtbl->Release(a->ftm);
        }
        free(a);
    }
    return r;
}
static HRESULT WINAPI da_info_qi(void *i, REFIID iid, void **o)
{
    return da_qi(da_of_info(i), iid, o);
}
static ULONG WINAPI da_info_ar(void *i)
{
    return da_ar(da_of_info(i));
}
static ULONG WINAPI da_info_rl(void *i)
{
    return da_rl(da_of_info(i));
}
static HRESULT WINAPI da_class(void *i, void **hs)
{
    (void)i;
    *hs = hs_new(L"Windows.Foundation.IAsyncAction");
    return *hs ? S_OK : E_FAIL;
}
static HRESULT WINAPI da_put_completed(void *i, IUnknown *h)
{
    if (!h) {
        return S_OK;
    }
    {
        void **vt = WXR_VTBL(h);
        return ((HRESULT(WINAPI *)(void *, void *, int))vt[3])(h, i, 1 /* Completed */);
    }
}
static HRESULT WINAPI da_get_completed(void *i, IUnknown **h)
{
    (void)i;
    *h = NULL;
    return S_OK;
}
static HRESULT WINAPI da_results(void *i)
{
    (void)i;
    return S_OK;
}
static HRESULT WINAPI da_id(void *i, UINT32 *id)
{
    (void)i;
    *id = 1;
    return S_OK;
}
static HRESULT WINAPI da_status(void *i, int *s)
{
    (void)i;
    *s = 1;
    return S_OK;
}
static HRESULT WINAPI da_errcode(void *i, HRESULT *h)
{
    (void)i;
    *h = S_OK;
    return S_OK;
}
static HRESULT WINAPI da_ok(void *i)
{
    (void)i;
    return S_OK;
}
static const void *const dvt_action[] = {
        da_qi, da_ar, da_rl, la_iids, da_class, la_trust, da_put_completed, da_get_completed, da_results};
static const void *const dvt_info[] = {da_info_qi, da_info_ar, da_info_rl, da_id, da_status, da_errcode, da_ok, da_ok};
static HRESULT make_done_action(void **out)
{
    DoneAction *a = (DoneAction *)calloc(1, sizeof *a);
    if (!a) {
        return E_OUTOFMEMORY;
    }
    a->vt_action = dvt_action;
    a->vt_info = dvt_info;
    a->ref = 1;
    CoCreateFreeThreadedMarshaler((IUnknown *)&a->vt_action, &a->ftm);
    *out = &a->vt_action;
    return S_OK;
}

static HRESULT WINAPI nv_ok(void)
{
    return S_OK;
}
static HRESULT WINAPI nv_notimpl(void)
{
    log_callers("E_NOTIMPL from a stand-in slot");
    return E_NOTIMPL;
}
static HRESULT WINAPI nv_b0(void *t, unsigned char *v)
{
    (void)t;
    if (!v) {
        return E_POINTER;
    }
    *v = 0;
    return S_OK;
}
static HRESULT WINAPI nv_b1(void *t, unsigned char *v)
{
    (void)t;
    if (!v) {
        return E_POINTER;
    }
    *v = 1;
    return S_OK;
}
static HRESULT WINAPI nv_p0(void *t, void **v)
{
    (void)t;
    if (!v) {
        return E_POINTER;
    }
    *v = NULL;
    return S_OK;
}
static HRESULT WINAPI nv_p0_ni(void *t, void **v)
{
    (void)t;
    if (v) {
        *v = NULL;
    }
    return E_NOTIMPL;
}
static HRESULT WINAPI nv_i0(void *t, int *v)
{
    (void)t;
    if (!v) {
        return E_POINTER;
    }
    *v = 0;
    return S_OK;
}
static HRESULT WINAPI nv_i1(void *t, int *v)
{
    (void)t;
    if (!v) {
        return E_POINTER;
    }
    *v = 1;
    return S_OK;
}
static HRESULT WINAPI nv_u100(void *t, int *v)
{
    (void)t;
    if (!v) {
        return E_POINTER;
    }
    *v = 100;
    return S_OK;
}
static HRESULT WINAPI nv_u64z(void *t, unsigned long long *v)
{
    (void)t;
    if (!v) {
        return E_POINTER;
    }
    *v = 0;
    return S_OK;
}
static HRESULT WINAPI nv_d0(void *t, double *v)
{
    (void)t;
    if (!v) {
        return E_POINTER;
    }
    *v = 0;
    return S_OK;
}
static HRESULT WINAPI nv_tok(void *t, void *h, unsigned long long *tok)
{
    (void)t;
    (void)h;
    if (!tok) {
        return E_POINTER;
    }
    *tok = 0;
    return S_OK;
}
static HRESULT WINAPI nv_size_max(void *t, float *v)
{
    (void)t;
    if (!v) {
        return E_POINTER;
    }
    v[0] = 1280;
    v[1] = 800;
    return S_OK;
}
static HRESULT WINAPI nv_size_zero(void *t, float *v)
{
    (void)t;
    if (!v) {
        return E_POINTER;
    }
    v[0] = 0;
    v[1] = 0;
    return S_OK;
}
static HRESULT WINAPI nv_guid0(void *t, GUID *v)
{
    (void)t;
    if (!v) {
        return E_POINTER;
    }
    memset(v, 0, 16);
    return S_OK;
}
static HWND g_hosted_wnd;
static BOOL wxr_titlebar_host_visible(void)
{
    return g_hosted_wnd && IsWindowVisible(g_hosted_wnd) && !IsIconic(g_hosted_wnd);
}
static void view_size(float *w, float *h)
{
    RECT rc;
    if (g_hosted_wnd && GetClientRect(g_hosted_wnd, &rc) && rc.right > 0 && rc.bottom > 0) {
        *w = (float)rc.right;
        *h = (float)rc.bottom;
    } else {
        *w = 1280;
        *h = 800;
    }
}
static HRESULT WINAPI nv_rect(void *t, float *v)
{
    (void)t;
    if (!v) {
        return E_POINTER;
    }
    v[0] = v[1] = 0;
    view_size(&v[2], &v[3]);
    SLOG_FIRST(4, "[dpi-size] NavigationClient.VisibleBounds -> %gx%g", v[2], v[3]);
    return S_OK;
}
static HRESULT WINAPI nv_viewbounds(void *t, int *v)
{
    float w, h;
    (void)t;
    if (!v) {
        return E_POINTER;
    }
    memset(v, 0, 36);
    view_size(&w, &h);
    v[0] = (int)w;
    v[1] = (int)h;
    SLOG_FIRST(4, "[dpi-size] NavigationClient.ViewBounds -> %dx%d", v[0], v[1]);
    return S_OK;
}
static HRESULT WINAPI nv_activate(void *t, void *window)
{
    (void)t;
    slog("[shell] NavigationClient::OnActivateWindow(%p)", window);
    if (g_hosted_wnd) {
        SendMessageW(g_hosted_wnd, WM_CHANGEUISTATE, MAKEWPARAM(UIS_INITIALIZE, 0), 0);
        PostMessageW(g_hosted_wnd, WM_APP + 0x270, 0, 0);
    }
    return S_OK;
}
static HRESULT WINAPI nv_prepare(void *i, unsigned long long a, void **action)
{
    (void)i;
    (void)a;
    if (!action) {
        return E_POINTER;
    }
    return make_done_action(action);
}
static HRESULT WINAPI nav_qi(void *i, REFIID iid, void **o)
{
    NavClient *n = (NavClient *)i;
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IInspectable, 16)) {
        *o = &n->vt_client;
    } else if (!memcmp(iid, &SH_IID_INavPrepare, 16)) {
        *o = &n->vt_prepare;
    } else if (n->ftm && (!memcmp(iid, &SH_IID_IMarshal, 16) || !memcmp(iid, &SH_IID_IAgileObject, 16))) {
        return n->ftm->lpVtbl->QueryInterface(n->ftm, iid, o);
    } else {
        char g[48];
        guid_str(iid, g);
        slog("[shell] navigation client: no interface %s", g);
        *o = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&n->ref);
    return S_OK;
}
static ULONG WINAPI nav_ar(void *i)
{
    return InterlockedIncrement(&((NavClient *)i)->ref);
}
static ULONG WINAPI nav_rl(void *i)
{
    NavClient *n = (NavClient *)i;
    LONG r = InterlockedDecrement(&n->ref);
    if (!r) {
        if (n->ftm) {
            n->ftm->lpVtbl->Release(n->ftm);
        }
        free(n);
    }
    return r;
}
static HRESULT WINAPI nav_class(void *i, void **hs)
{
    (void)i;
    *hs = hs_new(L"Windows.Phone.UI.Core.ImmersiveNavigationClient");
    return *hs ? S_OK : E_FAIL;
}
static HRESULT WINAPI nav_p_qi(void *i, REFIID iid, void **o)
{
    return nav_qi(nav_of_prepare(i), iid, o);
}
static ULONG WINAPI nav_p_ar(void *i)
{
    return nav_ar(nav_of_prepare(i));
}
static ULONG WINAPI nav_p_rl(void *i)
{
    return nav_rl(nav_of_prepare(i));
}
static const void *nvt_client[138];
static const void *nvt_prepare[7];
static void nav_vt_init(void)
{
    int k;
    static int done;
    if (done) {
        return;
    }
    done = 1;
    for (k = 6; k < 138; k++) {
        nvt_client[k] = nv_ok; /* put_ and void methods: S_OK, arguments ignored */
    }
    nvt_client[0] = nav_qi;
    nvt_client[1] = nav_ar;
    nvt_client[2] = nav_rl;
    nvt_client[3] = la_iids;
    nvt_client[4] = nav_class;
    nvt_client[5] = la_trust;
    nvt_client[6] = nv_p0_ni;
    nvt_client[8] = nv_b1;
    nvt_client[10] = nv_i0;
    nvt_client[12] = nv_rect;
    nvt_client[13] = nvt_client[15] = nvt_client[17] = nvt_client[19] = nv_tok;
    nvt_client[21] = nv_i1;
    nvt_client[22] = nv_activate;
    nvt_client[25] = nv_i1;
    nvt_client[27] = nv_i1;
    nvt_client[28] = nv_viewbounds;
    nvt_client[30] = nv_i0;
    nvt_client[32] = nv_size_max;
    nvt_client[34] = nv_b0;
    nvt_client[36] = nv_d0;
    nvt_client[37] = nv_b0;
    nvt_client[38] = nv_d0;
    nvt_client[39] = nv_d0;
    nvt_client[40] = nv_notimpl;
    nvt_client[41] = nv_i0;
    nvt_client[42] = nv_b0;
    for (k = 44; k <= 66; k += 2) {
        nvt_client[k] = nv_p0; /* TitleBar colour overrides (get at even slots) */
    }
    nvt_client[68] = nv_b0;
    nvt_client[72] = nv_notimpl;
    nvt_client[73] = nv_b0;
    nvt_client[74] = nv_b0;
    nvt_client[76] = nv_b1;
    nvt_client[78] = nv_b1;
    nvt_client[80] = nv_b1;
    nvt_client[82] = nv_b0;
    nvt_client[84] = nv_b0;
    nvt_client[86] = nv_b1;
    nvt_client[88] = nv_b0;
    nvt_client[90] = nv_b0;
    nvt_client[92] = nv_b1;
    nvt_client[94] = nv_b0;
    nvt_client[96] = nv_b0;
    nvt_client[98] = nv_b1;
    nvt_client[100] = nv_p0;
    nvt_client[102] = nv_p0;
    nvt_client[106] = nv_i1;
    nvt_client[107] = nv_i1;
    nvt_client[109] = nv_p0;
    nvt_client[110] = nv_guid0;
    nvt_client[112] = nv_b0;
    nvt_client[113] = nv_i0;
    nvt_client[114] = nv_p0;
    nvt_client[116] = nv_u64z;
    nvt_client[118] = nv_u64z;
    nvt_client[123] = nvt_client[125] = nv_tok;
    nvt_client[127] = nv_i0;
    nvt_client[128] = nv_b0;
    nvt_client[129] = nv_b0;
    nvt_client[130] = nv_b0;
    nvt_client[131] = nv_b1;
    nvt_client[132] = nv_size_max;
    nvt_client[133] = nv_size_zero;
    nvt_client[134] = nv_u100;
    nvt_client[135] = nv_i0;
    nvt_client[136] = nv_p0;
    nvt_prepare[0] = nav_p_qi;
    nvt_prepare[1] = nav_p_ar;
    nvt_prepare[2] = nav_p_rl;
    nvt_prepare[3] = la_iids;
    nvt_prepare[4] = nav_class;
    nvt_prepare[5] = la_trust;
    nvt_prepare[6] = nv_prepare;
}
static HRESULT make_nav_client(IUnknown **out)
{
    NavClient *n;
    nav_vt_init();
    n = (NavClient *)calloc(1, sizeof *n);
    if (!n) {
        return E_OUTOFMEMORY;
    }
    n->vt_client = nvt_client;
    n->vt_prepare = nvt_prepare;
    n->ref = 1;
    CoCreateFreeThreadedMarshaler((IUnknown *)&n->vt_client, &n->ftm);
    *out = (IUnknown *)&n->vt_client;
    return S_OK;
}

/* ---- window client adapter (CoreUIComponents' NavigationClientWindowClientAdapter, Windows 10 19041 slot layout)
   ---- twinapi's ApplicationView, CoreApplicationView and WindowServer ask the shell for window facts through three
   interfaces installed with ICoreWindowAdapterInterop::SetWindowClientAdapter; without one
   ApplicationView.GetForCurrentView() fails. Behaviour follows wine-uwp's clientadapter.c; slot order from
   CoreUIComponents.dll's PDB: IWindowClientAdapter {6d015416} 58 slots (IUnknown based),
   IApplicationViewClientAdapter {f02ee4c8} 35, ICoreApplicationViewClientAdapter {c86d297c} 7. */
static const GUID SH_IID_IWindowClientAdapter = {
        0x6D015416, 0x85E6, 0x48C2, {0x8B, 0x21, 0x66, 0xB2, 0xBE, 0x16, 0x6A, 0xEB}};
static const GUID SH_IID_IApplicationViewClientAdapter = {
        0xF02EE4C8, 0x92B3, 0x48C7, {0x9B, 0x48, 0x3D, 0x0A, 0x0D, 0x2F, 0x1B, 0xF4}};
static const GUID SH_IID_ICoreApplicationViewClientAdapter = {
        0xC86D297C, 0x6302, 0x41AA, {0x9D, 0x05, 0x72, 0x41, 0x29, 0x61, 0x1E, 0x32}};
static const GUID SH_IID_ICoreWindowAdapterInterop = {
        0x7A5B6FD1, 0xCD73, 0x4B6C, {0x9C, 0xF4, 0x2E, 0x86, 0x9E, 0xAF, 0x47, 0x0A}};
static const GUID SH_IID_IAsyncOperationBool = {
        0xCDB5EFB3, 0x5788, 0x509D, {0x9B, 0xE1, 0x71, 0xCC, 0xB8, 0xA3, 0x36, 0x2A}};
typedef struct {
    float w, h;
} VSize;
typedef struct {
    const void *vt_window, *vt_view, *vt_core;
    LONG ref;
    IUnknown *ftm;
    HWND hwnd;
    void *title;
    unsigned char multiview, suppress;
    int launch_mode;
    VSize launch, minsz;
} WinAdapter;
static LONG g_adapter_token;
#define WA_FROM(i, f) ((WinAdapter *)((char *)(i) - offsetof(WinAdapter, f)))
static HRESULT wa_qi(WinAdapter *a, REFIID iid, void **o)
{
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IWindowClientAdapter, 16)) {
        *o = &a->vt_window;
    } else if (!memcmp(iid, &SH_IID_IApplicationViewClientAdapter, 16)) {
        *o = &a->vt_view;
    } else if (!memcmp(iid, &SH_IID_ICoreApplicationViewClientAdapter, 16)) {
        *o = &a->vt_core;
    } else if (a->ftm && (!memcmp(iid, &SH_IID_IMarshal, 16) || !memcmp(iid, &SH_IID_IAgileObject, 16))) {
        return a->ftm->lpVtbl->QueryInterface(a->ftm, iid, o);
    } else {
        *o = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&a->ref);
    return S_OK;
}
static ULONG wa_release(WinAdapter *a)
{
    LONG r = InterlockedDecrement(&a->ref);
    if (!r) {
        if (p_hsdel) {
            p_hsdel(a->title);
        }
        if (a->ftm) {
            a->ftm->lpVtbl->Release(a->ftm);
        }
        free(a);
    }
    return r;
}
/* IAsyncOperation<bool> born completed */
typedef struct {
    const void *vt_op, *vt_info;
    LONG ref;
    unsigned char result;
    IUnknown *handler;
} DoneBool;
static HRESULT WINAPI db_qi(void *i, REFIID iid, void **o)
{
    DoneBool *d = (DoneBool *)i;
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IInspectable, 16) ||
        !memcmp(iid, &SH_IID_IAgileObject, 16) || !memcmp(iid, &SH_IID_IAsyncOperationBool, 16)) {
        *o = &d->vt_op;
    } else if (!memcmp(iid, &SH_IID_IAsyncInfoX, 16)) {
        *o = &d->vt_info;
    } else {
        *o = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&d->ref);
    return S_OK;
}
static ULONG WINAPI db_ar(void *i)
{
    return InterlockedIncrement(&((DoneBool *)i)->ref);
}
static ULONG WINAPI db_rl(void *i)
{
    DoneBool *d = (DoneBool *)i;
    LONG r = InterlockedDecrement(&d->ref);
    if (!r) {
        if (d->handler) {
            d->handler->lpVtbl->Release(d->handler);
        }
        free(d);
    }
    return r;
}
static HRESULT WINAPI dbi_qi(void *i, REFIID iid, void **o)
{
    return db_qi((char *)i - sizeof(void *), iid, o);
}
static ULONG WINAPI dbi_ar(void *i)
{
    return db_ar((char *)i - sizeof(void *));
}
static ULONG WINAPI dbi_rl(void *i)
{
    return db_rl((char *)i - sizeof(void *));
}
static HRESULT WINAPI db_class(void *i, void **hs)
{
    (void)i;
    *hs = hs_new(L"Windows.Foundation.IAsyncOperation`1<Boolean>");
    return *hs ? S_OK : E_FAIL;
}
static HRESULT WINAPI db_put_completed(void *i, IUnknown *h)
{
    DoneBool *d = (DoneBool *)i;
    if (d->handler) {
        d->handler->lpVtbl->Release(d->handler);
    }
    if (!(d->handler = h)) {
        return S_OK;
    }
    h->lpVtbl->AddRef(h);
    return winrt_completed_Invoke(h, i, 1);
}
static HRESULT WINAPI db_get_completed(void *i, IUnknown **h)
{
    DoneBool *d = (DoneBool *)i;
    if ((*h = d->handler)) {
        d->handler->lpVtbl->AddRef(d->handler);
    }
    return S_OK;
}
static HRESULT WINAPI db_results(void *i, unsigned char *r)
{
    *r = ((DoneBool *)i)->result;
    return S_OK;
}
static const void *const dbvt_op[] = {
        db_qi, db_ar, db_rl, la_iids, db_class, la_trust, db_put_completed, db_get_completed, db_results};
static const void *const dbvt_info[] = {dbi_qi, dbi_ar,    dbi_rl,     la_iids, db_class, la_trust,
                                        da_id,  da_status, da_errcode, da_ok,   da_ok};
static HRESULT make_done_bool(unsigned char v, void **out)
{
    DoneBool *d = (DoneBool *)calloc(1, sizeof *d);
    if (!d) {
        return E_OUTOFMEMORY;
    }
    d->vt_op = dbvt_op;
    d->vt_info = dbvt_info;
    d->ref = 1;
    d->result = v;
    *out = &d->vt_op;
    return S_OK;
}

static HRESULT WINAPI wa_w_qi(void *i, REFIID iid, void **o)
{
    return wa_qi(WA_FROM(i, vt_window), iid, o);
}
static ULONG WINAPI wa_w_ar(void *i)
{
    return InterlockedIncrement(&WA_FROM(i, vt_window)->ref);
}
static ULONG WINAPI wa_w_rl(void *i)
{
    return wa_release(WA_FROM(i, vt_window));
}
static HRESULT WINAPI wa_v_qi(void *i, REFIID iid, void **o)
{
    return wa_qi(WA_FROM(i, vt_view), iid, o);
}
static ULONG WINAPI wa_v_ar(void *i)
{
    return InterlockedIncrement(&WA_FROM(i, vt_view)->ref);
}
static ULONG WINAPI wa_v_rl(void *i)
{
    return wa_release(WA_FROM(i, vt_view));
}
static HRESULT WINAPI wa_c_qi(void *i, REFIID iid, void **o)
{
    return wa_qi(WA_FROM(i, vt_core), iid, o);
}
static ULONG WINAPI wa_c_ar(void *i)
{
    return InterlockedIncrement(&WA_FROM(i, vt_core)->ref);
}
static ULONG WINAPI wa_c_rl(void *i)
{
    return wa_release(WA_FROM(i, vt_core));
}
static HRESULT WINAPI wa_get_view(void *i, void **o)
{
    WinAdapter *a = WA_FROM(i, vt_window);
    *o = &a->vt_view;
    InterlockedIncrement(&a->ref);
    return S_OK;
}
static HRESULT WINAPI wa_get_core(void *i, void **o)
{
    WinAdapter *a = WA_FROM(i, vt_window);
    *o = &a->vt_core;
    InterlockedIncrement(&a->ref);
    return S_OK;
}
static HRESULT WINAPI wa_null(void *i, void **o)
{
    (void)i;
    *o = NULL;
    return S_OK;
}
static HRESULT WINAPI wa_ok(void *i)
{
    (void)i;
    return S_OK;
}
static HRESULT WINAPI wa_event_add(void *i, void *h, unsigned long long *tok)
{
    (void)i;
    (void)h;
    *tok = (unsigned long long)InterlockedIncrement(&g_adapter_token);
    return S_OK;
}
static HRESULT WINAPI wa_event_remove(void *i, unsigned long long tok)
{
    (void)i;
    (void)tok;
    return S_OK;
}
static HRESULT WINAPI wa_false(void *i, unsigned char *v)
{
    (void)i;
    *v = 0;
    return S_OK;
}
static HRESULT WINAPI wa_true(void *i, unsigned char *v)
{
    (void)i;
    *v = 1;
    return S_OK;
}
static HRESULT WINAPI wa_zero_i32(void *i, int *v)
{
    (void)i;
    *v = 0;
    return S_OK;
}
static HRESULT WINAPI wa_null_hs(void *i, void **v)
{
    (void)i;
    *v = NULL;
    return S_OK;
}
static float wa_scale(HWND h)
{
    HDC dc = GetDC(NULL);
    int dpi = 96;
    (void)h;
    if (dc) {
        dpi = GetDeviceCaps(dc, LOGPIXELSX);
        ReleaseDC(NULL, dc);
    }
    return dpi / 96.0f;
}
/* app's SetPreferredMinSize, DIPs (enforced by sh_frame_subclass) */
static volatile float g_sh_min_w, g_sh_min_h;
static int wa_client_dips(WinAdapter *a, float *x, float *y, float *w, float *h)
{
    RECT rc;
    POINT o = {0, 0};
    float s = wa_scale(a->hwnd);
    if (!a->hwnd || !GetClientRect(a->hwnd, &rc)) {
        return 0;
    }
    ClientToScreen(a->hwnd, &o);
    *x = o.x / s;
    *y = o.y / s;
    *w = (rc.right - rc.left) / s;
    *h = (rc.bottom - rc.top) / s;
    SLOG_FIRST(4,
               "[dpi-size] WindowClient client=(%ld,%ld,%ld,%ld) screen=(%ld,%ld) scale=%g -> screen-dip=(%g,%g) "
               "size-dip=%gx%g",
               rc.left, rc.top, rc.right, rc.bottom, o.x, o.y, s, *x, *y, *w, *h);
    return 1;
}
static HRESULT WINAPI wa_w_logical_size(void *i, VSize *v)
{
    float x, y;
    if (!wa_client_dips(WA_FROM(i, vt_window), &x, &y, &v->w, &v->h)) {
        return E_FAIL;
    }
    SLOG_FIRST(4, "[dpi-size] WindowClient.LogicalSize -> %gx%g", v->w, v->h);
    return S_OK;
}
/* VisibleBounds has its origin at 0,0, the space XAML uses for window content; with the client's screen position,
   popups were placed outside the window. */
static HRESULT WINAPI wa_w_visible_bounds(void *i, float *r)
{
    /* XAML 19041 treats this rect as physical client pixels and converts it to DIPs itself: returning DIPs would
       apply the scale twice. */
    float w, h;
    (void)i;
    view_size(&w, &h);
    r[0] = r[1] = 0.0f;
    r[2] = w;
    r[3] = h;
    SLOG_FIRST(4, "[dpi-size] WindowClient.VisibleBounds -> (%g,%g,%g,%g)", r[0], r[1], r[2], r[3]);
    return S_OK;
}
static HRESULT WINAPI wa_w_is_visible(void *i, unsigned char *v)
{
    WinAdapter *a = WA_FROM(i, vt_window);
    *v = a->hwnd && IsWindowVisible(a->hwnd);
    return S_OK;
}
static HRESULT WINAPI wa_w_is_minimized(void *i, unsigned char *v)
{
    WinAdapter *a = WA_FROM(i, vt_window);
    *v = a->hwnd && IsIconic(a->hwnd);
    return S_OK;
}
static HRESULT WINAPI wa_w_get_min(void *i, VSize *v)
{
    *v = WA_FROM(i, vt_window)->minsz;
    return S_OK;
}
static HRESULT WINAPI wa_w_put_min(void *i, VSize v)
{
    WA_FROM(i, vt_window)->minsz = v;
    g_sh_min_w = v.w;
    g_sh_min_h = v.h;
    slog("[shell] window adapter: PreferredMinSize %gx%g", v.w, v.h);
    return S_OK;
}
static HRESULT WINAPI wa_w_get_title(void *i, void **v)
{
    return p_hsdup(WA_FROM(i, vt_window)->title, v);
}
static HRESULT WINAPI wa_w_put_title(void *i, void *v)
{
    WinAdapter *a = WA_FROM(i, vt_window);
    p_hsdel(a->title);
    a->title = NULL;
    if (v) {
        p_hsdup(v, &a->title);
    }
    if (a->hwnd && v) {
        UINT32 n;
        SetWindowTextW(a->hwnd, p_raw(v, &n));
    }
    return S_OK;
}
static HRESULT wa_refused_log(const char *name)
{
    slog("[shell] window adapter: %s not implemented", name);
    return E_NOTIMPL;
}
#define WA_REFUSE(n, name)                  \
    static HRESULT WINAPI wa_r_##n(void *i) \
    {                                       \
        (void)i;                            \
        return wa_refused_log(name);        \
    }
WA_REFUSE(4, "get_AppViewId")
WA_REFUSE(9, "get_Id")
WA_REFUSE(14, "get_Occlusion")
WA_REFUSE(15, "get_PersistedStateId")
WA_REFUSE(16, "put_PersistedStateId")
WA_REFUSE(17, "get_Placement")
WA_REFUSE(20, "get_PhysicalBounds")
WA_REFUSE(23, "get_SetWindowPosFlags")
WA_REFUSE(24, "get_ShouldWaitForLayoutCompletion")
WA_REFUSE(25, "put_ShouldWaitForLayoutCompletion")
WA_REFUSE(8, "get_HoloViewClientAdapter (desktop: none; WindowServer QIs an S_OK result unchecked)")
WA_REFUSE(29, "get_TitleBarClientAdapter (ApplicationView tolerates a failure, not S_OK + null)")
WA_REFUSE(31, "get_PrimaryDisplayRegion")
WA_REFUSE(34, "Consolidate")
WA_REFUSE(39, "TryShowAsync")
static void wa_vt_init(void);
/* SystemNavigationClientAdapter: WindowServer QIs the (unchecked) result, so it must be a real object. 14 slots,
   events at 8/10/12 (+1 remove). */
static const void *wa_sysnav_vt[14];
static const void *wa_sysnav_obj = wa_sysnav_vt;
static HRESULT WINAPI wa_sn_qi(void *i, REFIID iid, void **o)
{
    (void)iid;
    *o = i;
    return S_OK;
}
static ULONG WINAPI wa_sn_ref(void *i)
{
    (void)i;
    return 2;
}
/* CloseRequested (SystemNavigationManagerPreview.CloseRequested, "save your changes?"): the frame's WM_CLOSE goes to the
   view's handler first. Its args are {C191E857-...}: 6/7 get/put Cancel, 8 GetDeferral; the window closes once the handler
   and every deferral it took are done and Cancel is not set. One handler per view (UI thread); SystemNavigationManager is
   the only one that adds one, and it says through put_CanHandleCloseRequested whether the app listens. */
typedef struct CloseView {
    DWORD thread;
    BOOL listens, asking, agreed;
    IUnknown *handler; /* ITypedEventHandler<IInspectable, ICloseRequestedEventArgs> */
    unsigned long long token;
} CloseView;
static CloseView g_close_views[16];
static SRWLOCK g_close_lock = SRWLOCK_INIT;
static CloseView *close_view(BOOL add)
{
    DWORD t = GetCurrentThreadId();
    CloseView *v = NULL;
    int k;
    AcquireSRWLockExclusive(&g_close_lock);
    for (k = 0; k < 16 && !v; k++) {
        if (g_close_views[k].thread == t) {
            v = &g_close_views[k];
        }
    }
    for (k = 0; add && k < 16 && !v; k++) {
        if (!g_close_views[k].thread) {
            v = &g_close_views[k];
            v->thread = t;
        }
    }
    ReleaseSRWLockExclusive(&g_close_lock);
    return v;
}
static HRESULT WINAPI wa_sn_can_close(void *i, unsigned char can)
{
    CloseView *v = close_view(can);
    (void)i;
    if (v) {
        v->listens = can != 0;
    }
    return S_OK;
}
static HRESULT WINAPI wa_sn_close_add(void *i, IUnknown *handler, unsigned long long *token)
{
    CloseView *v = close_view(TRUE);
    (void)i;
    *token = (unsigned long long)InterlockedIncrement(&g_adapter_token);
    if (v && handler) {
        IUnknown *old = v->handler;
        wxr_AddRef(handler);
        v->handler = handler;
        v->token = *token;
        if (old) {
            wxr_Release(old);
        }
    }
    return S_OK;
}
static HRESULT WINAPI wa_sn_close_remove(void *i, unsigned long long token)
{
    CloseView *v = close_view(FALSE);
    (void)i;
    if (v && v->handler && v->token == token) {
        IUnknown *old = v->handler;
        memset(v, 0, sizeof *v);
        wxr_Release(old);
    }
    return S_OK;
}
typedef struct CloseArgs {
    const void *vt, *vt_done; /* the args; the deferrals' completion handler */
    LONG ref, pending;        /* pending: the handler itself + open deferrals */
    CloseView *view;
    HWND window;
    unsigned char cancel;
} CloseArgs;
#define CLOSE_FROM_DONE(i) ((CloseArgs *)((BYTE *)(i) - offsetof(CloseArgs, vt_done)))
static const GUID SH_IID_ICloseRequestedArgs = {
        0xC191E857, 0x18EE, 0x4620, {0x86, 0x9C, 0x9C, 0x64, 0xA7, 0x1A, 0x7A, 0x88}};
static const GUID SH_IID_IDeferralFactory = {
        0x65A1ECC5, 0x3FB5, 0x4832, {0x8C, 0xA9, 0xF0, 0x61, 0xB2, 0x81, 0xD1, 0x3A}};
static const GUID SH_IID_DeferralCompleted = {
        0xED32A372, 0xF3C8, 0x4FAA, {0x9C, 0xFB, 0x47, 0x01, 0x48, 0xDA, 0x38, 0x88}};
static ULONG WINAPI clr_ar(void *i)
{
    return (ULONG)InterlockedIncrement(&((CloseArgs *)i)->ref);
}
static ULONG WINAPI clr_rl(void *i)
{
    LONG n = InterlockedDecrement(&((CloseArgs *)i)->ref);
    if (!n) {
        HeapFree(GetProcessHeap(), 0, i);
    }
    return (ULONG)n;
}
static HRESULT WINAPI clr_qi(void *i, REFIID iid, void **o)
{
    if (IsEqualGUID(iid, &SH_IID_IUnknown) || IsEqualGUID(iid, &SH_IID_IInspectable) || IsEqualGUID(iid, &SH_IID_IAgileObject) ||
        IsEqualGUID(iid, &SH_IID_ICloseRequestedArgs)) {
        clr_ar(i);
        *o = i;
        return S_OK;
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI clr_iids(void *i, ULONG *n, void **ids)
{
    (void)i;
    *n = 0;
    *ids = NULL;
    return S_OK;
}
static HRESULT WINAPI clr_get_cancel(void *i, unsigned char *cancel)
{
    *cancel = ((CloseArgs *)i)->cancel;
    return S_OK;
}
static HRESULT WINAPI clr_put_cancel(void *i, unsigned char cancel)
{
    ((CloseArgs *)i)->cancel = cancel;
    return S_OK;
}
/* the handler or one of its deferrals is done (any thread); the last one gives the answer */
static void clr_done(CloseArgs *a)
{
    if (InterlockedDecrement(&a->pending)) {
        return;
    }
    slog("[shell] close request: the app %s", a->cancel ? "stays" : "agrees");
    a->view->asking = FALSE;
    if (!a->cancel) {
        a->view->agreed = TRUE;
        PostMessageW(a->window, WM_CLOSE, 0, 0);
    }
}
static HRESULT WINAPI cld_qi(void *i, REFIID iid, void **o)
{
    if (IsEqualGUID(iid, &SH_IID_IUnknown) || IsEqualGUID(iid, &SH_IID_IAgileObject) ||
        IsEqualGUID(iid, &SH_IID_DeferralCompleted)) {
        clr_ar(CLOSE_FROM_DONE(i));
        *o = i;
        return S_OK;
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI cld_ar(void *i)
{
    return clr_ar(CLOSE_FROM_DONE(i));
}
static ULONG WINAPI cld_rl(void *i)
{
    return clr_rl(CLOSE_FROM_DONE(i));
}
static HRESULT WINAPI cld_invoke(void *i)
{
    clr_done(CLOSE_FROM_DONE(i));
    return S_OK;
}
static HRESULT WINAPI clr_get_deferral(void *i, void **deferral)
{
    CloseArgs *a = (CloseArgs *)i;
    void *name = hs_new(L"Windows.Foundation.Deferral");
    void *factory = NULL;
    HRESULT hr = RoGetActivationFactory(name, &SH_IID_IDeferralFactory, &factory);
    p_hsdel(name);
    *deferral = NULL;
    if (SUCCEEDED(hr)) {
        InterlockedIncrement(&a->pending);
        hr = WXR_SLOT(factory, 6, HRESULT(WINAPI *)(void *, void *, void **))(factory, &a->vt_done, deferral);
        if (FAILED(hr)) {
            InterlockedDecrement(&a->pending);
        }
        wxr_Release((IUnknown *)factory);
    }
    return hr;
}
static const void *const cvt_args[] = {clr_qi,       clr_ar,         clr_rl,         clr_iids,        wa_null,
                                       wa_zero_i32, clr_get_cancel, clr_put_cancel, clr_get_deferral};
static const void *const cvt_done[] = {cld_qi, cld_ar, cld_rl, cld_invoke};
/* the app asks something before it closes: its window has to be seen, "Close window" on the taskbar also reaches one
   that is minimized or behind others */
static void sh_close_show(HWND h)
{
    HWND top = GetAncestor(h, GA_ROOT);
    if (IsIconic(top)) {
        ShowWindow(top, SW_RESTORE);
    }
    SetForegroundWindow(top);
}
/* WM_CLOSE of a view's window: TRUE = not now (the app is asked, or said no) */
static BOOL sh_close_request(HWND h)
{
    CloseView *v = close_view(FALSE);
    CloseArgs *a;
    HRESULT hr;
    if (!v || !v->handler || !v->listens || v->agreed) {
        return FALSE;
    }
    if (v->asking) {
        sh_close_show(h);
        return TRUE;
    }
    a = (CloseArgs *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *a);
    if (!a) {
        return FALSE;
    }
    a->vt = cvt_args;
    a->vt_done = cvt_done;
    a->ref = a->pending = 1;
    a->view = v;
    a->window = h;
    v->asking = TRUE;
    hr = WXR_SLOT(v->handler, 3, HRESULT(WINAPI *)(void *, void *, void *))(v->handler, NULL, a);
    slog("[shell] close request to the app -> 0x%08lX", (unsigned long)hr);
    clr_done(a); /* without an open deferral or Cancel this posts the WM_CLOSE that closes */
    if (v->asking) {
        sh_close_show(h);
    }
    clr_rl(a);
    return TRUE;
}
static HRESULT WINAPI wa_get_sysnav(void *i, void **o)
{
    (void)i;
    wa_vt_init();
    *o = &wa_sysnav_obj;
    return S_OK;
}
/* HoloViewClientAdapter: WindowServer QIs the result unchecked (DisplayInformation and so Pivot need it). A null
   object: every method succeeds with a zero result (presentation mode 0 = not holographic). */
static HRESULT WINAPI wa_ho_any(void *i, void *out)
{
    (void)i;
    if ((ULONG_PTR)out > 0x10000 && !((ULONG_PTR)out & 3)) {
        *(int *)out = 0;
    }
    return S_OK;
}
static const void *wa_holo_vt[24];
static const void *wa_holo_obj = wa_holo_vt;
static HRESULT WINAPI wa_get_holo(void *i, void **o)
{
    (void)i;
    wa_vt_init();
    *o = &wa_holo_obj;
    return S_OK;
}
/* DisplayClientAdapter (window adapter slot 6): WindowLayout reads orientation and scale from it (Pivot dereferences
   a null state name without one). 3/4 Get/PutAutoRotationPreferences, 5 CurrentOrientation, 6 NativeOrientation, 7/8
   scale (float*), 10/11 orientation events, 12/13 scale events. */
static const void *wa_disp_vt[24];
static const void *wa_disp_obj = wa_disp_vt;
/* Landscape / Portrait */
static int wa_disp_orient(void)
{
    int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
    return w >= h ? 1 : 2;
}
static HRESULT WINAPI wa_d_orient(void *i, int *v)
{
    (void)i;
    *v = wa_disp_orient();
    return S_OK;
}
static HRESULT WINAPI wa_d_put(void *i, int v)
{
    (void)i;
    (void)v;
    return S_OK;
}
static HRESULT WINAPI wa_d_scale(void *i, float *v)
{
    (void)i;
    *v = wa_scale(NULL);
    SLOG_FIRST(4, "[dpi-size] DisplayClient.Scale -> %g", *v);
    return S_OK;
}
#define WA_DREF(n)                                              \
    static HRESULT WINAPI wa_d_##n(void *i)                     \
    {                                                           \
        (void)i;                                                \
        return wa_refused_log("DisplayClientAdapter slot " #n); \
    }
WA_DREF(9)
WA_DREF(14)
WA_DREF(15)
WA_DREF(16)
WA_DREF(17)
WA_DREF(18)
WA_DREF(19)
WA_DREF(20)
WA_DREF(21)
WA_DREF(22)
WA_DREF(23)
static HRESULT WINAPI wa_get_display(void *i, void **o)
{
    (void)i;
    wa_vt_init();
    *o = &wa_disp_obj;
    return S_OK;
}
/* TitleBarClientAdapter (window adapter slot 29): CoreApplicationViewTitleBar asks it for Height (slot 25, double*),
   IsVisible (34) and the overlay insets (37 left, 38 right). Height is 32 DIPs, the right inset is the width of
   Win7's caption buttons, the left inset 0. Other slots succeed and write nothing. */
static const void *wa_tb_vt[64];
static const void *wa_tb_obj = wa_tb_vt;
/* g_sh_title_extended is the frame's state, g_sh_title_app what the app set. The app's first setting is remembered
   per app (window.ini TitleBar=0|1), and an app that extended its title bar last time gets the control-only frame
   from the start instead of switching to it once the setting arrives; if the app has not set it by its second frame
   the frame goes back (wxr_titlebar_verify). */
static BOOL g_sh_title_extended, g_sh_title_app, g_sh_title_set, g_sh_title_pre;
static int sh_place_file(WCHAR *ini);
static void wxr_titlebar_set_extended(BOOL extended)
{
    g_sh_title_app = extended;
    if (!g_sh_title_set) {
        WCHAR ini[MAX_PATH];
        g_sh_title_set = TRUE;
        if (sh_place_file(ini)) {
            WritePrivateProfileStringW(g_aumid, L"TitleBar", extended ? L"1" : L"0", ini);
        }
    }
    if (g_sh_title_extended == extended) {
        return;
    }
    g_sh_title_extended = extended;
    slog("[caption] ExtendViewIntoTitleBar=%u hwnd=%p", extended, (void *)g_hosted_wnd);
    if (g_hosted_wnd) {
        PostMessageW(g_hosted_wnd, WM_APP + 0x273, extended, 0);
    }
}
/* WxrFramePresented, at the app's second frame: a frame built extended from the last session that the app has not
   asked for goes back to the full caption, and is not remembered any more */
static void wxr_titlebar_verify(void)
{
    WCHAR ini[MAX_PATH];
    if (!g_sh_title_pre || g_sh_title_set) {
        return;
    }
    g_sh_title_pre = FALSE;
    if (sh_place_file(ini)) {
        WritePrivateProfileStringW(g_aumid, L"TitleBar", L"0", ini);
    }
    slog("[caption] title bar remembered as extended, but the app did not extend it: full caption");
    g_sh_title_extended = FALSE;
    if (g_hosted_wnd) {
        PostMessageW(g_hosted_wnd, WM_APP + 0x273, FALSE, 0);
    }
}
static HRESULT WINAPI wa_tb_get_extend(void *instance, unsigned char *value)
{
    if (!value) {
        return E_POINTER;
    }
    *value = g_sh_title_app;
    return S_OK;
}
static HRESULT WINAPI wa_tb_put_extend(void *instance, unsigned char value)
{
    wxr_titlebar_set_extended(value != 0);
    return S_OK;
}
/* The extended title bar is Win10's 32 DIPs high, with the frame's glass and drag strip the same height. Win7's
   caption buttons sit in its top right corner: the content window has a hole there (sh_fit_caption_content), and
   SystemOverlayRightInset keeps the app's own title-bar content clear of them. The hole is the buttons as drawn:
   DWM's bounds span the whole caption, but the buttons hang from its top and are SM_CYSIZE tall; maximized, the hole
   is the bounds below the size frame. Without desktop composition (Basic and Classic) nothing draws the caption
   buttons of a frame whose client area is the whole window, so the frame draws, hit-tests and presses them itself
   (visual style parts on Basic, DrawFrameControl on Classic). */
static int sh_frame_top(HWND window);
static BOOL sh_composited(void)
{
    typedef HRESULT(WINAPI * IsComposited)(BOOL *);
    static IsComposited query;
    static LONG looked;
    BOOL on = FALSE;
    if (!InterlockedExchange(&looked, 1)) {
        HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
        query = dwm ? (IsComposited)GetProcAddress(dwm, "DwmIsCompositionEnabled") : NULL;
    }
    return query && SUCCEEDED(query(&on)) && on;
}
static BOOL sh_themed(void)
{ /* a visual style draws the frame (Basic), not Classic */
    typedef BOOL(WINAPI * Query)(void);
    static Query active, app;
    static LONG looked;
    if (!InterlockedExchange(&looked, 1)) {
        HMODULE ux = GetModuleHandleW(L"uxtheme.dll");
        if (!ux) {
            ux = LoadLibraryW(L"uxtheme.dll");
        }
        if (ux) {
            active = (Query)GetProcAddress(ux, "IsThemeActive");
            app = (Query)GetProcAddress(ux, "IsAppThemed");
        }
    }
    return active && app && active() && app();
}
/* minimize, maximize/restore, close in frame client coordinates; FALSE when DWM draws the buttons. Sizes as user32
   draws them on Win7: Basic SM_CXSIZE-4 x SM_CYSIZE-4 with 2 px between all three; Classic SM_CXSIZE-2 x SM_CYSIZE-4
   with minimize and maximize touching and 2 px before close; 2 px from the top right corner. */
static BOOL sh_own_buttons(HWND frame, RECT button[3])
{
    RECT client;
    int w, h, top, right, themed;
    if (!frame || sh_composited() || !GetClientRect(frame, &client)) {
        return FALSE;
    }
    themed = sh_themed();
    w = GetSystemMetrics(SM_CXSIZE) - (themed ? 4 : 2);
    h = GetSystemMetrics(SM_CYSIZE) - 4;
    top = sh_frame_top(frame) + 2;
    right = client.right - 2;
    SetRect(&button[2], right - w, top, right, top + h);
    SetRect(&button[1], button[2].left - 2 - w, top, button[2].left - 2, top + h);
    SetRect(&button[0], button[1].left - (themed ? 2 : 0) - w, top, button[1].left - (themed ? 2 : 0), top + h);
    return TRUE;
}
static int sh_own_button_at(const RECT button[3], POINT client)
{
    int i;
    for (i = 0; i < 3; i++) {
        if (PtInRect(&button[i], client)) {
            return i + 1;
        }
    }
    return 0;
}
static void sh_own_buttons_invalidate(HWND frame)
{
    RECT button[3], all;
    if (sh_own_buttons(frame, button)) {
        UnionRect(&all, &button[0], &button[2]);
        InvalidateRect(frame, &all, FALSE);
    }
}
static void sh_paint_own_buttons(HWND frame, HDC dc)
{
    typedef HANDLE(WINAPI * OpenTheme)(HWND, LPCWSTR);
    typedef HRESULT(WINAPI * DrawThemeBg)(HANDLE, HDC, int, int, const RECT *, const RECT *);
    typedef HRESULT(WINAPI * CloseTheme)(HANDLE);
    static OpenTheme open;
    static DrawThemeBg draw;
    static CloseTheme close_theme;
    static LONG looked;
    RECT button[3];
    HANDLE theme = NULL;
    DWORD style = (DWORD)GetWindowLongPtrW(frame, GWL_STYLE);
    int hot = (int)(INT_PTR)GetPropW(frame, L"WXR.CaptionHot"),
        down = (int)(INT_PTR)GetPropW(frame, L"WXR.CaptionDown"), i;
    if (!sh_own_buttons(frame, button)) {
        return;
    }
    if (!InterlockedExchange(&looked, 1)) {
        HMODULE ux = GetModuleHandleW(L"uxtheme.dll");
        if (!ux) {
            ux = LoadLibraryW(L"uxtheme.dll");
        }
        if (ux) {
            open = (OpenTheme)GetProcAddress(ux, "OpenThemeData");
            draw = (DrawThemeBg)GetProcAddress(ux, "DrawThemeBackground");
            close_theme = (CloseTheme)GetProcAddress(ux, "CloseThemeData");
        }
    }
    /* NULL with the visual style off (Classic) */
    if (open && draw && close_theme && sh_themed()) {
        theme = open(frame, L"WINDOW");
    }
    /* the parts have rounded, see-through corners: behind them, the app's title bar colour just left of the buttons */
    if (theme) {
        HWND content = (HWND)GetPropW(frame, L"WXR.CoreWindow");
        HDC cdc = content ? GetDC(content) : NULL;
        COLORREF under = CLR_INVALID;
        HBRUSH fill;
        if (cdc) {
            POINT p = {button[0].left - 1, (button[0].top + button[0].bottom) / 2};
            MapWindowPoints(frame, content, &p, 1);
            under = GetPixel(cdc, p.x, p.y);
            ReleaseDC(content, cdc);
        }
        fill = CreateSolidBrush(under != CLR_INVALID ? under : GetSysColor(COLOR_BTNFACE));
        for (i = 0; i < 3; i++) {
            FillRect(dc, &button[i], fill);
        }
        DeleteObject(fill);
    }
    for (i = 0; i < 3; i++) {
        BOOL enabled = i == 2 || (style & (i == 0 ? WS_MINIMIZEBOX : WS_MAXIMIZEBOX));
        BOOL pressed = down == i + 1 && hot == i + 1, lit = hot == i + 1 && (!down || pressed);
        /* WINDOW parts: 15 min, 17 max, 21 restore, 18 close; states 1 normal, 2 hot, 3 pushed, 4 disabled */
        if (theme) {
            int part = i == 0 ? 15 : i == 2 ? 18 : IsZoomed(frame) ? 21 : 17;
            draw(theme, dc, part, !enabled ? 4 : pressed ? 3 : lit ? 2 : 1, &button[i], NULL);
        } else {
            UINT kind = i == 0            ? DFCS_CAPTIONMIN
                        : i == 2          ? DFCS_CAPTIONCLOSE
                        : IsZoomed(frame) ? DFCS_CAPTIONRESTORE
                                          : DFCS_CAPTIONMAX;
            /* Classic buttons do not light up on hover */
            DrawFrameControl(dc, &button[i], DFC_CAPTION,
                             kind | (!enabled ? DFCS_INACTIVE : 0) | (pressed ? DFCS_PUSHED : 0));
        }
    }
    if (theme) {
        close_theme(theme);
    }
}
/* the frame's messages for its own buttons; TRUE: handled, *result is the answer */
static BOOL sh_own_button_msg(HWND frame, UINT msg, WPARAM wp, LPARAM lp, LRESULT *result)
{
    static const int hit_code[4] = {0, HTMINBUTTON, HTMAXBUTTON, HTCLOSE};
    RECT button[3];
    POINT point;
    int which, i, hot, down;
    if (!sh_own_buttons(frame, button)) {
        return FALSE;
    }
    hot = (int)(INT_PTR)GetPropW(frame, L"WXR.CaptionHot");
    down = (int)(INT_PTR)GetPropW(frame, L"WXR.CaptionDown");
    *result = 0;
    switch (msg) {
    case WM_NCHITTEST:
        point.x = (short)LOWORD(lp);
        point.y = (short)HIWORD(lp);
        ScreenToClient(frame, &point);
        if (!(which = sh_own_button_at(button, point))) {
            return FALSE;
        }
        *result = hit_code[which];
        return TRUE;
    case WM_NCMOUSEMOVE:
        for (which = 0, i = 1; i < 4; i++) {
            if ((int)wp == hit_code[i]) {
                which = i;
            }
        }
        if (which != hot) {
            SetPropW(frame, L"WXR.CaptionHot", (HANDLE)(INT_PTR)which);
            sh_own_buttons_invalidate(frame);
        }
        if (which) {
            TRACKMOUSEEVENT track = {sizeof track, TME_LEAVE | TME_NONCLIENT, frame, 0};
            TrackMouseEvent(&track);
            return TRUE;
        }
        return FALSE;
    case WM_NCMOUSELEAVE:
        if (hot && !down) {
            SetPropW(frame, L"WXR.CaptionHot", NULL);
            sh_own_buttons_invalidate(frame);
        }
        return FALSE;
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        for (which = 0, i = 1; i < 4; i++) {
            if ((int)wp == hit_code[i]) {
                which = i;
            }
        }
        if (!which) {
            return FALSE;
        }
        SetPropW(frame, L"WXR.CaptionDown", (HANDLE)(INT_PTR)which);
        SetPropW(frame, L"WXR.CaptionHot", (HANDLE)(INT_PTR)which);
        SetCapture(frame);
        sh_own_buttons_invalidate(frame);
        return TRUE;
    case WM_NCLBUTTONUP:
    case WM_NCRBUTTONDOWN:
    case WM_NCRBUTTONUP:
        /* user32's own button handling would paint its caption */
        return wp == HTMINBUTTON || wp == HTMAXBUTTON || wp == HTCLOSE;
    case WM_MOUSEMOVE:
        if (!down) {
            return FALSE;
        }
        point.x = (short)LOWORD(lp);
        point.y = (short)HIWORD(lp);
        which = sh_own_button_at(button, point) == down ? down : 0;
        if (which != hot) {
            SetPropW(frame, L"WXR.CaptionHot", (HANDLE)(INT_PTR)which);
            sh_own_buttons_invalidate(frame);
        }
        return TRUE;
    case WM_LBUTTONUP:
        if (!down) {
            return FALSE;
        }
        point.x = (short)LOWORD(lp);
        point.y = (short)HIWORD(lp);
        which = sh_own_button_at(button, point);
        RemovePropW(frame, L"WXR.CaptionDown");
        ReleaseCapture();
        if (which == down) {
            PostMessageW(frame, WM_SYSCOMMAND,
                         which == 1        ? SC_MINIMIZE
                         : which == 3      ? SC_CLOSE
                         : IsZoomed(frame) ? SC_RESTORE
                                           : SC_MAXIMIZE,
                         0);
        }
        return TRUE;
    case WM_CAPTURECHANGED:
        if (down) {
            RemovePropW(frame, L"WXR.CaptionDown");
            RemovePropW(frame, L"WXR.CaptionHot");
            sh_own_buttons_invalidate(frame);
        }
        return FALSE;
    case WM_NCPAINT:
        /* the frame has no non-client area worth painting: user32 would draw its caption over the content */
        return TRUE;
    case WM_NCACTIVATE:
        *result = DefWindowProcW(frame, msg, wp, -1); /* -1: activate without repainting the caption */
        sh_own_buttons_invalidate(frame);
        return TRUE;
    /* user32 repaints its caption right away for these: not while the frame is marked hidden */
    case WM_SETTEXT:
    case WM_SETICON: {
        LONG_PTR style = GetWindowLongPtrW(frame, GWL_STYLE);
        if (style & WS_VISIBLE) {
            SetWindowLongPtrW(frame, GWL_STYLE, style & ~WS_VISIBLE);
        }
        *result = DefSubclassProc(frame, msg, wp, lp);
        if (style & WS_VISIBLE) {
            SetWindowLongPtrW(frame, GWL_STYLE, style);
        }
        return TRUE;
    }
    }
    return FALSE;
}
static BOOL sh_caption_buttons(HWND frame, RECT *buttons)
{
    typedef HRESULT(WINAPI * QueryFrame)(HWND, DWORD, void *, DWORD);
    HMODULE dwm = GetModuleHandleW(L"dwmapi.dll");
    QueryFrame query = dwm ? (QueryFrame)GetProcAddress(dwm, "DwmGetWindowAttribute") : NULL;
    RECT own[3];
    if (sh_own_buttons(frame, own)) { /* window-relative, as DWM's bounds are */
        RECT window;
        POINT origin = {0, 0};
        if (!GetWindowRect(frame, &window) || !ClientToScreen(frame, &origin)) {
            return FALSE;
        }
        UnionRect(buttons, &own[0], &own[2]);
        OffsetRect(buttons, origin.x - window.left, origin.y - window.top);
        return TRUE;
    }
    if (!frame || !query || FAILED(query(frame, 5, buttons, sizeof *buttons)) || IsRectEmpty(buttons)) {
        return FALSE;
    }
    if (IsZoomed(frame)) {
        int edge = GetSystemMetrics(SM_CYSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
        if (buttons->top < edge && edge < buttons->bottom) {
            buttons->top = edge;
        }
    } else {
        int drawn_bottom = buttons->top + GetSystemMetrics(SM_CYSIZE);
        if (drawn_bottom > buttons->top && drawn_bottom < buttons->bottom) {
            buttons->bottom = drawn_bottom;
        }
    }
    return TRUE;
}
static int sh_caption_height(HWND window)
{
    return (int)(32 * wa_scale(window) + 0.5f);
}
/* Maximized, the frame's client area reaches the window's top edge (size frame above the screen included): Win7's
   DwmDefWindowProc hit-tests the caption buttons of a maximized window only then. The content, glass and drag strip
   start this far down instead. */
static int sh_frame_top(HWND window)
{
    return IsZoomed(window) ? GetSystemMetrics(SM_CYSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER) : 0;
}
/* the width the buttons cover at the right of the client area, in pixels: measured on the frame, else on the
   CoreWindow before it is reparented */
static int g_sh_caption_inset; /* last measurement */
static double wxr_titlebar_right_inset_dip(void)
{
    HWND frame = g_hosted_wnd ? (HWND)GetPropW(g_hosted_wnd, L"WXR.CaptionHost") : NULL;
    RECT buttons, window;
    if (!frame) {
        frame = g_hosted_wnd;
    }
    if (frame && !IsIconic(frame) && GetWindowRect(frame, &window) && sh_caption_buttons(frame, &buttons)) {
        int edge = IsZoomed(frame) ? GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER) : 0;
        int inset = (window.right - window.left) - edge - buttons.left;
        if (inset > 0) {
            g_sh_caption_inset = inset;
        }
    }
    return g_sh_caption_inset / wa_scale(NULL);
}
static HRESULT WINAPI wa_tb_height(void *i, double *v)
{
    (void)i;
    if (v) {
        *v = 32.0;
    }
    return S_OK;
}
static HRESULT WINAPI wa_tb_zero(void *i, double *v)
{
    (void)i;
    if (v) {
        *v = 0.0;
    }
    return S_OK;
}
static HRESULT WINAPI wa_tb_right_inset(void *i, double *v)
{
    (void)i;
    if (v) {
        *v = wxr_titlebar_right_inset_dip();
    }
    return S_OK;
}
static HRESULT WINAPI wa_tb_visible(void *i, unsigned char *v)
{
    (void)i;
    if (v) {
        *v = 1;
    }
    return S_OK;
}
static HRESULT WINAPI wa_get_titlebar(void *i, void **o)
{
    (void)i;
    wa_vt_init();
    *o = &wa_tb_obj;
    slog("[shell] window adapter: TitleBarClientAdapter handed out (height 32, visible, right inset = caption "
         "buttons)");
    return S_OK;
}
static const void *wa_window_vt[58];
/* IApplicationViewClientAdapter */
static int g_sh_placed;
static void sh_place_default(HWND h, float minw, float minh);
/* a remembered placement wins over the app's PreferredLaunchViewSize */
static void wa_apply_launch_size(WinAdapter *a)
{
    float s;
    RECT rc;
    DWORD st, ex;
    if (!a->hwnd || a->launch.w < 100 || a->launch.h < 100 || g_sh_placed) {
        return;
    }
    s = wa_scale(a->hwnd);
    g_sh_placed = 1;
    rc.left = rc.top = 0;
    rc.right = (LONG)(a->launch.w * s);
    rc.bottom = (LONG)(a->launch.h * s);
    st = (DWORD)GetWindowLongPtrW(a->hwnd, GWL_STYLE);
    ex = (DWORD)GetWindowLongPtrW(a->hwnd, GWL_EXSTYLE);
    AdjustWindowRectEx(&rc, st, FALSE, ex);
    SetWindowPos(a->hwnd, NULL, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}
static HRESULT WINAPI wa_v_get_launch_mode(void *i, int *v)
{
    *v = WA_FROM(i, vt_view)->launch_mode;
    return S_OK;
}
static HRESULT WINAPI wa_v_put_launch_mode(void *i, int v)
{
    WA_FROM(i, vt_view)->launch_mode = v;
    slog("[shell] ApplicationView.PreferredLaunchWindowingMode = %d", v);
    return S_OK;
}
static HRESULT WINAPI wa_v_get_launch_size(void *i, VSize *v)
{
    *v = WA_FROM(i, vt_view)->launch;
    return S_OK;
}
static HRESULT WINAPI wa_v_put_launch_size(void *i, VSize v)
{
    WinAdapter *a = WA_FROM(i, vt_view);
    a->launch = v;
    slog("[shell] ApplicationView.PreferredLaunchViewSize = %g x %g", v.w, v.h);
    wa_apply_launch_size(a);
    return S_OK;
}
static HRESULT WINAPI wa_v_get_min(void *i, VSize *v)
{
    *v = WA_FROM(i, vt_view)->minsz;
    return S_OK;
}
static HRESULT WINAPI wa_v_put_min(void *i, VSize v)
{
    WinAdapter *a = WA_FROM(i, vt_view);
    a->minsz = v;
    g_sh_min_w = v.w;
    g_sh_min_h = v.h;
    slog("[shell] ApplicationView.SetPreferredMinSize(%g x %g)", v.w, v.h);
    sh_place_default(a->hwnd, v.w, v.h);
    return S_OK;
}
static HRESULT WINAPI wa_v_get_multiview(void *i, unsigned char *v)
{
    (void)i;
    *v = 0;
    return S_OK;
}
static HRESULT WINAPI wa_v_put_multiview(void *i, unsigned char v)
{
    WA_FROM(i, vt_view)->multiview = v;
    return S_OK;
}
static HRESULT WINAPI wa_v_get_suppress(void *i, unsigned char *v)
{
    *v = WA_FROM(i, vt_view)->suppress;
    return S_OK;
}
static HRESULT WINAPI wa_v_put_suppress(void *i, unsigned char v)
{
    WA_FROM(i, vt_view)->suppress = v;
    return S_OK;
}
static HRESULT WINAPI wa_v_is_full_screen(void *i, unsigned char *v)
{
    WinAdapter *a = WA_FROM(i, vt_view);
    *v = a->hwnd && !(GetWindowLongW(a->hwnd, GWL_STYLE) & WS_CAPTION);
    return S_OK;
}
static HRESULT WINAPI wa_v_get_title(void *i, void **v)
{
    return p_hsdup(WA_FROM(i, vt_view)->title, v);
}
static HRESULT WINAPI wa_v_put_title(void *i, void *v)
{
    WinAdapter *a = WA_FROM(i, vt_view);
    UINT32 n;
    p_hsdel(a->title);
    a->title = NULL;
    if (v) {
        p_hsdup(v, &a->title);
    }
    if (a->hwnd && v) {
        SetWindowTextW(a->hwnd, p_raw(v, &n));
    }
    return S_OK;
}
static HRESULT WINAPI wa_v_is_mode_supported(void *i, int mode, unsigned char *v)
{
    (void)i;
    *v = !mode;
    return S_OK;
}
static HRESULT WINAPI wa_v_try_show_mode(void *i, int view, int mode, IUnknown *prefs, void **op)
{
    (void)i;
    (void)view;
    (void)prefs;
    return make_done_bool(!mode, op);
}
/* slot 31, ApplicationViewSwitcher.TryShowAsStandaloneWithSizePreferenceAsync: a WXR app's one view is its window and
   is already showing (Photos Legacy asks for it at launch and fail-fasts on a refusal) */
static HRESULT WINAPI wa_v_show_standalone(void *i, int view, int size, int anchor, int anchor_size, void **op)
{
    (void)i;
    (void)size;
    (void)anchor;
    (void)anchor_size;
    slog("[shell] ApplicationViewSwitcher: show view %d as standalone", view);
    return make_done_bool(1, op);
}
static HRESULT WINAPI wa_v_refused(void *i)
{
    (void)i;
    return wa_refused_log("IApplicationViewClientAdapter method");
}
static const void *wa_view_vt[35];
static const void *wa_core_vt[7];
static void wa_vt_init(void)
{
    static int d;
    int k;
    if (d) {
        return;
    }
    d = 1;
    for (k = 3; k < 58; k++) {
        wa_window_vt[k] = wa_ok;
    }
    wa_window_vt[0] = wa_w_qi;
    wa_window_vt[1] = wa_w_ar;
    wa_window_vt[2] = wa_w_rl;
    wa_window_vt[3] = wa_get_view;
    wa_window_vt[4] = wa_r_4;
    wa_window_vt[5] = wa_get_core;
    wa_window_vt[6] = wa_get_display;
    wa_window_vt[7] = wa_null;
    wa_window_vt[8] = wa_get_holo;
    wa_window_vt[9] = wa_r_9;
    wa_window_vt[10] = wa_true;
    wa_window_vt[11] = wa_ok;
    wa_window_vt[12] = wa_w_is_visible;
    wa_window_vt[13] = wa_w_logical_size;
    wa_window_vt[14] = wa_r_14;
    wa_window_vt[15] = wa_r_15;
    wa_window_vt[16] = wa_r_16;
    wa_window_vt[17] = wa_r_17;
    wa_window_vt[18] = wa_w_get_min;
    wa_window_vt[19] = wa_w_put_min;
    wa_window_vt[20] = wa_r_20;
    wa_window_vt[21] = wa_null;
    wa_window_vt[22] = wa_null;
    wa_window_vt[23] = wa_r_23;
    wa_window_vt[24] = wa_r_24;
    wa_window_vt[25] = wa_r_25;
    wa_window_vt[26] = wa_get_sysnav;
    wa_window_vt[27] = wa_w_get_title;
    wa_window_vt[28] = wa_w_put_title;
    wa_window_vt[29] = wa_get_titlebar;
    wa_window_vt[30] = wa_w_visible_bounds;
    wa_window_vt[31] = wa_r_31;
    wa_window_vt[32] = wa_ok;
    wa_window_vt[33] = wa_ok;
    wa_window_vt[34] = wa_r_34; /* 35..38 notifications: S_OK */
    wa_window_vt[39] = wa_r_39;
    for (k = 40; k < 58; k += 2) {
        wa_window_vt[k] = wa_event_add;
        wa_window_vt[k + 1] = wa_event_remove;
    }
    for (k = 3; k < 64; k++) {
        wa_tb_vt[k] = wa_ok;
    }
    wa_tb_vt[0] = wa_sn_qi;
    wa_tb_vt[1] = wa_sn_ref;
    wa_tb_vt[2] = wa_sn_ref;
    wa_tb_vt[25] = wa_tb_height;
    wa_tb_vt[34] = wa_tb_visible;
    wa_tb_vt[37] = wa_tb_zero;
    wa_tb_vt[38] = wa_tb_right_inset;
    wa_tb_vt[21] = wa_tb_get_extend;
    wa_tb_vt[22] = wa_tb_put_extend;
    for (k = 3; k < 24; k++) {
        wa_holo_vt[k] = wa_ho_any;
    }
    wa_holo_vt[0] = wa_sn_qi;
    wa_holo_vt[1] = wa_sn_ref;
    wa_holo_vt[2] = wa_sn_ref;
    {
        static const void *const d[24] = {wa_sn_qi,     wa_sn_ref,       wa_sn_ref,    wa_zero_i32,     wa_d_put,
                                          wa_d_orient,  wa_d_orient,     wa_d_scale,   wa_d_scale,      wa_d_9,
                                          wa_event_add, wa_event_remove, wa_event_add, wa_event_remove, wa_d_14,
                                          wa_d_15,      wa_d_16,         wa_d_17,      wa_d_18,         wa_d_19,
                                          wa_d_20,      wa_d_21,         wa_d_22,      wa_d_23};
        memcpy(wa_disp_vt, d, sizeof d);
    }
    for (k = 3; k < 14; k++) {
        wa_sysnav_vt[k] = wa_ok;
    }
    wa_sysnav_vt[0] = wa_sn_qi;
    wa_sysnav_vt[1] = wa_sn_ref;
    wa_sysnav_vt[2] = wa_sn_ref;
    wa_sysnav_vt[3] = wa_zero_i32;
    wa_sysnav_vt[7] = wa_false;
    for (k = 8; k < 14; k += 2) {
        wa_sysnav_vt[k] = wa_event_add;
        wa_sysnav_vt[k + 1] = wa_event_remove;
    }
    wa_sysnav_vt[6] = wa_sn_can_close;
    wa_sysnav_vt[10] = wa_sn_close_add;
    wa_sysnav_vt[11] = wa_sn_close_remove;
    /* IApplicationViewClientAdapter */
    for (k = 3; k < 35; k++) {
        wa_view_vt[k] = wa_ok;
    }
    wa_view_vt[0] = wa_v_qi;
    wa_view_vt[1] = wa_v_ar;
    wa_view_vt[2] = wa_v_rl;
    wa_view_vt[3] = wa_zero_i32;
    wa_view_vt[4] = wa_zero_i32;
    wa_view_vt[5] = wa_false;
    wa_view_vt[6] = wa_false;
    wa_view_vt[7] = wa_ok;
    wa_view_vt[8] = wa_v_put_multiview;
    wa_view_vt[9] = wa_false;
    wa_view_vt[10] = wa_v_is_full_screen;
    wa_view_vt[11] = wa_null_hs;
    wa_view_vt[12] = wa_ok;
    wa_view_vt[13] = wa_v_get_launch_mode;
    wa_view_vt[14] = wa_v_put_launch_mode;
    wa_view_vt[15] = wa_v_get_launch_size;
    wa_view_vt[16] = wa_v_put_launch_size;
    wa_view_vt[17] = wa_v_get_min;
    wa_view_vt[18] = wa_v_put_min;
    wa_view_vt[19] = wa_v_get_suppress;
    wa_view_vt[20] = wa_v_put_suppress;
    wa_view_vt[21] = wa_v_get_title;
    wa_view_vt[22] = wa_v_put_title;
    wa_view_vt[23] = wa_zero_i32;
    wa_view_vt[24] = wa_ok;
    wa_view_vt[25] = wa_ok;
    wa_view_vt[26] = wa_v_is_mode_supported;
    wa_view_vt[27] = wa_v_refused;
    wa_view_vt[28] = wa_ok;
    wa_view_vt[29] = wa_v_refused;
    wa_view_vt[30] = wa_v_refused;
    wa_view_vt[31] = wa_v_show_standalone;
    wa_view_vt[32] = wa_v_try_show_mode;
    wa_view_vt[33] = wa_event_add;
    wa_view_vt[34] = wa_event_remove;
    /* ICoreApplicationViewClientAdapter: PresentationLoading / Unloaded */
    wa_core_vt[0] = wa_c_qi;
    wa_core_vt[1] = wa_c_ar;
    wa_core_vt[2] = wa_c_rl;
    wa_core_vt[3] = wa_event_add;
    wa_core_vt[4] = wa_event_remove;
    wa_core_vt[5] = wa_event_add;
    wa_core_vt[6] = wa_event_remove;
}
static HRESULT attach_window_client_adapter(IUnknown *window, HWND hwnd)
{
    struct {
        void **vt;
    } *interop = NULL;
    WinAdapter *a;
    HRESULT hr;
    hr = window->lpVtbl->QueryInterface(window, &SH_IID_ICoreWindowAdapterInterop, (void **)&interop);
    if (FAILED(hr)) {
        slog("[shell] CoreWindow has no ICoreWindowAdapterInterop: 0x%08lX", (unsigned long)hr);
        return hr;
    }
    wa_vt_init();
    a = (WinAdapter *)calloc(1, sizeof *a);
    if (!a) {
        wxr_Release(interop);
        return E_OUTOFMEMORY;
    }
    a->vt_window = wa_window_vt;
    a->vt_view = wa_view_vt;
    a->vt_core = wa_core_vt;
    a->ref = 1;
    a->hwnd = hwnd;
    a->launch.w = 500;
    a->launch.h = 320;
    a->minsz.w = 0;
    a->minsz.h = 0;
    CoCreateFreeThreadedMarshaler((IUnknown *)&a->vt_window, &a->ftm);
    hr = ((HRESULT(WINAPI *)(void *, IUnknown *))interop->vt[11])(interop, (IUnknown *)&a->vt_window);
    slog("[shell] SetWindowClientAdapter -> 0x%08lX", (unsigned long)hr);
    wa_release(a);
    wxr_Release(interop);
    return hr;
}
/* ---------------- ICoreWindowBroker / ICoreWindowFactory / IConfigureWindowFactory ---------------- */
typedef struct {
    const void *vt_broker, *vt_factory, *vt_configure;
    IUnknown *ftm;
    LONG ref;
} WinFactory;
static WinFactory *wf_of_factory(void *i)
{
    return (WinFactory *)((char *)i - offsetof(WinFactory, vt_factory));
}
static WinFactory *wf_of_configure(void *i)
{
    return (WinFactory *)((char *)i - offsetof(WinFactory, vt_configure));
}
static HRESULT WINAPI wf_qi(void *i, REFIID iid, void **o)
{
    WinFactory *w = (WinFactory *)i;
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_ICoreWindowBroker, 16)) {
        *o = &w->vt_broker;
    } else if (!memcmp(iid, &SH_IID_IInspectable, 16) || !memcmp(iid, &SH_IID_ICoreWindowFactory, 16)) {
        *o = &w->vt_factory;
    } else if (!memcmp(iid, &SH_IID_IConfigureWindowFactory, 16)) {
        *o = &w->vt_configure;
    } else if (w->ftm && (!memcmp(iid, &SH_IID_IMarshal, 16) || !memcmp(iid, &SH_IID_IAgileObject, 16))) {
        return w->ftm->lpVtbl->QueryInterface(w->ftm, iid, o);
    } else {
        char g[48];
        guid_str(iid, g);
        slog("[shell] window factory: no interface %s", g);
        *o = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&w->ref);
    return S_OK;
}
static ULONG WINAPI wf_ar(void *i)
{
    return InterlockedIncrement(&((WinFactory *)i)->ref);
}
static ULONG WINAPI wf_rl(void *i)
{
    WinFactory *w = (WinFactory *)i;
    LONG r = InterlockedDecrement(&w->ref);
    if (!r) {
        if (w->ftm) {
            w->ftm->lpVtbl->Release(w->ftm);
        }
        free(w);
    }
    return r;
}
static HRESULT WINAPI wfb_query_service(void *i, const GUID *service, const GUID *iid, void **o)
{
    static const GUID sid_wf = {0xD98FD14A, 0x522A, 0x4D59, {0xB8, 0x75, 0x81, 0x1E, 0x83, 0x91, 0x9A, 0x9E}};
    (void)iid;
    if (service && !memcmp(service, &sid_wf, 16)) {
        return wf_qi(i, &SH_IID_IUnknown, o);
    }
    if (o) {
        *o = NULL;
    }
    return E_NOINTERFACE;
}
static HRESULT WINAPI wfb_slot4(void *i, ULONG *n, GUID **ids)
{
    return la_iids(i, n, ids);
}
static HRESULT WINAPI wfb_from_cookie(void *i, unsigned long long cookie, void *opts, void **o)
{
    (void)cookie;
    (void)opts;
    return wf_qi(i, &SH_IID_IUnknown, o);
}
static const void *const wvt_broker[] = {wf_qi, wf_ar, wf_rl, wfb_query_service, wfb_slot4, wfb_from_cookie};
static HRESULT WINAPI wfa_qi(void *i, REFIID iid, void **o)
{
    return wf_qi(wf_of_factory(i), iid, o);
}
static ULONG WINAPI wfa_ar(void *i)
{
    return wf_ar(wf_of_factory(i));
}
static ULONG WINAPI wfa_rl(void *i)
{
    return wf_rl(wf_of_factory(i));
}
static HRESULT WINAPI wfa_class(void *i, void **hs)
{
    (void)i;
    *hs = hs_new(L"Windows.UI.Core.UAPCoreWindowFactory");
    return *hs ? S_OK : E_FAIL;
}
static const GUID SH_IID_ICoreWindowStatic = {
        0x4D239005, 0x3C2A, 0x41B1, {0x90, 0x22, 0x53, 0x6B, 0xB9, 0xCF, 0x93, 0xB1}};
/* ICoreWindowStatic (windows.ui.core.h): 6 GetForCurrentThread */
WXR_INLINE HRESULT corewindow_statics_GetForCurrentThread(void *statics, void **window)
{
    return WXR_SLOT(statics, 6, HRESULT(WINAPI *)(void *, void **))(statics, window);
}
/* diagnostics: does CoreWindow.GetForCurrentThread() answer on this thread yet? (twinapi's
   CallerIdentity::GetCoreWindowForCurrentThread needs it) */
static void probe_get_for_current_thread(const char *where)
{
    void *hs = hs_new(L"Windows.UI.Core.CoreWindow"), *st = NULL, *w = NULL;
    HRESULT hr = RoGetActivationFactory(hs, &SH_IID_ICoreWindowStatic, &st);
    if (SUCCEEDED(hr) && st) {
        hr = corewindow_statics_GetForCurrentThread(st, &w);
    }
    slog("[shell] probe CoreWindow.GetForCurrentThread (%s) on tid %lu -> 0x%08lX window=%p", where,
         GetCurrentThreadId(), (unsigned long)hr, w);
}
static HRESULT WINAPI wfa_reuse(void *i, unsigned char *v)
{
    (void)i;
    if (!v) {
        return E_POINTER;
    }
    *v = 1;
    /* TRUE: activate the main view Run() already created instead of building a second view+thread */
    return S_OK;
}
/* Window size. The first-launch size of a PreferredLaunchWindowingMode=Auto app is ours, in DIPs: a portrait window
   like the shell's default for Calculator. PreferredLaunchViewSize still wins (wa_apply_launch_size); the app's
   SetPreferredMinSize is enforced while resizing. */
#define SH_LAUNCH_W 360
#define SH_LAUNCH_H 600
/* creation size; sh_place_* then size the window per app */
static void sh_launch_size(UINT *w, UINT *h)
{
    *w = SH_LAUNCH_W;
    *h = SH_LAUNCH_H;
}
/* Window placement per app (AUMID) and user, as the Win10 shell keeps it: <root>\Users\<user>\window.ini [<AUMID>]
   Rect=l,t,r,b (normal position, pixels), Max=0|1. Saved on move, resize and close; restored at the next launch when
   still on a monitor. Once the window has a remembered placement (or the user moved it) there is no automatic
   sizing. */
static int g_sh_placed;
static int sh_place_file(WCHAR *ini)
{
    WCHAR user[128];
    DWORD un = 128;
    pkg_load();
    if (!g_wxr_on || !g_aumid[0] || !GetUserNameW(user, &un)) {
        return 0;
    }
    _snwprintf(ini, MAX_PATH, L"%ls\\Users\\%ls\\window.ini", g_wxr_root, user);
    return 1;
}
static void sh_place_save(HWND h)
{
    WINDOWPLACEMENT wp;
    WCHAR ini[MAX_PATH], v[96];
    wp.length = sizeof wp;
    /* a CoreWindow inside the title-bar frame: the frame keeps the placement (the property is gone by the CoreWindow's
       WM_DESTROY, the child style is not) */
    if (GetPropW(h, L"WXR.CaptionHost") || (GetWindowLongPtrW(h, GWL_STYLE) & WS_CHILD)) {
        return;
    }
    if (!sh_place_file(ini) || !GetWindowPlacement(h, &wp) ||
        wp.showCmd == SW_SHOWMINIMIZED && wp.rcNormalPosition.right <= wp.rcNormalPosition.left) {
        return;
    }
    _snwprintf(v, 96, L"%ld,%ld,%ld,%ld", wp.rcNormalPosition.left, wp.rcNormalPosition.top, wp.rcNormalPosition.right,
               wp.rcNormalPosition.bottom);
    WritePrivateProfileStringW(g_aumid, L"Rect", v, ini);
    WritePrivateProfileStringW(g_aumid, L"Max", IsZoomed(h) ? L"1" : L"0", ini);
}
/* returns SW_SHOW / SW_SHOWMAXIMIZED when a remembered placement was applied, 0 otherwise */
static int sh_place_restore(HWND h)
{
    WCHAR ini[MAX_PATH], v[96];
    RECT r;
    WINDOWPLACEMENT wp;
    if (!sh_place_file(ini) || !GetPrivateProfileStringW(g_aumid, L"Rect", L"", v, 96, ini)) {
        return 0;
    }
    if (swscanf(v, L"%ld,%ld,%ld,%ld", &r.left, &r.top, &r.right, &r.bottom) != 4 || r.right - r.left < 100 ||
        r.bottom - r.top < 100 || !MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) {
        return 0;
    }
    memset(&wp, 0, sizeof wp);
    wp.length = sizeof wp;
    wp.showCmd = SW_HIDE;
    wp.rcNormalPosition = r;
    SetWindowPlacement(h, &wp);
    g_sh_placed = 1;
    slog("[shell] window placement restored: %ls", v);
    return GetPrivateProfileIntW(g_aumid, L"Max", 0, ini) ? SW_SHOWMAXIMIZED : SW_SHOW;
}
/* first launch: size from the app's minimum - narrow apps (Calculator, 320x500) a compact portrait window, wider
   ones a desktop-sized one; centred, clamped to the work area */
static void sh_place_default(HWND h, float minw, float minh)
{
    float s = wa_scale(h), w, hh;
    RECT rc, wk;
    int x, y;
    if (!g_wxr_on || g_sh_placed || !h) {
        return;
    }
    if (minw >= 400) {
        w = 1100;
        hh = 720;
    } else { /* only really narrow apps (Calculator, 320) start compact; the Store asks for 500 */
        w = minw + 40 > 360 ? minw + 40 : 360;
        hh = minh + 100 > 600 ? minh + 100 : 600;
    }
    SetRect(&rc, 0, 0, (LONG)(w * s), (LONG)(hh * s));
    AdjustWindowRectEx(&rc, (DWORD)GetWindowLongPtrW(h, GWL_STYLE), FALSE, (DWORD)GetWindowLongPtrW(h, GWL_EXSTYLE));
    if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &wk, 0)) {
        return;
    }
    if (rc.right - rc.left > (wk.right - wk.left) * 9 / 10) {
        rc.right = rc.left + (wk.right - wk.left) * 9 / 10;
    }
    if (rc.bottom - rc.top > (wk.bottom - wk.top) * 9 / 10) {
        rc.bottom = rc.top + (wk.bottom - wk.top) * 9 / 10;
    }
    x = wk.left + ((wk.right - wk.left) - (rc.right - rc.left)) / 2;
    y = wk.top + ((wk.bottom - wk.top) - (rc.bottom - rc.top)) / 2;
    SetWindowPos(h, NULL, x, y, rc.right - rc.left, rc.bottom - rc.top, SWP_NOZORDER | SWP_NOACTIVATE);
    slog("[shell] first-launch window size %gx%g DIP (app minimum %gx%g)", w, hh, minw, minh);
}
static BOOL CALLBACK sh_notify_accent_window(HWND window, LPARAM process)
{
    DWORD owner = 0;
    GetWindowThreadProcessId(window, &owner);
    if (owner == (DWORD)process) {
        PostMessageW(window, WM_THEMECHANGED, 0, 0);
    }
    return TRUE;
}
static LRESULT CALLBACK sh_frame_subclass(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
static void sh_quiet_show(HWND h);
static void sh_fit_caption_content(HWND window, HWND content)
{
    RECT client, frame, buttons;
    RECT current;
    POINT origin = {0, 0};
    POINT parent_origin = {0, 0};
    int top = sh_frame_top(window);
    if (!GetClientRect(window, &client)) {
        return;
    }
    if (!GetClientRect(content, &current)) {
        return;
    }
    if (client.bottom < top) {
        client.bottom = top;
    }
    ClientToScreen(content, &origin);
    parent_origin.y = top;
    ClientToScreen(window, &parent_origin);
    if (current.right != client.right || current.bottom != client.bottom - top || origin.x != parent_origin.x ||
        origin.y != parent_origin.y) {
        SetWindowPos(content, NULL, 0, top, client.right, client.bottom - top, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    origin.x = origin.y = 0;
    if (sh_caption_buttons(window, &buttons) && GetWindowRect(window, &frame) && ClientToScreen(content, &origin)) {
        HRGN region = CreateRectRgn(0, 0, client.right, client.bottom - top);
        HRGN excluded;
        HRGN previous = CreateRectRgn(0, 0, 0, 0);
        OffsetRect(&buttons, frame.left - origin.x, frame.top - origin.y);
        excluded = CreateRectRgn(buttons.left, buttons.top, buttons.right, buttons.bottom);
        /* own buttons: a hole each, so the gap before Close shows the app */
        {
            RECT own[3];
            int i;
            if (excluded && sh_own_buttons(window, own)) {
                SetRectRgn(excluded, 0, 0, 0, 0);
                for (i = 0; i < 3; i++) {
                    HRGN one = CreateRectRgn(own[i].left, own[i].top - top, own[i].right, own[i].bottom - top);
                    if (one) {
                        CombineRgn(excluded, excluded, one, RGN_OR);
                        DeleteObject(one);
                    }
                }
            }
        }
        if (region && excluded && CombineRgn(region, region, excluded, RGN_DIFF) != ERROR) {
            BOOL unchanged = previous && GetWindowRgn(content, previous) != ERROR && EqualRgn(previous, region);
            if (!unchanged && SetWindowRgn(content, region, TRUE)) {
                region = NULL;
                RedrawWindow(window, &buttons, NULL, RDW_INVALIDATE | RDW_FRAME | RDW_NOCHILDREN);
            }
        }
        if (previous) {
            DeleteObject(previous);
        }
        if (excluded) {
            DeleteObject(excluded);
        }
        if (region) {
            DeleteObject(region);
        }
    }
    wxr_splash_resize(content); /* takes the new hole */
}
static LRESULT CALLBACK sh_caption_host_proc(HWND window, UINT message, WPARAM parameter, LPARAM data)
{
    HWND content = (HWND)GetWindowLongPtrW(window, GWLP_USERDATA);
    if (message == WM_NCCREATE) {
        content = (HWND)((CREATESTRUCTW *)data)->lpCreateParams;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)content);
    }
    if (message == WM_SIZE && content && GetParent(content) == window && parameter != SIZE_MINIMIZED) {
        sh_fit_caption_content(window, content);
    }
    if (message == WM_PAINT) {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        if (dc) {
            FillRect(dc, &paint.rcPaint, (HBRUSH)GetStockObject(BLACK_BRUSH));
            sh_paint_own_buttons(window, dc);
        }
        EndPaint(window, &paint);
        return 0;
    }
    if (message == WM_ACTIVATE && content) {
        SendMessageW(content, message, parameter, data);
    }
    if (content && (message == WM_SETTINGCHANGE || message == WM_THEMECHANGED || message == WM_DWMCOMPOSITIONCHANGED)) {
        SendMessageW(content, message, parameter, data);
    }
    if (message == WM_SETFOCUS && content) {
        SetFocus(content);
    }
    /* closing goes to the CoreWindow, which ends the app its own way; the frame follows when the CoreWindow is
       destroyed (WM_APP + 0x276 from sh_frame_subclass) */
    if (message == WM_CLOSE && content && IsWindow(content)) {
        SendMessageW(content, WM_CLOSE, 0, 0);
        return 0;
    }
    if (message == WM_APP + 0x276 || (message == WM_CLOSE && !(content && IsWindow(content)))) {
        DestroyWindow(window);
        return 0;
    }
    return DefWindowProcW(window, message, parameter, data);
}
static HWND sh_caption_host(HWND content)
{
    HWND existing = (HWND)GetPropW(content, L"WXR.CaptionHost");
    WNDCLASSW window_class;
    RECT bounds;
    WCHAR title[256];
    LONG_PTR style;
    HWND window;
    if (existing) {
        return existing;
    }
    if (!GetWindowRect(content, &bounds)) {
        return NULL;
    }
    memset(&window_class, 0, sizeof window_class);
    window_class.lpfnWndProc = sh_caption_host_proc;
    window_class.hInstance = g_wxr_self;
    window_class.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    window_class.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    window_class.lpszClassName = L"WXR.ApplicationFrame";
    RegisterClassW(&window_class);
    GetWindowTextW(content, title, 256);
    style = GetWindowLongPtrW(content, GWL_STYLE);
    window = CreateWindowExW(WS_EX_APPWINDOW, L"WXR.ApplicationFrame", title, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top, NULL,
                             NULL, g_wxr_self, content);
    if (!window) {
        return NULL;
    }
    SetPropW(content, L"WXR.CaptionHost", window);
    SetPropW(window, L"WXR.CoreWindow", content);
    SetWindowSubclass(content, sh_frame_subclass, 1, 0);
    SetWindowLongPtrW(content, GWL_STYLE,
                      (style & ~(WS_OVERLAPPEDWINDOW | WS_POPUP | WS_MAXIMIZE | WS_MINIMIZE)) | WS_CHILD | WS_VISIBLE);
    SetWindowLongPtrW(content, GWL_EXSTYLE,
                      GetWindowLongPtrW(content, GWL_EXSTYLE) & ~(WS_EX_APPWINDOW | WS_EX_WINDOWEDGE | WS_EX_LAYERED));
    SetParent(content, window);
    wxr_window_decorate(window);
    sh_quiet_show(window);
    ShowWindow(window, (style & WS_MAXIMIZE) ? SW_MAXIMIZE : SW_SHOW);
    return window;
}
static void sh_refresh_caption(HWND window)
{
    typedef HRESULT(WINAPI * ExtendFrame)(HWND, const RECT *);
    typedef HRESULT(WINAPI * SetFrameAttribute)(HWND, DWORD, const void *, DWORD);
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    ExtendFrame extend = dwm ? (ExtendFrame)GetProcAddress(dwm, "DwmExtendFrameIntoClientArea") : NULL;
    SetFrameAttribute attribute = dwm ? (SetFrameAttribute)GetProcAddress(dwm, "DwmSetWindowAttribute") : NULL;
    /* MARGINS: left, right, top, bottom */
    RECT glass = {0, 0, 0, 0};
    int native_rendering = 2;
    if (attribute) {
        attribute(window, 2, &native_rendering, sizeof native_rendering);
    }
    SetWindowPos(window, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    glass.right = sh_frame_top(window) + sh_caption_height(window);
    if (extend) {
        extend(window, &glass);
    }
    {
        HWND content = (HWND)GetPropW(window, L"WXR.CoreWindow");
        if (content) {
            sh_fit_caption_content(window, content);
        }
    }
    if (dwm) {
        FreeLibrary(dwm);
    }
    RedrawWindow(window, NULL, NULL, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
}
static void sh_apply_titlebar(HWND window, BOOL extended)
{
    typedef HRESULT(WINAPI * ThemeAttr)(HWND, int, void *, DWORD);
    HMODULE theme = GetModuleHandleW(L"uxtheme.dll");
    ThemeAttr attr = theme ? (ThemeAttr)GetProcAddress(theme, "SetWindowThemeAttribute") : NULL;
    DWORD options[2] = {extended ? 3 : 0, 3};
    HWND content = window;
    if (extended) {
        window = sh_caption_host(content);
        if (!window) {
            return;
        }
        SetPropW(content, L"WXR.NativeCaptionOverlay", (HANDLE)1);
    } else if (GetPropW(content, L"WXR.CaptionHost")) {
        window = (HWND)GetPropW(content, L"WXR.CaptionHost");
        RemovePropW(content, L"WXR.NativeCaptionOverlay");
    }
    if (attr) {
        attr(window, 1, options, sizeof options);
    }
    if (extended) {
        SetPropW(window, L"WXR.NativeCaptionOverlay", (HANDLE)1);
    } else {
        RemovePropW(window, L"WXR.NativeCaptionOverlay");
    }
    SetWindowSubclass(window, sh_frame_subclass, 1, extended);
    sh_refresh_caption(window);
}
/* another view of the app is still open: closing this one does not end the app */
static BOOL CALLBACK sh_other_view(HWND h, LPARAM closing)
{
    WCHAR cls[64];
    DWORD pid = 0;
    HWND content = (HWND)GetPropW(h, L"WXR.CoreWindow");
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || h == (HWND)closing || content == (HWND)closing) {
        return TRUE;
    }
    return !(content || (GetClassNameW(h, cls, 64) && !lstrcmpW(cls, L"Windows.UI.Core.CoreWindow")));
}
/* WM_CLOSE of the app's last view: TRUE = the app suspends and its process ends, the window only disappears */
static BOOL sh_suspend_close(HWND h)
{
    HWND host = (HWND)GetPropW(h, L"WXR.CaptionHost");
    if (!EnumWindows(sh_other_view, (LPARAM)h) || !psm_close()) {
        return FALSE;
    }
    sh_place_save(h);
    ShowWindow(host ? host : h, SW_HIDE);
    return TRUE;
}
static LRESULT CALLBACK sh_frame_subclass(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id;
    (void)ref;
    /* restoring from the taskbar activates the window while still minimized, which the CoreWindow takes as inactive,
       and no other WM_ACTIVATE follows */
    if (msg == WM_ACTIVATE && LOWORD(wp) != WA_INACTIVE && HIWORD(wp)) {
        wp = MAKEWPARAM(LOWORD(wp), 0);
    }
    if (msg == WM_CLOSE && (sh_close_request(h) || sh_suspend_close(h))) {
        return 0;
    }
    {
        HWND host = (HWND)GetPropW(h, L"WXR.CaptionHost");
        if (host && msg == WM_DESTROY) {
            RemovePropW(h, L"WXR.CaptionHost");
            RemovePropW(host, L"WXR.CoreWindow");
            PostMessageW(host, WM_APP + 0x276, 0, 0);
            host = NULL;
        }
        if (host && msg == WM_SETTEXT) {
            SetWindowTextW(host, (LPCWSTR)lp);
        }
        if (host && msg == WM_NCHITTEST) {
            LRESULT hit = SendMessageW(host, msg, wp, lp);
            if (hit != HTCLIENT) {
                return HTTRANSPARENT;
            }
        }
        if (host && (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK)) {
            POINT point = {(short)LOWORD(lp), (short)HIWORD(lp)};
            ClientToScreen(h, &point);
            LPARAM screen_position = MAKELPARAM((short)point.x, (short)point.y);
            LRESULT hit = SendMessageW(host, WM_NCHITTEST, 0, screen_position);
            if (hit != HTCLIENT) {
                return SendMessageW(host, msg == WM_LBUTTONDOWN ? WM_NCLBUTTONDOWN : WM_NCLBUTTONDBLCLK, hit,
                                    screen_position);
            }
        }
    }
    if (msg == WM_APP + 0x273) {
        sh_apply_titlebar(h, wp != 0);
        return 0;
    }
    if (msg == WM_APP + 0x274) {
        if (ref) {
            sh_refresh_caption(h);
        }
        return 0;
    }
    if (msg == WM_APP + 0x275) {
        HWND content = (HWND)GetPropW(h, L"WXR.CoreWindow");
        if (ref && content) {
            sh_fit_caption_content(h, content);
        }
        return 0;
    }
    if (ref) {
        if (msg == WM_SIZE && wp != SIZE_MINIMIZED) {
            PostMessageW(h, WM_APP + 0x275, 0, 0);
        }
        if (msg == WM_THEMECHANGED || msg == WM_DWMCOMPOSITIONCHANGED || msg == WM_ACTIVATE) {
            PostMessageW(h, WM_APP + 0x274, 0, 0);
        }
        /* a theme change that turns DWM back on is still settling when these arrive (a maximized frame's glass did
           not take): once more when it has settled, and again later, as 1 s is not always enough */
        if (msg == WM_THEMECHANGED || msg == WM_DWMCOMPOSITIONCHANGED || msg == WM_DISPLAYCHANGE) {
            SetTimer(h, 0x5752, 1000, NULL);
            SetTimer(h, 0x5753, 3000, NULL);
        }
        if (msg == WM_TIMER && (wp == 0x5752 || wp == 0x5753)) {
            KillTimer(h, wp);
            sh_refresh_caption(h);
            return 0;
        }
        if (msg == WM_NCCALCSIZE && wp) {
            RECT *bounds = (RECT *)lp;
            if (IsZoomed(h)) {
                int horizontal = GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                int vertical = GetSystemMetrics(SM_CYSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                bounds->left += horizontal;
                bounds->right -= horizontal;
                /* not the top: sh_frame_top */
                bounds->bottom -= vertical;
            }
            return 0;
        }
        typedef BOOL(WINAPI * DwmProc)(HWND, UINT, WPARAM, LPARAM, LRESULT *);
        static DwmProc dwm;
        LRESULT native_result = 0;
        if (sh_own_button_msg(h, msg, wp, lp, &native_result)) {
            return native_result;
        }
        if (!dwm) {
            dwm = (DwmProc)GetProcAddress(GetModuleHandleW(L"dwmapi.dll"), "DwmDefWindowProc");
        }
        if (dwm && dwm(h, msg, wp, lp, &native_result)) {
            return native_result;
        }
        switch (msg) {
        case WM_NCPAINT:
        case WM_NCACTIVATE:
        case WM_NCMOUSEMOVE:
        case WM_NCMOUSELEAVE:
        case WM_NCLBUTTONDOWN:
        case WM_NCLBUTTONUP:
        case WM_NCLBUTTONDBLCLK:
        case WM_NCRBUTTONDOWN:
        case WM_NCRBUTTONUP:
        case WM_NCRBUTTONDBLCLK:
        case WM_SYSCOMMAND:
            return DefWindowProcW(h, msg, wp, lp);
        }
        if (msg == WM_NCHITTEST) {
            LRESULT hit = 0;
            if (!IsZoomed(h)) {
                RECT frame;
                if (GetWindowRect(h, &frame)) {
                    int horizontal = GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                    int vertical = GetSystemMetrics(SM_CYSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                    int pointer_x = (short)LOWORD(lp), pointer_y = (short)HIWORD(lp);
                    BOOL left = pointer_x < frame.left + horizontal;
                    BOOL right = pointer_x >= frame.right - horizontal;
                    BOOL top = pointer_y < frame.top + vertical;
                    BOOL bottom = pointer_y >= frame.bottom - vertical;
                    if (top && left) {
                        return HTTOPLEFT;
                    }
                    if (top && right) {
                        return HTTOPRIGHT;
                    }
                    if (bottom && left) {
                        return HTBOTTOMLEFT;
                    }
                    if (bottom && right) {
                        return HTBOTTOMRIGHT;
                    }
                    if (left) {
                        return HTLEFT;
                    }
                    if (right) {
                        return HTRIGHT;
                    }
                    if (top) {
                        return HTTOP;
                    }
                    if (bottom) {
                        return HTBOTTOM;
                    }
                }
            }
            hit = DefWindowProcW(h, msg, wp, lp);
            /* user32's guess at buttons it no longer draws */
            if ((hit == HTMINBUTTON || hit == HTMAXBUTTON || hit == HTCLOSE || hit == HTHELP) && !sh_composited()) {
                hit = HTCAPTION;
            }
            /* HTSYSMENU: user32's place for the icon of a caption that is not there, over the app's back button */
            if (hit == HTCLIENT || hit == HTCAPTION || hit == HTSYSMENU) {
                POINT point = {(short)LOWORD(lp), (short)HIWORD(lp)};
                HWND content = (HWND)GetPropW(h, L"WXR.CoreWindow");
                int drag;
                /* the app's own drag area (Window.SetTitleBar), without the controls it has over it */
                content = content ? content : h;
                ScreenToClient(content, &point);
                drag = g_drag_hit ? g_drag_hit(content, point.x, point.y) : -1;
                if (drag >= 0) {
                    return drag ? HTCAPTION : HTCLIENT;
                }
                /* none named: the caption's height, but for a back button's place */
                point.x = (short)LOWORD(lp);
                point.y = (short)HIWORD(lp);
                ScreenToClient(h, &point);
                point.y -= sh_frame_top(h);
                if (point.y >= 0 && point.y < sh_caption_height(h)) {
                    return point.x < (int)(48 * wa_scale(h)) ? HTCLIENT : HTCAPTION;
                }
            }
            return hit;
        }
    }
    if (g_wxr_on && !GetPropW(h, L"WXR.EarlyFrame")) { /* the early frame keeps no placement */
        if (msg == WM_DWMCOLORIZATIONCOLORCHANGED) {
            EnumWindows(sh_notify_accent_window, (LPARAM)GetCurrentProcessId());
        }
        if (msg == WM_SIZE || msg == WM_MOVE) {
            wxr_splash_resize(h);
        }
        if (msg == WM_EXITSIZEMOVE) {
            g_sh_placed = 1;
            sh_place_save(h);
        } else if (msg == WM_SIZE && (wp == SIZE_MAXIMIZED || wp == SIZE_RESTORED) && IsWindowVisible(h) &&
                   g_sh_placed) {
            sh_place_save(h);
        } else if (msg == WM_CLOSE || msg == WM_DESTROY) {
            sh_place_save(h);
        }
    }
    if (msg == WM_GETMINMAXINFO && g_sh_min_w > 0 && g_sh_min_h > 0) {
        LRESULT r = DefSubclassProc(h, msg, wp, lp);
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        float s = wa_scale(h);
        RECT rc = {0, 0, (LONG)(g_sh_min_w * s + 0.5f), (LONG)(g_sh_min_h * s + 0.5f)};
        AdjustWindowRectEx(&rc, (DWORD)GetWindowLongPtrW(h, GWL_STYLE), FALSE,
                           (DWORD)GetWindowLongPtrW(h, GWL_EXSTYLE));
        mm->ptMinTrackSize.x = rc.right - rc.left;
        mm->ptMinTrackSize.y = rc.bottom - rc.top;
        return r;
    }
    if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(h, sh_frame_subclass, 1);
    }
    /* a caption button of the window's own title bar: user32 waits here for its release */
    if (msg == WM_NCLBUTTONDOWN && (wp == HTMINBUTTON || wp == HTMAXBUTTON || wp == HTCLOSE)) {
        LRESULT r;
        t_in_caption = 1;
        r = DefSubclassProc(h, msg, wp, lp);
        t_in_caption = 0;
        return r;
    }
    return DefSubclassProc(h, msg, wp, lp);
}
/* creation rect of an app window with the given styles: the launch size (DIPs), centred on the work area */
static void sh_launch_rect(DWORD style, DWORD exstyle, RECT *out)
{
    float s = wa_scale(NULL);
    UINT lw, lh;
    RECT rc, wk;
    int x = 0, y = 0;
    sh_launch_size(&lw, &lh);
    SetRect(&rc, 0, 0, (LONG)(lw * s), (LONG)(lh * s));
    AdjustWindowRectEx(&rc, style, FALSE, exstyle);
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &wk, 0)) {
        if (rc.right - rc.left > wk.right - wk.left) {
            rc.left = 0;
            rc.right = wk.right - wk.left;
        }
        if (rc.bottom - rc.top > wk.bottom - wk.top) {
            rc.top = 0;
            rc.bottom = wk.bottom - wk.top;
        }
        x = wk.left + ((wk.right - wk.left) - (rc.right - rc.left)) / 2;
        y = wk.top + ((wk.bottom - wk.top) - (rc.bottom - rc.top)) / 2;
        if (x < wk.left) {
            x = wk.left;
        }
        if (y < wk.top) {
            y = wk.top;
        }
    }
    SetRect(out, x, y, x + rc.right - rc.left, y + rc.bottom - rc.top);
}

/* ---- Early frame. Win10's shell (ApplicationFrameHost, a process of its own) shows an activated app's frame and
   splash screen at once; the app's CoreWindow comes ~300 ms later. The broker (wxrsvc), which starts every app, does
   the same through WxrEarlyFrame: a stand-in from what the shell data and window.ini already know - placement,
   title-bar style, title, icon, taskbar identity and the manifest's splash screen. Never-opened apps get the
   first-launch size and the standard frame. When the app's CoreWindow is about to show, it takes the stand-in's
   placement (moved, maximized or minimized meanwhile); once the CoreWindow and its own splash have painted, the
   stand-in goes. Closing the stand-in ends the app, as closing a splash screen does on Win10. The stand-in is found
   by class and process id (GWLP_USERDATA). */
#define SH_EARLY_HANDOVER (WM_APP + 0x277)
typedef struct {
    WxrSplash_ splash;
    HANDLE process;
    int extended;
} EarlyFrame_;
static HWND g_early; /* in the app: the broker's stand-in, from sh_early_adopt to the handover */
/* The app's window replaces the stand-in in place: shown without DWM's open animation (it would open the window a
   second time over the stand-in), animations back on when the splash leaves (minimize, restore). */
static int g_sh_quiet_pending;
static HWND g_sh_quiet;
static void sh_transitions(HWND h, BOOL disabled)
{
    typedef HRESULT(WINAPI * SetAttribute)(HWND, DWORD, const void *, DWORD);
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    SetAttribute set = dwm ? (SetAttribute)GetProcAddress(dwm, "DwmSetWindowAttribute") : NULL;
    if (set) {
        set(h, 3 /* DWMWA_TRANSITIONS_FORCEDISABLED */, &disabled, sizeof disabled);
    }
    if (dwm) {
        FreeLibrary(dwm);
    }
}
static void sh_quiet_show(HWND h) /* before the app's top window is first shown */
{
    if (g_sh_quiet_pending) {
        g_sh_quiet_pending = 0;
        g_sh_quiet = h;
        sh_transitions(h, TRUE);
    }
}
static void sh_quiet_end(void) /* wxrldr.inc WxrFramePresented */
{
    HWND h = g_sh_quiet;
    g_sh_quiet = NULL;
    if (h && IsWindow(h)) {
        sh_transitions(h, FALSE);
    }
}
static void sh_early_paint(HWND h, HDC dc, const EarlyFrame_ *e)
{
    RECT client, area;
    GetClientRect(h, &client);
    area = client;
    if (e->extended) {
        /* as the app's window looks under its splash: opaque splash up to the top edge, buttons clear. The whole client
           is DWM frame here, where GDI's alpha 0 shows as glass: paint into a 32-bit buffer and set alpha ourselves */
        RECT clear[3], frame;
        POINT origin = {0, 0};
        int i, x, y, n = 0, w = client.right, ht = client.bottom;
        BITMAPINFO bi = {{sizeof(BITMAPINFOHEADER), w, -ht, 1, 32, BI_RGB}};
        DWORD *px = NULL;
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = w > 0 && ht > 0 ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&px, NULL, 0) : NULL;
        if (sh_own_buttons(h, clear)) {
            n = 3;
        } else if (sh_caption_buttons(h, &clear[0]) && GetWindowRect(h, &frame) && ClientToScreen(h, &origin)) {
            OffsetRect(&clear[0], frame.left - origin.x, frame.top - origin.y);
            n = 1;
        }
        if (mem && bmp && px) {
            HGDIOBJ old = SelectObject(mem, bmp);
            wxr_splash_paint(mem, &area, &e->splash);
            GdiFlush();
            for (i = 0; i < w * ht; i++) {
                px[i] |= 0xFF000000;
            }
            for (i = 0; i < n; i++) {
                for (y = max(clear[i].top, 0); y < min(clear[i].bottom, ht); y++) {
                    for (x = max(clear[i].left, 0); x < min(clear[i].right, w); x++) {
                        px[y * w + x] = 0;
                    }
                }
            }
            BitBlt(dc, 0, 0, w, ht, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
        } else {
            wxr_splash_paint(dc, &area, &e->splash);
        }
        if (bmp) {
            DeleteObject(bmp);
        }
        if (mem) {
            DeleteDC(mem);
        }
        sh_paint_own_buttons(h, dc);
    } else {
        wxr_splash_paint(dc, &area, &e->splash);
    }
}
static LRESULT CALLBACK sh_early_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    EarlyFrame_ *e = (EarlyFrame_ *)GetPropW(h, L"WXR.EarlyState");
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(h, &paint);
        if (dc && e) {
            sh_early_paint(h, dc, e);
        }
        EndPaint(h, &paint);
        return 0;
    }
    case WM_SIZE:
        InvalidateRect(h, NULL, FALSE);
        break;
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
    case WM_DWMCOLORIZATIONCOLORCHANGED:
        g_splash_wallpaper_generation++;
        InvalidateRect(h, NULL, FALSE);
        break;
    case WM_CLOSE:
        slog("[shell] early frame closed before the app's window came: app ended");
        if (e && e->process) {
            TerminateProcess(e->process, 0);
        }
        DestroyWindow(h);
        return 0;
    case SH_EARLY_HANDOVER: /* the app's window has painted: one composition pass so it is on screen first */
        if (sh_composited()) {
            typedef HRESULT(WINAPI * Flush)(void);
            HMODULE dwm = GetModuleHandleW(L"dwmapi.dll");
            Flush flush = dwm ? (Flush)GetProcAddress(dwm, "DwmFlush") : NULL;
            if (flush) {
                flush();
            }
        }
        slog("[shell] early frame handed over to the app's window");
        DestroyWindow(h);
        return 0;
    case WM_TIMER:
        slog("[shell] early frame: no app window after 20 s, removed");
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        RemovePropW(h, L"WXR.EarlyState");
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
/* the broker, after starting a UWP app (pid, process): shows the stand-in and runs it on this thread until the app's
   window takes over, the app ends, or 20 s pass */
__declspec(dllexport) void WINAPI WxrEarlyFrame(const WCHAR *aumid, DWORD pid, HANDLE process)
{
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    WCHAR ini[MAX_PATH], v[96], user[128];
    const WCHAR *bang = wcschr(aumid, L'!');
    DWORD user_size = 128;
    WNDCLASSW window_class;
    WINDOWPLACEMENT placement;
    RECT rect;
    int maximized = 0, restored = 0;
    DWORD style = WS_OVERLAPPEDWINDOW, exstyle = WS_EX_APPWINDOW;
    EarlyFrame_ e;
    HWND h;
    BOOL pending = FALSE;
    if (InitOnceBeginInitialize(&once, 0, &pending, NULL) && pending) { /* the broker is not under the loader layer */
        WCHAR *s;
        if (!g_wxr_self) {
            g_wxr_self = g_self;
        }
        if (!g_wxr_layer[0]) {
            GetModuleFileNameW(g_self, g_wxr_layer, MAX_PATH);
            if ((s = wcsrchr(g_wxr_layer, L'\\'))) {
                *s = 0;
            }
        }
        if (!g_wxr_root[0]) {
            lstrcpyW(g_wxr_root, g_wxr_layer);
            if ((s = wcsrchr(g_wxr_root, L'\\'))) {
                *s = 0;
            }
        }
        SetProcessDPIAware(); /* as the apps are (wxr_configure_dpi_awareness): same pixels for placements */
        memset(&window_class, 0, sizeof window_class);
        window_class.lpfnWndProc = sh_early_proc;
        window_class.hInstance = g_wxr_self;
        window_class.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_APPSTARTING);
        window_class.lpszClassName = L"WXR.EarlyFrame";
        RegisterClassW(&window_class);
        InitOnceComplete(&once, 0, NULL);
    }
    memset(&e, 0, sizeof e);
    e.process = process;
    if (!wxr_splash_read(&e.splash, aumid)) {
        return;
    }
    if (GetUserNameW(user, &user_size)) {
        _snwprintf(ini, MAX_PATH, L"%ls\\Users\\%ls\\window.ini", g_wxr_root, user);
        if (GetPrivateProfileStringW(aumid, L"Rect", L"", v, 96, ini) &&
            swscanf(v, L"%ld,%ld,%ld,%ld", &rect.left, &rect.top, &rect.right, &rect.bottom) == 4 &&
            rect.right - rect.left >= 100 && rect.bottom - rect.top >= 100 &&
            MonitorFromRect(&rect, MONITOR_DEFAULTTONULL)) {
            restored = 1;
            maximized = GetPrivateProfileIntW(aumid, L"Max", 0, ini);
        }
        e.extended = GetPrivateProfileIntW(aumid, L"TitleBar", 0, ini) == 1;
    }
    if (!restored) {
        sh_launch_rect(style, exstyle, &rect);
    }
    h = CreateWindowExW(exstyle, L"WXR.EarlyFrame", bang ? bang + 1 : aumid, style, rect.left, rect.top,
                        rect.right - rect.left, rect.bottom - rect.top, NULL, NULL, g_wxr_self, NULL);
    if (!h) {
        wxr_splash_free(&e.splash);
        return;
    }
    SetPropW(h, L"WXR.EarlyFrame", (HANDLE)1);
    SetPropW(h, L"WXR.EarlyState", &e);
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)pid);
    memset(&placement, 0, sizeof placement);
    placement.length = sizeof placement;
    placement.showCmd = SW_HIDE;
    placement.rcNormalPosition = rect;
    SetWindowPlacement(h, &placement); /* a placement (workspace coordinates), as sh_place_restore applies it */
    if (e.extended) {
        typedef HRESULT(WINAPI * ThemeAttr)(HWND, int, void *, DWORD);
        HMODULE theme = GetModuleHandleW(L"uxtheme.dll");
        ThemeAttr attr;
        DWORD options[2] = {3, 3};
        if (!theme) {
            theme = LoadLibraryW(L"uxtheme.dll");
        }
        attr = theme ? (ThemeAttr)GetProcAddress(theme, "SetWindowThemeAttribute") : NULL;
        if (attr) {
            attr(h, 1, options, sizeof options);
        }
        SetPropW(h, L"WXR.NativeCaptionOverlay", (HANDLE)1);
        SetWindowSubclass(h, sh_frame_subclass, 1, 1);
        sh_refresh_caption(h);
    }
    wxr_window_identity(h, aumid, bang ? bang + 1 : aumid);
    ShowWindow(h, maximized ? SW_SHOWMAXIMIZED : SW_SHOW);
    UpdateWindow(h);
    SetForegroundWindow(h);
    AllowSetForegroundWindow(pid); /* the app's window takes the foreground from this one */
    SetTimer(h, 1, 20000, NULL);
    slog("[shell] early frame %p for %ls (pid %lu): %ls, %ls frame", (void *)h, aumid, (unsigned long)pid,
         restored ? L"remembered placement" : L"first-launch size", e.extended ? L"control-only" : L"standard");
    for (;;) {
        MSG m;
        DWORD wait = MsgWaitForMultipleObjects(process ? 1 : 0, &process, FALSE, INFINITE, QS_ALLINPUT);
        if (process && wait == WAIT_OBJECT_0) { /* the app ended first */
            if (IsWindow(h)) {
                DestroyWindow(h);
            }
            process = NULL;
        }
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) {
                wxr_splash_free(&e.splash);
                return;
            }
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
}
static BOOL CALLBACK sh_early_find(HWND h, LPARAM found)
{
    WCHAR name[32];
    if (GetWindowLongPtrW(h, GWLP_USERDATA) == (LONG_PTR)GetCurrentProcessId() && GetClassNameW(h, name, 32) &&
        !lstrcmpW(name, L"WXR.EarlyFrame")) {
        *(HWND *)found = h;
        return FALSE;
    }
    return TRUE;
}
/* the CoreWindow h, not shown yet, takes the stand-in's placement; returns how to show it (0: no stand-in) */
static int sh_early_adopt(HWND h)
{
    WINDOWPLACEMENT placement;
    HWND early = NULL;
    int show;
    EnumWindows(sh_early_find, (LPARAM)&early);
    memset(&placement, 0, sizeof placement);
    placement.length = sizeof placement;
    if (!early || !GetWindowPlacement(early, &placement)) {
        return 0;
    }
    show = IsIconic(early) ? SW_SHOWMINNOACTIVE : IsZoomed(early) ? SW_SHOWMAXIMIZED : SW_SHOW;
    placement.showCmd = SW_HIDE;
    placement.flags = 0;
    SetWindowPlacement(h, &placement);
    g_early = early;
    g_sh_quiet_pending = 1;
    slog("[shell] the app's window takes the early frame's placement (%ld,%ld,%ld,%ld)",
         placement.rcNormalPosition.left, placement.rcNormalPosition.top, placement.rcNormalPosition.right,
         placement.rcNormalPosition.bottom);
    return show;
}
/* the app's window and its splash have been shown: paint them now, then the stand-in goes */
static void sh_early_handover(HWND top)
{
    if (!g_early) {
        return;
    }
    UpdateWindow(top);
    if (g_splash) {
        UpdateWindow(g_splash);
    }
    PostMessageW(g_early, SH_EARLY_HANDOVER, 0, 0);
    g_early = NULL;
}
typedef HRESULT(WINAPI *PPrivateCreateCoreWindow)(DWORD type, const WCHAR *title, int x, int y, UINT w, UINT h,
                                                  DWORD flags, HWND parent, const GUID *iid, void **out);
static HRESULT WINAPI wfa_create_core_window(void *i, void *title, void **window)
{
    static PPrivateCreateCoreWindow pcreate;
    const WCHAR *str;
    UINT32 len = 0;
    HRESULT hr;
    (void)i;
    if (!window) {
        return E_POINTER;
    }
    *window = NULL;
    if (!pcreate) {
        int d;
        HMODULE ui = NULL;
        alock(1);
        act_init();
        alock(0);
        for (d = 0; d < g_ndll; d++) {
            if (!lstrcmpiW(g_dllname[d], L"Windows.UI.dll")) {
                ui = act_load(d);
            }
        }
        if (!ui) {
            return HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND);
        }
        pcreate = (PPrivateCreateCoreWindow)GetProcAddress(ui, (const char *)(ULONG_PTR)1500);
        if (!pcreate) {
            return E_FAIL;
        }
    }
    str = p_raw(title, &len);
    if (!str || !len) {
        str = L"App";
    }
    slog("[shell] CreateCoreWindow(%ls) on tid %lu", str, GetCurrentThreadId());
    {
        UINT lw, lh;
        sh_launch_size(&lw, &lh);
        hr = pcreate(1, str, 0, 0, lw, lh, 0, NULL, &SH_IID_ICoreWindow, window);
    }
    slog("[shell] PrivateCreateCoreWindow -> 0x%08lX window=%p hwnd=%p", (unsigned long)hr, *window,
         (void *)g_lastwnd_created);
    if (FAILED(hr)) {
        return hr;
    }
    {
        HWND h = g_lastwnd_created;
        if (h) {
            LONG_PTR st = GetWindowLongPtrW(h, GWL_STYLE);
            RECT rc;
            st = (st & ~(WS_POPUP | WS_CHILD)) | WS_OVERLAPPEDWINDOW;
            SetWindowLongPtrW(h, GWL_STYLE, st);
            sh_launch_rect((DWORD)st, (DWORD)GetWindowLongPtrW(h, GWL_EXSTYLE), &rc);
            SetWindowPos(h, NULL, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
                         SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
            SetWindowSubclass(h, sh_frame_subclass, 1, 0);
            /* name, icon, taskbar identity from the shell data (wxr sync); WXR_WINDOW_TITLE overrides the name */
            wxr_window_decorate(h);
            g_hosted_wnd = h;
            if (g_wxr_on && !g_sh_title_extended && !g_sh_title_set) {
                WCHAR ini[MAX_PATH];
                if (sh_place_file(ini) && GetPrivateProfileIntW(g_aumid, L"TitleBar", 0, ini) == 1) {
                    g_sh_title_extended = g_sh_title_pre = TRUE;
                }
            }
            {
                /* WXR: the last placement of this app (applied hidden), then the frame shown: the control-only one
                   when the title bar is extended (it takes the CoreWindow's placement), with the manifest's splash
                   screen over the content until the app's first frames */
                int sc = g_wxr_on ? sh_place_restore(h) : 0, early = g_wxr_on ? sh_early_adopt(h) : 0;
                HWND top = h;
                if (early) {
                    sc = early;
                }
                if (g_wxr_on) {
                    wxr_splash_create(h);
                }
                if (g_wxr_on && g_sh_title_extended) {
                    sh_apply_titlebar(h, TRUE);
                    top = (HWND)GetPropW(h, L"WXR.CaptionHost");
                    top = top ? top : h;
                }
                if (top == h) {
                    sh_quiet_show(h);
                    ShowWindow(h, sc ? sc : SW_SHOW);
                } else if (sc == SW_SHOWMAXIMIZED || sc == SW_SHOWMINNOACTIVE) {
                    ShowWindow(top, sc);
                }
                if (g_wxr_on) {
                    wxr_splash_resize(h);
                }
                if (sc != SW_SHOWMINNOACTIVE) {
                    SetForegroundWindow(top);
                }
                if (early) {
                    sh_early_handover(top);
                }
            }
            notify_dcomp_window(h);
        }
    }
    probe_get_for_current_thread("after PrivateCreateCoreWindow");
    {
        struct NavHost {
            const void **vt;
        } *host = NULL;
        IUnknown *client = NULL;
        hr = wxr_QueryInterface(*window, &SH_IID_ICoreWindowNavigation, (void **)&host);
        if (FAILED(hr)) {
            slog("[shell] CoreWindow has no navigation client property: 0x%08lX", (unsigned long)hr);
            return hr;
        }
        if (SUCCEEDED(hr = make_nav_client(&client))) {
            hr = ((HRESULT(WINAPI *)(void *, IUnknown *))host->vt[7])(host, client);
            slog("[shell] put_NavigationClient -> 0x%08lX", (unsigned long)hr);
            probe_get_for_current_thread("after put_NavigationClient");
            client->lpVtbl->Release(client);
        }
        wxr_Release(host);
    }
    attach_window_client_adapter((IUnknown *)*window, g_hosted_wnd ? g_hosted_wnd : g_lastwnd_created);
    return hr;
}
static const void *const wvt_factory[] = {
        wfa_qi, wfa_ar, wfa_rl, la_iids, wfa_class, la_trust, wfa_create_core_window, wfa_reuse};
static HRESULT WINAPI wfc_qi(void *i, REFIID iid, void **o)
{
    return wf_qi(wf_of_configure(i), iid, o);
}
static ULONG WINAPI wfc_ar(void *i)
{
    return wf_ar(wf_of_configure(i));
}
static ULONG WINAPI wfc_rl(void *i)
{
    return wf_rl(wf_of_configure(i));
}
static HRESULT WINAPI wfc_splash(void *i, DWORD flags, void **s)
{
    (void)i;
    (void)flags;
    if (s) {
        *s = NULL;
    }
    return S_OK;
}
static HRESULT WINAPI wfc_appwnd(void *i, HWND *h)
{
    (void)i;
    if (h) {
        *h = NULL;
    }
    return S_OK;
}
static HRESULT WINAPI wfc_hassplash(void *i, BOOL *h)
{
    (void)i;
    if (h) {
        *h = FALSE;
    }
    return S_OK;
}
static const void *const wvt_configure[] = {wfc_qi,     wfc_ar,     wfc_rl,        nv_ok, nv_ok,
                                            wfc_splash, wfc_appwnd, wfc_hassplash, nv_ok};
static HRESULT make_window_factory(const GUID *iid, void **o)
{
    WinFactory *w = (WinFactory *)calloc(1, sizeof *w);
    HRESULT hr;
    if (!w) {
        return E_OUTOFMEMORY;
    }
    w->vt_broker = wvt_broker;
    w->vt_factory = wvt_factory;
    w->vt_configure = wvt_configure;
    w->ref = 1;
    CoCreateFreeThreadedMarshaler((IUnknown *)&w->vt_broker, &w->ftm);
    hr = wf_qi(w, iid, o);
    wf_rl(w);
    return hr;
}

/* ---- Windows.UI.UIContext (Windows keeps it in dcomp.dll; here wxrsys serves it; shapes from wine-uwp's
   dcomp/device.c) ---- CoreWindow asks the private statics {97473389-..} slot 7 for a per-view identity token
   (IUIContext {f21e14c1-..}); callers compare it, and walk UIContext -> get_WindowContext -> IWindowHostPartner
   {84acbbfe-..} -> slot 7 -> slot 7 to reach the HWND. */
static const GUID SH_IID_IUIContextStatics = {
        0x97473389, 0x5B37, 0x5C96, {0x9C, 0x2B, 0x0F, 0xD2, 0x9D, 0x43, 0xA6, 0xC1}};
static const GUID SH_IID_IUIContext = {0xF21E14C1, 0xE669, 0x52AF, {0x99, 0xCD, 0x17, 0x1E, 0xEE, 0x8E, 0x94, 0x0D}};
static const GUID SH_IID_IWindowHostPartner = {
        0x84ACBBFE, 0x649C, 0x5AC7, {0x81, 0x30, 0x7B, 0x6B, 0x76, 0xDB, 0x46, 0x3C}};
static const GUID SH_IID_ICoreWindowInterop = {
        0x45D64A29, 0xA63E, 0x4CB6, {0xB4, 0x98, 0x57, 0x81, 0xD2, 0x98, 0xCB, 0x4F}};
/* window host hop; also reused as WindowContext / UIContext (different vtables) */
typedef struct {
    const void *vt;
    LONG ref;
    HWND hwnd;
    int last;
} WinHost;
static HRESULT WINAPI wh_qi(void *i, REFIID iid, void **o)
{
    WinHost *w = (WinHost *)i;
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IInspectable, 16) ||
        !memcmp(iid, &SH_IID_IAgileObject, 16) || !memcmp(iid, &SH_IID_IWindowHostPartner, 16)) {
        InterlockedIncrement(&w->ref);
        *o = i;
        return S_OK;
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI wh_ar(void *i)
{
    return InterlockedIncrement(&((WinHost *)i)->ref);
}
static ULONG WINAPI wh_rl(void *i)
{
    WinHost *w = (WinHost *)i;
    LONG r = InterlockedDecrement(&w->ref);
    if (!r) {
        free(w);
    }
    return r;
}
static HRESULT WINAPI wh_class(void *i, void **hs)
{
    (void)i;
    *hs = hs_new(L"Windows.UI.WindowContext");
    return *hs ? S_OK : E_FAIL;
}
static HRESULT make_winhost(const void *vt, HWND h, int last, void **o)
{
    WinHost *w = (WinHost *)calloc(1, sizeof *w);
    if (!w) {
        return E_OUTOFMEMORY;
    }
    w->vt = vt;
    w->ref = 1;
    w->hwnd = h;
    w->last = last;
    *o = w;
    return S_OK;
}
static HRESULT WINAPI whs_8(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    log_callers("[shell] window host slot 8 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_9(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 9 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_10(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 10 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_11(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 11 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_12(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 12 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_13(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 13 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_14(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 14 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_15(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 15 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_16(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 16 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_17(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 17 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_18(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 18 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_19(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 19 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_20(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 20 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_21(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 21 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_22(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 22 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_23(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 23 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_24(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 24 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_25(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 25 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_26(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 26 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_27(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 27 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_28(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 28 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_29(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 29 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_30(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 30 -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI whs_31(void *i, void *a, void *b)
{
    (void)i;
    (void)a;
    (void)b;
    slog("[shell] window host slot 31 -> E_NOTIMPL");
    return E_NOTIMPL;
}
/* slot 17 (MrmCoreR): float "resolution scale" (1.0 = 100%) of the view; it multiplies it by 100 */
static HRESULT WINAPI wh_scale(void *i, float *o)
{
    HDC dc;
    int dpi = 96;
    (void)i;
    if (!o) {
        return E_POINTER;
    }
    dc = GetDC(NULL);
    if (dc) {
        dpi = GetDeviceCaps(dc, LOGPIXELSX);
        ReleaseDC(NULL, dc);
    }
    *o = dpi / 96.0f;
    return S_OK;
}
static const void *const whs_tab[24] = {whs_8,  whs_9,  whs_10, whs_11, whs_12, whs_13, whs_14, whs_15,
                                        whs_16, whs_17, whs_18, whs_19, whs_20, whs_21, whs_22, whs_23,
                                        whs_24, whs_25, whs_26, whs_27, whs_28, whs_29, whs_30, whs_31};
static const void *wh_vt[32];
static HRESULT WINAPI wh_slot6(void *i, void **o)
{
    WinHost *w = (WinHost *)i;
    if (!o) {
        return E_POINTER;
    }
    return make_winhost(wh_vt, w->hwnd, 0, o);
}
static HRESULT WINAPI wh_slot7(void *i, void **o)
{
    WinHost *w = (WinHost *)i;
    if (!o) {
        return E_POINTER;
    }
    if (w->last) {
        *o = (void *)w->hwnd;
        return w->hwnd ? S_OK : E_FAIL;
    }
    return make_winhost(wh_vt, w->hwnd, 1, o);
}
static const void *wh_vt_init(void)
{
    static int d;
    static const void **v = (const void **)wh_vt;
    int k;
    if (!d) {
        d = 1;
        v[0] = wh_qi;
        v[1] = wh_ar;
        v[2] = wh_rl;
        v[3] = la_iids;
        v[4] = wh_class;
        v[5] = la_trust;
        v[6] = wh_slot6;
        v[7] = wh_slot7;
        for (k = 8; k < 32; k++) {
            v[k] = whs_tab[k - 8];
        }
        v[17] = wh_scale;
    }
    return v;
}
/* WindowContext object: QI(IWindowHostPartner) -> first hop */
static const void *wc_vt[6];
static HRESULT WINAPI wc_qi(void *i, REFIID iid, void **o)
{
    WinHost *w = (WinHost *)i;
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IInspectable, 16) ||
        !memcmp(iid, &SH_IID_IAgileObject, 16)) {
        InterlockedIncrement(&w->ref);
        *o = i;
        return S_OK;
    }
    if (!memcmp(iid, &SH_IID_IWindowHostPartner, 16)) {
        wh_vt_init();
        return make_winhost(wh_vt, w->hwnd ? w->hwnd : GetActiveWindow(), 0, o);
    }
    *o = NULL;
    return E_NOINTERFACE;
}
/* UIContext object */
static const void *uc_vt[8];
static HRESULT WINAPI uc_qi(void *i, REFIID iid, void **o)
{
    WinHost *w = (WinHost *)i;
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IInspectable, 16) ||
        !memcmp(iid, &SH_IID_IAgileObject, 16) || !memcmp(iid, &SH_IID_IUIContext, 16)) {
        InterlockedIncrement(&w->ref);
        *o = i;
        return S_OK;
    }
    {
        char g[48];
        guid_str(iid, g);
        slog("[shell] UIContext: no interface %s", g);
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI uc_class(void *i, void **hs)
{
    (void)i;
    *hs = hs_new(L"Windows.UI.UIContext");
    return *hs ? S_OK : E_FAIL;
}
static HRESULT WINAPI uc_slot6(void *i, void **o)
{
    (void)i;
    if (o) {
        *o = NULL;
    }
    slog("[shell] UIContext slot 6 (get_UIContentRoot) -> E_NOTIMPL");
    return E_NOTIMPL;
}
static HRESULT WINAPI uc_get_window_context(void *i, void **o)
{
    WinHost *w = (WinHost *)i;
    if (!o) {
        return E_POINTER;
    }
    return make_winhost(wc_vt, w->hwnd, 0, o);
}
static void uc_vt_init(void)
{
    static int d;
    const void **c = (const void **)wc_vt, **u = (const void **)uc_vt;
    if (d) {
        return;
    }
    d = 1;
    c[0] = wc_qi;
    c[1] = wh_ar;
    c[2] = wh_rl;
    c[3] = la_iids;
    c[4] = wh_class;
    c[5] = la_trust;
    u[0] = uc_qi;
    u[1] = wh_ar;
    u[2] = wh_rl;
    u[3] = la_iids;
    u[4] = uc_class;
    u[5] = la_trust;
    u[6] = uc_slot6;
    u[7] = uc_get_window_context;
}
/* ICoreWindowInterop (corewindow.h): 3 get_WindowHandle */
WXR_INLINE HRESULT corewindow_interop_get_WindowHandle(void *interop, HWND *hwnd)
{
    return WXR_SLOT(interop, 3, HRESULT(WINAPI *)(void *, HWND *))(interop, hwnd);
}
static HWND hwnd_from_view(void *view)
{
    HWND h = NULL;
    void **interop = NULL;
    /* ICoreWindowInterop is IUnknown-based: get_WindowHandle is slot 3 (slot 6 hit another CoreWindow entry and
       corrupted WindowServer state) */
    if (view && SUCCEEDED(wxr_QueryInterface(view, &SH_IID_ICoreWindowInterop, (void **)&interop))) {
        if (FAILED(corewindow_interop_get_WindowHandle(interop, &h))) {
            h = NULL;
        }
        wxr_Release(interop);
    }
    return h;
}
static HRESULT WINAPI ucs_create_for_view(void *i, void *view, UINT32 flags, void **o)
{
    HWND h;
    (void)i;
    (void)flags;
    if (!o) {
        return E_POINTER;
    }
    uc_vt_init();
    h = hwnd_from_view(view);
    if (!h) {
        h = g_lastwnd_created;
    }
    slog("[shell] UIContext::CreateForView(view=%p) hwnd=%p", view, (void *)h);
    return make_winhost(uc_vt, h, 0, o);
}
/* the factory: IActivationFactory + private statics, singleton */
static const void *ucf_obj[2];
static HRESULT WINAPI ucf_qi(void *i, REFIID iid, void **o)
{
    (void)i;
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IInspectable, 16) ||
        !memcmp(iid, &SH_IID_IAgileObject, 16) || !memcmp(iid, &SH_IID_IActivationFactory_, 16)) {
        *o = &ucf_obj[0];
        return S_OK;
    }
    if (!memcmp(iid, &SH_IID_IUIContextStatics, 16)) {
        *o = &ucf_obj[1];
        return S_OK;
    }
    {
        char g[48];
        guid_str(iid, g);
        slog("[shell] UIContext factory: no interface %s", g);
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI ucf_ar(void *i)
{
    (void)i;
    return 2;
}
static ULONG WINAPI ucf_rl(void *i)
{
    (void)i;
    return 1;
}
static HRESULT WINAPI ucf_activate(void *i, void **o)
{
    (void)i;
    if (o) {
        *o = NULL;
    }
    log_callers("UIContext ActivateInstance");
    return E_NOTIMPL;
}
static const void *const ucf_vt_act[7] = {ucf_qi, ucf_ar, ucf_rl, la_iids, uc_class, la_trust, ucf_activate};
static const void *const ucf_vt_st[8] = {ucf_qi,   ucf_ar,   ucf_rl,     la_iids,
                                         uc_class, la_trust, nv_notimpl, ucs_create_for_view};
static void *shell_builtin_factory(const WCHAR *cls)
{
    if (lstrcmpiW(cls, L"Windows.UI.UIContext")) {
        return NULL;
    }
    ucf_obj[0] = ucf_vt_act;
    ucf_obj[1] = ucf_vt_st;
    return &ucf_obj[0];
}
/* ---------------- the shell's view broker hub {228826AF-02E1-4226-A9E0-99A855E455A6} ----------------
   twinapi.appcore's GetBrokerInterface creates it (interface {9767060C-9476-42E2-8F7B-2F10FD13765C}) and asks slot
   12 (service GUID, riid, out) for the broker an ApplicationView property needs; the result is cached in the view.
   Win7 has no such class: every ApplicationView.IsFullScreenMode then failed through WIL's failure logging, with
   nothing cached. Minesweeper reads it every frame on Unity's main thread: input lag and slow screen changes. Here
   the hub hands out a full-screen broker ({796BE4B3-0FB1-415D-9984-0BC8B72E5FA2}) whose slot 3 IsFullScreenMode
   (view id, BOOL *) says "not full screen", true for a WXR window; its other slots and other brokers fail as before. */
static const GUID SH_CLSID_ViewBrokerHub = {
        0x228826AF, 0x02E1, 0x4226, {0xA9, 0xE0, 0x99, 0xA8, 0x55, 0xE4, 0x55, 0xA6}};
static const GUID SH_IID_IViewBrokerHub = {
        0x9767060C, 0x9476, 0x42E2, {0x8F, 0x7B, 0x2F, 0x10, 0xFD, 0x13, 0x76, 0x5C}};
static const GUID SH_IID_IFullScreenBroker = {
        0x796BE4B3, 0x0FB1, 0x415D, {0x99, 0x84, 0x0B, 0xC8, 0xB7, 0x2E, 0x5F, 0xA2}};
/* both stand-ins are stateless singletons */
static const void *const *g_vbh_obj, *const *g_fsb_obj;
static HRESULT WINAPI vb_notimpl(void *i)
{
    (void)i;
    return E_NOTIMPL;
}
static ULONG WINAPI vb_ref(void *i)
{
    (void)i;
    return 1;
}
static HRESULT WINAPI fsb_qi(void *i, REFIID iid, void **o)
{
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IFullScreenBroker, 16) ||
        !memcmp(iid, &SH_IID_IAgileObject, 16)) {
        *o = i;
        return S_OK;
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI fsb_is_full_screen(void *i, ULONG_PTR view, BOOL *full)
{
    (void)i;
    (void)view;
    if (!full) {
        return E_POINTER;
    }
    *full = FALSE;
    return S_OK;
}
static const void *const fsb_vt[] = {fsb_qi,     vb_ref,     vb_ref,     fsb_is_full_screen, vb_notimpl, vb_notimpl,
                                     vb_notimpl, vb_notimpl, vb_notimpl, vb_notimpl,         vb_notimpl, vb_notimpl};
static HRESULT WINAPI vbh_qi(void *i, REFIID iid, void **o)
{
    if (!memcmp(iid, &SH_IID_IUnknown, 16) || !memcmp(iid, &SH_IID_IViewBrokerHub, 16) ||
        !memcmp(iid, &SH_IID_IAgileObject, 16)) {
        *o = i;
        return S_OK;
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI vbh_get_broker(void *i, const GUID *service, REFIID iid, void **o)
{
    (void)i;
    (void)service;
    if (!o) {
        return E_POINTER;
    }
    *o = NULL;
    if (!memcmp(iid, &SH_IID_IFullScreenBroker, 16)) {
        *o = (void *)&g_fsb_obj;
        return S_OK;
    }
    {
        static GUID seen[8];
        static LONG n;
        LONG k;
        for (k = 0; k < n && k < 8; k++) {
            if (!memcmp(&seen[k], iid, 16)) {
                break;
            }
        }
        if (k == n && n < 8) {
            char g[48];
            seen[n++] = *iid;
            guid_str(iid, g);
            slog("[shell] view broker %s: none on Win7", g);
        }
    }
    return E_NOINTERFACE;
}
/* slots 3-11 unknown; 12 GetBroker */
static const void *const vbh_vt[] = {vbh_qi,         vb_ref,     vb_ref,     vb_notimpl, vb_notimpl, vb_notimpl,
                                     vb_notimpl,     vb_notimpl, vb_notimpl, vb_notimpl, vb_notimpl, vb_notimpl,
                                     vbh_get_broker, vb_notimpl, vb_notimpl, vb_notimpl, vb_notimpl, vb_notimpl};
static const void *const *g_vbh_obj = vbh_vt, *const *g_fsb_obj = fsb_vt;
/* called from com_inproc(): built-in shell classes */
static HRESULT shell_create(const GUID *clsid, const GUID *iid, void **ppv)
{
    if (!memcmp(clsid, &SH_CLSID_ViewBrokerHub, 16)) {
        return vbh_qi((void *)&g_vbh_obj, iid, ppv);
    }
    if (!memcmp(clsid, &SH_CLSID_ActivatableApplicationRegistrar, 16)) {
        return reg_qi(&g_registrar, iid, ppv);
    }
    if (!memcmp(clsid, &SH_CLSID_CoreWindowBroker, 16)) {
        return make_window_factory(iid, ppv);
    }
    return REGDB_E_CLASSNOTREG;
}
