#pragma once

namespace ze {

inline void Engine::bakeShadows(Vec3 sun) {
    Mat4 light=mat4FPSView(sun*95.f,std::atan2(-sun.x,sun.z),-std::asin(sun.y));
    if (!shader_.beginShadowMap(light)) return;
    for (const auto& mesh : baked_)
        if (mesh.vertexCount()) drawMesh(mesh);
    for (const auto& house : houses_)
        for (const auto& batch : house.opaque) drawMesh(batch.second);
    for (const auto& [skin,mesh] : vegetation_) {
        if (alphaSkin_[skin]) {
            glEnable(GL_TEXTURE_2D);
            glEnable(GL_ALPHA_TEST);
            glAlphaFunc(GL_GREATER,.4f);
            glBindTexture(GL_TEXTURE_2D,skins_[skin]);
        }
        drawMesh(mesh);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_TEXTURE_2D);
    }
    shader_.endShadowMap();
}

inline void Engine::addRoofSheet(Vec3 eave, Vec3 ridge, float width, int panel) {
    int skin = skinId("roof_sheet");
    if (!building_ || skin<0) return;
    Mesh sheet;
    sheet.mode = GL_TRIANGLES;
    const Vec3 slope = ridge-eave;
    const float length = std::sqrt(dot(slope,slope));
    const Vec3 across{0,0,1};
    const Vec3 up = normalize(cross(slope,across))*float(roofSide_);
    const int waves = std::max(1,int(std::round(width/.17f)));
    const int steps = waves*6;
    const float period = width/waves;
    const float uvScale = skinUv_[skin];
    auto point = [&](int i, float t, float face) {
        float z = width*i/steps;
        float phase = i*Tank::pi/3;
        float height = .019f*(1.f-std::cos(phase)) + face;
        Vec3 pos = eave+slope*t+across*z+up*height;
        Vec3 normal = normalize(up-across*(.019f*2*Tank::pi/period*std::sin(phase)));
        if (face<0) normal=normal*-1.f;
        sheet.v.insert(sheet.v.end(),{pos.x,pos.y,pos.z,normal.x,normal.y,normal.z,
                                     length*t*uvScale, (panel*width+z)*uvScale});
    };
    for (int i=0;i<steps;i++) {
        // Both sides use the same wave profile. The underside is visible from
        // inside a damaged house and when a panel falls off the roof.
        for (float face : {0.f,-.012f}) {
            int a = (roofSide_>0)==(face==0) ? i : i+1;
            int b = a==i ? i+1 : i;
            point(a,0,face); point(a,1,face); point(b,1,face);
            point(a,0,face); point(b,1,face); point(b,0,face);
        }
    }
    building_->addSurface(std::move(sheet),skin,false,roofSide_);
}

inline void Engine::addGroundCover() {
    groundCover_.clear();
    unsigned seed=91743;
    auto random=[&](){return skinRand(seed)/16777216.f;};
    auto patch=[&](float x,float z)->GroundPatch& {
        return groundCover_[{int(std::floor(x/10)),int(std::floor(z/10))}];
    };
    auto grass=[&](float x,float z,float height) {
        if (std::abs(x)<roadHalfWidth(z) || std::abs(z)<roadHalfWidth(x)) return;
        for (const auto& house : houses_) {
            float dx=std::abs(x-house.center.x);
            float dz=z-house.center.z;
            if (dx<house.width*.5f+.4f && std::abs(dz)<house.depth*.5f+.4f) return;
            if (dx<1.65f && dz<0 && -dz<house.depth*.5f+2.45f) return;
        }
        Mesh& mesh=patch(x,z).blades;
        mesh.mode=GL_TRIANGLES;
        float tint=random();
        for (int i=0;i<12;i++) {
            float angle=random()*2*Tank::pi;
            Vec3 outward{std::cos(angle),0,std::sin(angle)};
            float r=.025f+random()*.17f;
            Vec3 base{x+outward.x*r,0,z+outward.z*r};
            base.y=groundY(base.x,base.z)-.018f;
            float h=height*(.55f+random()*.6f);
            float width=.006f+random()*.013f;
            Vec3 side{-outward.z*width,0,outward.x*width};
            Vec3 middle=base+Vec3{0,h*.56f,0}+outward*(h*.11f);
            Vec3 tip=base+Vec3{0,h,0}+outward*(h*(.2f+random()*.46f));
            Vec3 n=normalize(outward+Vec3{0,1.75f,0});
            float u=std::clamp(tint+.2f*(random()-.5f),.02f,.98f);
            auto emit=[&](Vec3 p,float v) {
                mesh.v.insert(mesh.v.end(),{p.x,p.y,p.z,n.x,n.y,n.z,u,v});
            };
            Vec3 left=middle-side*.65f, right=middle+side*.65f;
            emit(base-side,.02f); emit(base+side,.02f); emit(right,.55f);
            emit(base-side,.02f); emit(right,.55f); emit(left,.55f);
            emit(left,.55f); emit(right,.55f); emit(tip,.98f);
        }
    };
    auto stone=[&](float x,float z,float radius) {
        Mesh& mesh=patch(x,z).stones;
        mesh.mode=GL_TRIANGLES;
        float y=groundY(x,z)+.02f;
        float angle=random()*2*Tank::pi;
        float h=radius*(.38f+.5f*random());
        Vec3 top{x+radius*.2f,y+h,z};
        Vec3 ring[6];
        for (int i=0;i<6;i++) {
            float a=angle+i*Tank::pi/3;
            float r=radius*(.67f+random()*.4f);
            ring[i]={x+std::cos(a)*r,y-.018f+random()*.015f,z+std::sin(a)*r};
        }
        float u=random(),v=random();
        for (int i=0;i<6;i++) {
            Vec3 a=ring[i], b=ring[(i+1)%6];
            Vec3 n=normalize(cross(b-top,a-top));
            for (const auto& p : {top,b,a})
                mesh.v.insert(mesh.v.end(),{p.x,p.y,p.z,n.x,n.y,n.z,
                                           u+(p.x-x)*.7f,v+(p.z-z)*.7f});
        }
    };
    for (int i=0;i<5200;i++) {
        float x=(random()-.5f)*120,z=(random()-.5f)*142;
        grass(x,z,.12f+random()*.32f);
    }
    // Uneven bands of turf and gravel on the two roads, plus longer grass
    // around the foot of the fence. Use a separate seed from the game world.
    for (int axis : {0,1}) for (int side : {-1,1}) {
        for (int i=0;i<790;i++) {
            float along=random()*152-76;
            float offset=side*(roadHalfWidth(along)+.1f+random()*1.75f);
            grass(axis ? along : offset,axis ? offset : along,.12f+random()*.38f);
        }
        for (int i=0;i<340;i++) {
            float along=random()*136-68;
            float offset=side*(roadHalfWidth(along)-.65f+random()*1.35f);
            if (std::abs(along)<4) continue;
            stone(axis ? along : offset,axis ? offset : along,.022f+random()*.087f);
        }
    }
    for (const auto& fence : fences_) {
        Vec3 pos=fence.bounds.pos;
        for (int i=0;i<4;i++)
            grass(pos.x+random()*.92f-.46f,pos.z+random()*.92f-.46f,.28f+random()*.45f);
    }
}

inline void Engine::drawGroundCover(Vec3 camera) const {
    if (groundCover_.empty()) return;
    auto visible=[&](const std::pair<int,int>& key) {
        float x=key.first*10+5-camera.x,z=key.second*10+5-camera.z;
        return x*x+z*z<65*65;
    };
    bindSkin(skinId("concrete"));
    for (const auto& [key,patch] : groundCover_)
        if (visible(key) && patch.stones.vertexCount()) drawMesh(patch.stones);
    bindSkin(skinId("grass_blades"));
    glDisable(GL_CULL_FACE);
    for (const auto& [key,patch] : groundCover_)
        if (visible(key) && patch.blades.vertexCount()) drawMesh(patch.blades);
    if (!std::getenv("ZE_NO_CULL")) glEnable(GL_CULL_FACE);
}

inline void Engine::clearGroundCover(Vec3 center,float radius) {
    for (auto& [key,patch] : groundCover_) {
        if (std::abs(key.first*10+5-center.x)>radius+6 ||
            std::abs(key.second*10+5-center.z)>radius+6) continue;
        for (Mesh* mesh : {&patch.blades,&patch.stones}) {
            auto& data=mesh->v;
            size_t dest=0;
            for (size_t i=0;i<data.size();i+=24) {
                float dx=data[i]-center.x,dz=data[i+2]-center.z;
                if (dx*dx+dz*dz<radius*radius) continue;
                if (dest!=i) std::copy_n(data.data()+i,24,data.data()+dest);
                dest+=24;
            }
            data.resize(dest);
        }
    }
}

} // namespace ze
