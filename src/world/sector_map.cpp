#include "sector_map.h"
#include <random>
#include <algorithm>

namespace world {

SectorMap SectorMap::generate(unsigned seed) {
    // Layout: MAX_DEPTH columns, 2 nodes each, evenly spaced.
    // Each node connects to 1-2 nodes in the next column.
    // Column 0 has one start node at center.
    std::mt19937 rng(seed);

    SectorMap m;

    // Column 0: single start node
    {
        SectorNode n;
        n.depth   = 0;
        n.map_pos = {-8.f, 0.f};
        n.visited = true;
        m.nodes.push_back(n);
    }

    // Columns 1 .. MAX_DEPTH-1: two nodes each
    for (int d = 1; d < MAX_DEPTH; ++d) {
        float x = -8.f + d * 4.f;
        for (int row = 0; row < 2; ++row) {
            SectorNode n;
            n.depth   = d;
            n.map_pos = {x, row == 0 ? -2.5f : 2.5f};
            m.nodes.push_back(n);
        }
    }

    // Build exits: each node gets 1-2 exits into the next column's nodes
    for (int i = 0; i < (int)m.nodes.size(); ++i) {
        int d = m.nodes[i].depth;
        if (d >= MAX_DEPTH - 1) continue;

        // Indices of nodes in next column
        std::vector<int> next;
        for (int j = 0; j < (int)m.nodes.size(); ++j)
            if (m.nodes[j].depth == d + 1) next.push_back(j);

        // Always connect to one, sometimes both
        std::shuffle(next.begin(), next.end(), rng);
        m.nodes[i].exits.push_back(next[0]);
        if (next.size() > 1 && rng() % 2)
            m.nodes[i].exits.push_back(next[1]);
    }

    m.current  = 0;
    m.selected = 0;
    return m;
}

std::vector<int> SectorMap::available() const {
    return nodes[current].exits;
}

void SectorMap::advance(int node_idx) {
    current = node_idx;
    nodes[current].visited = true;
    selected = 0;
}

bool SectorMap::run_complete() const {
    return nodes[current].depth >= MAX_DEPTH - 1;
}

int SectorMap::enemy_count() const {
    int d = nodes[current].depth;
    if (d == 0) return 1;
    if (d <= 2) return 2;
    return 3;
}

} // namespace world
