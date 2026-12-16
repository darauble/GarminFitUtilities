#pragma once

#include <string>
#include <vector>

namespace darauble::core {

// User-named product IDs, stored in settings exactly like the GUI's Product
// Editor does:
//   [FavoriteProducts]           Count=N
//   [FavoriteProducts/Product0]  ID=4575  Name=Enduro 3
struct FavoriteProduct {
    int id;
    std::string name;
};

class FavoriteProducts {
public:
    // Entries with an invalid ID or empty name are skipped (as in the GUI).
    static std::vector<FavoriteProduct> Load();

    // Rewrites the whole list; stale ProductN entries beyond the new count are removed.
    static void Save(const std::vector<FavoriteProduct>& products);

    // Name for the ID, or "" if the ID is not a favorite.
    static std::string FindName(int id);
};

} // namespace darauble::core
