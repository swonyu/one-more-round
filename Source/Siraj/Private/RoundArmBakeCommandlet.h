#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "RoundArmBakeCommandlet.generated.h"

// Run explicitly from the editor. The runtime only opens the derived asset.
UCLASS()
class URoundArmBakeCommandlet final : public UCommandlet
{
    GENERATED_BODY()
public:
    URoundArmBakeCommandlet();
    virtual int32 Main(const FString& Params) override;
};
