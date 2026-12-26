#pragma once
#include <array>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace ze {

// Загрузка Wavefront OBJ (v / vt / vn / f, n-угольники треангулируются
// веером) в interleaved-меш движка: pos(3) normal(3) uv(2), GL_TRIANGLES.
// Если нормалей в файле нет — считаются плоские, по треугольникам.
// normalizeLen > 0: модель равномерно масштабируется до заданной длины
// по самой длинной оси. yawDeg поворачивает модель вокруг Y.
// centerXZonly=true: центрирует только по X/Z, минимум Y остаётся в нуле
// (ставим модель на землю, а не в центр — для деревьев и т.п.).
// noYOffset=true: Y вообще не сдвигает (крона дерева привязана к стволу).
inline bool loadOBJ(const std::string& path, Mesh& mesh,
                    float normalizeLen = 0.0f, float yawDeg = 0.0f,
                    bool centerXZonly = false, bool noYOffset = false) {
    std::ifstream in(path);
    if (!in) return false;
    std::vector<float> P, N, T;
    std::vector<std::array<int, 3>> F; // по 3 угла на треугольник: v, vt, vn (0-based/-1)
    mesh.clear();
    mesh.mode = GL_TRIANGLES;

    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        if (tag == "v" || tag == "vn") {
            float x = 0, y = 0, z = 0;
            ss >> x >> y >> z;
            auto& dst = tag == "v" ? P : N;
            dst.insert(dst.end(), {x, y, z});
        } else if (tag == "vt") {
            float u = 0, v = 0;
            ss >> u >> v;
            T.insert(T.end(), {u, v});
        } else if (tag == "f") {
            std::vector<std::array<int, 3>> poly;
            std::string tok;
            while (ss >> tok) {
                size_t s1 = tok.find('/'), s2 = s1 == std::string::npos
                    ? std::string::npos : tok.find('/', s1 + 1);
                std::string a = tok.substr(0, s1);
                std::string b = s1 == std::string::npos ? "" : tok.substr(s1 + 1, s2 - s1 - 1);
                std::string c = s2 == std::string::npos ? "" : tok.substr(s2 + 1);
                poly.push_back({std::atoi(a.c_str()) - 1,
                                b.empty() ? -1 : std::atoi(b.c_str()) - 1,
                                c.empty() ? -1 : std::atoi(c.c_str()) - 1});
            }
            for (size_t i = 1; i + 1 < poly.size(); i++) { // веерная триангуляция
                F.push_back(poly[0]);
                F.push_back(poly[i]);
                F.push_back(poly[i + 1]);
            }
        }
    }
    if (F.empty()) return false;

    const float a = yawDeg * 3.14159265f / 180.0f;
    const float ca = std::cos(a), sa = std::sin(a);
    auto rot = [&](float x, float, float z) {
        return std::make_pair(x * ca + z * sa, -x * sa + z * ca); // x', z'
    };

    // Ограничивающий объём (после поворота) для центровки и масштаба.
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (size_t i = 0; i < P.size(); i += 3) {
        auto [x, z] = rot(P[i], P[i + 1], P[i + 2]);
        float p[3] = {x, P[i + 1], z};
        for (int k = 0; k < 3; k++) {
            if (p[k] < lo[k]) lo[k] = p[k];
            if (p[k] > hi[k]) hi[k] = p[k];
        }
    }
    float scale = 1.0f, off[3] = {0, 0, 0};
    if (normalizeLen > 0) {
        float maxDim = 0;
        for (int k = 0; k < 3; k++) maxDim = std::max(maxDim, hi[k] - lo[k]);
        if (maxDim <= 0) return false;
        scale = normalizeLen / maxDim;
        off[0] = (lo[0] + hi[0]) / 2;
        off[1] = noYOffset ? 0.0f : (centerXZonly ? lo[1] : (lo[1] + hi[1]) / 2);
        off[2] = (lo[2] + hi[2]) / 2;
    }

    auto flatNormal = [&](int i0, int i1, int i2) {
        float ax = P[i1 * 3] - P[i0 * 3], ay = P[i1 * 3 + 1] - P[i0 * 3 + 1], az = P[i1 * 3 + 2] - P[i0 * 3 + 2];
        float bx = P[i2 * 3] - P[i0 * 3], by = P[i2 * 3 + 1] - P[i0 * 3 + 1], bz = P[i2 * 3 + 2] - P[i0 * 3 + 2];
        float nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
        float len = std::sqrt(nx * nx + ny * ny + nz * nz) + 1e-12f;
        mesh.v.insert(mesh.v.end(), {nx / len, ny / len, nz / len});
    };

    for (size_t t = 0; t < F.size(); t += 3) {
        for (int k = 0; k < 3; k++) {
            const auto& c = F[t + k];
            int vi = c[0], ti = c[1], ni = c[2];
            if (vi < 0 || (size_t)vi * 3 + 2 >= P.size()) { mesh.v.clear(); return false; }
            auto [x, z] = rot(P[vi * 3], P[vi * 3 + 1], P[vi * 3 + 2]);
            mesh.v.push_back((x - off[0]) * scale);
            mesh.v.push_back((P[vi * 3 + 1] - off[1]) * scale);
            mesh.v.push_back((z - off[2]) * scale);
            if (ni >= 0 && (size_t)ni * 3 + 2 < N.size()) {
                auto [nx, nz2] = rot(N[ni * 3], N[ni * 3 + 1], N[ni * 3 + 2]);
                mesh.v.insert(mesh.v.end(), {nx, N[ni * 3 + 1], nz2});
            } else {
                flatNormal(F[t][0], F[t + 1][0], F[t + 2][0]);
            }
            if (ti >= 0 && (size_t)ti * 2 + 1 < T.size())
                mesh.v.insert(mesh.v.end(), {T[ti * 2], T[ti * 2 + 1]});
            else
                mesh.v.insert(mesh.v.end(), {0, 0});
        }
    }
    return mesh.vertexCount() > 0;
}

} // namespace ze
