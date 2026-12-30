// Phase 0 of docs/windows-cross-build-plan.md: does the Linux cross toolchain build a
// Windows program that uses what cz_runtime.exe uses, and does it run?
//
// Each check is one thing the runtime depends on and that a cross toolchain could get
// wrong without a compile error. Every check prints PASS or FAIL with its reason; the exit
// code is the number of failures, so 0 is the only success. Run it under Wine and on a real
// Windows PC: Wine is not Windows' loader (gotcha 485).
#include <windows.h>
#include <dbghelp.h>
#include <objbase.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <thread>

static int g_failures = 0;

static void report(const char* name, bool ok, const std::string& detail)
{
    std::printf("%s  %-28s %s\n", ok ? "PASS" : "FAIL", name, detail.c_str());
    if (!ok) ++g_failures;
}

// kernel/memory.cpp's idiom: reserve a placeholder with VirtualAlloc2 and map a section
// into it with MapViewOfFile3. Both are imported through onecore.lib, not kernel32.lib.
static void check_placeholder_mapping()
{
    const SIZE_T size = 64 * 1024;
    HANDLE proc = GetCurrentProcess();
    void* base = VirtualAlloc2(proc, nullptr, size, MEM_RESERVE | MEM_RESERVE_PLACEHOLDER,
                               PAGE_NOACCESS, nullptr, 0);
    if (!base) {
        report("VirtualAlloc2 placeholder", false, "error " + std::to_string(GetLastError()));
        return;
    }
    HANDLE section = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                        static_cast<DWORD>(size), nullptr);
    void* view = section ? MapViewOfFile3(section, proc, base, 0, size, MEM_REPLACE_PLACEHOLDER,
                                          PAGE_READWRITE, nullptr, 0)
                         : nullptr;
    bool ok = view == base;
    std::string detail = ok ? "mapped at the placeholder" : "error " + std::to_string(GetLastError());
    if (ok) {
        static_cast<volatile uint32_t*>(view)[0] = 0xC0FFEEu;
        ok = static_cast<volatile uint32_t*>(view)[0] == 0xC0FFEEu;
        if (!ok) detail = "the view did not hold a write";
        UnmapViewOfFileEx(view, MEM_PRESERVE_PLACEHOLDER);
    }
    if (section) CloseHandle(section);
    VirtualFree(base, 0, MEM_RELEASE);
    report("VirtualAlloc2 + MapViewOfFile3", ok, detail);
}

// cpu/fence_wait.cpp: WaitOnAddress / WakeByAddressSingle (synchronization.lib).
static void check_wait_on_address()
{
    volatile LONG word = 0;
    LONG expected = 0;
    std::thread waker([&] {
        Sleep(20);
        InterlockedExchange(&word, 1);
        WakeByAddressSingle(const_cast<LONG*>(&word));
    });
    DWORD start = GetTickCount();
    while (word == 0)
        WaitOnAddress(&word, &expected, sizeof(word), 2000);
    waker.join();
    report("WaitOnAddress", word == 1 && GetTickCount() - start < 2000, "woken by the other thread");
}

// overlay_gen.cpp throws inside one TU, built with /EHsc.
static void check_exceptions()
{
    bool caught = false;
    try {
        throw std::runtime_error("probe");
    } catch (const std::runtime_error& e) {
        caught = std::string(e.what()) == "probe";
    }
    report("C++ exception (/EHsc)", caught, "thrown and caught");
}

// The recompiled image divides 128-bit integers, which needs compiler-rt's __udivti3:
// clang-cl does not link its builtins library by default (runtime/CMakeLists.txt).
static void check_int128()
{
    volatile uint64_t divisor = 1000003;
    unsigned __int128 n = (static_cast<unsigned __int128>(1) << 100) + 12345;
    unsigned __int128 q = n / divisor;
    unsigned __int128 r = n % divisor;
    report("__int128 division", q * divisor + r == n && r < divisor, "__udivti3 linked");
}

// Two MSVC runtime files the packager ships separately: msvcp140_atomic_wait.dll
// (std::atomic wait/notify) and msvcp140_2.dll (std::hypot with three arguments).
static void check_redist_imports()
{
    std::atomic<int> flag{0};
    std::thread t([&] { flag.store(1); flag.notify_one(); });
    flag.wait(0);
    t.join();
    report("std::atomic wait/notify", flag.load() == 1, "msvcp140_atomic_wait.dll");
    volatile double x = 2.0, y = 3.0, z = 6.0;
    report("std::hypot(x, y, z)", std::hypot(x, y, z) == 7.0, "msvcp140_2.dll");
}

// The crash reporter's symbol lookup (dbghelp.lib) and COM (ole32.lib).
static void check_dbghelp_and_com()
{
    HANDLE proc = GetCurrentProcess();
    bool sym = SymInitialize(proc, nullptr, TRUE) != FALSE;
    if (sym) SymCleanup(proc);
    report("dbghelp SymInitialize", sym, sym ? "ok" : "error " + std::to_string(GetLastError()));
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    report("ole32 CoInitializeEx", SUCCEEDED(hr), "hr " + std::to_string(static_cast<long>(hr)));
    if (SUCCEEDED(hr)) CoUninitialize();
}

// The icon and version block from the .rc file, read back through the version API, the
// same data Explorer shows and the packager compares with VERSION.
static void check_version_resource()
{
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    DWORD handle = 0;
    DWORD size = GetFileVersionInfoSizeW(path, &handle);
    std::string version;
    if (size) {
        std::string buf(size, '\0');
        void* value = nullptr;
        UINT len = 0;
        if (GetFileVersionInfoW(path, 0, size, buf.data()) &&
            VerQueryValueW(buf.data(), L"\\StringFileInfo\\040904b0\\ProductVersion", &value, &len)) {
            for (const wchar_t* c = static_cast<const wchar_t*>(value); *c; ++c)
                version += static_cast<char>(*c);
        }
    }
    report("version resource", version == "0.0.1", "ProductVersion '" + version + "'");
    report("icon resource", LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1)) != nullptr,
           "icon 1");
}

int main()
{
    std::printf("cz cross probe, built %s %s with clang %s\n", __DATE__, __TIME__, __clang_version__);
    check_placeholder_mapping();
    check_wait_on_address();
    check_exceptions();
    check_int128();
    check_redist_imports();
    check_dbghelp_and_com();
    check_version_resource();
    std::printf("%s: %d failure(s)\n", g_failures ? "FAIL" : "OK", g_failures);
    return g_failures;
}
