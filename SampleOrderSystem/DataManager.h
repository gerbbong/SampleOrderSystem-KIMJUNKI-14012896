#pragma once
#include "Model.h"
#include <string>

class DataManager {
public:
    static bool load(const std::string& filename, AppData& data);
    static bool save(const std::string& filename, const AppData& data);
};
