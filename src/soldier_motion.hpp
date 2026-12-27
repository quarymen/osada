#pragma once

namespace ze {

// The tactical controller requests a velocity. Resolve it once per frame,
// including frames spent aiming, waiting behind cover or throwing a grenade.
inline void Engine::integrateSoldier(Soldier& soldier,float dt) {
    if (dt<=0) return;
    if (!soldier.health) {
        soldier.velocity={};
        soldier.feet.y=walkingHeight(soldier.feet.x,soldier.feet.z)+.035f;
        return;
    }
    Vec3 previous=soldier.feet;
    Vec3 oldVelocity=soldier.velocity;
    Vec3 change=soldier.desiredVelocity-oldVelocity;
    float difference=std::sqrt(dot(change,change));
    float acceleration=dot(change,oldVelocity)<0 ? 9.f : 6.5f;
    if (!soldier.grounded) acceleration=1.6f;
    if (difference>0) soldier.velocity=oldVelocity+change*std::min(1.f,acceleration*dt/difference);

    auto clear=[&](Vec3 point) {
        if (!soldierCanStand(point.x,point.z) || (tank_.present && tank_.distance(point)<.33f)) return false;
        if (!launcher_.operating && !tank_.driving &&
            std::abs(player_.pos.y-point.y)<1.8f &&
            std::hypot(point.x-player_.pos.x,point.z-player_.pos.z)<.75f) return false;
        for (const auto& other : soldiers_) {
            if (&other==&soldier || !other.health || other.aboard) continue;
            if (std::hypot(point.x-other.feet.x,point.z-other.feet.z)<.68f) return false;
        }
        return true;
    };
    Vec3 delta=soldier.velocity*dt;
    Vec3 next=previous+delta;
    if (!clear(next)) {
        // Retain tangential motion along an obstacle. A blocked axis loses
        // its momentum, even if the next steering request still points at it.
        Vec3 x=previous+Vec3{delta.x,0,0}, z=previous+Vec3{0,0,delta.z};
        if (std::abs(delta.x)>0 && clear(x)) next=x;
        else if (std::abs(delta.z)>0 && clear(z)) next=z;
        else next=previous;
        soldier.blockedTime+=dt;
        if (soldier.blockedTime>.4f) {
            soldier.routeTimer=0;
            soldier.route.clear();
            soldier.blockedTime=0;
            soldier.direction*=-1;
        }
    } else soldier.blockedTime=0;
    float floor=walkingHeight(next.x,next.z)+.035f;
    float distance=std::hypot(next.x-previous.x,next.z-previous.z);
    // Step over shallow bumps. A steep lip needs a jump before the feet cross it.
    float rise=floor-walkingHeight(previous.x,previous.z)-.035f;
    if (soldier.grounded && distance>0 && rise>std::max(.19f,distance*.95f+.025f)) {
        if (soldier.pose.stance<.65f && floor-previous.y<.24f) {
            soldier.grounded=false;
            soldier.verticalSpeed=5.1f;
        } else {
            next=previous;
            floor=walkingHeight(previous.x,previous.z)+.035f;
        }
    }
    soldier.velocity=(next-previous)*(1.f/dt);
    soldier.feet=next;
    soldier.landing=std::max(0.f,soldier.landing-dt*3.5f);
    if (soldier.grounded && std::abs(floor-previous.y)<std::max(.19f,.055f+distance*.8f)) {
        soldier.feet.y=floor;
        soldier.verticalSpeed=0;
    } else {
        soldier.verticalSpeed-=dt*12.f;
        soldier.feet.y=previous.y+soldier.verticalSpeed*dt;
        soldier.grounded=soldier.feet.y<=floor;
        if (soldier.grounded) {
            soldier.landing=std::clamp(-soldier.verticalSpeed*.19f,0.f,1.f);
            soldier.feet.y=floor;
            soldier.verticalSpeed=0;
        }
    }
    float speed=std::sqrt(dot(soldier.velocity,soldier.velocity));
    soldier.stride+= (std::min(1.f,speed/1.6f)-soldier.stride)*std::min(1.f,dt*10.f);
    soldier.gait+=speed*dt*(3.7f+soldier.pose.prone()*3.8f);
    Vec3 accelerationVector=(soldier.velocity-oldVelocity)*(1.f/dt);
    float forward=dot(soldier.velocity,soldier.forward());
    float lean=std::clamp(forward*.033f+dot(accelerationVector,soldier.forward())*.009f,-.12f,.18f);
    float side=std::clamp(dot(accelerationVector,soldier.right())*.014f,-.12f,.12f);
    soldier.pose.leanForward+=(lean-soldier.pose.leanForward)*std::min(1.f,dt*9.f);
    soldier.pose.leanSide+=(side-soldier.pose.leanSide)*std::min(1.f,dt*9.f);
    updateFootwork(soldier,dt);
}

inline void Engine::updateFootwork(Soldier& soldier,float dt) {
    float speed=std::sqrt(dot(soldier.velocity,soldier.velocity));
    float crouch=soldier.pose.crouch(), prone=soldier.pose.prone();
    auto floor=[&](Vec3 pos) {
        pos.y=walkingHeight(pos.x,pos.z)+.035f;
        return pos;
    };
    auto neutral=[&](int i) {
        float side=i ? 1.f : -1.f;
        float offset=side*(.06f+.20f*crouch)*(1-soldier.stride*.85f);
        return soldier.worldPoint({side*.125f,0,offset});
    };
    if (!soldier.planted || !soldier.grounded || prone>.7f) {
        soldier.stepDelay=0;
        soldier.planted=true;
        for (int i=0;i<2;i++) {
            soldier.boots[i].sole=floor(neutral(i));
            soldier.boots[i].phase=1;
        }
    }
    if (!soldier.grounded || prone>.7f) {
        soldier.pose.sway=0;
        soldier.pose.lift=0;
        return;
    }
    // A run has a short flight phase in which both feet are off the ground.
    // The delay between steps is independent of the duration of a swing.
    soldier.stepDelay-=dt;
    if (soldier.stepDelay<=0) {
        int lifting=-1;
        float best=.085f;
        for (int i=0;i<2;i++) {
            if (soldier.boots[i].phase<1) continue;
            Vec3 offset=neutral(i)-soldier.boots[i].sole;
            float error=std::hypot(offset.x,offset.z);
            if (error>best) {
                best=error;
                lifting=i;
            }
        }
        if (lifting>=0) {
            auto& boot=soldier.boots[lifting];
            float interval=std::clamp(.36f-speed*.044f,.18f,.31f);
            boot.duration=std::clamp(.4f-speed*.036f,.235f,.35f);
            soldier.stepDelay=interval+std::max(-dt,soldier.stepDelay);
            boot.phase=0;
            boot.start=boot.sole;
            float lead=std::min(.39f,speed*interval);
            boot.end=floor(neutral(lifting)+normalize(soldier.velocity)*(lead+speed*boot.duration));
            if (!soldierCanStand(boot.end.x,boot.end.z)) boot.end=floor(neutral(lifting));
        }
    }
    float sway=0,lift=0;
    for (int i=0;i<2;i++) {
        auto& boot=soldier.boots[i];
        if (boot.phase<1) {
            boot.phase=std::min(1.f,boot.phase+dt/boot.duration);
            float phase=boot.phase;
            float blend=phase*phase*(3-2*phase);
            Vec3 expected=neutral(i)+soldier.velocity*(boot.duration*(1-phase));
            Vec3 correction=expected+normalize(soldier.velocity)*std::min(.39f,speed*.18f)-boot.end;
            correction.y=0;
            Vec3 adjusted=boot.end+correction*std::min(1.f,dt*7.f);
            if (soldierCanStand(adjusted.x,adjusted.z)) boot.end=adjusted;
            boot.end=floor(boot.end);
            boot.sole=boot.start+(boot.end-boot.start)*blend;
            float raise=std::sin(phase*Tank::pi);
            boot.sole.y=std::max(boot.sole.y,floor(boot.sole).y)+raise*(.065f+.024f*speed);
            sway+=(i ? -1.f : 1.f)*.036f*raise;
            lift=std::max(lift,.034f*raise);
        }
        Vec3 f=soldier.forward()*.12f,r=soldier.right()*.12f;
        boot.pitch=std::clamp((floor(boot.sole+f).y-floor(boot.sole-f).y)/.24f,-.5f,.5f);
        boot.roll=std::clamp((floor(boot.sole+r).y-floor(boot.sole-r).y)/.24f,-.5f,.5f);
    }
    soldier.pose.sway+=(sway-soldier.pose.sway)*std::min(1.f,dt*15.f);
    soldier.pose.lift=lift-.055f*soldier.stride-.08f*soldier.landing+.095f*crouch*soldier.stride;
    // Let the pelvis follow the lower contact on slopes and during toe-off.
    // This keeps the distance from the hip to the ankle within reach.
    for (int i=0;i<2;i++) {
        Vec3 local=soldier.localPoint(soldier.boots[i].sole);
        float side=i ? .11f : -.11f;
        float x=local.x-soldier.pose.sway-side;
        float reach=std::sqrt(std::max(.25f,.89f*.89f-x*x-local.z*local.z));
        float excess=soldier.pose.hip()-.10f-local.y-reach;
        if (excess>0) soldier.pose.lift-=std::min(.12f,excess)*(1-prone);
    }
}

} // namespace ze
