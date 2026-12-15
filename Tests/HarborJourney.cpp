#include "RoundGame.h"
#include <cstdio>
#include <cstdlib>
#include <set>
#include <cmath>

using namespace siraj;
namespace {
int checks=0;
void require(bool pass,const char* note){
    if(!pass){std::fprintf(stderr,"Failed after %d checks: %s\n",checks,note);std::exit(1);}
    ++checks;
}
void input(Game& g,uint32_t press=0,uint32_t held=0){
    Controls c;
    c.held=press|held;c.pressed=press;
    g.tick(c);
}
void reach(Game& g,Place target){
    for(int j=0;j<8200&&g.street.assisted;++j){
        input(g);
        if(j%48==0)require(g.street.block.clear(g.walking,.359f),"crossed solid");
    }
    if(g.street.near!=target||g.street.assisted){
        std::fprintf(stderr,"Destination %s stopped at %.3f %.3f, distance %.3f, leg %d, assisted %d\n",
                     landmark(target).name,g.walking.x,g.walking.y,len(g.walking-landmark(target).door),
                     g.street.leg,int(g.street.assisted));
    }
    require(!g.street.assisted&&g.street.near==target,"failed to reach doorway");
}
void validate(Game& game){
    Game loaded;
    auto data=game.serialize();
    require(loaded.restore(data),"valid progress rejected");
    require(data==loaded.serialize(),"save differs after restore");
    data[13]^=1;
    require(!loaded.restore(data),"corruption accepted");
    require(loaded.serialize()==game.serialize(),"failed restore modified progression");
}
void checksAroundTown(Game& g){
    require(g.outside&&g.page==Page::District&&g.worldLive,"gym to harbor");
    require(!g.hall.fixed.idx.empty()&&!g.hall.lights.empty(),"exterior rendering data");
    for(int n=0;n<6;++n){
        g.career.night=n;
        std::set<Place> all;
        for(int j=0;j<10;++j)all.insert(g.orderStop(j));
        require(all.size()==10&&!all.count(Place::Count),"map contains duplicate or missing door");
        require(g.orderStop(1)==g.visit().place&&g.orderStop(2)==g.venueStop(),"daily waypoints");
    }
    g.career.night=0;
    input(g,Straight);
    require(g.page==Page::Chart&&g.selection==1&&g.menu().size()==11,"controller map");
    input(g,South);
    require(g.orderStop(g.selection)==Place::Garage,"focus next bout");
    input(g,North);input(g,LightHit);
    require(g.page==Page::District&&g.street.assisted,"walk there");
    input(g,North);
    require(!g.street.assisted&&g.street.marked,"stick takes control");
    input(g,LightHit);reach(g,Place::Noodles);
    input(g,Use);
    require(g.page==Page::Visit&&g.menu().size()==3,"noodle shop choice");
    input(g,ReturnTo);
    require(g.page==Page::District&&!g.career.visited(0),"leaving job spent choice");
    input(g,Use);input(g,Accept);
    require(g.career.helped(0)&&g.career.cash==32&&g.menu().size()==1,"favor result");
    input(g,Accept);input(g,Use);input(g,Accept);
    require(g.page==Page::District&&g.career.favors==1&&!g.career.receipts,"double reward");
    validate(g);
    input(g,Quick1);reach(g,Place::Gym);input(g,Accept);
    require(!g.outside&&g.page==Page::Gym&&g.career.classes()==0,"back to gym");
    input(g,TabNext);
}
void run(Game& g){
    input(g,Quick3);reach(g,Place::Lookout);input(g,Use);
    require(g.page==Page::Visit,"roadwork menu");
    input(g,Accept);
    require(g.street.timed()&&g.street.race==1&&g.street.marked,"run start");
    input(g,PauseGame);
    float frozen=g.street.clock;
    for(int i=0;i<240;++i)input(g);
    require(frozen==g.street.clock,"pause consumes time");
    input(g,Accept);input(g,TabNext);input(g,LightHit);
    require(!g.street.assisted,"assistance enabled in timed run");
    if(g.page==Page::Chart)input(g,ReturnTo);
    int ticks=0;
    while(g.street.timed()&&ticks++<20000){
        require(g.street.marked,"run lost navigation");
        Controls c;
        V d=unit(g.street.waypoint()-g.walking);
        c.axisX=dot(d,right(g.viewAngle));c.axisY=dot(d,fwd(g.viewAngle));
        c.held=Dash;
        g.tick(c);
    }
    std::printf("Quay run %d ticks, time %d, gate %d, position %.2f %.2f\n",ticks,g.career.bestRun,g.street.race,g.walking.x,g.walking.y);
    require(g.career.ran(g.day())&&g.career.bestRun>2000&&!g.street.timed(),"race completion");
    require(g.street.resultTime>0&&g.street.earnedStamina&&g.street.personalBest,"first roadwork result");
    require(g.street.lastHundredths==g.career.bestRun,"fresh score displayed");
    for(int i=0;i<660;++i)input(g);
    g.notify("Route cleared");
    require(!g.street.lastHundredths&&!g.street.resultTime,"unrelated notice revived old finish time");
    validate(g);
}
} // namespace
int main(){
    Game g;g.startCareer();g.enterGym(true);input(g,Straight);
    checksAroundTown(g);
    run(g);
    input(g,Quick5);reach(g,g.venueStop());input(g,Use);
    require(g.page==Page::Card&&g.outside,"enter fight poster");
    input(g,ReturnTo);require(g.page==Page::District,"return to street");
    input(g,Use);input(g,Accept);
    require(g.page==Page::Walkout&&!g.outside,"enter correct arena");
    require(g.bout.fighter[0].focus==15&&g.bout.fighter[0].gas==108,"earned rewards");
    g.career.night=1;g.enterGym(true);input(g,TabNext);input(g,Quick2);reach(g,Place::Repair);
    input(g,Use);input(g,South);input(g,Accept);
    require(g.career.receipts==2&&g.career.cash==38,"paid job");
    validate(g);input(g,Accept);
    for(int a=0;a<10;++a)for(int b=0;b<10;++b){
        g.walking=landmark(Place(a)).spawn;
        require(g.markRoute(Place(b),true),"route rejected");
        reach(g,Place(b));
    }
    input(g,PauseGame);input(g,North);input(g,Accept);
    require(!g.outside&&!g.worldLive&&g.page==Page::Title,"street cleanup");
    std::printf("%d journey checks passed including all 100 pairs\n",checks);
}
