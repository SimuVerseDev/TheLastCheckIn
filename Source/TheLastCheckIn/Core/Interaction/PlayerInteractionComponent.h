#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PlayerInteractionComponent.generated.h"

class UInputAction;
class UEnhancedInputComponent;
class IInteractionExtension;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHKOnUsed, AActor*, Target);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FHKOnFocusChanged, AActor*, NewFocus, const FText&, Prompt);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHKOnHoldProgress, float, Alpha);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHKOnPromptChanged, const FText&, Prompt);

UCLASS(ClassGroup=(Interaction), meta=(BlueprintSpawnableComponent))
class THELASTCHECKIN_API UPlayerInteractionComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UPlayerInteractionComponent();
	
	UPROPERTY(BlueprintAssignable, Category="Interaction")
	FHKOnFocusChanged OnFocusChanged;
	UPROPERTY(BlueprintAssignable, Category="Interaction")
	FHKOnHoldProgress OnHoldProgress;
	UPROPERTY(BlueprintAssignable, Category="Interaction")
	FHKOnPromptChanged OnPromptChanged;
	
	UPROPERTY(BlueprintAssignable, Category="Interaction")
	FHKOnUsed OnUsed;

	UFUNCTION(BlueprintPure, Category="Interaction")
	AActor* GetFocusedActor() const
	{
		return FocusedActor.Get();
	}
	
	bool HasActiveInteraction()
	{
		return GetActiveInteraction() != nullptr;
	}

	// 현재 진행 중인 상호작용 액터를 다른 컴포넌트에서도 조회합니다.
	AActor* GetActiveInteraction();

	// 입력을 잠그기 전에 포커스, 누르기 진행 상태, 안내 문구를 지웁니다.
	void ClearInteractionFeedback();

protected:
	UPROPERTY(EditAnywhere, Category="Interaction",  meta=(ClampMin=0, Units="cm"))
	float InteractRange = 250.0f;
	
	UPROPERTY(EditAnywhere, Category="Interaction",  meta=(ClampMin=0, Units="cm"))
	float TraceRadius = 8.0f;
	
	UPROPERTY(EditAnywhere, Category="Interaction")
	TEnumAsByte<ECollisionChannel> TraceChannel = ECC_Visibility;
	
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> InteractAction;

	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> UseAction;

	void UpdatePrompt();
	// bool bShowDebugPrompt = true;
	
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	
private:
	APlayerController* GetOwningPlayerController() const;
	
	static bool IsInteractable(AActor* Actor);
	bool CanFocus(AActor* Actor) const;
	bool IsFocusBlockedFor(AActor* Target, bool bAllowExceptions = true) const;

	void EnsureInputSetup(APlayerController* PC);
	void UpdateFocus(APlayerController* PC);
	void SetFocus(AActor* NewFocus);
	void UpdateHold(float DeltaTime);
	void CancelHold();
	void ShowDebugPrompt() const;
	void HandleInteractStarted();
	void ExecuteInteraction(AActor* Target);
	void HandleUseStarted();
	void HandleUseCompleted();

	bool IsActionKeyDown(const UInputAction* Action) const;
	TArray<IInteractionExtension*> GetExtensions() const;
	
	UPROPERTY(Transient)
	TObjectPtr<UEnhancedInputComponent> InteractionInput;
	TWeakObjectPtr<APlayerController> InputOwner;
	TWeakObjectPtr<AActor> FocusedActor;
	TWeakObjectPtr<AActor> ActiveInteraction;
	TWeakObjectPtr<AActor> HoldTarget;
	float HoldElapsed = 0.0f;
	float HoldDuration = 0.0f;
	
	FString LastPrompt;
	void HandleNotebookClose();
	
};
