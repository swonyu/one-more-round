#include "RoundHost.h"
#include "RoundSession.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Camera/CameraActor.h"
#include "Components/AudioComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "Kismet/GameplayStatics.h"
#include "ImageUtils.h"
#include "RoundType.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RenderUtils.h"
#include "Sound/SoundWaveProcedural.h"
#include "UnrealClient.h"
#if !UE_BUILD_SHIPPING
#include "DynamicRHI.h"
#include "GroomComponent.h"
#include "RenderTimer.h"
#endif

DEFINE_LOG_CATEGORY(LogTideway);

#if !UE_BUILD_SHIPPING
void FRoundSession::BeginCost(float Dt){
    const double Now=FPlatformTime::Seconds();
    if(Cost){
        Cost->Wall=1000.*(Now-Cost->Start);
        // Latest UE unit samples, possibly delayed. These tracks overlap.
        if(GFrameCounter==Cost->EngineFrame+1){
            Cost->GT=FPlatformTime::ToMilliseconds(GGameThreadTime);
            Cost->GTWait=FPlatformTime::ToMilliseconds(GGameThreadWaitTime);
            Cost->RT=FPlatformTime::ToMilliseconds(GRenderThreadTime);
            Cost->RTWait=FPlatformTime::ToMilliseconds(GRenderThreadWaitTime);
            Cost->RHI=FPlatformTime::ToMilliseconds(GRHIThreadTime);
            const uint32 Cycles=RHIGetGPUFrameCycles(0);
            if(Cycles)Cost->GPU=FPlatformTime::ToMilliseconds(Cycles);
        }
    }
    Cost=nullptr;
    if(Costs.Num()>=CostLimit){CostLimit=0;return;}
    Cost=&Costs.AddDefaulted_GetRef();
    Cost->EngineFrame=GFrameCounter;
    Cost->Start=Cost->Last=Now;
    Cost->Delta=1000.*Dt;
}
void FRoundSession::DumpCosts()const{
    if(Costs.IsEmpty())return;
    UE_LOG(LogTideway,Display,TEXT("OMR cost,frame,page,world,q,shot,verts,tris,live,grooms,hiddenGroomTicks,draws,groups,wallMs,dtMs,inputMs,simMs,settingsMs,castLoadMs,sceneMs,setMs,transferMs,poseMs,auxMs,layoutMs,canvasMs,gtMs,gtWaitMs,rtMs,rtWaitMs,rhiMs,gpuMs"));
    int32 N=0;
    for(const auto& R:Costs){
        ++N;
        UE_LOG(LogTideway,Display,TEXT("OMR cost,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f"),
            N,R.Page,R.Version,R.Quality,R.Shot,R.Verts,R.Tris,R.Live,R.Grooms,R.HiddenGroomTicks,R.Draws,R.Groups,
            R.Wall,R.Delta,R.Input,R.Sim,R.Settings,R.CastLoad,R.Scene,R.Set,R.Transfer,R.Pose,R.Aux,
            R.Layout,R.Canvas,R.GT,R.GTWait,R.RT,R.RTWait,R.RHI,R.GPU);
    }
}
#endif
ARoundGameMode::ARoundGameMode(){
    DefaultPawnClass=nullptr;
    PlayerControllerClass=ARoundController::StaticClass();
    HUDClass=ARoundHUD::StaticClass();
}
ARoundController::ARoundController(){
    bAutoManageActiveCameraTarget=false;
    bShowMouseCursor=true;
    bEnableClickEvents=false;
    bEnableMouseOverEvents=false;
}
void ARoundController::BeginPlay(){
    Super::BeginPlay();
    if(!IsLocalController())return;
    Session=MakeShared<FRoundSession>();
    Session->Begin(this);
    FInputModeGameAndUI Mode;
    Mode.SetHideCursorDuringCapture(false);
    Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    SetInputMode(Mode);
}
void ARoundController::PlayerTick(float DeltaTime){
    Super::PlayerTick(DeltaTime);
    if(Session)Session->Update(DeltaTime);
}
void ARoundController::EndPlay(const EEndPlayReason::Type Reason){
    if(Session){Session->End();Session.Reset();}
    Super::EndPlay(Reason);
}
void ARoundController::PaintOverlay(UCanvas* Surface){
    if(Session&&Surface)Session->Draw(Surface);
}
void ARoundHUD::DrawHUD(){
    Super::DrawHUD();
    if(auto* Controller=Cast<ARoundController>(PlayerOwner))Controller->PaintOverlay(Canvas);
}
bool FRoundSession::OpenData(const TCHAR* File,TArray<uint8>& Out)const{
    FString Path=FPaths::ProjectContentDir()/TEXT("Runtime")/File;
    return FFileHelper::LoadFileToArray(Out,*Path)&&!Out.IsEmpty();
}
void FRoundSession::Begin(ARoundController* Owner){
    PC=Owner;
#if !UE_BUILD_SHIPPING
    IsCheck=FParse::Value(FCommandLine::Get(),TEXT("OMRCheck="),Scenario);
    if(FParse::Param(FCommandLine::Get(),TEXT("OMRFrameCost"))){
        CostLimit=8192;
        Costs.Reserve(CostLimit);
    }
#endif
#if PLATFORM_MAC && !UE_BUILD_SHIPPING
    if(IsCheck&&FParse::Param(FCommandLine::Get(),TEXT("OMRTape"))&&!Tape.Open())return;
#endif
    StartTime=FPlatformTime::Seconds();
    TArray<uint8> Buffer;
    if(!OpenData(TEXT("Press.bin"),Buffer)||Buffer.Num()!=int(sizeof(siraj::Fonts))){
        UE_LOG(LogTideway,Fatal,TEXT("One More Round needs Content/Runtime/Press.bin"));
        return;
    }
    FMemory::Memcpy(&Print.fonts,Buffer.GetData(),sizeof(Print.fonts));
    constexpr const TCHAR* Sheets[]={TEXT("Type.png"),TEXT("Daigo.png"),TEXT("Team.png")};
    for(int j=0;j<3;++j){
        if(OpenData(Sheets[j],Buffer)){
            UTexture2D* Texture=j==0?RoundType::Create(Buffer):FImageUtils::ImportBufferAsTexture2D(Buffer);
            if(Texture){
                Texture->Filter=j==0?TF_Trilinear:TF_Bilinear;Texture->NeverStream=true;
                Texture->AddressX=TA_Clamp;Texture->AddressY=TA_Clamp;
                Texture->SRGB=true;Texture->UpdateResource();
                Pages[j].Reset(Texture);
            }
        }
        if(!Pages[j].IsValid())UE_LOG(LogTideway,Fatal,TEXT("Cannot load UI sheet %s"),Sheets[j]);
    }
    bool bMotion=OpenData(TEXT("Motion.bin"),Buffer)&&Story.captures.load(Buffer.GetData(),Buffer.Num());
    bool bTrophy=OpenData(TEXT("Trophy.bin"),Buffer)&&Story.loadTrophy(Buffer.GetData(),Buffer.Num());
    Story.hasHardwareRT=IsRayTracingEnabled()&&GRHISupportsRayTracing;
    if(Story.hasHardwareRT)Story.prefs.quality=3;
    Load();
    if(!Story.hasHardwareRT)Story.prefs.quality=FMath::Min(2,Story.prefs.quality);
    if(IsCheck){
        Story.prefs.fullscreen=0;
        int Q=0;
        if(FParse::Value(FCommandLine::Get(),TEXT("OMRQuality="),Q))
            Story.prefs.quality=FMath::Clamp(Q,0,Story.hasHardwareRT?3:2);
    }
    UE_LOG(LogTideway,Display,TEXT("OMR ready. Capture %d Trophy %d RT support %d RHI ray tracing %d Quality %d Scenario %s"),
        int(bMotion),int(bTrophy),int(Story.hasHardwareRT),int(GRHISupportsRayTracing),Story.prefs.quality,*Scenario);
    SpawnSet();
    Quality();
    PC->SetViewTarget(Lens);
    if(!FParse::Param(FCommandLine::Get(),TEXT("NoSound"))){
        USoundWaveProcedural* Wave=NewObject<USoundWaveProcedural>(PC);
        Stream.Reset(Wave);
        Wave->SetSampleRate(48000);Wave->NumChannels=2;Wave->Duration=INDEFINITELY_LOOPING_DURATION;
        Wave->bLooping=false;Wave->bProcedural=true;Wave->SoundGroup=SOUNDGROUP_Music;
        Player=NewObject<UAudioComponent>(PC);
        Player->bAutoActivate=false;Player->bAutoDestroy=false;Player->bIsUISound=true;
        Player->bAllowSpatialization=false;Player->bOverrideAttenuation=false;
        Player->SetSound(Wave);Player->RegisterComponent();
    }
    if(!IsCheck&&FSlateApplication::IsInitialized()){
        Activation=FSlateApplication::Get().OnApplicationActivationStateChanged().AddLambda(
            [this](bool InFocus){if(!InFocus)Deactivated.Store(true);});
    }
    Started=true;
}
void FRoundSession::End(){
    if(Activation.IsValid()&&FSlateApplication::IsInitialized()){
        FSlateApplication::Get().OnApplicationActivationStateChanged().Remove(Activation);
    }
    Activation.Reset();
#if PLATFORM_MAC && !UE_BUILD_SHIPPING
    Tape.End(Story.leave);
#endif
#if !UE_BUILD_SHIPPING
    DumpCosts();
#endif
    Pad.Reset();
    if(Started)Save(true);
    if(IsValid(Player)){Player->Stop();Player->DestroyComponent();}
    if(Stream.IsValid())Stream->ResetAudio();
    if(IsValid(Lens))Lens->Destroy();
    if(IsValid(Set))Set->Destroy();
    UE_LOG(LogTideway,Display,TEXT("OMR session ended after %lld frames"),static_cast<long long>(Frames));
}
siraj::Controls FRoundSession::Poll(float Dt){
    using namespace siraj;
    Controls Out;
    const bool Home=Story.page==Page::Gym||Story.page==Page::District;
    const bool Fight=Story.page==Page::Ring;
    const bool Live=Fight||Story.page==Page::Lesson;
    auto Key=[&](FKey K,uint32 Bits){
        const bool Now=PC->IsInputKeyDown(K),Tap=PC->WasInputKeyJustPressed(K);
        if(Now)Out.held|=Bits;
        if(Tap){Out.pressed|=Bits;if(K.IsGamepadKey())Out.pad=true;}
    };
    Key(EKeys::W,North);Key(EKeys::Up,North);Key(EKeys::S,South);Key(EKeys::Down,South);
    Key(EKeys::A,West);Key(EKeys::Left,West);Key(EKeys::D,East);Key(EKeys::Right,East);
    Key(EKeys::J,LightHit);Key(EKeys::K,Straight);Key(EKeys::I,Hook);Key(EKeys::L,RoundKick);
    Key(EKeys::U,Finish);Key(EKeys::E,Use);Key(EKeys::Enter,Accept);Key(EKeys::H,ViewHelp);
    Key(EKeys::Escape,ReturnTo);Key(EKeys::P,PauseGame);Key(EKeys::SpaceBar,Slip);
    Key(EKeys::LeftShift,Cover|Dash);Key(EKeys::RightShift,Cover|Dash);Key(EKeys::Tab,TabNext);
    Key(EKeys::Q,TurnLeft);Key(EKeys::R,TurnRight);
    Key(EKeys::One,Quick1);Key(EKeys::Two,Quick2);Key(EKeys::Three,Quick3);
    Key(EKeys::Four,Quick4);Key(EKeys::Five,Quick5);
    bool Native=!IsCheck&&Active&&Pad.Native(Out,Story,Dt);
    if(Pad.Interrupted()){
        Story.interrupt();
        AwaitNeutral=true;LastAxis=0;
        return {};
    }
    if(!Native){
    Key(EKeys::Gamepad_FaceButton_Bottom,Live?Slip:Home?Use:Accept);
    Key(EKeys::Gamepad_FaceButton_Right,Live?RoundKick:ReturnTo);
    Key(EKeys::Gamepad_FaceButton_Left,LightHit);Key(EKeys::Gamepad_FaceButton_Top,Straight);
    Key(EKeys::Gamepad_LeftTrigger,Cover);Key(EKeys::Gamepad_RightTrigger,Finish);
    Key(EKeys::Gamepad_LeftShoulder,Dash);Key(EKeys::Gamepad_RightShoulder,Home?Quick5:Live?Hook:TabNext);
    Key(EKeys::Gamepad_Special_Right,PauseGame);Key(EKeys::Gamepad_Special_Left,ViewHelp);
    Key(EKeys::Gamepad_DPad_Up,Home?Quick1:North);Key(EKeys::Gamepad_DPad_Left,Home?Quick2:West);
    Key(EKeys::Gamepad_DPad_Right,Home?Quick3:East);Key(EKeys::Gamepad_DPad_Down,Home?Quick4:South);
    auto Axis=[&](FKey K){
        float V0=PC->GetInputAnalogKeyState(K);
        return FMath::Sign(V0)*FMath::Clamp((FMath::Abs(V0)-.18f)/.82f,0.f,1.f);
    };
    const float X=Axis(EKeys::Gamepad_LeftX),Y=Axis(EKeys::Gamepad_LeftY);
    uint32 AxisButtons=0;
    if(FMath::Max(FMath::Abs(X),FMath::Abs(Y))>.57f){
        if(FMath::Abs(X)>FMath::Abs(Y))AxisButtons=X>0?East:West;
        else AxisButtons=Y>0?North:South;
    }
    if(Fight||Home){Out.axisX=X;Out.axisY=Y;}
    else{
        if((AxisButtons&~LastAxis)!=0){Out.pad=true;Out.pressed|=AxisButtons&~LastAxis;}
        Out.held|=AxisButtons;
    }
    LastAxis=AxisButtons;
    if(Home)Out.lookX=Axis(EKeys::Gamepad_RightX)*FMath::Min(Dt,.1f)*790.f;
    if(Out.axisX||Out.axisY||Out.lookX)Out.pad=true;
    }else LastAxis=0;
    float MX=0,MY=0;
    if(PC->GetMousePosition(MX,MY)){
        Point2 P=Print.toGame(MX,MY);Out.pointerX=P.x;Out.pointerY=P.y;
        Out.mouseMoved=PointerX>=0&&(FMath::Abs(MX-PointerX)+FMath::Abs(MY-PointerY)>.2f);
        PointerX=MX;PointerY=MY;
    }
    Key(EKeys::LeftMouseButton,Live?LightHit:Mouse);
    if(Fight)Key(EKeys::RightMouseButton,Cover);
    else if(Home&&PC->IsInputKeyDown(EKeys::RightMouseButton)){
        float DX=0,DY=0;PC->GetInputMouseDelta(DX,DY);Out.lookX+=DX*1.6f;
    }else if(!Home&&!Live)Key(EKeys::RightMouseButton,ReturnTo);
    return Out;
}
void FRoundSession::Update(float Dt){
    if(!Started)return;
#if PLATFORM_MAC && !UE_BUILD_SHIPPING
    if(!Tape.Ready())return;
#endif
    int32 W=0,H=0;PC->GetViewportSize(W,H);
    const bool Focused=IsCheck||!FSlateApplication::IsInitialized()||FSlateApplication::Get().IsActive();
    bool Minimized=false;
    if(!IsCheck&&PC->GetWorld()){
        if(auto* View=PC->GetWorld()->GetGameViewport()){
            const auto Window=View->GetWindow();
            Minimized=Window.IsValid()&&Window->IsWindowMinimized();
        }
    }
    // A background app can stop ticking until after the window reactivates.
    // Remember the actual focus loss even if the next viewport is valid.
    if(Deactivated.Exchange(false)||!Focused||Minimized||W<2||H<2){
        if(!IsCheck&&Active){
            Active=false;Story.interrupt();LastAxis=0;
            AwaitNeutral=true;Pad.Suspend();Pad.Feedback(Story,false);
            if(IsValid(Player))Player->SetPaused(true);
        }
        return;
    }
    if(!Active&&IsValid(Player))Player->SetPaused(false);
    Active=true;
#if !UE_BUILD_SHIPPING
    if(CostLimit)BeginCost(Dt);
    #define OMR_COST_LAP(Field) do { if(Cost)Cost->Field=Cost->Lap(); } while(false)
#else
    #define OMR_COST_LAP(Field) do {} while(false)
#endif
    Print.viewport(W,H);Width=W;Height=H;
    siraj::Controls Input;
    if(IsCheck)Exercise(Input);
    else{
        Input=Poll(Dt);
        if(AwaitNeutral){
            // Do not treat the disconnect notification as a neutral poll.
            // In particular, a virtual pad may inherit a held D-pad or stick.
            AwaitNeutral=Pad.Interrupted()||Input.held!=0;
            Input.pressed=Input.held=0;
            Input.axisX=Input.axisY=Input.lookX=0;
        }
    }
    auto Prev=Story.page;
    OMR_COST_LAP(Input);
    Story.advance(IsCheck?2.0*siraj::Game::step:Dt,Input);
    OMR_COST_LAP(Sim);
    if(!IsCheck)Pad.Feedback(Story,Active&&Focused);
    if(Story.page!=Prev){
        UE_LOG(LogTideway,Display,TEXT("OMR page %d night %d frame %lld"),int(Story.page),Story.day()+1,static_cast<long long>(Frames));
    }
    PC->bShowMouseCursor=!Story.padMode&&Story.page!=siraj::Page::Ring&&Story.page!=siraj::Page::Lesson;
    Quality();
    OMR_COST_LAP(Settings);
    PrepareFaces();
    OMR_COST_LAP(CastLoad);
    Story.drawScene(float(W)/H);
    OMR_COST_LAP(Scene);
    RenderSet();
    OMR_COST_LAP(Set);
    AnimateFaces();
    OMR_COST_LAP(Pose);
    Sound();Save();
#if PLATFORM_MAC && !UE_BUILD_SHIPPING
    if(!Story.leave)Tape.Request();
#endif
    OMR_COST_LAP(Aux);
    #undef OMR_COST_LAP
#if !UE_BUILD_SHIPPING
    if(Cost){
        Cost->Page=int32(Story.page);Cost->Version=Version;Cost->Quality=Story.prefs.quality;
        Cost->Shot=int32(FScreenshotRequest::IsScreenshotRequested());
        Cost->Verts=int32(Story.motion.v.size());Cost->Tris=int32(Story.motion.idx.size()/3);
        for(const auto& Person:Faces){
            if(Person.Shown){++Cost->Live;Cost->Grooms+=Person.Hair.Num();}
            else for(const auto* Hair:Person.Hair)
                if(IsValid(Hair)&&Hair->IsComponentTickEnabled())++Cost->HiddenGroomTicks;
        }
    }
#endif
    ++Frames;
    if(Frames==1||Frames%300==0)UE_LOG(LogTideway,Display,TEXT("OMR frame %lld viewport %dx%d scene %d, %d dynamic triangles"),static_cast<long long>(Frames),W,H,Story.worldVersion,int(Story.motion.idx.size()/3));
    if(Story.leave)FPlatformMisc::RequestExit(false);
}
void FRoundSession::Sound(){
#if PLATFORM_MAC && !UE_BUILD_SHIPPING
    if(Tape.Active()){
        Music.sync(Story);Story.cues.clear();
        Music.mix(Tape.Audio(),800);
        return;
    }
#endif
    if(!IsValid(Player)||!Stream.IsValid()){Story.cues.clear();return;}
    Music.sync(Story);Story.cues.clear();
    const int32 Available=Stream->GetAvailableAudioByteCount()/4;
    int32 FramesNeeded=4032-Available;
    if(FramesNeeded<256)return;
    Samples.SetNumUninitialized(FramesNeeded*2,EAllowShrinking::No);
    Music.mix(Samples.GetData(),FramesNeeded);
    Stream->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()),FramesNeeded*4);
    if(FirstSound||!Player->IsPlaying()){Player->Play();FirstSound=false;}
}
void FRoundSession::Draw(UCanvas* C){
    if(!Started||C->SizeX<2||C->SizeY<2)return;
#if !UE_BUILD_SHIPPING
    FCost* Row=Cost&&Cost->EngineFrame==GFrameCounter?Cost:nullptr;
    if(Row)Row->Last=FPlatformTime::Seconds();
#endif
    Print.frame(Story,C->SizeX,C->SizeY);
#if !UE_BUILD_SHIPPING
    if(Row){Row->Layout+=Row->Lap();++Row->Draws;Row->Groups+=int32(Print.groups.size());}
#endif
    auto Point=[this](siraj::Point2 P){return FVector2D(Print.left+P.x*Print.scale,Print.top+P.y*Print.scale);};
    auto UV=[](siraj::Point2 P){return FVector2D(P.x,P.y);};
    auto Tint=[](siraj::Ink I){
        uint32 M=I.color;
        auto C0=FLinearColor::FromSRGBColor(FColor((M>>16)&255,(M>>8)&255,M&255));
        C0.A=I.alpha;return C0;
    };
    for(auto& G:Print.groups){
        UTexture2D* Sheet=Pages[int(G.sheet)].Get();
        if(!Sheet||!Sheet->GetResource()||G.count<3)continue;
        Triangles.SetNumUninitialized(G.count/3,EAllowShrinking::No);
        for(unsigned i=0;i<G.count;i+=3){
            const auto* Src=Print.points.data()+G.offset+i;auto& T=Triangles[i/3];
            T.V0_Pos=Point(Src[0].pos);T.V0_UV=UV(Src[0].uv);T.V0_Color=Tint(Src[0].color);
            T.V1_Pos=Point(Src[1].pos);T.V1_UV=UV(Src[1].uv);T.V1_Color=Tint(Src[1].color);
            T.V2_Pos=Point(Src[2].pos);T.V2_UV=UV(Src[2].uv);T.V2_Color=Tint(Src[2].color);
        }
        FCanvasTriangleItem Item(Triangles,Sheet->GetResource());
        Item.BlendMode=SE_BLEND_Translucent;
        C->DrawItem(Item);
    }
#if !UE_BUILD_SHIPPING
    if(Row)Row->Canvas+=Row->Lap();
#endif
}
