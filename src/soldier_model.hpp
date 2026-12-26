#pragma once

namespace ze {

// A shared rig for all patrols. Feet are at the origin and the rifle faces -Z.
struct SoldierModel {
    Mesh jacket, vest, webbing, pouches, pack, helmet, rim, mask, lens, radio;
    Mesh sleeves, gloves, rifle, furniture, insignia;
    Mesh rightSleeve, rightGlove, throwingSleeve, throwingGlove, grenade;
    Mesh officerCap, officerTrim, officerMedals, badge, launcherTube, launcherGrip, warhead;
    struct Leg { Mesh thigh, pocket, shin, pad, boot; };
    std::array<Leg,2> legs;

    void build() {
        officerCap.mode=officerTrim.mode=officerMedals.mode=badge.mode=GL_TRIANGLES;
        garment(officerCap,{},{{1.65f,.14f,.155f,0},{1.72f,.151f,.162f,0},
            {1.8f,.185f,.192f,-.025f},{1.84f,.177f,.18f,-.024f}});
        characterEllipsoid(officerCap,{0,1.836f,-.023f},{.177f,.025f,.18f});
        characterEllipsoid(officerCap,{0,1.663f,-.151f},{.153f,.02f,.104f});
        garment(officerTrim,{},{{1.684f,.151f,.165f,0},{1.697f,.151f,.165f,0}});
        characterEllipsoid(badge,{0,1.737f,-.195f},{.033f,.037f,.018f});
        garment(badge,{},{{1.682f,.151f,.166f,0},{1.696f,.151f,.166f,0}});
        for (int side : {-1,1}) {
            characterBox(officerTrim,{side*.162f,1.476f,0},{.099f,.024f,.145f});
            for (int i=0;i<3;i++)
                characterEllipsoid(officerMedals,{side*.16f,1.492f,.045f-i*.045f},{.016f,.007f,.016f});
        }
        for (int i=0;i<4;i++) {
            float x=-.13f+i*.031f;
            characterBox(officerMedals,{x,1.354f,-.203f},{.024f,.043f,.013f});
            characterEllipsoid(officerTrim,{x,1.31f,-.209f},{.016f,.018f,.006f});
        }
        for (int i=0;i<4;i++) characterBox(officerTrim,{.017f,1.1f+i*.09f,-.186f},{.021f,.02f,.012f});
        TankModel::cylinder(launcherTube,{.13f,1.39f,.48f},{.13f,1.39f,-.85f},.046f);
        TankModel::cylinder(launcherGrip,{.13f,1.39f,.33f},{.13f,1.39f,-.16f},.053f);
        TankModel::cylinder(launcherTube,{.13f,1.39f,.43f},{.13f,1.39f,.54f},.074f);
        TankModel::cylinder(launcherTube,{.13f,1.39f,-.69f},{.13f,1.39f,-.81f},.054f);
        for (float z : {-.26f,-.59f}) TankModel::box(launcherGrip,{.13f,1.30f,z},{.04f,.16f,.055f});
        TankModel::box(launcherTube,{.07f,1.425f,-.39f},{.058f,.082f,.16f});
        TankModel::cylinder(warhead,{.13f,1.39f,-.85f},{.13f,1.39f,-1.03f},.072f);
        TankModel::cylinder(warhead,{.13f,1.39f,-1.03f},{.13f,1.39f,-1.12f},.052f);
        TankModel::cylinder(warhead,{.13f,1.39f,-1.12f},{.13f,1.39f,-1.18f},.024f);
        for (Mesh* mesh : {&jacket,&vest,&webbing,&pouches,&pack,&helmet,&rim,&mask,
                           &lens,&radio,&sleeves,&gloves,&rifle,&furniture,&insignia})
            mesh->mode=GL_TRIANGLES;
        rightSleeve.mode=rightGlove.mode=throwingSleeve.mode=throwingGlove.mode=GL_TRIANGLES;
        characterEllipsoid(throwingSleeve,{0,0,0},{.09f,.09f,.09f});
        characterLimb(throwingSleeve,{0,0,0},{.075f,-.2f,.11f},.08f,.067f,14);
        sleeve(throwingSleeve,{.075f,-.2f,.11f},{.08f,-.4f,-.09f},.07f);
        characterEllipsoid(throwingGlove,{.08f,-.42f,-.1f},{.065f,.067f,.058f});
        TankModel::cylinder(grenade,{0,-.055f,0},{0,.045f,0},.038f,12);
        TankModel::box(grenade,{0,.056f,0},{.04f,.035f,.04f});
        TankModel::box(grenade,{.03f,.025f,0},{.014f,.087f,.026f});
        garment(jacket,{},{{.86f,.20f,.14f,0},{.91f,.22f,.15f,0},{1.03f,.18f,.128f,0},
            {1.09f,.19f,.15f,0},{1.36f,.225f,.16f,0},{1.46f,.23f,.135f,0},
            {1.51f,.16f,.12f,0},{1.57f,.093f,.09f,0}});
        garment(vest,{},{{.97f,.206f,.149f,0},{1.03f,.212f,.159f,0},
            {1.13f,.21f,.171f,0},{1.38f,.235f,.184f,0},{1.47f,.211f,.155f,0}});
        garment(webbing,{},{{.96f,.218f,.166f,0},{1.035f,.221f,.169f,0}});
        characterBox(webbing,{0,.997f,-.169f},{.088f,.047f,.013f});
        characterBox(vest,{-.055f,1.31f,-.173f},{.29f,.19f,.052f});
        for (int i=0;i<3;i++) {
            float x=-.145f+.087f*i;
            characterBox(pouches,{x,1.153f,-.187f},{.078f,.165f,.080f});
            characterBox(webbing,{x,1.205f,-.231f},{.079f,.045f,.009f});
            characterBox(webbing,{x,1.146f,-.232f},{.02f,.075f,.008f});
            characterBox(rim,{x,1.165f,-.238f},{.026f,.022f,.008f});
        }
        for (int side : {-1,1}) {
            float x=.141f*side;
            characterBox(webbing,{x,1.368f,-.167f},{.055f,.19f,.058f});
            characterBox(webbing,{x,1.47f,0},{.055f,.045f,.31f});
            characterBox(pouches,{.219f*side,1.087f,.011f},{.062f,.16f,.145f});
            characterBox(webbing,{.251f*side,1.13f,.011f},{.013f,.04f,.146f});
            characterBox(webbing,{x,1.302f,.164f},{.055f,.31f,.042f});
        }
        characterBox(pack,{0,1.245f,.241f},{.315f,.391f,.16f});
        characterBox(pack,{0,1.2f,.34f},{.261f,.172f,.058f});
        characterBox(webbing,{0,1.295f,.338f},{.302f,.035f,.053f});
        for (float x : {-.093f,.093f}) {
            characterBox(webbing,{x,1.253f,.351f},{.031f,.31f,.051f});
            characterBox(rim,{x,1.3f,.38f},{.037f,.031f,.012f});
        }
        characterBox(radio,{-.186f,1.325f,.188f},{.065f,.15f,.065f});
        characterLimb(radio,{-.19f,1.38f,.19f},{-.21f,1.76f,.204f},.009f,.004f);

        // Helmet shell, raised edge, ear protection and goggles.
        garment(helmet,{},{{1.662f,.13f,.151f,.018f},{1.68f,.139f,.155f,.014f},
            {1.74f,.134f,.151f,.016f},{1.792f,.114f,.129f,.015f},
            {1.832f,.074f,.085f,.016f},{1.85f,.016f,.019f,.017f}});
        characterEllipsoid(helmet,{0,1.836f,.017f},{.059f,.018f,.068f},5,14);
        garment(rim,{},{{1.663f,.138f,.165f,.014f},{1.68f,.143f,.171f,.012f}});
        characterEllipsoid(mask,{.012f,1.637f,.004f},{.114f,.15f,.135f},10,16);
        characterEllipsoid(mask,{.011f,1.535f,.009f},{.135f,.069f,.137f},8,16);
        characterEllipsoid(mask,{.012f,1.591f,-.106f},{.091f,.081f,.066f});
        characterEllipsoid(rim,{.012f,1.655f,-.104f},{.118f,.057f,.069f});
        characterEllipsoid(lens,{.012f,1.653f,-.114f},{.107f,.044f,.069f});
        characterEllipsoid(rim,{.012f,1.575f,-.153f},{.052f,.047f,.034f});
        for (int i=0;i<3;i++)
            characterBox(radio,{.012f,1.56f+.012f*i,-.181f},{.052f,.004f,.012f});
        for (int side : {-1,1}) {
            characterEllipsoid(rim,{side*.122f,1.62f,.022f},{.027f,.073f,.056f});
            characterLimb(rim,{side*.13f,1.626f,.012f},{side*.074f,1.543f,-.066f},.012f,.01f);
        }
        characterLimb(radio,{-.126f,1.607f,-.018f},{-.077f,1.578f,-.138f},.009f,.006f);
        characterEllipsoid(radio,{-.073f,1.577f,-.143f},{.019f,.012f,.017f});

        for (int side : {-1,1}) {
            Vec3 shoulder{side*.207f,1.413f,-.011f};
            Vec3 elbow=side<0 ? Vec3{-.116f,1.155f,-.344f} : Vec3{.31f,1.201f,-.158f};
            Vec3 wrist=side<0 ? Vec3{.085f,1.319f,-.616f} : Vec3{.173f,1.264f,-.266f};
            Mesh& arm=side<0 ? sleeves : rightSleeve;
            Mesh& hand=side<0 ? gloves : rightGlove;
            characterEllipsoid(arm,shoulder,{.089f,.095f,.094f});
            characterLimb(arm,shoulder,elbow,.086f,.067f,14);
            characterEllipsoid(arm,elbow,{.068f,.068f,.07f});
            sleeve(arm,elbow,wrist,.073f);
            characterEllipsoid(hand,wrist,{.038f,.04f,.043f});
            grip(hand,side<0 ? Vec3{.13f,1.34f,-.633f} : Vec3{.13f,1.271f,-.288f},side<0);
            Vec3 band=shoulder+(elbow-shoulder)*.38f;
            characterLimb(insignia,band,band+(elbow-shoulder)*.18f,.084f,.082f,16);

            auto& leg=legs[side>0];
            leg.thigh.mode=leg.pocket.mode=leg.shin.mode=leg.pad.mode=leg.boot.mode=GL_TRIANGLES;
            Vec3 hip{side*.11f,0,0};
            garment(leg.shin,hip,{{-.81f,.066f,.07f,.005f},{-.74f,.088f,.094f,.01f},
                {-.68f,.083f,.090f,.01f},{-.6f,.095f,.106f,.01f},{-.52f,.085f,.095f,-.008f},
                {-.46f,.096f,.104f,-.03f},{-.42f,.082f,.095f,-.04f}});
            garment(leg.thigh,hip,{{-.45f,.095f,.102f,-.03f},{-.39f,.09f,.106f,-.035f},
                {-.31f,.096f,.115f,-.02f},{-.19f,.105f,.126f,0},{-.05f,.105f,.134f,0},
                {.02f,.095f,.12f,0}});
            characterBox(leg.thigh,{side*.206f,-.235f,0},{.057f,.144f,.137f});
            characterBox(leg.pocket,{side*.207f,-.18f,0},{.063f,.045f,.149f});
            characterEllipsoid(leg.shin,{hip.x,-.435f,-.025f},{.095f,.099f,.102f});
            characterEllipsoid(leg.pad,{hip.x,-.43f,-.126f},{.071f,.086f,.035f});
            for (float y : {-.39f,-.48f}) characterBox(leg.pad,{hip.x,y,-.036f},{.185f,.028f,.188f});
            garment(leg.boot,hip,{{-.94f,.066f,.087f,0},{-.88f,.075f,.095f,0},
                {-.79f,.068f,.078f,0},{-.73f,.072f,.08f,0}});
            characterEllipsoid(leg.boot,{hip.x,-.893f,-.079f},{.075f,.064f,.155f});
            characterBox(leg.boot,{hip.x,-.944f,-.076f},{.145f,.032f,.284f});
        }

        characterBox(rifle,{.13f,1.347f,-.346f},{.049f,.077f,.248f});
        characterBox(rifle,{.13f,1.39f,-.35f},{.034f,.015f,.22f});
        characterBox(rifle,{.13f,1.274f,-.276f},{.031f,.088f,.048f});
        for (int i=0;i<5;i++) {
            float z=-.396f-.002f*i*i;
            characterBox(rifle,{.13f,1.292f-i*.035f,z},{.028f,.038f,.069f});
        }
        characterBox(rifle,{.13f,1.132f,-.437f},{.03f,.016f,.07f});
        characterBox(rifle,{.13f,1.286f,-.337f},{.009f,.006f,.078f});
        characterBox(furniture,{.13f,1.338f,-.117f},{.038f,.067f,.207f});
        characterBox(rifle,{.13f,1.333f,-.018f},{.04f,.105f,.022f});
        characterBox(furniture,{.13f,1.349f,-.57f},{.049f,.067f,.199f});
        characterLimb(rifle,{.13f,1.37f,-.461f},{.13f,1.37f,-.95f},.014f,.012f,12);
        characterLimb(rifle,{.13f,1.37f,-.904f},{.13f,1.37f,-.95f},.017f,.017f,12);
        characterLimb(rifle,{.13f,1.345f,-.656f},{.13f,1.345f,-.817f},.011f,.011f,10);
        characterBox(rifle,{.13f,1.393f,-.831f},{.018f,.052f,.018f});
        characterBox(rifle,{.13f,1.401f,-.45f},{.031f,.019f,.021f});
    }

    static Vec3 muzzle(const Soldier& soldier) {
        float angle=soldier.pitch+.04f*soldier.recoil;
        Vec3 pivot=soldier.pose.point(1.37f);
        return pivot+Vec3{.13f,.95f*std::sin(angle),-.95f*std::cos(angle)+.016f*soldier.recoil};
    }

    // The leg meshes are authored in their standing pose. Rotate each segment
    // around its joint, keeping the ankle at the simulated point of contact.
    template<class Draw>
    void drawLeg(int i,const Soldier& soldier,float swing,Draw part) const {
        const auto& boot=soldier.boots[i];
        float side=i ? 1.f : -1.f;
        float prone=soldier.pose.prone();
        float hipX=side*.11f;
        Vec3 hip{hipX,0,0};
        Vec3 ankle=soldier.localPoint(boot.sole)-Vec3{soldier.pose.sway,soldier.pose.hip()-.10f,0};
        float heel=std::sin(boot.phase*Tank::pi);
        if (!soldier.grounded) {
            ankle={hipX,-.68f,side*.16f+.15f};
            heel=1;
        }
        Vec3 leg=ankle-hip;
        float length=std::sqrt(dot(leg,leg));
        Vec3 axis=normalize(leg);
        Vec3 forward{side*.16f,0,-1};
        Vec3 bend=normalize(forward-axis*dot(forward,axis));
        constexpr float segment=.43f;
        float flex=std::sqrt(std::max(0.f,segment*segment-length*length*.25f));
        Vec3 knee=hip+leg*.5f+bend*flex;
        // A crawling soldier alternates a bent leg and a pushing leg.
        float push=side*swing;
        Vec3 crawlKnee{hipX+side*(.14f+.08f*push),-.12f+.025f*push,.37f+.04f*push};
        Vec3 crawlAnkle{hipX+side*.13f,-.155f,.79f+.055f*push};
        knee=knee*(1-prone)+crawlKnee*prone;
        ankle=ankle*(1-prone)+crawlAnkle*prone;
        auto segmentPose=[&](Vec3 start,Vec3 end,float bindY) {
            Vec3 dir=end-start;
            glTranslatef(start.x,start.y,start.z);
            glRotatef(std::atan2(-dir.z,-dir.y)*180/Tank::pi,1,0,0);
            glRotatef(std::atan2(dir.x,std::hypot(dir.y,dir.z))*180/Tank::pi,0,0,1);
            glScalef(1,std::max(1.f,std::sqrt(dot(dir,dir))/.43f),1);
            glTranslatef(-hipX,bindY,0);
        };
        glPushMatrix();
        segmentPose(hip,knee,0);
        part(legs[i].thigh,"avatar_pants");
        part(legs[i].pocket,"avatar_vest");
        glPopMatrix();
        glPushMatrix();
        segmentPose(knee,ankle,.43f);
        part(legs[i].shin,"avatar_pants");
        part(legs[i].pad,"avatar_vest");
        glPopMatrix();
        glPushMatrix();
        glTranslatef(ankle.x,ankle.y,ankle.z);
        glRotatef((boot.pitch*57.29578f-heel*20.f)*(1-prone)-72.f*prone,1,0,0);
        glRotatef(boot.roll*57.29578f*(1-prone),0,0,1);
        glTranslatef(-hipX,.86f,0);
        part(legs[i].boot,"avatar_boot");
        glPopMatrix();
    }

    template<class Draw>
    void draw(int variant,const Soldier& soldier,Draw part) const {
        const auto& pose=soldier.pose;
        float fall=soldier.fall, pitch=soldier.pitch, recoil=soldier.recoil;
        float prone=pose.prone();
        const int uniform=variant%3;
        bool officer=soldier.role==Soldier::Role::General;
        bool grenadier=soldier.role==Soldier::Role::Grenadier;
        float side=variant%2 ? -1.f : 1.f;
        float swing=std::sin(soldier.gait)*soldier.stride*(1-fall);
        float tilt=fall*fall*(3-2*fall);
        float lean=pose.lean()*180/Tank::pi;
        float hip=pose.hip();
        glPushMatrix();
        glTranslatef(pose.sway,hip-(hip-.23f)*tilt,0);
        glRotatef(side*89.f*tilt*(1-prone),0,0,1);
        for (int i=0;i<2;i++) drawLeg(i,soldier,swing,part);
        glRotatef(-pose.leanSide*57.29578f*(1-prone),0,0,1);
        glRotatef(-lean,1,0,0);
        glTranslatef(0,-.96f,0);
        glTranslatef(0,.012f*swing*swing*prone,0);
        glTranslatef(0,1.28f,0);
        glRotatef(side*7.f*soldier.hurt,0,0,1);
        glRotatef(-8.f*soldier.hurt,1,0,0);
        glTranslatef(0,-1.28f,0);
        const char* coat=officer ? "officer" : (uniform==1 ? "armor" : "avatar_jacket");
        part(jacket,coat);
        part(vest,officer ? "officer" : (uniform==2 ? "avatar_pants" : "avatar_vest"));
        if (officer) {
            part(officerTrim,"gold");
            part(officerMedals,"red_trim");
        } else part(pouches,uniform==2 ? "avatar_vest" : "avatar_pants");
        part(webbing,"avatar_glove");
        if (!officer) part(pack,uniform==1 ? "avatar_pants" : "avatar_hood");
        glPushMatrix();
        glTranslatef(0,1.52f,0);
        glRotatef(lean*.88f+pitch*30.f-tilt*24.f,1,0,0);
        glTranslatef(0,-1.52f,0);
        if (officer) {
            part(officerCap,"officer");
            part(badge,"gold");
            part(mask,"avatar_mask");
            part(lens,"avatar_visor");
        } else {
            part(helmet,uniform==1 ? "avatar_pants" : "armor");
            part(rim,"dark");
            part(mask,"avatar_mask");
            part(lens,"avatar_visor");
            if (uniform==2) part(radio,"dark");
        }
        glPopMatrix();

        bool throwing=soldier.throwTime>0;
        if (throwing) {
            glPushMatrix();
            glTranslatef(.207f,1.413f,-.011f);
            float windup=std::clamp((.68f-soldier.throwTime)/.26f,0.f,1.f);
            float release=std::clamp((.42f-soldier.throwTime)/.26f,0.f,1.f);
            float recovery=std::clamp((.16f-soldier.throwTime)/.16f,0.f,1.f);
            glRotatef(-105.f*windup+232.f*release-98.f*recovery,1,0,0);
            glRotatef(32.f,0,0,1);
            part(throwingSleeve,coat);
            part(throwingGlove,"avatar_glove");
            if (soldier.hasGrenade) {
                glTranslatef(.08f,-.42f,-.1f);
                part(grenade,"tank_trim");
            }
            glPopMatrix();
        }
        glTranslatef(.13f,1.37f,.016f*recoil);
        glRotatef(lean+(pitch+.04f*recoil)*57.29578f-24.f*tilt-35.f*throwing,1,0,0);
        glTranslatef(-.13f,-1.37f,0);
        glTranslatef(0,.018f*std::cos(soldier.gait)*prone,.09f*swing*prone);
        part(sleeves,coat);
        if (!throwing) {
            part(rightSleeve,coat);
            part(rightGlove,"avatar_glove");
        }
        part(insignia,"stencil");
        part(gloves,"avatar_glove");
        if (grenadier) {
            part(launcherTube,"gunmetal");
            part(launcherGrip,"wood");
            if (soldier.fireTimer<.9f || soldier.aimTime<.5f) part(warhead,"armor");
        } else {
            part(rifle,"gunmetal");
            part(furniture,uniform==0 ? "wood" : "dark");
        }
        glPopMatrix();
    }
};

} // namespace ze
