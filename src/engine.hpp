#pragma once
#ifdef __APPLE__
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#else
#ifndef _WIN32
#define GL_GLEXT_PROTOTYPES
#endif
#include <SDL_opengl.h>
#endif
#include <cstdlib>
#include <algorithm>
#include <deque>
#include <map>
#include <unordered_map>
#include <string>
#include <vector>
#include "entity.hpp"
#include "event.hpp"
#include "math.hpp"
#include "platform.hpp"
#include "texture.hpp"
#include "lua_host.hpp"
#include "scene.hpp"
#include "module.hpp"
#include "materials.hpp"

namespace ze {

// Static axis-aligned box. Center position, full size.
struct Box {
    Vec3 pos, size;
    int skin = 0;
    bool collides = true;
};

// Interleaved vertex data: pos(3) normal(3) uv(2).
struct Mesh {
    std::vector<float> v;
    GLenum mode = GL_QUADS;
    void clear() { v.clear(); }
    int vertexCount() const { return (int)v.size() / 8; }
};

// Appends an axis-aligned box to a mesh. worldUV=true tiles by world coords.
inline void appendBox(Mesh& mesh, const Vec3& c, const Vec3& s, float uvScale, bool worldUV) {
    const float x0 = c.x - s.x / 2, x1 = c.x + s.x / 2;
    const float y0 = c.y - s.y / 2, y1 = c.y + s.y / 2;
    const float z0 = c.z - s.z / 2, z1 = c.z + s.z / 2;
    struct Face { Vec3 n; Vec3 p[4]; };
    const Face faces[6] = {
        {{0, 0, 1},  {{x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}}},
        {{0, 0, -1}, {{x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}}},
        {{1, 0, 0},  {{x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}}},
        {{-1, 0, 0}, {{x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}}},
        {{0, 1, 0},  {{x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0}, {x0, y1, z0}}},
        {{0, -1, 0}, {{x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}}},
    };
    for (const Face& f : faces) {
        // Planar axes of the face: u from the horizontal-ish axis, v vertical.
        const bool ny = std::fabs(f.n.y) > 0.5f;
        const bool nx = std::fabs(f.n.x) > 0.5f;
        for (int i = 0; i < 4; i++) {
            const Vec3& p = f.p[i];
            float u = nx ? p.z : p.x;
            float v = ny ? p.z : p.y;
            if (worldUV) {
                u *= uvScale;
                v *= uvScale;
            } else {
                float u0 = nx ? z0 : x0;
                float us = nx ? s.z : s.x;
                float v0 = ny ? z0 : y0;
                float vs = ny ? s.z : s.y;
                u = (u - u0) / us * uvScale;
                v = (v - v0) / vs * uvScale;
            }
            mesh.v.insert(mesh.v.end(), {p.x, p.y, p.z, f.n.x, f.n.y, f.n.z, u, v});
        }
    }
}

} // namespace ze

#include "model.hpp" // ze::loadOBJ — после определения Mesh
#include "character.hpp"
#include "tank.hpp"
#include "launcher.hpp"
#include "destruction.hpp"
#include "equipment.hpp"
#include "field_gun.hpp"
#include "soldier.hpp"
#include "soldier_nav.hpp"
#include "soldier_model.hpp"

namespace ze {

class Engine : public IScene {
private:
    struct Player;
public:
    void enableReinforcements() { reinforcements=true; }
    void addSoldier(float x,float z,float patrolX,float patrolZ,Soldier::Role role=Soldier::Role::Assault) {
        Soldier soldier;
        soldier.role=role;
        soldier.hasGrenade=role==Soldier::Role::Assault;
        soldier.feet={x,groundY(x,z)+.035f,z};
        soldier.patrol[0]=soldier.feet;
        soldier.patrol[1]={patrolX,groundY(patrolX,patrolZ),patrolZ};
        soldier.seed=7319+unsigned(soldiers_.size())*1949;
        soldier.direction=soldiers_.size()%2 ? -1 : 1;
        soldier.grenadeDelay=1.2f+soldier.random()*2.f;
        soldier.sightTimer=.22f*soldier.random();
        soldier.yaw=std::atan2(patrolX-x,z-patrolZ);
        soldiers_.push_back(std::move(soldier));
    }

    void placeEquipment() {
        equipmentModels_.build();
        pickups_.push_back({{Item::Pistol,12,36},{-.85f,0,-39.8f},.6f});
        pickups_.push_back({{Item::Shotgun,6,24},{-1.6f,0,-39.2f},1.3f});
    }

    // Дроп предмета в мир во время игры (плагины, Шаг 7).
    void addPickup(const Equipment& item, Vec3 pos, float yaw) {
        pickups_.push_back({item, pos, yaw});
    }

    void placeFieldGuns() {
        guns_.push_back({{8,groundY(8,-50.2f)+.18f,-50.2f},0,100,200,false});
        guns_.push_back({{9,groundY(9,8)+.035f,8},0,6,0,true});
    }

    void placeLauncher(float x,float z) {
        launcher_.present=true;
        launcher_.pos={x,groundY(x,z)+.035f,z};
        launcher_.target={0,0,-13};
        launcher_.heading=Launcher::pi;
        launcher_.yaw=Launcher::pi;
    }
    void setPreviewMode(bool enabled) { previewMode_ = enabled; }

    // Шаг 1: скриптовый хост. Через него (шаг 2+) грузятся уровни и плагины.
    LuaHost& luaHost() { return luaHost_; }

    // Шаг 4: очередь событий для плагинов. emit внутри движка, drain — снаружи.
    void emitEvent(const GameEvent& ev) { eventQueue_.push_back(ev); }
    bool pollEvent(GameEvent* out) {
        if (eventQueue_.empty()) return false;
        *out = eventQueue_.front();
        eventQueue_.pop_front();
        return true;
    }

    // Шаг 5: модули геймплея. Тик вызывается в конце update() — порядок и
    // поведение движка без модулей не меняется.
    template <class M, class... Args>
    M& addModule(Args&&... args) {
        auto m = std::make_unique<M>(std::forward<Args>(args)...);
        M& ref = *m;
        modules_.push_back(std::move(m));
        return ref;
    }
    int moduleCount() const { return (int)modules_.size(); }
    void placeTank(float x, float z, float degrees) {
        tank_.present=true;
        tank_.pos={x,groundY(x,z)+.035f,z};
        tank_.heading=tank_.yaw=degrees*Tank::pi/180;
        Image paint=makeNoiseSkin(512,96,102,72,21,146);
        unsigned seed=907;
        for (int i=0;i<115;i++) {
            int x0=skinRand(seed)%512, y0=skinRand(seed)%512;
            int rx=15+skinRand(seed)%76, ry=7+skinRand(seed)%26;
            int tint=i%2 ? -25 : 16;
            for (int y=-ry;y<=ry;y++) for (int x=-rx;x<=rx;x++) {
                if (x*x/(float)(rx*rx)+y*y/(float)(ry*ry)>1) continue;
                int p=4*(((y+y0+512)%512)*512+(x+x0+512)%512);
                for (int k=0;k<3;k++) paint.px[p+k]=std::clamp(paint.px[p+k]+tint,0,255);
            }
        }
        addSkin("armor",paint);
        addSkin("track",makeNoiseSkin(256,67,61,51,30,192));
        addSkin("tank_trim",makeNoiseSkin(256,65,68,58,18,914));
        addSkin("stencil",makeNoiseSkin(64,186,177,142,8,157));
    }
    void setThirdPerson(bool enabled) { thirdPerson_ = enabled; }
    bool loadAvatarWeaponOBJ(const std::string& path) {
        return loadOBJ(path, avatarGun_, 0.94f);
    }
    // Positions are world-space feet; yaw is in degrees, matching setSpawn.
    // Network code can update or remove actors without rebaking the map.
    void setRemoteAvatar(int id, const Vec3& feet, float yawDeg, float gait=0.0f) {
        remoteAvatars_[id]={feet,yawDeg,gait};
    }
    void removeRemoteAvatar(int id) { remoteAvatars_.erase(id); }
    // --- Skins -----------------------------------------------------------------
    // alphaTest=true включает альфа-отсев (листва на карточках): непрозрачны
    // только пиксели с alpha > 0.4, грани карточек не отсекаются.
    int addSkin(const std::string& name, const Image& img, float uvScale = 0.25f,
                bool alphaTest = false, const Image* surface = nullptr) {
        skins_.push_back(uploadTexture(img));
        Material material;
        if (shader_.init()) {
            if (name=="gunmetal" || name=="tank_trim" || name=="track") material.metal=.62f;
            if (name=="metal") material.metal=.42f;
            if (name=="gold") material.metal=.85f;
            if (name=="roof_sheet" || name=="brick") material.relief=.72f;
            if (name=="dirt" || name=="grass") {
                material.relief=.86f;
                material.variation=1.1f;
            }
            if (surface) {
                material.surface=uploadTexture(*surface);
            } else if (alphaTest || name=="sky" || name=="glass") {
                material.surface=uploadTexture({1,1,false,{128,128,220,255}});
            } else {
                float roughness=material.metal>0 ? .43f : name=="armor" ? .62f : .82f;
                material.surface=uploadTexture(surfaceFromColor(img,roughness,.9f));
            }
        }
        materials_.push_back(material);
        skinUv_.push_back(uvScale);
        alphaSkin_.push_back(alphaTest ? 1 : 0);
        skinNames_[name] = (int)skins_.size() - 1;
        return (int)skins_.size() - 1;
    }

    bool addSkinFromFile(const std::string& name, const std::string& path, float uvScale = 0.25f,
                         bool alphaTest = false) {
        Image img;
        if (!loadTGA(path, img)) return false;
        addSkin(name, img, uvScale, alphaTest);
        return true;
    }

    int skinId(const std::string& name) const override {
        auto it = skinNames_.find(name);
        return it == skinNames_.end() ? -1 : it->second;
    }

    // --- World -----------------------------------------------------------------
    void beginHouse(Vec3 base,float width,float depth,float height) override {
        houses_.emplace_back(base,width,depth,height);
        building_=&houses_.back();
    }
    void addFoundation(Vec3 center,Vec3 size) override {
        int skin=skinId("concrete");
        if (skin>=0) boxes_.push_back({center,size,skin,false});
    }
    void addStep(Vec3 center, Vec3 size) override {
        int skin=skinId("concrete");
        if (!building_ || skin<0) return;
        building_->pieces.push_back({{center,size,skin,false},{}});
        building_->pieces.back().step=true;
    }
    void endHouse() override {
        building_->rebuild(skinUv_,skinId("brick"));
        building_=nullptr;
    }
    void setRoofSide(int side) override { roofSide_=side; }
    void addRoofSheet(Vec3 eave, Vec3 ridge, float width, int panel) override;

    void addBox(const Vec3& center, const Vec3& size, const std::string& skin, bool collides = true) override {
        int id = skinId(skin);
        if (id < 0) return;
        if (building_) {
            Box box{center,size,id,collides};
            if (collides) building_->addWall(box);
            else building_->pieces.push_back({box,{},false,false,roofSide_!=0,false,roofSide_});
            return;
        }
        boxes_.push_back({center, size, id, collides});
        if (collides) colliders_.push_back({center, size, id, true});
    }

    void addCollider(const Vec3& center, const Vec3& size) override {
        colliders_.push_back({center, size, -1, true});
    }

    // A single, two-sided glass sheet. Kept out of the opaque batch so the
    // scene behind the window is drawn before alpha blending.
    void addGlassPane(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d) override {
        if (glassSkin_ < 0) glassSkin_ = skinId("glass");
        if (glassSkin_ < 0) return;
        Mesh pane;
        Mesh& target=building_ ? pane : glass_;
        target.mode=GL_TRIANGLES;
        Vec3 u = b-a, v = d-a;
        Vec3 n = normalize(cross(u,v));
        float us = std::sqrt(dot(u,u)) * skinUv_[glassSkin_];
        float vs = std::sqrt(dot(v,v)) * skinUv_[glassSkin_];
        auto emit = [&](const Vec3& p, float tu, float tv) {
            target.v.insert(target.v.end(), {p.x,p.y,p.z,n.x,n.y,n.z,tu,tv});
        };
        emit(a,0,0); emit(b,us,0); emit(c,us,vs);
        emit(a,0,0); emit(c,us,vs); emit(d,0,vs);
        if (building_) building_->addSurface(std::move(pane),glassSkin_,true,0);
    }

    // Two-sided decorative polygon. UVs follow the two edges from a, so roofs,
    // broken boards and ground patches can use the same tiled materials as boxes.
    void addQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                 const std::string& skin) override {
        int id = skinId(skin);
        if (id < 0) return;
        if (detail_.size() < skins_.size()) detail_.resize(skins_.size());
        Mesh surface;
        Mesh& target=building_ ? surface : detail_[id];
        target.mode=GL_TRIANGLES;
        Vec3 u = b - a, v = d - a;
        Vec3 n = normalize(Vec3{u.y*v.z-u.z*v.y, u.z*v.x-u.x*v.z, u.x*v.y-u.y*v.x});
        float us = std::sqrt(u.x*u.x + u.y*u.y + u.z*u.z) * skinUv_[id];
        float vs = std::sqrt(v.x*v.x + v.y*v.y + v.z*v.z) * skinUv_[id];
        auto emit = [&](const Vec3& p, float tu, float tv) {
            target.v.insert(target.v.end(), {p.x,p.y,p.z,n.x,n.y,n.z,tu,tv});
        };
        emit(a,0,0); emit(b,us,0); emit(c,us,vs);
        emit(a,0,0); emit(c,us,vs); emit(d,0,vs);
        n = n * -1.0f;
        emit(c,us,vs); emit(b,us,0); emit(a,0,0);
        emit(d,0,vs); emit(c,us,vs); emit(a,0,0);
        if (building_) building_->addSurface(std::move(surface),id,false,roofSide_);
    }

    void addTriangle(const Vec3& a, const Vec3& b, const Vec3& c, const std::string& skin) override {
        int id = skinId(skin);
        if (id < 0) return;
        if (detail_.size() < skins_.size()) detail_.resize(skins_.size());
        Mesh surface;
        Mesh& target=building_ ? surface : detail_[id];
        target.mode=GL_TRIANGLES;
        Vec3 u = b-a, v = c-a;
        Vec3 n = normalize(Vec3{u.y*v.z-u.z*v.y, u.z*v.x-u.x*v.z, u.x*v.y-u.y*v.x});
        float s = skinUv_[id];
        auto emit = [&](const Vec3& p, const Vec3& normal, float tu, float tv) {
            target.v.insert(target.v.end(), {p.x,p.y,p.z,normal.x,normal.y,normal.z,tu,tv});
        };
        emit(a,n,0,0); emit(b,n,std::sqrt(u.x*u.x+u.y*u.y+u.z*u.z)*s,0);
        emit(c,n,std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z)*s,s);
        n = n * -1.0f;
        emit(c,n,std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z)*s,s);
        emit(b,n,std::sqrt(u.x*u.x+u.y*u.y+u.z*u.z)*s,0); emit(a,n,0,0);
        if (building_) building_->addSurface(std::move(surface),id,false,roofSide_);
    }

    // Cylinder along X, useful for wheels, drums and pipe ends.
    void addCylinderX(const Vec3& center, float radius, float width, int sides,
                      const std::string& sideSkin, const std::string& capSkin) override {
        if (sides < 3) return;
        const float pi = 3.14159265359f;
        for (int i=0; i<sides; i++) {
            float a0=2*pi*i/sides, a1=2*pi*(i+1)/sides;
            Vec3 l0{center.x-width/2,center.y+radius*std::cos(a0),center.z+radius*std::sin(a0)};
            Vec3 r0{center.x+width/2,l0.y,l0.z};
            Vec3 l1{center.x-width/2,center.y+radius*std::cos(a1),center.z+radius*std::sin(a1)};
            Vec3 r1{center.x+width/2,l1.y,l1.z};
            addQuad(l0,r0,r1,l1,sideSkin);
            addTriangle({center.x-width/2,center.y,center.z},l1,l0,capSkin);
            addTriangle({center.x+width/2,center.y,center.z},r0,r1,capSkin);
        }
    }

    // Ground-conforming translucent contact shadow, drawn after the terrain.
    void addGroundShadow(float x, float z, float rx, float rz) override {
        const int N=16;
        const float pi=3.14159265359f;
        auto point = [&](float angle, float scale) {
            float px=x+rx*scale*std::cos(angle), pz=z+rz*scale*std::sin(angle);
            return Vec3{px,groundY(px,pz)+0.055f,pz};
        };
        auto emit = [&](Mesh& m, const Vec3& a, const Vec3& b, const Vec3& c) {
            for (const Vec3& p : {a,b,c})
                m.v.insert(m.v.end(),{p.x,p.y,p.z,0,1,0,0,0});
        };
        shadowCore_.mode=shadowEdge_.mode=GL_TRIANGLES;
        for (int i=0; i<N; i++) {
            float a0=2*pi*i/N,a1=2*pi*(i+1)/N;
            Vec3 center=point(0,0), inner0=point(a0,0.68f), inner1=point(a1,0.68f);
            Vec3 outer0=point(a0,1.0f),outer1=point(a1,1.0f);
            emit(shadowCore_,center,inner0,inner1);
            emit(shadowEdge_,inner0,outer0,outer1);
            emit(shadowEdge_,inner0,outer1,inner1);
        }
    }

    // --- Террейн ----------------------------------------------------------------
    // Холмистый ландшафт из value-noise: центр (деревня) ровный, дальше холмы.
    // Высоты сохраняются в сетку — физика и расстановка спрашивают groundY.
    void addTerrain(float halfSize, int cells, const std::string& skin, unsigned seed) {
        terrainHalf_ = halfSize;
        terrainCells_ = cells;
        terrainSkin_ = skinId(skin);
        const int N = cells + 1;
        heightmap_.assign(N * N, 0.0f);
        unsigned st = seed * 2654435761u + 17;
        int coarse = std::max(4, cells / 6);
        std::vector<float> c1((coarse + 1) * (coarse + 1)), c2(N * N);
        for (auto& v : c1) v = (float)(skinRand(st) % 1000) / 999.0f;
        for (auto& v : c2) v = (float)(skinRand(st) % 1000) / 999.0f;

        auto sample = [](const std::vector<float>& g, int n, float u, float w) {
            float gx = std::min(std::max(u, 0.0f), 1.0f) * n;
            float gz = std::min(std::max(w, 0.0f), 1.0f) * n;
            int x0 = (int)gx, z0 = (int)gz;
            if (x0 >= n) x0 = n - 1;
            if (z0 >= n) z0 = n - 1;
            float fx = gx - x0, fz = gz - z0;
            const float* a = &g[z0 * (n + 1) + x0];
            int r = n + 1;
            return (a[0] * (1 - fx) + a[1] * fx) * (1 - fz) +
                   (a[r] * (1 - fx) + a[r + 1] * fx) * fz;
        };

        for (int j = 0; j < N; j++) {
            for (int i = 0; i < N; i++) {
                float u = (float)i / cells, w = (float)j / cells;
                float x = -halfSize + u * 2 * halfSize;
                float z = -halfSize + w * 2 * halfSize;
                float h = 12.0f * (sample(c1, coarse, u, w) - 0.5f) +
                          3.0f * (sample(c2, cells, u, w) - 0.5f);
                float r = std::sqrt(x * x + z * z); // деревня в центре — ровно
                float f = std::min(std::max((r - 45.0f) / 55.0f, 0.0f), 1.0f);
                h *= f * f * (3.0f - 2.0f * f);
                heightmap_[j * N + i] = h;
            }
        }

        terrain_.clear();
        terrain_.mode = GL_QUADS;
        auto hmAt = [&](int i, int j) {
            i = std::min(std::max(i, 0), cells);
            j = std::min(std::max(j, 0), cells);
            return heightmap_[j * N + i];
        };
        auto emitVert = [&](int i, int j) {
            float x = -halfSize + (float)i / cells * 2 * halfSize;
            float z = -halfSize + (float)j / cells * 2 * halfSize;
            float e = 2.0f * halfSize / cells;
            Vec3 nrm = normalize(Vec3{(hmAt(i - 1, j) - hmAt(i + 1, j)) / (2 * e), 1,
                                      (hmAt(i, j - 1) - hmAt(i, j + 1)) / (2 * e)});
            terrain_.v.insert(terrain_.v.end(),
                {x, hmAt(i, j), z, nrm.x, nrm.y, nrm.z, x * 0.33f, z * 0.33f});
        };
        for (int j = 0; j < cells; j++)
            for (int i = 0; i < cells; i++) {
                emitVert(i, j); emitVert(i, j + 1); emitVert(i + 1, j + 1); emitVert(i + 1, j);
            }
    }

    // Высота земли в точке (билинейная выборка). Без террейна — 0.
    float groundY(float x, float z) const override {
        float elevation=baseGround(x,z);
        float change=digOffset(x,z);
        for (const auto& crater : craters_) change+=crater.displacement(x,z);
        return elevation+std::max(-1.5f,change);
    }

    // The foundation and porch are support surfaces for walkers. Their
    // visible top is above the terrain used by the vehicle suspension.
    float walkingHeight(float x,float z) const {
        float y=groundY(x,z);
        for (const auto& house : houses_) {
            float dx=std::abs(x-house.center.x), dz=z-house.center.z;
            if (dx<house.width*.5f-.35f && std::abs(dz)<house.depth*.5f-.35f)
                return std::max(y,house.center.y+.18f);
            if (dx>1.5f || dz>0 || dz<-house.depth*.5f-2.4f) continue;
            for (const auto& step : house.steps)
                if (std::abs(x-step.pos.x)<step.size.x*.5f && std::abs(z-step.pos.z)<step.size.z*.5f)
                    y=std::max(y,step.pos.y+step.size.y*.5f);
        }
        return y;
    }

    float baseGround(float x, float z) const {
        if (heightmap_.empty()) return 0.0f;
        float u = (x + terrainHalf_) / (2 * terrainHalf_) * terrainCells_;
        float w = (z + terrainHalf_) / (2 * terrainHalf_) * terrainCells_;
        if (u < 0 || w < 0 || u >= terrainCells_ || w >= terrainCells_) return 0.0f;
        int i = (int)u, j = (int)w;
        float fx = u - i, fz = w - j;
        const int N = terrainCells_ + 1;
        const float* a = &heightmap_[j * N + i];
        return (a[0] * (1 - fx) + a[1] * fx) * (1 - fz) +
               (a[N] * (1 - fx) + a[N + 1] * fx) * fz;
    }

    void addGroundCover();
    // Road strips are sampled at the same spacing as the crater tiles.
    void addRoads() {
        roads_.clear();
        roads_.mode=GL_QUADS;
        auto vertex=[&](float x,float z) {
            float y=groundY(x,z)+.035f;
            roads_.v.insert(roads_.v.end(),{x,y,z,0,1,0,x*.4f,z*.4f});
        };
        for (int i=-248;i<248;i++) {
            float a=i*.39f,b=(i+1)*.39f;
            float w0=roadHalfWidth(a),w1=roadHalfWidth(b);
            for (int k=0;k<16;k++) {
                float u=k/8.f-1,v=(k+1)/8.f-1;
                vertex(u*w0,a); vertex(u*w1,b); vertex(v*w1,b); vertex(v*w0,a);
                if (std::abs(a)>2.7f) {
                    vertex(a,u*w0); vertex(a,v*w0); vertex(b,v*w1); vertex(b,u*w1);
                }
            }
        }
    }

    void craterAt(Vec3 center,bool rocket) {
        if (heightmap_.empty()) return;
        Crater crater{center,rocket ? 3.25f : 2.15f,rocket ? .95f : .63f};
        craters_.push_back(crater);
        refreshGround(center,crater.radius);
    }

    void refreshGround(Vec3 center,float radius) {
        clearGroundCover(center,radius);
        float step=2*terrainHalf_/terrainCells_;
        auto index=[&](float x) {
            return std::clamp((int)std::floor((x+terrainHalf_)/step),0,terrainCells_-1);
        };
        for (int j=index(center.z-radius);j<=index(center.z+radius);j++) {
            for (int i=index(center.x-radius);i<=index(center.x+radius);i++) {
                int tile=j*terrainCells_+i;
                Mesh& mesh=craterTiles_[tile];
                mesh.clear();
                Mesh& soil=soilTiles_[tile];
                soil.clear();
                // The old coarse quad is replaced by a finely sampled patch.
                float* old=terrain_.v.data()+tile*32;
                for (int k=1;k<4;k++) std::copy_n(old,8,old+k*8);
                auto vertex=[&](Mesh& target,int a,int b) {
                    float x=(i+a/16.f)*step-terrainHalf_,z=(j+b/16.f)*step-terrainHalf_;
                    float y=groundY(x,z);
                    Vec3 normal=normalize({groundY(x-.1f,z)-groundY(x+.1f,z),.2f,
                                           groundY(x,z-.1f)-groundY(x,z+.1f)});
                    float uv=(&target==&soil) ? .4f : .33f;
                    target.v.insert(target.v.end(),{x,y,z,normal.x,normal.y,normal.z,x*uv,z*uv});
                };
                for (int b=0;b<16;b++) for (int a=0;a<16;a++) {
                    int gx=i*16+a, gz=j*16+b;
                    bool exposed=dug(gx,gz) || dug(gx+1,gz) || dug(gx,gz+1) || dug(gx+1,gz+1);
                    float x=(i+(a+.5f)/16)*step-terrainHalf_, z=(j+(b+.5f)/16)*step-terrainHalf_;
                    bool road=roads_.vertexCount() &&
                        ((std::abs(z)<97 && std::abs(x)<roadHalfWidth(z)) ||
                         (std::abs(x)<97 && std::abs(z)<roadHalfWidth(x)));
                    Mesh& target=exposed || road ? soil : mesh;
                    vertex(target,a,b); vertex(target,a,b+1);
                    vertex(target,a+1,b+1); vertex(target,a+1,b);
                }
            }
        }
        for (size_t i=0;i<roads_.v.size();i+=32) {
            float x=roads_.v[i], z=roads_.v[i+2];
            if (std::abs(x-center.x)>radius+.8f || std::abs(z-center.z)>radius+.8f) continue;
            // Remove the coarse road overlay at a cut, exposing the finer soil mesh.
            bool cut=false;
            for (size_t k=i;k<i+32;k+=8) {
                if (digOffset(roads_.v[k],roads_.v[k+2])<0) cut=true;
            }
            if (cut) {
                for (int k=1;k<4;k++) std::copy_n(roads_.v.data()+i,8,roads_.v.data()+i+k*8);
                continue;
            }
            for (size_t k=i;k<i+32;k+=8) {
                x=roads_.v[k]; z=roads_.v[k+2];
                roads_.v[k+1]=groundY(x,z)+.035f;
                Vec3 n=normalize({groundY(x-.1f,z)-groundY(x+.1f,z),.2f,groundY(x,z-.1f)-groundY(x,z+.1f)});
                roads_.v[k+3]=n.x; roads_.v[k+4]=n.y; roads_.v[k+5]=n.z;
            }
        }
        for (auto& piece : debris_) {
            if (piece.settled && std::hypot(piece.pos.x-center.x,piece.pos.z-center.z)<radius)
                piece.settled=false;
        }
    }

    // --- Модели (деревья и прочее OBJ) --------------------------------------------
    // Загружает OBJ и нормирует по высоте (targetHeight, метры).
    // noYOffset — не сдвигать по Y (крона дерева ставится тем же origin'ом, что и ствол).
    int loadModel(const std::string& path, float targetHeight, float yawDeg = 0.0f,
                  bool noYOffset = false) {
        Mesh m;
        if (!loadOBJ(path, m, targetHeight, yawDeg, /*centerXZonly=*/true, noYOffset)) return -1;
        models_.push_back(std::move(m));
        return (int)models_.size() - 1;
    }

    // Ставит экземпляр: pos — точка основания на земле, scale/yaw — вариация.
    void placeModel(int id, const std::string& skin, const Vec3& pos, float scale, float yawDeg) {
        if (id < 0) return;
        int sid = skinId(skin);
        if (sid < 0) return;
        modelInst_.push_back({id, sid, pos, scale, yawDeg});
    }

    void addFenceSection(Vec3 base, bool alongX, float step, float height, const char* material) {
        int skin=skinId(material);
        if (skin<0) return;
        Vec3 span=alongX ? Vec3{step,.09f,.09f} : Vec3{.09f,.09f,step};
        Vec3 size=alongX ? Vec3{step+.002f,1.9f,.34f} : Vec3{.34f,1.9f,step+.002f};
        Fence section;
        section.bounds={base+Vec3{0,.95f,0},size,skin};
        if (height>0) {
            Vec3 board=alongX ? Vec3{.38f,height,.11f} : Vec3{.11f,height,.38f};
            section.parts.push_back({base+Vec3{0,height*.5f,0},board,skin});
        }
        for (float y : {.42f,.96f})
            section.parts.push_back({base+Vec3{0,y,0},span,skinId("wood")});
        fences_.push_back(std::move(section));
    }

    void placeTree(int trunk,int crown,Vec3 pos,float scale,float yaw) {
        if (trunk<0 || crown<0) return;
        size_t first=modelInst_.size();
        placeModel(trunk,"barkt",pos,scale,yaw);
        placeModel(crown,"leaf",pos,scale,yaw);
        if (modelInst_.size()!=first+2) {
            modelInst_.resize(first);
            return;
        }
        trees_.push_back({first});
        modelInst_[first].tree=modelInst_[first+1].tree=(int)trees_.size()-1;
    }

    void setSpawn(const Vec3& pos, float yawDegrees) {
        player_.pos = pos;
        player_.yaw = yawDegrees * 3.14159265f / 180.0f;
    }

    // Загружает OBJ-модель как вьюмодель оружия. Возвращает false — останется
    // блочная заглушка. Система координат модели: ствол в -Z, вверх +Y.
    // targetLen > 0 центрирует модель и масштабирует до длины в метрах,
    // yawDeg подгоняет направление (нужен, когда ствол в файле смотрит не в -Z).
    bool loadViewModelOBJ(const std::string& path, const std::string& skin,
                          float targetLen = 0.0f, float yawDeg = 0.0f) {
        Mesh m;
        if (!loadOBJ(path, m, targetLen, yawDeg)) return false;
        viewModelObj_ = m;
        if (path=="assets/models/ak47.obj") {
            // Separate the magazine and wooden furniture from the single-material OBJ.
            viewModelObj_.clear();
            magazine_.mode = furniture_.mode = GL_TRIANGLES;
            magazine_.clear();
            furniture_.clear();
            // Flood through shared vertices so the moving magazine stays intact.
            using Position = std::array<float,3>;
            std::map<Position,std::vector<size_t>> adjacent;
            auto vertex = [&](size_t i) {
                return Position{m.v[i],m.v[i+1],m.v[i+2]};
            };
            std::vector<size_t> pending;
            std::vector<bool> moving(m.v.size()/24);
            for (size_t i=0;i<m.v.size();i+=8) {
                adjacent[vertex(i)].push_back(i/24);
                if (m.v[i+1]<-.12f && m.v[i+2]<0) pending.push_back(i/24);
            }
            while (!pending.empty()) {
                size_t face=pending.back();
                pending.pop_back();
                if (moving[face]) continue;
                moving[face]=true;
                for (int k=0;k<3;k++) {
                    auto& faces=adjacent[vertex(face*24+k*8)];
                    pending.insert(pending.end(),faces.begin(),faces.end());
                    faces.clear();
                }
            }
            for (size_t i=0;i+24<=m.v.size();i+=24) {
                float y=(m.v[i+1]+m.v[i+9]+m.v[i+17])/3;
                float z=(m.v[i+2]+m.v[i+10]+m.v[i+18])/3;
                Mesh* target=&viewModelObj_;
                if (moving[i/24]) target=&magazine_;
                else if ((z<-.127f && z>-.247f && y<.102f) || (z>.175f && y<.105f))
                    target=&furniture_;
                target->v.insert(target->v.end(),m.v.begin()+i,m.v.begin()+i+24);
            }
        }
        vmSkin_ = skinId(skin);
        vmCentered_ = targetLen > 0;
        if (vmCentered_) { // полуразмер по Z — для постановки затылка за камеру
            float lo = 1e30f, hi = -1e30f;
            for (size_t i = 2; i < m.v.size(); i += 8) {
                lo = std::min(lo, m.v[i]);
                hi = std::max(hi, m.v[i]);
            }
            vmZHalf_ = (hi - lo) / 2;
        }
        return vmSkin_ >= 0;
    }

    // Купол неба: эквиректангулярная панорама на сфере, следует за игроком
    // и медленно вращается — облака плывут. Нет скина — остаётся цвет очистки.
    void setSky(const std::string& skin, float radius) {
        skySkin_ = skinId(skin);
        if (skySkin_ < 0) return;
        sky_.clear();
        sky_.mode = GL_QUADS;
        const int SEG = 32, RINGS = 12;
        for (int j = 0; j < RINGS; j++) {
            float v0 = (float)j / RINGS, v1 = (float)(j + 1) / RINGS;
            float p0 = -1.5707963f + v0 * 3.1415927f, p1 = -1.5707963f + v1 * 3.1415927f;
            for (int i = 0; i < SEG; i++) {
                float u0 = (float)i / SEG, u1 = (float)(i + 1) / SEG;
                float t0 = u0 * 6.2831853f, t1 = u1 * 6.2831853f;
                const float corners[4][3] = {
                    {u0, p0, t0}, {u1, p0, t1}, {u1, p1, t1}, {u0, p1, t0},
                };
                for (auto& c : corners) {
                    float x = radius * std::cos(c[1]) * std::cos(c[2]);
                    float y = radius * std::sin(c[1]);
                    float z = radius * std::cos(c[1]) * std::sin(c[2]);
                    sky_.v.insert(sky_.v.end(), {x, y, z, 0, 0, 0, c[0], 0.5f - c[1] / 3.1415927f});
                }
            }
        }
    }

    // Groups static boxes by skin into flat meshes (few draw calls).
    // Все меши — треугольники: и боксы (разворачиваем квады веером), и модели.
    void bake() {
        baked_.assign(skins_.size(), {});
        for (size_t i = 0; i < baked_.size(); i++) baked_[i].mode = GL_TRIANGLES;
        for (size_t i = 0; i < detail_.size(); i++)
            baked_[i].v.insert(baked_[i].v.end(), detail_[i].v.begin(), detail_[i].v.end());
        Mesh tmp;
        for (const Box& b : boxes_) {
            tmp.clear();
            appendBox(tmp, b.pos, b.size, skinUv_[b.skin], true);
            Mesh& dst = baked_[b.skin];
            for (size_t v = 0; v + 32 <= tmp.v.size(); v += 32) // квад = 4 вершины × 8 floats
                for (int k : {0, 1, 2, 0, 2, 3})
                    dst.v.insert(dst.v.end(), tmp.v.begin() + v + k * 8, tmp.v.begin() + v + k * 8 + 8);
        }
        rebuildVegetation();
        if (!soldiers_.empty()) {
            soldierModel_.build();
            rebuildRoutes();
        }
    }

    void rebuildVegetation() {
        shadowsDirty_=true;
        vegetation_.clear();
        for (const auto& fence : fences_) {
            if (fence.broken) continue;
            for (const auto& box : fence.parts)
                appendBox(vegetation_[box.skin],box.pos,box.size,skinUv_[box.skin],true);
        }
        for (const ModelInst& mi : modelInst_) {
            if (mi.tree>=0 && trees_[mi.tree].fallen) continue;
            const Mesh& src = models_[mi.model];
            float a = mi.yaw * 3.14159265f / 180.0f;
            float ca = std::cos(a), sa = std::sin(a);
            Mesh& dst = vegetation_[mi.skin];
            dst.mode=GL_TRIANGLES;
            for (size_t i = 0; i < src.v.size(); i += 8) {
                float x = src.v[i] * mi.scale, y = src.v[i + 1] * mi.scale, z = src.v[i + 2] * mi.scale;
                float nx = src.v[i + 3], nz = src.v[i + 5];
                float rx = x * ca + z * sa, rz = -x * sa + z * ca;
                float rnx = nx * ca + nz * sa, rnz = -nx * sa + nz * ca;
                dst.v.insert(dst.v.end(),
                    {rx + mi.pos.x, y + mi.pos.y, rz + mi.pos.z,
                     rnx, src.v[i + 4], rnz, src.v[i + 6], src.v[i + 7]});
            }
        }
    }

    // --- Simulation --------------------------------------------------------------
    bool playerClear(const Player& candidate) const {
        auto blocked=[&](const Box& b){return overlaps(candidate,b);};
        for (const auto& box : colliders_) if (blocked(box)) return false;
        for (const auto& house : houses_)
            for (const auto& box : house.collision) if (blocked(box)) return false;
        for (const auto& fence : fences_) if (!fence.broken && blocked(fence.bounds)) return false;
        for (const auto& tree : trees_) if (!tree.fallen && blocked(trunkBounds(tree))) return false;
        for (const auto& soldier : soldiers_) if (soldier.health && blocked(soldier.bounds())) return false;
        if (tank_.present && tank_.distance(candidate.pos)<.4f) return false;
        if (launcher_.present && launcher_.distance(candidate.pos)<.4f) return false;
        return true;
    }

    bool beginClimb(Vec3 wish) {
        Player& p=player_;
        if (!p.grounded || dot(wish,wish)<.1f) return false;
        for (const auto& fence : fences_) {
            if (fence.broken) continue;
            const auto& box=fence.bounds;
            bool alongX=box.size.x>box.size.z;
            Vec3 normal=alongX ? Vec3{0,0,1} : Vec3{1,0,0};
            Vec3 relative=box.pos-p.pos;
            float across=dot(relative,normal);
            float along=alongX ? relative.x : relative.z;
            if (std::abs(along)>(alongX ? box.size.x : box.size.z)*.5f+.18f ||
                std::abs(across)>.92f || std::abs(across)<.32f ||
                std::abs(relative.y)>.65f) continue;
            normal=normal*std::copysign(1.f,across);
            if (dot(wish,normal)<.5f) continue;
            Player landing=p;
            landing.pos=p.pos+normal*(std::abs(across)+.77f);
            landing.pos.y=groundY(landing.pos.x,landing.pos.z)+p.half.y+.02f;
            if (!playerClear(landing)) return false;
            p.climbStart=p.pos;
            p.climbEnd=landing.pos;
            p.climbTop=box.pos.y+box.size.y*.5f+p.half.y+.03f;
            p.climb=.001f;
            p.vel={};
            p.lean=0;
            p.grounded=false;
            return true;
        }
        return false;
    }

    void climbFence(float dt) {
        Player& p=player_;
        p.climb=std::min(1.f,p.climb+dt/1.15f);
        auto ease=[](float t) {
            t=std::clamp(t,0.f,1.f);
            return t*t*(3-2*t);
        };
        float travel=ease((p.climb-.27f)/.48f);
        p.pos=p.climbStart+(p.climbEnd-p.climbStart)*travel;
        float raise=ease(p.climb/.38f), lower=ease((p.climb-.68f)/.32f);
        p.pos.y=p.climbStart.y+(p.climbTop-p.climbStart.y)*raise+
                (p.climbEnd.y-p.climbTop)*lower;
        if (p.climb>=1.f) {
            if (!playerClear(p)) p.pos=p.climbStart;
            p.climb=0;
            p.grounded=true;
            p.vel={};
        }
    }

    void updatePosture(float dt,const Input& in) {
        Player& p=player_;
        float height=p.half.y;
        Player candidate=p;
        candidate.half.y+=std::clamp((in.crouch ? .57f : .9f)-height,-dt*1.65f,dt*1.65f);
        candidate.pos.y+=candidate.half.y-height;
        if (candidate.half.y<=height || playerClear(candidate)) p=candidate;
        float requested=float(in.leanRight)-float(in.leanLeft);
        p.lean+=std::clamp(requested-p.lean,-dt*5.f,dt*5.f);
        if (p.lean!=0) {
            Vec3 side{std::cos(p.yaw),0,std::sin(p.yaw)};
            Vec3 start=p.pos+Vec3{0,p.half.y-.16f,0};
            Vec3 dir=side*std::copysign(1.f,p.lean);
            float reach=std::abs(p.lean)*.49f+.1f;
            float limit=vehicleCover(start,dir,reach);
            float clear=traceScene(start,dir,limit);
            p.lean=std::copysign(std::max(0.f,clear-.1f)/.49f,p.lean);
        }
    }

    void update(float dt, Input in) {
        if (result()!=Screen::Battle) return;
        // Шаг 5: модули-надстройки тикают последними, после всей логики движка.
        struct ModulesGuard {
            Engine& e; float dt;
            ~ModulesGuard() { for (auto& m : e.modules_) m->update(dt); }
        } guard{*this, dt};
        if (player_.climb>0) in={};
        if (!previewMode_ && !tank_.driving && !launcher_.operating && mountedGun_<0) updateInventory(in);
        Player& p = player_;
        for (auto& impact : impacts_) impact.age += dt;
        updateDebris(dt);
        updateTrees(dt);
        // Сущности: интеграция движения (плагины задают vel в конце кадра).
        entities_.integrate(dt, [this](float x, float z) { return groundY(x, z); });
        updateFieldGunTimers(dt);
        if (!previewMode_ && !tank_.driving && !launcher_.operating && updateFieldGun(dt,in)) {
            if (tank_.present) updateTank(dt,{});
            if (launcher_.present) updateLauncher(dt,{});
            skyYaw_+=dt*.01f;
            #ifndef ZE_NO_SOLDIERS
            updateSoldiers(dt);
            #endif
            return;
        }
        if (launcher_.present) updateLauncher(dt,in);
        if (tank_.present) {
            updateTank(dt,in);
        }
        if (tank_.driving || launcher_.operating) {
            skyYaw_+=dt*.01f;
            #ifndef ZE_NO_SOLDIERS
            updateSoldiers(dt);
            #endif
            return;
        }
        if (in.switchView && !previewMode_) thirdPerson_=!thirdPerson_;
        const float sens = 0.0023f;
        p.yaw += in.mouseDX * sens;
        p.pitch -= in.mouseDY * sens;
        const float lim = 1.55f;
        if (p.pitch > lim) p.pitch = lim;
        if (p.pitch < -lim) p.pitch = -lim;

        Vec3 wish{0, 0, 0};
        Vec3 fwd = {std::sin(p.yaw), 0, -std::cos(p.yaw)};
        Vec3 right = {std::cos(p.yaw), 0, std::sin(p.yaw)};
        if (in.forward) wish = wish + fwd;
        if (in.back) wish = wish - fwd;
        if (in.right) wish = wish + right;
        if (in.left) wish = wish - right;
        wish = normalize(wish);

        if (!previewMode_ && !p.climb) updatePosture(dt,in);
        if (!previewMode_ && (p.climb || (in.jump && beginClimb(wish)))) {
            climbFence(dt);
            bobAmp_=0;
            flash_=kick_=0;
            #ifndef ZE_NO_SOLDIERS
            updateSoldiers(dt);
            #endif
            return;
        }
        float speed = p.half.y<.85f ? 2.45f : (in.run ? 9.0f : 5.0f);
        p.vel.x = wish.x * speed;
        p.vel.z = wish.z * speed;
        p.vel.y -= 22.0f * dt;
        if (in.jump && p.grounded && p.half.y>.85f) {
            p.vel.y = 8.5f;
            p.grounded = false;
        }

        moveAxis(p, 0, p.vel.x * dt);
        moveAxis(p, 2, p.vel.z * dt);
        if (launcher_.present && launcher_.distance(p.pos)<.4f) {
            Vec3 offset=p.pos-launcher_.pos;
            float x=dot(launcher_.right(),offset), z=dot(launcher_.forward(),offset);
            float dx=1.7f-std::abs(x),dz=3.8f-std::abs(z);
            if (dx<dz) p.pos=p.pos+launcher_.right()*std::copysign(dx,x);
            else p.pos=p.pos+launcher_.forward()*std::copysign(dz,z);
        }
        if (tank_.present && tank_.distance(p.pos)<.4f) {
            Vec3 offset=p.pos-tank_.pos;
            float x=dot(tank_.right(),offset), z=dot(tank_.forward(),offset);
            float dx=Tank::width+.4f-std::abs(x), dz=Tank::length+.4f-std::abs(z);
            if (dx<dz) p.pos=p.pos+tank_.right()*std::copysign(dx,x);
            else p.pos=p.pos+tank_.forward()*std::copysign(dz,z);
        }
        p.grounded = false;
        moveAxis(p, 1, p.vel.y * dt);
        float gh = walkingHeight(p.pos.x, p.pos.z);
        if (p.pos.y - p.half.y < gh) { // поверхность холма
            p.pos.y = gh + p.half.y;
            p.vel.y = 0;
            p.grounded = true;
        }
        // невидимая граница карты
        float bnd = terrainHalf_ > 0 ? terrainHalf_ - 4 : 1e9f;
        p.pos.x = std::min(std::max(p.pos.x, -bnd), bnd);
        p.pos.z = std::min(std::max(p.pos.z, -bnd), bnd);

        // Фаза покачивания оружия: копится при движении по земле.
        float hs = std::sqrt(p.vel.x * p.vel.x + p.vel.z * p.vel.z);
        float target = (p.grounded && hs > 0.5f) ? std::min(hs / 9.0f, 1.0f) : 0.0f;
        bobAmp_ += (target - bobAmp_) * std::min(dt * 8.0f, 1.0f);
        bobPhase_ += dt * (4.0f + 5.0f * bobAmp_);
        skyYaw_ += dt * 0.01f; // дрейф облаков: полный оборот ~10 минут
        if (!previewMode_) {
            updateWeapon(dt,in);
            #ifndef ZE_NO_SOLDIERS
            updateSoldiers(dt);
            #endif
        }
    }

    // --- Rendering -----------------------------------------------------------------
    void render(int w, int h, bool paused,Screen screen=Screen::Battle,int hover=0) {
        aspect_ = (float)w/h;
        const float lightDir[4] = {0.42f, 0.7f, -0.55f, 0.0f};
        if (shadowsDirty_) {
            bakeShadows(normalize({lightDir[0],lightDir[1],lightDir[2]}));
            shadowsDirty_=false;
        }
        const float sky[4] = {0.49f, 0.51f, 0.53f, 1.0f};
        glViewport(0, 0, w, h);
        glClearColor(sky[0], sky[1], sky[2], 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glEnable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        if (!std::getenv("ZE_NO_CULL")) glEnable(GL_CULL_FACE);
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_LIGHTING);
        glEnable(GL_LIGHT0);
        glEnable(GL_FOG);
        glEnable(GL_NORMALIZE);
        glFogi(GL_FOG_MODE, GL_EXP2);
        glFogf(GL_FOG_DENSITY, 0.0075f);
        glFogfv(GL_FOG_COLOR, sky);
        glHint(GL_FOG_HINT, GL_NICEST);
        const float fillDir[4] = {-0.4f, 0.35f, 0.6f, 0.0f};
        const float ambient[4] = {0.06f, 0.065f, 0.07f, 1.0f};
        const float worldAmbient[4] = {0.32f, 0.32f, 0.33f, 1.0f};
        const float diffuse[4] = {0.76f, 0.69f, 0.60f, 1.0f};
        const float fillDiff[4] = {0.15f, 0.18f, 0.23f, 1.0f};
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, worldAmbient);
        glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse);
        glLightfv(GL_LIGHT0, GL_AMBIENT, ambient);
        glEnable(GL_LIGHT1);
        glLightfv(GL_LIGHT1, GL_DIFFUSE, fillDiff);
        const float white[4] = {1, 1, 1, 1};
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, white);
        glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, white);

        glMatrixMode(GL_PROJECTION);
        float fov=tank_.driving ? (tank_.scoped ? 19.f : 60.f) : 75.f;
        glLoadMatrixf(mat4Perspective(fov*Tank::pi/180,aspect_,0.1f,600.f).m);
        glMatrixMode(GL_MODELVIEW);
        Vec3 camera=eye();
        float cameraPitch=player_.pitch;
        float cameraYaw=player_.yaw;
        bool overhead=launcher_.operating && !launcher_.follow && !launcher_.driving;
        if (overhead) {
            float span=launcher_.zoom;
            glMatrixMode(GL_PROJECTION);
            glLoadIdentity();
            glOrtho(-span*aspect_,span*aspect_,-span,span,.1f,230);
            glMatrixMode(GL_MODELVIEW);
            camera=launcher_.target+Vec3{0,95,0};
            cameraYaw=0;
            cameraPitch=-1.5707963f;
            glDisable(GL_FOG);
        } else if (launcher_.driving) {
            cameraYaw=launcher_.yaw;
            cameraPitch=-.23f;
            Vec3 pivot=launcher_.pos+Vec3{0,2.1f,0};
            Vec3 offset=launcher_.forward()*-8.5f+Vec3{0,3.f,0};
            float distance=std::sqrt(dot(offset,offset));
            float clear=traceScene(pivot,normalize(offset),distance);
            camera=pivot+normalize(offset)*std::max(.4f,clear-.28f);
        } else if (launcher_.operating) {
            Vec3 delta=launcher_.target-launcher_.pos;
            Vec3 forward=normalize({delta.x,0,delta.z});
            Vec3 side{-forward.z,0,forward.x};
            camera=launcher_.pos+Vec3{0,4.8f,0}-forward*1.6f+side*8.5f;
            Vec3 look=launcher_.pos+forward*7-camera;
            cameraYaw=std::atan2(look.x,-look.z);
            cameraPitch=.12f;
        } else if (tank_.driving) {
            cameraYaw=tank_.yaw;
            cameraPitch=tank_.pitch+tank_.blast*.014f;
            camera=tank_.pivot()+tank_.axis()*1.55f;
            if (!tank_.scoped) {
                camera=tank_.pivot()-tank_.axis()*8.5f+Vec3{0,3.3f,0};
                Vec3 offset=camera-tank_.pivot();
                float distance=std::sqrt(dot(offset,offset));
                float clear=traceScene(tank_.pivot(),normalize(offset),distance);
                if (clear<distance) camera=tank_.pivot()+normalize(offset)*std::max(.4f,clear-.28f);
                cameraPitch-=.23f;
            }
        } else if (mountedGun_>=0) {
            const auto& gun=guns_[mountedGun_];
            camera=gun.pivot()-gun.forward()*.78f+Vec3{0,.32f,0};
            cameraYaw=gun.yaw;
            cameraPitch=gun.pitch-.065f;
        } else if (thirdPerson_) {
            camera.x-=std::sin(player_.yaw)*3.25f-std::cos(player_.yaw)*0.63f;
            camera.z+=std::cos(player_.yaw)*3.25f+std::sin(player_.yaw)*0.63f;
            camera.y+=0.37f;
            cameraPitch-=0.11f;
        }
        Mat4 view = mat4FPSView(camera, cameraYaw, cameraPitch);
        if (tank_.driving && !tank_.scoped) {
            Vec3 delta=tank_.pivot()+tank_.axis()*aimDistance_-camera;
            float depth=-dot(delta,{view.m[2],view.m[6],view.m[10]});
            aimOffset_=dot(delta,{view.m[1],view.m[5],view.m[9]})/
                       (std::max(.1f,depth)*std::tan(Tank::pi/6));
        }
        if (!tank_.driving && !launcher_.operating && !thirdPerson_ && player_.lean!=0) {
            glLoadIdentity();
            glRotatef(player_.lean*12.f,0,0,1);
            glMultMatrixf(view.m);
        } else glLoadMatrixf(view.m);
        glLightfv(GL_LIGHT0, GL_POSITION, lightDir);
        glLightfv(GL_LIGHT1, GL_POSITION, fillDir);

        if (!overhead && sky_.vertexCount() > 0 && skySkin_ >= 0) {
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_LIGHTING);
            glDisable(GL_FOG);
            glDisable(GL_CULL_FACE);
            glDepthMask(GL_FALSE);
            glColor3f(1, 1, 1); // текстура умножается на текущий цвет
            glBindTexture(GL_TEXTURE_2D, skins_[skySkin_]);
            glPushMatrix();
            glTranslatef(player_.pos.x, 0, player_.pos.z); // горизонт не уплывает
            glRotatef(skyYaw_ * 57.29578f, 0, 1, 0);
            drawMesh(sky_);
            glPopMatrix();
            glDepthMask(GL_TRUE);
            glEnable(GL_DEPTH_TEST);
            glEnable(GL_LIGHTING);
            glEnable(GL_FOG);
            glEnable(GL_CULL_FACE);
            if (std::getenv("ZE_NO_CULL")) glDisable(GL_CULL_FACE);
        }

        shader_.begin(!overhead,true);
        for (size_t i = 0; i < baked_.size(); i++) {
            if (baked_[i].vertexCount() == 0) continue;
            bool at = alphaSkin_[i] != 0;
            if (at) { // листва: альфа-отсев и двусторонние грани
                glEnable(GL_ALPHA_TEST);
                glAlphaFunc(GL_GREATER, 0.4f);
                glDisable(GL_CULL_FACE);
            }
            bindSkin(i);
            drawMesh(baked_[i]);
            if (at) {
                glDisable(GL_ALPHA_TEST);
                glEnable(GL_CULL_FACE);
                if (std::getenv("ZE_NO_CULL")) glDisable(GL_CULL_FACE);
            }
        }
        if (terrain_.vertexCount() > 0 && terrainSkin_ >= 0) {
            bindSkin(terrainSkin_);
            drawMesh(terrain_);
            for (const auto& tile : craterTiles_) drawMesh(tile.second);
            bindSkin(skinId("dirt"));
            for (const auto& tile : soilTiles_) drawMesh(tile.second);
            if (roads_.vertexCount()) {
                drawMesh(roads_);
            }
        }

        for (const auto& house : houses_) {
            for (const auto& batch : house.opaque) {
                bindSkin(batch.first);
                drawMesh(batch.second);
            }
        }
        drawVegetation();
        drawGroundCover(camera);
        buildEntityMesh();
        if (entityMesh_.vertexCount()) {
            bindSkin(skinId("metal"));
            drawMesh(entityMesh_);
        }
        shader_.begin(!overhead);
        drawDebris();
        shader_.end();
        drawScorch();
        drawPickups();
        drawFieldGuns();
        drawSoldiers();
        if (tank_.present || launcher_.present) {
            const float burned[4]={.19f,.17f,.15f,1};
            const float normal[4]={1,1,1,1};
            if (tank_.present) {
                if (tank_.destroyed) glMaterialfv(GL_FRONT_AND_BACK,GL_DIFFUSE,burned);
                drawTank();
                glMaterialfv(GL_FRONT_AND_BACK,GL_DIFFUSE,normal);
            }
            if (launcher_.present) {
                if (launcher_.destroyed) glMaterialfv(GL_FRONT_AND_BACK,GL_DIFFUSE,burned);
                drawLauncher();
                glMaterialfv(GL_FRONT_AND_BACK,GL_DIFFUSE,normal);
            }
        }
        if (thirdPerson_ && !tank_.driving && !launcher_.operating)
            drawAvatar({player_.pos.x,player_.pos.y-player_.half.y,player_.pos.z},
                       player_.yaw*57.29578f,bobAmp_>0.08f ? bobPhase_ : 0.0f,true);
        for (const auto& actor : remoteAvatars_)
            drawAvatar(actor.second.feet,actor.second.yawDeg,actor.second.gait);

        if (shadowCore_.vertexCount() > 0) {
            glDisable(GL_TEXTURE_2D);
            glDisable(GL_LIGHTING);
            glDisable(GL_FOG);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
            glDisable(GL_CULL_FACE);
            glDepthMask(GL_FALSE);
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(-1.0f,-1.0f);
            glColor4f(0.055f,0.05f,0.045f,0.25f);
            drawMesh(shadowCore_);
            glColor4f(0.055f,0.05f,0.045f,0.08f);
            drawMesh(shadowEdge_);
            glColor4f(1,1,1,1);
            glDisable(GL_POLYGON_OFFSET_FILL);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
            if (!std::getenv("ZE_NO_CULL")) glEnable(GL_CULL_FACE);
            glEnable(GL_TEXTURE_2D);
            glEnable(GL_LIGHTING);
            if (!overhead) glEnable(GL_FOG);
        }

        if (glassSkin_ >= 0) {
            glDisable(GL_CULL_FACE);
            glDisable(GL_LIGHTING);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
            glColor4f(1,1,1,1);
            glBindTexture(GL_TEXTURE_2D, skins_[glassSkin_]);
            if (glass_.vertexCount()) drawMesh(glass_);
            for (const auto& house : houses_)
                if (house.windows.vertexCount()) drawMesh(house.windows);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
            glEnable(GL_LIGHTING);
            if (!std::getenv("ZE_NO_CULL")) glEnable(GL_CULL_FACE);
        }

        if (!previewMode_) {
            drawImpacts();
            drawTracers();
            drawRocketEffects(view);
        }
        if (!previewMode_ && !thirdPerson_ && !tank_.driving && !launcher_.operating && mountedGun_<0) drawViewModel();

        if (screen!=Screen::Battle) {
            drawMenu(w,h,screen,hover);
            return;
        }
        if (paused) drawPauseOverlay(w, h);
        if (!previewMode_) {
            if (launcher_.operating) drawLauncherSight(w,h);
            else if (tank_.driving) drawSight(w,h);
            else drawCrosshair(w, h);
            if (inventoryOpen_) drawInventory(w,h);
            else {
                if (mountedGun_>=0) drawFieldGunHud(w,h);
                else {
                    drawAmmo(w,h);
                    drawEntryHint(w,h);
                }
                if (!soldiers_.empty()) drawCombatHud(w,h);
            }
        }
    }

    const Vec3& playerPos() const { return player_.pos; }
    Screen result() const {
        if (health_<=0) return Screen::Defeat;
        if (reinforcements && wave==2 &&
            std::none_of(soldiers_.begin(),soldiers_.end(),[](const Soldier& s){return s.health>0;}))
            return Screen::Victory;
        return Screen::Battle;
    }
    void releaseGraphics() {
        shader_.release();
        for (auto& material : materials_) glDeleteTextures(1,&material.surface);
        materials_.clear();
        glDeleteTextures((GLsizei)skins_.size(),skins_.data());
        skins_.clear();
    }

    // Отладка: бокс загруженной модели (до расстановки).
    void debugModelBBox(int id) const {
        if (id < 0 || (size_t)id >= models_.size()) {
            std::printf("model %d: missing\n", id);
            return;
        }
        const Mesh& m = models_[id];
        float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
        for (size_t i = 0; i < m.v.size(); i += 8)
            for (int k = 0; k < 3; k++) {
                lo[k] = std::min(lo[k], m.v[i + k]);
                hi[k] = std::max(hi[k], m.v[i + k]);
            }
        std::printf("model %d: x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f verts %d mode %d\n",
                    id, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], m.vertexCount(), (int)m.mode);
    }
    void debugNear(const char* skinName, float x, float z) const {
        int id = skinId(skinName);
        if (id < 0 || (size_t)id >= baked_.size()) return;
        const Mesh& m = baked_[id];
        int n = 0;
        float ymin = 1e9f, ymax = -1e9f, xmin = 1e9f, xmax = -1e9f, zmin = 1e9f, zmax = -1e9f;
        for (size_t i = 0; i < m.v.size(); i += 8)
            if (std::fabs(m.v[i] - x) < 3 && std::fabs(m.v[i + 2] - z) < 3) {
                n++;
                ymin = std::min(ymin, m.v[i + 1]);
                ymax = std::max(ymax, m.v[i + 1]);
                xmin = std::min(xmin, m.v[i]); xmax = std::max(xmax, m.v[i]);
                zmin = std::min(zmin, m.v[i + 2]); zmax = std::max(zmax, m.v[i + 2]);
            }
        std::printf("near(%s, %.0f, %.0f): %d verts, y %.2f..%.2f, x %.2f..%.2f, z %.2f..%.2f\n",
                    skinName, x, z, n, ymin, ymax, xmin, xmax, zmin, zmax);
    }
    void debugBBox(const char* skinName) const {
        int id = skinId(skinName);
        if (id < 0 || (size_t)id >= baked_.size() || baked_[id].v.empty()) {
            std::printf("bbox %s: empty\n", skinName);
            return;
        }
        const Mesh& m = baked_[id];
        float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
        for (size_t i = 0; i < m.v.size(); i += 8)
            for (int k = 0; k < 3; k++) {
                lo[k] = std::min(lo[k], m.v[i + k]);
                hi[k] = std::max(hi[k], m.v[i + k]);
            }
        std::printf("bbox %s: x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f verts %d\n",
                    skinName, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], m.vertexCount());
    }

private:
    std::vector<House> houses_;
    House* building_=nullptr;
    int roofSide_=0;
    std::deque<Debris> debris_;
    Mesh fragmentMesh_=[] {
        Mesh mesh;
        appendBox(mesh,{},{1,1,1},.15f,false);
        return mesh;
    }();
    unsigned rubbleSeed_=7621;
    Launcher launcher_;
    LauncherModel launcherModel_;
    std::vector<Crater> craters_;
    std::map<int,Mesh> craterTiles_, soilTiles_;
    static float roadHalfWidth(float distance) {
        return 3.1f+.22f*std::sin(distance*.27f)+.10f*std::sin(distance*1.3f)
               +.06f*std::sin(distance*3.1f);
    }
    struct GroundPatch { Mesh blades, stones; };
    std::map<std::pair<int,int>,GroundPatch> groundCover_;
    void drawGroundCover(Vec3 camera) const;
    void clearGroundCover(Vec3 center,float radius);
    // Sparse displacement grid shared by adjacent 16x16 terrain patches.
    std::unordered_map<int,float> excavated_;
    int gridKey(int x,int z) const { return z*(16*terrainCells_+1)+x; }
    float dug(int x,int z) const {
        if (excavated_.empty()) return 0;
        auto it=excavated_.find(gridKey(x,z));
        return it==excavated_.end() ? 0 : it->second;
    }
    float digOffset(float x,float z) const {
        if (excavated_.empty()) return 0;
        float scale=8.f*terrainCells_/terrainHalf_;
        float u=(x+terrainHalf_)*scale,v=(z+terrainHalf_)*scale;
        if (u<0 || v<0 || u>=16*terrainCells_ || v>=16*terrainCells_) return 0;
        int i=(int)u,j=(int)v;
        float a=u-i,b=v-j;
        return (dug(i,j)*(1-a)+dug(i+1,j)*a)*(1-b)
             + (dug(i,j+1)*(1-a)+dug(i+1,j+1)*a)*b;
    }

    Vec3 digCenter_, digEye_, digDirection_;
    bool digging_=false;
    void dig() {
        if (!player_.grounded || player_.pitch>-.38f || heightmap_.empty()) return;
        float yaw=player_.yaw, pitch=player_.pitch;
        Vec3 forward{std::sin(yaw),0,-std::cos(yaw)};
        Vec3 direction=forward*std::cos(pitch)+Vec3{0,std::sin(pitch),0};
        constexpr float reach=2.85f;
        // Keep the cut under the blade while the player holds still.
        Vec3 travel=eye()-digEye_;
        if (!digging_ || travel.x*travel.x+travel.z*travel.z>.04f || dot(direction,digDirection_)<.998f) {
            digging_=false;
            float distance=traceScene(eye(),direction,reach);
            Vec3 hit=eye()+direction*distance;
            if (distance>=reach || std::abs(hit.y-groundY(hit.x,hit.z))>.18f) return;
            digEye_=eye();
            digDirection_=direction;
            digCenter_=hit;
            digging_=true;
        }
        Vec3 center=digCenter_;
        center.y=groundY(center.x,center.z);
        if (std::abs(center.x)>terrainHalf_-2 || std::abs(center.z)>terrainHalf_-2) return;
        // A rounded cut along the facing direction joins successive strokes.
        float step=terrainHalf_/(8*terrainCells_);
        auto grid=[&](float x){ return (int)std::floor((x+terrainHalf_)/step); };
        bool changed=false;
        for (int j=grid(center.z-1.2f);j<=grid(center.z+1.2f);j++) {
            for (int i=grid(center.x-1.2f);i<=grid(center.x+1.2f);i++) {
                Vec3 delta{i*step-terrainHalf_-center.x,0,j*step-terrainHalf_-center.z};
                float along=std::clamp(dot(delta,forward),-.37f,.37f);
                Vec3 across=delta-forward*along;
                float r=std::sqrt(dot(across,across));
                if (r>=.88f) continue;
                float weight=std::clamp((.88f-r)/.43f,0.f,1.f);
                float depth=dug(i,j);
                float next=std::max(-1.25f,depth-.23f*weight);
                if (next==depth) continue;
                excavated_[gridKey(i,j)]=next;
                changed=true;
            }
        }
        if (!changed) return;
        refreshGround(center,1.3f);
        playWeaponSound(WeaponSound::Dig);
        for (int k=0;k<8;k++) {
            auto random=[&]{ return skinRand(rubbleSeed_)/16777216.f; };
            float size=.028f+random()*.048f;
            Vec3 velocity{random()-.5f,1.3f+random()*1.6f,random()-.5f};
            velocity=velocity+Vec3{-forward.z,0,forward.x}*(1.1f+random());
            if (debris_.size()>=480) debris_.pop_front();
            debris_.push_back({center+Vec3{0,.06f,0},velocity,{size,size*.6f,size},
                               {1,0,0},0,280,skinId("dirt"),false,{}});
        }
    }
    Mesh roads_;
    Tank tank_;
    TankModel tankModel_;
    float aimDistance_=40.f, aimOffset_=0, aimRefresh_=0;
    Vec3 eye() const {
        if (previewMode_) return player_.pos;
        const auto& p=player_;
        return p.pos+Vec3{std::cos(p.yaw)*p.lean*.49f,p.half.y-.16f-.07f*std::abs(p.lean),
                          std::sin(p.yaw)*p.lean*.49f};
    }

    struct Impact {
        Vec3 position, normal;
        float age = 0;
    };
    std::deque<Impact> impacts_;
    EquipmentModels equipmentModels_;
    FieldGunModel fieldGunModel_;
    std::vector<FieldGun> guns_;
    int mountedGun_=-1;
    void updateFieldGunTimers(float dt);
    bool updateFieldGun(float dt,Input& in);
    int nearFieldGun() const;
    void drawFieldGuns() const;
    void drawFieldGunHud(int w,int h) const;
    bool operateEnemyGun(Soldier& soldier,float dt);
    std::array<Equipment,5> inventory_{{
        {Item::Rifle,30,90}, {Item::Shovel,0,0}, {Item::Pistol,0,0}, {Item::Shotgun,0,0},
        {Item::GrenadeLauncher,0,0}
    }};
    std::array<bool,5> owned_{{true,true,false,false,false}};
    std::vector<Pickup> pickups_;
    int active_=0;
    bool inventoryOpen_=false, waitForRelease_=false;
    float swing_=0;
    const Weapon& weapon() const { return weapons[active_]; }

    int nearestPickup(bool ammo=false) const {
        int nearest=-1;
        float range=2.1f;
        for (size_t i=0;i<pickups_.size();i++) {
            Vec3 pos=pickups_[i].position;
            pos.y=groundY(pos.x,pos.z)+player_.half.y;
            float distance=std::sqrt(dot(pos-player_.pos,pos-player_.pos));
            const auto& pickup=pickups_[i];
            bool usable=ammo ? pickup.trophy && pickup.item.rounds+pickup.item.reserve>0
                             : !owned_[(int)pickup.item.kind];
            if (distance<range && usable && clearSight(eye(),pos)) {
                nearest=(int)i;
                range=distance;
            }
        }
        return nearest;
    }

    void equip(int slot) {
        if (slot==active_) return;
        active_=slot;
        digging_=false;
        cooldown_=reloadTime_=flash_=kick_=swing_=0;
    }

    void updateInventory(Input& in) {
        if (in.inventory) {
            inventoryOpen_=!inventoryOpen_;
            waitForRelease_=in.fire;
        }
        if (in.slot>=1 && in.slot<=5 && owned_[in.slot-1]) {
            equip(in.slot-1);
            inventoryOpen_=false;
        }
        if (inventoryOpen_) {
            waitForRelease_=in.fire;
            in={};
            return;
        }
        if (in.drive) {
            int index=nearestPickup(true);
            if (index>=0) {
                auto& item=pickups_[index].item;
                int slot=(int)item.kind;
                inventory_[slot].reserve+=item.rounds+item.reserve;
                item.rounds=item.reserve=0;
                if (owned_[slot]) {
                    emitEvent({GameEvent::Pickup, player_.pos, item.rounds, (int)item.kind});
                    pickups_.erase(pickups_.begin()+index);
                }
                playWeaponSound(WeaponSound::Empty);
            }
        }
        if (in.drop && !in.interact && weapon().capacity) {
            Vec3 pos=player_.pos;
            pickups_.push_back({inventory_[active_],pos,player_.yaw});
            inventory_[active_].rounds=inventory_[active_].reserve=0;
            owned_[active_]=false;
            equip((int)Item::Shovel);
        }
        if (in.interact) {
            int index=nearestPickup();
            if (index>=0) {
                Equipment item=pickups_[index].item;
                emitEvent({GameEvent::Pickup, player_.pos, item.rounds, (int)item.kind});
                pickups_.erase(pickups_.begin()+index);
                int slot=(int)item.kind;
                item.reserve+=inventory_[slot].reserve;
                inventory_[slot]=item;
                owned_[slot]=true;
                equip(slot);
                in.interact=false;
                playWeaponSound(WeaponSound::Empty);
            }
        }
        if (waitForRelease_ && !in.pressed) {
            waitForRelease_=in.fire;
            in.fire=false;
        } else waitForRelease_=false;
    }
    float cooldown_ = 0, reloadTime_ = 0, kick_ = 0, flash_ = 0;
    unsigned shotSeed_ = 1957;

    // Intersect the actual scene triangles, including decorative boards and panes.
    float traceScene(Vec3 origin, Vec3 direction, float range, Vec3* surface=nullptr) const override {
        float nearest = range;
        Vec3 normal;
        auto triangle = [&](Vec3 a, Vec3 b, Vec3 c) {
            Vec3 edge = b-a, other = c-a, p = cross(direction,other);
            float det = dot(edge,p);
            if (std::fabs(det)<1e-7f) return;
            Vec3 delta = origin-a;
            float u = dot(delta,p)/det;
            if (u<0 || u>1) return;
            Vec3 q = cross(delta,edge);
            float v = dot(direction,q)/det;
            if (v<0 || u+v>1) return;
            float distance = dot(other,q)/det;
            if (distance<0.01f || distance>=nearest) return;
            nearest = distance;
            normal = normalize(cross(edge,other));
            if (dot(normal,direction)>0) normal = normal * -1;
        };
        auto intersect = [&](const Mesh& mesh, int first=0, int last=-1) {
            int stride = mesh.mode==GL_QUADS ? 4 : 3;
            if (last<0) last=mesh.vertexCount();
            for (int i=first;i+stride<=last;i+=stride) {
                auto vertex = [&](int k) {
                    const float* v = mesh.v.data()+(i+k)*8;
                    return Vec3{v[0],v[1],v[2]};
                };
                triangle(vertex(0),vertex(1),vertex(2));
                if (stride==4) triangle(vertex(0),vertex(2),vertex(3));
            }
        };
        for (size_t i=0;i<baked_.size();i++)
            if (!alphaSkin_[i] && (int)i!=skinId("barkt")) intersect(baked_[i]);
        if (terrainCells_>0) {
            Vec3 end=origin+direction*nearest;
            auto tileIndex=[&](float x) {
                return std::clamp((int)((x+terrainHalf_)*terrainCells_/(2*terrainHalf_)),0,terrainCells_-1);
            };
            int x0=tileIndex(std::min(origin.x,end.x)), x1=tileIndex(std::max(origin.x,end.x));
            int z0=tileIndex(std::min(origin.z,end.z)), z1=tileIndex(std::max(origin.z,end.z));
            for (int j=z0;j<=z1;j++) {
                intersect(terrain_,(j*terrainCells_+x0)*4,(j*terrainCells_+x1+1)*4);
                for (auto it=craterTiles_.lower_bound(j*terrainCells_+x0);
                     it!=craterTiles_.end() && it->first<=j*terrainCells_+x1;++it)
                    intersect(it->second);
                for (auto it=soilTiles_.lower_bound(j*terrainCells_+x0);
                     it!=soilTiles_.end() && it->first<=j*terrainCells_+x1;++it)
                    intersect(it->second);
            }
        }
        if (roads_.vertexCount()) {
            Vec3 end=origin+direction*nearest;
            if (std::min(origin.x,end.x)<=3.4f && std::max(origin.x,end.x)>=-3.4f)
                intersect(roads_);
            else if (std::min(origin.z,end.z)<=3.4f && std::max(origin.z,end.z)>=-3.4f)
                intersect(roads_);
        }
        intersect(glass_);
        for (const auto& house : houses_) {
            Vec3 offset=house.center-origin;
            float radius=house.width+house.depth;
            float along=std::clamp(dot(offset,direction),0.f,nearest);
            Vec3 closest=offset-direction*along;
            if (dot(closest,closest)>radius*radius) continue;
            for (const auto& batch : house.opaque) intersect(batch.second);
            intersect(house.windows);
        }
        for (const auto& fence : fences_) {
            if (fence.broken) continue;
            Vec3 offset=fence.bounds.pos-origin;
            float along=std::clamp(dot(offset,direction),0.f,nearest);
            Vec3 closest=offset-direction*along;
            if (dot(closest,closest)>1.3f) continue;
            for (const auto& box : fence.parts) {
                Mesh faces;
                appendBox(faces,box.pos,box.size,1,false);
                intersect(faces);
            }
        }
        for (const auto& tree : modelInst_) {
            if (tree.skin!=skinId("barkt") || (tree.tree>=0 && trees_[tree.tree].fallen)) continue;
            float radius=0.22f*tree.scale;
            Vec3 a=tree.pos, b=a+Vec3{0,3.8f*tree.scale,0};
            for (Vec3 offset : {Vec3{radius,0,0}, Vec3{0,0,radius}}) {
                triangle(a-offset,a+offset,b+offset);
                triangle(a-offset,b+offset,b-offset);
            }
        }
        if (surface) *surface=normal;
        return nearest;
    }

    bool traceShot(Vec3 origin, Vec3 direction, float range=250.f, bool shell=false) {
        Vec3 normal;
        float distance=traceScene(origin,direction,range,&normal);
        if (!shell) distance=std::min(distance,vehicleCover(origin,direction,distance));
        // Скриптовые сущности перехватывают выстрел раньше солдат (дрон-щит).
        float eDist=0;
        int eId=entities_.rayHit(origin,direction,distance,&eDist);
        bool head=false;
        Soldier* victim=eId?nullptr:traceSoldiers(origin,direction,distance,head);
        if (!shell) {
            for (auto& soldier : soldiers_) {
                if (!soldier.health || &soldier==victim) continue;
                Vec3 offset=soldier.chest()-origin;
                float along=dot(offset,direction);
                if (along<0 || along>distance+1.f) continue;
                Vec3 miss=offset-direction*along;
                if (dot(miss,miss)<2.25f) soldier.pressure=2.4f;
            }
        }
        if (eId) {
            Entity* en=entities_.get(eId);
            if (en) {
                hitEntity(*en,shell ? 100 : weaponDamage());
                if (impacts_.size()>=96) impacts_.pop_front();
                impacts_.push_back({origin+direction*eDist+direction*-0.006f,direction*-1});
                return true;
            }
        }
        if (victim) {
            int damage=shell ? 100 : (head ? 120 : weaponDamage());
            hitSoldier(*victim,damage);
            if (!shell) return true;
            normal=direction*-1;
        }
        if (distance>=range) return false;
        if (impacts_.size()>=96) impacts_.pop_front();
        impacts_.push_back({origin+direction*distance+normal*0.006f,normal});
        return true;
    }

    // --- Скриптовые сущности (Путь В): урон; публичный доступ рядом с dumpScene ---
    void hitEntity(Entity& e, int damage) {
        if (!e.alive) return;
        e.hp -= (float)damage;
        if (e.hp <= 0) {
            e.alive = false;
            emitEvent({GameEvent::EntityDown, e.pos, damage, e.id, e.name});
        }
    }

    // Процедурный коптер: корпус + 4 мотора + антенна. Без учёта yaw
    // (корпус симметричен; yaw используется логикой/плагинами).
    void buildEntityMesh() const {
        entityMesh_.clear();
        for (const auto& e : entities_.all()) {
            if (!e.alive) continue;
            const Vec3 c = e.pos;
            const float s = e.hitRadius; // корпус масштабируем хитбоксом
            appendBox(entityMesh_, c, {s * 1.4f, s * 0.5f, s * 1.4f}, 0.25f, false);
            for (float sx : {-1.f, 1.f})
                for (float sz : {-1.f, 1.f})
                    appendBox(entityMesh_, {c.x + sx * s, c.y + s * 0.35f, c.z + sz * s},
                              {s * 0.4f, s * 0.1f, s * 0.4f}, 0.25f, false);
            appendBox(entityMesh_, {c.x, c.y + s * 0.8f, c.z}, {s * 0.08f, s * 0.7f, s * 0.08f},
                      0.25f, false);
        }
    }

    void damageHouse(Vec3 hit, Vec3 direction) {
        auto random=[&](){return skinRand(rubbleSeed_)/16777216.f;};
        auto fragment=[&](Vec3 pos, Vec3 size, int skin, Vec3 velocity, Mesh mesh={}) {
            if (debris_.size()>=480) debris_.pop_front();
            Vec3 axis=normalize({random()-.5f,random()-.5f,random()-.5f});
            debris_.push_back({pos,velocity,size,axis,0,180+random()*600,skin,false,std::move(mesh)});
        };
        auto dropSheet=[&](const House::Piece& piece) {
            const auto& box=piece.bounds;
            Mesh sheet=piece.surface;
            for (size_t i=0;i<sheet.v.size();i+=8) {
                sheet.v[i]-=box.pos.x;
                sheet.v[i+1]-=box.pos.y;
                sheet.v[i+2]-=box.pos.z;
            }
            fragment(box.pos,box.size,box.skin,{0,-.8f,0},std::move(sheet));
            auto& fallen=debris_.back();
            fallen.axis={0,0,1};
            fallen.restingAngle=piece.roofSide*std::atan2(box.size.y,box.size.x)*180/Tank::pi;
            fallen.spin=fallen.restingAngle*1.6f;
        };
        for (auto& house : houses_) {
            Vec3 offset=hit-house.center;
            if (std::abs(offset.x)>house.width*.5f+2.6f ||
                std::abs(offset.z)>house.depth*.5f+2.6f ||
                offset.y>house.height+4.f) continue;
            bool changed=false;
            for (auto& piece : house.pieces) {
                if (piece.gone) continue;
                const auto& box=piece.bounds;
                Vec3 d=box.pos-hit;
                float distance=std::sqrt(dot(d,d));
                float radius=1.48f+random()*.48f;
                if (piece.masonry) {
                    // A broad, jagged opening near the floor and a narrower rim above.
                    float y=box.pos.y-house.center.y;
                    if (y<1.95f && std::abs(d.y)<1.9f) radius+=.28f;
                    if (distance>radius) continue;
                } else if (piece.roof) {
                    if (hit.y<house.center.y+house.height-.3f ||
                        std::abs(d.z)>1.1f || std::abs(d.x)>house.width*.5f) continue;
                    if (piece.roofSide*offset.x<-.2f) continue;
                } else {
                    Vec3 closest{std::max(0.f,std::abs(d.x)-box.size.x*.5f),
                                 std::max(0.f,std::abs(d.y)-box.size.y*.5f),
                                 std::max(0.f,std::abs(d.z)-box.size.z*.5f)};
                    if (dot(closest,closest)>1.45f*1.45f) continue;
                }
                piece.gone=true;
                changed=true;
                if (piece.roof && !piece.surface.v.empty()) {
                    dropSheet(piece);
                    continue;
                }
                if (piece.glass) {
                    for (int i=0;i<14;i++) {
                        Vec3 pos=box.pos+Vec3{(random()-.5f)*box.size.x,(random()-.5f)*box.size.y,
                                              (random()-.5f)*box.size.z};
                        fragment(pos,{.06f,.09f,.012f},skinId("metal"),
                                 direction*(1+random()*4)+Vec3{random()-1,random()*2,random()});
                    }
                    continue;
                }
                if (!piece.masonry && !piece.surface.v.empty()) continue;
                int count=piece.masonry ? 2 : 1;
                for (int i=0;i<count;i++) {
                    Vec3 size=box.size;
                    Vec3 pos=box.pos;
                    int skin=box.skin;
                    if (piece.masonry) {
                        size={.09f+random()*.16f,.07f+random()*.10f,.1f+random()*.14f};
                        pos.y+=(i-.5f)*box.size.y*.55f;
                        if (i==0) skin=skinId("brick");
                    } else {
                        size={std::min(.9f,size.x),std::min(.7f,size.y),std::min(.9f,size.z)};
                    }
                    Vec3 v=direction*(1.2f+random()*4.f)+normalize(d)*(1.f+random()*2.f);
                    v.y+=random()*3.f;
                    fragment(pos,size,skin,v);
                }
            }
            if (!changed) continue;
            // Flood upwards from the foundation. A connected span can bridge
            // an opening, but an isolated patch of masonry must fall.
            std::vector<size_t> supported;
            std::vector<bool> anchored(house.pieces.size());
            for (size_t i=0;i<house.pieces.size();i++) {
                const auto& cell=house.pieces[i];
                if (!cell.masonry || cell.gone) continue;
                if (cell.bounds.pos.y-cell.bounds.size.y*.5f<=house.center.y+.02f) {
                    supported.push_back(i);
                    anchored[i]=true;
                }
            }
            for (size_t k=0;k<supported.size();k++) {
                const Box& a=house.pieces[supported[k]].bounds;
                for (size_t i=0;i<house.pieces.size();i++) {
                    const auto& cell=house.pieces[i];
                    if (anchored[i] || cell.gone || !cell.masonry) continue;
                    const Box& b=cell.bounds;
                    Vec3 d=b.pos-a.pos, extent=(a.size+b.size)*.5f;
                    if (std::abs(d.x)>extent.x+.005f || std::abs(d.y)>extent.y+.005f ||
                        std::abs(d.z)>extent.z+.005f) continue;
                    anchored[i]=true;
                    supported.push_back(i);
                }
            }
            for (size_t i=0;i<house.pieces.size();i++) {
                auto& cell=house.pieces[i];
                if (cell.gone || !cell.masonry || anchored[i]) continue;
                cell.gone=true;
                fragment(cell.bounds.pos,cell.bounds.size,cell.bounds.skin,{0,-.8f,0});
            }
            // Roof bays lose support if their section of the side wall has fallen.
            for (auto& piece : house.pieces) {
                if (!piece.roof || piece.gone || piece.surface.v.empty()) continue;
                const auto& box=piece.bounds;
                float x=house.center.x+piece.roofSide*house.width*.5f;
                if (std::abs(hit.x-x)>2.1f || std::abs(hit.z-box.pos.z)>1.25f) continue;
                int support=0;
                for (const auto& cell : house.pieces) {
                    if (!cell.masonry || cell.gone) continue;
                    Vec3 p=cell.bounds.pos;
                    if (std::abs(p.x-x)<.25f && std::abs(p.z-box.pos.z)<.7f &&
                        p.y>house.center.y+house.height-.45f) ++support;
                }
                if (support>=2) continue;
                piece.gone=true;
                dropSheet(piece);
            }
            house.fractures.clear();
            house.fractures.mode=GL_TRIANGLES;
            for (const auto& cell : house.pieces) {
                if (cell.gone || !cell.masonry) continue;
                const auto& box=cell.bounds;
                Vec3 horizontal=cell.alongX ? Vec3{1,0,0} : Vec3{0,0,1};
                Vec3 thickness=cell.alongX ? Vec3{0,0,1} : Vec3{1,0,0};
                float span=cell.alongX ? box.size.x : box.size.z;
                for (Vec3 outward : {horizontal,horizontal*-1,Vec3{0,-1,0},Vec3{0,1,0}}) {
                    bool vertical=outward.y!=0;
                    Vec3 edge=box.pos+outward*((vertical ? box.size.y : span)*.5f);
                    Vec3 test=edge+outward*.03f;
                    bool exposed=false;
                    for (const auto& missing : house.pieces) {
                        if (!missing.masonry || !missing.gone) continue;
                        Vec3 d=test-missing.bounds.pos, half=missing.bounds.size*.5f;
                        if (std::abs(d.x)<half.x && std::abs(d.y)<half.y && std::abs(d.z)<half.z) {
                            exposed=true;
                            break;
                        }
                    }
                    if (!exposed) continue;
                    Vec3 tangent=vertical ? horizontal : Vec3{0,1,0};
                    float half=(vertical ? span : box.size.y)*.5f;
                    Vec3 a=edge-tangent*half, b=edge+tangent*half;
                    Vec3 tip=edge+outward*(.04f+random()*.14f)+tangent*((random()-.5f)*half);
                    auto triangle=[&](Vec3 p,Vec3 q,Vec3 r) {
                        Vec3 n=normalize(cross(q-p,r-p));
                        for (Vec3 v : {p,q,r,r,q,p})
                            house.fractures.v.insert(house.fractures.v.end(),
                                {v.x,v.y,v.z,n.x,n.y,n.z,(v.x+v.z)*.5f,v.y*.5f});
                    };
                    Vec3 side=thickness*.19f;
                    triangle(a-side,b-side,tip-side);
                    triangle(a+side,b+side,tip+side);
                    triangle(a-side,a+side,tip-side);
                    triangle(tip-side,a+side,tip+side);
                    triangle(b-side,b+side,tip-side);
                    triangle(tip-side,b+side,tip+side);
                }
            }
            house.rebuild(skinUv_,skinId("brick"));
            shadowsDirty_=true;
            routesDirty_=true;
            impacts_.erase(std::remove_if(impacts_.begin(),impacts_.end(),[&](const Impact& mark){
                Vec3 d=mark.position-hit;
                return dot(d,d)<3.8f;
            }),impacts_.end());
        }
    }

    void updateDebris(float dt) {
        for (auto& piece : debris_) {
            if (piece.settled) continue;
            piece.velocity.y-=9.81f*dt;
            Vec3 next=piece.pos+piece.velocity*dt;
            piece.angle+=piece.spin*dt;
            float radius=piece.mesh.v.empty() ? std::min(.18f,piece.size.y*.5f) : .04f;
            float floor=groundY(next.x,next.z)+radius+.035f;
            if (!piece.mesh.v.empty()) {
                piece.angle=std::clamp(piece.angle,std::min(0.f,piece.restingAngle),
                                       std::max(0.f,piece.restingAngle));
            }
            for (const auto& house : houses_) {
                Vec3 relative=next-house.center;
                if (std::abs(relative.x)>house.width*.5f+1 || std::abs(relative.z)>house.depth*.5f+1)
                    continue;
                if (std::abs(relative.x)<house.width*.5f-.35f && std::abs(relative.z)<house.depth*.5f-.35f)
                    floor=std::max(floor,house.center.y+.18f+radius);
                for (const auto& box : house.collision) {
                    Vec3 d=next-box.pos;
                    if (std::abs(d.x)>box.size.x*.5f+radius || std::abs(d.z)>box.size.z*.5f+radius ||
                        std::abs(d.y)>box.size.y*.5f+radius) continue;
                    float top=box.pos.y+box.size.y*.5f+radius;
                    if (piece.pos.y>=top-.04f && piece.velocity.y<0) floor=std::max(floor,top);
                    else if (std::abs(d.x)>std::abs(d.z)) {
                        next.x=piece.pos.x;
                        piece.velocity.x*=-.25f;
                    } else {
                        next.z=piece.pos.z;
                        piece.velocity.z*=-.25f;
                    }
                }
            }
            if (next.y<=floor) {
                next.y=floor;
                piece.velocity.y*=-.23f;
                piece.velocity.x*=.55f;
                piece.velocity.z*=.55f;
                piece.spin*=.48f;
                if (piece.velocity.y<.45f) {
                    piece.settled=true;
                    if (piece.restingAngle!=0) piece.angle=piece.restingAngle;
                }
            }
            piece.pos=next;
        }
    }

    void drawDebris() const {
        for (const auto& piece : debris_) {
            if (piece.skin<0) continue;
            bindSkin(piece.skin);
            glPushMatrix();
            glTranslatef(piece.pos.x,piece.pos.y,piece.pos.z);
            glRotatef(piece.angle,piece.axis.x,piece.axis.y,piece.axis.z);
            if (piece.mesh.v.empty()) {
                glScalef(piece.size.x,piece.size.y,piece.size.z);
                drawMesh(fragmentMesh_);
            } else drawMesh(piece.mesh);
            glPopMatrix();
        }
    }

    void updateTrees(float dt) {
        for (auto& tree : trees_) {
            if (!tree.fallen || tree.settled) continue;
            const auto& trunk=modelInst_[tree.first];
            tree.angularSpeed+=dt*(1.9f+std::sin(tree.angle)*2.6f);
            tree.angle=std::min(Tank::pi*.5f,tree.angle+tree.angularSpeed*dt);
            Vec3 tip=trunk.pos+tree.direction*(3.9f*trunk.scale*std::sin(tree.angle));
            float support=groundY(tip.x,tip.z)-trunk.pos.y+.18f;
            if (support>0 && std::cos(tree.angle)*3.9f*trunk.scale<support) {
                tree.settled=true;
                tree.angle=std::acos(std::clamp(support/(3.9f*trunk.scale),0.f,1.f));
                tree.angularSpeed=0;
            }
        }
    }

    void drawVegetation() const {
        auto draw=[&](int skin,const Mesh& mesh) {
            bindSkin(skin);
            if (alphaSkin_[skin]) {
                glEnable(GL_ALPHA_TEST);
                glAlphaFunc(GL_GREATER,.4f);
                glDisable(GL_CULL_FACE);
            }
            drawMesh(mesh);
            if (alphaSkin_[skin]) {
                glDisable(GL_ALPHA_TEST);
                if (!std::getenv("ZE_NO_CULL")) glEnable(GL_CULL_FACE);
            }
        };
        for (const auto& batch : vegetation_) draw(batch.first,batch.second);
        for (const auto& tree : trees_) {
            if (!tree.fallen) continue;
            const auto& trunk=modelInst_[tree.first];
            glPushMatrix();
            glTranslatef(trunk.pos.x,trunk.pos.y+.18f,trunk.pos.z);
            Vec3 axis=cross({0,1,0},tree.direction);
            glRotatef(tree.angle*180/Tank::pi,axis.x,axis.y,axis.z);
            glRotatef(trunk.yaw,0,1,0);
            glScalef(trunk.scale,trunk.scale,trunk.scale);
            for (size_t i=tree.first;i<tree.first+2;i++) {
                const auto& part=modelInst_[i];
                draw(part.skin,models_[part.model]);
            }
            glPopMatrix();
        }
    }

    // Test the oriented hull against the world boxes on both sets of axes.
    static bool hullTouches(Vec3 position,float heading,const Box& box,
                            float w=Tank::width,float l=Tank::length) {
        Vec3 f{std::sin(heading),0,-std::cos(heading)}, r{-f.z,0,f.x};
        Vec3 d=box.pos-position, half=box.size*.5f;
        if (d.y+half.y<.03f || d.y-half.y>2.55f) return false;
        if (std::abs(d.x)>std::abs(f.x)*l+std::abs(r.x)*w+half.x ||
            std::abs(d.z)>std::abs(f.z)*l+std::abs(r.z)*w+half.z) return false;
        return std::abs(dot(d,f))<l+std::abs(f.x)*half.x+std::abs(f.z)*half.z &&
               std::abs(dot(d,r))<w+std::abs(r.x)*half.x+std::abs(r.z)*half.z;
    }

    void crushObstacles(Vec3 motion) {
        auto& t=tank_;
        bool changed=false;
        auto pushDirection=[&](Vec3 center) {
            Vec3 radial=center-t.pos;
            radial.y=0;
            Vec3 push=motion+radial*(.2f*std::abs(t.turn));
            return normalize(push);
        };
        for (auto& fence : fences_) {
            if (fence.broken || !hullTouches(t.pos,t.heading,fence.bounds)) continue;
            fence.broken=true;
            changed=true;
            Vec3 push=pushDirection(fence.bounds.pos);
            for (const auto& board : fence.parts) {
                Vec3 velocity=push*(1.6f+std::abs(t.speed)*.58f)+Vec3{0,1.4f,0};
                Vec3 axis=normalize(cross({0,1,0},push));
                if (debris_.size()>=480) debris_.pop_front();
                debris_.push_back({board.pos,velocity,board.size,axis,0,240.f,board.skin,false,{}});
                debris_.back().restingAngle=90.f;
            }
        }
        for (auto& tree : trees_) {
            if (tree.fallen || !hullTouches(t.pos,t.heading,trunkBounds(tree))) continue;
            tree.fallen=true;
            changed=true;
            Vec3 push=pushDirection(modelInst_[tree.first].pos);
            float side=dot(t.right(),modelInst_[tree.first].pos-t.pos);
            tree.direction=normalize(push+t.right()*std::copysign(.65f,side));
            tree.angularSpeed=1.35f+.33f*std::abs(t.speed);
            t.speed*=.85f;
        }
        if (changed) {
            vegetationDirty_=true;
            routesDirty_=true;
        }
    }

    // Fit a support plane to both tracks. Limit suspension travel and lift the
    // chassis on sharp crests so the belly cannot clip through the surface.
    void supportTank(Tank& t) const {
        float heights[2][17];
        float front=0, rear=0, left=0, right=0;
        for (int side : {-1,1}) {
            for (int i=0;i<17;i++) {
                float z=(i-8)*2.63f/8;
                Vec3 point=t.pos+t.right()*(side*1.36f)-t.forward()*z;
                float height=groundY(point.x,point.z)+.035f;
                heights[side>0][i]=height;
                if (i<4) front+=height/8;
                if (i>12) rear+=height/8;
                if (side<0) left+=height/17;
                else right+=height/17;
            }
        }
        t.tilt=std::atan2(front-rear,4.27f);
        t.roll=std::atan2(right-left,2.72f);
        float pitch=std::sin(t.tilt), bank=std::cos(t.tilt)*std::sin(t.roll);
        t.pos.y=(left+right)*.5f;
        for (int side : {-1,1}) for (int i=0;i<17;i++) {
            float z=(i-8)*2.63f/8;
            float offset=heights[side>0][i]-t.pos.y+z*pitch-side*1.36f*bank;
            t.suspension[side>0][i]=std::clamp(offset,-.24f,.15f);
        }
        // Sample actual transformed contact points rather than the horizontal
        // footprint: the pitch and roll also move the wheels sideways.
        const float cp=std::cos(t.tilt), cr=std::cos(t.roll), sr=std::sin(t.roll);
        const Vec3 lateral=t.right(), forward=t.forward();
        auto penetration=[&](float x,float y,float z) {
            float vy=x*sr+y*cr;
            Vec3 point=t.pos+lateral*(x*cr-y*sr)-forward*(z*cp+vy*pitch);
            float height=t.pos.y+vy*cp-z*pitch;
            return groundY(point.x,point.z)+.035f-height;
        };
        float lift=0;
        for (int side : {-1,1}) {
            for (int i=0;i<17;i++) {
                float z=(i-8)*2.63f/8;
                float& offset=t.suspension[side>0][i];
                float contact=0;
                for (float x : {1.10f,1.36f,1.62f})
                    contact=std::max(contact,penetration(side*x,.027f+offset,z));
                offset=std::min(.15f,offset+contact/(cp*cr));
            }
        }
        for (int i=0;i<=64;i++) {
            float z=(i-32)*2.63f/32;
            for (int side : {-1,1}) {
                float offset=t.trackOffset(side,z);
                for (float x : {1.10f,1.36f,1.62f})
                    lift=std::max(lift,penetration(side*x,.027f+offset,z));
            }
            for (float x : {-1.f,-.5f,0.f,.5f,1.f})
                lift=std::max(lift,penetration(x,.275f,z));
        }
        t.pos.y+=lift;
        // Let wheels on the low side droop when the chassis rests on a crest.
        for (int side : {-1,1}) for (int i=0;i<17;i++) {
            float z=(i-8)*2.63f/8;
            float& offset=t.suspension[side>0][i];
            float gap=1e6f;
            for (float x : {1.10f,1.36f,1.62f})
                gap=std::min(gap,-penetration(side*x,.027f+offset,z));
            offset=std::max(-.24f,offset-std::max(0.f,gap-.015f));
        }
        float correction=0;
        for (int side : {-1,1}) for (int i=0;i<=64;i++) {
            float z=(i-32)*2.63f/32;
            for (float x : {1.10f,1.36f,1.62f})
                correction=std::max(correction,penetration(side*x,.027f+t.trackOffset(side,z),z));
        }
        t.pos.y+=correction;
    }

    bool tankBlocked(Vec3 position, float heading,bool truck=false) const {
        Vec3 f{std::sin(heading),0,-std::cos(heading)}, r{-f.z,0,f.x};
        float w=truck ? 1.3f : Tank::width, l=truck ? 3.4f : Tank::length;
        float hx=std::abs(f.x)*l+std::abs(r.x)*w;
        float hz=std::abs(f.z)*l+std::abs(r.z)*w;
        if (std::abs(position.x)+hx>terrainHalf_-4 || std::abs(position.z)+hz>terrainHalf_-4)
            return true;
        for (const auto& house : houses_)
            for (const Box& box : house.obstacles)
                if (hullTouches(position,heading,box,w,l)) return true;
        for (const Box& box : colliders_)
            if (hullTouches(position,heading,box,w,l)) return true;
        for (const Box& box : boxes_)
            if (!box.collides && hullTouches(position,heading,box,w,l)) return true;

        if (truck) {
            for (const auto& fence : fences_)
                if (!fence.broken && hullTouches(position,heading,fence.bounds,w,l)) return true;
            for (const auto& tree : trees_)
                if (!tree.fallen && hullTouches(position,heading,trunkBounds(tree),w,l)) return true;
        }
        if (truck ? tank_.present : launcher_.present) {
            Vec3 other=truck ? tank_.pos : launcher_.pos;
            float yaw=truck ? tank_.heading : launcher_.yaw;
            Vec3 direction{std::sin(yaw),0,-std::cos(yaw)}, side{-direction.z,0,direction.x};
            Vec3 delta=other-position;
            float width=truck ? Tank::width : 1.3f, length=truck ? Tank::length : 3.4f;
            for (Vec3 axis : {f,r,direction,side}) {
                float extent=w*std::abs(dot(axis,r))+l*std::abs(dot(axis,f))+
                             width*std::abs(dot(axis,side))+length*std::abs(dot(axis,direction));
                if (std::abs(dot(axis,delta))>=extent) return false;
            }
            return true;
        }
        return false;
    }

    bool leaveTank() {
        auto& t=tank_;
        for (Vec3 offset : {t.right()*2.6f,t.right()*-2.6f,t.forward()*-4.1f,t.forward()*4.1f}) {
            Player candidate=player_;
            candidate.pos=t.pos+offset;
            candidate.pos.y=groundY(candidate.pos.x,candidate.pos.z)+candidate.half.y;
            auto blocked=[&](const Box& b){return overlaps(candidate,b);};
            if (std::any_of(colliders_.begin(),colliders_.end(),blocked) ||
                std::any_of(boxes_.begin(),boxes_.end(),blocked)) continue;
            bool insideHouse=false;
            for (const auto& fence : fences_) if (!fence.broken && blocked(fence.bounds)) insideHouse=true;
            for (const auto& tree : trees_) if (!tree.fallen && blocked(trunkBounds(tree))) insideHouse=true;
            for (const auto& house : houses_)
                if (std::any_of(house.obstacles.begin(),house.obstacles.end(),blocked)) insideHouse=true;
            if (insideHouse) continue;
            if (std::abs(candidate.pos.x)>terrainHalf_-4 || std::abs(candidate.pos.z)>terrainHalf_-4)
                continue;
            player_=candidate;
            player_.yaw=t.yaw;
            player_.pitch=t.pitch;
            t.driving=t.scoped=false;
            t.speed=t.turn=0;
            routesDirty_=true;
            return true;
        }
        return false;
    }

    void driveLauncher(float dt,const Input& in) {
        auto& l=launcher_;
        float speed=(in.forward ? 10.f : 0.f)-(in.back ? 4.5f : 0.f);
        float turn=float(in.right)-float(in.left);
        l.speed+=std::clamp(speed-l.speed,-dt*6.f,dt*4.f);
        l.steering+=std::clamp(turn-l.steering,-dt*3.f,dt*3.f);
        int steps=std::max(1,int(std::ceil(std::abs(l.speed)*dt/.1f)));
        float step=dt/steps;
        for (int i=0;i<steps;i++) {
            float yaw=l.yaw+l.steering*std::clamp(l.speed*.18f,-1.15f,1.15f)*step;
            Vec3 dir{std::sin(yaw),0,-std::cos(yaw)};
            Vec3 next=l.pos+dir*(l.speed*step);
            next.y=groundY(next.x,next.z)+.035f;
            if (tankBlocked(next,yaw,true)) {
                l.speed=0;
                break;
            }
            l.pos=next;
            l.yaw=yaw;
            l.heading=yaw;
        }
        auto height=[&](Vec3 p){ return groundY(p.x,p.z); };
        l.tilt=std::atan2(height(l.pos+l.forward()*2.2f)-height(l.pos-l.forward()*2.2f),4.4f);
        l.roll=std::atan2(height(l.pos+l.right())-height(l.pos-l.right()),2.f);
        player_.pos=l.pos+Vec3{0,1.4f,0};
    }

    void destroyVehicle(bool isTank) {
        Vec3 pos=isTank ? tank_.pos : launcher_.pos;
        bool inside=isTank ? tank_.driving : launcher_.operating;
        if (isTank) {
            if (tank_.destroyed) return;
            tank_.destroyed=true;
            if (tank_.enemyDriver>=0) {
                auto& driver=soldiers_[tank_.enemyDriver];
                driver.aboard=false;
                driver.feet=tank_.pos+tank_.right()*2.2f;
                driver.damage(100);
                tank_.enemyDriver=-1;
            }
            tank_.driving=tank_.scoped=false;
            tank_.speed=tank_.turn=0;
        } else {
            if (launcher_.destroyed) return;
            launcher_.destroyed=true;
            launcher_.driving=launcher_.operating=launcher_.follow=false;
            launcher_.speed=0;
            launcher_.queued=0;
        }
        tank_.bursts.push_back({pos+Vec3{0,1.25f,0},0,true});
        playWeaponSound(WeaponSound::Explosion);
        if (inside) health_=0;
    }

    void updateLauncher(float dt,const Input& in) {
        auto& l=launcher_;
        if (l.reloadTime>0) {
            l.reloadTime=std::max(0.f,l.reloadTime-dt);
            if (l.reloadTime==0) l.loaded=Launcher::capacity;
        }
        if (in.interact && !tank_.driving && !l.destroyed) {
            if (l.operating) {
                for (Vec3 offset : {l.right()*2.2f,l.right()*-2.2f,l.forward()*-4.3f,l.forward()*4.3f}) {
                    Player candidate=player_;
                    candidate.pos=l.pos+offset;
                    candidate.pos.y=groundY(candidate.pos.x,candidate.pos.z)+candidate.half.y;
                    if (!playerClear(candidate)) continue;
                    player_=candidate;
                    player_.yaw=l.yaw;
                    player_.pitch=0;
                    l.operating=l.driving=l.follow=false;
                    l.speed=l.steering=0;
                    routesDirty_=true;
                    break;
                }
            } else if (l.distance(player_.pos)<1.9f && std::abs(l.pos.y-player_.pos.y)<2.5f) {
                l.operating=true;
                player_.vel={};
                player_.lean=0;
                bobAmp_=0;
            }
        }
        if (l.operating && in.drive && l.queued==0 && l.rockets.empty()) {
            l.driving=!l.driving;
            l.follow=false;
            l.speed=l.steering=0;
        }
        if (l.driving) driveLauncher(dt,in);
        else if (l.operating) {
            player_.pos=l.pos+Vec3{0,1.4f,0};
            if (in.switchView) l.follow=!l.follow;
            l.zoom=in.scope ? 15.f : 29.f;
            if (l.queued==0 && l.rockets.empty()) {
                float dx=(in.right?1.f:0.f)-(in.left?1.f:0.f);
                float dz=(in.back?1.f:0.f)-(in.forward?1.f:0.f);
                l.target.x+=dx*dt*24+in.mouseDX*l.zoom*.0018f;
                l.target.z+=dz*dt*24+in.mouseDY*l.zoom*.0018f;
                float limit=terrainHalf_-Launcher::radius-2;
                l.target.x=std::clamp(l.target.x,-limit,limit);
                l.target.z=std::clamp(l.target.z,-limit,limit);
                l.target.y=groundY(l.target.x,l.target.z);
                Vec3 d=l.target-l.pos;
                if (std::hypot(d.x,d.z)>1) l.heading=std::atan2(d.x,-d.z);
                if (in.reload && l.loaded==0 && l.reloadTime==0) l.reloadTime=Launcher::reload;
                if (in.pressed && l.loaded==Launcher::capacity && l.reloadTime==0) {
                    l.locked=l.target;
                    l.queued=Launcher::capacity;
                    l.next=0;
                }
            }
        }
        if (l.queued>0) {
            l.next-=dt;
            while (l.next<=0 && l.queued>0) {
                float angle=l.random()*2*Launcher::pi;
                float distance=Launcher::radius*std::sqrt(l.random());
                Vec3 end=l.locked+Vec3{distance*std::cos(angle),0,distance*std::sin(angle)};
                end.y=baseGround(end.x,end.z)-1.65f;
                Vec3 start=l.launchPoint(Launcher::capacity-l.loaded);
                l.rockets.push_back({start,end,start,0,1.55f+l.random()*.38f});
                --l.queued;
                --l.loaded;
                l.next+=Launcher::period;
                playWeaponSound(WeaponSound::Rocket);
            }
        }
        for (auto it=l.rockets.begin();it!=l.rockets.end();) {
            it->age+=dt;
            float fraction=std::min(1.f,it->age/it->duration);
            Vec3 next=it->point(fraction), delta=next-it->position;
            float distance=std::sqrt(dot(delta,delta));
            Vec3 direction=normalize(delta);
            float hit=traceScene(it->position,direction,distance);
            bool head=false;
            if (Soldier* victim=traceSoldiers(it->position,direction,hit,head)) hitSoldier(*victim,100);
            if (hit<distance || fraction>=1.f) {
                Vec3 point=it->position+direction*hit;
                if (hit>=distance) point.y=groundY(point.x,point.z);
                tank_.bursts.push_back({point,0,true});
                blastSoldiers(point,6.5f);
                if (std::abs(point.y-groundY(point.x,point.z))<.25f) craterAt(point,true);
                damageHouse(point,direction);
                playWeaponSound(WeaponSound::Explosion);
                it=l.rockets.erase(it);
            } else {
                it->position=next;
                ++it;
            }
        }
    }

    void drawLauncher() {
        const auto& l=launcher_;
        const auto& m=launcherModel_;
        shader_.begin(glIsEnabled(GL_FOG));
        auto part=[&](const Mesh& mesh,const char* skin) {
            bindSkin(skinId(skin));
            drawMesh(mesh);
        };
        glPushMatrix();
        glTranslatef(l.pos.x,l.pos.y,l.pos.z);
        glRotatef(-l.yaw*180/Launcher::pi,0,1,0);
        glRotatef(l.tilt*180/Launcher::pi,1,0,0);
        glRotatef(l.roll*180/Launcher::pi,0,0,1);
        part(m.paint,"armor");
        part(m.trim,"tank_trim");
        part(m.tires,"dark");
        part(m.windows,"avatar_visor");
        glTranslatef(0,2.6f,.7f);
        glRotatef((l.yaw-l.heading)*180/Launcher::pi,0,1,0);
        glRotatef(l.driving ? 0.f : 44.f,1,0,0);
        part(m.rails,"tank_trim");
        for (int i=Launcher::capacity-l.loaded;i<Launcher::capacity;i++) {
            Vec3 p=l.tube(i);
            glPushMatrix();
            glTranslatef(p.x,p.y,p.z);
            part(m.tubes,"armor");
            part(m.rounds,"metal");
            part(m.fins,"tank_trim");
            glPopMatrix();
        }
        glPopMatrix();
        for (const auto& rocket : l.rockets) {
            Vec3 p=rocket.position;
            Vec3 dir=normalize(rocket.point(rocket.age/rocket.duration+.001f)-p);
            glPushMatrix();
            glTranslatef(p.x,p.y,p.z);
            glRotatef(-std::atan2(dir.x,-dir.z)*180/Launcher::pi,0,1,0);
            glRotatef(std::asin(dir.y)*180/Launcher::pi,1,0,0);
            part(m.rocket,"metal");
            glPopMatrix();
        }
        shader_.end();
    }

    void updateTank(float dt, const Input& in) {
        auto& t=tank_;
        t.cycle=std::max(0.f,t.cycle-dt);
        t.blast=std::max(0.f,t.blast-dt*5);
        t.recoil*=std::exp(-dt*6);
        for (auto& burst : t.bursts) burst.age+=dt;
        while (!t.bursts.empty() && t.bursts.front().age>1.3f) t.bursts.pop_front();
        for (auto it=t.flying.begin();it!=t.flying.end();) {
            Vec3 delta=it->velocity*dt+Vec3{0,-4.9f*dt*dt,0};
            it->velocity.y-=9.8f*dt;
            it->age+=dt;
            if (it->hostile) {
                Vec3 dir=normalize(delta);
                float range=std::sqrt(dot(delta,delta));
                float hull=t.driving || launcher_.operating ? vehicleCover(it->pos,dir,range) : range;
                float hit=traceScene(it->pos,dir,hull);
                if (hull<range && hit==hull) {
                    destroyVehicle(t.driving);
                    it=t.flying.erase(it);
                    continue;
                }
                Soldier body;
                body.feet=player_.pos-Vec3{0,player_.half.y,0};
                body.pose.stance=std::clamp((.9f-player_.half.y)/.33f,0.f,1.f);
                bool head=false;
                float playerHit=body.intersect(it->pos,dir,hit,head);
                if (playerHit<hit) health_=0;
                if (playerHit<range) {
                    Vec3 point=it->pos+dir*playerHit;
                    t.bursts.push_back({point});
                    playWeaponSound(WeaponSound::Explosion);
                    if (clearSight(point-dir*.05f,player_.pos) && dot(point-player_.pos,point-player_.pos)<12.f)
                        health_=0;
                    damageHouse(point,dir);
                    it=t.flying.erase(it);
                } else if (it->age>4.f) it=t.flying.erase(it);
                else { it->pos=it->pos+delta; ++it; }
                continue;
            }
            if (traceShot(it->pos,normalize(delta),std::sqrt(dot(delta,delta)),true)) {
                t.bursts.push_back({impacts_.back().position});
                Vec3 hit=impacts_.back().position;
                blastSoldiers(hit,4.8f);
                if (std::abs(hit.y-groundY(hit.x,hit.z))<.2f) craterAt(hit,false);
                damageHouse(hit,normalize(it->velocity));
                it=t.flying.erase(it);
            } else if (it->age>4.f) it=t.flying.erase(it);
            else { it->pos=it->pos+delta; ++it; }
        }
        if (t.destroyed) return;
        if (in.interact && !launcher_.operating && t.enemyDriver<0) {
            if (t.driving) { leaveTank(); return; }
            if (t.distance(player_.pos)<1.9f && std::abs(t.pos.y-player_.pos.y)<2.5f) {
                t.driving=true;
                player_.vel={};
                bobAmp_=0;
            }
        }
        if (t.enemyDriver>=0) {
            updateEnemyTank(dt);
            return;
        }
        if (!t.driving) { supportTank(t); return; }
        t.scoped=in.scope;
        float sensitivity=t.scoped ? .00055f : .002f;
        t.yaw+=in.mouseDX*sensitivity;
        t.pitch=std::clamp(t.pitch-in.mouseDY*sensitivity,-.16f,.39f);
        float speed=(in.forward?8.f:0.f)-(in.back?3.5f:0.f);
        float turn=(in.right?1.f:0.f)-(in.left?1.f:0.f);
        t.speed+=std::clamp(speed-t.speed,-dt*5.f,dt*5.f);
        t.turn+=std::clamp(turn-t.turn,-dt*2.7f,dt*2.7f);
        // A step shorter than a fence board prevents tunnelling on slow frames.
        int steps=std::max(1,(int)std::ceil(dt*(std::abs(t.speed)+Tank::length*std::abs(t.turn))/.09f));
        float step=dt/steps;
        for (int k=0;k<steps;k++) {
            float heading=t.heading+t.turn*step;
            if (!tankBlocked(t.pos,heading)) {
                t.rotation+=heading-t.heading;
                t.heading=heading;
            } else t.turn=0;
            Vec3 next=t.pos+t.forward()*(t.speed*step);
            next.y=groundY(next.x,next.z)+.035f;
            if (!tankBlocked(next,t.heading)) {
                t.pos=next;
                t.travel+=t.speed*step;
            } else t.speed=0;
            if (std::abs(t.speed)+std::abs(t.turn)>.001f)
                crushObstacles(t.forward()*t.speed);
        }
        if (vegetationDirty_) {
            rebuildVegetation();
            vegetationDirty_=false;
        }
        supportTank(t);
        player_.pos=t.pos+Vec3{0,1.4f,0};
        aimRefresh_-=dt;
        if (!t.scoped && aimRefresh_<=0) {
            aimDistance_=traceScene(t.pivot(),t.axis(),250.f);
            bool head=false;
            traceSoldiers(t.pivot(),t.axis(),aimDistance_,head);
            aimRefresh_=.08f;
        }
        if (in.pressed && t.cycle==0 && t.shells>0) {
            --t.shells;
            t.cycle=Tank::reload;
            t.blast=1;
            t.recoil=.32f;
            // Check the whole path from the turret so a close wall stops the shot.
            t.flying.push_back({t.pivot(),t.axis()*185.f});
            playWeaponSound(WeaponSound::Cannon);
        }
    }

    void drawTank() {
        const auto& t=tank_;
        const auto& m=tankModel_;
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_LIGHTING);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glBegin(GL_TRIANGLE_FAN);
        for (int i=-1;i<=36;i++) {
            float angle=i*Tank::pi/18;
            Vec3 point=t.pos;
            if (i>=0) point=point+t.right()*(2.35f*std::cos(angle))+t.forward()*(4.4f*std::sin(angle));
            glColor4f(.04f,.035f,.025f,i<0 ? .8f : 0.f);
            glVertex3f(point.x,groundY(point.x,point.z)+.058f,point.z);
        }
        glEnd();
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_LIGHTING);
        if (!std::getenv("ZE_NO_CULL")) glEnable(GL_CULL_FACE);
        shader_.begin(glIsEnabled(GL_FOG));
        auto part=[&](const Mesh& mesh,const char* skin) {
            bindSkin(skinId(skin));
            drawMesh(mesh);
        };
        glPushMatrix();
        glTranslatef(t.pos.x,t.pos.y,t.pos.z);
        glRotatef(-t.heading*180/Tank::pi,0,1,0);
        glRotatef(t.tilt*180/Tank::pi,1,0,0);
        glRotatef(t.roll*180/Tank::pi,0,0,1);
        part(m.hull,"armor");
        part(m.tracks,"track");
        part(m.trim,"tank_trim");
        part(m.glass,"dark");
        for (int side : {-1,1}) {
            float trackTravel=t.travel-side*1.36f*t.rotation;
            for (int i=0;i<8;i++) {
                glPushMatrix();
                float z=i==0 ? -2.63f : i==7 ? 2.63f : (i-3.5f)*.84f;
                float offset=t.trackOffset(side,z);
                glTranslatef(side*1.36f,(i==0||i==7 ? .64f : .48f)+offset,z);
                glRotatef(-trackTravel*138,1,0,0);
                part(m.wheel,"armor");
                glPopMatrix();
            }
            constexpr float run=5.26f, radius=.49f, arc=Tank::pi*radius;
            for (int i=0;i<86;i++) {
                float distance=std::fmod(i*(2*run+2*arc)/86+trackTravel,2*run+2*arc);
                if (distance<0) distance+=2*run+2*arc;
                float z,y,angle=0;
                if (distance<run) {
                    z=distance-run*.5f; y=.10f;
                } else if (distance<run+arc) {
                    angle=(distance-run)/radius;
                    z=run*.5f+radius*std::sin(angle); y=.59f-radius*std::cos(angle);
                } else if (distance<2*run+arc) {
                    z=run*1.5f+arc-distance; y=1.08f; angle=Tank::pi;
                } else {
                    angle=Tank::pi+(distance-2*run-arc)/radius;
                    z=-run*.5f+radius*std::sin(angle); y=.59f-radius*std::cos(angle);
                }
                glPushMatrix();
                float offset=t.trackOffset(side,z);
                glTranslatef(side*1.36f,y+offset*(1.08f-y)/.98f,z);
                glRotatef(-angle*180/Tank::pi,1,0,0);
                part(m.shoe,"track");
                glPopMatrix();
            }
        }
        glRotatef((t.heading-t.yaw)*180/Tank::pi,0,1,0);
        part(m.turret,"armor");
        part(m.hatch,"tank_trim");
        part(m.markings,"stencil");
        glTranslatef(0,1.94f,0);
        glRotatef((t.yaw-t.heading)*180/Tank::pi,0,1,0);
        glRotatef(-t.roll*180/Tank::pi,0,0,1);
        glRotatef(-t.tilt*180/Tank::pi,1,0,0);
        glRotatef((t.heading-t.yaw)*180/Tank::pi,0,1,0);
        glRotatef(t.pitch*180/Tank::pi,1,0,0);
        glTranslatef(0,0,t.recoil);
        if (!t.scoped) part(m.gun,"armor");
        shader_.end();
        if (t.blast>.65f) {
            glPushMatrix();
            glTranslatef(0,0,-Tank::barrel);
            float scale=t.scoped ? 1.35f : 5.f;
            glScalef(scale,scale,scale);
            drawFlash({});
            glPopMatrix();
        }
        glPopMatrix();
    }

    void updateWeapon(float dt, const Input& in) {

        Equipment& gun=inventory_[active_];
        const Weapon& spec=weapon();
        swing_=std::max(0.f,swing_-dt);
        flash_ = std::max(0.0f,flash_-dt);
        kick_ *= std::exp(-dt*19.0f);
        cooldown_ = std::max(-dt,cooldown_-dt);
        if (active_==(int)Item::Shovel) {
            if (!in.fire || in.pressed) digging_=false;
            if ((in.fire || in.pressed) && swing_<=0) {
                swing_=spec.interval;
            }
            if (swing_<=.38f && swing_+dt>.38f) dig();
            return;
        }
        if (reloadTime_>0) {
            reloadTime_ = std::max(0.0f,reloadTime_-dt);
            if (reloadTime_==0) {
                int count = std::min(spec.capacity-gun.rounds,gun.reserve);
                gun.rounds += count;
                gun.reserve -= count;
            }
            return;
        }
        if (in.reload && gun.rounds<spec.capacity && gun.reserve>0) {
            reloadTime_=spec.reload;
            playWeaponSound(WeaponSound::Reload);
            return;
        }
        if (!in.pressed && (!in.fire || gun.kind!=Item::Rifle)) {
            cooldown_=std::max(0.0f,cooldown_);
            return;
        }
        if (!gun.rounds) {
            if (in.pressed) playWeaponSound(WeaponSound::Empty);
            return;
        }
        if (cooldown_>0.00001f) return;
        cooldown_ = in.pressed ? spec.interval : cooldown_+spec.interval;
        --gun.rounds;
        // A gunshot is a single sound event, not continuous tracking.
        for (auto& soldier : soldiers_) {
            Vec3 offset=player_.pos-soldier.feet;
            if (!soldier.health || dot(offset,offset)>625 || soldier.seesPlayer) continue;
            soldier.lastSeen=player_.pos;
            soldier.alert=5;
            soldier.searchTimer=0;
            soldier.routeTimer=0;
        }
        if (gun.kind==Item::GrenadeLauncher) {
            float yaw=player_.yaw, pitch=player_.pitch;
            Vec3 dir{std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch)};
            enemyRockets_.push_back({eye(),dir*37.f,0,true});
            kick_=1;
            flash_=.05f;
            playWeaponSound(WeaponSound::Rocket);
            return;
        }
        auto noise = [&] { return (skinRand(shotSeed_)/16777216.0f)-0.5f; };
        float spread = 0.003f + bobAmp_*0.017f + (player_.grounded ? 0 : 0.025f);
        bool shotgun=gun.kind==Item::Shotgun;
        if (shotgun) spread+=.075f;
        for (int pellet=0;pellet<(shotgun ? 8 : 1);pellet++) {
            float yaw = player_.yaw + noise()*spread;
            float pitch = player_.pitch + noise()*spread;
            Vec3 direction{std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch)};
            traceShot(eye(),direction,shotgun ? 65.f : 250.f);
        }
        player_.pitch = std::min(1.55f,player_.pitch+spec.recoil+0.004f*bobAmp_);
        player_.yaw += noise()*0.008f;
        kick_=1.0f;
        flash_=0.045f;
        playWeaponSound(WeaponSound::Shot);
    }

    void drawScorch() const {
        if (craters_.empty()) return;
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_LIGHTING);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        for (const auto& crater : craters_) {
            for (int ring=0;ring<12;ring++) {
                glBegin(GL_TRIANGLE_STRIP);
                for (int i=0;i<=40;i++) {
                    float angle=i*Launcher::pi/20;
                    for (int j=0;j<2;j++) {
                        float r=(ring+j)/12.f;
                        float x=crater.center.x+crater.radius*r*std::cos(angle);
                        float z=crater.center.z+crater.radius*r*std::sin(angle);
                        float shade=.04f+.13f*r*r;
                        glColor4f(shade,shade*.82f,shade*.67f,.89f*(1-r*r));
                        glVertex3f(x,groundY(x,z)+.065f,z);
                    }
                }
                glEnd();
            }
        }
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_LIGHTING);
        if (!std::getenv("ZE_NO_CULL")) glEnable(GL_CULL_FACE);
    }

    void drawRocketEffects(const Mat4& view) const {
        if (launcher_.rockets.empty() && tank_.bursts.empty()) return;
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glDepthMask(GL_FALSE);
        Vec3 right{view.m[0],view.m[4],view.m[8]}, up{view.m[1],view.m[5],view.m[9]};
        auto puff=[&](Vec3 center,float radius,float red,float green,float blue,float opacity) {
            glBegin(GL_TRIANGLE_FAN);
            glColor4f(red,green,blue,opacity);
            glVertex3f(center.x,center.y,center.z);
            glColor4f(red,green,blue,0);
            for (int i=0;i<=16;i++) {
                float a=i*Launcher::pi/8;
                Vec3 p=center+(right*std::cos(a)+up*std::sin(a))*radius;
                glVertex3f(p.x,p.y,p.z);
            }
            glEnd();
        };
        for (const auto& rocket : launcher_.rockets) {
            float t=rocket.age/rocket.duration;
            Vec3 axis=normalize(rocket.point(t+.001f)-rocket.position);
            glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
            for (int i=1;i<=38;i++) {
                float age=i*.023f;
                if (age>rocket.age) break;
                Vec3 p=rocket.point(t-age/rocket.duration)+Vec3{age*.7f,age*.6f,0};
                puff(p,.22f+age*.95f,.71f,.69f,.63f,.44f*(1-age));
            }
            glBlendFunc(GL_SRC_ALPHA,GL_ONE);
            for (int i=0;i<12;i++) {
                float f=i/12.f;
                Vec3 p=rocket.position-axis*(.55f+f*2.7f);
                puff(p,.48f-.25f*f,1,.62f-.48f*f,.05f,1-f);
            }
            puff(rocket.position-axis*.86f,.83f,1,.56f,.08f,.75f);
            puff(rocket.position-axis*.86f,.26f,1,1,.82f,1);
        }
        for (const auto& burst : tank_.bursts) {
            float t=burst.age;
            float size=burst.grenade ? .52f : (burst.rocket ? 1.65f : 1.f);
            Vec3 p=burst.pos+Vec3{0,.45f+t*1.3f,0};
            glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
            for (int i=0;i<15;i++) {
                float a=i*2.4f, spread=(.25f+t*1.85f)*size;
                Vec3 center=p+right*(std::cos(a)*spread)+up*(std::sin(a)*spread);
                center.y+=t*(i%4);
                puff(center,(.55f+t*1.6f)*size,.24f,.21f,.17f,.68f*(1-t/1.3f));
            }
            if (t<.48f) {
                glBlendFunc(GL_SRC_ALPHA,GL_ONE);
                float fade=1-t/.48f;
                puff(p,(1.6f+3*t)*size,1,.32f,.035f,fade);
                for (int i=0;i<10;i++) {
                    float a=i*2.4f;
                    Vec3 center=p+(right*std::cos(a)+up*std::sin(a))*((.4f+t*3)*size);
                    puff(center,(1.2f+t)*size,1,.56f,.055f,fade*.9f);
                }
                puff(p,1.35f*size,1,.95f,.6f,fade);
            }
        }
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glEnable(GL_LIGHTING);
        glEnable(GL_TEXTURE_2D);
        if (!std::getenv("ZE_NO_CULL")) glEnable(GL_CULL_FACE);
    }

    void drawLauncherSight(int w,int h) const {
        draw2D(w,h);
        if (launcher_.driving) {
            glEnable(GL_BLEND);
            glColor4f(.05f,.06f,.05f,.84f);
            hudRect(w*.5f-h*.18f,h*.05f,h*.36f,h*.058f);
            glColor3f(.96f,.86f,.65f);
            drawHudText("F   Перейти к наведению",w*.5f,h*.079f,h*.024f,true);
            glDisable(GL_BLEND);
            return;
        }
        if (launcher_.follow) return;
        float x=w*.5f,y=h*.5f,r=h*.5f*Launcher::radius/launcher_.zoom;
        bool locked=launcher_.queued>0 || !launcher_.rockets.empty();
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glBegin(GL_TRIANGLE_FAN);
        glColor4f(.95f,.28f,.06f,.08f);
        glVertex2f(x,y);
        glColor4f(.95f,.28f,.06f,.17f);
        for (int i=0;i<=120;i++) {
            float a=i*Launcher::pi/60;
            glVertex2f(x+r*std::cos(a),y+r*std::sin(a));
        }
        glEnd();
        glLineWidth(std::max(2.f,h*.0025f));
        glColor4f(1,locked ? .4f : .76f,.19f,.96f);
        glBegin(GL_LINE_LOOP);
        for (int i=0;i<120;i++) {
            float a=i*Launcher::pi/60;
            glVertex2f(x+r*std::cos(a),y+r*std::sin(a));
        }
        glEnd();
        glBegin(GL_LINES);
        for (int i=0;i<24;i++) {
            float angle=i*Launcher::pi/12, c=std::cos(angle),s=std::sin(angle);
            float length=i%6==0 ? .13f : .045f;
            glVertex2f(x+r*c,y+r*s);
            glVertex2f(x+r*(1-length)*c,y+r*(1-length)*s);
        }
        for (int sign : {-1,1}) {
            glVertex2f(x+sign*r*.035f,y);glVertex2f(x+sign*r*.23f,y);
            glVertex2f(x,y+sign*r*.035f);glVertex2f(x,y+sign*r*.23f);
        }
        glEnd();
        glLineWidth(1);
        glDisable(GL_BLEND);
    }

    void drawImpacts() {
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        for (const auto& burst : tank_.bursts) {
            float t=burst.age;
            glBegin(GL_POINTS);
            for (int i=0;i<120;i++) {
                float a=i*2.4f, speed=1.5f+(i%11)*.4f;
                Vec3 p=burst.pos+Vec3{std::cos(a)*speed,2.f+i%7,std::sin(a)*speed}*t;
                p.y-=4.9f*t*t;
                glColor4f(1,.58f,.16f,std::max(0.f,1-t*1.8f));
                glVertex3f(p.x,p.y,p.z);
            }
            glEnd();
            Vec3 right{std::cos(tank_.yaw),0,std::sin(tank_.yaw)};
            for (int i=0;i<12;i++) {
                float a=i*2.4f, spread=.3f+t*2.f;
                Vec3 p=burst.pos+right*(std::cos(a)*spread)+Vec3{0,.2f+t*(1+i%4)+.4f*std::sin(a),0};
                glBegin(GL_TRIANGLE_FAN);
                glColor4f(.52f,.44f,.34f,.78f*(1-t/1.3f));
                glVertex3f(p.x,p.y,p.z);
                glColor4f(.55f,.49f,.43f,0);
                for (int j=0;j<=16;j++) {
                    float angle=j*Tank::pi/8, radius=.65f+t*1.6f;
                    Vec3 pt=p+right*(radius*std::cos(angle))+Vec3{0,radius*std::sin(angle),0};
                    glVertex3f(pt.x,pt.y,pt.z);
                }
                glEnd();
            }
        }
        for (const auto& hit : impacts_) {
            Vec3 n=hit.normal;
            Vec3 u=normalize(cross(n,std::fabs(n.y)>0.9f ? Vec3{1,0,0} : Vec3{0,1,0}));
            Vec3 v=cross(n,u);
            auto disk = [&](Vec3 p, float radius, float alpha) {
                glBegin(GL_TRIANGLE_FAN);
                glColor4f(0.12f,0.10f,0.08f,alpha);
                glVertex3f(p.x,p.y,p.z);
                glColor4f(0.32f,0.28f,0.23f,0.0f);
                for (int i=0;i<=12;i++) {
                    float angle=i*0.523599f;
                    Vec3 pt=p+(u*std::cos(angle)+v*std::sin(angle))*radius;
                    glVertex3f(pt.x,pt.y,pt.z);
                }
                glEnd();
            };
            disk(hit.position,0.044f,1);
            if (hit.age<0.32f) {
                glBegin(GL_POINTS);
                glColor4f(0.92f,0.79f,0.58f,1-hit.age/0.32f);
                for (int i=0;i<18;i++) {
                    Vec3 p=hit.position+(n*(0.6f+i*0.06f)+u*std::sin(i*7.0f)+v*std::cos(i*4.0f))*hit.age;
                    p.y-=4.9f*hit.age*hit.age;
                    glVertex3f(p.x,p.y,p.z);
                }
                glEnd();
            }
        }
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glEnable(GL_LIGHTING);
        glEnable(GL_TEXTURE_2D);
        if (!std::getenv("ZE_NO_CULL")) glEnable(GL_CULL_FACE);
    }
    struct AvatarPose {
        Vec3 feet;
        float yawDeg = 0, gait = 0;
    };
    struct Player {
        Vec3 pos, half{0.4f, 0.9f, 0.4f};
        Vec3 vel;
        float yaw = 0, pitch = 0;
        bool grounded = false;
        float lean=0, climb=0, climbTop=0;
        Vec3 climbStart, climbEnd;
    };

    struct ModelInst {
        int model = -1, skin = -1;
        Vec3 pos;
        float scale = 1, yaw = 0;
        int tree=-1;
    };
    struct Fence {
        Box bounds;
        std::vector<Box> parts;
        bool broken=false;
    };
    struct Tree {
        size_t first;
        bool fallen=false, settled=false;
        Vec3 direction{};
        float angle=0, angularSpeed=0;
    };
    std::vector<Fence> fences_;
    std::vector<Tree> trees_;
    std::map<int,Mesh> vegetation_;
    bool vegetationDirty_=false;
    Box trunkBounds(const Tree& tree) const {
        const auto& model=modelInst_[tree.first];
        return {model.pos+Vec3{0,1.9f*model.scale,0},
                Vec3{.52f,3.8f,.52f}*model.scale,model.skin};
    }

    static void drawMesh(const Mesh& mesh) {
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glVertexPointer(3, GL_FLOAT, 8 * sizeof(float), mesh.v.data());
        glNormalPointer(GL_FLOAT, 8 * sizeof(float), mesh.v.data() + 3);
        glTexCoordPointer(2, GL_FLOAT, 8 * sizeof(float), mesh.v.data() + 6);
        glDrawArrays(mesh.mode, 0, mesh.vertexCount());
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }

    void drawEquipment(Item kind) const {
        auto part=[&](const Mesh& mesh, const char* material) {
            int skin=skinId(material);
            if (skin<0 || mesh.v.empty()) return;
            glBindTexture(GL_TEXTURE_2D,skins_[skin]);
            drawMesh(mesh);
        };
        const auto& m=equipmentModels_;
        switch (kind) {
            case Item::Rifle:
                part(viewModelObj_,"gunmetal");
                part(magazine_,"gunmetal");
                part(furniture_,"wood");
                break;
            case Item::Shovel:
                part(m.handle,"wood");
                part(m.blade,"metal");
                break;
            case Item::Pistol:
                part(m.pistol,"gunmetal");
                break;
            case Item::Shotgun:
                part(m.stock,"wood");
                part(m.shotgun,"gunmetal");
                break;
            case Item::GrenadeLauncher:
                glPushMatrix();
                glTranslatef(-.13f,-1.39f,0);
                part(soldierModel_.launcherTube,"gunmetal");
                part(soldierModel_.launcherGrip,"wood");
                part(soldierModel_.warhead,"armor");
                glPopMatrix();
                break;
        }
    }

    void drawPickups() const {
        for (const Pickup& pickup : pickups_) {
            Vec3 pos=pickup.position;
            pos.y=groundY(pos.x,pos.z)+.105f;
            glPushMatrix();
            glTranslatef(pos.x,pos.y,pos.z);
            glRotatef(-pickup.yaw*57.29578f,0,1,0);
            glRotatef(90,0,0,1);
            if (pickup.item.kind==Item::Shotgun) glTranslatef(0,0,.24f);
            drawEquipment(pickup.item.kind);
            glPopMatrix();
            glDisable(GL_TEXTURE_2D);
            glDisable(GL_LIGHTING);
            glColor3f(.98f,.77f,.35f);
            glBegin(GL_LINES);
            for (float side : {-1.f,1.f}) {
                glVertex3f(pos.x,pos.y+.13f,pos.z);
                glVertex3f(pos.x+side*.06f,pos.y+.19f,pos.z);
            }
            glEnd();
            glColor3f(1,1,1);
            glEnable(GL_LIGHTING);
            glEnable(GL_TEXTURE_2D);
        }
    }

    void drawAvatar(const Vec3& feet, float yawDeg, float gait, bool local=false) {
        auto part = [&](const Mesh& mesh, const char* material) {
            int skin=skinId(material);
            if (skin<0 || mesh.vertexCount()==0) return;
            glBindTexture(GL_TEXTURE_2D,skins_[skin]);
            drawMesh(mesh);
        };
        glPushMatrix();
        glTranslatef(feet.x,feet.y,feet.z);
        glRotatef(-yawDeg,0,1,0);
        float crouch=local ? std::clamp((.9f-player_.half.y)/.33f,0.f,1.f) : 0;
        float climbing=local ? std::sin(player_.climb*Tank::pi) : 0;
        glPushMatrix();
        if (local) {
            glTranslatef(0,-.44f*crouch-.3f*climbing,0);
            glTranslatef(0,1.13f,0);
            glRotatef(-player_.lean*22.f,0,0,1);
            glRotatef(-climbing*28.f,1,0,0);
            glTranslatef(0,-1.13f,0);
        }
        glPushMatrix();
        if (local) {
            glTranslatef(0,1.13f,0);
            glRotatef(std::clamp(player_.pitch*57.29578f,-52.0f,52.0f),1,0,0);
            glTranslatef(0,-1.13f,0);
        }
        part(avatarMeshes_.jacket,"avatar_jacket");
        part(avatarMeshes_.vest,"avatar_vest");
        part(avatarMeshes_.hood,"avatar_hood");
        part(avatarMeshes_.mask,"avatar_mask");
        part(avatarMeshes_.visor,"avatar_visor");
        part(avatarMeshes_.gloves,"avatar_glove");
        glPopMatrix();
        if (avatarGun_.vertexCount()>0 && !climbing) {
            glBindTexture(GL_TEXTURE_2D,skins_[skinId("gunmetal")]);
            glPushMatrix();
            if (local) {
                glTranslatef(0,1.13f,0);
                glRotatef(std::clamp(player_.pitch*57.29578f,-52.0f,52.0f),1,0,0);
                glTranslatef(0,-1.13f,0);
            }
            Item kind=local ? inventory_[active_].kind : Item::Rifle;
            if (kind==Item::Rifle) {
                glTranslatef(.13f,1.27f,-.48f);
                drawMesh(avatarGun_);
                if (local && flash_>0) drawFlash({0,.10f,-.47f});
            } else {
                glTranslatef(.13f,1.28f,-.27f);
                if (kind==Item::Shovel) glRotatef(-24.f-30.f*swing_,1,0,0);
                drawEquipment(kind);
                if (flash_>0) drawFlash(kind==Item::Pistol ? Vec3{0,.03f,-.20f} : Vec3{0,.08f,-.78f});
            }
            glPopMatrix();
        }
        glPopMatrix();
        if (local && (crouch>0 || climbing>0) && !soldierModel_.jacket.v.empty()) {
            Soldier pose;
            pose.pose.stance=std::max(crouch,climbing*.7f);
            float step=std::sin(gait)*.16f;
            pose.boots[0].sole={-.11f,0,-.24f*pose.pose.stance+step};
            pose.boots[1].sole={.11f,0,.24f*pose.pose.stance-step};
            glTranslatef(0,pose.pose.hip(),0);
            for (int i=0;i<2;i++) soldierModel_.drawLeg(i,pose,0,part);
            glPopMatrix();
            return;
        }
        for (int side : {-1,1}) {
            glPushMatrix();
            glTranslatef(0,0.96f,0);
            glRotatef(std::sin(gait)*side*14.0f,1,0,0);
            part(side<0 ? avatarMeshes_.leftLeg : avatarMeshes_.rightLeg,"avatar_pants");
            part(side<0 ? avatarMeshes_.leftPad : avatarMeshes_.rightPad,"avatar_vest");
            part(side<0 ? avatarMeshes_.leftBoot : avatarMeshes_.rightBoot,"avatar_boot");
            glPopMatrix();
        }
        glPopMatrix();
    }

    static bool overlaps(const Player& p, const Box& c) {
        return std::fabs(p.pos.x - c.pos.x) < p.half.x + c.size.x / 2 &&
               std::fabs(p.pos.y - c.pos.y) < p.half.y + c.size.y / 2 &&
               std::fabs(p.pos.z - c.pos.z) < p.half.z + c.size.z / 2;
    }

    void moveAxis(Player& p, int axis, float delta) {
        if (delta == 0) return;
        float* coord = axis == 0 ? &p.pos.x : axis == 1 ? &p.pos.y : &p.pos.z;
        float* vel = axis == 0 ? &p.vel.x : axis == 1 ? &p.vel.y : &p.vel.z;
        float half = axis == 0 ? p.half.x : axis == 1 ? p.half.y : p.half.z;
        *coord += delta;
        auto resolve=[&](const Box& c) {
            if (!overlaps(p, c)) return;
            float cHalf = axis == 0 ? c.size.x / 2 : axis == 1 ? c.size.y / 2 : c.size.z / 2;
            const float* cCoord = axis == 0 ? &c.pos.x : axis == 1 ? &c.pos.y : &c.pos.z;
            float cc = *cCoord;
            if (delta > 0) *coord = cc - cHalf - half - 0.001f;
            else *coord = cc + cHalf + half + 0.001f;
            *vel = 0;
            if (axis == 1 && delta < 0) p.grounded = true;
        };
        for (const auto& soldier : soldiers_) if (soldier.health>0 && !soldier.aboard) resolve(soldier.bounds());
        for (const Box& c : colliders_) resolve(c);
        for (const auto& fence : fences_) if (!fence.broken) resolve(fence.bounds);
        for (const auto& tree : trees_) if (!tree.fallen) resolve(trunkBounds(tree));
        for (const auto& house : houses_)
            for (const auto& c : house.collision) resolve(c);
    }

    // Оружие рисуется в пространстве камеры (без поворота view) —
    // зафиксировано на экране и не качается при обзоре.
    void drawViewModel() {
        if (std::getenv("ZE_NO_VM")) return;
        glDisable(GL_FOG);
        glClear(GL_DEPTH_BUFFER_BIT);
        glDepthFunc(GL_LESS);
        glMatrixMode(GL_PROJECTION);
        glLoadMatrixf(mat4Perspective(62.0f*0.017453293f,aspect_,0.025f,5.0f).m);
        glMatrixMode(GL_MODELVIEW);
        const float gunAmbient[4]={0.72f,0.72f,0.73f,1};
        const float gunDiffuse[4]={0.94f,0.94f,0.94f,1};
        glMaterialfv(GL_FRONT_AND_BACK,GL_AMBIENT,gunAmbient);
        glMaterialfv(GL_FRONT_AND_BACK,GL_DIFFUSE,gunDiffuse);
        float bobY = std::sin(bobPhase_ * 2.0f) * 0.014f * bobAmp_;
        float bobX = std::cos(bobPhase_) * 0.009f * bobAmp_;
        float lower = reloadTime_>0 ? std::sin(reloadTime_*3.14159265f/weapon().reload) : 0;
        glLoadIdentity();
        glTranslatef(bobX,bobY-0.18f*lower,0.028f*kick_);
        glRotatef(-player_.lean*9.f,0,0,1);
        glRotatef(1.7f*kick_-10.0f*lower,1,0,0);
        glRotatef(22.0f*lower,0,0,1);
        glTranslatef(0.065f,0.046f,-0.035f);
        glRotatef(8.0f,0,1,0);
        auto drawArmPart = [&](const Mesh& mesh, const char* material) {
            int skin=skinId(material);
            if (skin<0 || mesh.vertexCount()==0) return;
            glBindTexture(GL_TEXTURE_2D,skins_[skin]);
            drawMesh(mesh);
        };
        if (player_.climb>0) {
            glLoadIdentity();
            float t=std::sin(player_.climb*Tank::pi);
            glTranslatef(0,.15f*t,-.07f);
            drawArmPart(avatarMeshes_.firstSleeves,"avatar_jacket");
            drawArmPart(avatarMeshes_.supportSleeve,"avatar_jacket");
            drawArmPart(avatarMeshes_.firstGloves,"avatar_glove");
            drawArmPart(avatarMeshes_.supportGlove,"avatar_glove");
            glEnable(GL_FOG);
            return;
        }
        Item kind=inventory_[active_].kind;
        if (kind==Item::Shovel || kind==Item::Pistol) {
            bool shovel=kind==Item::Shovel;
            const auto& m=equipmentModels_;
            if (shovel) {
                float phase=1-swing_/weapon().interval;
                float stroke=std::sin(phase*Tank::pi);
                glTranslatef(-.055f*stroke,-.075f*stroke,-.14f*stroke);
                glRotatef(26.f*std::sin(phase*2*Tank::pi),1,0,0);
                glRotatef(-14.f*stroke,0,0,1);
            }
            drawArmPart(shovel ? m.shovelSleeves : m.pistolSleeves,"avatar_jacket");
            drawArmPart(shovel ? m.shovelGloves : m.pistolGloves,"avatar_glove");
            if (shovel) {
                glTranslatef(.21f,-.30f,-.43f);
                glRotatef(33,0,1,0);
                glRotatef(6,1,0,0);
                glRotatef(52,0,0,1);
            } else glTranslatef(.105f,-.25f,-.56f);
            drawEquipment(kind);
            if (flash_>0) drawFlash({0,.03f,-.2f});
            glEnable(GL_FOG);
            return;
        }
        drawArmPart(avatarMeshes_.firstSleeves,"avatar_jacket");
        glPushMatrix();
        glTranslatef(0,-0.12f*lower,0.15f*lower);
        drawArmPart(avatarMeshes_.supportSleeve,"avatar_jacket");
        drawArmPart(avatarMeshes_.supportGlove,"avatar_glove");
        glPopMatrix();

        if (kind==Item::GrenadeLauncher) {
            glPushMatrix();
            glTranslatef(.18f,-.21f,-.22f);
            drawEquipment(kind);
            if (flash_>0) drawFlash({0,0,-1.18f});
            glPopMatrix();
        } else if (kind==Item::Shotgun) {
            glPushMatrix();
            glTranslatef(.18f,-.26f,-.45f);
            drawEquipment(kind);
            if (flash_>0) drawFlash({0,.08f,-.78f});
            glPopMatrix();
        } else if (viewModelObj_.vertexCount() > 0 && vmSkin_ >= 0) {
            shader_.begin(false);
            bindSkin(vmSkin_);
            glPushMatrix();
            // Покачивание при движении: вертикаль на двойной частоте,
            // горизонталь на одинарной; амплитуда растёт со скоростью.
            if (vmCentered_) {
                // Затылок за плоскостью камеры — видна только средняя часть.
                glTranslatef(0.18f, -0.27f, -0.66f);
            } else {
                glTranslatef(0.2f, -0.3f, -0.35f);
            }
            const float specular[4]={.24f,.24f,.22f,1};
            const float matte[4]={0,0,0,1};
            glMaterialfv(GL_FRONT_AND_BACK,GL_SPECULAR,specular);
            glMaterialf(GL_FRONT_AND_BACK,GL_SHININESS,28);
            drawMesh(viewModelObj_);
            if (magazine_.vertexCount()) {
                glPushMatrix();
                glTranslatef(0,-0.23f*lower,0.07f*lower);
                glRotatef(16.0f*lower,1,0,0);
                drawMesh(magazine_);
                glPopMatrix();
            }
            glMaterialfv(GL_FRONT_AND_BACK,GL_SPECULAR,matte);
            if (furniture_.vertexCount()) {
                int wood=skinId("wood");
                if (wood>=0) bindSkin(wood);
                drawMesh(furniture_);
            }
            shader_.end();
            glPopMatrix();
            if (flash_>0) drawFlash({0.18f,-0.17f,-0.66f-vmZHalf_});
        } else {
            if (!viewModel_.vertexCount()) appendBox(viewModel_, {0, 0, 0}, {1, 1, 1}, 1.0f, false);
            int metal = skinId("metal");
            if (metal >= 0) glBindTexture(GL_TEXTURE_2D, skins_[metal]);
            auto part = [&](float x, float y, float z, float sx, float sy, float sz) {
                glLoadIdentity();
                glTranslatef(x, y, z);
                glScalef(sx, sy, sz);
                drawMesh(viewModel_);
            };
            part(0.19f, -0.22f, -0.58f, 0.055f, 0.075f, 0.28f);  // кожух/ствол
            part(0.19f, -0.345f, -0.45f, 0.05f, 0.15f, 0.075f);  // рукоять
        }
        drawArmPart(avatarMeshes_.firstGloves,"avatar_glove");
        glDepthFunc(GL_LESS);
        glEnable(GL_FOG);
    }

    static void draw2D(int w, int h) {
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(0, w, 0, h, -1, 1);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_FOG);
    }

    static void drawFlash(Vec3 muzzle) {
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glDepthMask(GL_FALSE);
        glBegin(GL_TRIANGLE_FAN);
        glColor4f(1,0.93f,0.63f,1);
        glVertex3f(muzzle.x,muzzle.y,muzzle.z);
        glColor4f(1,0.38f,0.04f,0);
        for (int i=0;i<=24;i++) {
            float a=i*0.261799f, r=i%2 ? 0.066f : 0.14f;
            glVertex3f(muzzle.x+r*std::cos(a),muzzle.y+r*std::sin(a),muzzle.z-0.08f);
        }
        glEnd();
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glEnable(GL_LIGHTING);
        glEnable(GL_TEXTURE_2D);
        if (!std::getenv("ZE_NO_CULL")) glEnable(GL_CULL_FACE);
    }

    void drawSight(int w, int h) const {
        draw2D(w,h);
        float x=w*.5f, y=h*.5f, r=h*.46f;
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        if (tank_.scoped) {
            glBegin(GL_QUAD_STRIP);
            for (int i=0;i<=160;i++) {
                float a=i*Tank::pi/80, c=std::cos(a), s=std::sin(a);
                glColor4f(.018f,.024f,.02f,1);
                glVertex2f(x+c*r,y+s*r);
                glVertex2f(x+c*w*2,y+s*w*2);
            }
            glEnd();
            glBegin(GL_QUAD_STRIP);
            for (int i=0;i<=160;i++) {
                float a=i*Tank::pi/80, c=std::cos(a), s=std::sin(a);
                glColor4f(.06f,.08f,.055f,.05f);
                glVertex2f(x+c*r*.75f,y+s*r*.75f);
                glColor4f(.025f,.03f,.025f,.84f);
                glVertex2f(x+c*r,y+s*r);
            }
            glEnd();
        } else {
            // Project the barrel line into the elevated chase camera.
            y+=h*.5f*std::clamp(aimOffset_,-.73f,.73f);
            r=h*.12f;
        }
        auto reticle=[&](float thickness) {
            glLineWidth(thickness);
            glBegin(GL_LINES);
            auto line=[&](float x1,float y1,float x2,float y2) {
                glVertex2f(x+x1*r,y+y1*r); glVertex2f(x+x2*r,y+y2*r);
            };
            for (int side : {-1,1}) {
                line(side*.045f,0,side*.95f,0);
                line(0,side*.05f,0,side*.92f);
                for (int i=1;i<=12;i++) {
                    float d=i*.055f, size=i%4==0 ? .045f : .017f;
                    line(side*d,-size,side*d,size);
                    if (tank_.scoped) line(-size,-d,size,-d);
                }
                line(side*.042f,-.044f,0,0);
                line(side*.045f,.055f,side*.095f,.055f);
            }
            glEnd();
        };
        glColor4f(.02f,.03f,.02f,.9f);
        reticle(std::max(3.f,h*.004f));
        glColor4f(.8f,.9f,.7f,.92f);
        reticle(std::max(1.f,h*.0016f));
        glLineWidth(1);
        glDisable(GL_BLEND);
    }

    static void hudRect(float x,float y,float width,float height) {
        glBegin(GL_QUADS);
        glVertex2f(x,y); glVertex2f(x+width,y);
        glVertex2f(x+width,y+height); glVertex2f(x,y+height);
        glEnd();
    }

    void drawInventory(int w,int h) const {
        draw2D(w,h);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(.018f,.024f,.02f,.58f);
        hudRect(0,0,w,h);
        float s=std::min(w/550.f,h/420.f);
        float x=w*.5f-210*s, y=h*.5f+184*s;
        glColor4f(.06f,.075f,.068f,.97f);
        hudRect(x,y-369*s,420*s,369*s);
        glColor3f(.85f,.69f,.38f);
        hudRect(x,y-3*s,420*s,3*s);
        drawHudText("ИНВЕНТАРЬ",x+20*s,y-30*s,21*s);
        glColor3f(.68f,.71f,.64f);
        drawHudText("Магазин / запас",x+267*s,y-30*s,14*s);
        for (int i=0;i<5;i++) {
            float row=y-(80+i*49)*s;
            bool selected=i==active_;
            if (selected) glColor3f(.31f,.29f,.19f);
            else glColor3f(.105f,.126f,.107f);
            hudRect(x+14*s,row-21*s,392*s,43*s);
            if (selected) {
                glColor3f(.98f,.79f,.43f);
                hudRect(x+14*s,row-21*s,3*s,43*s);
            } else if (owned_[i]) glColor3f(.9f,.91f,.86f);
            else glColor3f(.54f,.58f,.52f);
            drawHudText(std::to_string(i+1).c_str(),x+39*s,row,18*s,true);
            drawHudText(weapons[i].name,x+68*s,row,18*s);
            const auto& item=inventory_[i];
            std::string info=owned_[i] ? (weapons[i].capacity ?
                std::to_string(item.rounds)+" / "+std::to_string(item.reserve) : "Инструмент") : "Нет в рюкзаке";
            drawHudText(info.c_str(),x+324*s,row,15*s,true);
        }
        glColor3f(.82f,.83f,.77f);
        drawHudText("1–5   Выбрать     Tab   Закрыть",w*.5f,y-335*s,15*s,true);
        glDisable(GL_BLEND);
    }

    void drawEntryHint(int w,int h) const {
        if (tank_.driving || launcher_.operating) return;
        int gun=nearFieldGun();
        if (gun>=0) {
            float s=h/540.f;
            glEnable(GL_BLEND);
            glColor4f(.04f,.05f,.04f,.85f);
            hudRect(w*.5f-115*s,h*.37f-17*s,230*s,34*s);
            glColor3f(.96f,.81f,.5f);
            std::string label=std::string("E   Взять   •   ")+guns_[gun].name();
            drawHudText(label.c_str(),w*.5f,h*.37f,15*s,true);
            glDisable(GL_BLEND);
            return;
        }
        int index=nearestPickup();
        int ammo=nearestPickup(true);
        if (ammo>=0) {
            float s=std::min(h/540.f,w/580.f);
            glEnable(GL_BLEND);
            glColor4f(.04f,.05f,.04f,.85f);
            hudRect(w*.5f-115*s,h*.37f+19*s,230*s,34*s);
            glColor3f(.96f,.81f,.5f);
            const auto& item=pickups_[ammo].item;
            std::string text=std::string("F   Боезапас   +")+std::to_string(item.rounds+item.reserve);
            drawHudText(text.c_str(),w*.5f,h*.37f+36*s,15*s,true);
            glDisable(GL_BLEND);
        }
        if (index>=0) {
            float s=std::min(h/540.f,w/580.f);
            float x=w*.5f, y=h*.37f;
            glEnable(GL_BLEND);
            glColor4f(.04f,.05f,.04f,.85f);
            hudRect(x-115*s,y-17*s,230*s,34*s);
            glColor3f(.96f,.81f,.5f);
            drawHudText("E   Подобрать",x-102*s,y,15*s);
            glColor3f(.92f,.93f,.87f);
            drawHudText(weapons[(int)pickups_[index].item.kind].name,x+55*s,y,15*s,true);
            glDisable(GL_BLEND);
            return;
        }
        if ((!tank_.present || tank_.destroyed || tank_.enemyDriver>=0 || tank_.distance(player_.pos)>=1.9f) &&
            (!launcher_.present || launcher_.destroyed || launcher_.distance(player_.pos)>=1.9f)) return;
        float s=h/180.f, x=w*.5f, y=h*.25f;
        glBegin(GL_QUADS);
        auto rect=[&](float left,float bottom,float width,float height) {
            glVertex2f(x+left*s,y+bottom*s); glVertex2f(x+(left+width)*s,y+bottom*s);
            glVertex2f(x+(left+width)*s,y+(bottom+height)*s); glVertex2f(x+left*s,y+(bottom+height)*s);
        };
        glColor3f(.09f,.11f,.09f); rect(-6,-6,12,12);
        glColor3f(.94f,.87f,.62f); rect(-2,-3,1,6);
        for (int i=-1;i<=1;i++) rect(-1,i*2.5f-.5f,3,1);
        glEnd();
    }

    void drawAmmo(int w,int h) const {
        const char* digits[] = {
            "111101101101111","010110010010111","111001111100111","111001111001111",
            "101101111001001","111100111001111","111100111101111","111001001001001",
            "111101111101111","111101111001111"};
        float s=std::max(2.0f,h/220.0f), x=w-33*s, y=5*s;
        auto rect=[](float x,float y,float width,float height) {
            glVertex2f(x,y); glVertex2f(x+width,y);
            glVertex2f(x+width,y+height); glVertex2f(x,y+height);
        };
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        if (!tank_.driving && !launcher_.operating) {
            glColor4f(.055f,.066f,.062f,.84f);
            hudRect(x-10*s,y+10*s,38*s,7*s);
            glColor3f(.95f,.89f,.7f);
            drawHudText(weapon().name,x+9*s,y+13.5f*s,3.8f*s,true);
            if (!weapon().capacity) {
                hudRect(x-10*s,y+9*s,38*s,.45f*s);
                glDisable(GL_BLEND);
                return;
            }
        }
        glBegin(GL_QUADS);
        glColor4f(0.055f,0.066f,0.062f,0.84f);
        rect(x,y,28*s,10*s);
        glColor3f(0.66f,0.68f,0.56f);
        rect(x+2*s,y+2*s,s,4*s);
        rect(x+2.2f*s,y+6*s,0.6f*s,1.3f*s);
        rect(x+1.9f*s,y+1.4f*s,1.2f*s,0.4f*s);
        auto number=[&](int count,float pos,float size) {
            int columns=count>=100 ? 3 : 2;
            for (int i=0;i<columns;i++) {
                int digit=(count/(i==columns-1 ? 1 : (i==columns-2 ? 10 : 100)))%10;
                for (int k=0;k<15;k++) if (digits[digit][k]=='1')
                    rect(x+pos*s+(i*4+k%3)*size,y+5*s+(2-k/3)*size,size,size);
            }
        };
        if (tank_.driving || launcher_.operating) {
            glColor3f(.93f,.87f,.62f);
            number(launcher_.operating ? launcher_.loaded : tank_.shells,5,1.3f*s);
            glColor3f(.39f,.42f,.38f);
            rect(x+16*s,y+4*s,10*s,2*s);
            glColor3f(.76f,.87f,.61f);
            float ready=launcher_.operating ? 1-launcher_.reloadTime/Launcher::reload : 1-tank_.cycle/Tank::reload;
            rect(x+16*s,y+4*s,10*s*ready,2*s);
            glEnd();
            glDisable(GL_BLEND);
            return;
        }
        const auto& gun=inventory_[active_];
        if (gun.rounds<=5) glColor3f(0.96f,0.46f,0.26f);
        else glColor3f(0.97f,0.90f,0.68f);
        number(gun.rounds,5,1.3f*s);
        glColor3f(0.70f,0.73f,0.67f);
        for (int i=0;i<6;i++) rect(x+(15.5f+i*0.32f)*s,y+(2+i)*s,0.55f*s,s);
        number(gun.reserve,gun.reserve>=100 ? 18 : 19,gun.reserve>=100 ? .85f*s : s);
        if (reloadTime_>0) {
            glColor3f(0.9f,0.72f,0.35f);
            rect(x,y,28*s*(1-reloadTime_/weapon().reload),0.45f*s);
        }
        glEnd();
        glDisable(GL_BLEND);
    }

    static void drawCrosshair(int w, int h) {
        draw2D(w, h);
        float cx = w / 2.0f, cy = h / 2.0f, g = 5.0f, l = 9.0f;
        glColor3f(0.1f, 0.1f, 0.1f);
        glBegin(GL_LINES);
        glVertex2f(cx - l, cy); glVertex2f(cx - g, cy);
        glVertex2f(cx + g, cy); glVertex2f(cx + l, cy);
        glVertex2f(cx, cy - l); glVertex2f(cx, cy - g);
        glVertex2f(cx, cy + g); glVertex2f(cx, cy + l);
        glEnd();
    }

    static void drawPauseOverlay(int w, int h) {
        draw2D(w, h);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(0, 0, 0, 0.55f);
        glBegin(GL_QUADS);
        glVertex2f(0, 0); glVertex2f((float)w, 0); glVertex2f((float)w, (float)h); glVertex2f(0, (float)h);
        glEnd();
        glDisable(GL_BLEND);
    }

    static GLuint uploadTexture(const Image& img) {
        GLuint tex=0;
        glGenTextures(1,&tex);
        glBindTexture(GL_TEXTURE_2D,tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, img.w, img.h, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, img.px.data());
        return tex;
    }

public:
    // Путь В: доступ к скриптовым сущностям (Lua-мост, gameFrame).
    EntityStore& entities() { return entities_; }
    const EntityStore& entities() const { return entities_; }

    // Шаг 3: сериализация статической сцены в JSON (golden-master тест уровня).
    // Пишет boxes_+colliders_ с сортировкой, порядок добавления не важен.
    bool dumpScene(const char* path) const {
        std::vector<std::string> lines;
        auto skinName = [&](int id) -> std::string {
            for (const auto& kv : skinNames_) if (kv.second == id) return kv.first;
            return "#" + std::to_string(id);
        };
        auto push = [&](const char* kind, const Box& b) {
            char buf[512];
            std::snprintf(buf, sizeof buf,
                "{\"kind\":\"%s\",\"pos\":[%.5f,%.5f,%.5f],\"size\":[%.5f,%.5f,%.5f],"
                "\"skin\":\"%s\",\"collides\":%s}",
                kind, b.pos.x, b.pos.y, b.pos.z, b.size.x, b.size.y, b.size.z,
                skinName(b.skin).c_str(), b.collides ? "true" : "false");
            lines.push_back(buf);
        };
        for (const auto& b : boxes_) push("box", b);
        for (const auto& b : colliders_) push("collider", b);
        std::sort(lines.begin(), lines.end());
        FILE* f = std::fopen(path, "wb");
        if (!f) return false;
        std::fputs("[\n", f);
        for (size_t i = 0; i < lines.size(); ++i)
            std::fprintf(f, "  %s%s\n", lines[i].c_str(), i + 1 < lines.size() ? "," : "");
        std::fputs("]\n", f);
        std::fclose(f);
        return true;
    }

    // Временная диагностика: позиции деревьев (модели не входят в dumpScene).
    bool dumpTrees(const char* path) const {
        FILE* f = std::fopen(path, "wb");
        if (!f) return false;
        for (const auto& m : modelInst_)
            if (m.tree >= 0 && m.skin >= 0 && m.model >= 0)
                std::fprintf(f, "%.4f %.4f %.4f %.4f %.2f\n",
                             m.pos.x, m.pos.y, m.pos.z, m.scale, m.yaw);
        std::fclose(f);
        return true;
    }

private:
    void bindSkin(int id) const {
        shader_.bind(skins_[id],materials_[id]);
    }

    MaterialShader shader_;
    bool shadowsDirty_=true;
    void bakeShadows(Vec3 sun);
    std::vector<Material> materials_;
    std::vector<GLuint> skins_;
    EntityStore entities_;              // скриптовые сущности (Путь В)
    mutable Mesh entityMesh_;           // пересобирается каждый кадр
    bool previewMode_ = false;
    std::vector<float> skinUv_;
    std::vector<char> alphaSkin_;
    std::map<std::string, int> skinNames_;
    std::vector<Box> boxes_, colliders_;
    LuaHost luaHost_;
    std::deque<GameEvent> eventQueue_;
    std::vector<std::unique_ptr<IModule>> modules_;
    std::vector<Mesh> baked_, detail_;
    Mesh floor_, viewModel_, viewModelObj_, sky_, terrain_, shadowCore_, shadowEdge_, glass_;
    CharacterMeshes avatarMeshes_=makeCharacterMeshes();
    Mesh avatarGun_;
    Mesh magazine_, furniture_;
    std::map<int,AvatarPose> remoteAvatars_;
    bool thirdPerson_=false;
    float aspect_=1.6f;
    std::vector<Mesh> models_;
    std::vector<ModelInst> modelInst_;
    std::vector<float> heightmap_;
    float terrainHalf_ = 0;
    int terrainCells_ = 0;
    int vmSkin_ = -1;
    bool vmCentered_ = false;
    float vmZHalf_ = 0.5f;
    float bobPhase_ = 0, bobAmp_ = 0;
    float skyYaw_ = 0;
    int skySkin_ = -1;
    int glassSkin_ = -1;
    int terrainSkin_ = -1;
    int floorSkin_ = -1;
    Player player_;
    std::vector<Soldier> soldiers_;
    SoldierModel soldierModel_;
    SoldierNav navigation_;
    std::vector<Tracer> tracers_;
    std::vector<Grenade> grenades_;
    std::vector<EnemyRocket> enemyRockets_;
    float reinforcementTimer=0;
    int wave=0;
    bool reinforcements=false;
    int health_=100;
    float damageFlash_=0, hitFlash_=0, spawnGrace_=2.5f;
    float routeRebuildTimer_=0;
    bool routesDirty_=false;
    int weaponDamage() const;
    float vehicleCover(Vec3 origin,Vec3 direction,float limit) const;
    Soldier* traceSoldiers(Vec3 origin,Vec3 direction,float& range,bool& head,const Soldier* skip=nullptr);
    void hitSoldier(Soldier& soldier,int damage);
    void blastSoldiers(Vec3 point,float radius);
    bool soldierCanStand(float x,float z) const;
    void rebuildRoutes();
    void moveSoldier(Soldier& soldier,Vec3 goal,float dt);
    void integrateSoldier(Soldier& soldier,float dt);
    void updateFootwork(Soldier& soldier,float dt);
    void shootPlayer(Soldier& soldier,Vec3 target);
    void updateSoldiers(float dt);
    bool clearSight(Vec3 from,Vec3 to) const;
    void chooseManeuver(Soldier& soldier, Vec3 target);
    void reportContact(Soldier& soldier);
    bool flank(Soldier& soldier,Vec3 target);
    bool evadeGrenade(Soldier& soldier);
    bool prepareThrow(Soldier& soldier,Vec3 target);
    void updateGrenades(float dt);
    void updateEnemyRockets(float dt);
    void updateEnemyTank(float dt);
    bool boardTank(Soldier& soldier,float dt);
    void updateReinforcements(float dt);
    void drawSoldiers() const;
    void drawTracers() const;
    void drawCombatHud(int w,int h) const;
    void drawMenu(int w,int h,Screen screen,int hover) const;
};

} // namespace ze

#include "soldier_motion.hpp"
#include "soldier_ai.hpp"
#include "field_gun_engine.hpp"
#include "geometry.hpp"
