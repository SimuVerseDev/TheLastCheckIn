#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ServingDishPoolSubsystem.generated.h"

class AServingDishActor;

UCLASS()
class THELASTCHECKIN_API UServingDishPoolSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    AServingDishActor* AcquireDish(
        TSubclassOf<AServingDishActor> DishClass,
        const FTransform& Transform);

    bool ReleaseDish(
        AServingDishActor* Dish,
        const FGuid& ExpectedLeaseId);

    virtual void Deinitialize() override;

private:
    UPROPERTY(Transient)
    TArray<TObjectPtr<AServingDishActor>> AvailableDishes;

    static constexpr int32 MaxRetainedDishes = 64;

    bool bShuttingDown = false;
};
