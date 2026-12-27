#pragma once

namespace ze {

// Each house owns its breakable geometry. Only a damaged house needs rebuilding.
struct House {
    struct Piece {
        Box bounds;
        Mesh surface;
        bool masonry=false, glass=false, roof=false, gone=false;
        int roofSide=0;
        bool alongX=false, step=false;
    };
    Vec3 center;
    float width, depth, height;
    std::vector<Piece> pieces;
    std::map<int,Mesh> opaque;
    Mesh windows;
    std::vector<Box> collision;
    std::vector<Box> obstacles;
    std::vector<Box> steps;
    Mesh fractures;

    House(Vec3 c,float w,float d,float h) : center(c),width(w),depth(d),height(h) {
        windows.mode=GL_TRIANGLES;
    }

    bool contains(Vec3 point, float margin=0) const {
        return std::abs(point.x-center.x)<width*.5f+margin &&
               std::abs(point.z-center.z)<depth*.5f+margin &&
               point.y>=center.y-.1f && point.y<center.y+height;
    }

    Vec3 entrance() const { return center-Vec3{0,0,depth*.5f}; }

    void addWall(Box wall) {
        bool alongX=wall.size.x>wall.size.z;
        float span=alongX ? wall.size.x : wall.size.z;
        int rows=std::max(1,(int)std::ceil(wall.size.y/.32f));
        int columns=std::max(1,(int)std::ceil(span/.46f));
        float step=span/columns;
        for (int row=0;row<rows;row++) {
            float left=0;
            while (left<span-.001f) {
                float right=std::min(span,left+((row%2 && left==0) ? step*.5f : step));
                Box cell=wall;
                cell.size.y=wall.size.y/rows;
                cell.pos.y+=cell.size.y*(row+.5f)-wall.size.y*.5f;
                float offset=(left+right-span)*.5f;
                if (alongX) {
                    cell.size.x=right-left;
                    cell.pos.x+=offset;
                } else {
                    cell.size.z=right-left;
                    cell.pos.z+=offset;
                }
                pieces.push_back({cell,{},true});
                pieces.back().alongX=alongX;
                left=right;
            }
        }
    }

    void addSurface(Mesh surface, int skin, bool glass, int roofSide) {
        Vec3 low{1e6f,1e6f,1e6f}, high=low*-1;
        for (size_t i=0;i<surface.v.size();i+=8) {
            const float* p=surface.v.data()+i;
            low={std::min(low.x,p[0]),std::min(low.y,p[1]),std::min(low.z,p[2])};
            high={std::max(high.x,p[0]),std::max(high.y,p[1]),std::max(high.z,p[2])};
        }
        Vec3 size=high-low;
        if (glass) {
            size.x=std::max(.06f,size.x);
            size.z=std::max(.06f,size.z);
        }
        pieces.push_back({{(low+high)*.5f,size,skin,glass},std::move(surface),
                          false,glass,roofSide!=0,false,roofSide});
    }

    void rebuild(const std::vector<float>& scales,int brick) {
        opaque.clear();
        windows.clear();
        collision.clear();
        obstacles.clear();
        steps.clear();
        for (const Piece& piece : pieces) {
            if (piece.gone) continue;
            const Box& box=piece.bounds;
            if (box.collides) collision.push_back(box);
            if (piece.step) steps.push_back(box);
            else if (box.collides || piece.surface.v.empty()) obstacles.push_back(box);
            Mesh& mesh=piece.glass ? windows : opaque[box.skin];
            mesh.mode=GL_TRIANGLES;
            if (!piece.surface.v.empty()) {
                mesh.v.insert(mesh.v.end(),piece.surface.v.begin(),piece.surface.v.end());
                continue;
            }
            Mesh faces;
            appendBox(faces,box.pos,box.size,scales[box.skin],true);
            for (size_t i=0;i<faces.v.size();i+=32) {
                // Exposed edges of the plaster reveal the brick core.
                bool edge=piece.masonry && (std::abs(faces.v[i+4])>.5f ||
                    (piece.alongX ? std::abs(faces.v[i+3])>.5f : std::abs(faces.v[i+5])>.5f));
                Mesh& dst=edge && brick>=0 ? opaque[brick] : mesh;
                dst.mode=GL_TRIANGLES;
                for (int k : {0,1,2,0,2,3})
                    dst.v.insert(dst.v.end(),faces.v.begin()+i+k*8,faces.v.begin()+i+k*8+8);
            }
        }
        if (brick>=0 && fractures.vertexCount()) {
            Mesh& exposed=opaque[brick];
            exposed.mode=GL_TRIANGLES;
            exposed.v.insert(exposed.v.end(),fractures.v.begin(),fractures.v.end());
        }
    }
};

struct Debris {
    Vec3 pos, velocity, size, axis;
    float angle=0, spin=0;
    int skin=-1;
    bool settled=false;
    Mesh mesh;
    float restingAngle=0;
};

} // namespace ze
