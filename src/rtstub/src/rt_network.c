/* rt_network.c - the Internet connection profile (NetworkInformation.GetInternetConnectionProfile), from Windows 7's Network List
 * Manager. Win10's Windows.Networking.Connectivity.dll asks the Windows Connection Manager service, which Windows 7 lacks. The layer's
 * built-in NetworkInformation (wxrbuiltin.inc) calls WxrInternetProfile. The profile says that the Internet is reachable and that the
 * connection is not metered; the adapter is reported as Ethernet whatever it is. NetworkStatusChanged is never raised. */
#include "rt_core.h"
#include <netlistmgr.h>

static const GUID CLSID_nlm = {0xDCB00C01, 0x570F, 0x4A9B, {0x8D, 0x69, 0x19, 0x9F, 0xDB, 0xA5, 0x72, 0x3B}},
                  IID_nlm = {0xDCB00000, 0x570F, 0x4A9B, {0x8D, 0x69, 0x19, 0x9F, 0xDB, 0xA5, 0x72, 0x3B}};
/* asked at most every 5 s: the list manager is a service, and apps ask from their UI thread */
static BOOL online(void)
{
    static volatile LONG last, state = -1;
    LONG now = (LONG)GetTickCount();
    INetworkListManager *nlm = NULL;
    NLM_CONNECTIVITY c = 0;
    HRESULT hr;
    if (state >= 0 && now - last < 5000) {
        return state;
    }
    hr = CoCreateInstance(&CLSID_nlm, NULL, CLSCTX_ALL, &IID_nlm, (void **)&nlm);
    if (SUCCEEDED(hr)) {
        hr = nlm->lpVtbl->GetConnectivity(nlm, &c);
        nlm->lpVtbl->Release(nlm);
    }
    last = now;
    {
        LONG s = SUCCEEDED(hr) && (c & (NLM_CONNECTIVITY_IPV4_INTERNET | NLM_CONNECTIVITY_IPV6_INTERNET)) != 0;
        if (InterlockedExchange(&state, s) != s) {
            rt_log("network: connectivity 0x%X (0x%08lX) -> %s", (unsigned)c, (unsigned long)hr, s ? "Internet" : "no Internet");
        }
        return s;
    }
}
/* no Internet: S_OK and no profile, as on Windows 10 */
__declspec(dllexport) HRESULT WINAPI WxrInternetProfile(void **out)
{
    int cls = rt_class_index(L"Windows.Networking.Connectivity.ConnectionProfile");
    *out = NULL;
    if (cls >= 0 && online() && !(*out = rt_new_object(cls, NULL))) {
        return E_OUTOFMEMORY;
    }
    return S_OK;
}
/* NetworkConnectivityLevel: None 0, InternetAccess 3 */
HRESULT STDMETHODCALLTYPE S_IConnectionProfile_GetNetworkConnectivityLevel(void *This, int *out)
{
    if (!out) {
        return E_POINTER;
    }
    *out = online() ? 3 : 0;
    return S_OK;
}
/* its parts: inert objects (the generated getters of a hidden class answer NULL, which apps do not check) */
static HRESULT part(const WCHAR *name, void **out)
{
    int cls = rt_class_index(name);
    if (!out) {
        return E_POINTER;
    }
    *out = cls >= 0 ? rt_new_object(cls, NULL) : NULL;
    return *out ? S_OK : E_OUTOFMEMORY;
}
HRESULT STDMETHODCALLTYPE S_IConnectionProfile_GetConnectionCost(void *This, void **out)
{
    return part(L"Windows.Networking.Connectivity.ConnectionCost", out);
}
HRESULT STDMETHODCALLTYPE S_IConnectionProfile_GetDataPlanStatus(void *This, void **out)
{
    return part(L"Windows.Networking.Connectivity.DataPlanStatus", out);
}
HRESULT STDMETHODCALLTYPE S_IConnectionProfile_get_NetworkAdapter(void *This, void **out)
{
    return part(L"Windows.Networking.Connectivity.NetworkAdapter", out);
}
HRESULT STDMETHODCALLTYPE S_IConnectionProfile_get_NetworkSecuritySettings(void *This, void **out)
{
    return part(L"Windows.Networking.Connectivity.NetworkSecuritySettings", out);
}
HRESULT STDMETHODCALLTYPE S_INetworkAdapter_get_NetworkItem(void *This, void **out)
{
    return part(L"Windows.Networking.Connectivity.NetworkItem", out);
}
/* NetworkCostType.Unrestricted */
HRESULT STDMETHODCALLTYPE S_IConnectionCost_get_NetworkCostType(void *This, int *out)
{
    if (!out) {
        return E_POINTER;
    }
    *out = 1;
    return S_OK;
}
/* IF_TYPE_ETHERNET_CSMACD */
HRESULT STDMETHODCALLTYPE S_INetworkAdapter_get_IanaInterfaceType(void *This, UINT32 *out)
{
    if (!out) {
        return E_POINTER;
    }
    *out = 6;
    return S_OK;
}
