#include "RoundGame.h"
#include <cstdio>
namespace siraj {
const Athlete athletes[9]={
    {"Daigo Mori","MORI","Former Port champion","Owns Tideway Gym in the old fish market district.",108,1,1,.39f,.12f},
    {"Ren Kanda","KANDA","Your first student","Watch for the combinations you practiced together.",125,1.15f,1.06f,.43f,.27f},
    {"Aya Hoshino","HOSHINO","Footwork specialist","Keeps a long step between herself and trouble.",96,1.22f,.85f,.15f,.44f},
    {"Sota Nishi","NISHI","Technical guard","Covers on instinct and waits for a second punch.",104,.96f,.91f,.65f,.17f},
    {"Isao Imai","IMAI","Dockside slugger","Imai plants his feet before loading up. Make him miss.",90,.76f,.94f,.13f,.03f},
    {"Shun Oda","ODA","Long range kicker","Step inside when Oda puts his foot back down.",96,1.02f,.94f,.18f,.20f},
    {"Toru Okabe","OKABE","Counterpuncher","He wants a long exchange. Change your rhythm after a jab.",105,.98f,1.01f,.47f,.15f},
    {"Luis Rocha","ROCHA","Pressure fighter","Use the sides of the ring. Rocha tries to close you in.",104,1.25f,.94f,.20f,.19f},
    {"Goro Kuroda","KURODA","Defending champion","A patient guard with a long reach. Save power for his cover.",121,1.02f,1.12f,.54f,.19f}
};
const Contract season[nights]={
    {4,Venue::Garage,30,"The spare key","Pier Nine","Open qualifier",
     "Aya Hoshino","The landlord left this under the shutter. Did you know he was coming?",
     "I knew what day it was. Leave the envelope on my desk and get the others in.",
     "Imai handed back my towel. The last train had gone. I walked home with the tape still on.",
     "Imai held the door for me on the way out. He remembered when my hands used to shake before a fight."},
    {5,Venue::Rooftop,36,"A pair of shoes","Highline","Harbor series",
     "Sota Nishi","There’s a pair of tiny red shoes in my locker. Do we teach kids here now?",
     "We used to. Ren wore those the day he came in. Give them to him when he shows up.",
     "Oda’s foot kept catching me on the way in. I could hear Aya counting the gaps from the stairs.",
     "Aya waited by the elevator drawing angles with her toe. She had seen the opening a round before I did."},
    {6,Venue::Garage,41,"Second bell","Pier Nine","Harbor series",
     "Ren Kanda","I put my name down for the Port Crown. I wanted you to hear it from me.",
     "Good. If you get to the final, I’m going to have to find somebody to hold the pads.",
     "Okabe offered me a job at his gym. I stood at the pay phone for ten minutes with the number in my hand.",
     "Okabe asked what I charge for private lessons. I pointed to Sota. Half the room had just watched him spot the counter."},
    {7,Venue::Rooftop,47,"Wind off the bay","Highline","Port Crown heats",
     "Aya Hoshino","Ren’s been running the bridge before we open. You two are going to wear it out.",
     "He can have the bridge. I need you to show me how you get out of that corner.",
     "Rocha pinned me to the ropes. On the train I caught myself rehearsing the turn in the reflection of the glass.",
     "Rocha made me promise to save him a place in morning class. He wants to learn the turn Aya taught me."},
    {8,Venue::Arena,57,"The empty stool","Bay Arena","Port Crown semifinal",
     "Ren Kanda","If we both get through tonight, who sits in your corner tomorrow?",
     "Aya. You get Sota. Tell him to bring the ice bucket with the good handle.",
     "Kuroda left his gloves in the ring. The promoter turned the standings over, found my name on the reserve list and handed me the last pass.",
     "Kuroda set the old belt down between us and bowed. Behind him I saw a kid in a teal vest grinning like an idiot."},
    {1,Venue::Arena,70,"One more round","Bay Arena","Port Crown final",
     "Ren Kanda","The first time I came in, I was too short to reach the bell. You put a stool under it.",
     "You made me promise to fight you for real one day. I haven’t forgotten.",
     "For a moment I wanted to tell him where he’d left himself open. Then I saw how high he was holding the belt.",
     "Ren sat on the stool until his legs were steady. Then he asked if we could look at the tape in the morning."}
};
const Upgrade upgrades[3]={
    {13,"Fresh pads","Repaired pads add 4,000 yen to every future class."},
    {18,"Corner stool","Recover 10 more health between rounds."},
    {21,"New ring canvas","Gain 12 stamina and start each fight with 20 focus."}
};
const char* venueLabel(Venue v){
    switch(v){case Venue::Gym:return "Tideway Gym";case Venue::Garage:return "Pier Nine";case Venue::Rooftop:return "Highline";case Venue::Arena:return "Bay Arena";}
    return "";
}
const char* fromMove(int type){
    constexpr const char* names[]={"Jab","Cross","Hook","Kick","Drive"};
    return type>=0&&type<5?names[type]:"";
}
const char* buttonName(uint32_t b){
    for(int j=0;j<5;j++) if(techniques[j]==b) return fromMove(j);
    switch(b){
        case Cover:return "Guard";case Slip:return "Slip";case West:return "Left";case East:return "Right";
        case North:return "Up";case South:return "Down";default:return "Go";
    }
}
const char* keyFor(uint32_t b,bool pad,bool ps) {
    if(pad&&ps){
        switch(b){case LightHit:return "SQUARE";case Straight:return "TRIANGLE";
        case RoundKick:case ReturnTo:return "CIRCLE";
        case Hook:case TabNext:return "R1";case Finish:return "R2";case Cover:return "L2";
        case Slip:case Accept:case Use:return "CROSS";case Dash:return "L1";
        case PauseGame:return "OPTIONS";case ViewHelp:return "CREATE";default:break;}
    }
    if(pad){
        switch(b){case LightHit:return "X";case Straight:return "Y";case RoundKick:return "B";case Hook:return "RB";
        case Finish:return "RT";case Cover:return "LT";case Slip:case Accept:return "A";case ReturnTo:return "B";
        case Use:return "A";case Dash:return "LB";case PauseGame:return "MENU";case TabNext:return "RB";
        case North:return "UP";case South:return "DOWN";case West:return "LEFT";case East:return "RIGHT";
        case ViewHelp:return "VIEW";default:return "";}
    }
    switch(b){
        case LightHit:return "J";case Straight:return "K";case Hook:return "I";case RoundKick:return "L";
        case Finish:return "U";case Cover:case Dash:return "SHIFT";case Slip:return "SPACE";case Accept:return "ENTER";
        case Use:return "E";case ReturnTo:return "ESC";case PauseGame:return "P";case TabNext:return "TAB";case ViewHelp:return "H";
        case North:return "W";case South:return "S";case West:return "A";case East:return "D";default:return "";
    }
}
std::string cash(int value){
    char buf[24];
    std::snprintf(buf,sizeof buf,"%d%s",value,value==0?"":",000");
    return std::string("¥")+buf;
}
std::string two(int n){return (n<10?"0":"")+std::to_string(n);}
const char* Game::ending()const{
    if (career.paid()) return finalWin()?"The key stays here":"The new champion";
    return finalWin()?"A belt and a borrowed room":"Under the railway";
}
} // namespace siraj
