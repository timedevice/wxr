/* WinUI 2's XAML Window.SystemBackdrop bridge. Only installed on the exact
   Windows.UI.Xaml.Window factory, and only in the opt-in Win7 WXR runtime. */
typedef HRESULT (WINAPI *MicaQI)(void *, REFIID, void **);
typedef HRESULT (WINAPI *MicaCurrent)(void *, void **);
typedef HRESULT (WINAPI *MicaBackdrop)(HWND, BOOL, void **);
static const GUID mica_window_statics={0x93328409,0x4ea1,0x4afa,{0x83,0xdc,0x0c,0x4e,0x73,0xe8,0x8b,0xb1}};
static const GUID mica_window_iid={0x3276167d,0xc9f6,0x462d,{0x9d,0xe2,0xae,0x4c,0x1f,0xd8,0xc2,0xe5}};
static const GUID mica_system_backdrop={0x397dafe4,0xb6c2,0x5bb9,{0x95,0x1d,0xf5,0x70,0x7d,0xe8,0xb7,0xbc}};
static const GUID mica_weak_source={0x00000038,0x0000,0x0000,{0xc0,0,0,0,0,0,0,0x46}};
static const GUID mica_weak_ref={0x00000037,0x0000,0x0000,{0xc0,0,0,0,0,0,0,0x46}};
static SRWLOCK mica_patch_lock=SRWLOCK_INIT;
static void **mica_factory_table, **mica_window_table;
static MicaQI mica_real_qi;
static MicaCurrent mica_real_current;
static MicaBackdrop mica_dcomp_backdrop;
typedef struct MicaView_ { const void *vt; LONG refs; IUnknown *owner; HWND hwnd; } MicaView_;
typedef struct MicaWeak_ { const void *vt; LONG refs; IUnknown *weak; HWND hwnd; } MicaWeak_;
static HRESULT WINAPI mica_win_qi(void *owner, REFIID iid, void **out);
static HRESULT mica_make_view(IUnknown *owner, HWND hwnd, BOOL weak, void **out);
static ULONG WINAPI mica_view_add(MicaView_ *v) { return InterlockedIncrement(&v->refs); }
static ULONG WINAPI mica_view_release(MicaView_ *v) {
  ULONG n=InterlockedDecrement(&v->refs);
  if(!n){v->owner->lpVtbl->Release(v->owner); HeapFree(GetProcessHeap(),0,v);}
  return n;
}
static HRESULT WINAPI mica_view_qi(MicaView_ *v, REFIID iid, void **out) {
  if(!out) return E_POINTER;
  if(IsEqualGUID(iid,&mica_system_backdrop) || IsEqualGUID(iid,&mica_weak_source))
    return mica_make_view(v->owner,v->hwnd,IsEqualGUID(iid,&mica_weak_source),out);
  return v->owner->lpVtbl->QueryInterface(v->owner,iid,out);
}
static HRESULT WINAPI mica_view_iids(MicaView_ *v, ULONG *n, GUID **ids) {
  GUID *p; if(!n||!ids) return E_POINTER;
  *n=0; *ids=NULL; p=CoTaskMemAlloc(sizeof *p);
  if(!p) return E_OUTOFMEMORY; *p=mica_system_backdrop; *n=1; *ids=p; return S_OK;
}
static HRESULT WINAPI mica_view_name(MicaView_ *v, void **name) {
  typedef HRESULT(WINAPI *Fn)(void *, void **);
  return ((Fn)(*(void ***)v->owner)[4])(v->owner,name);
}
static HRESULT WINAPI mica_view_trust(MicaView_ *v, int *trust) {
  typedef HRESULT(WINAPI *Fn)(void *, int *);
  return ((Fn)(*(void ***)v->owner)[5])(v->owner,trust);
}
static HRESULT WINAPI mica_view_get(MicaView_ *v, void **out) {
  if(!out) return E_POINTER; *out=NULL; return mica_dcomp_backdrop(v->hwnd,FALSE,out);
}
static HRESULT WINAPI mica_view_put(MicaView_ *v, void *brush) { return mica_dcomp_backdrop(v->hwnd,TRUE,&brush); }
static ULONG WINAPI mica_weak_add(MicaWeak_ *v) {return InterlockedIncrement(&v->refs);}
static ULONG WINAPI mica_weak_release(MicaWeak_ *v) {
  ULONG n=InterlockedDecrement(&v->refs);
  if(!n){v->weak->lpVtbl->Release(v->weak); HeapFree(GetProcessHeap(),0,v);}
  return n;
}
static HRESULT WINAPI mica_weak_qi(MicaWeak_ *v, REFIID iid, void **out) {
  if(!out) return E_POINTER; *out=NULL;
  if(!IsEqualGUID(iid,&IID_IUnknown) && !IsEqualGUID(iid,&mica_weak_ref)) return E_NOINTERFACE;
  *out=v; mica_weak_add(v); return S_OK;
}
static HRESULT WINAPI mica_weak_resolve(MicaWeak_ *v, REFIID iid, void **out) {
  typedef HRESULT(WINAPI *Fn)(void *,REFIID,void **);
  Fn resolve=(Fn)(*(void ***)v->weak)[3]; IUnknown *win=NULL; HRESULT hr;
  if(!out) return E_POINTER; *out=NULL;
  if(!IsEqualGUID(iid,&mica_system_backdrop)) return resolve(v->weak,iid,out);
  hr=resolve(v->weak,&mica_window_iid,(void **)&win);
  if(SUCCEEDED(hr)&&win){hr=mica_make_view(win,v->hwnd,FALSE,out); win->lpVtbl->Release(win);}
  return hr;
}
static const void *const mica_weak_vt[]={mica_weak_qi,mica_weak_add,mica_weak_release,mica_weak_resolve};
static HRESULT WINAPI mica_view_getweak(MicaView_ *v, void **out) {
  typedef HRESULT(WINAPI *Fn)(void *,void **);
  IUnknown *source=NULL,*weak=NULL; MicaWeak_ *w; HRESULT hr;
  if(!out) return E_POINTER; *out=NULL;
  hr=v->owner->lpVtbl->QueryInterface(v->owner,&mica_weak_source,(void **)&source);
  if(FAILED(hr)) return hr;
  hr=((Fn)(*(void ***)source)[3])(source,(void **)&weak); source->lpVtbl->Release(source);
  if(FAILED(hr)||!weak) return FAILED(hr)?hr:E_NOINTERFACE;
  w=HeapAlloc(GetProcessHeap(),0,sizeof *w);
  if(!w){weak->lpVtbl->Release(weak); return E_OUTOFMEMORY;}
  w->vt=mica_weak_vt; w->refs=1; w->weak=weak; w->hwnd=v->hwnd; *out=w; return S_OK;
}
static const void *const mica_backdrop_vt[]={mica_view_qi,mica_view_add,mica_view_release,mica_view_iids,mica_view_name,mica_view_trust,mica_view_get,mica_view_put};
static const void *const mica_weak_source_vt[]={mica_view_qi,mica_view_add,mica_view_release,mica_view_getweak};
static HRESULT mica_make_view(IUnknown *owner, HWND hwnd, BOOL weak, void **out) {
  MicaView_ *v=HeapAlloc(GetProcessHeap(),0,sizeof *v);
  if(!v){*out=NULL; return E_OUTOFMEMORY;}
  v->vt=weak?mica_weak_source_vt:mica_backdrop_vt; v->refs=1; v->hwnd=hwnd; v->owner=owner;
  owner->lpVtbl->AddRef(owner); *out=v; return S_OK;
}
static HRESULT WINAPI mica_win_qi(void *owner, REFIID iid, void **out) {
  HRESULT hr=mica_real_qi(owner,iid,out); if(IsEqualGUID(iid,&mica_system_backdrop)) slog("[mica] Window backdrop QI native=0x%08lX",hr);
  if(hr==E_NOINTERFACE && out && IsEqualGUID(iid,&mica_system_backdrop) && g_corewnd &&
      GetWindowThreadProcessId(g_corewnd,NULL)==GetCurrentThreadId() && mica_dcomp_backdrop) {
    void *prior=NULL;
    HRESULT available=mica_dcomp_backdrop(g_corewnd,FALSE,&prior); slog("[mica] CoreWindow %p backdrop target=0x%08lX",(void *)g_corewnd,available); if(SUCCEEDED(available)) {
      if(prior) ((IUnknown *)prior)->lpVtbl->Release((IUnknown *)prior);
      return mica_make_view(owner,g_corewnd,FALSE,out);
    }
  }
  return hr;
}
static BOOL mica_write_slot(void **slot, void *fn) {
  DWORD protection, ignored;
  if(!VirtualProtect(slot,sizeof *slot,PAGE_READWRITE,&protection)) return FALSE;
  InterlockedExchangePointer(slot,fn);
  VirtualProtect(slot,sizeof *slot,protection,&ignored);
  return TRUE;
}
static HRESULT WINAPI mica_window_current(void *factory, void **out) {
  HRESULT hr=mica_real_current(factory,out);
  if(SUCCEEDED(hr)&&out&&*out&&g_corewnd) {
    void **vt=*(void ***)*out;
    AcquireSRWLockExclusive(&mica_patch_lock);
    if(!mica_window_table) {
      mica_real_qi=(MicaQI)vt[0];
      if(mica_write_slot(vt,(void *)mica_win_qi)) {mica_window_table=vt; slog("[mica] Window.Current bridge ready");}
    }
    ReleaseSRWLockExclusive(&mica_patch_lock);
  }
  return hr;
}
static void mica_xaml_factory(IUnknown *factory) {
  HMODULE d=NULL, mods[256]; DWORD bytes=0, i; BOOL(WINAPI *enabled)(void)=NULL; void **vt;
  typedef BOOL(WINAPI *Enum)(HANDLE,HMODULE *,DWORD,DWORD *);
  Enum en=(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"K32EnumProcessModules");
  IUnknown *statics=NULL; if(!factory || !g_corewnd) return;
  if(en && en(GetCurrentProcess(),mods,sizeof mods,&bytes)) {
    for(i=0;i<bytes/sizeof(mods[0]) && i<ARRAYSIZE(mods);i++) {
      enabled=(void *)GetProcAddress(mods[i],"WxrDcomp_MicaEnabled");
      if(enabled){d=mods[i]; break;}
    }
  }
  if(!enabled || !enabled()) {
    static LONG once;
    if(!InterlockedExchange(&once,1)) slog("[mica] XAML Window bridge inactive: module=%p, configured=%d",d,enabled?enabled():0);
    return;
  }
  AcquireSRWLockExclusive(&mica_patch_lock);
  if(!mica_factory_table && (mica_dcomp_backdrop=(void *)GetProcAddress(d,"WxrDcomp_SystemBackdrop"))) {
    if(SUCCEEDED(factory->lpVtbl->QueryInterface(factory,&mica_window_statics,(void **)&statics)) && statics) { vt=*(void ***)statics;
    mica_real_current=(MicaCurrent)vt[6];
    if(mica_write_slot(&vt[6],(void *)mica_window_current)) { mica_factory_table=vt; slog("[mica] XAML Window factory bridge ready"); } statics->lpVtbl->Release(statics); }
  }
  ReleaseSRWLockExclusive(&mica_patch_lock);
}