#pragma once
#include "../levels.h"
#include <filesystem>

struct CampaignEntry {
    std::string world, id, reason;
    int number = -1;
    LevelDef board;
};

std::vector<CampaignEntry> ReadCampaign(const std::filesystem::path& gameFolder);
void LoadNounCatalog(const std::filesystem::path& gameFolder);
