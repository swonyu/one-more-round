#include "RoundGame.h"
namespace siraj {
namespace {
float cycle(float t){return t-std::floor(t);}
V trainee(int i){return stations[i]+V{stations[i].x>0?.535f:-.535f,0};}
V adjustEye(V focus,V desired,const Hall& hall){
    // Sweep a short segment from the shoulder to keep foreground beams and
    // locker walls from getting between the camera and the coach.
    V direction=desired-focus;
    float fraction=1;
    for(auto& block:hall.solids){
        float lo=0,hi=fraction;
        auto slab=[&](float start,float step,float mid,float half){
            half+=.09f;
            if(std::abs(step)<1e-6f){if(std::abs(start-mid)>half)lo=2;return;}
            float a=(mid-half-start)/step,b=(mid+half-start)/step;
            lo=std::max(lo,std::min(a,b));hi=std::min(hi,std::max(a,b));
        };
        slab(focus.x,direction.x,block.center.x,block.half.x);
        slab(focus.y,direction.y,block.center.y,block.half.y);
        slab(focus.z,direction.z,block.center.z,block.half.z);
        if(lo>=.01f&&lo<=hi)fraction=std::min(fraction,lo);
    }
    V p=focus+direction*std::max(.19f,fraction-.016f);
    p.x=clamp(p.x,-7.72f,7.72f);p.y=clamp(p.y,-8.56f,8.75f);
    p.z+=.71f*(1-fraction);
    return p;
}
}
void Game::buildWorld(Venue v){
    if(outside)leaveStreet();
    bool wantPaid=career.paid()&&!exhibition;
    if(worldLive&&hall.lastMorning<0&&hall.venue==v&&hall.paid==wantPaid)return;
    hall.paid=wantPaid;hall.build(v);
    if(v==Venue::Gym&&!trophy.v.empty())hall.fixed.append(trophy,{2.35f,-4.58f,0});
    ++worldVersion;worldLive=true;
}
void Game::makeView(){
    const Page active=scenePage();
    float t=sceneTime;
    if(outside){streetView();return;}
    if(active==Page::AfterBell||active==Page::Epilogue){camera=lastShot();return;}
    if(inDialogue()){camera=shot();return;}
    if(active==Page::Gym) {
        V forward=fwd(viewAngle),side=right(viewAngle);
        V aim=walking+up*1.31f;
        V eye=adjustEye(aim,aim-forward*2.94f+up*1.01f+side*.51f,hall);
        float close=clamp((2.6f-len(eye-aim))/1.78f);
        V target=aim+forward*(.80f-.60f*close)+side*(.42f-.30f*close)-up*.145f;
        camera={eye,target,51.f+close*9};
        return;
    }
    // Dialogue uses its own two-shot and reverse angles.
    if(active==Page::Desk||active==Page::Card) {
        if(active==Page::Desk)camera={{4.72f,-6.1f,1.93f},{7.1f,-5.19f,1.15f},45};
        else camera={{-1.16f,-4.91f,1.58f},{.36f,-8.97f,1.33f},45};
        return;
    }
    if(active==Page::ClassSelect || active==Page::Lesson || active==Page::Grade){
        V center=stations[selectedPupil];float sign=center.x<0?-1.f:1.f;
        V focus=center+V{sign*-.20f,0,1.20f};
        camera={center+V{sign*-.65f,-2.86f,1.75f},focus,40.f};
        return;
    }
    auto& a=bout.fighter[0];auto& b=bout.fighter[1];
    V middle=mix(a.pos,b.pos,.5f);
    V axis=unit((b.pos-a.pos).xy(),{1,0,0});
    V toward=cross(axis,up);
    if(active==Page::Walkout){
        float k=smooth((sceneAge()-.12f)/3.22f);
        V actor=mix(a.pos,b.pos,smooth((sceneAge()-1.35f)/.72f));
        V eye=actor+toward*(1.55f+.81f*k)+axis*(1.13f-2.26f*k)+up*(1.52f+.1f*k);
        camera={eye,actor+up*1.34f,31.f+10*k};return;
    }
    float spread=len(a.pos-b.pos);
    float distance=clamp((spread+2.05f)/(std::max(1.2f,aspect)*.72f),3.58f,8.6f);
    // Stay inside the galleries and below the garage cables. Pull up near
    // the corner pads, then widen the lens to retain the original framing.
    float reach=distance;
    auto inset=[&](float pos,float dir,float edge){
        if(std::abs(dir)>.0001f)
            reach=std::min(reach,(std::copysign(edge,dir)-pos)/dir);
    };
    inset(middle.x,toward.x,6.21f);
    inset(middle.y,toward.y,6.72f);
    V plan=middle+toward*reach;
    float corner=smooth((std::min(std::abs(plan.x),std::abs(plan.y))-3.05f)*1.41f);
    float closeCorner=smooth((std::min(std::abs(middle.x),std::abs(middle.y))-1.8f)*.75f);
    reach=mix(reach,std::min(reach,2.62f),corner*closeCorner);
    // Sit at the press rail in the open, lifting over the corner
    // cushions as the fighters close on a post.
    float rise=std::min(2.87f,1.07f+distance*.192f+corner*1.13f);
    V eye=middle+toward*reach+up*rise;
    V target=middle+up*(1.055f+distance*.008f);
    float depth=len(eye-target);
    float faceDepth=depth-(middle.z+1.94f-target.z)*(eye.z-target.z)/depth;
    float frame=distance*.364f/depth;
    float fit=(spread*.5f+.34f)/(std::max(1.2f,aspect)*faceDepth);
    float fightFov=std::max(40.f,2*std::atan(std::max(frame,fit))*180/pi);
    if(active==Page::Verdict){
        auto& winner=bout.fighter[std::max(bout.winner,0)];
        float k=smooth((age-.24f)/1.56f);
        V side=winner.forward();
        eye=mix(eye,winner.pos+toward*1.43f+side*1.54f+up*1.52f,k);
        target=mix(target,winner.pos+up*1.472f+cross(side,up)*.16f,k);
    }
    if(prefs.shake&&active==Page::Ring){
        float shake=sq(bout.shake)*.045f;
        eye+=V{std::cos(117*t),std::sin(93*t),std::sin(127*t)}*shake;
        target+=V{std::cos(119*t),std::sin(87*t),std::cos(115*t)}*(shake*.46f);
    }
    camera={eye,target,active==Page::Verdict?39.2f:fightFov};
}
void Game::renderPeople(){
    const Page active=scenePage();
    auto prepare=[this](Pose& p,Skeleton& capture){
        if(captures.sample(p,capture))p.captured=&capture;
        if(p.variant==0 && p.kind==Kind::Fighter){
            leadVisible=true;
            p.headFrame=&leadFrame;p.hideHead=useLeadFace;
            leadMove=p.move;leadPhase=p.t;leadTime=p.time;
            leadFatigue=p.fatigue;leadFlash=p.flash;
        }
        FaceTake& track=faces[std::clamp(p.variant,0,8)];
        track.visible=true;track.move=p.move;track.phase=p.t;
        track.fatigue=p.fatigue;track.time=p.time;track.impact=p.flash;
        p.hideHead|=track.external;
        p.headFrame=&track.frame;
        p.nativeArms=track.externalArms&&p.kind==Kind::Fighter;
        return p.nativeArms?&track.joints:nullptr;
    };
    auto add=[&](Pose p){
        Skeleton capture{};
        Skeleton* joints=prepare(p,capture);
        drawActor(motion,p,joints);
        if(p.variant==0)leadFrame=*p.headFrame;
    };
    if(active==Page::Ring || active==Page::Break || active==Page::Verdict ||active==Page::Walkout||active==Page::Receipt) {
        std::array<Pose,2> pair{};
        for(int i=0;i<2;i++){
            auto& f=bout.fighter[i];
            Pose& p=pair[i];p.pos=f.pos;p.variant=f.actor;p.angle=f.angle;p.fighting=true;p.move=f.move;
            p.time=bout.actionTime+i*.57f;p.fatigue=clamp(1-f.gas/f.maxGas+.31f*(1-f.hp/f.maxHp));
            p.t=f.duration>0?f.phase():f.step;p.lean=dot(f.drift,right(f.angle))*.34f;
            p.flash=f.glow*2.5f;p.speed=f.speed;
            if(p.move==Move::Evade)p.lean=dot(right(p.angle),f.dash);
            if(active==Page::Walkout){p.time=sceneAge();p.move=i==0?Move::Intro:Move::Taunt;p.t=clamp(sceneAge()/3.6f);}
            if(active==Page::Verdict || active==Page::Receipt){
                p.t=clamp((active==Page::Receipt?3:age)/std::max(.1f,f.duration));
                p.time=sceneTime;
            }
            if(active==Page::Break){p.move=Move::Breathe;p.time=sceneTime;}
            p.detail=len(camera.eye-p.pos)>6.2f?1:2;
        }
        if(active==Page::Ring){
            Skeleton samples[2]{};
            std::array<Skeleton*,2> joints{};
            std::array<float,2> elapsed{};
            for(int i=0;i<2;++i){
                Pose& pose=pair[i];
                FaceTake& track=faces[std::clamp(pose.variant,0,8)];
                elapsed[i]=track.move==pose.move&&pose.t>=track.phase?pose.time-track.time:-1;
                prepare(pose,samples[i]);
                // Hold the intercepted glove through the freeze on a guard
                // break, then blend the block into the stagger.
                const auto& f=bout.fighter[i];
                if(f.move==Move::Stagger&&f.blockLock>.80f){
                    Pose guard=pose;
                    guard.move=Move::Guard;guard.t=f.step;
                    if(captures.sample(guard,samples[i])){
                        pose.captured=&samples[i];
                        pose.captureMix=guard.captureMix*(1-smooth(f.time/.09f));
                    }
                    if(f.time==0){pose.move=Move::Guard;pose.t=f.step;}
                }
                joints[i]=&track.joints;
            }
            drawExchange(motion,pair,joints,elapsed);
            leadFrame=*pair[0].headFrame;
        }else for(auto& p:pair)add(p);
        for(auto& drop:bout.drops)if(drop.life>0&&active==Page::Ring){
            V end=drop.pos+drop.vel*.0055f;
            motion.line(drop.pos,end,drop.r*clamp(drop.life*12),{drop.tint,.48f,.89f,Surface::Water},3);
        }
        return;
    }
    Pose hero{};hero.pos=walking;hero.angle=heading;hero.time=sceneTime;
    hero.speed=clamp(len(velocity)/4.6f);hero.t=stride;
    if(hero.speed>.03f)hero.move=hero.speed>.73f?Move::Run:Move::Walk;
    if(outside){
        hero.pos.z=streetHeight(walking,.18f);
        hero.ground=streetHeight;
        hero.treads=&treads;
        add(hero);districtPeople();
        if(visit().place==Place::Lookout){
            const auto& rail=landmark(Place::Lookout);
            if(len2(rail.npc-walking)<17*17&&len2(rail.npc-walking)>.23f){
                Pose ren{};ren.pos=rail.npc;ren.variant=1;ren.detail=1;
                ren.angle=len(walking-rail.npc)<3.f?yaw(walking-rail.npc):yaw(-rail.outward);
                ren.time=sceneTime;ren.move=Move::Breathe;ren.t=cycle(sceneTime*.39f);
                add(ren);
            }
        }
        return;
    }
    if(active==Page::AfterBell||active==Page::Epilogue){
        if(active==Page::AfterBell&&story==0&&finishBranch()!=0)return;
        add(lastActor(0));
        add(lastActor(lastPartner()));
        if(finishBranch()==0){add(lastActor(2));add(lastActor(3));}
        return;
    }
    if(inDialogue()){
        Pose partner;
        positionCast(hero,partner);
        if(active==Page::Morning||story!=1)add(hero);
        if(active==Page::Morning||story==2)add(partner);
        return;
    }
    bool classView=active==Page::ClassSelect||active==Page::Grade||active==Page::Lesson;
    if(classView){
        auto pos=stations[selectedPupil];float direction=pos.x>0?1.f:-1.f;
        hero.pos=pos-V{direction*.87f,0,0};hero.angle=direction*pi*.5f;
        hero.move=Move::Coach;hero.t=cycle(sceneTime*.67f);
        if(active==Page::Lesson){hero.fighting=true;hero.move=drill.contact>0?drill.action:Move::Guard;hero.t=clamp(1-drill.contact/.38f);}
    }
    if(active!=Page::Card&&active!=Page::Desk)add(hero);
    for(int i=0;i<3;++i){
        Pose q{};q.pos=trainee(i);q.variant=i+1;q.time=sceneTime+i*3.27f;
        q.detail=len(camera.eye-q.pos)<3.6f?2:1;
        q.angle=yaw(100.f*unit((-q.pos).xy())+V{0,-33,0});
        q.t=cycle(q.time*.53f);
        if(classView&&selectedPupil==i){
            q.angle=yaw(hero.pos-q.pos);q.fighting=active==Page::Lesson;
            q.move=q.fighting?(drill.contact>.08f?Move::Guard:Move::Rest):active==Page::Grade&&drill.stars>1?Move::Taunt:Move::Rest;
        }else if(len(q.pos-hero.pos)<2.1f)q.angle=yaw(hero.pos-q.pos);
        else if(!career.taughtToday(i)) {
            q.angle=i==2?pi*.5f:-pi*.5f;q.fighting=true;
            q.move=i==0?Move::Jab:i==1?Move::Evade:Move::Guard;q.t=clamp((cycle(q.time*.71f)-.24f)/.49f);
        }
        if(dot(q.pos-camera.eye,unit(camera.target-camera.eye))>-.4f)add(q);
    }
}
void Game::drawScene(float ratio){
    for(auto& track:faces)track.visible=false;
    aspect=ratio;motion.clear();leadVisible=false;if(!worldLive)return;
    makeView();
    if(motion.v.capacity()<95000)motion.reserve(105000);
    bool ring=scenePage()==Page::Ring||scenePage()==Page::Verdict||scenePage()==Page::Break||scenePage()==Page::Walkout||scenePage()==Page::Receipt;
    if(outside)street.block.animate(motion,street.elapsed,camera.eye);
    else hall.animate(motion,sceneTime,camera.eye,ring?bout.reaction:0,ring);
    renderPeople();
}
}
