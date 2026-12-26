#pragma once
#include "engine.hpp"

namespace ze {

inline void buildHouse(Engine& engine, float cx, float cz, float w, float d, float h, int variant) {
    const char* skin = variant % 4 == 0 ? "brick" :
                       variant % 3 == 0 ? "damaged_plaster" : "plaster";
    float gh = engine.groundY(cx, cz);
    engine.beginHouse({cx,gh,cz},w,d,h);
    // All pieces of one building share a datum: sampling terrain separately
    // made the lintels stair-step and left daylight beneath adjoining walls.
    auto wallX = [&](float x, float z, float len, float height, const char* material) {
        engine.addBox({x,gh+height/2,z},{len,height,0.4f},material);
    };
    auto wallZ = [&](float x, float z, float len, float height, const char* material) {
        engine.addBox({x,gh+height/2,z},{0.4f,height,len},material);
    };
    const float doorW=1.48f;
    float frontWing=(w-doorW)/2;
    const float windowW=1.18f;
    for (int side : {-1,1}) {
        float wx=cx+side*(doorW/2+frontWing/2);
        float pier=(frontWing-windowW)/2;
        for (int end : {-1,1})
            wallX(wx+end*(windowW/2+pier/2),cz-d/2,pier,h,skin);
        engine.addBox({wx,gh+0.57f,cz-d/2},{windowW,1.14f,0.4f},skin);
        engine.addBox({wx,gh+2.27f+(h-2.27f)/2,cz-d/2},
                      {windowW,h-2.27f,0.4f},skin);
        float face=cz-d/2-0.235f;
        float paneHalf=(windowW-0.10f)*0.5f;
        engine.addGlassPane({wx-paneHalf,gh+1.16f,face},
                            {wx+paneHalf,gh+1.16f,face},
                            {wx+paneHalf,gh+2.22f,face},
                            {wx-paneHalf,gh+2.22f,face});
        for (int frame : {-1,1}) {
            engine.addBox({wx+frame*windowW/2,gh+1.69f,face-0.04f},
                          {0.09f,1.19f,0.12f},"blue_wood",false);
            engine.addBox({wx,gh+1.69f+frame*0.57f,face-0.04f},
                          {windowW+0.08f,0.09f,0.12f},"blue_wood",false);
        }
        engine.addBox({wx,gh+1.69f,face-0.07f},
                      {0.07f,1.08f,0.13f},"blue_wood",false);
        engine.addBox({wx,gh+1.09f,face-0.08f},
                      {windowW+0.24f,0.10f,0.33f},"concrete",false);
        if ((variant+side)%5==0)
            for (int board=0;board<3;board++)
                engine.addBox({wx,gh+1.31f+board*0.36f,face-0.13f},
                              {windowW+0.12f,0.20f,0.09f},"wood",false);
    }
    engine.addBox({cx,gh+2.05f+(h-2.05f)/2,cz-d/2},
                  {doorW,h-2.05f,0.4f},skin);
    // Rear elevation has two unequal openings, rather than a featureless slab.
    float backX[2]={cx-w*0.27f,cx+w*0.21f};
    float backW[2]={1.02f,1.30f};
    float cursor=cx-w/2;
    for (int i=0;i<2;i++) {
        float left=backX[i]-backW[i]/2;
        wallX((cursor+left)/2,cz+d/2,left-cursor,h,skin);
        cursor=backX[i]+backW[i]/2;
        engine.addBox({backX[i],gh+0.57f,cz+d/2},{backW[i],1.14f,0.4f},skin);
        engine.addBox({backX[i],gh+2.27f+(h-2.27f)/2,cz+d/2},
                      {backW[i],h-2.27f,0.4f},skin);
        float face=cz+d/2+0.235f, half=(backW[i]-0.10f)/2;
        engine.addGlassPane({backX[i]-half,gh+1.16f,face},
                            {backX[i]+half,gh+1.16f,face},
                            {backX[i]+half,gh+2.22f,face},
                            {backX[i]-half,gh+2.22f,face});
        for (int side : {-1,1}) {
            engine.addBox({backX[i]+side*backW[i]/2,gh+1.69f,face+0.05f},
                          {0.10f,1.22f,0.14f},"blue_wood",false);
            engine.addBox({backX[i],gh+1.69f+side*0.57f,face+0.05f},
                          {backW[i]+0.08f,0.09f,0.14f},"blue_wood",false);
        }
        engine.addBox({backX[i],gh+1.69f,face+0.08f},
                      {0.07f,1.07f,0.12f},"blue_wood",false);
        engine.addBox({backX[i],gh+1.09f,face+0.08f},
                      {backW[i]+0.23f,0.10f,0.33f},"concrete",false);
        if (i==0) for (int board=0;board<2;board++)
            engine.addBox({backX[i],gh+1.43f+board*0.46f,face+0.16f},
                          {backW[i]+0.16f,0.17f,0.10f},"wood",false);
    }
    wallX((cursor+cx+w/2)/2,cz+d/2,cx+w/2-cursor,h,skin);
    wallZ(cx - w / 2, cz - d * 0.28f, d * 0.44f, h, skin);    // боковины с окнами
    wallZ(cx - w / 2, cz + d * 0.30f, d * 0.40f, h, skin);
    wallZ(cx + w / 2, cz - d * 0.30f, d * 0.40f, h, skin);
    wallZ(cx + w / 2, cz + d * 0.28f, d * 0.44f, h, skin);
    // The buried foundation stays in place after the wall above it breaks.
    engine.addFoundation({cx,gh-0.38f,cz+d/2},{w+0.13f,1.24f,0.49f});
    for (int side : {-1,1}) {
        engine.addFoundation({cx+side*w/2,gh-0.38f,cz},{0.49f,1.24f,d+0.12f});
        engine.addFoundation({cx+side*(doorW/2+(w-doorW)/4),gh-0.38f,cz-d/2},
                      {(w-doorW)/2,1.24f,0.49f});
    }
    engine.addFoundation({cx,gh+0.09f,cz},{w-0.7f,0.18f,d-0.7f});
    // The gaps between side-wall segments are actual window openings.
    for (int side : {-1,1}) {
        float wx=cx+side*w/2, wz=cz+d*0.02f;
        float gap=d*0.16f;
        engine.addBox({wx,gh+0.52f,wz},{0.42f,1.04f,gap},skin);
        engine.addBox({wx,gh+h-0.29f,wz},{0.42f,0.58f,gap},skin);
        engine.addBox({wx+side*0.24f,gh+1.03f,wz},{0.18f,0.12f,gap+0.22f},"concrete",false);
        engine.addBox({wx+side*0.24f,gh+h-0.63f,wz},{0.14f,0.12f,gap+0.18f},"blue_wood",false);
    }
    // Grey weathered sheets. Each slope is a single plane; narrow raised seams
    // mark sheet joints, while timber supports sit beneath the covering.
    float e = 0.48f, ridge = gh + h + 2.35f, edge = gh + h - 0.04f;
    float roofHalf=w/2+e, roofDepth=d+2*e;
    for (int side = -1; side <= 1; side += 2) {
        engine.setRoofSide(side);
        int sheets=6;
        for (int panel=0;panel<sheets;panel++) {
            if (variant%4==1 && side==1 && panel==3) continue;
            float za=cz-d/2-e+roofDepth*panel/sheets;
            float zb=cz-d/2-e+roofDepth*(panel+1)/sheets;
            engine.addQuad({cx+side*roofHalf,edge,za},{cx,ridge,za},
                           {cx,ridge,zb},{cx+side*roofHalf,edge,zb},"roof_sheet");
            if (panel>0 && !(variant%4==1 && side==1 && panel==4)) {
                engine.addQuad({cx+side*roofHalf,edge+0.027f,za-0.025f},
                               {cx,ridge+0.027f,za-0.025f},
                               {cx,ridge+0.027f,za+0.025f},
                               {cx+side*roofHalf,edge+0.027f,za+0.025f},"roof_sheet");
            }
        }
        for (int r=0;r<=5;r++) {
            float zz=cz-d/2-e+roofDepth*r/5;
            engine.addQuad({cx+side*roofHalf,edge-0.12f,zz-0.06f},
                           {cx,ridge-0.12f,zz-0.06f},
                           {cx,ridge-0.12f,zz+0.06f},
                           {cx+side*roofHalf,edge-0.12f,zz+0.06f},"wood");
        }
    }
    engine.setRoofSide(0);
    // Gable boarding, dark door and recessed windows give the walls depth.
    for (int end = -1; end <= 1; end += 2) {
        float z = cz + end * (d/2 + 0.015f);
        engine.addTriangle({cx-w/2,gh+h,z}, {cx,ridge-0.1f,z},
                           {cx+w/2,gh+h,z}, "wood");
        float faceZ=z+end*0.095f;
        engine.addBox({cx,gh+h+0.72f,faceZ},{0.82f,0.58f,0.035f},"dark",false);
        for (int side : {-1,1})
            engine.addBox({cx+side*0.43f,gh+h+0.72f,faceZ+end*0.045f},
                          {0.085f,0.72f,0.09f},"wood",false);
        for (int side : {-1,1})
            engine.addBox({cx,gh+h+0.72f+side*0.34f,faceZ+end*0.045f},
                          {0.96f,0.075f,0.09f},"wood",false);
        for (int slat=0;slat<3;slat++)
            engine.addBox({cx,gh+h+0.54f+slat*0.17f,faceZ+end*0.078f},
                          {0.78f,0.045f,0.055f},"wood",false);
        // Timber bargeboards follow the pitch rather than leaving a bare
        // texture boundary around the triangular gable.
        for (int side : {-1,1}) {
            for (int seg=0;seg<10;seg++) {
                float a=seg/10.0f, b=(seg+1)/10.0f;
                float x0=cx+side*(w/2+e)*(1-a), x1=cx+side*(w/2+e)*(1-b);
                float y0=edge+(ridge-edge)*a, y1=edge+(ridge-edge)*b;
                engine.addQuad({x0,y0+0.075f,z+end*0.055f},
                               {x1,y1+0.075f,z+end*0.055f},
                               {x1,y1-0.095f,z+end*0.055f},
                               {x0,y0-0.095f,z+end*0.055f},"wood");
            }
        }
    }
    engine.addBox({cx,ridge+0.02f,cz},{0.18f,0.10f,d+1.25f},"roof_sheet",false);
    for (int side : {-1,1}) {
        engine.addBox({cx+side*(w/2+e),edge-0.04f,cz},
                      {0.14f,0.14f,d+1.15f},"wood",false);
    }
    if (variant % 4 != 1) {
        float chx=cx-w*0.25f, chz=cz+d*0.18f;
        engine.addBox({chx,gh+h+2.10f,chz},{0.7f,1.65f,0.68f},"brick",false);
        engine.addBox({chx,gh+h+2.98f,chz},{0.9f,0.12f,0.88f},"concrete",false);
    }
    // Shutters, a small entrance canopy and gutters add useful silhouette
    // detail at the distances where the player meets these houses.
    float front=cz-d/2-0.30f;
    for (int side : {-1,1}) {
        float wx=cx+side*(doorW/2+frontWing/2);
        float shutterX=wx+side*(windowW/2+0.27f);
        engine.addBox({shutterX,gh+1.69f,front-0.025f},
                      {0.40f,1.08f,0.075f},"blue_wood",false);
        for (int slat=0;slat<6;slat++)
            engine.addBox({shutterX,gh+1.25f+slat*0.175f,front-0.078f},
                          {0.42f,0.065f,0.07f},"blue_wood",false);
        float gutterX=cx+side*(w/2+e-0.07f);
        engine.addBox({gutterX,edge-0.19f,cz},
                      {0.14f,0.14f,d+2*e},"rust",false);
        engine.addBox({gutterX,gh+h*0.48f,cz+d/2+0.07f},
                      {0.10f,h-0.36f,0.10f},"rust",false);
    }
    float canopyZ=front-1.42f;
    engine.addQuad({cx-1.48f,gh+2.55f,front+0.04f},
                   {cx+1.48f,gh+2.55f,front+0.04f},
                   {cx+1.48f,gh+2.23f,canopyZ},
                   {cx-1.48f,gh+2.23f,canopyZ},"roof_sheet");
    engine.addBox({cx,gh+2.19f,canopyZ},{3.02f,0.14f,0.14f},"blue_wood",false);
    for (int side : {-1,1}) {
        engine.addBox({cx+side*1.32f,gh+1.22f,canopyZ},
                      {0.13f,2.04f,0.13f},"blue_wood",false);
        engine.addBox({cx+side*1.32f,gh+0.24f,canopyZ},
                      {0.23f,0.28f,0.23f},"concrete",false);
    }
    engine.addBox({cx,gh-0.10f,cz-d/2-0.98f},{2.9f,0.68f,1.64f},"concrete",false);
    engine.addBox({cx,gh-0.21f,cz-d/2-2.02f},{2.25f,0.45f,0.55f},"concrete",false);
    engine.addBox({cx-1.35f,gh+0.86f,cz-d/2-1.04f},
                  {0.08f,0.09f,1.20f},"blue_wood",false);
    for (int p=0;p<3;p++)
        engine.addBox({cx-1.35f,gh+0.54f,cz-d/2-0.58f-p*0.43f},
                      {0.07f,0.67f,0.07f},"blue_wood",false);
    if (variant!=6)
        engine.addBox({cx,gh+1.02f,cz-d/2-0.24f}, {1.25f,2.04f,0.07f}, "dark", false);
    engine.addBox({cx,gh+2.11f,cz-d/2-0.29f}, {1.6f,0.09f,0.13f}, "blue_wood", false);
    for (int jamb : {-1,1})
        engine.addBox({cx+jamb*0.77f,gh+1.07f,cz-d/2-0.30f},
                      {0.11f,2.13f,0.13f},"blue_wood",false);
    if (variant%3==0 && variant!=6) {
        // A few entrances have warped wooden doors left ajar.
        engine.addQuad({cx-0.6f,gh+0.12f,cz-d/2-0.32f},
                       {cx+0.36f,gh+0.12f,cz-d/2-0.88f},
                       {cx+0.36f,gh+1.9f,cz-d/2-0.88f},
                       {cx-0.6f,gh+1.9f,cz-d/2-0.32f},"blue_wood");
    }
    for (int side = -1; side <= 1; side += 2) {
        float x = cx + side * (w/2+0.22f);
        float z = cz + d*0.02f, gap=d*0.16f;
        float wh=std::max(0.55f,h-1.62f), wy=gh+1.04f+wh/2;
        float paneHalf=(gap-0.13f)*0.5f;
        engine.addGlassPane({x,wy-wh/2,z-paneHalf},
                            {x,wy-wh/2,z+paneHalf},
                            {x,wy+wh/2,z+paneHalf},
                            {x,wy+wh/2,z-paneHalf});
        for (int edge : {-1,1}) {
            engine.addBox({x+side*0.055f,wy+edge*(wh/2+0.035f),z},
                          {0.10f,0.07f,gap+0.09f},"blue_wood",false);
            engine.addBox({x+side*0.055f,wy,z+edge*(gap/2+0.025f)},
                          {0.10f,wh+0.12f,0.07f},"blue_wood",false);
        }
        engine.addBox({x+side*0.07f,wy,z},{0.12f,wh+0.08f,0.055f},"blue_wood",false);
        if ((variant+side)%3==0)
            engine.addQuad({x+side*0.11f,wy-wh/2,z-gap/2},
                           {x+side*0.11f,wy+wh/2,z+gap/2},
                           {x+side*0.11f,wy+wh/2+0.08f,z+gap/2},
                           {x+side*0.11f,wy-wh/2+0.08f,z-gap/2},"wood");
    }
    engine.endHouse();
    engine.addGroundShadow(cx+0.7f,cz+0.8f,w*0.68f,d*0.7f);
}

} // namespace ze
