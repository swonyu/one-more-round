#include "RoundGame.h"
#include <cstring>
namespace siraj {
namespace {
const char* opening[]={
    "I opened Tideway at five every morning. On Monday, the landlord beat me to it.",
    "He wanted three hundred and forty thousand yen by Sunday. I had thirty-two thousand in the drawer.",
    "I called to put my name on the card. The promoter went quiet. Then he asked if I'd seen Ren's name on it."
};
float loop(float t){return t-std::floor(t);}
float breath(float t){return std::sin(t*1.17f)*.0051f+.0024f*std::sin(t*1.79f);}
}
const char* Game::subtitle()const{
    if(scenePage()==Page::AfterBell)return lastLine();
    if(scenePage()==Page::Opening)return opening[std::clamp(story,0,2)];
    return story==0?contract().line:contract().response;
}
int Game::speaker()const{
    if(scenePage()==Page::AfterBell)return story==0?-1:story==1?lastPartner():0;
    if(scenePage()!=Page::Morning)return -1;
    return story==0?morningCast():0;
}
float Game::shotDuration()const{
    // Allow a longer read on the large text setting. Square or J holds
    // the subtitle for any length of time while the actors keep breathing.
    float n=float(std::strlen(subtitle()));
    return clamp(1.37f+n*(prefs.hud?.084f:.064f),4.62f,11.44f);
}
float Game::jawWeight()const{
    if(speaker()<0)return 0;
    float t=sceneAge()-.32f;
    const char* words=subtitle();
    auto count=std::strlen(words);
    float length=std::min(shotDuration()-.85f,1.03f+.0531f*float(count));
    if(t<=0||t>=length||count==0)return 0;
    // An understated mouth performance, timed to the dialogue text. The
    // rehearsal has no recorded lines, so do not stretch the last syllable.
    auto aperture=[](char c){
        if(c>='A'&&c<='Z')c=char(c+32);
        if(c=='a'||c=='o')return .147f;
        if(c=='e'||c=='i'||c=='u')return .096f;
        if((c>='a'&&c<='z')&&c!='m'&&c!='b'&&c!='p')return .044f;
        return .002f;
    };
    float u=t/length*(count-1);
    int a=int(u),b=std::min(a+1,int(count)-1);
    auto smoothVowel=[&](int j){
        return .65f*aperture(words[j])+.175f*(aperture(words[std::max(j-1,0)])+
            aperture(words[std::min(j+1,int(count)-1)]));
    };
    return mix(smoothVowel(a),smoothVowel(b),smooth(u-a))*smooth(t*7)*smooth((length-t)*6.2f);
}
void Game::positionCast(Pose& lead,Pose& partner)const{
    const float t=sceneAge();
    lead=Pose{};lead.time=sceneTime;lead.variant=0;lead.detail=2;
    partner=Pose{};partner.variant=1;partner.time=sceneTime+1.11f;partner.detail=2;
    if(scenePage()==Page::Opening){
        lead.pos={-.88f,-5.75f,0};lead.angle=pi-.24f;
        // Finish the last pull once, even if the player holds this line.
        // Breathing continues, but the free end stays tucked under the wrap.
        const float phase=clamp(t/shotDuration());
        const float slack=1.f-smooth(clamp((phase-.63f)/.37f));
        lead.move=Move::Intro;lead.t=.265f+.46f*smooth(phase)+slack*.013f*std::sin(1.6f*t);
        if(story!=2)return;
        // A two-beat combination and the half-beat wait that precedes the
        // returning left. The same rhythm comes back in Ren's final.
        partner.pos={-4.91f,-5.65f,0};partner.angle=pi*.5f-.19f;
        lead.pos={-3.74f,-5.51f,0};lead.angle=yaw(partner.pos-lead.pos);
        partner.angle=yaw(lead.pos-partner.pos);
        lead.move=Move::Coach;lead.t=loop(sceneTime*.61f);
        partner.fighting=true;
        float phrase=std::fmod(t+.56f,3.58f);
        if(phrase<.42f){partner.move=Move::Jab;partner.t=phrase/.42f;}
        else if(phrase<.98f){partner.move=Move::Cross;partner.t=(phrase-.42f)/.56f;}
        else if(phrase>1.54f&&phrase<1.99f){partner.move=Move::Jab;partner.t=(phrase-1.54f)/.45f;}
        else{partner.move=Move::Guard;partner.t=loop(t);}
        return;
    }
    lead.pos={1.11f,-6.32f,0};
    partner.pos={-.38f,-6.11f,0};partner.variant=morningCast();
    lead.angle=yaw(partner.pos-lead.pos)-.17f;
    partner.angle=yaw(lead.pos-partner.pos)+.12f;
    lead.move=Move::Rest;partner.move=Move::Rest;
    lead.t=loop(.23f*sceneTime);partner.t=loop(.27f*sceneTime+.37f);
}
View Game::shot()const{
    Pose lead,partner;
    positionCast(lead,partner);
    const float t=sceneAge(),k=smooth(t/shotDuration()),sway=breath(sceneTime);
    if(scenePage()==Page::Opening){
        if(story==0){
            // Keep both wrists above the first subtitle. Ease down for
            // the tuck, then rise with the chin before the cut to the desk.
            // Large text adds a second line at the bottom of the shot.
            const float tuck=std::exp(-sq(k-.77f)/.016f);
            const float extra=prefs.hud ? 1.f : 0.f;
            V eye=lead.pos+local({-1.38f+.268f*k,1.428f-.236f*k,1.390f+sway+.171f*k},lead.angle);
            V target=lead.pos+local({.179f,.179f,1.282f+.055f*k-.087f*tuck-.051f*extra},lead.angle);
            return {eye,target,36.1f+5.71f*k+4.13f*extra};
        }
        if(story==1){
            // The actual invoice and its overdue stamp sit on the gym desk.
            V target{7.312f,-5.02f+.07f*(1-k),.817f};
            V eye=target+V{-.382f+.073f*k,.11f-.105f*k,.453f-.097f*k+sway*.2f};
            return {eye,target,37};
        }
        V middle=mix(partner.pos,lead.pos,.43f);
        V eye=middle+V{1.332f-.82f*k,-2.504f+.32f*k,1.514f+sway};
        return {eye,middle+V{-.043f,.066f,1.235f},34};
    }
    const float targetHeight=morningCast()==2?1.482f:morningCast()==3?1.57f:1.562f;
    // Two matching eyelines. Keep the camera on the door side of both actors.
    // The foreground shoulder changes sides when the speaker changes.
    if(story==0){
        V eye=lead.pos+V{-.107f-.245f*k,-.699f-.083f*k,1.625f+sway};
        V focus=partner.pos+V{.112f,-.071f,targetHeight-.031f};
        return {eye,focus,33.4f-2.4f*k};
    }
    V eye=partner.pos+V{.017f+.265f*k,-.874f+.125f*k,targetHeight+.08f+sway};
    V focus=lead.pos+V{-.123f,-.053f,1.57f};
    return {eye,focus,33.f-2.5f*k};
}
} // namespace siraj
