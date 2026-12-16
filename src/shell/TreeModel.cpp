#include "TreeModel.hpp"

#include <algorithm>
#include <ctime>
#include <map>
#include <set>

namespace garmin_shell {

static void localTime(time_t ts, std::tm& out) {
#if defined(_WIN32)
    localtime_s(&out, &ts);
#else
    localtime_r(&ts, &out);
#endif
}

void TreeModel::Rebuild(const std::vector<ScannedActivity>& activities, TreeMode mode) {
    m_mode = mode;
    m_nodes.clear();

    TreeNode root;
    root.label = "All activities (" + std::to_string(activities.size()) + ")";
    root.isRoot = true;
    root.depth = 0;
    m_nodes.push_back(root);

    if (mode == TreeMode::Folder) {
        BuildFolder(activities);
    } else {
        BuildTime(activities);
    }
}

void TreeModel::BuildFolder(const std::vector<ScannedActivity>& activities) {
    // Collect all directories (including intermediate) and per-dir counts.
    std::map<std::string, int> dirCounts;
    std::set<std::string> allDirs;

    for (const auto& a : activities) {
        std::string d = a.relativeDir;
        dirCounts[d]++;
        // Register intermediate directories too.
        std::string acc;
        if (!d.empty()) {
            size_t pos = 0;
            while (true) {
                size_t slash = d.find('/', pos);
                std::string part = d.substr(0, slash == std::string::npos ? d.size() : slash);
                allDirs.insert(part);
                if (slash == std::string::npos) break;
                pos = slash + 1;
            }
        }
    }
    for (const auto& kv : dirCounts) {
        if (!kv.first.empty()) allDirs.insert(kv.first);
    }

    // Sorted directory list -> indented nodes by depth (number of '/').
    std::vector<std::string> sorted(allDirs.begin(), allDirs.end());
    std::sort(sorted.begin(), sorted.end());

    for (const auto& dir : sorted) {
        TreeNode n;
        n.relDir = dir;
        int depth = 1 + static_cast<int>(std::count(dir.begin(), dir.end(), '/'));
        n.depth = depth;
        // Label = last path component.
        size_t slash = dir.find_last_of('/');
        std::string leaf = slash == std::string::npos ? dir : dir.substr(slash + 1);
        auto it = dirCounts.find(dir);
        int direct = it != dirCounts.end() ? it->second : 0;
        n.label = leaf + (direct > 0 ? (" (" + std::to_string(direct) + ")") : "");
        m_nodes.push_back(n);
    }
}

void TreeModel::BuildTime(const std::vector<ScannedActivity>& activities) {
    // Year -> Month -> Day -> Hour tree, counts at each level.
    // Use maps for stable ordering (descending year, then ascending within).
    std::map<int, std::map<int, std::map<int, std::map<int, int>>>> tree;

    for (const auto& a : activities) {
        if (a.data.timestamp <= 0) continue;
        std::tm tmv{};
        localTime(a.data.timestamp, tmv);
        int y = tmv.tm_year + 1900;
        int mo = tmv.tm_mon + 1;
        int d = tmv.tm_mday;
        int h = tmv.tm_hour;
        tree[y][mo][d][h]++;
    }

    static const char* kMonths[] = {"", "January", "February", "March", "April", "May", "June",
                                    "July", "August", "September", "October", "November", "December"};

    // Descending years (newest first), matching newest-first list ordering.
    for (auto yIt = tree.rbegin(); yIt != tree.rend(); ++yIt) {
        int y = yIt->first;
        int yCount = 0;
        for (auto& mo : yIt->second)
            for (auto& d : mo.second)
                for (auto& h : d.second)
                    yCount += h.second;

        TreeNode yn;
        yn.year = y;
        yn.depth = 1;
        yn.label = std::to_string(y) + " (" + std::to_string(yCount) + ")";
        m_nodes.push_back(yn);

        for (auto moIt = yIt->second.rbegin(); moIt != yIt->second.rend(); ++moIt) {
            int mo = moIt->first;
            int moCount = 0;
            for (auto& d : moIt->second)
                for (auto& h : d.second)
                    moCount += h.second;

            TreeNode mn;
            mn.year = y; mn.month = mo;
            mn.depth = 2;
            mn.label = std::string(kMonths[mo >= 1 && mo <= 12 ? mo : 0]) +
                       " (" + std::to_string(moCount) + ")";
            m_nodes.push_back(mn);

            for (auto dIt = moIt->second.rbegin(); dIt != moIt->second.rend(); ++dIt) {
                int d = dIt->first;
                int dCount = 0;
                for (auto& h : dIt->second) dCount += h.second;

                TreeNode dn;
                dn.year = y; dn.month = mo; dn.day = d;
                dn.depth = 3;
                dn.label = std::to_string(d) + " (" + std::to_string(dCount) + ")";
                m_nodes.push_back(dn);

                for (auto hIt = dIt->second.rbegin(); hIt != dIt->second.rend(); ++hIt) {
                    int h = hIt->first;
                    TreeNode hn;
                    hn.year = y; hn.month = mo; hn.day = d; hn.hour = h;
                    hn.depth = 4;
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "%02d:00", h);
                    hn.label = std::string(buf) + " (" + std::to_string(hIt->second) + ")";
                    m_nodes.push_back(hn);
                }
            }
        }
    }
}

bool TreeModel::Matches(const ScannedActivity& a, const TreeNode& node) {
    if (node.isRoot) {
        return true;
    }

    if (!node.relDir.empty() || (node.year < 0 && node.month < 0)) {
        // Folder node: activity's dir must equal node.relDir or be a subdirectory.
        const std::string& d = a.relativeDir;
        if (d == node.relDir) return true;
        if (d.size() > node.relDir.size() &&
            d.compare(0, node.relDir.size(), node.relDir) == 0 &&
            d[node.relDir.size()] == '/') {
            return true;
        }
        return false;
    }

    // Time node.
    if (a.data.timestamp <= 0) return false;
    std::tm tmv{};
    localTime(a.data.timestamp, tmv);
    int y = tmv.tm_year + 1900;
    int mo = tmv.tm_mon + 1;
    int d = tmv.tm_mday;
    int h = tmv.tm_hour;

    if (node.year >= 0 && node.year != y) return false;
    if (node.month >= 0 && node.month != mo) return false;
    if (node.day >= 0 && node.day != d) return false;
    if (node.hour >= 0 && node.hour != h) return false;
    return true;
}

} // namespace garmin_shell
