#include "FoodService/Pool/ServingDishPoolSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "FoodService/Data/FoodDefinition.h"
#include "FoodService/Items/ServingDishActor.h"

AServingDishActor* UServingDishPoolSubsystem::AcquireDish(
    TSubclassOf<AServingDishActor> DishClass,
    const FTransform& Transform)
{
    UWorld* World = GetWorld();

    if (bShuttingDown
        || !World
        || !World->IsGameWorld()
        || !DishClass
        || DishClass->HasAnyClassFlags(CLASS_Abstract)
        || Transform.ContainsNaN())
    {
        return nullptr;
    }

    const AServingDishActor* Defaults =
        DishClass->GetDefaultObject<AServingDishActor>();

    if (!IsValid(Defaults->GetAllowedFood())
        || !IsValid(Defaults->GetMesh()->GetStaticMesh()))
    {
        return nullptr;
    }

    AServingDishActor* Dish = nullptr;

    // 요청한 BP와 같은 종류의 그릇만 꺼낸다.
    for (int32 Index = AvailableDishes.Num() - 1; Index >= 0; --Index)
    {
        AServingDishActor* Candidate = AvailableDishes[Index].Get();

        if (!IsValid(Candidate) || Candidate->IsActorBeingDestroyed())
        {
            AvailableDishes.RemoveAtSwap(Index);
            continue;
        }

        if (Candidate->GetClass() == DishClass.Get())
        {
            Dish = Candidate;
            AvailableDishes.RemoveAtSwap(Index);
            break;
        }
    }

    if (!Dish)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride =
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

        Params.ObjectFlags |= RF_Transient;

        // 서브레벨이 내려가도 풀에 보관한 그릇은 유지한다.
        Params.OverrideLevel = World->PersistentLevel;

        Dish = World->SpawnActor<AServingDishActor>(
            DishClass.Get(),
            FTransform::Identity,
            Params);

        if (!IsValid(Dish))
        {
            return nullptr;
        }

        Dish->PoolOwner = this;
        Dish->ResetForPool();
    }

    Dish->ActivateFromPool(Transform);
    return Dish;
}

bool UServingDishPoolSubsystem::ReleaseDish(
    AServingDishActor* Dish,
    const FGuid& ExpectedLeaseId)
{
    if (bShuttingDown
        || !IsValid(Dish)
        || Dish->IsActorBeingDestroyed()
        || Dish->GetWorld() != GetWorld()
        || Dish->PoolOwner.Get() != this
        || !Dish->MatchesLease(ExpectedLeaseId)
        || Dish->IsCarried())
    {
        return false;
    }

    Dish->ResetForPool();

    AvailableDishes.RemoveAll(
        [](const TObjectPtr<AServingDishActor>& Entry)
        {
            return !IsValid(Entry.Get())
                || Entry->IsActorBeingDestroyed();
        });

    if (AvailableDishes.Num() >= MaxRetainedDishes)
    {
        Dish->Destroy();
    }
    else
    {
        AvailableDishes.Add(Dish);
    }

    return true;
}

void UServingDishPoolSubsystem::Deinitialize()
{
    bShuttingDown = true;
    AvailableDishes.Reset();

    // 액터는 월드 종료 과정에서 함께 정리된다.
    Super::Deinitialize();
}
