#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "RoundHairBakeCommandlet.generated.h"

// Runs only when invoked by the editor. Does not alter the face or stock groom.
UCLASS()
class URoundHairBakeCommandlet final : public UCommandlet
{
    GENERATED_BODY()
public:
    URoundHairBakeCommandlet();
    virtual int32 Main(const FString& Params) override;
};
