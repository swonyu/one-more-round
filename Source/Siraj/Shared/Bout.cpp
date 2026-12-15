#include "RoundGame.h"
namespace siraj {
namespace {
struct Technique {
    float length,damage,gas,stun,extension,closing,knock,breakCost;
};
constexpr Technique action[]={
    {.325f, 6.2f, 7, .128f,.936f,.16f,.06f,8},
    {.473f,10.5f,13, .196f,1.087f,.27f,.15f,13},
    {.485f,13.1f,15, .226f,.85f,.13f,.17f,20},
    {.715f,14.0f,21, .244f,1.38f,.14f,.41f,18},
    {.852f,23.0f,25, .337f,1.195f,.44f,.52f,39}
};
constexpr int strings[9][6]={
    {0,1,0,3,0,2}, {0,1,3,0,2,1}, {3,0,3,2,0,1}, {0,1,2,0,1,3},
    {1,2,0,2,1,1}, {3,0,3,1,3,0}, {0,2,1,3,1,0}, {0,0,2,1,3,1}, {1,0,3,2,0,1}
};
float lower(float& timer,float dt){return timer=std::max(0.f,timer-dt);}
float difficulty(int level,float story,float club,float champion){return level==0?story:level==1?club:champion;}
V bound(V p){return {clamp(p.x,-3.52f,3.52f),clamp(p.y,-3.52f,3.52f),matZ};}
}
void Game::challenge(bool retry){
    buildWorld(arena());
    bout={};bout.practice=trainingMode&&exhibition;
    Exchange& p=bout.fighter[0];Exchange& npc=bout.fighter[1];
    p.actor=0;npc.actor=foe();
    p.maxHp=athletes[0].hp+(!exhibition?career.skill(2)*3:0);
    p.maxGas=100+(!exhibition?career.skill(1)*3+((career.bought&4)?12:0):0);
    p.focus=(!exhibition&&(career.bought&4))?20.f:0;
    if(!exhibition){
        if(career.helped(day()))p.focus+=15;
        if(career.ran(day()))p.maxGas+=8;
    }
    npc.maxHp=athletes[npc.actor].hp*difficulty(prefs.difficulty,.83f,1,1.1f);
    for(int i=0;i<2;++i){
        auto& f=bout.fighter[i];f.hp=f.trail=f.maxHp;f.gas=f.maxGas;
        f.pos=V{i?1.68f:-1.68f,i?.18f:-.18f,matZ};f.angle=yaw(-f.pos.xy());f.play(Move::Intro,3.65f);
    }
    if(!exhibition){
        for(int j=0;j<3;++j)bout.echo[j]=career.taught[j];
        ++career.attempts;checkpoint();
    }
    if(retry){
        if(bout.practice)frozenAge=0;
        beginRound(true);
    }
    else {switchTo(Page::Walkout);sound(Sound::Applause,.78f);sound(Sound::PageTurn,.63f);}
}
void Game::beginRound(bool first){
    if(!first)++bout.round;
    for(int i=0;i<2;++i){
        auto& f=bout.fighter[i];
        if(!first){
            float restoreHP=(i==0&&!exhibition&&(career.bought&2))?20.f:10.f;
            f.hp=std::min(f.maxHp,f.hp+restoreHP);
        }
        f.trail=f.hp;f.gas=f.maxGas;f.drift={};f.impulse={};f.dash={};
        f.play(Move::Rest,0);f.sequence=0;f.plan=-1;f.decision=.28f;f.hesitation=.55f;f.side=rng.integer(2)?1:-1;
        f.guarding=false;f.invulnerable=f.exposed=f.recover=f.push=f.counter=f.cooldown=f.brace=0;
        f.chainTimer=0;f.chains=0;f.buffer=-1;f.blockLock=0;f.parry=0;
        f.pos=V{i?1.6f:-1.6f,i?.14f:-.14f,matZ};f.angle=yaw(-f.pos.xy());f.speed=0;
        bout.points[i]=0;bout.periodStart[i]=f.hp;
    }
    for(auto& particle:bout.drops)particle.life=0;
    bout.remaining=75;bout.freeze=0;bout.slow=0;bout.shake=0;bout.pulse=0;bout.clock=0;
    bout.announce=1.15f;bout.headline=bout.practice?"PRACTICE":"ROUND "+std::to_string(bout.round);
    switchTo(Page::Ring);sound(Sound::OpeningBell,.84f);
}
void Game::decide(int i,Controls& controls){
    Exchange& f=bout.fighter[i];Exchange& player=bout.fighter[1-i];
    const int id=f.actor;const auto& fighter=athletes[id];
    float mult=difficulty(prefs.difficulty,.75f,1.f,1.155f)*fighter.pace;
    V vector=player.pos-f.pos;
    const float dist=len(vector);
    const V forward=unit(vector);
    V tangent=cross(forward,up);
    if(bout.practice){
        f.plan=-1;f.mind=0;
        if(pattern==Practice::Free||f.busy())return;
        lower(f.hesitation,step);
        const bool pair=pattern==Practice::OneTwo;
        const int type=pair?f.beat:int(pattern)-int(Practice::Jab);
        const auto& move=action[type];
        // Walk into range before committing. The player can still move or interrupt.
        const float reach=move.extension+move.closing+.06f;
        const float gap=dist-reach;
        if(gap>0||(gap<-.18f&&f.hesitation>.2f)){
            V walk=forward*(gap>0?clamp(gap*2.4f,.32f,.86f):-.47f);
            controls.axisX=walk.x;controls.axisY=walk.y;
        }else if(f.hesitation<=0&&f.gas>=move.gas){
            controls.pressed|=techniques[type];
            if(pair)f.beat=1-f.beat;
            f.hesitation=pair&&type==0?.15f:1.f;
        }
        return;
    }
    lower(f.decision,step);lower(f.hesitation,step);lower(f.runClock,step);lower(f.brace,step);
    if(f.busy())return;
    bool hasRange=id==5||id==2;
    if(id==1&&bout.echo[2]>bout.echo[0]+1)hasRange=true;
    const bool pro=id==8||id==1;
    const float fatigue=f.gas/f.maxGas;
    float ideal=hasRange?1.65f:(id==7||id==4?1.04f:1.25f);
    if(f.decision<=0){
        f.decision=rng.real(.132f,.255f)/mult;
        // Only react to information that has already appeared on screen.
        const int known=player.technique;
        const float reaction=difficulty(prefs.difficulty,.205f,.136f,.072f);
        bool alert=player.attack()&&player.time>reaction&&player.phase()<.60f&&dist<2.34f;
        float seen=known>=0?clamp(player.preference[known]*.033f,0,.24f):0;
        float guard=fighter.guard+(pro?seen:0.f);
        float evade=fighter.avoid*(player.repeat>=2&&pro?1.6f:1.f);
        if(id==1){guard+=.014f*bout.echo[1];evade+=.009f*bout.echo[1];}
        if(alert&&f.blockLock<=0&&rng.real()<clamp((guard+evade)*difficulty(prefs.difficulty,.60f,1.f,1.26f),0,.91f)){
            if(f.cooldown<=0&&f.gas>25&&rng.real()<evade*1.89f){
                controls.pressed|=Slip;V go=tangent*float(f.side)-forward*.32f;
                controls.axisX=go.x;controls.axisY=go.y;f.hesitation=.32f;return;
            }
            f.brace=rng.real(.23f,.44f);f.hesitation=.10f;
        }
        if(fatigue<.20f){f.mind=-1;f.hesitation=.35f;f.sequence=0;}
        else if(f.hesitation<=0 && f.brace<=0) {
            if(f.sequence<=0) {
                f.sequence=1+(rng.real()<(id==7?.82f:.52f))+(pro&&rng.real()<.42f);
                if(id==1&&bout.echo[0]>2&&rng.real()<.52f)++f.sequence;
                if(prefs.difficulty==0)f.sequence=std::min(2,f.sequence);
                f.side=rng.integer(2)?1:-1;
            }
            int type=strings[id][f.beat%6];
            if(id==1){
                int choice=rng.integer(3+bout.echo[0]+bout.echo[1]+bout.echo[2]);
                if(choice<bout.echo[0]){type=f.beat%3==0?0:f.beat%3==1?1:2;f.spotted=1;}
                else if(choice<bout.echo[0]+bout.echo[1]){type=player.attack()?2:1;f.spotted=2;}
                else if(choice<bout.echo[0]+bout.echo[1]+bout.echo[2]){type=3;f.spotted=3;}
                else f.spotted=0;
            }
            if(dist>1.69f && dist<2.04f && (hasRange||rng.real()<.16f))type=3;
            if(f.focus>=50 && (player.guarding||player.exposed>0||rng.real()<.46f))type=4;
            if(f.counter>0&&dist<1.72f)type=1;
            if(f.gas<action[type].gas)type=0;
            float reach=action[type].extension+action[type].closing+.12f;
            if(dist<reach&&f.gas>=action[type].gas){
                controls.pressed|=techniques[type];++f.beat;--f.sequence;
                if(f.sequence==0) {
                    f.hesitation=rng.real(.56f,1.05f)/mult;
                    if(prefs.difficulty==0)f.hesitation+=.36f;
                    f.mind=-.67f;f.runClock=f.hesitation;
                }else f.hesitation=action[type].length*.74f;
                f.decision=.12f/mult;return;
            }
            f.mind=1;
            ideal=std::min(ideal,reach-.16f);
        }else if(f.runClock<=0)f.mind=.06f;
        if(id==6&&player.attack()&&rng.real()<.46f&&dist<1.8f)f.brace=.36f;
    }
    float close=clamp((dist-ideal)*1.9f,-.81f,1);
    if(f.mind<0&&dist<2.11f)close=std::min(close,f.mind);
    else if(f.mind>0&&dist>1.05f)close=std::max(close,.77f);
    if(f.brace>0) {controls.held|=Cover;close=std::min(close,.08f);}
    float sidestep=dist>2.35f?.12f:id==7?.20f:.405f;
    V dir=forward*close+tangent*(f.side*sidestep);
    if(std::abs(f.pos.x)>2.99f||std::abs(f.pos.y)>2.99f)dir+=unit(-f.pos.xy())*.56f;
    controls.axisX=dir.x;controls.axisY=dir.y;
}
void Game::strike(int i,int type){
    Exchange& f=bout.fighter[i];const auto& move=action[type];
    if(f.gas<move.gas || (type==4&&f.focus<50)) {
        if(i==0&&prefs.hints&&toastTime<=0)notify(type==4&&f.focus<50?"Drive needs 50 focus":"Let your stamina recover",.86f);
        f.buffer=-1;return;
    }
    f.gas-=move.gas;if(type==4)f.focus-=50;
    f.guarding=false;f.recover=.36f;f.angle=yaw(bout.fighter[1-i].pos-f.pos);
    float rate=i==1?difficulty(prefs.difficulty,1.32f,1.12f,.99f)/std::sqrt(athletes[f.actor].pace):1;
    if(f.counter>0)rate*=.89f;
    f.play(Move(int(Move::Jab)+type),move.length*rate,type);
    ++f.thrown;f.buffer=-1;f.repeat=f.lastStrike==type?f.repeat+1:0;f.lastStrike=type;
    for(int j=0;j<5;++j)f.preference[j]=j==type?std::min(f.preference[j]+2,12):std::max(0,f.preference[j]-1);
    emit(Sound::Air,f.pos+up*1.32f,type>=3?.64f:.41f,rng.real(.91f,1.08f));
    if(type>=2)emit(Sound::Grunt,f.pos+up*1.5f,.37f,rng.real(.90f,1.06f));
}
} // namespace siraj
namespace siraj {
void Game::animateFighter(int i,const Controls& input,float dt){
    Exchange& f=bout.fighter[i];const auto& enemy=bout.fighter[1-i];
    V d=enemy.pos-f.pos;V forward=unit(d);V stick=input.travel();
    if(i==0){
        // Left and right follow the projected line through both corners.
        stick=forward*stick.x+cross(up,forward)*stick.y;
    }
    lower(f.glow,dt);lower(f.blockLock,dt);lower(f.invulnerable,dt);lower(f.push,dt);
    lower(f.cooldown,dt);lower(f.recover,dt);lower(f.exposed,dt);lower(f.parry,dt);
    lower(f.counter,dt);lower(f.bufferLeft,dt);
    if(f.bufferLeft<=0)f.buffer=-1;
    if(lower(f.chainTimer,dt)<=0)f.chains=0;
    if(f.glow<=0)f.trail=approach(f.trail,f.hp,45*dt);
    f.time+=dt;
    if(f.busy() && f.time>=f.duration && f.move!=Move::Down){
        if(f.attack()&&!f.clean)f.exposed=.10f;
        f.play(Move::Rest,0);
    }
    if(!f.busy() || (f.attack()&&f.phase()<.22f))f.angle=turn(f.angle,yaw(d),1.f-std::exp(-22*dt));
    for(int j=0;j<5;++j)if(input.tap(techniques[j])){
        f.buffer=j;f.bufferLeft=.165f;break;
    }
    if(input.tap(Slip)){f.buffer=5;f.bufferLeft=.15f;}
    bool cancel=f.attack()&&f.contact&&f.phase()>(f.clean?.665f:.855f)&&f.technique<4;
    if(f.buffer>=0 && (!f.busy()||cancel)){
        if(f.buffer==5){
            if(f.cooldown<=0&&f.gas>=16) {
                f.play(Move::Evade,.396f);f.dash=len2(stick)>.11f?unit(stick):-forward;
                f.invulnerable=.232f;f.cooldown=.72f;f.gas-=16;f.recover=.42f;f.guarding=false;
                f.buffer=-1;emit(Sound::Cloth,f.pos+up,.68f,rng.real(.9f,1.05f));
            }
        }else strike(i,f.buffer);
    }
    bool guard=input.down(Cover)&&!f.busy()&&f.blockLock<=0&&f.gas>1;
    if(guard&&!f.guarding)f.parry=.105f;
    f.guarding=guard;
    if(!f.busy()){
        f.move=guard?Move::Guard:len2(stick)>.025f?Move::Walk:Move::Rest;
        if(f.recover<=0)f.gas=std::min(f.maxGas,f.gas+dt*(guard?9.f:24.f));
        float speed=i==0?2.63f:2.41f*athletes[f.actor].pace*difficulty(prefs.difficulty,.80f,1.f,1.12f);
        if(guard)speed*=.53f;
        if(f.gas<12)speed*=.72f;
        if(dot(stick,forward)<-.15f)speed*=.81f;
        f.drift=mix(f.drift,stick*speed,1.f-std::exp(-dt*22));
    }else f.drift*=std::exp(-dt*30);
    V change=(f.drift+f.impulse)*dt;f.impulse*=std::exp(-dt*17);
    auto phaseDelta=[&](float to){
        float phase=f.phase();
        return smooth(phase/to)-smooth((phase-dt/std::max(f.duration,dt))/to);
    };
    if(f.attack()){
        float shift=action[f.technique].closing;
        if(i==1&&f.actor==1&&!exhibition&&f.spotted==3)shift+=.045f;
        change+=f.forward()*shift*phaseDelta(contactPhases[f.technique]);
    }else if(f.move==Move::Evade){
        change+=f.dash*(1.06f*phaseDelta(.91f));
    }
    f.pos=bound(f.pos+change);
    f.speed=clamp(len(f.drift)/2.74f);
    f.step+=len(f.drift)*dt/1.19f;if(f.step>1)f.step-=1;
    f.stepTime+=len(f.drift)*dt;
    if(f.stepTime>=.596f&&f.speed>.31f){f.stepTime=0;emit(Sound::Step,f.pos,.34f,rng.real(.83f,1.1f));}
}
void Game::particles(V pos,V push,bool sweat,int count){
    for(int j=0;j<count;++j){
        auto& p=bout.drops[bout.dropNext++%int(bout.drops.size())];
        p.pos=pos+V{rng.real(-.05f,.05f),rng.real(-.06f,.06f),rng.real(-.06f,.055f)};
        p.vel=push*rng.real(1.2f,2.9f)+V{rng.real(-1.1f,1.1f),rng.real(-.93f,.93f),rng.real(-.62f,1.7f)};
        p.life=p.start=rng.real(.105f,.38f);p.r=rng.real(.0015f,.0043f);
        p.tint=sweat?rgb(0xaddde0):rgb(0xf7dcb4);
    }
}
void Game::impact(int i,int type){
    auto& f=bout.fighter[i];auto& opp=bout.fighter[1-i];
    const auto& move=action[type];f.contact=true;
    V vector=opp.pos-f.pos;V forward=f.forward();float distance=len(vector);
    float extension=move.extension;
    if(!captures.clips[4].samples)extension=moveReach[type];
    float gap=distance-extension-.228f;
    const bool correct=dot(unit(vector),forward)>(type==2?.18f:.68f);
    if(opp.invulnerable>0&&gap<.47f){
        opp.focus=std::min(100.f,opp.focus+21);opp.counter=.71f;opp.clean=true;++opp.slips;
        f.exposed=.57f;bout.slow=.115f;bout.reaction=.74f;
        emit(Sound::Air,opp.pos+up*1.48f,.87f,.67f);
        if(i==1){bout.announce=.64f;bout.headline="PERFECT SLIP";sound(Sound::Chime,.53f,1.07f);}
        return;
    }
    if(gap>0 || !correct || opp.invulnerable>0 || opp.hp<=0){
        f.exposed=std::max(f.exposed,.29f);return;
    }
    const bool covered=opp.guarding&&dot(opp.forward(),-unit(vector))>.04f;
    const bool perfect=covered&&opp.parry>0&&type!=4;
    bool crack=covered&&!perfect&&opp.gas<=move.breakCost;
    const bool blocked=covered&&!crack;
    const bool counter=opp.exposed>0||f.counter>0||(opp.attack()&&opp.phase()<.35f);
    const bool peak=type==4||counter||crack;
    float scale=i==0?(1.f+(exhibition?0.f:.034f*career.skill(0))):athletes[f.actor].power*difficulty(prefs.difficulty,.70f,1.f,1.21f);
    if(i==1&&f.actor==1&&!exhibition)scale+=.006f*bout.echo[0];
    if(f.repeat>2)scale*=std::max(.64f,1.f-f.repeat*.085f);
    float damage=move.damage*scale*(counter?1.31f:1.f);
    if(covered) {
        opp.gas=std::max(0.f,opp.gas-(perfect?2:move.breakCost));opp.recover=.35f;
        if(blocked){damage*=perfect?0.f:(type==4?.32f:.065f);++opp.guards;}
        if(perfect){opp.focus=std::min(100.f,opp.focus+14);opp.counter=.44f;f.exposed=.45f;}
        else if(crack){opp.blockLock=.89f;opp.exposed=.82f;opp.guarding=false;}
    }
    V place=opp.pos-forward*.17f+up*(type==4?1.31f:type==3?1.50f:1.49f);
    opp.impulse+=forward*(move.knock*(blocked?9.f:16.f));
    f.impulse-=forward*(type==3?1.37f:.72f);
    if(!blocked){
        ++f.landed;f.clean=true;f.counter=0;opp.chains=0;opp.glow=.16f;
        f.chainTimer=1.05f;++f.chains;f.best=std::max(f.best,f.chains);
        f.focus=std::min(100.f,f.focus+(type==4?0.f:counter?17.f:9.f));
        opp.focus=std::min(100.f,opp.focus+5);
        opp.recover=.25f;
        float damageLock=move.stun*(counter?1.17f:1.f);
        bool resist=opp.technique==4&&opp.phase()>.32f&&type!=4&&!crack;
        bool late=opp.attack()&&!opp.contact&&opp.phase()>=contactPhases[opp.technique]-.0001f;
        if(!resist&&!late){
            opp.play(crack||peak?Move::Stagger:Move::Hit,crack?.58f:damageLock);
            opp.guarding=false;
        }
        bout.points[i]+=damage+(counter?2:0);
        if(crack||type==4)++f.stuns;
        particles(place,forward,true,peak?34:13);
    }else{
        bout.points[1-i]+=perfect?2.3f:.34f;
        particles(place,forward,false,5);
    }
    opp.hp=std::max(0.f,opp.hp-damage);
    if(bout.practice&&opp.hp<=.001f){
        opp.hp=opp.trail=opp.maxHp;
        if(pattern==Practice::Free)opp.pos=bound(f.pos+forward*1.56f);
        else bout.fighter[1].hesitation=1.15f;
        opp.play(Move::Rest,0);
    }
    bout.reaction=std::max(bout.reaction,peak?.96f:blocked?.25f:.58f);
    bout.freeze=std::max(bout.freeze,blocked?.026f:peak?.078f:.043f);bout.shake=blocked?.21f:peak?1.f:.47f;
    bout.lastImpact=i;bout.pulse=.21f;
    emit(blocked?Sound::Guard:type==3?Sound::Kick:peak?Sound::Counter:type==0?Sound::Glove:Sound::Blow,place,peak?.93f:.84f,rng.real(.93f,1.075f));
    if(!blocked&&peak)emit(Sound::Grunt,opp.pos+up*1.5f,.57f,.84f);
    if(peak&&!blocked)emit(Sound::Whoop,{rng.real(-3.5f,3.5f),5.7f,1.7f},.48f,1.f);
    if(peak||perfect) {
        bout.announce=.46f;
        bout.headline=crack?"GUARD BREAK":perfect?"PERFECT GUARD":counter?"COUNTER":"DRIVE";
    }
}
void Game::fight(const Controls& input){
    lower(bout.announce,step);lower(bout.shake,step*5.7f);lower(bout.pulse,step);
    lower(bout.reaction,step*.64f);
    if(bout.freeze>0) {
        lower(bout.freeze,step);
        auto& p=bout.fighter[0];
        for(int k=0;k<5;++k)if(input.tap(techniques[k])){p.buffer=k;p.bufferLeft=.19f;}
        if(input.tap(Slip)){p.buffer=5;p.bufferLeft=.15f;}
        return;
    }
    float dt=bout.slow>0?step*.39f:step;lower(bout.slow,step);
    bout.clock+=dt;
    if(bout.clock<Bout::opening)return;
    bout.actionTime+=dt;
    if(!bout.practice)bout.remaining=std::max(0.f,bout.remaining-dt);
    if(!bout.warned&&bout.remaining<=10){bout.warned=true;sound(Sound::Count,.76f);}
    Controls ai;decide(1,ai);
    animateFighter(0,input,dt);animateFighter(1,ai,dt);
    auto& p=bout.fighter[0];auto& o=bout.fighter[1];
    for(int pass=0;pass<3;++pass){
        V d=o.pos-p.pos;float span=len(d);
        if(span>=.729f)break;
        V separation=unit(d,{1,0,0})*(.73f-span)*.5f;
        p.pos=bound(p.pos-separation);o.pos=bound(o.pos+separation);
    }
    for(auto& drop:bout.drops)if(drop.life>0){
        drop.life-=dt;drop.vel.z-=9.81f*dt;drop.pos+=drop.vel*dt;
    }
    int due[2]={-1,-1};
    for(int i=0;i<2;++i){
        auto& f=bout.fighter[i];
        if(f.attack()&&!f.contact&&f.phase()>=contactPhases[f.technique])due[i]=f.technique;
    }
    for(int i=0;i<2;++i)if(due[i]!=-1)impact(i,due[i]);
    if(bout.practice) {
        if(p.gas<95)p.gas+=dt*7.2f;
        if(p.focus<55)p.focus+=dt*8.8f;
        return;
    }
    if(p.hp<=0||o.hp<=0){
        int winner=p.hp==o.hp?(bout.points[0]>=bout.points[1]?0:1):p.hp>0?0:1;
        conclude(winner,true);return;
    }
    if(bout.remaining<=0) {
        int judge=bout.points[0]==bout.points[1]?(p.hp/p.maxHp>=o.hp/o.maxHp?0:1):bout.points[0]>bout.points[1]?0:1;
        bout.judge=judge;
        for(int i=0;i<2;++i)bout.scores[i][bout.round-1]=bout.points[i];
        if(judge==0)++bout.playerRounds;else ++bout.opponentRounds;
        if(bout.playerRounds>=2||bout.opponentRounds>=2){conclude(bout.playerRounds>=2?0:1,false);return;}
        bout.warned=false;switchTo(Page::Break);sound(Sound::EndBell,.81f);
    }
}
void Game::conclude(int winner,bool knockout){
    bout.winner=winner;bout.knockout=knockout;bout.reaction=1;bout.announce=0;bout.shake=0;
    bout.fighter[winner].play(Move::Win,2.1f);
    bout.fighter[1-winner].play(knockout?Move::Down:Move::Breathe,1.17f);
    switchTo(Page::Verdict);sound(Sound::EndBell,.97f);sound(Sound::Applause,.88f);
}
} // namespace siraj
