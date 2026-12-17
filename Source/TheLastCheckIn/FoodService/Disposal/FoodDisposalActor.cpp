#include "FoodService/Disposal/FoodDisposalActor.h"

#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "FoodService/Cereal/CerealBowlActor.h"
#include "FoodService/Items/FoodItemActor.h"
#include "FoodService/Items/FoodPlateActor.h"
#include "FoodService/Items/ServingDishActor.h"
#include "FoodService/Pool/FoodPoolSubsystem.h"
#include "FoodService/Pool/ServingDishPoolSubsystem.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKCarryComponent.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKPhysicsPickupActor.h"

AFoodDisposalActor::AFoodDisposalActor()
{
    PrimaryActorTick.bCanEverTick = false;

    // 외형 메시는 자식 BP에서 지정한다.
    DisposalMesh = CreateDefaultSubobject<UStaticMeshComponent>(
        TEXT("DisposalMesh"));

    SetRootComponent(DisposalMesh);

    DisposalMesh->SetCollisionProfileName(TEXT("BlockAll"));
    DisposalMesh->SetSimulatePhysics(false);

    // 메시 틈새를 바라봐도 폐기함을 선택할 수 있도록 판정 영역을 둔다.
    InteractionBox = CreateDefaultSubobject<UBoxComponent>(
        TEXT("InteractionBox"));

    InteractionBox->SetupAttachment(DisposalMesh);
    InteractionBox->SetBoxExtent(FVector(50.0f, 50.0f, 60.0f));
    InteractionBox->SetRelativeLocation(FVector(0.0f, 0.0f, 60.0f));

    InteractionBox->SetCollisionEnabled(
        ECollisionEnabled::QueryOnly);

    InteractionBox->SetCollisionResponseToAllChannels(ECR_Ignore);

    InteractionBox->SetCollisionResponseToChannel(
        ECC_Visibility,
        ECR_Block);

    InteractionBox->SetGenerateOverlapEvents(false);
    InteractionBox->SetCanEverAffectNavigation(false);
}

AHKPhysicsPickupActor* AFoodDisposalActor::FindHeldItem(AActor* Interactor, UHKCarryComponent*& OutCarry) const
{
    OutCarry = nullptr;

    if (bDisposing
        || !IsValid(Interactor)
        || Interactor->IsActorBeingDestroyed()
        || Interactor->GetWorld() != GetWorld())
    {
        return nullptr;
    }

    OutCarry = Interactor->FindComponentByClass<UHKCarryComponent>();

    if (!IsValid(OutCarry))
    {
        return nullptr;
    }

    UPrimitiveComponent* HeldComponent = OutCarry->GetCarriedComponent();

    AHKPhysicsPickupActor* Item = IsValid(HeldComponent)
        ? Cast<AHKPhysicsPickupActor>(HeldComponent->GetOwner())
        : nullptr;

    if (!IsValid(Item)
        || Item->IsActorBeingDestroyed()
        || Item->GetWorld() != GetWorld()
        || !Item->IsCarried()
        || HeldComponent != Item->GetMesh())
    {
        return nullptr;
    }

    // 재료, 완성 음식, 탄 음식 모두 폐기할 수 있다.
    if (AFoodItemActor* Food = Cast<AFoodItemActor>(Item))
    {
        return Food->MatchesLease(Food->GetLeaseId())
            ? Item
            : nullptr;
    }

    // 서빙용 접시는 내용물 유무와 관계없이 풀에 반환할 수 있다.
    if (AServingDishActor* Dish = Cast<AServingDishActor>(Item))
    {
        return Dish->MatchesLease(Dish->GetLeaseId())
            ? Item
            : nullptr;
    }

    // 시리얼 그릇은 우유 상태를 따로 관리하므로 일반 트레이와 구분한다.
    if (Cast<ACerealBowlActor>(Item))
    {
        return nullptr;
    }

    // 트레이는 음식이 있을 때만 내용물을 비울 수 있다.
    if (AFoodPlateActor* Tray = Cast<AFoodPlateActor>(Item))
    {
        return Tray->GetFoodCount() > 0
            ? Item
            : nullptr;
    }

    return nullptr;
}

bool AFoodDisposalActor::CanInteract_Implementation(AActor* Interactor) const
{
    UHKCarryComponent* Carry = nullptr;
    return FindHeldItem(Interactor, Carry) != nullptr;
}

bool AFoodDisposalActor::CanInteractWhileCarrying_Implementation(AActor* Interactor) const
{
    return CanInteract_Implementation(Interactor);
}

FText AFoodDisposalActor::GetInteractPrompt_Implementation(AActor* Interactor) const
{
    return NSLOCTEXT(
        "FoodDisposal",
        "Dispose",
        "폐기하기");
}

void AFoodDisposalActor::Interact_Implementation( AActor* Interactor)
{
    UHKCarryComponent* Carry = nullptr;
    AHKPhysicsPickupActor* Item = FindHeldItem(Interactor, Carry);

    UWorld* World = GetWorld();

    if (!IsValid(World)
        || !IsValid(Item)
        || !IsValid(Carry))
    {
        return;
    }

    TGuardValue<bool> DisposingGuard(bDisposing, true);

    // 트레이는 손에서 놓지 않고 담긴 음식만 정리한다.
    if (AFoodPlateActor* Tray = Cast<AFoodPlateActor>(Item))
    {
        Tray->ClearFood();
        return;
    }

    FGuid ExpectedLeaseId;

    if (AFoodItemActor* Food = Cast<AFoodItemActor>(Item))
    {
        ExpectedLeaseId = Food->GetLeaseId();
    }
    else if (AServingDishActor* Dish = Cast<AServingDishActor>(Item))
    {
        ExpectedLeaseId = Dish->GetLeaseId();
    }
    else
    {
        return;
    }

    const TWeakObjectPtr<AHKPhysicsPickupActor> WeakItem = Item;
    const TWeakObjectPtr<UHKCarryComponent> WeakCarry = Carry;

    // 물리 핸들이 연결된 상태에서는 풀에 반환할 수 없다.
    if (!Carry->ReleaseForPlacement(Item->GetMesh()))
    {
        return;
    }

    Item = WeakItem.Get();

    // 운반 해제 이벤트에서 제거되거나 다시 집힌 물건은 건드리지 않는다.
    if (!IsValid(World)
        || !IsValid(Item)
        || Item->IsActorBeingDestroyed()
        || Item->GetWorld() != World
        || Item->IsCarried())
    {
        return;
    }

    if (AFoodItemActor* Food = Cast<AFoodItemActor>(Item))
    {
        // 해제 이벤트에서 재사용된 음식은 이전 요청으로 폐기하지 않는다.
        if (!Food->MatchesLease(ExpectedLeaseId))
        {
            return;
        }

        UFoodPoolSubsystem* Pool =
            World->GetSubsystem<UFoodPoolSubsystem>();

        if (IsValid(Pool) && Pool->ReleaseFood(Food, ExpectedLeaseId))
        {
            return;
        }

        // 풀에 반환할 수 없는 배치 음식은 액터를 제거한다.
        if (IsValid(Food)
            && Food->MatchesLease(ExpectedLeaseId)
            && !Food->IsCarried()
            && Food->Destroy())
        {
            return;
        }
    }
    else if (AServingDishActor* Dish = Cast<AServingDishActor>(Item))
    {
        if (!Dish->MatchesLease(ExpectedLeaseId))
        {
            return;
        }

        UServingDishPoolSubsystem* Pool =
            World->GetSubsystem<UServingDishPoolSubsystem>();

        // 접시 반환 과정에서 담긴 음식도 함께 정리된다.
        if (IsValid(Pool) && Pool->ReleaseDish(Dish, ExpectedLeaseId))
        {
            return;
        }
    }

    // 폐기에 실패했다면 남아 있는 물건을 다시 들도록 복구한다.
    Item = WeakItem.Get();
    Carry = WeakCarry.Get();

    if (IsValid(Item)
        && !Item->IsActorBeingDestroyed()
        && !Item->IsCarried()
        && IsValid(Carry)
        && !Carry->IsCarrying())
    {
        Carry->TryPickup(Item->GetMesh());
    }
}