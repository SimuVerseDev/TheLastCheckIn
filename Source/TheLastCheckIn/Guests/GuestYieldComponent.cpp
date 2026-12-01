#include "Guests/GuestYieldComponent.h"

#include "Guests/GuestAIController.h"
#include "Guests/GuestCharacter.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Navigation/CrowdFollowingComponent.h"
#include "NavigationSystem.h"
#include "TimerManager.h"

namespace GuestYield
{
    // 호텔 시계 배속과 무관한 초 단위 설정이다.
    constexpr float CheckInterval = 0.25f;
    constexpr float YieldCheckInterval = 0.1f;

    constexpr double StallSeconds = 3.0;
    constexpr double RetryDelay = 1.0;
    constexpr double PassageWaitSeconds = 2.0;

    // 이 거리만큼 움직이면 정상적으로 이동한 것으로 판단한다.
    constexpr float ProgressDistance = 20.0f;

    constexpr float BlockerProbeDistance = 120.0f;
    constexpr float YieldAcceptanceRadius = 15.0f;

    // 비켜설 때의 이동 속도. 단위는 cm/s다.
    constexpr float YieldMoveSpeed = 120.0f;

    bool IsTravelState(EGuestState State)
    {
        switch (State)
        {
        case EGuestState::MovingToRoom:
        case EGuestState::MovingToLobby:
        case EGuestState::MovingToExit:
        case EGuestState::MovingToBuffetQueue:
        case EGuestState::MovingToDiningSeat:
        case EGuestState::MovingToBuffet:
        case EGuestState::ReturningFromBuffet:
            return true;

        default:
            return false;
        }
    }
}

UGuestYieldComponent::UGuestYieldComponent()
{
    // 정체 검사와 양보 확인은 타이머로 처리한다.
    PrimaryComponentTick.bCanEverTick = false;
}

bool UGuestYieldComponent::CanYield() const
{
    const AGuestAIController* Controller =
        Cast<AGuestAIController>(GetOwner());

    const AGuestCharacter* Guest = Controller
        ? Cast<AGuestCharacter>(Controller->GetPawn())
        : nullptr;

    const UCrowdFollowingComponent* Crowd = Controller
        ? Cast<UCrowdFollowingComponent>(
            Controller->GetPathFollowingComponent())
        : nullptr;

    return !bYielding
        && IsValid(Guest)
        && IsValid(Crowd)
        && Crowd->IsCrowdSimulationEnabled()
        && !Controller->GetPathFollowingComponent()->IsFollowingNavLink()
        && !Guest->IsActionMovementPaused()
        && Guest->GetCharacterMovement()->IsMovingOnGround()
        && GuestYield::IsTravelState(Guest->GetGuestState())
        && Controller->GetMoveStatus() == EPathFollowingStatus::Moving;
}

void UGuestYieldComponent::StartMonitoring()
{
    if (!GetWorld() || !CanYield())
    {
        return;
    }

    ProgressStartedAt = -1.0;
    ObservedMoveId = FAIRequestID::InvalidRequest;

    GetWorld()->GetTimerManager().SetTimer(
        ProgressTimerHandle,
        this,
        &UGuestYieldComponent::CheckProgress,
        GuestYield::CheckInterval,
        true);
}

AGuestCharacter* UGuestYieldComponent::FindBlockingGuest() const
{
    const AGuestAIController* Controller =
        Cast<AGuestAIController>(GetOwner());

    const AGuestCharacter* Guest = Controller
        ? Cast<AGuestCharacter>(Controller->GetPawn())
        : nullptr;

    if (!IsValid(Guest))
    {
        return nullptr;
    }

    const FVector Start = Guest->GetActorLocation();
    const FVector MoveTarget = Controller->GetImmediateMoveDestination();

    if (MoveTarget.ContainsNaN())
    {
        return nullptr;
    }

    const FVector Direction = (MoveTarget - Start).GetSafeNormal2D();

    if (Direction.IsNearlyZero())
    {
        return nullptr;
    }

    const UCapsuleComponent* Capsule = Guest->GetCapsuleComponent();

    FCollisionQueryParams Params;
    Params.AddIgnoredActor(Guest);

    FHitResult Hit;

    // 벽 너머가 아니라 실제 진행 방향을 막는 손님만 찾는다.
    const bool bHit = GetWorld()->SweepSingleByProfile(
        Hit,
        Start,
        Start + Direction * GuestYield::BlockerProbeDistance,
        FQuat::Identity,
        Capsule->GetCollisionProfileName(),
        FCollisionShape::MakeCapsule(
            Capsule->GetScaledCapsuleRadius(),
            Capsule->GetScaledCapsuleHalfHeight() - 2.0f),
        Params);

    return bHit ? Cast<AGuestCharacter>(Hit.GetActor()) : nullptr;
}

bool UGuestYieldComponent::FindYieldLocation(
    const AGuestCharacter* OtherGuest,
    FVector& OutLocation) const
{
    AGuestAIController* Controller =
        Cast<AGuestAIController>(GetOwner());

    AGuestCharacter* Guest = Controller
        ? Cast<AGuestCharacter>(Controller->GetPawn())
        : nullptr;

    UNavigationSystemV1* Nav =
        FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());

    if (!IsValid(Guest) || !IsValid(OtherGuest) || !Nav)
    {
        return false;
    }

    const UCapsuleComponent* Capsule = Guest->GetCapsuleComponent();

    const float Radius = Capsule->GetScaledCapsuleRadius();
    const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();

    const float OtherRadius =
        OtherGuest->GetCapsuleComponent()->GetScaledCapsuleRadius();

    const FVector Start = Guest->GetActorLocation();
    const FVector Feet = Start - FVector(0.0, 0.0, HalfHeight);

    FVector Away =
        (Start - OtherGuest->GetActorLocation()).GetSafeNormal2D();

    if (Away.IsNearlyZero())
    {
        Away = -Guest->GetActorForwardVector().GetSafeNormal2D();
    }

    const FVector Side(-Away.Y, Away.X, 0.0);

    // 두 손님이 서로 통과할 수 있을 정도의 간격을 확보한다.
    const float SideDistance = Radius + OtherRadius + 35.0f;
    const float BackDistance = Radius + OtherRadius + 60.0f;

    // 옆을 먼저 확인하고, 공간이 없으면 뒤쪽 후보를 확인한다.
    const TArray<FVector> Offsets =
    {
        Side * SideDistance,
        -Side * SideDistance,

        Away * BackDistance + Side * SideDistance,
        Away * BackDistance - Side * SideDistance,

        Away * BackDistance * 2.0f + Side * SideDistance,
        Away * BackDistance * 2.0f - Side * SideDistance,

        Away * BackDistance,
        Away * BackDistance * 2.0f
    };

    FCollisionQueryParams Params;
    Params.AddIgnoredActor(Guest);

    // 바닥과의 접촉을 장애물로 잘못 판단하지 않도록 조금 줄인다.
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(
        FMath::Max(1.0f, Radius - 2.0f),
        FMath::Max(Radius, HalfHeight - 2.0f));

    for (const FVector& Offset : Offsets)
    {
        const FVector CandidateFeet = Feet + Offset;

        FNavLocation Projected;

        if (!Nav->ProjectPointToNavigation(
                CandidateFeet,
                Projected,
                FVector(20.0, 20.0, 60.0),
                &Guest->GetNavAgentPropertiesRef()))
        {
            continue;
        }

        // 다른 층이나 원래 후보에서 크게 벗어난 위치는 사용하지 않는다.
        if (FVector::DistSquared2D(
                CandidateFeet,
                Projected.Location) > FMath::Square(20.0f)
            || FMath::Abs(Projected.Location.Z - Feet.Z) > 40.0f)
        {
            continue;
        }

        FVector NavHit;

        // 후보까지 내비게이션 영역을 벗어나지 않고 걸을 수 있는지 확인한다.
        if (UNavigationSystemV1::NavigationRaycast(
                GetWorld(),
                Feet,
                Projected.Location,
                NavHit,
                nullptr,
                Controller))
        {
            continue;
        }

        const FVector CandidateCenter =
            Projected.Location + FVector(0.0, 0.0, HalfHeight);

        // 벽, 가구, 다른 손님을 통과해야 하는 후보는 제외한다.
        if (GetWorld()->SweepTestByProfile(
                Start,
                CandidateCenter,
                FQuat::Identity,
                Capsule->GetCollisionProfileName(),
                Shape,
                Params))
        {
            continue;
        }

        OutLocation = CandidateCenter;
        return true;
    }

    return false;
}

void UGuestYieldComponent::CheckProgress()
{
    AGuestAIController* Controller =
        Cast<AGuestAIController>(GetOwner());

    if (!IsValid(Controller))
    {
        ResetRecovery(false);
        return;
    }

    // 이동 요청이 끝났으면 검사도 종료한다.
    if (Controller->GetMoveStatus() == EPathFollowingStatus::Idle)
    {
        ResetRecovery(false);
        return;
    }

    if (!CanYield())
    {
        ProgressStartedAt = -1.0;
        ObservedMoveId = FAIRequestID::InvalidRequest;
        return;
    }

    AGuestCharacter* Guest =
        Cast<AGuestCharacter>(Controller->GetPawn());

    const double Now = GetWorld()->GetTimeSeconds();
    const FVector Location = Guest->GetActorLocation();
    const FAIRequestID MoveId = Controller->GetCurrentMoveRequestID();

    if (ProgressStartedAt < 0.0
        || ObservedMoveId != MoveId
        || FVector::DistSquared2D(
            Location,
            ProgressLocation) >= FMath::Square(GuestYield::ProgressDistance))
    {
        ObservedMoveId = MoveId;
        ProgressLocation = Location;
        ProgressStartedAt = Now;
        return;
    }

    if (Now < NextAttemptAt
        || Now - ProgressStartedAt < GuestYield::StallSeconds)
    {
        return;
    }

    ProgressStartedAt = Now;
    NextAttemptAt = Now + GuestYield::RetryDelay;

    AGuestCharacter* OtherGuest = FindBlockingGuest();

    if (!IsValid(OtherGuest))
    {
        return;
    }

    AGuestAIController* OtherController =
        Cast<AGuestAIController>(OtherGuest->GetController());

    UGuestYieldComponent* OtherYield = OtherController
        ? OtherController->FindComponentByClass<UGuestYieldComponent>()
        : nullptr;

    // 상대가 이미 비키는 중이면 동시에 양보를 시작하지 않는다.
    if (OtherYield && OtherYield->bYielding)
    {
        return;
    }

    if (OtherYield
        && OtherYield->CanYield()
        && OtherGuest->GetVelocity().SizeSquared2D() < FMath::Square(10.0f))
    {
        // 두 손님 모두 멈췄다면 일정한 기준으로 한 명을 선택한다.
        UGuestYieldComponent* First =
            Guest->GetUniqueID() > OtherGuest->GetUniqueID()
            ? this
            : OtherYield;

        UGuestYieldComponent* Second =
            First == this ? OtherYield : this;

        AGuestCharacter* FirstOther =
            First == this ? OtherGuest : Guest;

        AGuestCharacter* SecondOther =
            Second == this ? OtherGuest : Guest;

        if (First->TryBeginYield(FirstOther))
        {
            return;
        }

        // 먼저 선택한 손님에게 공간이 없으면 반대쪽에서 시도한다.
        Second->TryBeginYield(SecondOther);
        return;
    }

    // 정상 대기 중인 손님은 그대로 두고 이동 중인 손님만 비켜선다.
    TryBeginYield(OtherGuest);
}

bool UGuestYieldComponent::TryBeginYield(AGuestCharacter* OtherGuest)
{
    if (!CanYield() || !IsValid(OtherGuest))
    {
        return false;
    }

    FVector Candidate;

    if (!FindYieldLocation(OtherGuest, Candidate))
    {
        return false;
    }

    AGuestAIController* Controller =
        Cast<AGuestAIController>(GetOwner());

    AGuestCharacter* Guest =
        Cast<AGuestCharacter>(Controller->GetPawn());

    UCharacterMovementComponent* Movement =
        Guest->GetCharacterMovement();

    UCrowdFollowingComponent* Crowd =
        Cast<UCrowdFollowingComponent>(
            Controller->GetPathFollowingComponent());

    const FAIRequestID MoveId = Controller->GetCurrentMoveRequestID();

    if (!MoveId.IsValid() || !Controller->PauseMove(MoveId))
    {
        return false;
    }

    // 기존 목적지와 이동 요청을 보존한다.
    PausedMoveId = MoveId;
    bPreviousSteeringSuspended = Crowd->IsCrowdSimulatioSuspended();

    Crowd->SuspendCrowdSteering(true);
    Movement->StopMovementImmediately();

    bYielding = true;
    YieldingTo = OtherGuest;
    YieldMovement = Movement;
    YieldLocation = Candidate;
    HoldUntil = -1.0;

    const float Distance = static_cast<float>(
        FVector::Dist2D(Guest->GetActorLocation(), Candidate));

    const float Duration = FMath::Max(
        0.25f,
        Distance / GuestYield::YieldMoveSpeed);

    // 비켜서는 이동은 엔진의 캐릭터 이동 기능에 한 번 요청한다.
    TSharedPtr<FRootMotionSource_MoveToForce> Motion =
        MakeShared<FRootMotionSource_MoveToForce>();

    Motion->InstanceName = TEXT("GuestYield");
    Motion->Priority = 500;
    Motion->AccumulateMode = ERootMotionAccumulateMode::Override;
    Motion->Duration = Duration;

    Motion->StartLocation = Guest->GetActorLocation();
    Motion->TargetLocation = Candidate;

    // 중간에 막혀도 목표 시간을 맞추려고 갑자기 가속하지 않는다.
    Motion->bRestrictSpeedToExpected = true;

    Motion->FinishVelocityParams.Mode =
        ERootMotionFinishVelocityMode::SetVelocity;
    Motion->FinishVelocityParams.SetVelocity = FVector::ZeroVector;

    YieldMotionId = Movement->ApplyRootMotionSource(Motion);

    if (YieldMotionId == 0)
    {
        ResetRecovery(true);
        return false;
    }

    YieldMoveDeadline =
        GetWorld()->GetTimeSeconds() + Duration + 0.5;

    FTimerManager& Timers = GetWorld()->GetTimerManager();

    // 양보 중에는 일반 정체 검사를 중단한다.
    Timers.ClearTimer(ProgressTimerHandle);

    Timers.SetTimer(
        YieldTimerHandle,
        this,
        &UGuestYieldComponent::UpdateYield,
        GuestYield::YieldCheckInterval,
        true);

    return true;
}

void UGuestYieldComponent::UpdateYield()
{
    AGuestAIController* Controller =
        Cast<AGuestAIController>(GetOwner());

    AGuestCharacter* Guest = Controller
        ? Cast<AGuestCharacter>(Controller->GetPawn())
        : nullptr;

    if (!IsValid(Guest)
        || Controller->GetCurrentMoveRequestID() != PausedMoveId
        || Controller->GetMoveStatus() != EPathFollowingStatus::Paused)
    {
        ResetRecovery(false);
        return;
    }

    // 이상행동 등에서 요청한 일시정지가 양보보다 우선한다.
    if (Guest->IsActionMovementPaused())
    {
        ResetRecovery(true);
        Controller->PauseForAction();
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    const FVector Location = Guest->GetActorLocation();

    const bool bReached =
        FVector::DistSquared2D(Location, YieldLocation)
        <= FMath::Square(GuestYield::YieldAcceptanceRadius);

    if (HoldUntil < 0.0)
    {
        if (bReached)
        {
            RemoveYieldMotion();
            Guest->GetCharacterMovement()->StopMovementImmediately();

            HoldUntil = Now + GuestYield::PassageWaitSeconds;
        }
        else if (Now >= YieldMoveDeadline)
        {
            // 중간에 막혀 도착하지 못했다면 기존 이동으로 돌아간다.
            ResetRecovery(true);
            return;
        }
        else
        {
            // 이동은 CharacterMovement가 계속 처리한다.
            return;
        }
    }

    const AGuestCharacter* Other = YieldingTo.Get();

    const bool bOtherMovedAway = !IsValid(Other)
        || FVector::DistSquared2D(
            Location,
            Other->GetActorLocation()) > FMath::Square(200.0f);

    if (bOtherMovedAway || Now >= HoldUntil)
    {
        ResetRecovery(true);
    }
}

void UGuestYieldComponent::RemoveYieldMotion()
{
    if (UCharacterMovementComponent* Movement = YieldMovement.Get())
    {
        if (YieldMotionId != 0)
        {
            Movement->RemoveRootMotionSourceByID(YieldMotionId);
        }
    }

    YieldMotionId = 0;
}

void UGuestYieldComponent::ResetRecovery(bool bResumeMove)
{
    if (GetWorld())
    {
        FTimerManager& Timers = GetWorld()->GetTimerManager();

        Timers.ClearTimer(ProgressTimerHandle);
        Timers.ClearTimer(YieldTimerHandle);
    }

    // 풀 반환이나 목적지 변경 후 양보 이동이 남지 않도록 제거한다.
    RemoveYieldMotion();
    YieldMovement.Reset();

    AGuestAIController* Controller =
        Cast<AGuestAIController>(GetOwner());

    AGuestCharacter* Guest = Controller
        ? Cast<AGuestCharacter>(Controller->GetPawn())
        : nullptr;

    const bool bWasYielding = bYielding;
    const FAIRequestID OldMoveId = PausedMoveId;

    bYielding = false;
    PausedMoveId = FAIRequestID::InvalidRequest;
    ObservedMoveId = FAIRequestID::InvalidRequest;

    YieldingTo.Reset();

    ProgressStartedAt = -1.0;
    YieldMoveDeadline = -1.0;
    HoldUntil = -1.0;

    if (GetWorld())
    {
        NextAttemptAt =
            GetWorld()->GetTimeSeconds() + GuestYield::RetryDelay;
    }

    const bool bOwnsCurrentMove = IsValid(Controller)
        && Controller->GetCurrentMoveRequestID() == OldMoveId;

    // 새 이동이 이미 시작됐다면 그 상태를 덮어쓰지 않는다.
    if (bWasYielding && bOwnsCurrentMove)
    {
        if (IsValid(Guest))
        {
            Guest->GetCharacterMovement()->StopMovementImmediately();
        }

        if (UCrowdFollowingComponent* Crowd =
            Cast<UCrowdFollowingComponent>(
                Controller->GetPathFollowingComponent()))
        {
            Crowd->SuspendCrowdSteering(bPreviousSteeringSuspended);
        }

        if (bResumeMove
            && Controller->GetMoveStatus() == EPathFollowingStatus::Paused)
        {
            Controller->ResumeMove(OldMoveId);
        }
    }

    if (bResumeMove)
    {
        StartMonitoring();
    }
}

void UGuestYieldComponent::EndPlay(
    const EEndPlayReason::Type EndPlayReason)
{
    ResetRecovery(false);
    Super::EndPlay(EndPlayReason);
}