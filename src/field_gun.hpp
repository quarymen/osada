#pragma once

namespace ze {

struct FieldGun {
    Vec3 pos;
    float yaw;
    int rounds,reserve;
    bool howitzer;
    float pitch=0, cooldown=0, reload=0, roll=0;
    int enemyGunner=-1;
    Vec3 forward() const { return {std::sin(yaw),0,-std::cos(yaw)}; }
    Vec3 axis() const {
        return forward()*std::cos(pitch)+Vec3{0,std::sin(pitch),0};
    }
    Vec3 pivot() const { return pos+Vec3{0,howitzer ? .85f : .76f,0}; }
    const char* name() const { return howitzer ? "Гаубица" : "Максим"; }
};

struct FieldGunModel {
    Mesh wheels, rims, carriage, shield, maxim, howitzer, belt, wood;
    FieldGunModel() {
        using M=TankModel;
        for (int side : {-1,1}) {
            float x=.415f*side;
            M::cylinder(wheels,{x-.04f,0,0},{x+.04f,0,0},.325f,32);
            M::cylinder(rims,{x-.042f,0,0},{x+.042f,0,0},.285f,32);
            M::cylinder(carriage,{x-.055f,0,0},{x+.055f,0,0},.07f);
            for (int i=0;i<8;i++) {
                float a=i*Tank::pi/4;
                M::cylinder(carriage,{x,0,0},{x,.26f*std::cos(a),.26f*std::sin(a)},.013f,8);
            }
            M::cylinder(carriage,{x*.6f,.37f,0},{x*.7f,-.21f,.9f},.036f);
            M::cylinder(wood,{x*.7f,-.21f,.9f},{x*.7f,-.21f,1.14f},.041f);
            M::box(shield,{x*.51f,.61f,-.12f},{.34f,.49f,.035f});
            M::box(shield,{x*.51f,.24f,-.12f},{.34f,.24f,.035f});
        }
        M::cylinder(carriage,{-.42f,0,0},{.42f,0,0},.045f);
        M::box(carriage,{0,.2f,0},{.32f,.38f,.26f});
        M::box(shield,{0,.33f,-.12f},{.14f,.34f,.035f});
        M::box(maxim,{0,0,.19f},{.135f,.16f,.48f});
        M::cylinder(maxim,{0,0,-.045f},{0,0,-.82f},.069f);
        for (float z : {-.06f,-.7f,-.81f}) M::cylinder(maxim,{0,0,z},{0,0,z-.025f},.077f);
        M::cylinder(maxim,{0,0,-.82f},{0,0,-.97f},.024f);
        M::box(maxim,{0,.112f,.07f},{.018f,.06f,.06f});
        M::box(maxim,{0,.085f,-.75f},{.014f,.04f,.021f});
        M::box(maxim,{.25f,-.14f,.16f},{.24f,.29f,.34f});
        for (int i=0;i<9;i++) {
            float a=i*Tank::pi/16;
            Vec3 pos{.07f+.19f*std::sin(a),-.14f+.14f*std::cos(a),.15f};
            M::cylinder(belt,pos+Vec3{0,0,.055f},pos-Vec3{0,0,.055f},.013f,8);
        }
        M::cylinder(howitzer,{0,0,.3f},{0,0,-1.37f},.1f);
        M::cylinder(howitzer,{0,0,-1.31f},{0,0,-1.42f},.124f);
        M::box(howitzer,{0,0,.35f},{.27f,.26f,.31f});
        for (int side : {-1,1})
            M::cylinder(howitzer,{.145f*side,-.11f,.22f},{.145f*side,-.11f,-.52f},.047f);
    }
};

} // namespace ze
