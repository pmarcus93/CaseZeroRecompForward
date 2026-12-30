// Phase 1 of docs/windows-cross-build-plan.md: do the Windows dependencies the cross build
// fetched link and load the way cz_runtime.exe uses them?
//
// One check per library. Each one goes through the same door the runtime does: SDL2 and
// libcurl through their import libraries, Vulkan through the import library made from the
// loader's .def, and DXC through LoadLibrary, as gpu/shader_translator.cpp opens it.
// libcurl's check is in its own file, compiled the way XenonLive's client is
// (curl_check.cpp says why). A library that is present but wrong (another architecture, a
// broken import library, a DLL missing its own dependencies) fails here instead of at the
// runtime's first frame.
// Exit code: the number of failures.
#include <windows.h>

#include <SDL.h>
#include <vulkan/vulkan.h>

#include <cstdio>
#include <cstring>
#include <string>

static int g_failures = 0;

static void report(const char* name, bool ok, const std::string& detail)
{
    std::printf("%s  %-26s %s\n", ok ? "PASS" : "FAIL", name, detail.c_str());
    if (!ok) ++g_failures;
}

static void check_sdl2()
{
    SDL_version linked;
    SDL_GetVersion(&linked);
    char v[32];
    std::snprintf(v, sizeof v, "%d.%d.%d", linked.major, linked.minor, linked.patch);
    report("SDL2 version", linked.major == 2 && linked.minor == 32 && linked.patch == 10,
           std::string("SDL2.dll is ") + v + ", headers " + std::to_string(SDL_MAJOR_VERSION) + "." +
               std::to_string(SDL_MINOR_VERSION) + "." + std::to_string(SDL_PATCHLEVEL));
    bool init = SDL_Init(SDL_INIT_EVENTS) == 0;
    report("SDL_Init(EVENTS)", init, init ? "ok" : SDL_GetError());
    if (init) SDL_Quit();
}

static void check_vulkan()
{
    uint32_t version = 0;
    VkResult r = vkEnumerateInstanceVersion(&version);
    char v[32];
    std::snprintf(v, sizeof v, "%u.%u.%u", VK_API_VERSION_MAJOR(version),
                  VK_API_VERSION_MINOR(version), VK_API_VERSION_PATCH(version));
    report("vkEnumerateInstanceVersion", r == VK_SUCCESS && version >= VK_API_VERSION_1_1,
           "vulkan-1.dll answers " + std::string(v) + " (result " + std::to_string(r) + ")");
}

// In curl_check.cpp, which is compiled like XenonLive's client: without win_compat.h.
std::string curl_check(bool& ok);

static void check_curl()
{
    bool ok = false;
    std::string detail = curl_check(ok);
    report("libcurl version", ok, detail);
}

// gpu/shader_translator.cpp opens the library by name and asks for DxcCreateInstance.
static void check_dxc()
{
    HMODULE dxc = LoadLibraryW(L"dxcompiler.dll");
    if (!dxc) {
        report("dxcompiler.dll", false, "LoadLibrary error " + std::to_string(GetLastError()));
        return;
    }
    bool entry = GetProcAddress(dxc, "DxcCreateInstance") != nullptr;
    report("dxcompiler.dll", entry, entry ? "loaded, DxcCreateInstance found" : "no DxcCreateInstance");
    FreeLibrary(dxc);
}

int main(int, char**)
{
    std::printf("cz cross dependency probe, clang %s\n", __clang_version__);
    check_sdl2();
    check_vulkan();
    check_curl();
    check_dxc();
    std::printf("%s: %d failure(s)\n", g_failures ? "FAIL" : "OK", g_failures);
    return g_failures;
}
