#pragma once

#include "CoreMinimal.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKPhysicsPickupActor.h"
#include "ServingDishActor.generated.h"

class AFoodItemActor;
class UFoodDefinition;
class UFoodSnapSlotComponent;
class UServingDishPoolSubsystem;

UCLASS()
class THELASTCHECKIN_API AServingDishActor : public AHKPhysicsPickupActor
{
    GENERATED_BODY()

    friend class UServingDishPoolSubsystem;

public:
    AServingDishActor();

    UFoodDefinition* GetAllowedFood() const
    {
        return AllowedFood.Get();
    }

    // 현재 담긴 음식이 서빙 가능한 상태이면 음식 정보를 반환한다.
    UFoodDefinition* GetServingFood() const;

    // 완성된 음식을 빈 그릇에 넣는다.
    bool TryPlacePreparedFood(AFoodItemActor* Food);

    // 식사 중에는 그릇을 다시 집지 못하게 한다.
    void SetDinnerServed(bool bServed);

    FGuid GetLeaseId() const
    {
        return LeaseId;
    }

    bool MatchesLease(const FGuid& ExpectedLeaseId) const
    {
        return bActive
            && ExpectedLeaseId.IsValid()
            && LeaseId == ExpectedLeaseId;
    }

    virtual bool CanInteract_Implementation(
        AActor* Interactor) const override;

    virtual bool CanInteractWhileCarrying_Implementation(
        AActor* Interactor) const override;

    virtual FText GetInteractPrompt_Implementation(
        AActor* Interactor) const override;

    virtual void Interact_Implementation(
        AActor* Interactor) override;

    virtual bool CanUse_Implementation(
        AActor* Interactor) const override;

    virtual bool Use_Implementation(
        AActor* Interactor) override;

protected:
    virtual void EndPlay(
        const EEndPlayReason::Type EndPlayReason) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Serving")
    TObjectPtr<UFoodSnapSlotComponent> FoodSlot;

    // 이 그릇에 담을 수 있는 완성 음식.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Serving")
    TObjectPtr<UFoodDefinition> AllowedFood;

private:
    bool CanAddFood(const AFoodItemActor* Food) const;
    void ClearFood();
    void ActivateFromPool(const FTransform& Transform);
    void ResetForPool();

    UPROPERTY(Transient)
    TWeakObjectPtr<UServingDishPoolSubsystem> PoolOwner;

    FGuid LeaseId;

    bool bActive = false;
    bool bDinnerServed = false;
    bool bPlacingFood = false;
};
