#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "OrcenGameMode.generated.h"

class AOrcenFighter;
DECLARE_MULTICAST_DELEGATE_OneParam(FOrcenBellRung, AOrcenFighter&);

USTRUCT()
struct FOrcenGuardSpawn
{
    GENERATED_BODY()

    UPROPERTY() int32 Kind = 0;
    UPROPERTY() FVector Start = FVector::ZeroVector;
    UPROPERTY() float Yaw = 0.f;
    UPROPERTY() FVector PatrolOffset = FVector::ZeroVector;
    UPROPERTY() FVector SecondaryPostOffset = FVector::ZeroVector;
    UPROPERTY() FVector SecondaryPatrolOffset = FVector::ZeroVector;
    UPROPERTY() bool bBellOnRecognition = false;
    UPROPERTY() bool bBellOnCasualty = false;
};

UCLASS(Config=Game)
class ORCEN_API AOrcenGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AOrcenGameMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
    virtual void BeginPlay() override;
    static constexpr int32 MaxRosterKind = 9;
    static const TCHAR* KindName(int32 Kind);
    void RegisterEnemy(AOrcenFighter& Enemy);
    const TMap<int32,FString>& GuardNames() const { return Names; }
    int32 InitialCount() const { return ExpectedGuards; }
    TConstArrayView<FOrcenGuardSpawn> DefaultBystanderRoster() const;
    FVector BellPoint() const;
    bool CanRingBell() const { return Bell && !bBellRung; }
    bool HasBellRung() const { return bBellRung; }
    FOrcenBellRung OnBellRung;
    UPROPERTY(Config) float BellRecognitionMultiplier = 1.5f;
    void RingBell(AOrcenFighter& Ringer, AOrcenFighter& Player);
private:
    UPROPERTY(Transient) TObjectPtr<AActor> WestGate;
    UPROPERTY(Transient) TObjectPtr<AActor> Bell;
    UPROPERTY(Config) TArray<FTransform> HideBoxes;
    UPROPERTY(Config) FVector BellFloor = FVector(2160.,0.,0.);
    UPROPERTY(Config) bool bEnableBell = true;
    bool bBellRung = false;
    UPROPERTY(Config) bool bReplaceRoster = false;
    UPROPERTY(Config) TArray<FOrcenGuardSpawn> Roster;
    int32 ExpectedGuards = 0;
    int32 NextGuardId = 1;
    TMap<int32,FString> Names;
    TMap<int32,TWeakObjectPtr<AOrcenFighter>> Registered;
    TMap<int32,int32> KindCounts;
};

UCLASS()
class ORCEN_API AOrcenController : public APlayerController
{
    GENERATED_BODY()
public:
    virtual void SetupInputComponent() override;
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;
    virtual void FlushPressedKeys() override;
    bool bGamepadHints = true;
private:
    TSet<FKey> HeldButtons;
    TSet<FKey> MenuPresses;
    TSet<FKey> PendingParries;
    void DispatchParry(FKey Key);
};

UCLASS()
class ORCEN_API AOrcenHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void DrawHUD() override;
    bool HandleMenuKey(const FKey& Key, bool bRepeat);
    bool IsMenuOpen() const { return bMenu; }
private:
    bool bMenu = false;
    int32 Page = 0;
    int32 Row = 0;
    FString Notice;
    FString CaptureStatus;
    double CaptureStatusUntil = 0.;
    void SaveCapture();
    void ToggleMenu();
    void DrawMenu();
    void ChangeValue(int32 Direction);
    void ChangePage(int32 Direction);
    void Restart();
    void Preset(bool bSave);
    float Scale = 1.f;
    float W = 0.f, H = 0.f;
    void Rect(float X, float Y, float Width, float Height, FLinearColor Color);
    void Label(const FString& Text, float X, float Y, FLinearColor Color, float Size = 1.f, bool Center = false);
};
