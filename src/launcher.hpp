#pragma once

namespace ze {

struct Launcher {
    static constexpr int capacity=20;
    static constexpr float radius=10.f, period=.14f, reload=6.f;
    static constexpr float pi=3.14159265f;
    struct Rocket {
        Vec3 start, end, position;
        float age=0, duration=0;
        Vec3 point(float t) const {
            return start+(end-start)*t+Vec3{0,52.f*t*(1-t),0};
        }
    };
    Vec3 pos, target, locked;
    float heading=0, next=0, reloadTime=0, zoom=29;
    float yaw=pi, speed=0, steering=0, tilt=0, roll=0;
    bool driving=false, destroyed=false;
    int loaded=capacity, queued=0;
    unsigned seed=5817;
    bool present=false, operating=false, follow=false;
    std::vector<Rocket> rockets;
    Vec3 forward() const { return {std::sin(yaw),0,-std::cos(yaw)}; }
    Vec3 right() const { return {std::cos(yaw),0,std::sin(yaw)}; }
    float distance(Vec3 p) const {
        return std::hypot(std::max(0.f,std::abs(dot(right(),p-pos))-1.3f),
                          std::max(0.f,std::abs(dot(forward(),p-pos))-3.4f));
    }
    float random() { return skinRand(seed)/16777216.f; }
    Vec3 tube(int index) const {
        return {(index%10-4.5f)*.225f,(index/10)*.28f,0};
    }
    Vec3 launchPoint(int index) const {
        Vec3 origin=pos+Vec3{0,2.6f,0}-forward()*.7f;
        Vec3 tubePos=tube(index);
        float x=tubePos.x, y=tubePos.y*.719f+1.35f, z=-1.4f+tubePos.y*.695f;
        return origin+Vec3{x*std::cos(heading)-z*std::sin(heading),y,
                           x*std::sin(heading)+z*std::cos(heading)};
    }
};

struct LauncherModel {
    Mesh paint, trim, tires, windows, rails, tubes, rounds, rocket, fins;
    LauncherModel() {
        auto box=TankModel::box;
        auto tube=TankModel::cylinder;
        box(trim,{0,.78f,0},{1.85f,.37f,6.65f});
        box(paint,{0,1.02f,-2.62f},{2.24f,.39f,1.52f});
        box(paint,{0,1.48f,-2.69f},{1.91f,.65f,1.28f});
        box(paint,{0,1.72f,-1.23f},{2.36f,1.18f,1.64f});
        box(paint,{0,2.58f,-1.22f},{2.42f,.11f,1.74f});
        box(windows,{0,2.31f,-2.05f},{2.1f,.47f,.045f});
        box(paint,{0,2.31f,-2.085f},{.07f,.47f,.055f});
        box(trim,{0,.78f,-3.39f},{2.56f,.2f,.15f});
        for (int i=0;i<8;i++) box(trim,{0,1.22f+i*.055f,-3.35f},{1.18f,.035f,.055f});
        box(paint,{0,1.22f,1.56f},{2.49f,.31f,3.98f});
        box(trim,{0,1.47f,.7f},{1.64f,.28f,1.1f});
        tube(paint,{0,1.53f,.7f},{0,2.59f,.7f},.63f,24);
        for (int s : {-1,1}) {
            float x=s*1.14f;
            box(paint,{x,1.44f,-1.19f},{.10f,.63f,1.45f});
            box(windows,{s*1.19f,2.31f,-1.22f},{.04f,.46f,1.4f});
            box(trim,{s*1.24f,1.73f,-.79f},{.06f,.055f,.19f});
            box(trim,{s*1.23f,1.06f,-1.15f},{.35f,.08f,1.05f});
            box(paint,{s*1.02f,1.32f,-2.66f},{.41f,.14f,1.44f});
            box(windows,{s*.9f,1.35f,-3.37f},{.26f,.26f,.05f});
            box(trim,{s*1.07f,1.1f,3.48f},{.28f,.22f,.13f});
            box(paint,{s*.68f,2.03f,.7f},{.14f,1.13f,.78f});
            for (float z : {-2.48f,1.34f,2.61f}) {
                tube(tires,{s*.87f,.56f,z},{s*1.25f,.56f,z},.55f,24);
                tube(trim,{s*1.24f,.56f,z},{s*1.28f,.56f,z},.31f,24);
                tube(paint,{s*1.28f,.56f,z},{s*1.32f,.56f,z},.18f,24);
                for (int i=0;i<8;i++) {
                    float a=i*Launcher::pi/4;
                    box(trim,{s*1.32f,.56f+.23f*std::sin(a),z+.23f*std::cos(a)},{.035f,.05f,.05f});
                }
            }
        }
        for (int row=0;row<2;row++) {
            for (int i=0;i<10;i++) {
                float x=(i-4.5f)*.225f;
                box(rails,{x,row*.28f-.105f,0},{.17f,.07f,4.7f});
                box(rails,{x,row*.28f-.04f,0},{.045f,.11f,4.7f});
            }
            for (float z : {-1.85f,0.f,1.85f})
                box(rails,{0,row*.28f-.16f,z},{2.42f,.12f,.15f});
        }
        for (int side : {-1,1}) box(rails,{side*1.15f,.04f,0},{.09f,.52f,4.7f});
        tube(tubes,{0,0,-1.83f},{0,0,1.95f},.083f,12);
        tube(rounds,{0,0,-1.95f},{0,0,-1.83f},.075f,12);
        for (int s : {-1,1}) {
            box(fins,{s*.11f,0,1.77f},{.09f,.022f,.33f});
            box(fins,{0,s*.11f,1.77f},{.022f,.09f,.33f});
        }
        tube(rocket,{0,0,-.8f},{0,0,.8f},.085f,12);
        tube(rocket,{0,0,-.92f},{0,0,-.8f},.06f,12);
    }
};

struct Crater {
    Vec3 center;
    float radius, depth;
    float displacement(float x, float z) const {
        float dx=x-center.x, dz=z-center.z;
        float r=std::sqrt(dx*dx+dz*dz)/radius;
        if (r>=1) return 0;
        float floor=std::max(0.f,1-r*r*1.65f);
        float rim=std::max(0.f,1-std::abs(r-.82f)*5.56f);
        return depth*(.15f*rim-floor*floor);
    }
};

} // namespace ze
