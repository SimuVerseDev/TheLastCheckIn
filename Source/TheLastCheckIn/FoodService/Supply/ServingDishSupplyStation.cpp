#include "FoodService/Supply/ServingDishSupplyStation.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "FoodService/Items/ServingDishActor.h"
#include "FoodService/Pool/ServingDishPoolSubsystem.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKCarryComponent.h"

AServingDishSupplyStation::AServingDishSupplyStation()
{
    PrimaryActorTick.bCanEverTick = false;

    StationMesh = CreateDefaultSubobject<UStaticMeshComponent>(
        TEXT("StationMesh"));

    SetRootComponent(StationMesh);
    StationMesh->SetCollisionProfileName(TEXT("BlockAll"));

    PickupPoint = CreateDefaultSubobject<USceneComponent>(
        TEXT("PickupPoint"));

    PickupPoint->SetupAttachment(StationMesh);
    PickupPoint->SetRelativeLocation(FVector(0.0, 0.0, 50.0));
}

bool AServingDishSupplyStation::CanInteract_Implementation(
    AActor* Interactor) const
{
    const UHKCarryComponent* Carry = IsValid(Interactor)
        ? Interactor->FindComponentByClass<UHKCarryComponent>()
        : nullptr;

    return !bDispensing
        && DishClass
        && IsValid(Carry)
        && Interactor->GetWorld() == GetWorld()
        && !Carry->IsCarrying();
}

FText AServingDishSupplyStation::GetInteractPrompt_Implementation(
    AActor* Interactor) const
{
    return NSLOCTEXT("Serving", "TakeEmptyDish", "접시 꺼내기");
}

void AServingDishSupplyStation::Interact_Implementation(
    AActor* Interactor)
{
    if (!CanInteract_Implementation(Interactor))
    {
        return;
    }

    TGuardValue<bool> DispensingGuard(bDispensing, true);

    UServingDishPoolSubsystem* Pool =
        GetWorld()->GetSubsystem<UServingDishPoolSubsystem>();

    if (!IsValid(Pool))
    {
        return;
    }

    AServingDishActor* Dish = Pool->AcquireDish(
        DishClass,
        PickupPoint->GetComponentTransform());

    if (!IsValid(Dish))
    {
        return;
    }

    const FGuid Lease = Dish->GetLeaseId();

    if (!Dish->Use_Implementation(Interactor))
    {
        // 손에 들지 못한 접시는 다시 풀에 보관한다.
        Pool->ReleaseDish(Dish, Lease);
    }
}
