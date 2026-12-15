#pragma once
#include "CoreMinimal.h"
#include "RoundGame.h"
#include "Press.h"
#include "Spatial.h"
#include "RoundPad.h"
#include "RoundTape.h"
#include "RoundSavePolicy.h"
#include "UObject/StrongObjectPtr.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundWaveProcedural.h"
class ARoundController;
class ACameraActor;
class UProceduralMeshComponent;
class ULightComponent;
class USkyLightComponent;
class UAudioComponent;
class UCanvas;
class UExponentialHeightFogComponent;
class UMaterialInterface;
DECLARE_LOG_CATEGORY_EXTERN(LogTideway,Log,All);

class USkeletalMeshComponent;
class UGroomComponent;
class UMaterialInstanceDynamic;
struct FRoundActorFace {
    USkeletalMeshComponent* Mesh=nullptr;
    USkeletalMeshComponent* Arms=nullptr;
    int32 ArmLevels=0,ArmLevel=0;
    bool ArmsShown=false;
    TArray<UGroomComponent*> Hair;
    UMaterialInstanceDynamic* FaceSkin=nullptr;
    UMaterialInstanceDynamic* BodySkin=nullptr;
    int32 WetStep=-1;
    FVector Anchor{0,12.5,169.55};
    bool Attempted=false,Shown=false;
    int Detail=-1;
};
struct FRoundSession
{
    siraj::Game Story;
    siraj::Press Print;
    siraj::Score Music;
#if PLATFORM_MAC && !UE_BUILD_SHIPPING
    FRoundTape Tape;
#endif
    FRoundPad Pad;
    ARoundController* PC=nullptr;
    ACameraActor* Lens=nullptr;
    AActor* Set=nullptr;
    UProceduralMeshComponent* Stage=nullptr;
    UProceduralMeshComponent* Horizon=nullptr;
    UProceduralMeshComponent* People=nullptr;
    UExponentialHeightFogComponent* Haze=nullptr;
    TArray<ULightComponent*> Lamps;
    USkyLightComponent* BayLight=nullptr;
    TStrongObjectPtr<UTexture2D> Pages[3];
    TStrongObjectPtr<UMaterialInterface> Ground;
    TStrongObjectPtr<UMaterialInterface> Dermis;
    TStrongObjectPtr<USoundWaveProcedural> Stream;
    UAudioComponent* Player=nullptr;
    TArray<int16> Samples;
    TArray<int32> Strip;
    TArray<FCanvasUVTri> Triangles;
    round_save::Journal Saves;
    int Version=-1,LastQuality=-1,Full=-1,Width=0,Height=0;
    float PointerX=-10,PointerY=-10;
    uint32 LastAxis=0;
    FDelegateHandle Activation;
    TAtomic<bool> Deactivated{false};
    bool AwaitNeutral=false;
    bool Active=true,Visible=false,Started=false,IsCheck=false,FirstSound=true;
    int64 Frames=0;
#if !UE_BUILD_SHIPPING
    // Opt in with -OMRFrameCost. No logging or allocations in the sampled loop.
    struct FCost {
        uint64 EngineFrame=0;
        double Start=0,Last=0,Wall=-1,Delta=0,Input=0,Sim=0,Settings=0,CastLoad=0,Scene=0,Set=0,Transfer=0,Pose=0,Aux=0;
        double Layout=0,Canvas=0,GT=-1,GTWait=-1,RT=-1,RTWait=-1,RHI=-1,GPU=-1;
        int32 Page=0,Version=0,Quality=0,Shot=0,Verts=0,Tris=0,Live=0,Grooms=0,HiddenGroomTicks=0,Draws=0,Groups=0;
        double Lap(){
            const double Now=FPlatformTime::Seconds(),Ms=1000.*(Now-Last);
            Last=Now;return Ms;
        }
    };
    TArray<FCost> Costs;
    FCost* Cost=nullptr;
    int32 CostLimit=0;
    void BeginCost(float Dt);
    void DumpCosts()const;
#endif
    double StartTime=0;
    FString Scenario;
    int QAFrame=0,QAState=0,QAWait=0;
    void Begin(ARoundController* Owner);
    void End();
    void Update(float Dt);
    void Draw(UCanvas* Canvas);
    void SpawnSet();
    void RenderSet();
    FRoundActorFace Faces[9];
    void PrepareFaces();
    void AnimateFaces();
    void Lights();
    void Quality();
    void Sound();
    void Save(bool Quitting=false);
    void Load();
    void Exercise(siraj::Controls& Keys);
    siraj::Controls Poll(float Dt);
    bool OpenData(const TCHAR* File,TArray<uint8>& Out)const;
};
