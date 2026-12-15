#include "RoundSession.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"
void FRoundSession::Exercise(siraj::Controls& Keys){
#if !UE_BUILD_SHIPPING
    using namespace siraj;
    auto Shoot=[&](const TCHAR* Name){
#if PLATFORM_MAC && !UE_BUILD_SHIPPING
        if(Tape.Active())return;
#endif
        FString Folder=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("RoundReview"));
        IFileManager::Get().MakeDirectory(*Folder,true);
        FString Path=Folder/(FString(Name)+TEXT(".png"));
        FScreenshotRequest::RequestScreenshot(Path,false,false,false);
        UE_LOG(LogTideway,Display,TEXT("Review image %s frame %d page %d"),Name,QAFrame,int(Story.page));
    };
    auto Tap=[&](uint32 Value){Keys.pressed|=Value;Keys.held|=Value;};
    const int Frame=QAFrame++;
    if(Scenario==TEXT("FirstLight")){
        // Hands off during the dialogue. This review captures the same line
        // durations, ambient mix and control handoffs as the playable story.
        Keys.pad=true;Keys.playStation=true;
        if(Frame==88)Tap(Accept);
        if(Story.page==Page::Gym&&Story.age>1.95f)Tap(Straight);
        if(Story.page==Page::District){
            if(QAState==0&&Story.age>1.85f){Tap(Quick2);QAState=1;}
            if(QAState==1&&Story.street.near==Place::Noodles&&!Story.street.assisted){
                if(++QAWait==48){Tap(Use);QAWait=0;QAState=2;}
            }
        }
        if(Story.page==Page::Visit&&Story.age>3.2f)Story.leave=true;
        if(Frame>4200){UE_LOG(LogTideway,Error,TEXT("FirstLight failed to reach Night Noodles"));Story.leave=true;}
        return;
    }
    if(Scenario==TEXT("Dailies")||Scenario==TEXT("Riverside")){
        Keys.pad=true;Keys.playStation=true;
        if(Frame==1){
            Story.startCareer();
            if(Scenario==TEXT("Riverside")){Story.enterGym(true);Story.career.classMask=3;Story.enterStreet();}
        }
        if(Scenario==TEXT("Riverside")){
            if(Frame==56)Shoot(TEXT("EveningStreet"));
            if(Frame==66)Tap(Quick2);
            if(Frame==108)Shoot(TEXT("EveningRun"));
            if(Frame>116)Story.leave=true;
            return;
        }
        if(Frame==66)Shoot(TEXT("Letter"));
        if(Frame==74)Tap(Accept);
        if(Frame==111)Shoot(TEXT("Ledger"));
        if(Frame==120)Tap(Accept);
        if(Frame==172)Shoot(TEXT("Remember"));
        if(Frame==202)Tap(Accept);
        if(Frame==250)Shoot(TEXT("Call"));
        if(Frame==257)Tap(Accept);
        if(Frame==302)Shoot(TEXT("Reply"));
        if(Frame==308)Tap(Accept);
        if(Frame==353)Shoot(TEXT("CurtainUp"));
        if(Frame==364)Tap(Straight);
        if(Frame==429)Shoot(TEXT("FishMarket"));
        if(Frame==436)Tap(Quick2);
        if(Frame==499)Shoot(TEXT("FishRun"));
        if(Frame>507)Story.leave=true;
        return;
    }
    if(Scenario==TEXT("Harbor")||Scenario==TEXT("Evening")){
        Keys.pad=true;Keys.playStation=true;
        if(Frame==1){
            Story.startCareer(); Story.enterGym(true);
            if(Scenario==TEXT("Evening"))Story.career.classMask=3;
        }
        if(Frame==10)Tap(Straight);
        if(Frame==87)Shoot(TEXT("MarketStreet"));
        if(Frame==94)Tap(Straight);
        if(Frame==100)Tap(South);
        if(Frame==133)Shoot(TEXT("HarborMap"));
        if(Frame==142)Tap(North);
        if(Frame==154)Tap(LightHit);
        if(Frame==233)Shoot(TEXT("WalkToOki"));
        if(Frame==367)Shoot(TEXT("Stand"));
        if(Frame==377)Tap(Use);
        if(Frame==417)Shoot(TEXT("Noodles"));
        if(Frame==426)Tap(Accept);
        if(Frame==446)Shoot(TEXT("Thanks"));
        if(Frame==460)Tap(ReturnTo);
        if(Frame==469)Tap(Quick1);
        if(Frame==579)Shoot(TEXT("HeadingHome"));
        if(Frame==697)Tap(Use);
        if(Frame==735){
            UE_LOG(LogTideway,Display,TEXT("Harbor day %d page %d visited %d helped %d"),Story.day(),int(Story.page),int(Story.career.visited(0)),int(Story.career.helped(0)));
            Shoot(TEXT("Homecoming"));
        }
        if(Frame>747)Story.leave=true;
        return;
    }
    if(Scenario==TEXT("Pad")){
        Keys.pad=true;Keys.playStation=true;
        if(Frame==75)Shoot(TEXT("DualSense"));
        if(Frame==90)Tap(South);
        if(Frame==94)Tap(Accept);
        if(Frame==134)Shoot(TEXT("Opponent"));
        if(Frame==144)Tap(ReturnTo);
        if(Frame==155)Tap(South);
        if(Frame==162)Tap(Accept);
        if(Frame==174)Tap(East);
        if(Frame==207)Shoot(TEXT("FightKeys"));
        if(Frame==222)Tap(ReturnTo);
        if(Frame==230)Tap(South);
        if(Frame==239)Tap(Accept);
        if(Frame>=250&&Frame<=304&&(Frame-250)%6==0)Tap(South);
        if(Frame==335)Shoot(TEXT("PadOptions"));
        if(Frame==350)Story.startCareer();
        if(Frame==444)Shoot(TEXT("Coach"));
        if(Frame==451)Tap(ReturnTo);
        if(Frame==464)Tap(ReturnTo);
        if(Frame==555)Shoot(TEXT("FirstDay"));
        if(Frame>=566)Story.leave=true;
        return;
    }
    if(Scenario==TEXT("Title")){
        if(Frame==82)Shoot(TEXT("Title"));
        if(Frame>=93)Story.leave=true;return;
    }
    if(Scenario==TEXT("Flow")||Scenario==TEXT("SaveCareer")){
        if(Frame==52)Shoot(TEXT("Title"));
        if(Frame==64)Tap(Accept);
        if(Frame==152)Shoot(TEXT("Opening"));
        if(Frame==169)Tap(ReturnTo);
        if(Frame==222)Shoot(TEXT("Morning"));
        if(Frame==234)Tap(ReturnTo);
        if(Frame==303)Shoot(TEXT("Gym"));
        if(Frame==315)Tap(Quick1);
        if(Story.page==Page::ClassSelect){
            if(++QAWait==31)Shoot(TEXT("Class"));
            if(QAWait==46){Tap(Accept);QAWait=0;}
        }
        if(Story.page==Page::Lesson){
            if(++QAWait==172)Shoot(TEXT("Drill"));
            if(!Story.drill.taken&&Story.drill.index<Story.drill.count&&Story.drill.timer>=Story.drill.center()-.015f)Tap(Story.drill.target());
        }
        if(Story.page==Page::Grade&&QAState==0){
            QAState=1;QAWait=0;
            UE_LOG(LogTideway,Display,TEXT("Review lesson result %d/%d stars %d"),Story.drill.right,Story.drill.count,Story.drill.stars);
        }
        if(QAState==1){
            if(++QAWait==27)Shoot(TEXT("Grade"));
            if(QAWait==39){Tap(Accept);QAState=2;QAWait=0;}
        }else if(QAState==2){
            if(++QAWait==5)Tap(Quick5);
            if(Story.page==Page::Card){QAState=3;QAWait=0;}
        }else if(QAState==3){
            if(++QAWait==49)Shoot(TEXT("Poster"));
            if(QAWait==62){Tap(Accept);QAState=4;QAWait=0;}
        }else if(QAState==4){
            if(++QAWait==52)Shoot(TEXT("Walkout"));
            if(Story.page==Page::Ring){QAState=5;QAWait=0;}
        }else if(QAState==5){
            ++QAWait;
            if(QAWait>29&&QAWait<70)Keys.held|=East;
            if(QAWait>=69&&QAWait%23==0)Tap(QAWait%2?LightHit:Straight);
            if(QAWait==79)Shoot(TEXT("Fight"));
            if(QAWait==163)Shoot(TEXT("Exchange"));
            if(QAWait==187)Tap(PauseGame);
            if(QAWait==211)Shoot(TEXT("Pause"));
            if(QAWait==225){
                UE_LOG(LogTideway,Display,TEXT("Review route finished. Classes %d attacks %d"),Story.career.classes(),Story.bout.fighter[0].thrown);
                Story.leave=true;
            }
        }
        if(Frame>2350)Story.leave=true;
        return;
    }
    if(Scenario==TEXT("SaveLoad")){
        if(Frame==45){
            UE_LOG(LogTideway,Display,TEXT("Review save class %d career %d"),Story.career.classes(),int(Story.career.has));
            Shoot(TEXT("Continue"));
        }
        if(Frame>57)Story.leave=true;return;
    }
    if(Scenario==TEXT("UI")){
        if(Frame==42)Tap(South);
        if(Frame==48)Tap(Accept);
        if(Frame==87)Shoot(TEXT("Exhibition"));
        if(Frame==100)Tap(ReturnTo);
        if(Frame==105||Frame==110)Tap(South);
        if(Frame==117)Tap(Accept);
        if(Frame==150)Shoot(TEXT("Guide"));
        if(Frame==161)Tap(ReturnTo);
        if(Frame==167)Tap(South);
        if(Frame==172)Tap(Accept);
        if(Frame==177)Tap(South);
        if(Frame==211)Shoot(TEXT("Options"));
        if(Frame>219)Story.leave=true;return;
    }
    if(Frame==1){
        Story.exhibition=true;Story.exVenue=1;Story.exFoe=4;
        if(Scenario==TEXT("Roof")){Story.exVenue=2;Story.exFoe=5;}
        if(Scenario==TEXT("Arena")){Story.exVenue=3;Story.exFoe=1;}
        if(Scenario==TEXT("Spar")){Story.exVenue=0;Story.exFoe=3;}
        if(Scenario==TEXT("Portrait")||Scenario==TEXT("Gym")){
            Story.startCareer();
            if(Scenario==TEXT("Gym"))Story.enterGym(true);
        } else Story.challenge();
    }
    if(Frame==62)Shoot(*Scenario);
    if(Frame==81)Tap(Accept);
    if(Frame>114&&Frame<158)Keys.held|=East;
    if(Frame==159)Tap(Straight);
    if(Frame==171)Shoot(*(Scenario+TEXT("B")));
    if(Frame>185)Story.leave=true;
#else
    (void)Keys;
#endif
}
