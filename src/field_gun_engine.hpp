#pragma once

namespace ze {

inline int Engine::nearFieldGun() const {
    for (size_t i=0;i<guns_.size();i++) {
        const auto& gun=guns_[i];
        if (gun.enemyGunner>=0) continue;
        Vec3 delta=gun.pos-player_.pos;
        if (dot(delta,delta)<2.4f*2.4f && clearSight(eye(),gun.pivot())) return int(i);
    }
    return -1;
}

inline bool Engine::operateEnemyGun(Soldier& soldier,float dt) {
    if (soldier.role!=Soldier::Role::General || !soldier.seesPlayer) return false;
    for (size_t i=0;i<guns_.size();i++) {
        auto& gun=guns_[i];
        if (!gun.howitzer || !gun.rounds || mountedGun_==int(i)) continue;
        Vec3 delta=gun.pos-soldier.feet;
        if (dot(delta,delta)>8.f*8.f) continue;
        Vec3 target=tank_.driving ? tank_.pos+Vec3{0,1.3f,0} : player_.pos;
        Vec3 line=target-gun.pivot();
        float distance=std::sqrt(dot(line,line));
        if (distance<6 || distance>45 || traceScene(gun.pivot(),normalize(line),distance)<distance) continue;
        float yaw=std::atan2(line.x,-line.z);
        Vec3 station=gun.pos-Vec3{std::sin(yaw),0,-std::cos(yaw)}*1.28f;
        if (!soldierCanStand(station.x,station.z)) continue;
        if (std::hypot(station.x-soldier.feet.x,station.z-soldier.feet.z)>.65f) {
            moveSoldier(soldier,station,dt);
            return true;
        }
        gun.enemyGunner=int(&soldier-soldiers_.data());
        soldier.face(line,dt);
        gun.yaw=yaw;
        gun.pitch=std::clamp(std::atan2(line.y,std::hypot(line.x,line.z))+.0012f*distance,-.2f,.65f);
        if (gun.cooldown<=0 && soldier.aimTime>1.3f) {
            --gun.rounds;
            gun.cooldown=3.8f;
            tank_.flying.push_back({gun.pivot(),gun.axis()*64.f,0,true});
            playWeaponSound(WeaponSound::Cannon);
        }
        return true;
    }
    return false;
}

inline void Engine::updateFieldGunTimers(float dt) {
    for (auto& gun : guns_) {
        gun.cooldown=std::max(0.f,gun.cooldown-dt);
        if (gun.reload>0) {
            gun.reload=std::max(0.f,gun.reload-dt);
            if (!gun.reload) {
                int count=std::min(100-gun.rounds,gun.reserve);
                gun.reserve-=count;
                gun.rounds+=count;
            }
        }
    }
}

inline bool Engine::updateFieldGun(float dt,Input& in) {
    if (in.interact && mountedGun_>=0) {
        mountedGun_=-1;
        in.interact=false;
        return false;
    }
    if (mountedGun_<0 && in.interact) {
        int index=nearFieldGun();
        if (index>=0) {
            auto& gun=guns_[index];
            Player candidate=player_;
            candidate.pos=gun.pos-gun.forward()*1.28f;
            candidate.pos.y=groundY(candidate.pos.x,candidate.pos.z)+candidate.half.y;
            if (playerClear(candidate)) {
                mountedGun_=index;
                player_=candidate;
                player_.lean=0;
                player_.vel={};
                player_.yaw=gun.yaw;
                player_.pitch=gun.pitch;
            }
            in.interact=false;
        }
    }
    if (mountedGun_<0) return false;
    auto& gun=guns_[mountedGun_];
    float turn=(float(in.right)-float(in.left))*dt*1.35f+in.mouseDX*.0023f;
    float speed=(float(in.forward)-float(in.back))*(gun.howitzer ? 1.25f : 2.15f);
    FieldGun next=gun;
    next.yaw+=turn;
    next.pos=gun.pos+next.forward()*(speed*dt);
    next.pos.y=groundY(next.pos.x,next.pos.z)+.035f;
    for (const auto& house : houses_) {
        if (std::abs(next.pos.x-house.center.x)<house.width*.5f-.35f &&
            std::abs(next.pos.z-house.center.z)<house.depth*.5f-.35f)
            next.pos.y=house.center.y+.18f;
    }
    Player candidate=player_;
    candidate.pos=next.pos-next.forward()*1.28f;
    candidate.pos.y=groundY(candidate.pos.x,candidate.pos.z)+candidate.half.y;
    Player frame;
    frame.pos=next.pos+Vec3{0,.52f,0};
    frame.half={.48f,.51f,.48f};
    bool free=playerClear(candidate) && playerClear(frame);
    for (const auto& other : guns_) {
        if (&other==&gun) continue;
        if (std::hypot(other.pos.x-next.pos.x,other.pos.z-next.pos.z)<1.25f) free=false;
    }
    if (free && (!tank_.present || tank_.distance(next.pos)>.5f)) {
        gun=next;
        gun.roll+=speed*dt/.325f;
        player_=candidate;
    }
    gun.pitch=std::clamp(gun.pitch-in.mouseDY*.0023f,-.2f,gun.howitzer ? .65f : .45f);
    player_.yaw=gun.yaw;
    player_.pitch=gun.pitch;
    if (in.reload && !gun.howitzer && gun.rounds<100 && gun.reserve>0 && gun.reload==0) {
        gun.reload=3.f;
        playWeaponSound(WeaponSound::Reload);
    }
    if (!gun.reload && !gun.cooldown && gun.rounds>0 && (in.pressed || (!gun.howitzer && in.fire))) {
        --gun.rounds;
        gun.cooldown=gun.howitzer ? 3.8f : .1f;
        if (gun.howitzer) {
            tank_.flying.push_back({gun.pivot(),gun.axis()*64.f});
            playWeaponSound(WeaponSound::Cannon);
        } else {
            traceShot(gun.pivot(),gun.axis());
            playWeaponSound(WeaponSound::Shot);
        }
    }
    return true;
}

inline void Engine::drawFieldGuns() const {
    const auto& model=fieldGunModel_;
    auto part=[&](const Mesh& mesh,const char* material) {
        int id=skinId(material);
        if (id<0) return;
        glBindTexture(GL_TEXTURE_2D,skins_[id]);
        drawMesh(mesh);
    };
    for (const auto& gun : guns_) {
        glPushMatrix();
        glTranslatef(gun.pos.x,gun.pos.y,gun.pos.z);
        glRotatef(-gun.yaw*180/Tank::pi,0,1,0);
        glPushMatrix();
        glTranslatef(0,.325f,0);
        glRotatef(gun.roll*180/Tank::pi,1,0,0);
        part(model.wheels,"dark");
        part(model.rims,"wood");
        glPopMatrix();
        glTranslatef(0,.325f,0);
        part(model.carriage,"tank_trim");
        part(model.wood,"wood");
        if (!gun.howitzer) part(model.shield,"armor");
        glTranslatef(0,gun.howitzer ? .525f : .435f,0);
        glRotatef(gun.pitch*180/Tank::pi,1,0,0);
        part(gun.howitzer ? model.howitzer : model.maxim,"gunmetal");
        if (!gun.howitzer) part(model.belt,"stencil");
        if (gun.cooldown>(gun.howitzer ? 3.7f : .055f)) drawFlash({0,0,gun.howitzer ? -1.42f : -.97f});
        glPopMatrix();
    }
}

inline void Engine::drawFieldGunHud(int w,int h) const {
    const auto& gun=guns_[mountedGun_];
    glEnable(GL_BLEND);
    glColor4f(.05f,.06f,.05f,.92f);
    float s=h/540.f;
    hudRect(w-215*s,14*s,200*s,45*s);
    glColor3f(.94f,.87f,.62f);
    std::string label=std::string(gun.name())+"   "+std::to_string(gun.rounds);
    if (!gun.howitzer) label+=" / "+std::to_string(gun.reserve);
    drawHudText(label.c_str(),w-115*s,36*s,16*s,true);
    glColor3f(.94f,.92f,.8f);
    drawHudText("E   Отпустить",w*.5f,h*.12f,15*s,true);
    glDisable(GL_BLEND);
}

} // namespace ze
