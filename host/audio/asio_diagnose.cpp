// SPDX-License-Identifier: GPL-3.0-only
#include "asio_diagnose.h"
#include "portaudio_service.h"
#include "../third_party/portaudio/portaudio.h"
#include <cstdio>
#include <filesystem>
#include <thread>
#include <type_traits>
#include <cwchar>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#endif
namespace wirescape::audio {
namespace {
// Capped, valid UTF-8 (driver and registry text can be local-codepage bytes).
std::string jcap(std::string_view s) {
    std::string out = "\"";
    for (char c : bounded_audio_error(s)) {
        if (c == '"' || c == '\\') out.push_back('\\');
        out.push_back(c); // bounded_audio_error already replaced control bytes
    }
    return out + '"';
}
// Uncapped: paths are already valid UTF-8 (converted with WC_ERR_INVALID_CHARS).
std::string jraw(std::string_view s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') { out.push_back('\\'); out.push_back(c); }
        else if (static_cast<unsigned char>(c) < 0x20) out.push_back(' ');
        else out.push_back(c);
    }
    return out + '"';
}
std::string hex(int32_t v) {
    char b[16];
    std::snprintf(b, sizeof b, "0x%08X", static_cast<unsigned>(static_cast<uint32_t>(v)));
    return b;
}
std::string probe_json(const AsioCreateProbe &p) {
    std::string s = "{\"apartment\":" + jraw(p.apartment) + ",\"cocreate_hresult\":";
    s += p.cocreate_attempted ? "\"" + hex(p.cocreate_hresult) + "\"" : "null";
    if (p.init_attempted) {
        s += std::string(",\"asio_init\":") + (p.init_ok ? "true" : "false");
        s += ",\"error_message\":" + jcap(p.error_message);
    }
    return s + "}";
}
std::string list_json(const AsioPortAudioList &l) {
    if (!l.ran) return "null";
    std::string s = "{\"init\":" + std::to_string(l.init_result) +
                    ",\"terminate\":" + std::to_string(l.terminate_result) + ",\"asio_devices\":[";
    for (size_t i = 0; i < l.asio_devices.size(); ++i) s += (i ? "," : "") + jcap(l.asio_devices[i]);
    return s + "]}";
}
} // namespace
std::string build_asio_report(const AsioReportInput &in) {
    std::string s = "{\"asio\":\"diagnose\",\"thread\":" + jraw(in.thread) +
                    ",\"portaudio_current\":" + list_json(in.portaudio_current) +
                    ",\"portaudio_sta\":" + list_json(in.portaudio_sta) + ",\"drivers\":[";
    for (size_t i = 0; i < in.drivers.size(); ++i) {
        const auto &d = in.drivers[i];
        s += i ? "," : "";
        s += "{\"name\":" + jcap(d.name) + ",\"clsid\":" + (d.has_clsid ? jraw(d.clsid) : "null");
        s += ",\"inproc_path\":" + (d.has_inproc ? jraw(d.inproc_path) : "null");
        s += std::string(",\"inproc_exists\":") + (d.inproc_exists ? "true" : "false");
        s += ",\"threading_model\":" + (d.threading_model.empty() ? "null" : jraw(d.threading_model));
        s += ",\"current\":" + probe_json(d.current) + ",\"sta\":" + probe_json(d.sta) + "}";
    }
    return s + "]}";
}
#ifndef _WIN32
std::string run_asio_diagnose(const std::string &) { return "{\"asio\":\"unsupported\"}"; }
std::string current_apartment_name() { return "none"; }
#else
namespace {
// Minimal IASIO view. Layout source: Steinberg ASIO SDK 2.3.3 (GPLv3 edition), iasiodrv.h:
//   IUnknown (QueryInterface, AddRef, Release), then
//   init(void *sysHandle), getDriverName(char *), getDriverVersion(),
//   getErrorMessage(char *), start(), stop(), ...
// Only the first four slots are declared; nothing past them is ever called. ASIOBool is long.
struct IAsio : public IUnknown {
    virtual long STDMETHODCALLTYPE init(void *sysHandle) = 0;
    virtual void STDMETHODCALLTYPE getDriverName(char *name) = 0;
    virtual long STDMETHODCALLTYPE getDriverVersion() = 0;
    virtual void STDMETHODCALLTYPE getErrorMessage(char *text) = 0;
};
std::string utf8(const std::wstring &w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "?";
    std::string out(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}
bool read_string(HKEY key, const wchar_t *sub, const wchar_t *value, std::wstring &out) {
    DWORD bytes = 0;
    constexpr DWORD flags = RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ;
    if (RegGetValueW(key, sub, value, flags, nullptr, nullptr, &bytes) != ERROR_SUCCESS || bytes < 2) return false;
    std::wstring buf(bytes / 2, L'\0');
    if (RegGetValueW(key, sub, value, flags, nullptr, buf.data(), &bytes) != ERROR_SUCCESS) return false;
    buf.resize(wcsnlen(buf.c_str(), buf.size()));
    out = buf;
    return true;
}
void probe_driver(const std::wstring &clsid_text, AsioCreateProbe &p) {
    p.apartment = current_apartment_name();
    CLSID clsid{};
    p.cocreate_attempted = true;
    if (const HRESULT parse = CLSIDFromString(clsid_text.c_str(), &clsid); FAILED(parse)) {
        p.cocreate_hresult = int32_t(parse);
        return;
    }
    IAsio *driver = nullptr;
    // ASIO convention: the interface id is the class id.
    const HRESULT hr = CoCreateInstance(clsid, nullptr, CLSCTX_INPROC_SERVER, clsid,
                                        reinterpret_cast<void **>(&driver));
    p.cocreate_hresult = int32_t(hr);
    if (FAILED(hr) || !driver) return;
    p.init_attempted = true;
    p.init_ok = driver->init(GetDesktopWindow()) != 0;
    char text[128]{};
    driver->getErrorMessage(text);
    text[124] = '\0';
    p.error_message = text;
    driver->Release();
}
void probe_all(std::vector<AsioDriverRecord> &drivers, bool sta, const std::vector<std::wstring> &clsids) {
    for (size_t i = 0; i < drivers.size(); ++i)
        if (!clsids[i].empty()) probe_driver(clsids[i], sta ? drivers[i].sta : drivers[i].current);
}
struct Pa {
    HMODULE lib = nullptr;
    decltype(&Pa_Initialize) init = nullptr;
    decltype(&Pa_Terminate) term = nullptr;
    decltype(&Pa_GetDeviceCount) count = nullptr;
    decltype(&Pa_GetDeviceInfo) info = nullptr;
    decltype(&Pa_GetHostApiInfo) host = nullptr;
    explicit Pa(const std::string &directory) {
        for (const char *n : {"libportaudio64bit.dll", "portaudio.dll"}) {
            lib = LoadLibraryW((std::filesystem::path(directory) / n).wstring().c_str());
            if (lib) break;
        }
        if (!lib) return;
        auto sym = [&](auto &out, const char *n) { out = reinterpret_cast<std::decay_t<decltype(out)>>(GetProcAddress(lib, n)); };
        sym(init, "Pa_Initialize"); sym(term, "Pa_Terminate"); sym(count, "Pa_GetDeviceCount");
        sym(info, "Pa_GetDeviceInfo"); sym(host, "Pa_GetHostApiInfo");
    }
    bool ok() const { return lib && init && term && count && info && host; }
    // One Pa_Initialize/Pa_Terminate pair; the init count is global to the DLL.
    AsioPortAudioList list() const {
        AsioPortAudioList l;
        l.ran = true;
        l.init_result = init();
        if (l.init_result == paNoError) {
            for (int i = 0, n = count(); i < n; ++i) {
                const auto *d = info(i);
                const auto *h = d ? host(d->hostApi) : nullptr;
                if (h && h->type == paASIO && d->name) l.asio_devices.emplace_back(d->name);
            }
        }
        l.terminate_result = term();
        return l;
    }
};
} // namespace
std::string current_apartment_name() {
    APTTYPE type{};
    APTTYPEQUALIFIER qualifier{};
    if (FAILED(CoGetApartmentType(&type, &qualifier))) return "none";
    switch (type) {
    case APTTYPE_STA: case APTTYPE_MAINSTA: return "STA";
    case APTTYPE_MTA: return "MTA";
    case APTTYPE_NA: return "NA";
    default: return "none";
    }
}
std::string run_asio_diagnose(const std::string &directory) {
    AsioReportInput report;
    report.thread = current_apartment_name(); // before any PortAudio init
    // Registry (64-bit view, read only).
    std::vector<std::wstring> clsids;
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\ASIO", 0, KEY_READ | KEY_WOW64_64KEY, &root) == ERROR_SUCCESS) {
        for (DWORD index = 0; index < 128; ++index) {
            wchar_t name[256]{};
            DWORD length = 255;
            const auto status = RegEnumKeyExW(root, index, name, &length, nullptr, nullptr, nullptr, nullptr);
            if (status == ERROR_NO_MORE_ITEMS) break;
            if (status != ERROR_SUCCESS || !length) continue;
            AsioDriverRecord d;
            d.name = utf8(std::wstring(name, length));
            std::wstring clsid;
            if (read_string(root, name, L"CLSID", clsid) && !clsid.empty()) {
                d.has_clsid = true;
                d.clsid = utf8(clsid);
                const std::wstring base = L"CLSID\\" + clsid + L"\\InprocServer32";
                std::wstring path, model;
                if (read_string(HKEY_CLASSES_ROOT, base.c_str(), nullptr, path) && !path.empty()) {
                    d.has_inproc = true;
                    d.inproc_path = utf8(path);
                    std::error_code ec;
                    d.inproc_exists = std::filesystem::exists(std::filesystem::path(path), ec);
                }
                if (read_string(HKEY_CLASSES_ROOT, base.c_str(), L"ThreadingModel", model)) d.threading_model = utf8(model);
            }
            report.drivers.push_back(std::move(d));
            clsids.push_back(report.drivers.back().has_clsid ? clsid : std::wstring());
        }
        RegCloseKey(root);
    }
    Pa pa(directory);
    // 1. The engine's thread, exactly as the engine initialises PortAudio (no COM setup of ours).
    if (pa.ok()) report.portaudio_current = pa.list();
    probe_all(report.drivers, false, clsids);
    // 2. A fresh STA thread, strictly after step 1 has terminated PortAudio.
    std::thread sta([&] {
        const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (pa.ok()) report.portaudio_sta = pa.list();
        probe_all(report.drivers, true, clsids);
        if (SUCCEEDED(co)) CoUninitialize();
    });
    sta.join();
    return build_asio_report(report);
}
#endif
} // namespace wirescape::audio
