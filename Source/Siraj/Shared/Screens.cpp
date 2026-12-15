#include "Design.h"
namespace siraj {
using namespace design;
void Press::frame(Game& g,int width,int height){
    viewport(width,height);begin();g.hotspots.clear();
    switch(g.page){
    case Page::Title:title(g);break;
    case Page::Opening:case Page::Morning:case Page::AfterBell:case Page::Epilogue:chapter(g);break;
    case Page::Gym:gym(g);break;
    case Page::District:case Page::Visit:case Page::Chart:district(g);break;
    case Page::Grade:case Page::Lesson:case Page::ClassSelect:coach(g);break;
    case Page::Walkout:case Page::Ring:case Page::Break:case Page::Verdict:ring(g);break;
    case Page::Receipt:case Page::Desk:case Page::Card:bill(g);break;
    case Page::Exhibition:case Page::Overwrite:case Page::Quit:front(g);break;
    case Page::Pause:case Page::Options:case Page::Credits:case Page::Guide:overlayMenu(g);break;
    }
    if(g.page!=Page::Title&&!g.paused()){
        if(g.saveFailed||g.savedTime>0){
            const bool bad=g.saveFailed;
            float a=bad?1:clamp(g.savedTime*3);
            float y=g.page==Page::Gym||g.page==Page::District||g.page==Page::Ring||g.page==Page::Break?228.f:
                g.page==Page::Chart?924.f:g.inDialogue()?116.f:64.f;
            const Text message=bad?"SAVE FAILED   IN MEMORY ONLY":"SAVED";
            float w=measure(message,F::Condensed,15,2);
            rect(1810-w-43,y-8,w+58,33,black.fade(.86f*a));
            rect(1810-w-27,y+3,9,9,(bad?red:ice).fade(a));
            type(message,1810,y,15,F::Condensed,chalk.fade(a),2,1);
        }
        if(g.toastTime>0&&!g.notice.empty()){
            float f=smooth(g.toastTime*5),size=cap(g,17);
            float w=std::min(1280.f,measure(g.notice,F::Body,size)+72);
            float y=(g.page==Page::Ring?786.f:748.f)+10*(1-f);
            slant(960-w*.5f,y,w,58,6,black.fade(.94f*f));
            slant(960-w*.5f,y,5,58,6,red.fade(f));
            type(g.notice,960,y+(58-size)*.5f,size,F::Body,chalk.fade(f),0,.5f,w-46);
        }
    }
    if(g.firstBoot && g.page==Page::Title && g.global<.30f)veil(*this,1-smooth(g.global/.3f));
}
void Press::front(Game& g){
    const float l=leftEdge(*this),t=topEdge(*this);
    rect(l,t,ww,hh,black);
    if(g.page==Page::Exhibition){
        int id=std::clamp(g.exFoe,1,8);
        const auto& a=athletes[id];
        float size=std::max(1080.f,hh);
        portrait(*this,id,1515-size*.5f,540-size*.48f,size);
        shade(960,t,336,hh,black,black.fade(0));
        shade(1670,t,410,hh,black.fade(0),black);
        if(l+ww>2080)rect(2080,t,l+ww-2080,hh,black);
        shade(960,517,ww*.5f,563-t,black.fade(0),black,true);
        rect(l,t,960-l,hh,black);
        corner(*this,"EXHIBITION","YOKOHAMA");
        type("PICK A FIGHT",103,171,101,F::Display,chalk,-1.6f,0,743);
        type("MORI",109,329,40,F::Condensed,red,1.5f);
        type("VS",262,343,20,F::Condensed,ash,1);
        type(a.surname,319,329,40,F::Condensed,ice,1.5f);
        rule(*this,111,402,690);
        choices(g,111,443,690,78);
        type(upper(a.style),1786,772,37,F::Condensed,chalk,1.1f,1,602);
        rule(*this,1195,842,591);
        const char* note=a.trait;
        if(g.trainingMode){
            // The preview and in-ring cue describe the same drill.
            switch(g.pattern){
            case Practice::Free: note="Work on a still target. The clock stays off. Pause to change the drill.";break;
            case Practice::Jab: note="Your partner repeats a jab. Watch the lead shoulder and time your guard.";break;
            case Practice::Cross: note="Your partner repeats a cross. Watch the rear shoulder. Slip as it turns.";break;
            case Practice::Hook: note="Your partner repeats a hook. Read the turn and guard before it lands.";break;
            case Practice::Kick: note="Your partner repeats a kick. Watch the knee lift and slip out of range.";break;
            case Practice::OneTwo: note="Your partner follows a jab with a cross. Guard the first and slip the second.";break;
            default:break;
            }
        }
        desc(*this,g,note,1195,877,589,21);
        cue(g.padMode?"LEFT / RIGHT":"A / D","Change",110,956);
        back(*this,g,g.padMode?410:305,956);
        return;
    }
    const float ratio=1672.f/941.f;
    const float h=std::max(hh,ww/ratio);
    pic(Sheet::Photo,960-.5f*h*ratio,540-.5f*h,h*ratio,h);
    veil(*this,.39f);side(*this,g.prefs.contrast,644);
    bool quit=g.page==Page::Quit;
    corner(*this,"TIDEWAY GYM","YOKOHAMA");
    type(quit?"LEAVING":"START",108,245,100,F::Display,chalk,-1.9f);
    type(quit?"ALREADY?":"OVER?",104,357,100,F::Display,red,-1.9f);
    Text prompt=quit?(g.saveFailed?"Your latest progress could not be saved. Quit anyway?":"Close One More Round and return to the desktop?"):
        "Starting a new career will replace your saved progress from day "+number(g.day()+1)+".";
    if(!quit&&g.saveFailed&&!g.career.has)
        prompt="Saving is unavailable. Start a new career? Any damaged files will be kept for recovery.";
    desc(*this,g,prompt,113,517,580,21);
    choices(g,114,662,548,72);
    back(*this,g,113,970);
}
void Press::overlayMenu(Game& g){
    const float l=leftEdge(*this),t=topEdge(*this);
    bool guide=g.page==Page::Guide, options=g.page==Page::Options, paused=g.page==Page::Pause;
    if(!g.worldLive){
        rect(l,t,ww,hh,black);
        const float h=std::max(hh,ww*.5628f);
        pic(Sheet::Photo,960-h*.889f,540-.5f*h,h*1.778f,h);
    }
    veil(*this,g.prefs.contrast?.85f:paused?.35f:.65f);
    side(*this,true,paused?571:options?873:914);
    if(paused){
        corner(*this,"ONE MORE ROUND","PAUSED");
        type("TIME OUT",105,220,96,F::Display,chalk,-1.4f,0,559);
        type(g.sunday()?"SUNDAY    /    YOKOHAMA":g.exhibition?"EXHIBITION":"DAY "+two(g.day()+1)+"    "+upper(g.contract().chapter),110,366,19,F::Body,red,2,0,543);
        choices(g,111,465,509,g.practicePause()?66.f:74.f);
        back(*this,g,112,974);
        if(g.saveFailed)type((g.careerDirty||g.configDirty)?"Save failed. Keep the game open to retry.":"Save unavailable. Check storage before playing.",
                             110,887,17,F::Body,red,0,0,556);
        else if(g.practicePause()){
            const auto& who=g.bout.fighter[0];
            type("Landed "+number(who.landed)+"     Guards "+number(who.guards)+"     Slips "+number(who.slips),
                 110,890,18,F::Body,ash,0,0,540);
        }
        else if(g.sunday())type("Run times last until you leave the harbor.",110,887,17,F::Body,ash,0,0,556);
        else if(!g.exhibition)type(g.careerDirty?"Saving progress…":"Progress saved at your last checkpoint.",110,887,17,F::Body,ash,0,0,556);
        return;
    }
    if(options){
        corner(*this,"SETTINGS","ONE MORE ROUND",110,71);
        type("SETTINGS",105,136,75,F::Display,chalk,-1.1f);
        choices(g,114,247,719,51.4f,2);
        cue(g.padMode?"LEFT / RIGHT":"A / D","Adjust",110,968);
        back(*this,g,g.padMode?410:306,968);
        if(g.selection<12){
            static const char* notes[]={
                "Story gives you time to read an opponent. Club keeps the regular pace. Champion makes openings shorter.",
                "Performance reduces shadows and reflections. Balanced favors smooth motion. High brings out surface detail.",
                "Choose a window or use the entire display.",
                "Adjust the music in the gym, at the venues and in the menus.",
                "Set the volume of the crowd, the bell, footwork and impacts.",
                "For stereo headphones. Position is measured from the camera, including the height and distance of each sound.",
                "Turn this off for a steady camera during heavy impacts.",
                "Show quick controls in the gym, harbor navigation tips and timing prompts in fights.",
                "Strengthen the backing behind text and status bars.",
                "Increase the size of dialogue, instructions and the fight clock.",
                "Feel L2 resist as you guard and R2 tighten when Drive is ready. Requires a compatible DualSense connection.",
                "Auto follows the last controller you used. Choose PlayStation if your controller appears as an Xbox gamepad."};
            type(g.menu()[g.selection].name,1068,347,48,F::Condensed,red,1.4f,0,667);
            rule(*this,1071,433,635);
            float y=desc(*this,g,notes[g.selection],1071,472,635,23);
            if(g.selection==1){
                Text status=g.hasHardwareRT?(g.rayTracingLive?"Hardware ray tracing is active.":"Ray tracing is available on this device."):"Hardware ray tracing is unavailable on this device.";
                desc(*this,g,status,1071,y+32,628,19,g.rayTracingLive?ice:ash);
            }
        }
        return;
    }
    if(guide){
        corner(*this,"HOW TO PLAY",g.padMode?(g.psIcons()?"PLAYSTATION":"CONTROLLER"):"KEYBOARD",111,76);
        const int n=g.sunday()?3:g.guide;
        if(n==3){
            type("THE HARBOR",105,153,84,F::Display,chalk,-1,0,925);
            const char* labels[]={"Explore or open map","Mark a route","Walk there or stop","Run","Tideway Gym","Today's visit","Tonight's fight"};
            const char* keys[]={"TAB","ENTER","J","SHIFT","1","2","5"};
            const char* pads[]={"Y","A","X","LB","UP","LEFT","RB"};
            const char* sony[]={"TRIANGLE","CROSS","SQUARE","L1","UP","LEFT","R1"};
            const char* sundayLabels[]={"Harbor map","Mark a route","Walk there or stop","Run","Visit","Bay Lookout","Pause or leave"};
            for(int i=0;i<7;++i){
                float y=300+i*71;
                rule(*this,110,y,732);
                type(upper(g.sunday()?sundayLabels[i]:labels[i]),112,y+24,cap(g,21),F::Condensed,chalk,1);
                const char* key=g.padMode?(g.psIcons()?sony[i]:pads[i]):keys[i];
                if(g.sunday()&&i>=4)key=i==5?(g.padMode?"RIGHT":"3"):keyFor(i==4?Use:PauseGame,g.padMode,g.psIcons());
                type(key,834,y+24,cap(g,19),F::Condensed,red,.9f,1,244);
            }
            rule(*this,110,797,732);
            if(g.sunday()){
                type("SUNDAY",1040,316,42,F::Condensed,red,1);
                float y=desc(*this,g,"Visit any doorway on the map. Move to take over a guided walk. To leave, pause and choose Back to the ending.",1040,410,662,21);
                desc(*this,g,"Meet Ren at Bay Lookout for a timed run. Pass all four gates on foot or stop the run on the map. Your best time lasts until you leave.",1040,y+32,662,21);
            }else{
                type("BEFORE THE BELL",1040,316,42,F::Condensed,red,1);
                float y=desc(*this,g,"One neighbor has a job for you each day. Take the pay or help out for extra focus in tonight’s fight. You still have both classes.",1040,410,662,21);
                desc(*this,g,"Bay Lookout starts a timed run. Reach four gates on foot for extra stamina. Use the map to stop, or pause the game to rest.",1040,y+32,662,21);
            }
            choices(g,114,854,478,66,2);
            back(*this,g,112,974);
            return;
        }
        type(n==0?"THE GYM":n==1?"IN THE RING":"THE PORT CROWN",105,153,84,F::Display,chalk,-1,0,925);
        const char* actions[][7]={
            {"Move","Run","Look around","Speak or use","Walk to a station","Pause","Open this guide"},
            {"Jab","Cross","Hook","Kick","Drive","Guard","Slip"},
            {"Win a round","Win a bout","Pay the rent","Improve the gym","Train Ren","Train Aya","Train Sota"}};
        const char* keys[][7]={
            {"W A S D","SHIFT","Q / R","E","1 TO 5","ESC","H"},
            {"J","K","I","L","U","SHIFT","SPACE"}};
        const char* pads[][7]={
            {"LEFT STICK","LB","RIGHT STICK","A","D-PAD / RB","MENU","VIEW"},
            {"X","Y","RB","B","RT","LT","A"}};
        for(int i=0;i<7;++i){
            float y=300+i*71;
            rule(*this,110,y,732);
            type(upper(actions[n][i]),112,y+24,cap(g,21),F::Condensed,chalk,1);
            const char* tips[]={"Land the cleaner shots","Win two rounds or score a KO","Save 340,000 yen","Visit the front desk","Build power","Build stamina","Build health"};
            const char* sony[][7]={
                {"LEFT STICK","L1","RIGHT STICK","CROSS","D-PAD / R1","OPTIONS","CREATE"},
                {"SQUARE","TRIANGLE","R1","CIRCLE","R2","L2","CROSS"}};
            Text label=n==2?tips[i]:(g.padMode?(g.psIcons()?sony[n][i]:pads[n][i]):keys[n][i]);
            type(label,834,y+24,cap(g,19),F::Condensed,n==2?ice:red,.9f,1,429);
        }
        rule(*this,110,797,732);
        float x=1040;
        Text heading=n==0?"TWO CLASSES A DAY":n==1?"WATCH THEIR FEET":"SIX NIGHTS";
        type(heading,x,316,42,F::Condensed,red,1,0,674);
        const char* a[]={
            "Walk up to a student to start a lesson. Press the cue as it passes the center mark. Better timing earns higher fees.",
            "Move right to close the gap and left to back off. Move up or down to circle. Slip as a strike lands to earn a counter.",
            "The landlord comes on the seventh morning. Class fees, purses and bonuses all count toward the rent."};
        const char* b[]={
            "Use the front desk for repairs. The locker door leads to tonight’s fight. Leaving early gives up the remaining class fees.",
            "Guard just before contact to parry. A Drive costs 50 focus and can break a guard. If stamina runs out, step back.",
            "After a loss, retry or take a quarter of the purse. Beat the final opponent for the belt. He remembers the lessons you taught him."};
        float next=desc(*this,g,a[n],x,410,662,21);
        desc(*this,g,b[n],x,next+32,662,21);
        choices(g,114,854,478,66,2);
        back(*this,g,113,979);return;
    }
    corner(*this,"ONE MORE ROUND","CREDITS");
    type("THE CORNER",105,168,87,F::Display,chalk,-1,0,824);
    type("TIDEWAY GYM    /    YOKOHAMA",112,322,19,F::Condensed,red,2.3f);
    desc(*this,g,"Daigo Mori, Ren Kanda, Aya Hoshino and Sota Nishi are fictional. Their story takes place over six nights in Yokohama.",112,378,751,19);
    type("MOTION CAPTURE",112,528,19,F::Condensed,red,2.3f);
    desc(*this,g,"The data used in this project was obtained from mocap.cs.cmu.edu. The database was created with funding from NSF EIA-0196217.",112,581,760,18);
    type("SURFACES AND TYPE",112,727,19,F::Condensed,red,2.3f);
    desc(*this,g,"Materials from ambientCG. Barlow and Barlow Condensed by Jeremy Tribby and contributors.",112,774,732,18);
    choices(g,112,932,380,64,2);
}
}
