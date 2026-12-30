// The libcurl half of the dependency probe, in a file of its own because the runtime
// keeps it apart too: only XenonLive's client includes curl.h, and those files are not
// given the runtime's win_compat.h. That header undefines `far` and `near`, which
// winsock2.h (pulled in by curl.h) still spells its types with, so the two cannot share
// a translation unit (seen 2026-12-29: "expected ';' after top level declarator" in
// ws2def.h).
#include <curl/curl.h>

#include <cstring>
#include <string>

std::string curl_check(bool& ok)
{
    const curl_version_info_data* info = curl_version_info(CURLVERSION_NOW);
    ok = info && std::strcmp(info->version, "8.24.0") == 0 && info->ssl_version;
    if (!info) return "no version info";
    return std::string(info->version) + ", " + (info->ssl_version ? info->ssl_version : "no TLS");
}
