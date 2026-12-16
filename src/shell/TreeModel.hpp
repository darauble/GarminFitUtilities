#pragma once

#include <string>
#include <vector>

#include "ActivityScanner.hpp"

namespace garmin_shell {

enum class TreeMode {
    Folder,  // directory hierarchy
    Time,    // Year / Month / Day / Hour hierarchy
};

// A visible row in the left-hand tree (already flattened with indentation depth).
struct TreeNode {
    std::string label;   // display text (already includes counts if desired)
    int depth = 0;       // indentation level
    bool expanded = true;

    // Filter this node represents. For Folder mode, relDir is the directory
    // (empty = all). For Time mode, the y/mo/d/h fields are set (-1 = unset).
    // isRoot marks the "All activities" node that clears filtering.
    bool isRoot = false;
    std::string relDir;
    int year = -1, month = -1, day = -1, hour = -1;
};

/**
 * Builds and holds the left-pane tree for both Folder and Time modes, mirroring
 * the GUI FileTreePanel semantics: selecting a folder filters the list to that
 * subtree; selecting a time node filters by that time range.
 */
class TreeModel {
public:
    void Rebuild(const std::vector<ScannedActivity>& activities, TreeMode mode);

    const std::vector<TreeNode>& Nodes() const { return m_nodes; }
    TreeMode Mode() const { return m_mode; }

    // Does an activity match the given tree node's filter?
    static bool Matches(const ScannedActivity& a, const TreeNode& node);

private:
    void BuildFolder(const std::vector<ScannedActivity>& activities);
    void BuildTime(const std::vector<ScannedActivity>& activities);

    std::vector<TreeNode> m_nodes;
    TreeMode m_mode = TreeMode::Folder;
};

} // namespace garmin_shell
