#pragma once
#include <cmath>

namespace ze {

// Original procedural avatar in metres. Forward is -Z; feet are at Y=0.
// Each material is a separate mesh so remote actors can share geometry.
struct CharacterMeshes {
    Mesh jacket, vest, hood, mask, visor, gloves;
    Mesh leftLeg, rightLeg, leftBoot, rightBoot, leftPad, rightPad;
    Mesh firstSleeves, firstGloves, supportSleeve, supportGlove;
};

inline void characterVertex(Mesh& mesh, const Vec3& p, const Vec3& n, float u, float v) {
    mesh.v.insert(mesh.v.end(), {p.x,p.y,p.z,n.x,n.y,n.z,u,v});
}

inline void characterBox(Mesh& mesh, const Vec3& center, const Vec3& size) {
    Mesh quads;
    appendBox(quads,center,size,1.0f,false);
    for (size_t i=0;i+32<=quads.v.size();i+=32)
        for (int corner : {0,1,2,0,2,3})
            mesh.v.insert(mesh.v.end(),quads.v.begin()+i+corner*8,quads.v.begin()+i+corner*8+8);
}

inline void characterEllipsoid(Mesh& mesh, const Vec3& center, const Vec3& radius,
                               int rings=8, int sides=12) {
    const float pi=3.14159265f;
    auto point = [&](int ring,int side) {
        float a=pi*ring/rings, b=2*pi*side/sides;
        return Vec3{center.x+radius.x*std::sin(a)*std::cos(b),
                    center.y+radius.y*std::cos(a),
                    center.z+radius.z*std::sin(a)*std::sin(b)};
    };
    auto emit = [&](int ring,int side) {
        Vec3 p=point(ring,side);
        Vec3 n=normalize(Vec3{(p.x-center.x)/radius.x,(p.y-center.y)/radius.y,
                              (p.z-center.z)/radius.z});
        characterVertex(mesh,p,n,(float)side/sides,(float)ring/rings);
    };
    for (int ring=0;ring<rings;ring++) for (int side=0;side<sides;side++) {
        emit(ring,side); emit(ring+1,side+1); emit(ring+1,side);
        emit(ring,side); emit(ring,side+1); emit(ring+1,side+1);
    }
}

inline void characterLimb(Mesh& mesh, const Vec3& a, const Vec3& b,
                          float ra, float rb, int sides=10) {
    Vec3 axis=normalize(b-a);
    Vec3 ref=std::fabs(axis.y)>0.88f ? Vec3{0,0,1} : Vec3{0,1,0};
    Vec3 right=normalize(cross(axis,ref)), forward=normalize(cross(axis,right));
    const float pi=3.14159265f;
    auto emit = [&](bool end,int i) {
        float t=2*pi*i/sides;
        Vec3 radial=right*std::cos(t)+forward*std::sin(t);
        Vec3 p=(end ? b : a)+radial*(end ? rb : ra);
        characterVertex(mesh,p,radial,(float)i/sides,end ? 1.0f : 0.0f);
    };
    for (int i=0;i<sides;i++) {
        emit(false,i);emit(true,i+1);emit(true,i);
        emit(false,i);emit(false,i+1);emit(true,i+1);
    }
}

// Cross sections of clothing, from the hem upwards. The small variations
// in radius produce folds at the joints and under the webbing.
struct Section {
    float y, width, depth, offset;
};

inline void garment(Mesh& mesh, Vec3 origin, std::initializer_list<Section> sections) {
    constexpr int sides=24;
    auto vertex = [&](const Section& ring, int i, float slope) {
        float a=i*6.2831853f/sides, x=std::cos(a), z=std::sin(a);
        Vec3 p=origin+Vec3{ring.width*x,ring.y,ring.depth*z+ring.offset};
        Vec3 n=normalize({x/ring.width,slope/ring.width,z/ring.depth});
        characterVertex(mesh,p,n,i/8.0f,ring.y*4.0f);
    };
    for (auto a=sections.begin(); a+1!=sections.end(); ++a) {
        const auto& b=*(a+1);
        float slope=(a->width-b.width)/(b.y-a->y);
        for (int i=0;i<sides;i++) {
            vertex(*a,i,slope); vertex(b,i,slope); vertex(b,i+1,slope);
            vertex(*a,i,slope); vertex(b,i+1,slope); vertex(*a,i+1,slope);
        }
    }
}

inline void sleeve(Mesh& mesh, Vec3 elbow, Vec3 wrist, float size) {
    Vec3 axis=wrist-elbow;
    const float folds[]={1.0f,0.94f,0.98f,0.84f,0.89f,0.78f,0.75f,0.65f,0.72f,0.62f};
    for (int i=0;i<9;i++)
        characterLimb(mesh,elbow+axis*(i/9.0f),elbow+axis*((i+1)/9.0f),
                      folds[i]*size,folds[i+1]*size,18);
}

inline void grip(Mesh& mesh, Vec3 center, bool support) {
    auto joint=[&](float x,float y,float z) { return center+Vec3{x,y,z}; };
    if (support) {
        characterEllipsoid(mesh,joint(-.035f,-.027f,.01f),{.034f,.037f,.062f});
        for (int i=0;i<4;i++) {
            float z=.037f-i*.021f;
            Vec3 a=joint(-.025f,-.046f,z), b=joint(.023f,-.036f,z), c=joint(.034f,.002f,z);
            characterLimb(mesh,a,b,.012f,.011f);
            characterLimb(mesh,b,c,.011f,.009f);
            characterEllipsoid(mesh,c,{.01f,.013f,.01f});
        }
        characterLimb(mesh,joint(-.045f,-.015f,.04f),joint(-.03f,.026f,-.025f),.017f,.012f);
        characterEllipsoid(mesh,joint(-.03f,.026f,-.025f),{.012f,.012f,.019f});
    } else {
        characterEllipsoid(mesh,joint(.03f,0,.026f),{.034f,.052f,.043f});
        for (int i=0;i<4;i++) {
            float y=.028f-i*.021f;
            Vec3 a=joint(.036f,y,.018f), b=joint(.025f,y,-.021f), c=joint(-.014f,y,-.029f);
            characterLimb(mesh,a,b,.012f,.011f);
            characterLimb(mesh,b,c,.011f,.009f);
            characterEllipsoid(mesh,c,{.011f,.011f,.011f});
        }
        characterLimb(mesh,joint(.02f,.025f,.048f),joint(-.023f,.022f,.005f),.018f,.012f);
    }
}

inline CharacterMeshes makeCharacterMeshes() {
    CharacterMeshes m;
    for (Mesh* part : {&m.jacket,&m.vest,&m.hood,&m.mask,&m.visor,&m.gloves,
                       &m.leftLeg,&m.rightLeg,&m.leftBoot,&m.rightBoot,&m.leftPad,&m.rightPad,
                       &m.firstSleeves,&m.firstGloves,&m.supportSleeve,&m.supportGlove}) part->mode=GL_TRIANGLES;
    garment(m.jacket,{},{{.86f,.20f,.14f,0},{.91f,.22f,.15f,0},{.98f,.18f,.13f,0},
        {1.03f,.19f,.14f,0},{1.09f,.18f,.14f,0},{1.23f,.20f,.15f,0},
        {1.41f,.235f,.16f,0},{1.48f,.23f,.14f,0},{1.54f,.13f,.106f,0},{1.57f,.08f,.08f,0}});
    garment(m.vest,{},{{.96f,.205f,.157f,0},{1.02f,.21f,.16f,0},{1.04f,.18f,.13f,0},
        {1.12f,.205f,.17f,0},{1.39f,.228f,.18f,0},{1.47f,.20f,.15f,0}});
    garment(m.vest,{},{{.98f,.12f,.065f,.21f},{1.01f,.17f,.11f,.23f},
        {1.26f,.18f,.115f,.23f},{1.42f,.17f,.10f,.22f},{1.48f,.09f,.065f,.21f}});
    characterBox(m.vest,{0,1.31f,.34f},{.31f,.17f,.06f});
    characterBox(m.vest,{0,1.10f,.35f},{.28f,.15f,.085f});
    characterBox(m.mask,{0,1.21f,.395f},{.29f,.015f,.01f});
    characterBox(m.mask,{0,1.44f,.24f},{.13f,.018f,.10f});
    for (int side : {-1,1}) {
        float x=side*.115f;
        characterBox(m.mask,{x,1.25f,.376f},{.032f,.36f,.019f});
        characterBox(m.gloves,{x,1.29f,.39f},{.05f,.04f,.025f});
        characterBox(m.vest,{side*.18f,1.20f,.25f},{.065f,.20f,.14f});
        characterBox(m.mask,{x,1.35f,-.154f},{.046f,.27f,.045f});
        characterBox(m.vest,{side*.095f,1.15f,-.18f},{.085f,.155f,.08f});
        characterBox(m.mask,{side*.095f,1.20f,-.224f},{.082f,.045f,.017f});
        characterBox(m.gloves,{side*.095f,1.18f,-.234f},{.024f,.024f,.01f});
        characterBox(m.vest,{side*.19f,.98f,-.085f},{.085f,.15f,.12f});
        Vec3 shoulder{side*.215f,1.425f,0};
        Vec3 elbow=side<0 ? Vec3{-.105f,1.14f,-.35f} : Vec3{.32f,1.20f,-.15f};
        Vec3 wrist=side<0 ? Vec3{.087f,1.322f,-.66f} : Vec3{.17f,1.25f,-.25f};
        characterEllipsoid(m.jacket,shoulder,{.085f,.095f,.097f});
        characterLimb(m.jacket,shoulder,elbow,.086f,.067f,18);
        characterEllipsoid(m.jacket,elbow,{.069f,.072f,.071f});
        sleeve(m.jacket,elbow,wrist,.075f);
        characterEllipsoid(m.gloves,wrist,{.042f,.041f,.044f});
        grip(m.gloves,side<0 ? Vec3{.13f,1.35f,-.68f} : Vec3{.13f,1.25f,-.27f},side<0);
        Mesh& leg=side<0 ? m.leftLeg : m.rightLeg;
        Mesh& boot=side<0 ? m.leftBoot : m.rightBoot;
        Mesh& pad=side<0 ? m.leftPad : m.rightPad;
        Vec3 hip{side*.105f,0,0};
        garment(leg,hip,{{-.81f,.066f,.07f,.005f},{-.74f,.088f,.094f,.01f},
            {-.68f,.083f,.090f,.01f},{-.60f,.095f,.106f,.01f},{-.52f,.085f,.095f,-.008f},
            {-.46f,.096f,.104f,-.03f},{-.42f,.082f,.095f,-.04f},{-.39f,.09f,.106f,-.035f},
            {-.31f,.096f,.115f,-.02f},{-.19f,.105f,.126f,0},{-.05f,.105f,.134f,0},{.02f,.095f,.12f,0}});
        characterBox(leg,{side*.20f,-.235f,0},{.054f,.15f,.14f});
        characterBox(leg,{side*.20f,-.18f,0},{.06f,.045f,.15f});
        characterEllipsoid(pad,{hip.x,-.43f,-.126f},{.071f,.086f,.035f});
        for (float y : {-.39f,-.48f}) characterBox(pad,{hip.x,y,-.03f},{.185f,.028f,.19f});
        garment(boot,hip,{{-.94f,.066f,.087f,0},{-.88f,.075f,.095f,0},
            {-.79f,.068f,.078f,0},{-.73f,.072f,.08f,0}});
        characterEllipsoid(boot,{hip.x,-.893f,-.079f},{.075f,.064f,.155f});
        characterBox(boot,{hip.x,-.944f,-.076f},{.145f,.032f,.284f});
        for (int i=0;i<4;i++) characterBox(boot,{hip.x,-.87f+i*.026f,-.087f},{.088f,.009f,.018f});
    }
    characterEllipsoid(m.hood,{0,1.66f,.018f},{.128f,.176f,.145f},16,24);
    characterEllipsoid(m.hood,{0,1.53f,0},{.154f,.077f,.15f});
    characterEllipsoid(m.mask,{0,1.656f,-.095f},{.107f,.129f,.076f},14,24);
    for (int side : {-1,1}) {
        float x=side*.052f;
        characterEllipsoid(m.mask,{x,1.69f,-.153f},{.052f,.047f,.035f});
        characterEllipsoid(m.visor,{x,1.69f,-.179f},{.043f,.037f,.016f});
        characterEllipsoid(m.visor,{x-.012f,1.704f,-.194f},{.012f,.006f,.003f});
    }
    characterEllipsoid(m.mask,{0,1.595f,-.153f},{.071f,.065f,.054f});
    for (int i=0;i<5;i++) {
        float z=-.18f-i*.013f;
        characterLimb(m.mask,{0,1.59f,z},{0,1.59f,z-.013f},.047f,.047f,24);
        characterLimb(m.gloves,{0,1.59f,z},{0,1.59f,z-.004f},.049f,.049f,24);
    }
    characterEllipsoid(m.gloves,{0,1.59f,-.246f},{.046f,.046f,.008f});
    sleeve(m.firstSleeves,{.39f,-.52f,-.12f},{.218f,-.31f,-.416f},.087f);
    sleeve(m.supportSleeve,{-.25f,-.52f,-.29f},{.132f,-.217f,-.836f},.085f);
    characterEllipsoid(m.supportGlove,{.134f,-.218f,-.834f},{.044f,.042f,.046f});
    characterEllipsoid(m.firstGloves,{.216f,-.3f,-.416f},{.042f,.045f,.046f});
    grip(m.firstGloves,{.18f,-.29f,-.45f},false);
    grip(m.supportGlove,{.18f,-.19f,-.86f},true);
    return m;
}

} // namespace ze
