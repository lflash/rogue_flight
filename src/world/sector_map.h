#pragma once
#include <glm/glm.hpp>
#include <vector>

namespace world {

struct SectorNode {
    glm::vec2          map_pos;  // position in map-view space
    int                depth;    // column (0 = start, MAX_DEPTH-1 = final)
    bool               visited  = false;
    std::vector<int>   exits;    // indices of reachable next nodes
};

struct SectorMap {
    static constexpr int MAX_DEPTH = 5; // sectors per run

    std::vector<SectorNode> nodes;
    int current = 0;   // index of current node
    int selected = 0;  // index of highlighted choice (into available())

    static SectorMap generate(unsigned seed = 42);

    // Nodes reachable from current
    std::vector<int> available() const;

    // Advance to a node (call with an index from available())
    void advance(int node_idx);

    bool run_complete() const;

    // Enemies to spawn at the current node (scales with depth)
    int enemy_count() const;
};

} // namespace world
