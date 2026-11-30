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
좌클릭으로 도마 위 음식을 꺼낸다.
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
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BoardMesh;

	// 도마 위 음식을 바라봐도 도마가 선택되도록 감싸는 범위
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> InteractionBounds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Food|Cutting")
	TObjectPtr<UFoodSnapSlotComponent> CutSlot;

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

	bool bCutting = false;
};
