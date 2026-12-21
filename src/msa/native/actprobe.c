/* actprobe.c - ask the real Win10 combase to activate a WinRT runtimeclass by name, print the HRESULT.
 *
 * A diagnostic for the ISO-hosted login helper: the real OnlineId reaches RoActivateInstance / RoGetActivationFactory
 * for internal classes (Windows.System.Internal.UserManager, ...SystemAuthenticatorInternal) that Windows registers in
 * HKLM\SOFTWARE\Microsoft\WindowsRuntime\ActivatableClassId. Win7 has no such registry, so this tells us exactly which
 * HRESULT combase returns (REGDB_E_CLASSNOTREG 0x80040154 = no registration; E_NOINTERFACE 0x80004002 = activated but a
 * needed interface is missing). Run inside deps\msadev (real combase + apiset shims beside it).
 *
 *   actprobe <RuntimeClass.Name> [factory]      factory = RoGetActivationFactory(IActivationFactory) instead of RoActivateInstance
 */
#include <windows.h>
#include <stdio.h>

typedef void *HSTRING;
typedef HRESULT(WINAPI *PFN_ROINIT)(int);
typedef HRESULT(WINAPI *PFN_WCS)(const WCHAR *, UINT32, HSTRING *);
typedef HRESULT(WINAPI *PFN_RAI)(HSTRING, void **);
typedef HRESULT(WINAPI *PFN_RGAF)(HSTRING, const GUID *, void **);

static const GUID IID_IActivationFactory = {0x00000035, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};

#define WXR_VC1(o, i, a) (((HRESULT(STDMETHODCALLTYPE *)(void *, void *))(*(void ***)(o))[i])((o), (a)))

int main(int argc, char **argv)
{
    char dir[MAX_PATH], *b;
    WCHAR cls[400];
    HMODULE cb;
    PFN_ROINIT RoInitialize;
    PFN_WCS WindowsCreateString;
    PFN_RAI RoActivateInstance;
    PFN_RGAF RoGetActivationFactory;
    HSTRING h = NULL;
    void *obj = (void *)(ULONG_PTR)0xDEAD;
    HRESULT hr;
    int factory = (argc > 2);
    typedef const WCHAR *(WINAPI * PFN_RAW)(HSTRING, UINT32 *);
    PFN_RAW WindowsGetStringRawBuffer;

    if (argc < 2) {
        printf("usage: actprobe <RuntimeClass.Name> [factory]\n");
        return 2;
    }
    GetModuleFileNameA(NULL, dir, MAX_PATH);
    if ((b = strrchr(dir, '\\')))
        *b = 0;
    SetDllDirectoryA(dir);
    SetCurrentDirectoryA(dir);
    MultiByteToWideChar(CP_UTF8, 0, argv[1], -1, cls, 400);

    {
        char cbfull[MAX_PATH];
        _snprintf(cbfull, MAX_PATH, "%s\\combase.dll", dir);
        cb = LoadLibraryA(cbfull); /* full path: try to bypass VxKex's combase->kxcom name redirection */
    }
    if (!cb) {
        printf("combase load FAILED err=%lu\n", GetLastError());
        return 1;
    }
    {
        char cbpath[MAX_PATH] = "";
        GetModuleFileNameA(cb, cbpath, MAX_PATH);
        printf("loaded combase.dll from: %s\n", cbpath);
    }
    RoInitialize = (PFN_ROINIT)GetProcAddress(cb, "RoInitialize");
    WindowsCreateString = (PFN_WCS)GetProcAddress(cb, "WindowsCreateString");
    RoActivateInstance = (PFN_RAI)GetProcAddress(cb, "RoActivateInstance");
    RoGetActivationFactory = (PFN_RGAF)GetProcAddress(cb, "RoGetActivationFactory");
    RoInitialize(1);
    WindowsCreateString(cls, (UINT32)lstrlenW(cls), &h);

    WindowsGetStringRawBuffer = (PFN_RAW)GetProcAddress(cb, "WindowsGetStringRawBuffer");

    if (factory) {
        hr = RoGetActivationFactory(h, &IID_IActivationFactory, &obj);
        printf("RoGetActivationFactory(%ls) -> 0x%08lX  obj=%p\n", cls, hr, obj);
    } else {
        hr = RoActivateInstance(h, &obj);
        printf("RoActivateInstance(%ls) -> 0x%08lX  obj=%p\n", cls, hr, obj);
    }
    if (hr != S_OK || obj == (void *)(ULONG_PTR)0xDEAD) {
        printf("  (no object: hr nonzero or out-param untouched)\n");
        return 0;
    }
    {
        HMODULE m = NULL;
        char mn[MAX_PATH] = "";
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCSTR)obj, &m))
            GetModuleFileNameA(m, mn, MAX_PATH);
        printf("  obj lives in module: %s\n", mn[0] ? mn : "(heap / no module)");
    }
    /* IInspectable::GetRuntimeClassName is vtable slot 5 -> proves what really came back */
    {
        HSTRING name = NULL;
        HRESULT h2 = WXR_VC1(obj, 5, &name);
        const WCHAR *s = (name && WindowsGetStringRawBuffer) ? WindowsGetStringRawBuffer(name, NULL) : L"";
        printf("  GetRuntimeClassName -> 0x%08lX  '%ls'\n", h2, s ? s : L"");
    }
    return 0;
}
