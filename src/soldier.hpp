#pragma once

namespace ze {

// 0 = upright, 1 = kneeling, 2 = prone. The rig and collision volumes share
// the same hip pivot throughout the transition.
struct SoldierPose {
    float stance=0;
    float lift=0, sway=0, leanForward=0, leanSide=0;
    float crouch() const { return std::min(stance,1.f); }
    float prone() const { return std::max(0.f,stance-1.f); }
    float hip() const { return .96f-.44f*crouch()-.25f*prone()+lift; }
    float lean() const { return (7.f*crouch()+83.f*prone())*Tank::pi/180.f+leanForward; }
    Vec3 point(float height,float depth=0) const {
        float c=std::cos(lean()),s=std::sin(lean()),h=height-.96f;
        return {sway,hip()+h*c+depth*s,depth*c-h*s};
    }
};

struct Grenade {
    Vec3 pos, velocity;
    float fuse=2.6f;
};

struct EnemyRocket {
    Vec3 pos, velocity;
    float time=0;
    bool fromPlayer=false;
};

struct Soldier {
    enum class Role { Assault, Grenadier, General };
    Role role=Role::Assault;
    bool dropped=false, aboard=false;
    float boarding=0;
    Vec3 boardingStart;
    struct Foot {
        Vec3 sole, start, end;
        float pitch=0, roll=0, phase=1, duration=0;
    };
    Vec3 feet, patrol[2], lastSeen;
    Vec3 velocity, desiredVelocity;
    float verticalSpeed=0, yawSpeed=0, stanceSpeed=0, landing=0;
    bool grounded=true, planted=false;
    std::array<Foot,2> boots;
    float stepDelay=0;
    int waypoint=1, health=100, burst=0;
    float yaw=0, pitch=0, gait=0, stride=0, recoil=0, hurt=0, fall=0;
    float sightTimer=0, alert=0, fireTimer=0, routeTimer=0;
    bool seesPlayer=false;
    std::vector<Vec3> route;
    size_t next=0;
    unsigned seed=0;
    SoldierPose pose;
    Vec3 destination, throwTarget, peek, routeGoal;
    float maneuver=0, pressure=0, watch=0, throwTime=0;
    float decision=0, grenadeDelay=0, aimTime=0;
    float reportDelay=0, searchTimer=0, searchYaw=0, blockedTime=0;
    enum class Action { None, Sidestep, Cover, Peek, Flank, Escape };
    Action action=Action::None;
    bool hasGrenade=true;
    void startAction(Action nextAction,Vec3 goal,float duration) {
        action=nextAction;
        destination=goal;
        maneuver=duration;
        routeTimer=0;
    }
    void stopAction() {
        action=Action::None;
        maneuver=0;
        routeTimer=0;
    }
    int direction=1;

    float random() { return skinRand(seed)/16777216.f; }
    void face(Vec3 direction,float dt) {
        float angle=std::atan2(direction.x,-direction.z);
        float turn=std::remainder(angle-yaw,2*Tank::pi);
        float speed=pose.prone()>.5f ? 3.6f : 7.5f;
        float desired=std::clamp(turn*12.f,-speed,speed);
        yawSpeed+=std::clamp(desired-yawSpeed,-dt*36.f,dt*36.f);
        if (std::abs(yawSpeed*dt)>=std::abs(turn)) {
            yaw+=turn;
            yawSpeed=0;
        } else yaw+=yawSpeed*dt;
    }
    Vec3 forward() const { return {std::sin(yaw),0,-std::cos(yaw)}; }
    Vec3 right() const { return {std::cos(yaw),0,std::sin(yaw)}; }
    Vec3 localPoint(Vec3 pos) const {
        Vec3 delta=pos-feet;
        return {dot(delta,right()),delta.y,-dot(delta,forward())};
    }
    Vec3 worldPoint(Vec3 local) const {
        return feet+right()*local.x+Vec3{0,local.y,0}-forward()*local.z;
    }
    Vec3 chest() const { return worldPoint(pose.point(1.34f)); }
    Box bounds() const {
        float height=pose.point(1.58f).y+.27f;
        return {feet+Vec3{0,height*.5f,0},{.58f,height,.58f}};
    }
    void damage(int amount) {
        if (health<=0) return;
        health=std::max(0,health-amount);
        hurt=1;
        if (!health) {
            burst=0;
            seesPlayer=false;
            throwTime=0;
        }
    }

    // Head, torso and legs are separate targets. Return the nearest entry point.
    float intersect(Vec3 origin,Vec3 direction,float limit,bool& head) const {
        if (!health || aboard) return limit;
        float nearest=limit;
        for (int i=0;i<6;i++) {
            float height=i==0 ? 1.69f : 1.36f-(i-1)*.29f;
            float radius=i==0 ? .18f : (i<=2 ? .29f : .23f);
            Vec3 local=pose.point(height);
            if (i==0) local=pose.point(1.55f)+Vec3{0,.14f,0};
            if (i>=3) {
                float bend=pose.crouch(), prone=pose.prone();
                local.y=std::max(.14f,height-.24f*bend-.24f*prone);
                local.z=(i==3 ? -.25f : .07f)*bend+(.36f*(i-2))*prone;
                local.y=local.y*(1-prone)+.18f*prone;
            }
            Vec3 offset=worldPoint(local)-origin;
            float along=dot(offset,direction);
            Vec3 lateral=offset-direction*along;
            float gap=radius*radius-dot(lateral,lateral);
            if (gap<0) continue;
            float hit=along-std::sqrt(gap);
            if (hit>0 && hit<nearest) {
                nearest=hit;
                head=i==0;
            }
        }
        return nearest;
    }
};

struct Tracer {
    Vec3 start, end;
    float lifetime=.085f;
};

} // namespace ze
