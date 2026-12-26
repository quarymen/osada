#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <queue>
#include <vector>
#include "math.hpp"

namespace ze {

// One metre between nodes. The caller supplies obstacle tests expanded by the
// soldier's radius. Each bit in exits_ represents a traversable edge.
class SoldierNav {
    static constexpr int radius = 75;
    static constexpr int width = radius * 2 + 1;
    static constexpr int count = width * width;
    static constexpr int offsets[] = {1, -1, width, -width, width+1, -width-1, width-1, 1-width};
    std::vector<std::uint8_t> exits_;

    static int index(int x, int z) {
        return (z + radius) * width + x + radius;
    }

    static Vec3 point(int node) {
        return {float(node % width - radius), 0, float(node / width - radius)};
    }

    int nearest(Vec3 p) const {
        if (exits_.empty() || std::abs(p.x) > radius || std::abs(p.z) > radius) return -1;
        int x = std::lround(p.x), z = std::lround(p.z);
        if (exits_[index(x,z)]) return index(x,z);
        // A player can stand beside a wall or a vehicle, between free nodes.
        int best = -1;
        float distance = 4;
        for (int j = std::max(-radius,z-2); j <= std::min(radius,z+2); ++j) {
            for (int i = std::max(-radius,x-2); i <= std::min(radius,x+2); ++i) {
                if (!exits_[index(i,j)]) continue;
                float d = (p.x-i)*(p.x-i) + (p.z-j)*(p.z-j);
                if (d <= distance) {
                    distance = d;
                    best = index(i,j);
                }
            }
        }
        return best;
    }

public:
    template<class Walkable>
    void rebuild(Walkable walkable) {
        exits_.assign(count,0);
        std::vector<bool> free(count);
        for (int node = 0; node < count; ++node) {
            Vec3 p = point(node);
            free[node] = walkable(p.x,p.z);
        }
        // Test the midpoint as well, so a thin fence between two free nodes
        // blocks the crossing. Record each undirected edge once.
        for (int node = 0; node < count; ++node) {
            if (!free[node]) continue;
            Vec3 p = point(node);
            for (int dir : {0,2}) {
                if ((dir == 0 ? p.x : p.z) >= radius) continue;
                int next = node + offsets[dir];
                if (!free[next]) continue;
                Vec3 middle = (p + point(next)) * .5f;
                if (!walkable(middle.x,middle.z)) continue;
                exits_[node] |= 1 << dir;
                exits_[next] |= 1 << (dir+1);
            }
        }
        // Both diagonals share a midpoint. Require four clear sides as well
        // as a free centre, including when a narrow post sits inside a cell.
        for (int node = 0; node < count; ++node) {
            if ((exits_[node] & 5) != 5) continue;
            if (!(exits_[node+1] & 4) || !(exits_[node+width] & 1)) continue;
            Vec3 p = point(node);
            if (!walkable(p.x+.5f,p.z+.5f)) continue;
            exits_[node] |= 1 << 4;
            exits_[node+width+1] |= 1 << 5;
            exits_[node+1] |= 1 << 6;
            exits_[node+width] |= 1 << 7;
        }
    }

    bool open(float x, float z) const {
        if (exits_.empty() || std::abs(x) > radius || std::abs(z) > radius) return false;
        return exits_[index(std::lround(x),std::lround(z))] != 0;
    }

    std::vector<Vec3> path(Vec3 start, Vec3 goal) const {
        int source = nearest(start), target = nearest(goal);
        if (source < 0 || target < 0 || source == target) return {};
        struct Visit {
            int node, cost, estimate;
            bool operator<(const Visit& rhs) const {
                if (estimate != rhs.estimate) return estimate > rhs.estimate;
                return cost < rhs.cost;
            }
        };
        std::priority_queue<Visit> pending;
        std::vector<int> costs(count, count*14), previous(count,-1);
        costs[source] = 0;
        pending.push({source,0,0});
        while (!pending.empty()) {
            Visit current = pending.top();
            pending.pop();
            int node = current.node;
            if (costs[node] != current.cost) continue;
            if (node == target) {
                std::vector<Vec3> route;
                for (int n = target; n != source; n = previous[n]) route.push_back(point(n));
                std::reverse(route.begin(),route.end());
                return route;
            }
            auto visit = [&](int next, int distance) {
                int cost = current.cost + distance;
                if (cost >= costs[next]) return;
                costs[next] = cost;
                previous[next] = node;
                int dx = std::abs(next % width - target % width);
                int dz = std::abs(next / width - target / width);
                int estimate = 10*std::max(dx,dz) + 4*std::min(dx,dz);
                pending.push({next,cost,cost+estimate});
            };
            for (int dir = 0; dir < 8; ++dir) {
                if (exits_[node] & (1 << dir)) visit(node+offsets[dir],dir < 4 ? 10 : 14);
            }
        }
        return {};
    }
};

} // namespace ze
