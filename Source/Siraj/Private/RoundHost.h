#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "RoundHost.generated.h"

struct FRoundSession;
UCLASS()
class ARoundGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ARoundGameMode();
};

UCLASS()
class ARoundController : public APlayerController
{
    GENERATED_BODY()
public:
    ARoundController();
    virtual void BeginPlay() override;
    virtual void PlayerTick(float DeltaTime) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    void PaintOverlay(UCanvas* Surface);
private:
    TSharedPtr<FRoundSession> Session;
};

UCLASS()
class ARoundHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};
