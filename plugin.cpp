#include "plugin.h"
#include "hidio.h"
#include <QLabel>
#include <fstream>

/*
 * Offsets in the 520 byte block (SinoWealth layout, libratbag's, shifted 16 bytes for this mouse)
 * 69 effect. Each effect has a mode byte: low nibble speed, high nibble brightness.
 */
namespace
{
struct Effect { const char* name; int value; int mode_at; int color_at; int colors; bool speed; };

const Effect EFFECTS[] =
{
    { "Off",                0,  -1,  -1, 0, false },
    { "Colorful Streaming", 1,  70,  -1, 0, true  },
    { "Static",             2,  72,  73, 1, false },
    { "Breathing",          3,  76,  78, 7, true  },
    { "Colorful Tail",      4,  99,  -1, 0, true  },
    { "Neon",               5, 100,  -1, 0, true  },
    { "Colorful Static",    6, 101, 102, 6, false },
    { "Flicker",            7, 132, 133, 2, true  },
    { "Stars Twinkle",      8, 139,  -1, 0, true  },
    { "Wave",               9, 140,  -1, 0, true  },
};
}

void MarvoPlugin::Remember(const std::vector<unsigned char>& cfg)
{
    auto path = api->GetConfigurationDirectory() / "marvo_m791w_last.bin";
    std::ofstream(path, std::ios::binary).write((const char*)cfg.data(), cfg.size());
}

/* The dongle will not return settings, so fall back to the last copy */
bool MarvoPlugin::Fetch(std::vector<unsigned char>& cfg)
{
    if(ReadConfig(cfg))
    {
        Remember(cfg);
        return true;
    }
    if(!DonglePresent()) return false;

    std::ifstream file(api->GetConfigurationDirectory() / "marvo_m791w_last.bin", std::ios::binary);
    std::vector<unsigned char> saved(520, 0);
    if(!file.read((char*)saved.data(), saved.size()) || saved[1] != 0x11 || saved[69] > 10) return false;
    cfg = saved;
    return true;
}

OpenRGBPluginInfo MarvoPlugin::GetPluginInfo()
{
    OpenRGBPluginInfo info;
    info.Name            = "Marvo M791W";
    info.Description     = "Lighting control for the Marvo M791W mouse";
    info.Version         = "0.3";
    info.Commit          = "local";
    info.URL             = "";
    info.Location        = OPENRGB_PLUGIN_LOCATION_INFORMATION;
    info.Label           = "Marvo M791W";
    info.ProtocolVersion = 0;
    return info;
}

void MarvoPlugin::Load(OpenRGBPluginAPIInterface* api_ptr)
{
    api = api_ptr;

    std::vector<unsigned char> cfg;
    if(!Fetch(cfg))
    {
        status = "Mouse not found or layout not recognised. Close Marvo's software, connect the cable once, then restart OpenRGB.";
        return;
    }

    /* Keep the first ever copy of the mouse's settings */
    auto backup = api->GetConfigurationDirectory() / "marvo_m791w_backup.bin";
    if(!std::ifstream(backup).good())
    {
        std::ofstream(backup, std::ios::binary).write((const char*)cfg.data(), cfg.size());
    }

    RGBController_Setup setup{};
    setup.name        = "Marvo M791W";
    setup.vendor      = "Marvo";
    setup.description = "Marvo M791W (SinoWealth)";
    setup.location    = "HID 258A";
    setup.type        = DEVICE_TYPE_MOUSE;
    setup.flags       = CONTROLLER_FLAG_VIRTUAL;

    for(const Effect& e : EFFECTS)
    {
        mode m;
        m.name       = e.name;
        m.value      = e.value;
        m.color_mode = MODE_COLORS_NONE;
        m.flags      = MODE_FLAG_AUTOMATIC_SAVE;
        if(e.mode_at >= 0)
        {
            m.flags         |= MODE_FLAG_HAS_BRIGHTNESS;
            m.brightness_min = 1;
            m.brightness_max = 4;
            m.brightness     = 4;
            if(e.speed)
            {
                m.flags    |= MODE_FLAG_HAS_SPEED;
                m.speed_min = 1;
                m.speed_max = 3;
                m.speed     = 2;
            }
        }
        if(e.colors > 0)
        {
            m.flags     |= MODE_FLAG_HAS_MODE_SPECIFIC_COLOR;
            m.color_mode = MODE_COLORS_MODE_SPECIFIC;
            m.colors_min = e.colors;
            m.colors_max = e.colors;
            for(int i = 0; i < e.colors; i++)
            {
                int at = e.color_at + i * 3;
                m.colors.push_back(ToRGBColor(cfg[at], cfg[at + 1], cfg[at + 2]));
            }
        }
        if(cfg[69] == e.value) setup.active_mode = (int)setup.modes.size();
        setup.modes.push_back(m);
    }

    zone z;
    z.name       = "Mouse";
    z.type       = ZONE_TYPE_SINGLE;
    z.leds_count = z.leds_min = z.leds_max = 1;
    setup.zones.push_back(z);

    led l;
    l.name = "Mouse LED";
    setup.leds.push_back(l);

    setup.object_ptr       = this;
    setup.DeviceUpdateMode = &MarvoPlugin::Apply;

    controller = api->CreateVirtualRGBController(&setup);
    api->RegisterVirtualRGBControllerInThread(controller);
    status = "Mouse detected. Pick an effect on the Devices tab.";
}

void MarvoPlugin::Apply(void* ptr)
{
    MarvoPlugin* self = static_cast<MarvoPlugin*>(ptr);
    RGBControllerInterface* c = self->controller;
    if(!c) return;

    std::lock_guard<std::mutex> lock(self->io);
    int index = c->GetActiveMode();
    if(index < 0 || index >= (int)(sizeof(EFFECTS) / sizeof(EFFECTS[0]))) return;
    const Effect& e = EFFECTS[index];

    std::vector<unsigned char> cfg;
    if(!self->Fetch(cfg)) return;

    cfg[69] = (unsigned char)e.value;
    if(e.mode_at >= 0)
    {
        unsigned int speed = e.speed ? c->GetModeSpeed(index) : (cfg[e.mode_at] & 0x0F);
        cfg[e.mode_at] = (unsigned char)((c->GetModeBrightness(index) << 4) | (speed & 0x0F));
    }
    for(int i = 0; i < e.colors; i++)
    {
        RGBColor color = c->GetModeColor(index, i);
        int at = e.color_at + i * 3;
        cfg[at]     = RGBGetRValue(color);
        cfg[at + 1] = RGBGetGValue(color);
        cfg[at + 2] = RGBGetBValue(color);
    }
    if(e.value == 3) cfg[77] = 7;
    if(WriteConfig(cfg)) self->Remember(cfg);
}

QWidget* MarvoPlugin::GetWidget()
{
    QLabel* label = new QLabel(status);
    label->setWordWrap(true);
    label->setAlignment(Qt::AlignTop);
    return label;
}

void MarvoPlugin::Unload()
{
    if(controller)
    {
        api->UnregisterVirtualRGBController(controller);
        std::lock_guard<std::mutex> lock(io);
        api->DeleteVirtualRGBController(controller);
        controller = nullptr;
    }
}
