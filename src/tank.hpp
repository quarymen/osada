#pragma once

namespace ze {

struct Tank {
    static constexpr float pi = 3.14159265f;
    static constexpr float length = 3.15f, width = 1.65f;
    static constexpr float barrel = 4.65f, reload = 3.6f;
    Vec3 pos;
    float heading=0, yaw=0, pitch=0, speed=0, turn=0, travel=0, rotation=0;
    float cycle=0, blast=0, recoil=0;
    float tilt=0, roll=0;
    // Signed displacement of each track relative to the chassis.
    std::array<std::array<float,17>,2> suspension{};
    int shells=24;
    int grenadeHits=0;
    int enemyDriver=-1;
    float enemyAim=0;
    bool destroyed=false;
    bool present=false, driving=false, scoped=false;
    Vec3 forward() const { return {std::sin(heading),0,-std::cos(heading)}; }
    Vec3 right() const { return {std::cos(heading),0,std::sin(heading)}; }
    Vec3 axis() const {
        return {std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch)};
    }
    Vec3 up() const {
        return right()*(-std::sin(roll))+Vec3{0,std::cos(tilt)*std::cos(roll),0}
               -forward()*(std::sin(tilt)*std::cos(roll));
    }
    Vec3 pivot() const { return pos+up()*1.94f; }
    float trackOffset(int side,float z) const {
        float index=std::clamp((z+2.63f)*16/5.26f,0.f,16.f);
        int a=std::min(15,(int)index);
        const auto& samples=suspension[side>0];
        return samples[a]+(samples[a+1]-samples[a])*(index-a);
    }
    float distance(Vec3 p) const {
        Vec3 offset=p-pos;
        float dx=std::max(0.f,std::abs(dot(right(),offset))-width);
        float dz=std::max(0.f,std::abs(dot(forward(),offset))-length);
        return std::hypot(dx,dz);
    }
    struct Shell { Vec3 pos, velocity; float age=0; bool hostile=false; };
    std::vector<Shell> flying;
    struct Burst { Vec3 pos; float age=0; bool rocket=false, grenade=false; };
    std::deque<Burst> bursts;
};

// Local coordinates in metres, with the front of the vehicle facing -Z.
struct TankModel {
    Mesh hull, turret, gun, tracks, trim, hatch, glass, wheel, shoe, markings;
    static void face(Mesh& mesh, Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
        Vec3 normal=normalize(cross(b-a,c-a));
        for (auto p : {a,b,c,d}) {
            float u=std::abs(normal.x)>.7f ? p.z : p.x;
            float v=std::abs(normal.y)>.7f ? p.z : p.y;
            mesh.v.insert(mesh.v.end(),{p.x,p.y,p.z,normal.x,normal.y,normal.z,u*.43f,v*.43f});
        }
    }
    static void box(Mesh& mesh, Vec3 p, Vec3 size) { appendBox(mesh,p,size,.43f,true); }
    static void cylinder(Mesh& mesh, Vec3 start, Vec3 end, float radius, int sides=24) {
        Vec3 axis=normalize(end-start);
        Vec3 a=normalize(cross(axis,std::abs(axis.y)>.95f ? Vec3{1,0,0}:Vec3{0,1,0}));
        Vec3 b=cross(axis,a);
        for (int i=0;i<sides;i++) {
            auto radial=[&](int k) {
                float angle=k*2*Tank::pi/sides;
                return (a*std::cos(angle)+b*std::sin(angle))*radius;
            };
            Vec3 l=radial(i), r=radial(i+1);
            face(mesh,start+l,start+r,end+r,end+l);
            face(mesh,start,start+r,start+l,start);
            face(mesh,end,end+l,end+r,end);
        }
    }
    static void armor(Mesh& mesh, std::vector<Vec3> bottom, std::vector<Vec3> top) {
        for (size_t i=0;i<bottom.size();i++) {
            size_t j=(i+1)%bottom.size();
            face(mesh,bottom[j],bottom[i],top[i],top[j]);
            face(mesh,top[0],top[j],top[i],top[0]);
            face(mesh,bottom[0],bottom[i],bottom[j],bottom[0]);
        }
    }
    static void number(Mesh& mesh, float x, float y, float z, int digit, float side) {
        const char* data[]={"111101101101111","010110010010111","111001111100111",
                            "111001111001111","101101111001001","111100111001111",
                            "111100111101111","111001001001001","111101111101111","111101111001111"};
        for (int i=0;i<15;i++) if (data[digit][i]=='1')
            box(mesh,{x,y+(.5f-i/3)*.045f,z+side*(i%3-1)*.045f},{.012f,.046f,.046f});
    }
    TankModel() {
        auto deck=[](float w,float y,float front,float rear) {
            return std::vector<Vec3>{{-w,y,front},{w,y,front},{w,y,rear},{-w,y,rear}};
        };
        armor(hull,deck(1.09f,.28f,-2.62f,2.88f),deck(1.15f,.84f,-3.15f,3.04f));
        armor(hull,deck(1.14f,.84f,-3.15f,3.04f),deck(1.13f,1.38f,-1.92f,2.92f));
        box(hull,{0,1.15f,.44f},{3.25f,.40f,4.98f});
        box(trim,{0,.77f,-3.12f},{2.26f,.10f,.13f});
        cylinder(trim,{0,1.37f,0},{0,1.49f,0},1.13f,36);
        for (int s : {-1,1}) {
            float x=s*1.36f;
            box(tracks,{x,.59f,0},{.29f,.78f,5.25f});
            for (int i=0;i<6;i++) {
                float z=-2.48f+i*.99f;
                box(hull,{s*1.62f,1.065f,z},{.07f,.32f,.97f});
                box(trim,{s*1.665f,1.16f,z},{.028f,.052f,.90f});
                for (int k : {-1,1})
                    box(trim,{s*1.67f,.96f,z+k*.36f},{.03f,.05f,.05f});
            }
            box(hull,{x,1.14f,-2.66f},{.57f,.075f,.81f});
            box(trim,{x,1.22f,-2.78f},{.36f,.20f,.2f});
            box(glass,{x,1.23f,-2.89f},{.26f,.105f,.025f});
            box(trim,{s*.81f,.75f,-3.19f},{.15f,.17f,.12f});
            box(trim,{s*1.14f,1.23f,2.99f},{.31f,.15f,.10f});
            box(hull,{s*1.28f,1.43f,2.26f},{.53f,.20f,1.23f});
            for (int i=0;i<3;i++) box(trim,{s*1.29f,1.54f,1.83f+i*.41f},{.54f,.03f,.042f});
        }
        for (int i=0;i<12;i++)
            box(trim,{0,1.4f,1.61f+i*.105f},{2.06f,.045f,.06f});
        for (int i=0;i<5;i++)
            box(trim,{0,.96f+i*.07f,3.03f},{1.88f,.032f,.05f});
        box(hull,{0,1.415f,-1.65f},{.72f,.09f,.42f});
        for (int i=-1;i<=1;i++) box(glass,{i*.21f,1.47f,-1.84f},{.14f,.08f,.1f});

        // Tracks run around six road wheels and two raised end wheels.
        cylinder(wheel,{-.17f,0,0},{.17f,0,0},.415f);
        cylinder(wheel,{-.185f,0,0},{.185f,0,0},.32f);
        cylinder(wheel,{-.21f,0,0},{.21f,0,0},.145f);
        cylinder(wheel,{-.225f,0,0},{.225f,0,0},.083f,12);
        for (int i=0;i<10;i++) {
            float a=i*Tank::pi/5;
            for (int s : {-1,1}) box(wheel,{s*.192f,.22f*std::sin(a),.22f*std::cos(a)},{.026f,.055f,.055f});
        }
        box(shoe,{0,0,0},{.515f,.085f,.156f});
        box(shoe,{0,-.055f,0},{.48f,.036f,.052f});
        for (int s : {-1,1}) box(shoe,{s*.25f,0,0},{.035f,.09f,.11f});

        auto ring=[](float w,float y,float front,float rear) {
            return std::vector<Vec3>{{-w*.56f,y,front},{w*.56f,y,front},{w,y,front+.58f},
                {w,y,rear-.35f},{w*.79f,y,rear},{-w*.79f,y,rear},{-w,y,rear-.35f},{-w,y,front+.58f}};
        };
        armor(turret,ring(1.37f,1.46f,-1.37f,1.38f),ring(1.37f,2.09f,-1.16f,1.44f));
        armor(turret,ring(1.37f,2.09f,-1.16f,1.44f),ring(1.12f,2.34f,-.89f,1.17f));
        box(trim,{0,1.94f,-1.22f},{.92f,.63f,.38f});
        box(turret,{0,1.94f,-1.39f},{.64f,.52f,.24f});
        for (int s : {-1,1}) {
            float x=s*1.39f;
            box(turret,{x,1.84f,.72f},{.18f,.45f,.79f});
            box(trim,{x,2.04f,.72f},{.20f,.05f,.81f});
            for (int i=0;i<3;i++) number(markings,s*1.378f,1.85f,-.25f+s*.17f*(i-1), i==0?2:i==1?1:7,s);
            for (int i=0;i<4;i++) {
                float z=-.82f+i*.16f;
                cylinder(trim,{s*1.16f,2.12f,z},{s*1.44f,2.35f,z-.24f},.069f,12);
            }
            cylinder(hatch,{s*.57f,2.33f,.34f},{s*.57f,2.46f,.34f},.38f);
            cylinder(turret,{s*.57f,2.46f,.34f},{s*.57f,2.51f,.34f},.35f);
            for (int i=-1;i<=1;i++) box(glass,{s*.57f+i*.16f,2.43f,.015f},{.10f,.085f,.11f});
            cylinder(trim,{s*.88f,2.27f,.92f},{s*.88f,3.55f,.96f},.013f,8);
        }
        box(turret,{-.6f,2.43f,-.61f},{.49f,.31f,.43f});
        box(glass,{-.6f,2.44f,-.835f},{.35f,.17f,.03f});
        box(turret,{0,1.88f,1.53f},{2.04f,.45f,.39f});
        for (int i=-2;i<=2;i++) box(trim,{i*.43f,1.86f,1.74f},{.048f,.40f,.05f});

        cylinder(gun,{0,0,-1.30f},{0,0,-Tank::barrel},.107f,32);
        cylinder(gun,{0,0,-1.41f},{0,0,-1.64f},.17f);
        cylinder(gun,{0,0,-2.54f},{0,0,-3.11f},.155f);
        for (float z : {-1.72f,-2.54f,-3.11f,-4.55f})
            cylinder(gun,{0,0,z},{0,0,z-.07f},.135f);
        cylinder(gun,{0,0,-4.58f},{0,0,-4.67f},.128f);
    }
};
} // namespace ze
