#pragma once

namespace ze {

inline int Engine::weaponDamage() const {
    switch (inventory_[active_].kind) {
        case Item::Pistol: return 36;
        case Item::Shotgun: return 19;
        case Item::GrenadeLauncher: return 100;
        case Item::Rifle: return 45;
        case Item::Shovel: return 0;
    }
    return 0;
}

// Ray against the tank's oriented hull and turret. Keep the vehicle out of
// traceScene so the tank camera and its own cannon can start inside the hull.
inline float Engine::vehicleCover(Vec3 origin,Vec3 direction,float limit) const {
    auto intersect=[&](Vec3 pos,Vec3 right,Vec3 forward,float width,float height,float length,float base) {
        Vec3 local=origin-pos;
        float entry=0, exit=limit;
        auto slab=[&](float offset,float along,float half) {
            if (std::abs(along)<1e-6f) return std::abs(offset)<=half;
            float a=(-half-offset)/along,b=(half-offset)/along;
            entry=std::max(entry,std::min(a,b));
            exit=std::min(exit,std::max(a,b));
            return entry<=exit;
        };
        if (slab(dot(local,right),dot(direction,right),width) &&
            slab(local.y-base-height*.5f,direction.y,height*.5f) &&
            slab(dot(local,forward),dot(direction,forward),length)) {
            limit=entry;
        }
    };
    if (tank_.present) {
        intersect(tank_.pos,tank_.right(),tank_.forward(),Tank::width,1.42f,Tank::length,.08f);
        intersect(tank_.pos,tank_.right(),tank_.forward(),1.37f,1.05f,1.45f,1.46f);
    }
    if (launcher_.present)
        intersect(launcher_.pos,launcher_.right(),launcher_.forward(),1.3f,2.7f,3.4f,.12f);
    return limit;
}

inline Soldier* Engine::traceSoldiers(Vec3 origin,Vec3 direction,float& range,bool& head,const Soldier* skip) {
    Soldier* target=nullptr;
    for (auto& soldier : soldiers_) {
        if (&soldier==skip) continue;
        float hit=soldier.intersect(origin,direction,range,head);
        if (hit<range) {
            range=hit;
            target=&soldier;
        }
    }
    return target;
}

inline void Engine::hitSoldier(Soldier& soldier,int damage) {
    const bool wasAlive = soldier.health > 0;
    soldier.damage(damage);
    if (wasAlive && soldier.health <= 0)
        emitEvent({GameEvent::Kill, soldier.feet, damage, (int)soldier.role});
    soldier.pressure=3.2f;
    soldier.decision=0;
    soldier.alert=6;
    soldier.lastSeen=player_.pos;
    soldier.routeTimer=0;
    hitFlash_=.19f;
}

inline void Engine::blastSoldiers(Vec3 point,float radius) {
    for (auto& soldier : soldiers_) {
        if (!soldier.health) continue;
        Vec3 delta=soldier.chest()-point;
        float distance=std::sqrt(dot(delta,delta));
        if (distance>radius) continue;
        // Start just outside the surface that stopped the projectile.
        Vec3 dir=normalize(delta);
        int damage=int(190*(1-distance/radius));
        if (damage<=0) continue;
        if (distance>.08f && traceScene(point+dir*.06f,dir,distance-.06f)<distance-.07f) continue;
        hitSoldier(soldier,damage);
    }
}

inline bool Engine::soldierCanStand(float x,float z) const {
    if (launcher_.present && launcher_.distance({x,0,z})<.34f) return false;
    if (std::abs(x)>terrainHalf_-4 || std::abs(z)>terrainHalf_-4) return false;
    auto blocked=[&](const Box& box) {
        return std::abs(box.pos.x-x)<box.size.x*.5f+.31f &&
               std::abs(box.pos.z-z)<box.size.z*.5f+.31f &&
               box.pos.y-box.size.y*.5f<1.8f && box.pos.y+box.size.y*.5f>0;
    };
    // Foundations and porch steps support the feet. Only solid walls, frames
    // and other vertical obstacles should close a navigation edge.
    for (const auto& box : colliders_) if (blocked(box)) return false;
    for (const auto& house : houses_) {
        if (std::abs(house.center.x-x)>house.width*.5f+2 ||
            std::abs(house.center.z-z)>house.depth*.5f+2) continue;
        for (const auto& box : house.obstacles) if (blocked(box)) return false;
    }
    for (const auto& fence : fences_) if (!fence.broken && blocked(fence.bounds)) return false;
    for (const auto& tree : trees_) if (!tree.fallen && blocked(trunkBounds(tree))) return false;
    return true;
}

inline void Engine::rebuildRoutes() {
    navigation_.rebuild([&](float x,float z) {
        return soldierCanStand(x,z) && (!tank_.present || tank_.distance({x,0,z})>.42f);
    });
    routesDirty_=false;
    routeRebuildTimer_=1.f;
    for (auto& soldier : soldiers_) {
        soldier.routeTimer=0;
        soldier.route.clear();
    }
}

inline void Engine::moveSoldier(Soldier& soldier,Vec3 goal,float dt) {
    if (soldier.routeTimer<=0 && (soldier.next>=soldier.route.size() ||
        std::hypot(soldier.routeGoal.x-goal.x,soldier.routeGoal.z-goal.z)>.8f)) {
        soldier.route=navigation_.path(soldier.feet,goal);
        soldier.routeGoal=goal;
        soldier.next=0;
        soldier.routeTimer=soldier.alert>0 ? .8f : 2.5f;
    }
    Vec3 delta=goal-soldier.feet;
    while (soldier.next<soldier.route.size()) {
        delta=soldier.route[soldier.next]-soldier.feet;
        float reach=soldier.next+1<soldier.route.size() ? .34f : .16f;
        if (std::hypot(delta.x,delta.z)>=reach) break;
        ++soldier.next;
    }
    if (soldier.next==soldier.route.size()) delta=goal-soldier.feet;
    delta.y=0;
    float distance=std::sqrt(dot(delta,delta));
    if (distance<.03f) return;
    Vec3 direction=delta*(1.f/distance);
    if (!soldier.seesPlayer || soldier.pose.prone()>.5f ||
        soldier.action==Soldier::Action::Escape || soldier.action==Soldier::Action::Flank) {
        soldier.face(direction,dt);
        if (soldier.pose.prone()>.5f && dot(direction,soldier.forward())<.7f) return;
    }
    float speed=soldier.action==Soldier::Action::Escape ? 4.1f : (soldier.alert>0 ? 2.85f : 1.45f);
    speed*=1-.31f*soldier.pose.stance;
    if (soldier.next==soldier.route.size()) {
        // Brake before the destination. Intermediate path nodes are passed at speed.
        speed=std::min(speed,std::sqrt(14.f*distance));
    }
    if (!soldier.seesPlayer || soldier.action==Soldier::Action::Flank ||
        soldier.action==Soldier::Action::Escape)
        speed*=std::clamp(.65f+.35f*dot(direction,soldier.forward()),.3f,1.f);
    soldier.desiredVelocity=direction*speed;
}

inline void Engine::shootPlayer(Soldier& soldier,Vec3 target) {
    float distance=std::sqrt(dot(target-soldier.chest(),target-soldier.chest()));
    float spread=.14f+.026f*distance+.22f*soldier.stride-.06f*soldier.pose.crouch();
    Vec3 aim=target+Vec3{soldier.random()-.5f,soldier.random()-.5f,soldier.random()-.5f}*(spread*2);
    Vec3 origin=soldier.worldPoint(SoldierModel::muzzle(soldier));
    // Check the whole shot from the shoulder to avoid firing through nearby cover.
    Vec3 shoulder=soldier.chest();
    Vec3 shot=normalize(aim-shoulder);
    float range=traceScene(shoulder,shot,vehicleCover(shoulder,shot,65.f));
    bool head=false;
    if (traceSoldiers(shoulder,shot,range,head,&soldier)) {
        soldier.decision=0;
        soldier.fireTimer=.35f;
        soldier.burst=0;
        return;
    }
    float hit=range;
    if (tank_.driving || launcher_.operating) {
        if (range<65.f) {
            if (impacts_.size()>=96) impacts_.pop_front();
            impacts_.push_back({shoulder+shot*range,shot*-1});
        }
    } else {
        Soldier playerHitbox;
        playerHitbox.feet=player_.pos-Vec3{0,player_.half.y,0};
        playerHitbox.pose.stance=std::clamp((.9f-player_.half.y)/.33f,0.f,1.f);
        playerHitbox.pose.sway=.38f*player_.lean;
        playerHitbox.yaw=player_.yaw;
        hit=playerHitbox.intersect(shoulder,shot,range,head);
    }
    if (hit<range) {
        health_=std::max(0,health_-12);
        damageFlash_=.36f;
        range=hit;
    }
    Vec3 end=shoulder+shot*range;
    if (dot(end-origin,shot)>0) tracers_.push_back({origin,end});
    soldier.recoil=1;
    playWeaponSound(WeaponSound::EnemyShot);
}

inline bool Engine::clearSight(Vec3 from,Vec3 to) const {
    Vec3 delta=to-from;
    float distance=std::sqrt(dot(delta,delta));
    Vec3 dir=normalize(delta);
    return vehicleCover(from,dir,distance)>=distance && traceScene(from,dir,distance)>=distance;
}

// A contact report is a snapshot. Only nearby living squadmates can relay it.
inline void Engine::reportContact(Soldier& soldier) {
    float range=soldier.role==Soldier::Role::General ? 27.f : 14.f;
    for (auto& other : soldiers_) {
        if (&other==&soldier || !other.health || other.seesPlayer) continue;
        Vec3 separation=other.feet-soldier.feet;
        if (dot(separation,separation)>range*range) continue;
        if (other.alert<=0) {
            other.routeTimer=0;
            other.decision=0;
        }
        other.lastSeen=soldier.lastSeen;
        other.alert=5;
    }
}

inline bool Engine::flank(Soldier& soldier, Vec3 target) {
    if (soldier.pressure>0 || soldier.maneuver>0) return false;
    Vec3 approach=target-soldier.feet;
    approach.y=0;
    float distance=std::sqrt(dot(approach,approach));
    if (distance<6 || distance>27) return false;
    bool hasSupport=false;
    for (const auto& other : soldiers_) {
        if (&other==&soldier || !other.health || other.action==Soldier::Action::Escape) continue;
        Vec3 separation=other.feet-soldier.feet;
        if (dot(separation,separation)>14.f*14.f) continue;
        if (other.action==Soldier::Action::Flank) return false;
        if (other.seesPlayer && other.pressure<=0) hasSupport=true;
    }
    if (!hasSupport) return false;

    Vec3 forward=normalize(approach),side=cross(forward,{0,1,0})*float(soldier.direction);
    for (float sign : {1.f,-1.f}) {
        Vec3 point=target-forward*std::min(7.f,distance*.7f)+side*(sign*5.5f);
        point.y=groundY(point.x,point.z);
        if (!navigation_.open(point.x,point.z) || !soldierCanStand(point.x,point.z)) continue;
        if (!clearSight(point+Vec3{0,1.28f,0},target)) continue;
        auto path=navigation_.path(soldier.feet,point);
        if (path.empty() || path.size()>20) continue;
        soldier.startAction(Soldier::Action::Flank,point,5);
        soldier.routeGoal=point;
        soldier.route=std::move(path);
        soldier.next=0;
        soldier.routeTimer=5;
        return true;
    }
    return false;
}

inline bool Engine::evadeGrenade(Soldier& soldier) {
    if (soldier.action==Soldier::Action::Escape && soldier.maneuver>0 && !grenades_.empty()) return true;
    if (soldier.action==Soldier::Action::Escape) soldier.stopAction();
    for (const auto& grenade : grenades_) {
        Vec3 away=soldier.feet-grenade.pos;
        away.y=0;
        if (dot(away,away)>5.5f*5.5f || grenade.pos.y>soldier.feet.y+2.f) continue;
        // A projectile already moving away is only a threat if it bounces back.
        if (dot(away,grenade.velocity)<0 && dot(grenade.velocity,grenade.velocity)>4.f) continue;
        if (!clearSight(grenade.pos,soldier.chest())) continue;
        if (dot(away,away)<.01f) away=soldier.forward()*-1.f;
        away=normalize(away);
        Vec3 side=cross(away,{0,1,0});
        for (Vec3 direction : {away,normalize(away+side),normalize(away-side),side,side*-1}) {
            Vec3 point=soldier.feet+direction*4.8f;
            if (!navigation_.open(point.x,point.z) || !soldierCanStand(point.x,point.z)) continue;
            auto path=navigation_.path(soldier.feet,point);
            if (path.empty() || path.size()>7) continue;
            soldier.startAction(Soldier::Action::Escape,point,std::min(2.f,grenade.fuse+.3f));
            soldier.routeGoal=point;
            soldier.route=std::move(path);
            soldier.next=0;
            soldier.routeTimer=2;
            soldier.throwTime=0;
            soldier.burst=0;
            return true;
        }
    }
    return false;
}

inline void Engine::chooseManeuver(Soldier& soldier, Vec3 target) {
    if (soldier.maneuver>0) {
        if (soldier.pressure>0) soldier.maneuver=std::max(1.7f,soldier.maneuver);
        soldier.decision=1.5f;
        return;
    }
    soldier.decision=1.6f+soldier.random()*1.7f;
    if (flank(soldier,target)) return;
    Vec3 toPlayer=target-soldier.feet;
    toPlayer.y=0;
    float distance=std::sqrt(dot(toPlayer,toPlayer));
    if (distance<2.5f || distance>24) return;
    Vec3 side=normalize(cross(toPlayer,{0,1,0}))*float(soldier.direction);
    soldier.direction*=-1;
    Vec3 fallback;
    bool found=false;
    for (float sign : {1.f,-1.f}) {
        for (float step : {2.4f,1.3f}) {
            Vec3 point=soldier.feet+side*(sign*step);
            if (!soldierCanStand(point.x,point.z) || (tank_.present && tank_.distance(point)<.45f)) continue;
            point.y=groundY(point.x,point.z);
            if (!found) {
                fallback=point;
                found=true;
            }
            // Prefer a position which conceals a kneeling soldier.
            if (!clearSight(point+Vec3{0,.92f,0},target)) {
                soldier.peek=soldier.feet;
                soldier.startAction(Soldier::Action::Cover,point,2.2f);
                return;
            }
        }
    }
    if (found && (soldier.pressure>0 || soldier.random()<.66f)) {
        soldier.startAction(Soldier::Action::Sidestep,fallback,soldier.pressure>0 ? 2.15f : 1.15f);
    }
}

inline bool Engine::prepareThrow(Soldier& soldier,Vec3 target) {
    soldier.grenadeDelay=1.2f;
    float distance=std::hypot(target.x-soldier.feet.x,target.z-soldier.feet.z);
    if (distance<6 || distance>18 || soldier.pressure>0 || !grenades_.empty()) return false;
    target.y=groundY(target.x,target.z)+.1f;
    if (tank_.driving) {
        target=tank_.pos+normalize(soldier.feet-tank_.pos)*2.1f;
        target.y=groundY(target.x,target.z)+.2f;
    }
    for (const auto& other : soldiers_) {
        if (other.throwTime>0) return false;
        if (other.health && std::hypot(other.feet.x-target.x,other.feet.z-target.z)<5.5f) return false;
    }
    Vec3 start=soldier.worldPoint({.45f,1.81f,-.21f});
    Vec3 previous=start;
    for (int i=1;i<=8;i++) {
        float t=i/8.f;
        Vec3 point=start+(target-start)*t+Vec3{0,8.94f*t*(1-t),0};
        if (tank_.driving) {
            Vec3 delta=point-previous;
            float length=std::sqrt(dot(delta,delta));
            if (traceScene(previous,normalize(delta),length)<length) return false;
        } else if (!clearSight(previous,point)) return false;
        previous=point;
    }
    soldier.throwTarget=target;
    soldier.throwTime=.68f;
    soldier.stopAction();
    soldier.burst=0;
    return true;
}

inline void Engine::updateGrenades(float dt) {
    for (auto it=grenades_.begin();it!=grenades_.end();) {
        auto& grenade=*it;
        grenade.fuse-=dt;
        Vec3 delta=grenade.velocity*dt+Vec3{0,-4.905f*dt*dt,0};
        grenade.velocity.y-=9.81f*dt;
        float length=std::sqrt(dot(delta,delta));
        Vec3 direction=normalize(delta), normal;
        float limit=vehicleCover(grenade.pos,direction,length);
        float hit=traceScene(grenade.pos,direction,limit,&normal);
        if (hit<length) {
            if (hit==limit) normal=direction*-1;
            grenade.pos=grenade.pos+direction*hit+normal*.05f;
            grenade.velocity=(grenade.velocity-normal*(1.55f*dot(grenade.velocity,normal)))*.55f;
        } else grenade.pos=grenade.pos+delta;
        float floor=groundY(grenade.pos.x,grenade.pos.z)+.09f;
        if (grenade.pos.y<floor) {
            grenade.pos.y=floor;
            grenade.velocity.y=std::abs(grenade.velocity.y)*.3f;
            grenade.velocity.x*=.76f;
            grenade.velocity.z*=.76f;
        }
        if (grenade.fuse>0) {
            ++it;
            continue;
        }
        tank_.bursts.push_back({grenade.pos,0,false,true});
        playWeaponSound(WeaponSound::Explosion);
        blastSoldiers(grenade.pos,4.5f);
        if (tank_.present && !tank_.destroyed && tank_.distance(grenade.pos)<4.5f) {
            Vec3 toward=tank_.pos+Vec3{0,1.f,0}-grenade.pos;
            float length=std::sqrt(dot(toward,toward));
            if (traceScene(grenade.pos,normalize(toward),length)>=length) {
                ++tank_.grenadeHits;
                if (tank_.grenadeHits>=3) destroyVehicle(true);
            }
        }
        Vec3 target=launcher_.operating ? launcher_.pos+Vec3{0,1.9f,0} : player_.pos;
        Vec3 distance=target-grenade.pos;
        float range=std::sqrt(dot(distance,distance));
        if (!tank_.driving && range<5 && clearSight(grenade.pos,target)) {
            health_=std::max(0,health_-int(130*(1-range/5)));
            damageFlash_=.54f;
        }
        it=grenades_.erase(it);
    }
}

inline void Engine::updateReinforcements(float dt) {
    if (!reinforcements || health_<=0 || wave>=2) return;
    for (const auto& soldier : soldiers_) if (soldier.health) return;
    reinforcementTimer+=dt;
    if (reinforcementTimer<7.f) return;
    reinforcementTimer=0;
    ++wave;
    soldiers_.clear();
    // Four groups approach through the roads and open fields from outside the village.
    int count=8+4*wave;
    for (int i=0;i<count;i++) {
        float angle=(i*2*Tank::pi/count)+wave*.31f;
        Vec3 direction{std::sin(angle),0,std::cos(angle)};
        Vec3 point=direction*66.f;
        Vec3 goal=direction*7.f;
        for (int attempt=0;attempt<64;attempt++) {
            Vec3 offset=Vec3{std::cos(angle),0,-std::sin(angle)}*float((attempt+1)/2)*(attempt%2 ? 1.f : -1.f);
            Vec3 pos=point+offset;
            if (std::hypot(pos.x-player_.pos.x,pos.z-player_.pos.z)<22.f) continue;
            if (!navigation_.open(pos.x,pos.z) || !soldierCanStand(pos.x,pos.z)) continue;
            if (navigation_.path(pos,goal).empty()) continue;
            bool occupied=false;
            for (const auto& other : soldiers_)
                if (std::hypot(other.feet.x-pos.x,other.feet.z-pos.z)<2.f) occupied=true;
            if (occupied) continue;
            auto role=i==0 ? Soldier::Role::General :
                       (i%4==2 ? Soldier::Role::Grenadier : Soldier::Role::Assault);
            addSoldier(pos.x,pos.z,goal.x,goal.z,role);
            auto& bot=soldiers_.back();
            bot.patrol[0]=direction*18.f;
            bot.patrol[0].y=groundY(bot.patrol[0].x,bot.patrol[0].z);
            bot.alert=24.f;
            bot.lastSeen=goal;
            bot.seed+=wave*2759;
            break;
        }
    }
}

inline void Engine::updateEnemyRockets(float dt) {
    for (auto it=enemyRockets_.begin();it!=enemyRockets_.end();) {
        auto& rocket=*it;
        rocket.time+=dt;
        Vec3 delta=rocket.velocity*dt;
        float range=std::sqrt(dot(delta,delta));
        Vec3 dir=normalize(delta);
        float vehicle=vehicleCover(rocket.pos,dir,range);
        float distance=traceScene(rocket.pos,dir,vehicle);
        bool head=false;
        Soldier* victim=traceSoldiers(rocket.pos,dir,distance,head);
        if (!rocket.fromPlayer && !tank_.driving && !launcher_.operating) {
            Soldier body;
            body.feet=player_.pos-Vec3{0,player_.half.y,0};
            body.pose.stance=std::clamp((.9f-player_.half.y)/.33f,0.f,1.f);
            float hit=body.intersect(rocket.pos,dir,distance,head);
            if (hit<distance) {
                health_=0;
                distance=hit;
            }
        }
        if (distance<range) {
            Vec3 hit=rocket.pos+dir*distance;
            if (victim) {
                if (rocket.fromPlayer) hitSoldier(*victim,100);
                else victim->damage(100);
            }
            if (distance==vehicle) {
                if (tank_.present && tank_.distance(hit)<.1f) destroyVehicle(true);
                else if (launcher_.present && launcher_.distance(hit)<.1f) destroyVehicle(false);
            } else {
                tank_.bursts.push_back({hit,0,false,true});
                playWeaponSound(WeaponSound::Explosion);
                if (rocket.fromPlayer) {
                    blastSoldiers(hit,4.5f);
                    damageHouse(hit,dir);
                } else if (!tank_.driving && !launcher_.operating) {
                    Vec3 diff=player_.pos-hit;
                    float dist=std::sqrt(dot(diff,diff));
                    if (dist<3.6f && clearSight(hit-dir*.04f,player_.pos)) {
                        health_=std::max(0,health_-int(100*(1-dist/3.6f)));
                        damageFlash_=.45f;
                    }
                }
            }
            it=enemyRockets_.erase(it);
        } else if (rocket.time>3.f) it=enemyRockets_.erase(it);
        else {
            rocket.pos=rocket.pos+delta;
            ++it;
        }
    }
}

inline bool Engine::boardTank(Soldier& soldier,float dt) {
    auto& t=tank_;
    if (soldier.boarding>0) {
        int index=int(&soldier-soldiers_.data());
        if (t.destroyed || t.driving || t.enemyDriver>=0) {
            soldier.boarding=0;
            soldier.feet=soldier.boardingStart;
            return false;
        }
        soldier.boarding=std::min(1.f,soldier.boarding+dt/1.05f);
        float progress=soldier.boarding;
        Vec3 hatch=t.pos+Vec3{0,2.4f,0}-t.forward()*.38f;
        float approach=std::clamp((progress-.2f)/.55f,0.f,1.f);
        soldier.feet=soldier.boardingStart+(hatch-soldier.boardingStart)*approach;
        soldier.feet.y=soldier.boardingStart.y+(hatch.y-soldier.boardingStart.y)*std::min(1.f,progress/.45f)
                      -std::max(0.f,progress-.75f)*6.f;
        soldier.pose.stance=std::sin(Tank::pi*progress)*.8f;
        soldier.face(t.pos-soldier.feet,dt);
        if (progress>=1) {
            soldier.aboard=true;
            soldier.boarding=0;
            t.enemyDriver=index;
            t.enemyAim=0;
        }
        return true;
    }
    if (!t.present || t.destroyed || t.driving || t.enemyDriver>=0 ||
        soldier.role!=Soldier::Role::Assault || soldier.alert<=0 || soldier.throwTime>0) return false;
    for (const auto& other : soldiers_) if (other.boarding>0) return false;
    float distance=t.distance(soldier.feet);
    if (distance>14.f || std::abs(t.pos.y-soldier.feet.y)>2.f) return false;
    if (distance<1.1f && clearSight(soldier.chest(),soldier.feet+normalize(t.pos-soldier.feet)*distance+
                                   Vec3{0,1.3f,0})) {
        soldier.boarding=.001f;
        soldier.boardingStart=soldier.feet;
        soldier.velocity=soldier.desiredVelocity={};
        soldier.stopAction();
        return true;
    }
    Vec3 offset=soldier.feet-t.pos;
    bool side=std::abs(dot(offset,t.right()))/Tank::width>std::abs(dot(offset,t.forward()))/Tank::length;
    Vec3 axis=side ? t.right() : t.forward();
    Vec3 goal=t.pos+axis*std::copysign((side ? Tank::width : Tank::length)+.72f,dot(offset,axis));
    if (!soldierCanStand(goal.x,goal.z)) return false;
    soldier.pitch=-.22f;
    soldier.pose.stance=std::max(0.f,soldier.pose.stance-dt*3.f);
    moveSoldier(soldier,goal,dt);
    return true;
}

inline void Engine::updateEnemyTank(float dt) {
    auto& t=tank_;
    Vec3 target=launcher_.operating ? launcher_.pos+Vec3{0,1.3f,0} : player_.pos;
    Vec3 delta=target-t.pivot();
    float distance=std::sqrt(dot(delta,delta));
    if (distance<.1f || distance>60 || health_<=0) return;
    Vec3 ray=normalize(delta);
    float obstruction=traceScene(t.pivot(),ray,distance);
    if (obstruction<distance && !launcher_.operating) {
        t.enemyAim=0;
        return;
    }
    float desired=std::atan2(delta.x,-delta.z);
    float turn=std::remainder(desired-t.yaw,2*Tank::pi);
    t.yaw+=std::clamp(turn,-dt*1.1f,dt*1.1f);
    t.pitch=std::clamp(std::atan2(delta.y,std::hypot(delta.x,delta.z)),-.16f,.39f);
    if (distance>19 && std::abs(std::remainder(desired-t.heading,2*Tank::pi))<.35f) {
        Vec3 next=t.pos+t.forward()*(2.4f*dt);
        next.y=groundY(next.x,next.z)+.035f;
        if (!tankBlocked(next,t.heading)) {
            t.pos=next;
            t.travel+=2.4f*dt;
            crushObstacles(t.forward()*2.4f);
            if (vegetationDirty_) {
                rebuildVegetation();
                vegetationDirty_=false;
            }
        }
    }
    supportTank(t);
    if (std::abs(turn)>.06f) {
        t.enemyAim=0;
        return;
    }
    t.enemyAim+=dt;
    if (t.enemyAim<1.4f || t.cycle>0 || !t.shells) return;
    bool head=false;
    float range=distance;
    if (traceSoldiers(t.pivot(),t.axis(),range,head)) return;
    --t.shells;
    t.cycle=Tank::reload;
    t.blast=1;
    t.recoil=.32f;
    t.enemyAim=0;
    t.flying.push_back({t.pivot(),t.axis()*185.f,0,true});
    playWeaponSound(WeaponSound::Cannon);
}

inline void Engine::updateSoldiers(float dt) {
    for (auto& gun : guns_) gun.enemyGunner=-1;
    if (soldiers_.empty() && !reinforcements) return;
    updateGrenades(dt);
    updateEnemyRockets(dt);
    updateReinforcements(dt);
    spawnGrace_=std::max(0.f,spawnGrace_-dt);
    hitFlash_=std::max(0.f,hitFlash_-dt);
    damageFlash_=std::max(0.f,damageFlash_-dt);
    for (auto& tracer : tracers_) tracer.lifetime-=dt;
    tracers_.erase(std::remove_if(tracers_.begin(),tracers_.end(),
                    [](const Tracer& t){return t.lifetime<=0;}),tracers_.end());
    routeRebuildTimer_-=dt;
    if (routesDirty_ && routeRebuildTimer_<=0 && launcher_.rockets.empty()) rebuildRoutes();
    bool armored=tank_.driving || launcher_.operating;
    Vec3 target=armored ? player_.pos : eye()-Vec3{0,.36f,0};
    for (auto& soldier : soldiers_) {
        soldier.desiredVelocity={};
        soldier.recoil=std::max(0.f,soldier.recoil-dt*9);
        soldier.hurt=std::max(0.f,soldier.hurt-dt*4);
        if (!soldier.health) {
            if (soldier.boarding>0) {
                soldier.feet=soldier.boardingStart;
                soldier.boarding=0;
            }
            if (!soldier.dropped) {
                Equipment item{Item::Rifle,20,30};
                if (soldier.role==Soldier::Role::Grenadier) item={Item::GrenadeLauncher,1,2};
                if (soldier.role==Soldier::Role::General) item={Item::Rifle,25,30};
                pickups_.push_back({item,soldier.feet,soldier.yaw,true});
                soldier.dropped=true;
            }
            soldier.fall=std::min(1.f,soldier.fall+dt*1.65f);
            continue;
        }
        if (soldier.aboard) continue;
        if (tank_.driving && hullTouches(tank_.pos,tank_.heading,soldier.bounds())) {
            hitSoldier(soldier,100);
            continue;
        }
        soldier.maneuver=std::max(0.f,soldier.maneuver-dt);
        soldier.pressure=std::max(0.f,soldier.pressure-dt);
        soldier.decision=std::max(0.f,soldier.decision-dt);
        soldier.grenadeDelay=std::max(0.f,soldier.grenadeDelay-dt);
        soldier.watch=std::max(0.f,soldier.watch-dt);
        Vec3 delta=target-soldier.chest();
        float distance=std::sqrt(dot(delta,delta));
        soldier.sightTimer-=dt;
        soldier.reportDelay=std::max(0.f,soldier.reportDelay-dt);
        soldier.routeTimer-=dt;
        soldier.fireTimer=std::max(0.f,soldier.fireTimer-dt);
        soldier.alert=std::max(0.f,soldier.alert-dt);
        if (soldier.sightTimer<=0) {
            soldier.sightTimer=.20f+soldier.random()*.09f;
            bool visible=distance<(armored ? 48.f : 32.f) && spawnGrace_<=0 && health_>0;
            if (visible && !armored && soldier.alert<=0 && distance>8 && dot(soldier.forward(),normalize(delta))<-.24f)
                visible=false;
            if (visible) {
                if (armored) {
                    Vec3 ray=normalize(delta);
                    float hull=vehicleCover(soldier.chest(),ray,distance);
                    visible=traceScene(soldier.chest(),ray,hull)>=hull;
                } else visible=clearSight(soldier.chest(),target);
            }
            if (visible && !soldier.seesPlayer) {
                soldier.fireTimer=std::max(soldier.fireTimer,.65f+soldier.random()*.55f);
                soldier.routeTimer=0;
                // Finish braking at the corner before choosing another move.
                soldier.decision=dot(soldier.velocity,soldier.velocity)>1.f && soldier.pressure<=0 ? 1.2f : 0.f;
            }
            if (!visible && soldier.seesPlayer) soldier.watch=1.6f;
            soldier.seesPlayer=visible;
            if (visible) {
                soldier.alert=5;
                soldier.lastSeen=target;
                soldier.searchTimer=0;
            }
            if (visible && soldier.reportDelay<=0) {
                reportContact(soldier);
                soldier.reportDelay=1.1f;
            }
        }
        soldier.aimTime=soldier.seesPlayer ? soldier.aimTime+dt : 0;
        if (operateEnemyGun(soldier,dt) || boardTank(soldier,dt)) continue;
        if (soldier.maneuver<=0 && soldier.action!=Soldier::Action::None) {
            if (soldier.action==Soldier::Action::Cover && soldier.alert>0 && !soldier.seesPlayer)
                soldier.startAction(Soldier::Action::Peek,soldier.peek,1.6f);
            else soldier.stopAction();
        }
        if (evadeGrenade(soldier)) {
            soldier.stanceSpeed=std::max(-4.f,soldier.stanceSpeed-dt*18.f);
            soldier.pose.stance=std::max(0.f,soldier.pose.stance+soldier.stanceSpeed*dt);
            soldier.pitch=-.22f;
            moveSoldier(soldier,soldier.destination,dt);
            continue;
        }
        bool fighting=soldier.seesPlayer && health_>0;
        if (soldier.action==Soldier::Action::Flank && (soldier.pressure>0 ||
            std::hypot(soldier.destination.x-soldier.feet.x,soldier.destination.z-soldier.feet.z)<.45f)) {
            soldier.stopAction();
            soldier.fireTimer=.3f;
            soldier.decision=soldier.pressure>0 ? 0.f : 1.5f;
        }
        if (fighting && !armored && soldier.decision<=0 && soldier.throwTime<=0 && soldier.action!=Soldier::Action::Peek)
            chooseManeuver(soldier,target);
        bool crawling=soldier.pressure>0 && soldier.maneuver>0 && distance>5;
        float stance=crawling ? 2.f : (soldier.alert>0 && (soldier.action==Soldier::Action::Cover ||
                      soldier.pressure>0 || (fighting && distance<19)) ? 1.f : 0.f);
        if (soldier.role==Soldier::Role::Grenadier || soldier.throwTime>0 || soldier.action==Soldier::Action::Flank ||
            soldier.action==Soldier::Action::Peek) stance=0;
        float change=stance-soldier.pose.stance;
        float rate=std::clamp(change*12.f,-3.1f,3.1f);
        soldier.stanceSpeed+=std::clamp(rate-soldier.stanceSpeed,-dt*24.f,dt*24.f);
        soldier.pose.stance=std::clamp(soldier.pose.stance+soldier.stanceSpeed*dt,0.f,2.f);
        if (std::abs(stance-soldier.pose.stance)<.005f) {
            soldier.pose.stance=stance;
            soldier.stanceSpeed=0;
        }
        if (soldier.throwTime>0) {
            soldier.throwTime=std::max(0.f,soldier.throwTime-dt);
            if (soldier.throwTime<=.16f && soldier.hasGrenade) {
                Vec3 start=soldier.worldPoint({.45f,1.81f,-.21f});
                Vec3 velocity=(soldier.throwTarget-start)*(1.f/1.35f)+Vec3{0,6.62f,0};
                grenades_.push_back({start,velocity});
                soldier.hasGrenade=false;
                soldier.fireTimer=.75f;
            }
            continue;
        }
        if ((fighting || soldier.watch>0) && soldier.action!=Soldier::Action::Flank &&
            !(soldier.maneuver>0 && soldier.pose.prone()>.5f)) {
            Vec3 aim=fighting ? target : soldier.lastSeen;
            Vec3 line=aim-soldier.chest();
            soldier.face(line,dt);
            soldier.pitch=std::clamp(std::atan2(line.y,std::hypot(line.x,line.z)),-.62f,.62f);
            if (soldier.hasGrenade && soldier.grenadeDelay<=0 && soldier.pose.prone()<.05f &&
                (!fighting || std::hypot(player_.vel.x,player_.vel.z)<1.f) &&
                (soldier.aimTime>1.3f || (!fighting && soldier.watch<1.1f)) &&
                !launcher_.operating && prepareThrow(soldier,aim)) continue;
        }
        if (soldier.maneuver>0) {
            if (std::hypot(soldier.destination.x-soldier.feet.x,soldier.destination.z-soldier.feet.z)>.15f)
                moveSoldier(soldier,soldier.destination,dt);
            if (crawling || soldier.action==Soldier::Action::Cover ||
                soldier.action==Soldier::Action::Flank || soldier.pose.prone()>.5f) continue;
            if (soldier.action==Soldier::Action::Peek && fighting) {
                soldier.stopAction();
                soldier.decision=1.2f;
            }
        }
        if (fighting) {
            if (soldier.role==Soldier::Role::Grenadier && distance<42 && soldier.fireTimer<=0 &&
                dot(soldier.forward(),normalize({delta.x,0,delta.z}))>.98f) {
                Vec3 origin=soldier.chest();
                Vec3 dir=normalize(target-origin);
                float limit=vehicleCover(origin,dir,distance);
                bool head=false;
                if (!traceSoldiers(origin,dir,limit,head,&soldier) &&
                    traceScene(origin,dir,limit)>=limit) {
                    Vec3 muzzle=soldier.worldPoint({.13f,1.39f,-1.15f});
                    if (!clearSight(origin,muzzle)) muzzle=origin;
                    enemyRockets_.push_back({muzzle,normalize(target-muzzle)*37.f});
                    soldier.recoil=1;
                    soldier.fireTimer=4.8f;
                    playWeaponSound(WeaponSound::Rocket);
                }
            } else if (soldier.role!=Soldier::Role::Grenadier && distance<23 && soldier.fireTimer<=0 && soldier.pose.prone()<.35f &&
                dot(soldier.forward(),normalize({delta.x,0,delta.z}))>.96f) {
                shootPlayer(soldier,target);
                if (soldier.fireTimer>0) continue;
                if (++soldier.burst==3) {
                    soldier.burst=0;
                    soldier.fireTimer=1.5f+soldier.random()*.85f;
                } else soldier.fireTimer=.16f;
            }
            float stop=soldier.role==Soldier::Role::Grenadier ? 23.f : 13.f;
            if (distance>stop && !soldier.maneuver) moveSoldier(soldier,target,dt);
        } else if (!soldier.maneuver) {
            soldier.pitch=std::max(-.25f,soldier.pitch-dt);
            soldier.burst=0;
            Vec3 goal=soldier.alert>0 ? soldier.lastSeen : soldier.patrol[soldier.waypoint];
            if (std::hypot(goal.x-soldier.feet.x,goal.z-soldier.feet.z)<.9f) {
                if (soldier.alert>0) {
                    if (soldier.searchTimer<=0) soldier.searchYaw=soldier.yaw;
                    soldier.searchTimer+=dt;
                    float angle=soldier.searchYaw+soldier.direction*1.2f*std::sin(soldier.searchTimer*4.5f);
                    soldier.face({std::sin(angle),0,-std::cos(angle)},dt);
                    if (soldier.searchTimer>=1.4f) {
                        soldier.alert=0;
                        soldier.searchTimer=0;
                    }
                } else soldier.waypoint=1-soldier.waypoint;
                soldier.routeTimer=0;
            } else moveSoldier(soldier,goal,dt);
        }
    }
    for (auto& soldier : soldiers_) if (!soldier.aboard && !soldier.boarding) integrateSoldier(soldier,dt);
}

inline void Engine::drawSoldiers() const {
    auto part=[&](const Mesh& mesh,const char* material) {
        int skin=skinId(material);
        if (skin<0 || mesh.v.empty()) return;
        glBindTexture(GL_TEXTURE_2D,skins_[skin]);
        drawMesh(mesh);
    };
    for (const auto& rocket : enemyRockets_) {
        glPushMatrix();
        glTranslatef(rocket.pos.x,rocket.pos.y,rocket.pos.z);
        Vec3 dir=normalize(rocket.velocity);
        glRotatef(-std::atan2(dir.x,-dir.z)*180/Tank::pi,0,1,0);
        glRotatef(std::asin(dir.y)*180/Tank::pi,1,0,0);
        part(launcherModel_.rocket,"metal");
        drawFlash({0,0,.25f});
        glPopMatrix();
    }
    for (const auto& grenade : grenades_) {
        glPushMatrix();
        glTranslatef(grenade.pos.x,grenade.pos.y,grenade.pos.z);
        glRotatef(grenade.fuse*430,1,0,0);
        part(soldierModel_.grenade,"tank_trim");
        glPopMatrix();
    }
    for (size_t i=0;i<soldiers_.size();i++) {
        const auto& soldier=soldiers_[i];
        if (soldier.aboard) continue;
        Vec3 feet=soldier.feet;
        glPushMatrix();
        glTranslatef(feet.x,feet.y,feet.z);
        glRotatef(-soldier.yaw*57.29578f,0,1,0);
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glBegin(GL_TRIANGLE_FAN);
        glColor4f(.035f,.025f,.02f,.58f);
        glVertex3f(0,.026f,0);
        glColor4f(.035f,.025f,.02f,0);
        for (int j=0;j<=24;j++) {
            float a=j*Tank::pi/12;
            glVertex3f(std::cos(a)*(.65f+soldier.fall),.026f,-std::sin(a)*.58f);
        }
        glEnd();
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glColor3f(1,1,1);
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_LIGHTING);
        soldierModel_.draw((int)i,soldier,part);
        if (soldier.health && soldier.recoil>.55f)
            drawFlash(SoldierModel::muzzle(soldier));
        glPopMatrix();
    }
}

inline void Engine::drawTracers() const {
    if (tracers_.empty()) return;
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    glDepthMask(GL_FALSE);
    glLineWidth(2);
    glBegin(GL_LINES);
    for (const auto& tracer : tracers_) {
        Vec3 d=tracer.end-tracer.start;
        float t=1-tracer.lifetime/.085f;
        Vec3 a=tracer.start+d*t, b=tracer.start+d*std::min(t+.22f,1.f);
        glColor4f(1,.51f,.18f,.18f); glVertex3f(a.x,a.y,a.z);
        glColor4f(1,.89f,.55f,.9f); glVertex3f(b.x,b.y,b.z);
    }
    glEnd();
    glLineWidth(1);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
    glEnable(GL_TEXTURE_2D);
}

inline void Engine::drawCombatHud(int w,int h) const {
    draw2D(w,h);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    float s=std::max(2.f,h/220.f), x=5*s,y=5*s;
    if (damageFlash_>0) {
        glColor4f(.6f,.06f,.025f,damageFlash_*.8f);
        hudRect(0,0,w,h);
    }
    glColor4f(.055f,.066f,.062f,.84f);
    hudRect(x,y,45*s,10*s);
    glColor3f(.91f,.86f,.73f);
    hudRect(x+2*s,y+4.4f*s,4*s,1.2f*s);
    hudRect(x+3.4f*s,y+3*s,1.2f*s,4*s);
    glColor3f(.24f,.27f,.24f);
    hudRect(x+8*s,y+4*s,23*s,2*s);
    glColor3f(health_>30 ? .68f : .94f,health_>30 ? .76f : .29f,health_>30 ? .52f : .17f);
    hudRect(x+8*s,y+4*s,23*s*health_/100,2*s);
    glColor3f(.94f,.91f,.82f);
    drawHudText(std::to_string(health_).c_str(),x+38*s,y+5*s,4.2f*s,true);
    if (tank_.enemyDriver>=0) {
        glColor3f(1,.55f,.26f);
        drawHudText("Танк захвачен",x,y+15*s,4.7f*s);
    }
    if (tank_.driving) {
        glColor3f(.96f,.81f,.5f);
        drawHudText(("Гранаты  "+std::to_string(tank_.grenadeHits)+" / 3").c_str(),x,y+15*s,4.7f*s);
    }
    if (launcher_.operating && !launcher_.driving && !launcher_.follow) {
        glColor3f(.96f,.81f,.5f);
        drawHudText("F   Вождение",x,y+15*s,4.7f*s);
    }
    if (reinforcements) {
        int alive=0;
        for (const auto& soldier : soldiers_) if (soldier.health) ++alive;
        glColor3f(.9f,.89f,.76f);
        auto label="Волна "+std::to_string(wave+1)+" / 3    •    Враги "+std::to_string(alive);
        drawHudText(label.c_str(),w*.5f,h*.944f,h*.024f,true);
    }
    if (reinforcementTimer>0) {
        glColor3f(.96f,.81f,.5f);
        drawHudText("Подкрепление на подходе",w*.5f,h*.89f,h*.028f,true);
    }
    if (!tank_.driving) {
        for (const auto& grenade : grenades_) {
            Vec3 offset=grenade.pos-player_.pos;
            if (dot(offset,offset)>64) continue;
            glColor3f(1,.52f,.18f);
            drawHudText("ГРАНАТА",w*.5f,h*.65f,6*s,true);
            float angle=std::atan2(offset.x,-offset.z)-player_.yaw;
            float dx=std::sin(angle),dy=std::cos(angle);
            float cx=w*.5f+dx*h*.22f,cy=h*.5f+dy*h*.22f;
            glBegin(GL_TRIANGLES);
            glVertex2f(cx+dx*5*s,cy+dy*5*s);
            glVertex2f(cx-dy*3*s,cy+dx*3*s);
            glVertex2f(cx+dy*3*s,cy-dx*3*s);
            glEnd();
            break;
        }
    }
    if (hitFlash_>0 && !launcher_.operating) {
        glColor3f(1,.85f,.63f);
        glBegin(GL_LINES);
        for (int dx : {-1,1}) for (int dy : {-1,1}) {
            glVertex2f(w*.5f+dx*3*s,h*.5f+dy*3*s);
            glVertex2f(w*.5f+dx*5*s,h*.5f+dy*5*s);
        }
        glEnd();
    }
    if (launcher_.operating && !launcher_.follow && !launcher_.driving) {
        glColor3f(.96f,.32f,.16f);
        for (const auto& soldier : soldiers_) {
            if (!soldier.health) continue;
            Vec3 delta=(soldier.aboard ? tank_.pos : soldier.feet)-launcher_.target;
            float px=w*.5f+delta.x*h*.5f/launcher_.zoom,py=h*.5f-delta.z*h*.5f/launcher_.zoom;
            if (px<0 || py<0 || px>w || py>h) continue;
            hudRect(px-s,py-s,2*s,2*s);
        }
    }
    glDisable(GL_BLEND);
}

inline void Engine::drawMenu(int w,int h,Screen screen,int hover) const {
    draw2D(w,h);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(.018f,.026f,.023f,.66f);
    hudRect(0,0,w,h);
    float s=std::min(w/1100.f,h/640.f);
    float x=w*.5f;
    glColor3f(.94f,.84f,.59f);
    drawHudText("ZONE ENGINE",x,h*.76f,18*s,true);
    glColor3f(.96f,.96f,.89f);
    const char* title=screen==Screen::Menu ? "Битва за деревню" :
                      (screen==Screen::Defeat ? "Вы проиграли" : "Вы победили");
    drawHudText(title,x,h*.65f,49*s,true);
    glColor3f(.79f,.83f,.76f);
    const char* subtitle=screen==Screen::Menu ? "Три волны   /   Одна жизнь" :
                         (screen==Screen::Defeat ? "Битва окончена" : "Все три волны отражены");
    drawHudText(subtitle,x,h*.565f,19*s,true);
    for (int button : {1,2}) {
        float y=h*(button==1 ? .405f : .29f);
        if (button==1) glColor3f(.84f+.12f*(hover==button),.69f+.09f*(hover==button),.37f);
        else glColor3f(.15f+.09f*(hover==button),.18f+.09f*(hover==button),.15f+.09f*(hover==button));
        hudRect(w*.36f,y,w*.28f,h*.085f);
        if (button==1) glColor3f(.08f,.09f,.07f);
        else glColor3f(.92f,.93f,.88f);
        const char* label=button==2 ? "Выйти" : (screen==Screen::Menu ? "Начать битву" : "Начать заново");
        drawHudText(label,x,y+h*.0425f,22*s,true);
    }
    glDisable(GL_BLEND);
}

} // namespace ze
