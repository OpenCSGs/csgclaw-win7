#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0601
#include <Windows.h>

/* Optional Windows 8/10 facilities are resolved at runtime.
 * Required classic COM memory management is forwarded to ole32 on Windows 7.
 * No sandbox permission checks or cryptographic routines are replaced here.
 */
typedef LONG (WINAPI *find_packages_fn)(const WCHAR *, UINT32, UINT32 *, WCHAR **, UINT32 *, WCHAR *, UINT32 *);
typedef LONG (WINAPI *package_family_fn)(HANDLE, UINT32 *, WCHAR *);
typedef HRESULT (WINAPI *resize_console_fn)(HANDLE, COORD);
typedef HRESULT (WINAPI *increment_mta_fn)(void **);
typedef HRESULT (WINAPI *activation_factory_fn)(void *, const GUID *, void **);
typedef void (WINAPI *task_mem_free_fn)(void *);
static INIT_ONCE api_once = INIT_ONCE_STATIC_INIT;
static package_family_fn package_family;
static find_packages_fn find_packages;
static resize_console_fn resize_console;
static increment_mta_fn increment_mta;
static activation_factory_fn activation_factory;
static task_mem_free_fn task_mem_free;

static BOOL CALLBACK load_system_apis(PINIT_ONCE once, PVOID parameter, PVOID *context) {
    (void)once; (void)parameter; (void)context;
    HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
    HMODULE ole = LoadLibraryExW(L"ole32.dll", NULL, 0x800);
    HMODULE combase = LoadLibraryExW(L"combase.dll", NULL, 0x800);
    HMODULE winrt = LoadLibraryExW(L"api-ms-win-core-winrt-l1-1-0.dll", NULL, 0x800);
    package_family = (package_family_fn)GetProcAddress(kernel, "GetPackageFamilyName");
    find_packages = (find_packages_fn)GetProcAddress(kernel, "FindPackagesByPackageFamily");
    resize_console = (resize_console_fn)GetProcAddress(kernel, "ResizePseudoConsole");
    if (ole) task_mem_free = (task_mem_free_fn)GetProcAddress(ole, "CoTaskMemFree");
    if (combase) increment_mta = (increment_mta_fn)GetProcAddress(combase, "CoIncrementMTAUsage");
    if (winrt) activation_factory = (activation_factory_fn)GetProcAddress(winrt, "RoGetActivationFactory");
    return TRUE;
}

LONG WINAPI GetPackageFamilyName(HANDLE process, UINT32 *length, WCHAR *family) {
    InitOnceExecuteOnce(&api_once, load_system_apis, NULL, NULL);
    if (package_family) return package_family(process, length, family);
    if (length) *length = 0;
    return 15700; /* APPMODEL_ERROR_NO_PACKAGE: Win7 has no app-package identity. */
}
HRESULT WINAPI ResizePseudoConsole(HANDLE console, COORD size) {
    InitOnceExecuteOnce(&api_once, load_system_apis, NULL, NULL);
    if (resize_console) return resize_console(console, size);
    return (HRESULT)0x80004001L; /* E_NOTIMPL; no fake PTY success. */
}
HRESULT WINAPI CoIncrementMTAUsage(void **cookie) {
    InitOnceExecuteOnce(&api_once, load_system_apis, NULL, NULL);
    if (increment_mta) return increment_mta(cookie);
    if (cookie) *cookie = NULL;
    return (HRESULT)0x80004001L;
}
HRESULT WINAPI RoGetActivationFactory(void *class_name, const GUID *iid, void **factory) {
    InitOnceExecuteOnce(&api_once, load_system_apis, NULL, NULL);
    if (activation_factory) return activation_factory(class_name, iid, factory);
    if (factory) *factory = NULL;
    return (HRESULT)0x80004001L;
}
void WINAPI CoTaskMemFree(void *memory) {
    if (!memory) return;
    InitOnceExecuteOnce(&api_once, load_system_apis, NULL, NULL);
    if (!task_mem_free) {
        /* KB3063858 (or a superseding update) is a required loader baseline. */
        TerminateProcess(GetCurrentProcess(), 0xc0000135UL);
        return;
    }
    task_mem_free(memory);
}

/* Strong import-pointer definitions take precedence over modern import libs. */
package_family_fn __imp_GetPackageFamilyName = GetPackageFamilyName;
resize_console_fn __imp_ResizePseudoConsole = ResizePseudoConsole;
increment_mta_fn __imp_CoIncrementMTAUsage = CoIncrementMTAUsage;
activation_factory_fn __imp_RoGetActivationFactory = RoGetActivationFactory;
task_mem_free_fn __imp_CoTaskMemFree = CoTaskMemFree;

LONG WINAPI FindPackagesByPackageFamily(const WCHAR *family, UINT32 filters, UINT32 *count, WCHAR **names, UINT32 *length, WCHAR *buffer, UINT32 *properties) {
    InitOnceExecuteOnce(&api_once, load_system_apis, NULL, NULL);
    if (find_packages) return find_packages(family, filters, count, names, length, buffer, properties);
    if (!count || !length) return ERROR_INVALID_PARAMETER;
    *count = 0;
    *length = 0;
    return ERROR_SUCCESS; /* Windows 7 has no MSIX package registrations. */
}
find_packages_fn __imp_FindPackagesByPackageFamily = FindPackagesByPackageFamily;

/* The unpackaged Win7 process has no AppX package identity. */
typedef LONG (WINAPI *staged_path_fn)(const WCHAR *, UINT32 *, WCHAR *);
LONG WINAPI GetPackageFullName(HANDLE process, UINT32 *length, WCHAR *name) {
    package_family_fn fn = (package_family_fn)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetPackageFullName");
    return fn ? fn(process, length, name) : 15700L; /* APPMODEL_ERROR_NO_PACKAGE */
}
LONG WINAPI GetStagedPackagePathByFullName(const WCHAR *name, UINT32 *length, WCHAR *path) {
    staged_path_fn fn = (staged_path_fn)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetStagedPackagePathByFullName");
    return fn ? fn(name, length, path) : ERROR_NOT_SUPPORTED;
}
package_family_fn __imp_GetPackageFullName = GetPackageFullName;
staged_path_fn __imp_GetStagedPackagePathByFullName = GetStagedPackagePathByFullName;

/* Win7 does not provide the API set query or capability SID APIs. */
typedef BOOL (WINAPI *api_set_fn)(PCSTR);
typedef BOOL (WINAPI *derive_sids_fn)(LPCWSTR, PSID **, DWORD *, PSID **, DWORD *);
BOOL WINAPI IsApiSetImplemented(PCSTR contract) {
    HMODULE mod = GetModuleHandleW(L"kernelbase.dll");
    api_set_fn fn = mod ? (api_set_fn)GetProcAddress(mod, "IsApiSetImplemented") : NULL;
    return fn ? fn(contract) : FALSE;
}
BOOL WINAPI DeriveCapabilitySidsFromName(LPCWSTR name, PSID **groups, DWORD *ng, PSID **sids, DWORD *ns) {
    HMODULE mod = GetModuleHandleW(L"kernelbase.dll");
    derive_sids_fn fn = mod ? (derive_sids_fn)GetProcAddress(mod, "DeriveCapabilitySidsFromName") : NULL;
    if (fn) return fn(name, groups, ng, sids, ns);
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}
api_set_fn __imp_IsApiSetImplemented = IsApiSetImplemented;
derive_sids_fn __imp_DeriveCapabilitySidsFromName = DeriveCapabilitySidsFromName;

/* The voice and sleep clients link APIs introduced after Windows 7. Keep
 * classic COM available and let callers handle unsupported optional features. */
typedef HRESULT (WINAPI *marshaler_fn)(void *, void **);
typedef BOOL (WINAPI *originate_fn)(HRESULT, UINT32, const WCHAR *);
typedef HRESULT (WINAPI *activate_audio_fn)(const WCHAR *, const GUID *, const void *, void *, void **);
typedef DWORD (WINAPI *register_power_fn)(DWORD, HANDLE, HANDLE *);
typedef DWORD (WINAPI *unregister_power_fn)(HANDLE);

static INIT_ONCE media_once = INIT_ONCE_STATIC_INIT;
static marshaler_fn create_marshaler;
static originate_fn originate_error;
static activate_audio_fn activate_audio;
static register_power_fn register_power;
static unregister_power_fn unregister_power;

static BOOL CALLBACK load_media_apis(PINIT_ONCE once, PVOID parameter, PVOID *context) {
    (void)once; (void)parameter; (void)context;
    HMODULE ole = LoadLibraryExW(L"ole32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    HMODULE combase = LoadLibraryExW(L"combase.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    HMODULE audio = LoadLibraryExW(L"mmdevapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    HMODULE power = LoadLibraryExW(L"powrprof.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (ole) create_marshaler = (marshaler_fn)GetProcAddress(ole, "CoCreateFreeThreadedMarshaler");
    if (combase) originate_error = (originate_fn)GetProcAddress(combase, "RoOriginateErrorW");
    if (audio) activate_audio = (activate_audio_fn)GetProcAddress(audio, "ActivateAudioInterfaceAsync");
    if (power) {
        register_power = (register_power_fn)GetProcAddress(power, "PowerRegisterSuspendResumeNotification");
        unregister_power = (unregister_power_fn)GetProcAddress(power, "PowerUnregisterSuspendResumeNotification");
    }
    return TRUE;
}

static HRESULT WINAPI compat_marshaler(void *outer, void **out) {
    InitOnceExecuteOnce(&media_once, load_media_apis, NULL, NULL);
    if (create_marshaler) return create_marshaler(outer, out);
    if (out) *out = NULL;
    return E_NOTIMPL;
}

static BOOL WINAPI compat_originate_error(HRESULT error, UINT32 limit, const WCHAR *message) {
    InitOnceExecuteOnce(&media_once, load_media_apis, NULL, NULL);
    return originate_error ? originate_error(error, limit, message) : FALSE;
}

static HRESULT WINAPI compat_activate_audio(const WCHAR *path, const GUID *iid, const void *params, void *handler, void **op) {
    InitOnceExecuteOnce(&media_once, load_media_apis, NULL, NULL);
    if (activate_audio) return activate_audio(path, iid, params, handler, op);
    if (op) *op = NULL;
    return E_NOTIMPL;
}

static DWORD WINAPI compat_register_power(DWORD flags, HANDLE recipient, HANDLE *out) {
    InitOnceExecuteOnce(&media_once, load_media_apis, NULL, NULL);
    if (register_power && unregister_power) return register_power(flags, recipient, out);
    if (out) *out = NULL;
    return ERROR_NOT_SUPPORTED;
}

static DWORD WINAPI compat_unregister_power(HANDLE registration) {
    InitOnceExecuteOnce(&media_once, load_media_apis, NULL, NULL);
    return unregister_power ? unregister_power(registration) : ERROR_NOT_SUPPORTED;
}

marshaler_fn __imp_CoCreateFreeThreadedMarshaler = compat_marshaler;
originate_fn __imp_RoOriginateErrorW = compat_originate_error;
activate_audio_fn __imp_ActivateAudioInterfaceAsync = compat_activate_audio;
register_power_fn __imp_PowerRegisterSuspendResumeNotification = compat_register_power;
unregister_power_fn __imp_PowerUnregisterSuspendResumeNotification = compat_unregister_power;
