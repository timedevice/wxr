/* rt_appdatapaths.c - Windows.Storage.AppDataPaths getters (IAppDataPaths). Win10's implementation derives the paths from package
 * infrastructure this system does not have (0x80073D54, Media Player's startup threw); here they are the user's ordinary shell folders,
 * except LocalAppData / RoamingAppData in a packaged process (below). */
#include "rt_core.h"
#include <shlobj.h>

/* Win10 reads LocalAppData / RoamingAppData as known folders with KF_FLAG_FORCE_APP_DATA_REDIRECTION: in a packaged
   process they are the package's own state folders. Notepad 11 keeps its tabs and windows in <LocalAppData>\TabState
   and \WindowState - on Win11 ...\Packages\<family>\LocalState\TabState; with the plain shell folder it wrote them
   into the user's own AppData\Local. The package folders come from wxrsys's appmodel-state GetStateFolder (kind 1
   LocalState, 2 RoamingState), as ApplicationData's do. */
static int state_folder(int kind, WCHAR *p, DWORD cap)
{
    typedef HANDLE(WINAPI * O)(void);
    typedef BOOL(WINAPI * G)(HANDLE, int, WCHAR *, DWORD *);
    HMODULE m = GetModuleHandleW(L"wxrsys.dll");
    O o = m ? (O)GetProcAddress(m, "OpenState") : NULL;
    G g = m ? (G)GetProcAddress(m, "GetStateFolder") : NULL;
    HANDLE h;
    if (!o || !g || !(h = o())) {
        return 0; /* not a packaged process: the shell folder */
    }
    return g(h, kind, p, &cap) ? 1 : 0;
}
static HRESULT path_of(int csidl, const WCHAR *sub, void **out)
{
    WCHAR p[MAX_PATH + 32];
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (!((csidl == CSIDL_LOCAL_APPDATA && state_folder(1, p, MAX_PATH)) ||
          (csidl == CSIDL_APPDATA && state_folder(2, p, MAX_PATH)))) {
        if (FAILED(SHGetFolderPathW(NULL, csidl, NULL, 0, p))) {
            return E_FAIL;
        }
    }
    if (sub) {
        lstrcatW(p, sub);
    }
    *out = rt_hstring(p);
    return *out ? S_OK : E_OUTOFMEMORY;
}
HRESULT STDMETHODCALLTYPE S_IAppDataPaths_get_Cookies(void *This, void **o)
{
    (void)This;
    return path_of(CSIDL_COOKIES, NULL, o);
}
HRESULT STDMETHODCALLTYPE S_IAppDataPaths_get_Desktop(void *This, void **o)
{
    (void)This;
    return path_of(CSIDL_DESKTOPDIRECTORY, NULL, o);
}
HRESULT STDMETHODCALLTYPE S_IAppDataPaths_get_Documents(void *This, void **o)
{
    (void)This;
    return path_of(CSIDL_PERSONAL, NULL, o);
}
HRESULT STDMETHODCALLTYPE S_IAppDataPaths_get_Favorites(void *This, void **o)
{
    (void)This;
    return path_of(CSIDL_FAVORITES, NULL, o);
}
HRESULT STDMETHODCALLTYPE S_IAppDataPaths_get_History(void *This, void **o)
{
    (void)This;
    return path_of(CSIDL_HISTORY, NULL, o);
}
HRESULT STDMETHODCALLTYPE S_IAppDataPaths_get_InternetCache(void *This, void **o)
{
    (void)This;
    return path_of(CSIDL_INTERNET_CACHE, NULL, o);
}
HRESULT STDMETHODCALLTYPE S_IAppDataPaths_get_LocalAppData(void *This, void **o)
{
    (void)This;
    return path_of(CSIDL_LOCAL_APPDATA, NULL, o);
}
HRESULT STDMETHODCALLTYPE S_IAppDataPaths_get_ProgramData(void *This, void **o)
{
    (void)This;
    return path_of(CSIDL_COMMON_APPDATA, NULL, o);
}
HRESULT STDMETHODCALLTYPE S_IAppDataPaths_get_RoamingAppData(void *This, void **o)
{
    (void)This;
    return path_of(CSIDL_APPDATA, NULL, o);
}
