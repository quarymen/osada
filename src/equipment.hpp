#pragma once

namespace ze {

enum class Item { Rifle, Shovel, Pistol, Shotgun, GrenadeLauncher };

struct Weapon {
    const char* name;
    int capacity;
    float interval, reload, recoil;
};

inline constexpr std::array<Weapon,5> weapons{{
    {"АК-47",30,.10f,2.1f,.009f},
    {"Лопата",0,.56f,0,0},
    {"Пистолет",12,.22f,1.4f,.016f},
    {"Дробовик",6,.85f,2.6f,.056f},
    {"Гранатомёт",1,1.3f,2.9f,.035f}
}};

struct Equipment {
    Item kind;
    int rounds, reserve;
};

struct Pickup {
    Equipment item;
    Vec3 position;
    float yaw;
    bool trophy=false;
};

// Coordinates relative to the grip. The working end points down -Z.
struct EquipmentModels {
    Mesh pistol, shotgun, stock, blade, handle;
    Mesh pistolSleeves, pistolGloves, shovelSleeves, shovelGloves;

    void build() {
        loadOBJ("assets/models/pistol.obj",pistol);
        for (Mesh* part : {&pistolSleeves,&pistolGloves,&shovelSleeves,&shovelGloves})
            part->mode=GL_TRIANGLES;
        using Model = TankModel;
        Model::box(shotgun,{0,.055f,-.09f},{.047f,.084f,.235f});
        Model::box(shotgun,{0,.053f,.023f},{.038f,.072f,.021f});
        Model::box(shotgun,{.024f,.063f,-.12f},{.003f,.036f,.105f});
        Model::cylinder(shotgun,{0,.079f,-.2f},{0,.079f,-.78f},.016f);
        Model::cylinder(shotgun,{0,.04f,-.2f},{0,.04f,-.64f},.015f);
        Model::cylinder(shotgun,{0,.04f,-.64f},{0,.04f,-.66f},.017f);
        for (int side : {-1,1})
            Model::box(shotgun,{side*.011f,.105f,-.035f},{.008f,.016f,.02f});
        Model::box(shotgun,{0,.099f,-.75f},{.005f,.011f,.009f});
        Model::box(shotgun,{0,-.013f,-.06f},{.009f,.006f,.095f});
        Model::box(shotgun,{0,-.001f,-.105f},{.009f,.024f,.005f});
        Model::cylinder(stock,{0,.009f,-.01f},{0,.009f,.12f},.027f);
        Model::box(stock,{0,.016f,.20f},{.045f,.105f,.20f});
        Model::box(shotgun,{0,.016f,.306f},{.047f,.106f,.015f});
        Model::cylinder(stock,{0,.04f,-.24f},{0,.04f,-.48f},.034f);
        for (int i=0;i<14;i++) {
            float z=-.265f-i*.014f;
            Model::cylinder(stock,{0,.04f,z},{0,.04f,z-.009f},.036f);
        }

        Model::cylinder(handle,{0,0,.09f},{0,0,-.60f},.019f);
        Model::cylinder(blade,{0,0,-.50f},{0,0,-.67f},.023f);
        // Folded steel with a raised center rib and a pointed cutting edge.
        for (int side : {-1,1}) {
            float x=side*.095f;
            Vec3 a{0,.023f,-.59f}, b{x,.04f,-.59f};
            Vec3 c{x,.025f,-.77f}, d{0,.006f,-.89f};
            Model::face(blade,a,b,c,d);
            Model::face(blade,d,c,b,a);
            Model::box(blade,{x*.5f,.031f,-.59f},{.095f,.023f,.015f});
        }
        Model::cylinder(blade,{0,.018f,-.62f},{0,.008f,-.79f},.008f);
        sleeve(pistolSleeves,{.34f,-.53f,-.18f},{.15f,-.31f,-.515f},.080f);
        sleeve(pistolSleeves,{-.29f,-.52f,-.23f},{.052f,-.295f,-.56f},.080f);
        grip(pistolGloves,{.105f,-.27f,-.56f},false);
        grip(pistolGloves,{.061f,-.26f,-.57f},true);
        characterEllipsoid(pistolGloves,{.143f,-.30f,-.52f},{.043f,.044f,.054f});
        characterEllipsoid(pistolGloves,{.05f,-.29f,-.56f},{.046f,.043f,.048f});
        sleeve(shovelSleeves,{.4f,-.52f,-.12f},{.245f,-.34f,-.39f},.082f);
        sleeve(shovelSleeves,{-.29f,-.51f,-.25f},{.028f,-.30f,-.68f},.083f);
        grip(shovelGloves,{.21f,-.30f,-.43f},false);
        grip(shovelGloves,{.03f,-.268f,-.71f},true);
        characterEllipsoid(shovelGloves,{.243f,-.33f,-.39f},{.043f,.045f,.045f});
        characterEllipsoid(shovelGloves,{.02f,-.29f,-.68f},{.046f,.045f,.048f});
    }
};

} // namespace ze
