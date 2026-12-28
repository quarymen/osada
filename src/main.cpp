// ZoneEngine — лёгкий FPS-движок. Локация: заброшенная деревня в «Зоне».
// Сборка: make        Запуск: ./run.sh   Автотест: ZE_SELFTEST=1 ./zone-engine --frames 500
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include "engine.hpp"
#include "house.hpp"

using namespace ze;

namespace ze {
bool loadLevel(Engine& e, const char* path, std::string* err = nullptr);
int loadPlugins(Engine& e, LuaHost& host, const char* dir);
void pushEventToPlugins(LuaHost& host, const GameEvent& ev);
int reloadChangedPlugins(Engine& e, LuaHost& host, float dt, float period);
}

static Engine* g_eng = nullptr;
static const char* g_levelPath = nullptr; // --level <script.lua>
static int g_pluginsLoaded = 0;
static int g_winW = 1280, g_winH = 800;
static bool g_housePreview = false;
static bool g_characterPreview = false;

// Deterministic LCG so the map is identical every run.
static unsigned g_rng = 12345;
static float frand(float a, float b) {
    g_rng = g_rng * 1664525u + 1013904223u;
    return a + (b - a) * (float)(g_rng >> 8) / 16777216.0f;
}

void gameInit(int w, int h) {
    g_rng=12345;
    g_winW = w; g_winH = h;
    g_eng = new Engine();
    if (std::getenv("ZE_LUA_TEST")) { // Шаг 1: LuaHost выполняет scripts/selftest.lua
        std::string err;
        const bool ok = g_eng->luaHost().runFile("scripts/selftest.lua", &err);
        std::fprintf(stderr, "ZE_LUA_TEST: lua %s\n", ok ? "ok" : "FAILED");
        if (!ok) std::fprintf(stderr, "ZE_LUA_TEST error: %s\n", err.c_str());
    }
    g_eng->setPreviewMode(g_housePreview || g_characterPreview);
    g_eng->setThirdPerson(std::getenv("ZE_THIRD_PERSON") != nullptr);

    // --- Скины: фототекстуры (CC0, Poly Haven); нет файла — процедурный запасной ---
    auto texOr = [&](const char* name, const char* file, float uv, Image proc) {
        Image img;
        if (!loadTGA(file, img)) img = std::move(proc);
        if (!std::strcmp(name,"grass"))
            for (size_t i=0; i<img.px.size(); i+=4) {
                img.px[i]=(unsigned char)(img.px[i]*0.68f);
                img.px[i+1]=(unsigned char)(img.px[i+1]*0.82f);
                img.px[i+2]=(unsigned char)(img.px[i+2]*0.75f);
            }
        Image surface;
        std::string mapPath(file);
        mapPath.replace(mapPath.size()-4,4,"_pbr.tga");
        bool mapped=loadTGA(mapPath,surface,false);
        g_eng->addSkin(name, img, uv, false, mapped ? &surface : nullptr);
    };
    texOr("grass",    "assets/skins/terrain.tga",  0.33f, makeNoiseSkin(128, 96, 118, 62, 22, 101));
    texOr("dirt",     "assets/skins/dirt.tga",     0.40f, makeNoiseSkin(128, 116, 92, 62, 18, 111));
    texOr("concrete", "assets/skins/concrete.tga", 0.45f, makeNoiseSkin(128, 142, 140, 132, 12, 202));
    texOr("plaster", "assets/skins/plaster.tga", 0.25f, makeNoiseSkin(128, 152, 146, 132, 19, 212));
    texOr("damaged_plaster", "assets/skins/damaged_plaster.tga", 0.25f,
          makeNoiseSkin(128, 145, 128, 110, 23, 213));
    texOr("brick",    "assets/skins/brick.tga",    0.50f, makePlankSkin(128, 148, 88, 70, 303));
    texOr("wood",     "assets/skins/wood.tga",     0.50f, makePlankSkin(128, 124, 96, 66, 308));
    texOr("blue_wood", "assets/skins/blue_wood.tga", 0.65f,
          makePlankSkin(128, 82, 105, 107, 309));
    texOr("metal",    "assets/skins/metal.tga",    0.50f, makeNoiseSkin(128, 96, 100, 108, 8, 404));
    texOr("crate",    "assets/skins/wood.tga",     0.70f, makePlankSkin(128, 132, 96, 56, 505));
    texOr("rust",     "assets/skins/rust.tga",     0.50f, makeNoiseSkin(128, 120, 78, 52, 30, 606));
    texOr("roof_sheet", "assets/skins/roof_sheet.tga", 0.28f,
          makeNoiseSkin(128, 99, 99, 93, 18, 607));
    g_eng->addSkin("dark", makeNoiseSkin(128, 35, 38, 35, 9, 818), 0.55f);
    Image glass = makeNoiseSkin(128, 138, 150, 152, 8, 1314);
    glass.hasAlpha = true;
    unsigned glassSeed = 2549;
    for (int y=0; y<glass.h; y++) for (int x=0; x<glass.w; x++) {
        size_t p=((size_t)y*glass.w+x)*4;
        int edge = std::min(std::min(x,glass.w-1-x),std::min(y,glass.h-1-y));
        int grime = edge < 11 ? (11-edge)*4 : 0;
        int streak = ((x*13+17)%71 < 3 && y > 25) ? 18 : 0;
        glass.px[p+3]=(unsigned char)std::min(180, 54+grime+streak+(int)(skinRand(glassSeed)%13));
    }
    g_eng->addSkin("glass",glass,0.65f);
    if (g_housePreview || g_characterPreview)
        g_eng->addSkin("preview_ground", makeNoiseSkin(128, 78, 80, 77, 5, 1940), 0.25f);
    g_eng->addSkin("grass_blades", makeGrassSkin());
    g_eng->addSkin("gunmetal", makeNoiseSkin(128, 88, 88, 86, 8, 707));
    Image jacket=makeNoiseSkin(256,79,85,62,12,7701);
    unsigned camoSeed=8017;
    for (int patch=0;patch<165;patch++) {
        int cx=(int)(skinRand(camoSeed)%256), cy=(int)(skinRand(camoSeed)%256);
        int rx=3+(int)(skinRand(camoSeed)%18), ry=3+(int)(skinRand(camoSeed)%11);
        int tone=(int)(skinRand(camoSeed)%3);
        const unsigned char color[3][3]={{53,62,50},{105,99,69},{74,70,55}};
        for (int y=-ry;y<=ry;y++) for (int x=-rx;x<=rx;x++) {
            if ((float)(x*x)/(rx*rx)+(float)(y*y)/(ry*ry)>1) continue;
            size_t p=((size_t)((cy+y+256)%256)*256+(cx+x+256)%256)*4;
            for (int c=0;c<3;c++) jacket.px[p+c]=(unsigned char)((jacket.px[p+c]+color[tone][c])/2);
        }
    }
    g_eng->addSkin("avatar_jacket",jacket,1.35f);
    g_eng->addSkin("avatar_vest",makeNoiseSkin(128,83,80,62,12,7702),1.0f);
    g_eng->addSkin("avatar_pants",makeNoiseSkin(128,64,69,57,11,7703),1.0f);
    g_eng->addSkin("avatar_hood",makeNoiseSkin(128,72,76,61,10,7704),1.0f);
    g_eng->addSkin("avatar_glove",makeNoiseSkin(128,65,60,52,15,7705),1.0f);
    g_eng->addSkin("avatar_boot",makeNoiseSkin(128,42,44,40,9,7706),1.0f);
    g_eng->addSkin("avatar_mask",makeNoiseSkin(128,53,59,57,7,7707),1.0f);
    g_eng->addSkin("avatar_visor",makeNoiseSkin(128,63,83,86,6,7708),1.0f);
    g_eng->addSkin("officer",makeNoiseSkin(128,38,61,51,7,8811));
    g_eng->addSkin("gold",makeNoiseSkin(64,228,184,80,12,8812));
    g_eng->addSkin("red_trim",makeNoiseSkin(64,175,40,26,8,8813));
    Image busPaint=makeNoiseSkin(256,112,130,130,23,1258);
    unsigned rustSeed=5491;
    for (int patch=0; patch<90; patch++) {
        int cx=(int)(skinRand(rustSeed)%256), cy=(int)(skinRand(rustSeed)%256);
        int rx=2+(int)(skinRand(rustSeed)%8), ry=2+(int)(skinRand(rustSeed)%7);
        for (int y=-ry; y<=ry; y++) for (int x=-rx; x<=rx; x++) {
            if ((float)(x*x)/(rx*rx)+(float)(y*y)/(ry*ry)>1) continue;
            size_t p=((size_t)((cy+y+256)%256)*256+(cx+x+256)%256)*4;
            busPaint.px[p]=(unsigned char)(86+skinRand(rustSeed)%32);
            busPaint.px[p+1]=(unsigned char)(61+skinRand(rustSeed)%18);
            busPaint.px[p+2]=(unsigned char)(43+skinRand(rustSeed)%13);
        }
    }
    g_eng->addSkin("buspaint",busPaint,0.35f);

    // Небо: панорама с облаками (CC0, Poly Haven) — нет файла, останется заливка.
    Image skyImg;
    if (loadTGA("assets/skins/sky.tga", skyImg)) {
        for (size_t i=0; i<skyImg.px.size(); i+=4) {
            int l=(skyImg.px[i]*3+skyImg.px[i+1]*5+skyImg.px[i+2]*2)/10;
            skyImg.px[i]=(unsigned char)std::min(255.0f,45+l*0.68f);
            skyImg.px[i+1]=(unsigned char)std::min(255.0f,44+l*0.69f);
            skyImg.px[i+2]=(unsigned char)std::min(255.0f,50+l*0.72f);
        }
        g_eng->addSkin("sky",skyImg);
        g_eng->setSky("sky", 480.0f);
    }

    // Оружие: AK-47 (CC0, OpenGameArt) → пистолет-заглушка → блочная заглушка.
    if (!g_housePreview && !g_characterPreview &&
        !g_eng->loadViewModelOBJ("assets/models/ak47.obj", "gunmetal", 0.94f, 0.0f))
        g_eng->loadViewModelOBJ("assets/models/pistol.obj", "gunmetal");
    if (!g_housePreview) g_eng->loadAvatarWeaponOBJ("assets/models/ak47.obj");

    // --- Террейн 400x400 м, деревня в ровной низине ---
    g_eng->addTerrain(200.0f, 128,
                      (g_housePreview || g_characterPreview) ? "preview_ground" : "grass", 7);
    auto gy = [&](float x, float z) { return g_eng->groundY(x, z); };
    if (g_characterPreview) {
        g_eng->setRemoteAvatar(1,{0,gy(0,0),0},0);
        g_eng->setSpawn({1.5f,gy(1.5f,-2.6f)+1.0f,-2.6f},210.0f);
        if (const char* s = std::getenv("ZE_SPAWN")) {
            float x,z,yaw;
            if (std::sscanf(s,"%f %f %f",&x,&z,&yaw)==3)
                g_eng->setSpawn({x,gy(x,z)+0.95f,z},yaw);
        }
        g_eng->bake();
        return;
    }
    if (g_housePreview) {
        buildHouse(*g_eng, 0, 0, 10, 8, 3.0f, 6);
        g_eng->setSpawn({0,gy(0,-11)+0.95f,-11},180.0f);
        if (const char* s = std::getenv("ZE_SPAWN")) {
            float x, z, yaw;
            if (std::sscanf(s, "%f %f %f", &x, &z, &yaw) == 3)
                g_eng->setSpawn({x,gy(x,z)+0.95f,z},yaw);
        }
        g_eng->bake();
        return;
    }

    // Уровень из Lua (Шаг 3): по умолчанию levels/village.lua, иначе --level.
    // Старый C++-код раскладки оставлен только для ZE_FENCE_TEST и погодится
    // на удаление, когда заборный тест переедет на Lua-уровень.
    if (!std::getenv("ZE_FENCE_TEST") || g_levelPath) {
        const char* level = g_levelPath ? g_levelPath : "levels/village.lua";
        std::string err;
        if (!loadLevel(*g_eng, level, &err))
            std::fprintf(stderr, "level load FAILED: %s\n", err.c_str());
        if (const char* s = std::getenv("ZE_SPAWN")) { // "x z yaw" — отладка видов
            float x, z, yaw;
            if (std::sscanf(s, "%f %f %f", &x, &z, &yaw) == 3)
                g_eng->setSpawn({x, g_eng->groundY(x, z) + 0.95f, z}, yaw);
        }
        if (std::getenv("ZE_SELFTEST"))
            g_eng->setSpawn({0, g_eng->groundY(0, 0) + 0.95f, 0}, 180.0f);
        g_eng->bake();
        if (const char* dump = std::getenv("ZE_DUMP_SCENE"))
            g_eng->dumpScene(dump);
        if (const char* t = std::getenv("ZE_DUMP_TREES"))
            g_eng->dumpTrees(t);
        const char* pluginDir = std::getenv("ZE_PLUGINS_DIR");
        g_pluginsLoaded = loadPlugins(*g_eng, g_eng->luaHost(),
                                      pluginDir ? pluginDir : "plugins");
        return;
    }

    g_eng->addRoads();

    // --- КПП на въезде (бетонный барьер — маркер автотеста) ---
    g_eng->addBox({3, 0.7f, 12}, {10, 1.4f, 1.5f}, "concrete");
    g_eng->addBox({-4.5f, 1.75f, 13.2f}, {0.35f, 3.5f, 0.35f}, "metal");
    g_eng->addBox({10.5f, 1.75f, 13.2f}, {0.35f, 3.5f, 0.35f}, "metal");

    // Houses are authored in src/house.hpp and can be viewed alone.
    buildHouse(*g_eng, 26, -20, 11, 8, 3.2f, 0);
    buildHouse(*g_eng, -28, -24, 9, 10, 2.8f, 1);
    buildHouse(*g_eng, 24, 32, 12, 7, 3.0f, 2);
    buildHouse(*g_eng, -25, 36, 10, 9, 2.6f, 3);
    buildHouse(*g_eng, 46, 8, 8, 8, 3.4f, 4);
    buildHouse(*g_eng, -46, -6, 9, 7, 2.4f, 5);
    buildHouse(*g_eng, 8, -48, 10, 8, 3.0f, 6);
    buildHouse(*g_eng, -13,-38,9,8,2.7f,7);
    buildHouse(*g_eng, 13,-6,9,9,3.0f,8);
    buildHouse(*g_eng, -13,3,8,8,2.8f,9);

    // Abandoned roadside bus: separate body, glazing, trim, undercarriage and wheels.
    {
        float x=-8.0f,z=-29.3f,y=gy(x,z);
        g_eng->addCollider({x,y+1.63f,z},{2.84f,3.26f,7.18f});
        g_eng->addBox({x,y+1.32f,z},{2.65f,1.64f,6.8f},"buspaint",false);
        g_eng->addBox({x,y+2.55f,z},{2.42f,0.88f,6.53f},"dark",false);
        g_eng->addBox({x,y+3.08f,z},{2.37f,0.21f,6.42f},"buspaint",false);
        g_eng->addQuad({x-1.18f,y+3.19f,z-3.18f},{x+1.18f,y+3.19f,z-3.18f},
                       {x+0.98f,y+3.32f,z+3.1f},{x-0.98f,y+3.32f,z+3.1f},"buspaint");
        g_eng->addBox({x,y+0.5f,z},{2.1f,0.38f,6.2f},"dark",false);
        for (int side : {-1,1}) {
            float sx=x+side*1.35f;
            for (int k=0;k<4;k++) {
                float zz=z-2.25f+k*1.46f;
                g_eng->addBox({sx,y+2.54f,zz},{0.035f,0.68f,1.18f},"dark",false);
                g_eng->addBox({sx+side*0.035f,y+2.54f,zz},{0.045f,0.038f,1.15f},"metal",false);
                g_eng->addBox({sx,y+2.55f,zz+0.67f},{0.12f,0.93f,0.12f},"buspaint",false);
            }
            g_eng->addBox({sx+side*0.035f,y+1.1f,z},{0.06f,0.16f,6.4f},"concrete",false);
            for (float wz : {-2.15f,2.13f}) {
                g_eng->addCylinderX({x+side*1.2f,y+0.61f,z+wz},0.58f,0.34f,14,"dark","dark");
                g_eng->addCylinderX({x+side*1.39f,y+0.61f,z+wz},0.28f,0.03f,12,"metal","metal");
            }
        }
        g_eng->addBox({x,y+2.55f,z+3.43f},{2.22f,0.83f,0.055f},"dark",false);
        g_eng->addBox({x,y+0.96f,z+3.52f},{2.45f,0.18f,0.18f},"metal",false);
        g_eng->addBox({x,y+0.96f,z-3.52f},{2.45f,0.18f,0.18f},"metal",false);
        for (int side : {-1,1})
            g_eng->addBox({x+side*0.89f,y+1.31f,z+3.54f},{0.4f,0.25f,0.07f},"concrete",false);
        g_eng->addGroundShadow(x+0.4f,z+0.5f,2.3f,4.2f);
    }

    // --- Вышка у дороги ---
    {
        float tx = 14, tz = -38, gh = gy(tx, tz);
        for (float sx = -1; sx <= 1; sx += 2)
            for (float sz = -1; sz <= 1; sz += 2)
                g_eng->addBox({tx + sx * 1.1f, gh + 2.2f, tz + sz * 1.1f}, {0.28f, 4.4f, 0.28f}, "wood");
        g_eng->addBox({tx, gh + 4.5f, tz}, {3.2f, 0.25f, 3.2f}, "wood");
        g_eng->addBox({tx, gh + 5.3f, tz}, {2.6f, 1.4f, 2.6f}, "wood");
        g_eng->addBox({tx, gh + 6.2f, tz}, {3.4f, 0.2f, 3.4f}, "rust");
    }

    // --- Деревянные заборы вдоль участков ---
    auto fenceRun = [&](float x0, float z0, float x1, float z1) {
        float len = std::sqrt((x1 - x0) * (x1 - x0) + (z1 - z0) * (z1 - z0));
        int n = (int)(len / 0.52f);
        bool alongX = std::fabs(x1 - x0) > std::fabs(z1 - z0);
        for (int i = 0; i <= n; i++) {
            float t = (float)i / n;
            float x = x0 + (x1 - x0) * t, z = z0 + (z1 - z0) * t;
            bool missing=i%19==7 || i%23==11;
            float ph=missing ? 0.f : frand(1.05f,1.62f);
            g_eng->addFenceSection({x,gy(x,z),z},alongX,len/n,ph,i%9==0 ? "dark" : "wood");
        }
    };
    fenceRun(-36, 20, -14, 20);
    fenceRun(-14, 20, -14, 48);
    fenceRun(36, -6, 36, -34);
    fenceRun(36, -34, 14, -34);
    fenceRun(-18,-45,-18,-10);
    fenceRun(17,-55,17,-20);
    fenceRun(-18,10,-18,53);
    fenceRun(17,17,17,50);

    // Utility poles and sagging overhead cables mark the street's perspective.
    for (int side : {-1,1}) {
        for (int k = -2; k <= 2; k++) {
            float x = side * 8.3f, z = k * 23.0f + 5.0f, y = gy(x,z);
            g_eng->addBox({x,y+3.1f,z}, {0.22f,6.2f,0.22f}, "wood", false);
            g_eng->addBox({x,y+5.6f,z}, {1.8f,0.11f,0.13f}, "wood", false);
            if (k == 2) continue;
            for (int j = 0; j < 5; j++) {
                float za = z + 23.0f*j/5, zb = z + 23.0f*(j+1)/5;
                float sagA = 0.55f*std::sin(3.14159f*j/5);
                float sagB = 0.55f*std::sin(3.14159f*(j+1)/5);
                g_eng->addQuad({x-0.65f,y+5.5f-sagA,za}, {x-0.62f,y+5.5f-sagA,za},
                               {x-0.62f,y+5.5f-sagB,zb}, {x-0.65f,y+5.5f-sagB,zb}, "dark");
            }
        }
    }

    // --- Деревья: ствол (фотокора) + крона (карточки с фотолиствой, альфа-отсев) ---
    g_eng->addSkinFromFile("barkt", "assets/models/tree/bark.tga", 0.5f);
    g_eng->addSkinFromFile("leaf",  "assets/models/tree/leaf.tga", 1.0f, /*alphaTest=*/true);
    const int trunks[3] = {
        g_eng->loadModel("assets/models/tree/trunk_a.obj", 4.6f),
        g_eng->loadModel("assets/models/tree/trunk_b.obj", 4.6f),
        g_eng->loadModel("assets/models/tree/trunk_c.obj", 4.6f),
    };
    const int canopies[3] = {
        g_eng->loadModel("assets/models/tree/canopy_a.obj", 5.6f, 0.0f, /*noYOffset=*/true),
        g_eng->loadModel("assets/models/tree/canopy_b.obj", 5.6f, 0.0f, /*noYOffset=*/true),
        g_eng->loadModel("assets/models/tree/canopy_c.obj", 5.6f, 0.0f, /*noYOffset=*/true),
    };
    auto tree = [&](int variant, float x, float z) {
        if (std::fabs(x) < 16 && std::fabs(z) < 16) return; // площадь и дороги чистые
        float gy = g_eng->groundY(x, z) - 0.05f;
        float s = frand(0.85f, 1.3f), yaw = frand(0, 360);
        g_eng->placeTree(trunks[variant],canopies[variant],{x,gy,z},s,yaw);
    };
    for (int i = 0; i < 170; i++) { // лесное кольцо
        float ang = frand(0, 6.2832f);
        float r = frand(135, 192);
        tree((int)frand(0, 3), std::cos(ang) * r, std::sin(ang) * r);
    }
    const float groves[3][2] = {{95, 70}, {-90, -85}, {-105, 75}}; // рощи
    for (auto& g : groves)
        for (int i = 0; i < 22; i++)
            tree((int)frand(0, 3), g[0] + frand(-22, 22), g[1] + frand(-22, 22));
    for (int i = 0; i < 80; i++) { // одиночные деревья среди полей
        float ang = frand(0, 6.2832f), r = frand(55, 130);
        float x = std::cos(ang) * r, z = std::sin(ang) * r;
        if (std::fabs(x) < 10 || std::fabs(z) < 10) continue; // дороги
        tree((int)frand(0, 3), x, z);
    }
    for (int i = 0; i < 90; i++) { // деревья и кусты вокруг домов
        float x = frand(-58,58), z = frand(-64,65);
        if (std::fabs(x) < 10 || (std::fabs(x)<18 && std::fabs(z)<10)) continue;
        tree((int)frand(0,3),x,z);
    }

    g_eng->addGroundCover();

    // --- Разбросанный хлам Зоны ---
    for (int i = 0; i < 45; i++) {
        float x = frand(-130, 130), z = frand(-130, 130);
        if (std::fabs(x) < 12 && std::fabs(z) < 12) continue;
        if (std::fabs(x) < 4 || std::fabs(z) < 4) continue; // дороги
        float roll = frand(0, 1);
        if (roll < 0.3f) { // бочка на боку
            g_eng->addCylinderX({x,gy(x,z)+0.56f,z},0.55f,1.2f,12,"rust","metal");
            g_eng->addGroundShadow(x,z,0.9f,0.75f);
        } else { // ящик / плита
            float s = frand(1.0f, 2.2f);
            g_eng->addBox({x, gy(x, z) + s / 2, z}, {s, s, s},
                          roll < 0.65f ? "crate" : "concrete");
        }
    }

    g_eng->placeTank(0,-31,180);
    g_eng->placeEquipment();
    g_eng->placeFieldGuns();
    g_eng->placeLauncher(0,-82);
    if (!std::getenv("ZE_SELFTEST") && !std::getenv("ZE_FENCE_TEST")) {
        g_eng->addSoldier(-3,-23,-1,-18);
        g_eng->addSoldier(1,-14,1,-8,Soldier::Role::Grenadier);
        g_eng->addSoldier(-8,-8,-4,-7);
        g_eng->addSoldier(-22,-2,-14,-5);
        g_eng->addSoldier(4,10,14,8,Soldier::Role::General);
        g_eng->addSoldier(-29,24,-22,28);
        g_eng->addSoldier(14,34,14,24,Soldier::Role::Grenadier);
        g_eng->addSoldier(39,2,46,-1);
        g_eng->enableReinforcements();
    }
    g_eng->setSpawn({0, g_eng->groundY(0,-42) + 0.95f, -42}, 180.0f);
    if (std::getenv("ZE_SELFTEST"))
        g_eng->setSpawn({0, g_eng->groundY(0, 0) + 0.95f, 0}, 180.0f);
    if (std::getenv("ZE_FENCE_TEST"))
        g_eng->setSpawn({-15, g_eng->groundY(-15, -25) + 0.95f, -25}, 270.0f);
    if (const char* s = std::getenv("ZE_SPAWN")) { // "x z yaw" — отладка видов
        float x, z, yaw;
        if (std::sscanf(s, "%f %f %f", &x, &z, &yaw) == 3)
            g_eng->setSpawn({x, g_eng->groundY(x, z) + 0.95f, z}, yaw);
    }
    g_eng->bake();
    if (const char* dump = std::getenv("ZE_DUMP_SCENE"))
        g_eng->dumpScene(dump);
}

void gameResize(int w,int h) {
    g_winW=w;
    g_winH=h;
}

Screen gameFrame(float dt, Input& input, bool paused, Screen screen) {
    if (screen!=Screen::Battle && input.menuChoice==1) {
        if (screen!=Screen::Menu) {
            g_eng->releaseGraphics();
            delete g_eng;
            gameInit(g_winW,g_winH);
        }
        screen=Screen::Battle;
        input={};
        paused=false;
    }
    static float simT = 0;
    static bool printed = false;
    bool fenceTest = std::getenv("ZE_FENCE_TEST") != nullptr;
    bool selftest = std::getenv("ZE_SELFTEST") != nullptr || fenceTest;
    if (selftest) dt = 1.0f / 60.0f; // фиксированный шаг: детерминизм на любой машине
    if (selftest) { // фазы по симулированному времени, ввод принудительный
        simT += dt;
        input.forward = simT > 0.2f && simT < 3.2f;
        input.left = !fenceTest && simT >= 3.2f && simT < 6.2f;
        input.back = input.right = input.run = input.jump = false;
        input.mouseDX = 0;
        input.mouseDY = 0;
        if (fenceTest && !printed && simT >= 3.2f) {
            printed = true;
            Vec3 p = g_eng->playerPos();
            bool ok = p.x > -17.50f && p.x < -17.35f &&
                      p.z > -25.05f && p.z < -24.95f;
            std::printf("FENCE_TEST pos=(%.2f %.2f %.2f) %s\n",
                        p.x, p.y, p.z, ok ? "PASS" : "FAIL");
        } else if (!fenceTest && !printed && simT >= 6.2f) {
            printed = true;
            Vec3 p = g_eng->playerPos();
            std::printf("SELFTEST pos=(%.2f %.2f %.2f) simT=%.2f\n", p.x, p.y, p.z, simT);
            bool ok = p.z > 10.80f && p.z < 10.90f &&   // W = вперёд, упёрся в барьер (грань 10.85)
                      p.x > 1.0f &&                      // A = стрейф влево сработал
                      p.y > 0.89f && p.y < 0.91f;        // стоит на земле
            std::printf("SELFTEST %s\n", ok ? "PASS" : "FAIL");
        }
    }
    if (g_eng && screen==Screen::Battle && (!paused || selftest)) g_eng->update(dt, input);
    if (g_eng && screen==Screen::Battle) screen=g_eng->result();
    // Шаг 4: события движка -> плагины, затем тик плагинов.
    static Screen prevScreen = Screen::Menu;
    if (g_eng && g_pluginsLoaded > 0) {
        if (screen != prevScreen) {
            if (screen == Screen::Victory) g_eng->emitEvent({GameEvent::Victory});
            if (screen == Screen::Defeat) g_eng->emitEvent({GameEvent::Defeat});
        }
        GameEvent ev;
        while (g_eng->pollEvent(&ev)) pushEventToPlugins(g_eng->luaHost(), ev);
        g_eng->luaHost().pluginUpdate(dt);
        // Путь В: сущности думают (снимок id — плагин может удалить сущность
        // прямо в коллбэке), затем мёртвые убираются из списка.
        {
            std::vector<int> ids;
            for (const auto& en : g_eng->entities().all())
                if (en.alive) ids.push_back(en.id);
            for (int id : ids) g_eng->luaHost().pluginEntityThink(id, dt);
            g_eng->entities().reapDead();
        }
        ze::reloadChangedPlugins(*g_eng, g_eng->luaHost(), dt, 1.0f); // Шаг 7: авто-reload
    }
    prevScreen = screen;
    input.consumeMouse();
    if (g_eng) g_eng->render(g_winW, g_winH, paused && !selftest,screen,input.hover);
    return screen;
}

void gameShutdown() {
    if (g_eng) g_eng->releaseGraphics();
    delete g_eng;
    g_eng = nullptr;
}

int main(int argc, char** argv) {
    PlatformOptions opts;
    bool windowed=false;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--house-preview")) g_housePreview = true;
        else if (!std::strcmp(argv[i], "--character-preview")) g_characterPreview = true;
        else if (!std::strcmp(argv[i], "--windowed")) windowed=true;
        else if (!std::strcmp(argv[i], "--shot") && i + 1 < argc) opts.screenshotPath = argv[++i];
        else if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) opts.frames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--width") && i + 1 < argc) opts.width = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--height") && i + 1 < argc) opts.height = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--level") && i + 1 < argc) g_levelPath = argv[++i];
    }
    if (opts.frames > 0) opts.autoCapture = true;
    if (std::getenv("ZE_SELFTEST") || std::getenv("ZE_FENCE_TEST") || opts.screenshotPath)
        opts.lockInput = true;
    if (opts.width <= 0) opts.width = 1280;
    if (opts.height <= 0) opts.height = 800;
    opts.menu=!g_housePreview && !g_characterPreview && !opts.autoCapture && !opts.lockInput;
    opts.fullscreen=opts.menu && !windowed;
    return platformRun(opts);
}
