#pragma once
#include <cmath>

struct Vec3 {
    float x = 0, y = 0, z = 0;

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
};

inline float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline Vec3 normalize(const Vec3& v) {
    float len = std::sqrt(dot(v, v));
    return len > 0 ? v * (1.0f / len) : Vec3{};
}

// Column-major 4x4, compatible with glLoadMatrixf.
struct Mat4 {
    float m[16] = {};
};

inline Mat4 mat4Identity() {
    Mat4 r;
    r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
    return r;
}

inline Mat4 mat4Perspective(float fovYRad, float aspect, float nearZ, float farZ) {
    Mat4 r = mat4Identity();
    float f = 1.0f / std::tan(fovYRad * 0.5f);
    r.m[0] = f / aspect;
    r.m[5] = f;
    r.m[10] = (farZ + nearZ) / (nearZ - farZ);
    r.m[11] = -1.0f;
    r.m[14] = 2.0f * farZ * nearZ / (nearZ - farZ);
    r.m[15] = 0.0f;
    return r;
}

// FPS view matrix. yaw=0 looks down -Z, positive pitch looks up.
inline Mat4 mat4FPSView(const Vec3& pos, float yaw, float pitch) {
    float cp = std::cos(pitch), sp = std::sin(pitch);
    float cy = std::cos(yaw), sy = std::sin(yaw);
    Vec3 fwd = {sy * cp, sp, -cy * cp};
    Vec3 right = normalize(cross(fwd, {0, 1, 0}));
    Vec3 up = cross(right, fwd);

    Mat4 r = mat4Identity();
    r.m[0] = right.x;  r.m[4] = right.y;  r.m[8] = right.z;  r.m[12] = -dot(right, pos);
    r.m[1] = up.x;     r.m[5] = up.y;     r.m[9] = up.z;     r.m[13] = -dot(up, pos);
    r.m[2] = -fwd.x;   r.m[6] = -fwd.y;   r.m[10] = -fwd.z;  r.m[14] = dot(fwd, pos);
    return r;
}
