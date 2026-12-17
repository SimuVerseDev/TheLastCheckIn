#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Blueprint/UserWidget.h"
#include "Core/GameFlow/Enums/HotelPhaseTypes.h"
#include "TimerManager.h"
#include "NightFlowComponent.generated.h"

class APlayerController;
class UInputComponent;
class UPlayerInteractionComponent;
class UHotelPhaseSubsystem;
class UDailySettlementSubsystem;
class USettlementWidget;

// Bound to the existing phase subsystem in BeginPlay; no clock jumps are needed.
DECLARE_DELEGATE(FRequestSleepSettlement);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FNightRunCompleted, int32, Day);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FNightDayTransitionFinished);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FNightInputLockChanged, bool, bLocked);

UCLASS()
class THELASTCHECKIN_API UNightBlackoutWidget : public UUserWidget
{
	GENERATED_BODY()
protected:
	virtual void NativeOnInitialized() override;
};

// Native, non-interactive prompt; no Widget Blueprint is required.
UCLASS()
class THELASTCHECKIN_API UNightSleepPromptWidget : public UUserWidget
{
	GENERATED_BODY()
protected:
	virtual void NativeOnInitialized() override;
};

// The project's PlayerController owns this component automatically.
UCLASS(ClassGroup=(Night), meta=(BlueprintSpawnableComponent))
class THELASTCHECKIN_API UNightFlowComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UNightFlowComponent();
	UFUNCTION(BlueprintPure, Category="Night")
	static UNightFlowComponent* FindForActor(AActor* Actor);
	// Prompt availability does not require the settlement UI or sleep-entry binding.
	UFUNCTION(BlueprintPure, Category="Night") bool CanShowSleepPrompt() const;
	// Actual sleep still requires all settlement dependencies to be ready.
	UFUNCTION(BlueprintPure, Category="Night") bool CanSleep() const;
	UFUNCTION(BlueprintCallable, Category="Night") bool RequestSleep();

	// Bound automatically; exposed for native integrations using a custom phase handler.
	FRequestSleepSettlement RequestSleepSettlement;
	UPROPERTY(BlueprintAssignable, Category="Night") FNightRunCompleted OnRunCompleted;

	// 화면 전환이 끝난 뒤 조준점 등 게임 UI를 복원합니다.
	UPROPERTY(BlueprintAssignable, Category="Night|UI")
	FNightDayTransitionFinished OnDayTransitionFinished;

	UFUNCTION(BlueprintPure, Category="Night|UI")
	bool IsDayTransitioning() const { return TransitionStage != EDayTransitionStage::None; }

	// 잠자기부터 다음 날 화면 전환이 끝날 때까지 게임 UI를 숨깁니다.
	UPROPERTY(BlueprintAssignable, Category="Night|UI")
	FNightInputLockChanged OnInputLockChanged;

	UFUNCTION(BlueprintPure, Category="Night|UI")
	bool IsInputLocked() const { return bInputLocked; }

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	UPROPERTY(EditAnywhere, Category="Night|UI") TSubclassOf<USettlementWidget> SettlementWidgetClass;
	UPROPERTY(EditAnywhere, Category="Night|Sleep", meta=(ClampMin="0.01", Units="s"))
	float BlackoutSeconds = 0.5f;

	// 다음 날 시작 버튼을 누른 뒤 화면이 검어지는 시간입니다.
	UPROPERTY(EditAnywhere, Category="Night|Transition", meta=(ClampMin="0.01", Units="s"))
	float FadeToBlackSeconds = 0.35f;

	// 다음 날로 전환한 뒤 검은 화면을 유지하는 시간입니다.
	UPROPERTY(EditAnywhere, Category="Night|Transition", meta=(ClampMin="0.0", Units="s"))
	float BlackHoldSeconds = 0.15f;

	// 검은 화면이 사라지고 게임 화면이 나타나는 시간입니다.
	UPROPERTY(EditAnywhere, Category="Night|Transition", meta=(ClampMin="0.01", Units="s"))
	float FadeFromBlackSeconds = 0.5f;

private:
	enum class EDayTransitionStage : uint8
	{
		None,
		FadeToBlack,
		HoldBlack,
		FadeFromBlack
	};

	APlayerController* GetPlayerController() const;
	void FinishBlackout();
	void ShowSettlement();
	void ConfirmSettlement();
	void UpdateDayTransition(float DeltaTime);
	void FinishDayTransition();
	void LockInput();
	void UnlockInput();
	void ClearPresentation();
	void SetSleepPromptVisible(bool bVisible);
	UFUNCTION() void HandlePhaseChanged(EHotelPhase OldPhase, EHotelPhase NewPhase);
	UFUNCTION() void HandleDayStarted(int32 Day);
	UFUNCTION() void HandleRunCompleted(int32 Day);

	UPROPERTY() TObjectPtr<UHotelPhaseSubsystem> Phase;
	UPROPERTY() TObjectPtr<UDailySettlementSubsystem> Settlement;
	UPROPERTY() TObjectPtr<USettlementWidget> SettlementWidget;
	UPROPERTY() TObjectPtr<UNightBlackoutWidget> BlackoutWidget;
	UPROPERTY() TObjectPtr<UNightSleepPromptWidget> SleepPromptWidget;
	UPROPERTY() TObjectPtr<UInputComponent> InputBlocker;
	TWeakObjectPtr<APlayerController> LockedController;
	TWeakObjectPtr<UPlayerInteractionComponent> PausedInteraction;
	FTimerHandle BlackoutTimer;
	EDayTransitionStage TransitionStage = EDayTransitionStage::None;
	float TransitionElapsed = 0.0f;
	bool bCommittingNextDay = false;
	bool bBlackout = false;
	bool bInputLocked = false;
	bool bInteractionWasTicking = false;
	bool bPreviousCursor = false;
	bool bRunCompleted = false;
};
