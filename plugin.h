#pragma once
#include <QObject>
#include <QImage>
#include <mutex>
#include <vector>
#include "OpenRGBPluginInterface.h"

class MarvoPlugin : public QObject, public OpenRGBPluginInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID OpenRGBPluginInterface_IID FILE "metadata.json")
    Q_INTERFACES(OpenRGBPluginInterface)

public:
    OpenRGBPluginInfo GetPluginInfo() override;
    unsigned int      GetPluginAPIVersion() override { return OPENRGB_PLUGIN_API_VERSION; }
    void              Load(OpenRGBPluginAPIInterface* api_ptr) override;
    QWidget*          GetWidget() override;
    QMenu*            GetTrayMenu() override { return nullptr; }
    void              Unload() override;
    void              OnProfileAboutToLoad() override {}
    void              OnProfileLoad(nlohmann::json) override {}
    nlohmann::json    OnProfileSave() override { return nlohmann::json(); }
    unsigned char*    OnSDKCommand(unsigned int, unsigned char*, unsigned int* size) override { *size = 0; return nullptr; }
    void              ProfileManagerUpdated(unsigned int) override {}
    void              ResourceManagerUpdated(unsigned int) override {}
    void              SettingsManagerUpdated(unsigned int) override {}

private:
    static void Apply(void* self);
    bool        Fetch(std::vector<unsigned char>& cfg);
    void        Remember(const std::vector<unsigned char>& cfg);

    OpenRGBPluginAPIInterface* api        = nullptr;
    RGBControllerInterface*    controller = nullptr;
    std::mutex                 io;
    QString                    status     = "Not loaded";
};
