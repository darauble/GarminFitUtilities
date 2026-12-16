#include "FavoriteProducts.hpp"
#include "SettingsManager.hpp"

namespace darauble::core {

static std::string productKey(size_t index, const char* field) {
    return "FavoriteProducts/Product" + std::to_string(index) + "/" + field;
}

std::vector<FavoriteProduct> FavoriteProducts::Load() {
    auto& settings = SettingsManager::Instance();
    std::vector<FavoriteProduct> out;
    int count = settings.GetInt("FavoriteProducts/Count", 0);
    for (int i = 0; i < count; ++i) {
        int id = settings.GetInt(productKey(i, "ID"), -1);
        std::string name = settings.GetString(productKey(i, "Name"), "");
        if (id >= 0 && !name.empty()) {
            out.push_back({id, name});
        }
    }
    return out;
}

void FavoriteProducts::Save(const std::vector<FavoriteProduct>& products) {
    auto& settings = SettingsManager::Instance();
    int oldCount = settings.GetInt("FavoriteProducts/Count", 0);
    settings.SetInt("FavoriteProducts/Count", static_cast<int>(products.size()));
    for (size_t i = 0; i < products.size(); ++i) {
        settings.SetInt(productKey(i, "ID"), products[i].id);
        settings.SetString(productKey(i, "Name"), products[i].name);
    }
    for (size_t i = products.size(); i < static_cast<size_t>(oldCount); ++i) {
        settings.DeleteGroup("FavoriteProducts/Product" + std::to_string(i));
    }
}

std::string FavoriteProducts::FindName(int id) {
    for (const auto& p : Load()) {
        if (p.id == id) return p.name;
    }
    return "";
}

} // namespace darauble::core
