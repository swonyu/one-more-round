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
class UAudioComponent;
class UCanvas;
class UExponentialHeightFogComponent;
class UMaterialInterface;
DECLARE_LOG_CATEGORY_EXTERN(LogTideway,Log,All);

class USkeletalMeshComponent;
class UGroomComponent;
struct FRoundActorFace {
    USkeletalMeshComponent* Mesh=nullptr;
    USkeletalMeshComponent* Arms=nullptr;
    int32 ArmLevels=0,ArmLevel=0;
    bool ArmsShown=false;
    TArray<UGroomComponent*> Hair;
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
    bool Active=true,Visible=false,Started=false,IsCheck=false,FirstSound=true;
    int64 Frames=0;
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
