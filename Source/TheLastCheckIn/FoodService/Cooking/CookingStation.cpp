#include "FoodService/Cooking/CookingStation.h"

#include "Components/SceneComponent.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"
#include "Components/StaticMeshComponent.h"
#include "Core/Time/GameClockSubsystem.h"
#include "Core/Time/GameTimeMath.h"
#include "Core/GameFlow/HotelPhaseSubsystem.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "FoodService/Data/FoodDefinition.h"
#include "FoodService/Items/FoodItemActor.h"
#include "FoodService/Placement/FoodPlacement.h"
#include "FoodService/Placement/FoodSnapSlotComponent.h"

ACookingStation::ACookingStation()
{
    PrimaryActorTick.bCanEverTick = false;

    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
    SetRootComponent(SceneRoot);

    StationMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StationMesh"));
    StationMesh->SetupAttachment(SceneRoot);
    StationMesh->SetCollisionProfileName(TEXT("BlockAll"));
    StationMesh->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);

    CookingSlot = CreateDefaultSubobject<UFoodSnapSlotComponent>(TEXT("CookingSlot"));
    CookingSlot->SetupAttachment(SceneRoot);
    CookingSlot->SetRelativeLocation(FVector(0.0, 0.0, 90.0));
    CookingSlot->Rule = EFoodSlotRule::RawOnly;
    CookingSlot->bAllowPickup = true;

    CookingAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("CookingAudio"));
    CookingAudio->SetupAttachment(CookingSlot);
    CookingAudio->SetAutoActivate(false);
    CookingAudio->bAutoDestroy = false;
}

void ACookingStation::BeginPlay()
{
    Super::BeginPlay();

    if (UGameClockSubsystem* Clock =
        GetWorld()->GetSubsystem<UGameClockSubsystem>())
    {
        Clock->OnTimeAdvanced.AddUniqueDynamic(this, &ACookingStation::HandleTimeAdvanced);
    }

    if (UHotelPhaseSubsystem* Phase =
        GetWorld()->GetSubsystem<UHotelPhaseSubsystem>())
    {
        Phase->OnPlayerDied.AddUniqueDynamic(this, &ACookingStation::HandlePlayerDied);
    }
}

void ACookingStation::HandlePlayerDied(APlayerController* PC)
{
    CancelCurrentCooking();
}

void ACookingStation::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UWorld* World = GetWorld())
    {
        if (UGameClockSubsystem* Clock = World->GetSubsystem<UGameClockSubsystem>())
        {
            Clock->OnTimeAdvanced.RemoveDynamic(this, &ACookingStation::HandleTimeAdvanced);
        }

        if (UHotelPhaseSubsystem* Phase =
            World->GetSubsystem<UHotelPhaseSubsystem>())
        {
            Phase->OnPlayerDied.RemoveAll(this);
        }
    }

    CancelCurrentCooking();

    Super::EndPlay(EndPlayReason);
}

// E키: 허용된 재료를 놓고 조리를 시작한다.
bool ACookingStation::CanInteract_Implementation(AActor* Interactor) const
{
    if (!GetWorld()
        || !GetWorld()->GetSubsystem<UGameClockSubsystem>()
        || !IsValid(CookingSlot.Get()))
    {
        return false;
    }

    AFoodItemActor* Food = FoodPlacement::GetHeldFood(Interactor);

    if (!IsValid(Food))
    {
        return false;
    }

    UFoodDefinition* Definition = Food->GetFoodDefinition();

    if (!IsValid(Definition))
    {
        return false;
    }

    // 허용 목록이 설정되어 있으면 등록된 음식만 받는다.
    if (!AllowedFoods.IsEmpty() && !AllowedFoods.Contains(Definition))
    {
        return false;
    }

    // 슬롯의 빈자리와 기존 조리 상태 조건도 함께 확인한다.
    return CookingSlot->CanAccept(Food);
}

bool ACookingStation::CanInteractWhileCarrying_Implementation(AActor* Interactor) const
{
    return CanInteract_Implementation(Interactor);
}

FText ACookingStation::GetInteractPrompt_Implementation(AActor* Interactor) const
{
    return NSLOCTEXT("Food", "StartCooking", "음식 놓고 조리하기");
}

void ACookingStation::Interact_Implementation(AActor* Interactor)
{
    if (!CanInteract_Implementation(Interactor))
    {
        return;
    }

    UGameClockSubsystem* Clock =GetWorld()->GetSubsystem<UGameClockSubsystem>();

    if (!Clock
        || !FoodPlacement::TryPlaceHeldFood(
            Interactor,
            CookingSlot.Get()))
    {
        return;
    }

    AFoodItemActor* Food = CookingSlot->GetFood();

    if (!IsValid(Food) || !Food->BeginCooking())
    {
        return;
    }

    CookingFood = Food;
    CookingLease = Food->GetLeaseId();

    const UFoodDefinition* Definition = Food->GetFoodDefinition();
    if (!Definition->CookingRotation.IsNearlyZero() && IsValid(Definition->RawMesh))
    {
        // 조리 방향과 음식 크기를 적용해 배치에 필요한 범위를 구한다.
        const FTransform FoodPose(Definition->CookingRotation, FVector::ZeroVector, Definition->MeshScale);
        FBox Bounds = Definition->RawMesh->GetBoundingBox().TransformBy(FoodPose);
        if (IsValid(Definition->CookedMesh))
        {
            // 익은 메시로 바뀌어도 조리대에 파묻히지 않도록 함께 계산한다.
            Bounds += Definition->CookedMesh->GetBoundingBox().TransformBy(FoodPose);
        }
        // 음식의 가로·세로 중심과 바닥 높이를 슬롯에 맞춘다.
        const FVector Center = Bounds.GetCenter();
        const FVector Offset(-Center.X, -Center.Y, -Bounds.Min.Z);
        // 조리대 배율이 위치 보정값에 적용되지 않도록 월드 좌표로 배치한다.
        Food->SetActorLocation(CookingSlot->GetComponentLocation()
            + CookingSlot->GetComponentQuat().RotateVector(Offset));
        Food->SetActorRotation(CookingSlot->GetComponentQuat() * Definition->CookingRotation.Quaternion());
    }

    const double CookingSeconds = GameTime::MinutesToSeconds(
        FMath::Max(0.1f, Food->GetFoodDefinition()->CookingGameMinutes));

    FinishAtGameSeconds = Clock->GetTotalGameSeconds() + CookingSeconds;

    // 조리 시작에 성공했을 때만 재생한다. 이전 음식의 소리는 남기지 않는다.
    CookingAudio->Stop();
    CookingAudio->SetSound(Definition->CookingLoopSound.Get());
    if (IsValid(Definition->CookingLoopSound.Get()))
    {
        CookingAudio->Play();
    }
}

// 게임 시간이 완료 시각에 도달하면 음식을 익힌 상태로 바꾼다.
void ACookingStation::HandleTimeAdvanced(double PreviousSeconds, double CurrentSeconds)
{
    AFoodItemActor* Food = CookingFood.Get();

    if (!IsValid(Food)
        || !Food->MatchesLease(CookingLease)
        || Food->GetCurrentSlot() != CookingSlot.Get()
        || Food->GetCookState() != EFoodCookState::Cooking)
    {
        CancelCurrentCooking();
        return;
    }

    if (CurrentSeconds < FinishAtGameSeconds)
    {
        return;
    }

    Food->FinishCooking();
    CookingAudio->Stop();

    CookingFood.Reset();
    CookingLease.Invalidate();
    FinishAtGameSeconds = -1.0;
}

void ACookingStation::CancelCurrentCooking()
{
    // 음식이 사라지거나 조리가 취소되어도 반복 소리가 남지 않도록 정리한다.
    CookingAudio->Stop();

    AFoodItemActor* Food = CookingFood.Get();

    if (IsValid(Food) && Food->MatchesLease(CookingLease))
    {
        Food->CancelCooking();
    }

    CookingFood.Reset();
    CookingLease.Invalidate();
    FinishAtGameSeconds = -1.0;
}

bool ACookingStation::CanUse_Implementation(AActor* Interactor) const
{
    if (!IsValid(Interactor) || !IsValid(CookingSlot.Get()))
    {
        return false;
    }

    AFoodItemActor* Food = CookingSlot->GetFood();

    // 조리가 끝나고 집을 수 있는 음식만 꺼낸다.
    return IsValid(Food)
        && Food->GetCookState() == EFoodCookState::Cooked
        && IInteractable::Execute_CanUse(Food, Interactor);
}

FText ACookingStation::GetUsePrompt_Implementation(AActor* Interactor) const
{
    return NSLOCTEXT(
        "Food",
        "TakeCookedFood",
        "완성된 음식 꺼내기");
}

bool ACookingStation::Use_Implementation(AActor* Interactor)
{
    if (!CanUse_Implementation(Interactor))
    {
        return false;
    }

    AFoodItemActor* Food = CookingSlot->GetFood();

    // 음식의 집기 기능을 호출해 손에 들고 조리 슬롯을 비운다.
    return IsValid(Food)
        && IInteractable::Execute_Use(Food, Interactor);
}
