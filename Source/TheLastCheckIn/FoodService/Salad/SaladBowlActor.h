#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/Interaction/Interactable.h"
#include "SaladBowlActor.generated.h"

class AFoodItemActor;
class UFoodDefinition;
class UPrimitiveComponent;
class AServingDishActor;

// 그릇에 넣을 수 있는 재료와, 넣었을 때 보여줄 그릇 안 메시 컴포넌트
USTRUCT(BlueprintType)
struct THELASTCHECKIN_API FSaladBowlIngredient
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Salad")
	TObjectPtr<UFoodDefinition> Food = nullptr;

	// BP에 추가한 컴포넌트 이름 (예: lettuce_chopped, tomato_slice)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Salad")
	FName DisplayComponentName;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSaladIngredientAdded, UFoodDefinition*, Food);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSaladBowlFilled);

/*
손질된 재료를 든 채 그릇을 보고 E를 누르면 재료가 그릇에 들어간다.
들어간 음식은 풀에 반환되고, 그릇 안에 미리 배치해 둔 해당 재료 메시가 보이게 된다.
컴포넌트는 BP(BP_saladBowl)에서 구성하며, 이 클래스는 이름으로 찾아 표시만 바꾼다.
*/
UCLASS()
class THELASTCHECKIN_API ASaladBowlActor : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	ASaladBowlActor();

	UFUNCTION(BlueprintPure, Category = "Food|Salad")
	bool HasIngredient(const UFoodDefinition* Food) const
	{
		return AddedFoods.Contains(Food);
	}

	UFUNCTION(BlueprintPure, Category = "Food|Salad")
	bool HasAllIngredients() const;

	UFUNCTION(BlueprintPure, Category = "Food|Salad")
	int32 GetAddedCount() const
	{
		return AddedFoods.Num();
	}

	// 그릇을 비우고 재료 메시를 다시 숨긴다.
	UFUNCTION(BlueprintCallable, Category = "Food|Salad")
	void ResetBowl();

	UPROPERTY(BlueprintAssignable, Category = "Food|Salad")
	FOnSaladIngredientAdded OnIngredientAdded;

	// 모든 재료가 들어갔을 때 한 번 호출된다.
	UPROPERTY(BlueprintAssignable, Category = "Food|Salad")
	FOnSaladBowlFilled OnBowlFilled;

	/*
	Interact : E키
	*/
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual bool CanInteractWhileCarrying_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(AActor* Interactor) const override;
	virtual void Interact_Implementation(AActor* Interactor) override;

protected:
	virtual void BeginPlay() override;

    // 완성 샐러드를 담아 꺼낼 서빙용 그릇.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Salad|Serving")
    TSubclassOf<AServingDishActor> ServingDishClass;

    // 완성 샐러드 음식 데이터.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Salad|Serving")
    TObjectPtr<UFoodDefinition> CompletedFood;

    // 조립용 볼을 기준으로 완성 그릇이 나오는 위치.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Salad|Serving")
    FTransform ServingTransform = FTransform(
        FRotator::ZeroRotator,
        FVector(0.0, 0.0, 50.0),
        FVector::OneVector);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Salad")
	TArray<FSaladBowlIngredient> Ingredients;

	// 시작할 때 숨길 추가 컴포넌트 (예: 완성 샐러드 메시 salad)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Salad")
	TArray<FName> HiddenOnStartComponentNames;

	// 모든 재료가 들어가면 재료 메시를 숨기고 이 컴포넌트를 보여준다. 비워 두면 재료 메시를 그대로 둔다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Salad")
	FName CompletedComponentName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food|Salad")
	FText AddPrompt = NSLOCTEXT("Food", "AddToSaladBowl", "그릇에 넣기");

private:
    bool CanTakeCompletedSalad(AActor* Interactor) const;
    bool TryTakeCompletedSalad(AActor* Interactor);

	// 손에 직접 든 음식 (접시째 든 경우는 제외)
	static AFoodItemActor* FindHeldFood(const AActor* Interactor);

	const FSaladBowlIngredient* FindIngredient(const UFoodDefinition* Food) const;

	bool CanAdd(const AFoodItemActor* Food) const;

	void SetComponentShown(FName ComponentName, bool bShown);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UFoodDefinition>> AddedFoods;

	bool bAdding = false;
};
