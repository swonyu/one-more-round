#include "RoundGame.h"

namespace siraj {
namespace {
// Rows are the last decision crossed with the lease. Each insert is
// a physical object in the scene. The other two lines play in reverse angles.
struct LastMorning {
    const char* place;
    const char* first;
    const char* question;
    const char* reply;
    int partner;
};
constexpr LastMorning endings[]={
    {"BAYSIDE STATION","By the time I locked up, Ren had already chalked a ring under the railway.",
     "We waited for the first train. Figured you’d hear it from the gym.",
     "The next one takes forty seconds to pass. Show me that last round again.",1},
    {"ABOVE THE BAKERY","Two days after I handed back the keys, Aya found us a room above a bakery.",
     "You promised the baker the first round. You know he starts at four?",
     "I know. I’ve been buying his bread on the way to the gym for twelve years.",2},
    {"TIDEWAY GYM","Ren brought his belt in at six. He put it beside the shoes from his first lesson.",
     "I thought you threw these out when I went up a size.",
     "I kept them for the next kid. Nobody else had feet that small.",1},
    {"TIDEWAY GYM","The rent was paid. For the first time in twelve years, somebody opened up before I did.",
     "You can let me keep the spare key now, can’t you?",
     "Try the left pocket of your jacket. Where’s my tea?",1}
};
}
int Game::finishBranch()const {return int(career.paid())*2+int(finalWin());}
const char* Game::lastPlace()const {return endings[finishBranch()].place;}
const char* Game::lastLine()const {
    const auto& e=endings[finishBranch()];
    return story==0?e.first:story==1?e.question:e.reply;
}
int Game::lastPartner()const {return endings[finishBranch()].partner;}
void Game::finishSeason(bool replay){
    if(outside)leaveStreet();
    velocity={};heading=viewAngle=0;walking=entrance;
    story=0;holdDialogue=false;exhibition=false;trainingMode=false;
    hall.finish(finishBranch());
    if(career.paid()&&!trophy.v.empty())hall.fixed.append(trophy,{2.35f,-4.58f,0});
    ++worldVersion;worldLive=true;
    if(!replay){
        story=3;toastTime=0;switchTo(Page::Epilogue,2);return;
    }
    switchTo(Page::AfterBell);
    sound(finishBranch()==1?Sound::OpeningBell:Sound::Rattle,.45f);
}
V Game::lastMark(int id)const {
    V stage=career.paid()?V{0,-6.17f,0}:V{0,-.22f,0};
    if(id==0)return stage+V{.83f,-.02f};
    if(id==lastPartner())return stage+V{-.76f,.055f};
    return stage+(id==2?V{-1.347f,1.118f}:V{.574f,1.723f});
}
Pose Game::lastActor(int id)const {
    Pose p{};
    p.pos=lastMark(id);p.variant=id;p.time=sceneTime+.67f*id;p.detail=2;
    p.angle=yaw(lastMark(id?0:lastPartner())-p.pos)+(id==0?-.18f:.135f);
    p.move=Move::Rest;
    p.t=std::fmod(p.time*.238f+.15f*id,1.f);
    if(finishBranch()==0&&id>1){
        p.angle=yaw(V{0,-.3f}-p.pos);
        p.t=std::fmod(p.time*.185f+.21f*id,1.f);
    }
    return p;
}
View Game::lastShot()const {
    V coach=lastMark(0),student=lastMark(lastPartner());
    const float t=sceneAge(),k=smooth(t/shotDuration());
    const float lift=std::sin(t*1.38f)*.004f;
    if(scenePage()==Page::Epilogue){
        V center=mix(student,coach,.5f);
        // The record and menu entries occupy the left 38 percent.
        V eye=center+V{-.489f+.027f*std::sin(.37f*t),-2.502f,1.43f+lift};
        float lens=2.f*std::atan(.856f/std::max(1.2f,aspect))*180.f/pi;
        return {eye,center+V{-.71f,0,1.206f},std::max(47.f,lens)};
    }
    if(story==0){
        if(finishBranch()==3){
            V target{7.311f,-5.43f+.18f*k,.867f};
            return {target+V{-.60f+.07f*k,-.22f-.15f*k,.338f+lift},target,35.f};
        }
        if(finishBranch()==2){
            V target{4.38f,-8.06f,1.263f+.042f*k};
            return {target+V{.169f-.28f*k,1.04f-.15f*k,.179f+lift},target,33.f};
        }
        if(finishBranch()==1){
            V target{.81f-.22f*k,2.31f,1.62f+.11f*k};
            return {target+V{-.53f+.22f*k,-1.34f+.27f*k,.08f+lift},target,37.f};
        }
        return {{-2.13f+.46f*k,-3.92f,3.63f-.72f*k},
                {-.23f,-.09f,.32f+.43f*k},49.f};
    }
    const float h=lastPartner()==2?1.49f:1.57f;
    if(story==1)return {coach+V{-.24f-.178f*k,-.813f,1.611f+lift},
                         student+V{.16f,-.059f,h-.074f},36.5f-2.9f*k};
    return {student+V{.215f-.157f*k,-.88f+.10f*k,h+.075f+lift},
            coach+V{-.142f,-.046f,1.501f},35.f-1.5f*k};
}
} // namespace siraj
