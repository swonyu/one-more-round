#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Engine/AssetUserData.h"
#include "RoundArmSolve.h"
#include "RoundArmPerformance.generated.h"

struct FRoundSession;

UCLASS()
class URoundArmSignature final : public UAssetUserData
{
    GENERATED_BODY()
public:
    static constexpr int32 Current=1;
    UPROPERTY() FName Performer;
    UPROPERTY() int32 Version=0;
};

UCLASS(Transient)
class URoundArmPerformance final : public UAnimInstance
{
    GENERATED_BODY()
public:
    ringarm::Input Frame;
protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};

void InstallRingArms(FRoundSession& Session,int32 Id,const FString& Name);
void PoseRingArms(FRoundSession& Session,int32 Id,bool Live,int32 Tier);
