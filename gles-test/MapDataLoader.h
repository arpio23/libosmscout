#pragma once
#include <QObject>
#include <future>
#include <osmscout/db/Database.h>
#include <osmscoutmap/MapService.h>
#include <osmscoutmap/StyleConfig.h>
#include <osmscout/projection/MercatorProjection.h>
#include <osmscoutmap/MapData.h>
#include <osmscout/db/BasemapDatabase.h>

class MapDataLoader : public QObject
{
    Q_OBJECT
public:
    explicit MapDataLoader(QObject* parent = nullptr);

    void requestLoad(const osmscout::MercatorProjection& projection,
                     std::shared_ptr<osmscout::MapService> mapService,
                     std::shared_ptr<osmscout::StyleConfig> styleConfig,
                     osmscout::MapParameter drawParameter,
                     osmscout::MapData currentData,
                     osmscout::AreaSearchParameter searchParameter);

signals:
    void dataLoaded(osmscout::MapData newData);

private:
    void doLoad(osmscout::MercatorProjection projection,
                std::shared_ptr<osmscout::MapService> mapService,
                std::shared_ptr<osmscout::StyleConfig> styleConfig,
                osmscout::MapParameter drawParameter,
                osmscout::MapData currentData,
                osmscout::AreaSearchParameter searchParameter);
};