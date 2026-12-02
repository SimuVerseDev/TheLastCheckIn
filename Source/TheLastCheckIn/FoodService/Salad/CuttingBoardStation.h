#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/Interaction/Interactable.h"
#include "CuttingBoardStation.generated.h"

class AFoodItemActor;
class UBoxComponent;
class UFoodDefinition;
class UFoodSnapSlotComponent;
class USceneComponent;
class UStaticMeshComponent;
class USoundBase;
class USoundAttenuation;

// 원재료 → 손질본 규칙
USTRUCT(BlueprintType)
struct THELASTCHECKIN_API FFoodCutRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cutting")
	TObjectPtr<UFoodDefinition> RawFood = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cutting")
	TObjectPtr<UFoodDefinition> CutFood = nullptr;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnFoodCut, AFoodItemActor*, CutFood);

/*
원재료를 든 채 E를 누르면 도마 위에 올린다.
칼(UKitchenKnifeComponent)을 든 채 도마 위 재료를 바라보고 E를 누르면 손질본으로 교체된다.
좌클릭으로 도마 위 음식을 꺼낸다. 칸에 음식이 없으면 도마 위에 놓인 다른 물건(칼, 그릇 등)을 집는다.
InteractionBounds가 음식을 감싸므로 음식을 바라봐도 도마가 선택된다.
*/
UCLASS()
class THELASTCHECKIN_API ACuttingBoardStation : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	ACuttingBoardStation();

	UFUNCTION(BlueprintPure, Category = "Food|Cutting")
	AFoodItemActor* GetFood() const;

	UPROPERTY(BlueprintAssignable, Category = "Food|Cutting")
	FOnFoodCut OnFoodCut;

	/*
	Interact : E키
	*/
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual bool CanInteractWhileCarrying_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(AActor* Interactor) const override;
	virtual void Interact_Implementation(AActor* Interactor) override;

	/*
	Use : 좌클릭으로 도마 위 음식 꺼내기
	*/
	virtual bool CanUse_Implementation(AActor* Interactor) const override;
	virtual FText GetUsePrompt_Implementation(AActor* Interactor) const override;
	virtual bool Use_Implementation(AActor* Interactor) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BoardMesh;

	// 재료 손질에 성공했을 때 도마 위치에서 한 번 재생한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Food|Audio")
	TObjectPtr<USoundBase> CutSound;

	// 칼소리의 거리 감쇠 설정.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Food|Audio")
	TObjectPtr<USoundAttenuation> CutSoundAttenuation;

	// 도마 위 음식을 바라봐도 도마가 선택되도록 감싸는 범위
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> InteractionBounds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Food|Cutting")
	TObjectPtr<UFoodSnapSlotComponent> CutSlot;

	// 이 범위 안에 멈춰 있는 손질 가능한 원재료는 도마 위로 자동으로 올라간다. (범위 표시용, 충돌 없음)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Food|Cutting")
	TObjectPtr<UBoxComponent> SnapArea;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food|Cutting|AutoSnap")
	bool bAutoSnap = true;

	// 자동 스냅 검사 주기
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cutting|AutoSnap", meta = (ClampMin = "0.05", Units = "s"))
	float AutoSnapInterval = 0.2f;

	// 이 속도보다 느리게 움직이는 음식만 스냅한다. 던져서 날아가는 중에는 붙지 않는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cutting|AutoSnap", meta = (ClampMin = "0.0", Units = "cm/s"))
	float AutoSnapMaxSpeed = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cutting")
	TArray<FFoodCutRule> CutRules;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food|Cutting")
	FText PlacePrompt = NSLOCTEXT("Food", "PlaceOnCuttingBoard", "도마에 올리기");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food|Cutting")
	FText CutPrompt = NSLOCTEXT("Food", "CutFood", "자르기");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food|Cutting")
	FText TakePrompt = NSLOCTEXT("Food", "TakeFromCuttingBoard", "꺼내기");

private:
	const FFoodCutRule* FindRule(const UFoodDefinition* RawFood) const;

	// 빈 도마에 손에 든 원재료를 올릴 수 있는지
	bool CanPlaceHeldFood(AActor* Interactor) const;

	// 칼을 들고 있고 도마 위 음식이 손질 가능한지
	bool CanCut(AActor* Interactor) const;

	void CutCurrentFood();

	// 좌클릭으로 집을 대상. 도마 칸의 음식이 우선이고, 없으면 InteractionBounds 안에 놓인
	// 집을 수 있는 다른 물건(칼, 그릇, 칸에 못 들어간 음식 등) 중 가장 가까운 것을 고른다.
	AActor* FindUseTarget(AActor* Interactor) const;

	// SnapArea 안의 손질 가능한 원재료를 찾아 빈 도마에 올린다.
	void TryAutoSnap();

	FTimerHandle AutoSnapTimer;

	bool bCutting = false;
};
