#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "RoundArmNeck.h"
#include "RoundPerformance.generated.h"

struct FRingExpression
{
    float Blink=0,Alert=0,Breath=0,Speech=0,Press=0,Smile=0,Pain=0,LookDown=0,Side=0;
    FVector Eyes{0,12.5,169.55};
    FRingNeck Collar;
};

UCLASS(Transient)
class URoundPerformance final : public UAnimInstance
{
    GENERATED_BODY()
public:
    FRingExpression Expression;
protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};
