#include "MapDataLoader.h"
#include <QtConcurrent>

MapDataLoader::MapDataLoader(QObject* parent) : QObject(parent) {}

void MapDataLoader::requestLoad(const osmscout::MercatorProjection& projection,
                                std::shared_ptr<osmscout::MapService> mapService,
                                std::shared_ptr<osmscout::StyleConfig> styleConfig,
                                osmscout::MapParameter drawParameter,
                                osmscout::MapData currentData,
                                osmscout::AreaSearchParameter searchParameter)
{
    QtConcurrent::run([=]() {
        doLoad(projection, mapService, styleConfig, drawParameter, currentData, searchParameter);
    });
}

void MapDataLoader::doLoad(osmscout::MercatorProjection projection,
                           std::shared_ptr<osmscout::MapService> mapService,
                           std::shared_ptr<osmscout::StyleConfig> styleConfig,
                           osmscout::MapParameter drawParameter,
                           osmscout::MapData currentData,
                           osmscout::AreaSearchParameter searchParameter)
{
    std::list<osmscout::TileRef> tiles;

    searchParameter.SetUseLowZoomOptimization(true);
    mapService->LookupTiles(projection, tiles);
    mapService->LoadMissingTileData(searchParameter, *styleConfig, tiles);
    osmscout::MapData newData;
    mapService->AddTileDataToMapData(tiles, newData);
    mapService->GetGroundTiles(projection, newData.groundTiles);
    emit dataLoaded(newData);
}
