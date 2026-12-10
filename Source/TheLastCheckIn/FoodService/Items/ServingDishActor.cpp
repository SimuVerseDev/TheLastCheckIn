#include "FoodService/Items/ServingDishActor.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "FoodService/Data/FoodDefinition.h"
#include "FoodService/Items/FoodItemActor.h"
#include "FoodService/Placement/FoodPlacement.h"
#include "FoodService/Placement/FoodSnapSlotComponent.h"
#include "FoodService/Pool/FoodPoolSubsystem.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKCarryComponent.h"

AServingDishActor::AServingDishActor()
{
    PrimaryActorTick.bCanEverTick = false;

    bRestUntilPickedUp = true;
    bUprightWhileCarried = true;
    bCanBePickedUp = false;

    PickupPrompt = NSLOCTEXT(
        "Serving", "PickupDish", "서빙용 그릇 들기");

    Mesh->SetRelativeScale3D(FVector::OneVector);
    Mesh->SetSimulatePhysics(false);
    Mesh->SetCanEverAffectNavigation(false);

    FoodSlot = CreateDefaultSubobject<UFoodSnapSlotComponent>(
        TEXT("FoodSlot"));

    FoodSlot->SetupAttachment(Mesh);
    FoodSlot->SetRelativeLocation(FVector(0.0, 0.0, 3.0));
    FoodSlot->Rule = EFoodSlotRule::ReadyToEat;

    // 담은 음식은 그릇과 함께 운반한다.
    FoodSlot->bAllowPickup = false;
}

bool AServingDishActor::CanAddFood(
    const AFoodItemActor* Food) const
{
    return bActive
        && !bDinnerServed
        && !IsCarried()
        && IsValid(AllowedFood.Get())
        && IsValid(Food)
        && Food->GetFoodDefinition() == AllowedFood.Get()
        && Food->IsReadyToEat()
        && FoodSlot->CanAccept(Food);
}

bool AServingDishActor::TryPlacePreparedFood(AFoodItemActor* Food)
{
    return CanAddFood(Food) && FoodSlot->TryPlaceFood(Food);
}

UFoodDefinition* AServingDishActor::GetServingFood() const
{
    if (!bActive || bDinnerServed)
    {
        return nullptr;
    }

    const AFoodItemActor* Food = FoodSlot->GetFood();

    if (!IsValid(Food)
        || !Food->IsReadyToEat()
        || Food->GetFoodDefinition() != AllowedFood.Get())
    {
        return nullptr;
    }

    return AllowedFood.Get();
}

bool AServingDishActor::CanInteract_Implementation(
    AActor* Interactor) const
{
    return !bPlacingFood
        && CanAddFood(FoodPlacement::GetHeldFood(Interactor));
}

bool AServingDishActor::CanInteractWhileCarrying_Implementation(
    AActor* Interactor) const
{
    return CanInteract_Implementation(Interactor);
}

FText AServingDishActor::GetInteractPrompt_Implementation(
    AActor* Interactor) const
{
    return NSLOCTEXT("Serving", "PlaceFood", "음식 담기");
}

void AServingDishActor::Interact_Implementation(AActor* Interactor)
{
    if (!CanInteract_Implementation(Interactor))
    {
        return;
    }

    TGuardValue<bool> PlacingGuard(bPlacingFood, true);

    AFoodItemActor* Food = FoodPlacement::GetHeldFood(Interactor);
    UHKCarryComponent* Carry =
        Interactor->FindComponentByClass<UHKCarryComponent>();

    if (!IsValid(Food) || !IsValid(Carry))
    {
        return;
    }

    UPrimitiveComponent* Held = Carry->GetCarriedComponent();

    if (!IsValid(Held))
    {
        return;
    }

    const FGuid DishLease = LeaseId;
    const FGuid FoodLease = Food->GetLeaseId();
    const FTransform PreviousTransform = Food->GetActorTransform();
    const bool bHoldingFood = Held == Food->GetMesh();

    // 운반용 접시를 들고 있다면 음식만 옮긴다.
    if (bHoldingFood && !Carry->ReleaseForPlacement(Food->GetMesh()))
    {
        return;
    }

    if (MatchesLease(DishLease)
        && IsValid(Food)
        && Food->MatchesLease(FoodLease)
        && TryPlacePreparedFood(Food))
    {
        return;
    }

    // 손에서 놓은 뒤 배치에 실패하면 원래 음식을 다시 집는다.
    if (bHoldingFood
        && IsValid(Food)
        && Food->MatchesLease(FoodLease)
        && !Food->IsCarried()
        && !Food->GetCurrentSlot())
    {
        Food->SetActorTransform(
            PreviousTransform,
            false,
            nullptr,
            ETeleportType::TeleportPhysics);

        Food->GetMesh()->SetCollisionProfileName(TEXT("PhysicsActor"));
        Food->GetMesh()->SetCollisionEnabled(
            ECollisionEnabled::QueryAndPhysics);
        Food->GetMesh()->SetSimulatePhysics(true);

        if (IsValid(Carry) && !Carry->IsCarrying())
        {
            Carry->TryPickup(Food->GetMesh());
        }
    }
}

bool AServingDishActor::CanUse_Implementation(AActor* Interactor) const
{
    return bActive
        && !bDinnerServed
        && Super::CanUse_Implementation(Interactor);
}

bool AServingDishActor::Use_Implementation(AActor* Interactor)
{
    return CanUse_Implementation(Interactor)
        && Super::Use_Implementation(Interactor);
}

void AServingDishActor::SetDinnerServed(bool bServed)
{
    if (!bActive || bDinnerServed == bServed)
    {
        return;
    }

    bDinnerServed = bServed;
    bCanBePickedUp = !bServed;

    Mesh->SetSimulatePhysics(false);
    Mesh->SetCollisionEnabled(
        bServed
            ? ECollisionEnabled::NoCollision
            : ECollisionEnabled::QueryAndPhysics);
}

void AServingDishActor::ClearFood()
{
    AFoodItemActor* Food = FoodSlot->GetFood();

    if (!IsValid(Food))
    {
        return;
    }

    UWorld* World = GetWorld();
    UFoodPoolSubsystem* Pool = World
        ? World->GetSubsystem<UFoodPoolSubsystem>()
        : nullptr;

    if (!Pool || !Pool->ReleaseFood(Food, Food->GetLeaseId()))
    {
        FoodSlot->ForgetFood(Food);
        Food->Destroy();
    }
}

void AServingDishActor::ActivateFromPool(const FTransform& Transform)
{
    DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);

    bActive = true;
    bDinnerServed = false;
    bCanBePickedUp = true;
    LeaseId = FGuid::NewGuid();

    FoodSlot->bAllowPickup = false;

    // 풀에서 다시 꺼내도 BP에 설정한 그릇 크기를 유지한다.
    FTransform SpawnTransform = Transform;

    const AServingDishActor* Defaults =
        GetClass()->GetDefaultObject<AServingDishActor>();

    SpawnTransform.SetScale3D(Defaults->GetActorScale3D());

    Mesh->SetSimulatePhysics(false);
    Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
    Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);

    SetActorTransform(
        SpawnTransform,
        false,
        nullptr,
        ETeleportType::TeleportPhysics);

    SetActorHiddenInGame(false);
    SetActorEnableCollision(true);
}

void AServingDishActor::ResetForPool()
{
    // 반환을 시작하면 이전 대여 번호로 접근할 수 없게 한다.
    bActive = false;
    LeaseId.Invalidate();

    ClearFood();

    DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    SetOwner(nullptr);

    bDinnerServed = false;
    bCanBePickedUp = false;
    FoodSlot->bAllowPickup = false;

    if (Mesh->IsSimulatingPhysics())
    {
        Mesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Mesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
    }

    Mesh->SetSimulatePhysics(false);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    SetActorEnableCollision(false);
    SetActorHiddenInGame(true);
}

void AServingDishActor::EndPlay(
    const EEndPlayReason::Type EndPlayReason)
{
    ClearFood();
    Super::EndPlay(EndPlayReason);
}
