/* wxr_com.h - calling COM methods by vtable slot, for code that has no usable header for an interface.

   A COM object is a pointer to a struct whose first member points at the object's vtable: an array of function
   pointers in the order the interface declares its methods. Every interface starts with IUnknown's three methods
   (0 QueryInterface, 1 AddRef, 2 Release); a WinRT interface adds IInspectable's three (3 GetIids,
   4 GetRuntimeClassName, 5 GetTrustLevel); the interface's own methods follow. A method call passes the object
   itself as the first argument:  obj->vtbl[k](obj, args...).

   C++ and the C headers with COBJMACROS (IFoo_Method(obj, ...)) hide this. WXR often cannot use them: many
   interfaces it talks to are Win10-only or private (no header describes them), and the loader layer exports its own
   versions of APIs such as D3D11CreateDevice whose prototypes clash with the SDK headers. There a call names its slot:

       WXR_SLOT(obj, k, HRESULT(WINAPI *)(void *, UINT))(obj, value)

   Write each such slot once, in a small named wrapper next to the others of its interface:

       // ID3D11Device (d3d11.h): 5 CreateTexture2D
       WXR_INLINE HRESULT d3d_dev_CreateTexture2D(void *dev, const void *desc, const void *init, void **tex)
       {
           return WXR_SLOT(dev, 5, HRESULT(WINAPI *)(void *, const void *, const void *, void **))(dev, desc, init, tex);
       }

   so call sites read as method calls. The wrappers are always inlined: they cost nothing at run time. */
#ifndef WXR_COM_H
#define WXR_COM_H
#include <windows.h>

#define WXR_INLINE static inline __attribute__((always_inline))

/* The vtable of obj, for code that reads or patches slots (hooks) rather than calling them. */
#define WXR_VTBL(obj) (*(void ***)(obj))

/* Function pointer type T in slot k of the vtable of obj. */
#define WXR_SLOT(obj, k, T) ((T)(*(void ***)(obj))[k])

/* IUnknown, on any interface pointer */
WXR_INLINE HRESULT wxr_QueryInterface(void *obj, REFIID iid, void **out)
{
    return WXR_SLOT(obj, 0, HRESULT(WINAPI *)(void *, REFIID, void **))(obj, iid, out);
}
WXR_INLINE ULONG wxr_AddRef(void *obj)
{
    return WXR_SLOT(obj, 1, ULONG(WINAPI *)(void *))(obj);
}
WXR_INLINE ULONG wxr_Release(void *obj)
{
    return WXR_SLOT(obj, 2, ULONG(WINAPI *)(void *))(obj);
}

/* IInspectable, on any WinRT interface pointer. name is an HSTRING * (void * so code without the WinRT headers can use
   it). */
WXR_INLINE HRESULT wxr_GetRuntimeClassName(void *obj, void *name)
{
    return WXR_SLOT(obj, 4, HRESULT(WINAPI *)(void *, void **))(obj, name);
}

/* ---- WinRT generic interfaces (windows.foundation.h, windows.foundation.collections.h). A parameterized interface
   such as IIterator<T> has the same slots for every T; only the type an out parameter points at changes, so those
   parameters are void *. ---- */

/* IIterable<T>: 6 First */
WXR_INLINE HRESULT winrt_iterable_First(void *iterable, void *iterator)
{
    return WXR_SLOT(iterable, 6, HRESULT(WINAPI *)(void *, void *))(iterable, iterator);
}
/* IIterator<T>: 6 get_Current, 7 get_HasCurrent, 8 MoveNext */
WXR_INLINE HRESULT winrt_iterator_get_Current(void *it, void *current)
{
    return WXR_SLOT(it, 6, HRESULT(WINAPI *)(void *, void *))(it, current);
}
WXR_INLINE HRESULT winrt_iterator_get_HasCurrent(void *it, BYTE *has)
{
    return WXR_SLOT(it, 7, HRESULT(WINAPI *)(void *, BYTE *))(it, has);
}
WXR_INLINE HRESULT winrt_iterator_MoveNext(void *it, BYTE *has)
{
    return WXR_SLOT(it, 8, HRESULT(WINAPI *)(void *, BYTE *))(it, has);
}
/* IVector<T> and IVectorView<T>: 6 GetAt, 7 get_Size */
WXR_INLINE HRESULT winrt_vector_GetAt(void *view, UINT32 index, void *item)
{
    return WXR_SLOT(view, 6, HRESULT(WINAPI *)(void *, UINT32, void *))(view, index, item);
}
WXR_INLINE HRESULT winrt_vector_get_Size(void *view, UINT32 *size)
{
    return WXR_SLOT(view, 7, HRESULT(WINAPI *)(void *, UINT32 *))(view, size);
}

/* IAsyncInfo: 7 get_Status (AsyncStatus: 0 Started, 1 Completed, 2 Canceled, 3 Error), 8 get_ErrorCode */
WXR_INLINE HRESULT winrt_asyncinfo_get_Status(void *info, int *status)
{
    return WXR_SLOT(info, 7, HRESULT(WINAPI *)(void *, int *))(info, status);
}
WXR_INLINE HRESULT winrt_asyncinfo_get_ErrorCode(void *info, HRESULT *error)
{
    return WXR_SLOT(info, 8, HRESULT(WINAPI *)(void *, HRESULT *))(info, error);
}
/* IAsyncOperation<T>: 8 GetResults */
WXR_INLINE HRESULT winrt_asyncop_GetResults(void *op, void *results)
{
    return WXR_SLOT(op, 8, HRESULT(WINAPI *)(void *, void *))(op, results);
}
/* AsyncOperationCompletedHandler<T> / AsyncActionCompletedHandler: 3 Invoke(asyncInfo, status) */
WXR_INLINE HRESULT winrt_completed_Invoke(void *handler, void *op, int status)
{
    return WXR_SLOT(handler, 3, HRESULT(WINAPI *)(void *, void *, int))(handler, op, status);
}
/* EventHandler<T> / TypedEventHandler<S, T> and other two-argument delegates: 3 Invoke(sender, args) */
WXR_INLINE HRESULT winrt_handler_Invoke(void *handler, void *sender, void *args)
{
    return WXR_SLOT(handler, 3, HRESULT(WINAPI *)(void *, void *, void *))(handler, sender, args);
}

/* ---- WinRT classes used by both the layer and wxrstub ---- */

/* IUriRuntimeClass (windows.foundation.h): 6 get_AbsoluteUri; uri is an HSTRING * */
WXR_INLINE HRESULT winrt_uri_get_AbsoluteUri(void *u, void *uri)
{
    return WXR_SLOT(u, 6, HRESULT(WINAPI *)(void *, void *))(u, uri);
}
/* IStorageItem (windows.storage.h): 12 get_Path (an HSTRING *), 13 get_Attributes (FileAttributes) */
WXR_INLINE HRESULT winrt_storageitem_get_Path(void *item, void *path)
{
    return WXR_SLOT(item, 12, HRESULT(WINAPI *)(void *, void *))(item, path);
}
WXR_INLINE HRESULT winrt_storageitem_get_Attributes(void *item, UINT32 *attributes)
{
    return WXR_SLOT(item, 13, HRESULT(WINAPI *)(void *, UINT32 *))(item, attributes);
}
/* IStorageFileStatics (windows.storage.h): 6 GetFileFromPathAsync(path HSTRING, IAsyncOperation<StorageFile> **) */
WXR_INLINE HRESULT winrt_storagefile_GetFileFromPathAsync(void *statics, void *path, void *op)
{
    return WXR_SLOT(statics, 6, HRESULT(WINAPI *)(void *, void *, void *))(statics, path, op);
}

/* ---- classic COM interfaces whose headers the loader layer cannot include ---- */

/* IPropertyStore (propsys.h): 3 GetCount, 4 GetAt, 5 GetValue, 6 SetValue, 7 Commit. Keys are PROPERTYKEY, values
   PROPVARIANT. */
WXR_INLINE HRESULT wxr_propstore_GetCount(void *ps, DWORD *n)
{
    return WXR_SLOT(ps, 3, HRESULT(WINAPI *)(void *, DWORD *))(ps, n);
}
WXR_INLINE HRESULT wxr_propstore_GetAt(void *ps, DWORD i, void *key)
{
    return WXR_SLOT(ps, 4, HRESULT(WINAPI *)(void *, DWORD, void *))(ps, i, key);
}
WXR_INLINE HRESULT wxr_propstore_GetValue(void *ps, const void *key, void *value)
{
    return WXR_SLOT(ps, 5, HRESULT(WINAPI *)(void *, const void *, void *))(ps, key, value);
}
WXR_INLINE HRESULT wxr_propstore_SetValue(void *ps, const void *key, const void *value)
{
    return WXR_SLOT(ps, 6, HRESULT(WINAPI *)(void *, const void *, const void *))(ps, key, value);
}
WXR_INLINE HRESULT wxr_propstore_Commit(void *ps)
{
    return WXR_SLOT(ps, 7, HRESULT(WINAPI *)(void *))(ps);
}

#endif
