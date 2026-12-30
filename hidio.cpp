#include "hidio.h"

#ifdef _WIN32
#include <windows.h>
#include <setupapi.h>
extern "C"
{
#include <hidsdi.h>
}
#include <algorithm>

namespace
{
struct Iface { std::wstring path; size_t feature_len; unsigned short pid; };

std::vector<Iface> Find()
{
    std::vector<Iface> found;
    GUID guid;
    HidD_GetHidGuid(&guid);
    HDEVINFO set = SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if(set == INVALID_HANDLE_VALUE) return found;

    SP_DEVICE_INTERFACE_DATA data = {};
    data.cbSize = sizeof(data);
    for(DWORD i = 0; SetupDiEnumDeviceInterfaces(set, nullptr, &guid, i, &data); i++)
    {
        DWORD size = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &data, nullptr, 0, &size, nullptr);
        if(size == 0) continue;
        std::vector<unsigned char> raw(size);
        auto* detail   = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(raw.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if(!SetupDiGetDeviceInterfaceDetailW(set, &data, detail, size, nullptr, nullptr)) continue;

        HANDLE h = CreateFileW(detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if(h == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES attr = {};
        attr.Size = sizeof(attr);
        PHIDP_PREPARSED_DATA pre = nullptr;
        if(HidD_GetAttributes(h, &attr) && attr.VendorID == 0x258A
           && (attr.ProductID == 0x002E || attr.ProductID == 0x002F) && HidD_GetPreparsedData(h, &pre))
        {
            HIDP_CAPS caps = {};
            if(HidP_GetCaps(pre, &caps) == HIDP_STATUS_SUCCESS && caps.UsagePage >= 0xFF00)
            {
                found.push_back({ detail->DevicePath, caps.FeatureReportByteLength, attr.ProductID });
            }
            HidD_FreePreparsedData(pre);
        }
        CloseHandle(h);
    }
    SetupDiDestroyDeviceInfoList(set);
    /* Cable (002E) before dongle (002F) */
    std::stable_sort(found.begin(), found.end(), [](const Iface& a, const Iface& b){ return a.pid < b.pid; });
    return found;
}

HANDLE Open(const Iface& f)
{
    return CreateFileW(f.path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
}

bool Send(const Iface& f, std::vector<unsigned char> buf)
{
    HANDLE h = Open(f);
    if(h == INVALID_HANDLE_VALUE) return false;
    buf.resize(std::max(buf.size(), f.feature_len), 0);
    bool ok = HidD_SetFeature(h, buf.data(), (ULONG)buf.size());
    CloseHandle(h);
    return ok;
}

bool Get(const Iface& f, std::vector<unsigned char>& buf)
{
    HANDLE h = Open(f);
    if(h == INVALID_HANDLE_VALUE) return false;
    bool ok = HidD_GetFeature(h, buf.data(), (ULONG)buf.size());
    CloseHandle(h);
    return ok;
}
}

bool ReadConfig(std::vector<unsigned char>& cfg)
{
    std::vector<Iface> list = Find();
    for(const Iface& cmd : list)
    {
        if(cmd.feature_len != 8) continue;
        for(const Iface& rep : list)
        {
            if(rep.feature_len != 520) continue;
            if(!Send(cmd, { 5, 0x11, 0, 0, 0, 0, 0, 0 })) continue;
            Sleep(50);
            std::vector<unsigned char> buf(520, 0);
            buf[0] = 8;
            /* Refuse anything that does not look like the expected layout */
            if(Get(rep, buf) && buf[1] == 0x11 && buf[69] <= 10)
            {
                cfg = buf;
                return true;
            }
        }
    }
    return false;
}

bool DonglePresent()
{
    for(const Iface& f : Find())
    {
        if(f.pid == 0x002F) return true;
    }
    return false;
}

bool WriteConfig(std::vector<unsigned char> cfg)
{
    if(cfg.size() != 520) return false;
    cfg[0] = 8;
    cfg[1] = 0x11;
    cfg[3] = 0x92;
    for(const Iface& f : Find())
    {
        if(f.feature_len == 520 && Send(f, cfg)) return true;
    }
    return false;
}

#else
bool ReadConfig(std::vector<unsigned char>&) { return false; }
bool DonglePresent() { return false; }
bool WriteConfig(std::vector<unsigned char>) { return false; }
#endif
