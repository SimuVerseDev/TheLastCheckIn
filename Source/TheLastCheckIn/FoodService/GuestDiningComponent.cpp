#include "FoodService/GuestDiningComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKCarryComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Core/Time/GameClockSubsystem.h"
#include "Core/Time/GameTimeMath.h"
#include "Core/Economy/HotelEconomySubsystem.h"
#include "Core/Reputation/HotelReputationSubsystem.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FoodService/Breakfast/BreakfastServingSource.h"
#include "FoodService/Data/FoodDefinition.h"
#include "FoodService/Orders/FoodOrderSubsystem.h"
#include "FoodService/Items/FoodPlateActor.h"
#include "FoodService/Items/ServingDishActor.h"
#include "FoodService/Pool/ServingDishPoolSubsystem.h"
#include "FoodService/Seats/DiningSeat.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Guests/Anomaly/GuestAnomalyComponent.h"
#include "Guests/GuestAIController.h"
#include "Guests/GuestCharacter.h"
#include "Guests/Party/GuestParty.h"
#include "NavigationSystem.h"
#include "Systems/Day/Rooms/RoomActor.h"
#include "Systems/Day/Tutorial/TutorialSubsystem.h"

namespace
{
    bool IsTutorialDinnerPending(const UWorld* World)
    {
        const UTutorialSubsystem* Tutorial = World ? World->GetSubsystem<UTutorialSubsystem>() : nullptr;
        return Tutorial && Tutorial->IsTutorialActive()
            && Tutorial->GetCurrentStep() == ETutorialStep::ServeDinner;
    }
}

UGuestDiningComponent::UGuestDiningComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

// 방문 공통 조건과 초기화
AGuestCharacter* UGuestDiningComponent::GetGuestReadyToVisit(double CurrentSeconds) const
{
    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());

    if (bVisitActive
        || !IsValid(Guest)
        || Guest->IsActorBeingDestroyed()
        || Guest->GetGuestState() != EGuestState::Staying
        || Guest->IsActionMovementPaused())
    {
        return nullptr;
    }

    const UGuestParty* Party = Guest->GetParty();
    if (!IsValid(Party)
        || !Party->IsStaying()
        || !IsValid(Party->GetAssignedRoom())
        || !Party->GetStayId().IsValid())
    {
        return nullptr;
    }

    const UGuestAnomalyComponent* Anomaly = Guest->GetAnomalyComponent();
    if (!IsValid(Anomaly) || Anomaly->IsBusy())
    {
        return nullptr;
    }

    const double CheckoutTime = Party->GetCheckoutTime();
    if (CheckoutTime >= 0.0 && CurrentSeconds >= CheckoutTime)
    {
        return nullptr;
    }

    return Guest;
}

void UGuestDiningComponent::BeginVisit(
    EGuestMealType InMealType,
    const FGuid& StayId,
    int64 DayIndex)
{
    MealType = InMealType;
    DiningVisitId = FGuid::NewGuid();
    VisitStayId = StayId;
    VisitDay = DayIndex;

    bVisitActive = true;
    bReturning = false;
    bDinnerPrepared = InMealType == EGuestMealType::Dinner;

    WaitUntilSeconds = -1.0;
    MoveDeadlineWorldSeconds = -1.0;
    NextReturnAttemptWorldSeconds = -1.0;
}

// 조식 출발과 줄서기
bool UGuestDiningComponent::TryStartBreakfast(
    const TArray<TObjectPtr<AActor>>& Stations,
    const TArray<TObjectPtr<ADiningSeat>>& Seats,
    double CurrentSeconds)
{
    AGuestCharacter* Guest = GetGuestReadyToVisit(CurrentSeconds);
    if (!Guest)
    {
        return false;
    }

    const double WorldNow = GetWorld()->GetTimeSeconds();
    if (WorldNow < NextStartAttemptWorldSeconds)
    {
        return false;
    }

    UGuestParty* Party = Guest->GetParty();

    const int64 DayIndex = GameTime::GetDayIndex(CurrentSeconds);

    const FGuid StayId = Party->GetStayId();

    if (LastBreakfastDay == DayIndex && LastBreakfastStayId == StayId)
    {
        return false;
    }

    TArray<AActor*> Candidates;

    for (const TObjectPtr<AActor>& StationRef : Stations)
    {
        AActor* Station = StationRef.Get();
        const IBreakfastServingSource* Source = Cast<IBreakfastServingSource>(Station);

        if (Source
            && !Station->IsActorBeingDestroyed()
            && Station->GetWorld() == GetWorld()
            && Source->HasFood())
        {
            Candidates.AddUnique(Station);
        }
    }

    if (Candidates.IsEmpty())
    {
        return false;
    }

    // 줄 등록이나 출발이 실패하면 잠시 후 다시 시도한다.
    NextStartAttemptWorldSeconds = WorldNow + 5.0;

    while (!Candidates.IsEmpty())
    {
        const int32 Index = FMath::RandRange(0, Candidates.Num() - 1);

        AActor* Station = Candidates[Index];
        Candidates.RemoveAtSwap(Index);

        IBreakfastServingSource* Source = Cast<IBreakfastServingSource>(Station);
        if (!Source || Station->IsActorBeingDestroyed())
        {
            continue;
        }

        const FGuid NewVisitId = FGuid::NewGuid();

        if (!Source->TryJoinQueue(Guest, NewVisitId))
        {
            continue;
        }

        AActor* QueuePoint = Source->GetQueuePoint(Guest, NewVisitId);
        if (!IsValid(QueuePoint))
        {
            Source->LeaveQueue(Guest, NewVisitId);
            continue;
        }

        // 앉을 자리를 확보하지 못하면 이번 줄 등록을 취소
        if (!TryReserveSeat(Seats))
        {
            Source->LeaveQueue(Guest, NewVisitId);
            continue;
        }

        Buffet = Station;
        VisitId = NewVisitId;
        BeginVisit(EGuestMealType::Breakfast, StayId, DayIndex);

        MoveDeadlineWorldSeconds = WorldNow + FMath::Max(1.0f, MovementTimeoutSeconds);

        QueueTarget = QueuePoint;

        if (!Guest->BeginMoveTo(QueuePoint, EGuestState::MovingToBuffetQueue))
        {
            ClearVisit();
            continue;
        }

        LastBreakfastDay = DayIndex;
        LastBreakfastStayId = StayId;

        return true;
    }

    return false;
}

void UGuestDiningComponent::UpdateQueue(double WorldNow)
{
    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
    AActor* StationActor = Buffet.Get();
    IBreakfastServingSource* Station = Cast<IBreakfastServingSource>(StationActor);
    if (!IsValid(Guest) || !Station)
    {
        BeginReturnToRoom();
        return;
    }

    AActor* DesiredPoint = Station->GetQueuePoint(Guest, VisitId);
    if (!IsValid(DesiredPoint))
    {
        BeginReturnToRoom();
        return;
    }

    // 앞 손님이 빠졌으면 새로 배정된 위치까지 전진
    if (QueueTarget.Get() != DesiredPoint)
    {
        if (!Guest->BeginMoveTo(DesiredPoint, EGuestState::MovingToBuffetQueue))
        {
            BeginReturnToRoom();
            return;
        }

        QueueTarget = DesiredPoint;
        MoveDeadlineWorldSeconds = WorldNow + FMath::Max(1.0f, MovementTimeoutSeconds);
        return;
    }

    if (Guest->GetGuestState() == EGuestState::MovingToBuffetQueue)
    {
        if (WorldNow >= MoveDeadlineWorldSeconds)
        {
            BeginReturnToRoom();
        }
        return;
    }

    // 맨 앞 위치에 도착했고 음식 자리가 비어 있을 때만 이동
    if (Guest->GetGuestState() != EGuestState::WaitingInBuffetQueue
        || !Station->TryReserveServingPoint(Guest, VisitId))
    {
        return;
    }

    if (!Guest->BeginMoveTo(StationActor, EGuestState::MovingToBuffet))
    {
        BeginReturnToRoom();
        return;
    }

    QueueTarget.Reset();
    WaitUntilSeconds = -1.0;
    MoveDeadlineWorldSeconds = WorldNow + FMath::Max(1.0f, MovementTimeoutSeconds);
}

/*
조식 접시
*/
bool UGuestDiningComponent::TryCollectBreakfast()
{
    if (MealType != EGuestMealType::Breakfast)
    {
        return false;
    }

    if (IsValid(BreakfastPlate.Get()))
    {
        return true;
    }

    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
    IBreakfastServingSource* Station = Cast<IBreakfastServingSource>(Buffet.Get());

    if (!IsValid(Guest)
        || !Station
        || !IsValid(Guest->GetRootComponent()))
    {
        return false;
    }

    const FTransform PlateTransform =
        BreakfastCarryTransform * Guest->GetActorTransform();

    BreakfastPlate = Station->TryTakeServing(
        Guest,
        VisitId,
        PlateTransform);

    if (!IsValid(BreakfastPlate.Get()))
    {
        return false;
    }

    // 손님이 조식 접시를 실제로 받은 순간 수입을 반영한다.
    if (UWorld* World = GetWorld())
    {
        if (UHotelEconomySubsystem* Economy =
            World->GetSubsystem<UHotelEconomySubsystem>())
        {
            Economy->AddIncome(100.0f);
        }
    }

    return true;
}

bool UGuestDiningComponent::PlaceBreakfastPlateOnTable()
{
    if (MealType != EGuestMealType::Breakfast)
    {
        return false;
    }

    AFoodPlateActor* Plate = BreakfastPlate.Get();
    ADiningSeat* CurrentSeat = Seat.Get();

    if (!IsValid(Plate)
        || !IsValid(CurrentSeat)
        || !CurrentSeat->IsReservedBy(GetOwner(), SeatReservationId))
    {
        return false;
    }

    USceneComponent* PlatePoint = CurrentSeat->GetPlatePoint();

    if (!IsValid(PlatePoint))
    {
        return false;
    }

    return Plate->AttachToComponent(
        PlatePoint,
        FAttachmentTransformRules::SnapToTargetNotIncludingScale);
}

void UGuestDiningComponent::ClearBreakfastPlate()
{
    AFoodPlateActor* Plate = BreakfastPlate.Get();
    BreakfastPlate = nullptr;

    if (IsValid(Plate))
    {
        // 손님용 접시는 EndPlay에서 담긴 음식도 정리한다.
        Plate->Destroy();
    }
}

// 석식 준비와 출발
bool UGuestDiningComponent::HasVisitedDinner(double CurrentSeconds) const
{
    const AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
    const UGuestParty* Party = IsValid(Guest) ? Guest->GetParty() : nullptr;

    return IsValid(Party)
        && LastDinnerStayId == Party->GetStayId()
        && LastDinnerDay == GameTime::GetDayIndex(CurrentSeconds);
}

bool UGuestDiningComponent::PrepareDinner(
    const TArray<TObjectPtr<ADiningSeat>>& Seats,
    const TArray<TObjectPtr<UFoodDefinition>>& Menu,
    double CurrentSeconds)
{
    AGuestCharacter* Guest = GetGuestReadyToVisit(CurrentSeconds);
    if (!Guest)
    {
        return false;
    }

    UGuestParty* Party = Guest->GetParty();
    if (Party->HasAnomalyParticipants())
    {
        return false;
    }

    const int64 DayIndex = GameTime::GetDayIndex(CurrentSeconds);
    const FGuid StayId = Party->GetStayId();

    if (HasVisitedDinner(CurrentSeconds))
    {
        return false;
    }

    TArray<UFoodDefinition*> AvailableMenu;

    for (const TObjectPtr<UFoodDefinition>& FoodRef : Menu)
    {
        UFoodDefinition* Food = FoodRef.Get();

        if (IsValid(Food) && !Food->FoodId.IsNone())
        {
            AvailableMenu.AddUnique(Food);
        }
    }

    if (AvailableMenu.IsEmpty() || !TryReserveSeat(Seats))
    {
        return false;
    }

    PendingDinnerFood = AvailableMenu[
        FMath::RandRange(0, AvailableMenu.Num() - 1)];

    BeginVisit(EGuestMealType::Dinner, StayId, DayIndex);

    return true;
}

bool UGuestDiningComponent::StartPreparedDinner()
{
    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
    ADiningSeat* CurrentSeat = Seat.Get();

    if (!bDinnerPrepared
        || !bVisitActive
        || MealType != EGuestMealType::Dinner
        || !IsValid(Guest)
        || Guest->IsActorBeingDestroyed()
        || Guest->GetGuestState() != EGuestState::Staying
        || !IsValid(CurrentSeat)
        || !CurrentSeat->IsReservedBy(Guest, SeatReservationId))
    {
        return false;
    }

    UGuestParty* Party = Guest->GetParty();

    if (!IsValid(Party)
        || !Party->IsStaying()
        || Party->GetStayId() != VisitStayId
        || Party->HasAnomalyParticipants())
    {
        return false;
    }

    ATargetPoint* ApproachPoint = CurrentSeat->GetApproachPoint();

    if (!IsValid(ApproachPoint))
    {
        return false;
    }

    if (!TryMoveToSeat(Guest, ApproachPoint))
    {
        return false;
    }

    bDinnerPrepared = false;

    LastDinnerDay = VisitDay;
    LastDinnerStayId = VisitStayId;

    return true;
}

void UGuestDiningComponent::CancelDinnerDeparture()
{
    if (!bVisitActive || MealType != EGuestMealType::Dinner)
    {
        return;
    }

    if (bDinnerPrepared)
    {
        // 아직 객실을 떠나지 않았으므로 예약만 해제한다.
        ClearVisit();
        return;
    }

    BeginReturnToRoom();
}

// 방문 상태 진행
void UGuestDiningComponent::AdvanceDining(double CurrentSeconds, bool bBreakfastOpen)
{
    if (!bVisitActive || bDinnerPrepared)
    {
        return;
    }

    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());

    if (!IsValid(Guest) || Guest->IsActorBeingDestroyed())
    {
        ClearVisit();
        return;
    }

    UGuestParty* Party = Guest->GetParty();

    if (!IsValid(Party)
        || Party->GetStayId() != VisitStayId
        || !Party->IsStaying())
    {
        // 방문이 취소되어도 앉아 있던 손님은 먼저 의자에서 나온다.
        if (!PrepareForMovement())
        {
            return;
        }

        if (Guest->GetGuestState() == EGuestState::WaitingForCheckoutRequest)
        {
            if (AGuestAIController* Controller =
                Cast<AGuestAIController>(Guest->GetController()))
            {
                Controller->StopGuestAI();
                Controller->UseWaitingAvoidance();
            }

            Guest->MoveTarget = nullptr;
        }

        ClearVisit();
        return;
    }

    const EGuestState State = Guest->GetGuestState();
    const double WorldNow = GetWorld()->GetTimeSeconds();

    const bool bInQueue =
        State == EGuestState::MovingToBuffetQueue
        || State == EGuestState::WaitingInBuffetQueue;

    const bool bAtBuffet =
        State == EGuestState::MovingToBuffet
        || State == EGuestState::WaitingAtBuffet;

    const bool bAtSeat =
        State == EGuestState::MovingToDiningSeat
        || State == EGuestState::ReadyToSit
        || State == EGuestState::SittingDown
        || State == EGuestState::Seated
        || State == EGuestState::LeavingDiningSeat;

    if (bReturning)
    {
        if (State == EGuestState::Staying)
        {
            ClearVisit();
            return;
        }

        if (!bInQueue
            && !bAtBuffet
            && !bAtSeat
            && State != EGuestState::ReturningFromBuffet)
        {
            ClearVisit();
            return;
        }

        if (WorldNow >= NextReturnAttemptWorldSeconds)
        {
            BeginReturnToRoom();
        }

        return;
    }

    if (!bInQueue && !bAtBuffet && !bAtSeat)
    {
        ClearVisit();
        return;
    }

    const double CheckoutTime = Party->GetCheckoutTime();

    const bool bCheckoutDue =
        CheckoutTime >= 0.0
        && CurrentSeconds >= CheckoutTime;

    const bool bDayChanged = GameTime::GetDayIndex(CurrentSeconds) != VisitDay;

    ADiningSeat* CurrentSeat = Seat.Get();

    if (bCheckoutDue
        || bDayChanged
        || !IsValid(CurrentSeat)
        || CurrentSeat->IsActorBeingDestroyed()
        || !CurrentSeat->IsReservedBy(Guest, SeatReservationId))
    {
        BeginReturnToRoom();
        return;
    }

    if (State == EGuestState::MovingToDiningSeat)
    {
        if (WorldNow >= MoveDeadlineWorldSeconds)
        {
            BeginReturnToRoom();
        }

        return;
    }

    if (State == EGuestState::ReadyToSit)
    {
        ReleaseBuffetReservation();

        if (!TrySitDown(CurrentSeconds))
        {
            BeginReturnToRoom();
            return;
        }

        return;
    }

    if (State == EGuestState::SittingDown)
    {
        return;
    }

    if (State == EGuestState::Seated)
    {
        // 서빙 반응이 끝난 뒤 식사 시간 만료를 처리한다.
        if (ActiveDinnerReaction != EFoodServeResult::None)
        {
            return;
        }
        
        const bool bTutorialWaiting = MealType == EGuestMealType::Dinner
            && !bDinnerServed && IsTutorialDinnerPending(GetWorld());
        if (!bTutorialWaiting && CurrentSeconds >= WaitUntilSeconds)
        {
            
            if (MealType == EGuestMealType::Dinner && !bDinnerServed)
            {
                CancelDinnerOrder(
                    EFoodOrderCancelReason::ServiceWaitExpired);
            }

            BeginReturnToRoom();
        }

        return;
    }

    if (State == EGuestState::LeavingDiningSeat)
    {
        BeginReturnToRoom();
        return;
    }

    // 아래의 뷔페 처리에는 조식 손님만 들어간다.
    if (MealType != EGuestMealType::Breakfast)
    {
        BeginReturnToRoom();
        return;
    }

    // 접시를 받은 손님은 음식이 떨어지거나 영업이 끝나도 마무리를 마치고 좌석으로 간다.
    if (bFinishingBreakfast)
    {
        UpdateBreakfastFinishing(CurrentSeconds, WorldNow);
        return;
    }

    AActor* StationActor = Buffet.Get();
    const IBreakfastServingSource* Station = Cast<IBreakfastServingSource>(StationActor);

    // 이미 의자로 이동했거나 착석한 손님은 영업 종료 후에도 식사를 마친다.
    if (!bBreakfastOpen
        || !Station
        || StationActor->IsActorBeingDestroyed()
        || !Station->HasFood())
    {
        BeginReturnToRoom();
        return;
    }

    if (bInQueue)
    {
        UpdateQueue(WorldNow);
        return;
    }

    if (State == EGuestState::MovingToBuffet)
    {
        if (WorldNow >= MoveDeadlineWorldSeconds)
        {
            BeginReturnToRoom();
        }

        return;
    }

    if (WaitUntilSeconds < 0.0)
    {
        WaitUntilSeconds =
            CurrentSeconds
            + GameTime::MinutesToSeconds(FMath::Max(0.1f, BuffetWaitGameMinutes));
    }

    if (CurrentSeconds >= WaitUntilSeconds)
    {
        if (!TryCollectBreakfast())
        {
            BeginReturnToRoom();
            return;
        }

        if (TryBeginBreakfastFinishing(WorldNow))
        {
            return;
        }

        BeginMoveToSeat();
    }
}

/*
조식 마무리 (접시를 받은 뒤 들를 곳)
*/
bool UGuestDiningComponent::TryBeginBreakfastFinishing(double WorldNow)
{
    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
    const IBreakfastServingSource* Station = Cast<IBreakfastServingSource>(Buffet.Get());

    if (!IsValid(Guest) || !Station)
    {
        return false;
    }

    AActor* FinishingStation = Station->GetFinishingStation(Guest, VisitId);
    if (!IsValid(FinishingStation) || FinishingStation->IsActorBeingDestroyed())
    {
        return false;
    }

    bFinishingBreakfast = true;
    WaitUntilSeconds = -1.0;
    MoveDeadlineWorldSeconds = WorldNow + FMath::Max(1.0f, MovementTimeoutSeconds);

    // 도착 판정과 방향은 뷔페 앞에 서는 것과 같다.
    if (!Guest->BeginMoveTo(FinishingStation, EGuestState::MovingToBuffet))
    {
        FinishBreakfastServing(false);
    }

    return true;
}

void UGuestDiningComponent::UpdateBreakfastFinishing(double CurrentSeconds, double WorldNow)
{
    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());

    if (!IsValid(Guest))
    {
        return;
    }

    if (Guest->GetGuestState() == EGuestState::MovingToBuffet)
    {
        // 들를 곳에 가지 못하면 받은 음식만 들고 좌석으로 간다.
        if (WorldNow >= MoveDeadlineWorldSeconds)
        {
            FinishBreakfastServing(false);
        }

        return;
    }

    if (WaitUntilSeconds < 0.0)
    {
        const IBreakfastServingSource* Station = Cast<IBreakfastServingSource>(Buffet.Get());
        const float FinishingMinutes = Station ? Station->GetFinishingGameMinutes() : 0.0f;

        WaitUntilSeconds =
            CurrentSeconds
            + GameTime::MinutesToSeconds(FMath::Max(0.1f, FinishingMinutes));
    }

    if (CurrentSeconds >= WaitUntilSeconds)
    {
        FinishBreakfastServing(true);
    }
}

void UGuestDiningComponent::FinishBreakfastServing(bool bArrived)
{
    if (IBreakfastServingSource* Station = Cast<IBreakfastServingSource>(Buffet.Get()))
    {
        Station->FinishServing(GetOwner(), VisitId, BreakfastPlate.Get(), bArrived);
    }

    bFinishingBreakfast = false;
    WaitUntilSeconds = -1.0;

    BeginMoveToSeat();
}

// 좌석 예약과 이동
bool UGuestDiningComponent::TryReserveSeat(const TArray<TObjectPtr<ADiningSeat>>& Seats)
{
    TArray<ADiningSeat*> Candidates;

    for (const TObjectPtr<ADiningSeat>& SeatRef : Seats)
    {
        ADiningSeat* Candidate = SeatRef.Get();

        if (IsValid(Candidate)
            && !Candidate->IsActorBeingDestroyed()
            && Candidate->GetWorld() == GetWorld())
        {
            Candidates.AddUnique(Candidate);
        }
    }

    const FGuid NewReservationId = FGuid::NewGuid();

    while (!Candidates.IsEmpty())
    {
        const int32 Index = FMath::RandRange(0, Candidates.Num() - 1);

        ADiningSeat* Candidate = Candidates[Index];
        Candidates.RemoveAtSwap(Index);

        if (!Candidate->TryReserve(GetOwner(), NewReservationId))
        {
            continue;
        }

        Seat = Candidate;
        SeatReservationId = NewReservationId;
        return true;
    }

    return false;
}

void UGuestDiningComponent::BeginMoveToSeat()
{
    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
    ADiningSeat* CurrentSeat = Seat.Get();

    if (!IsValid(Guest)
        || !IsValid(CurrentSeat)
        || !CurrentSeat->IsReservedBy(Guest, SeatReservationId))
    {
        BeginReturnToRoom();
        return;
    }

    if (!TryMoveToSeat(Guest, CurrentSeat->GetApproachPoint()))
    {
        BeginReturnToRoom();
    }
    
}

bool UGuestDiningComponent::TryMoveToSeat(
    AGuestCharacter* Guest,
    ATargetPoint* ApproachPoint)
{
    Guest->CancelAction();

    if (!IsValid(ApproachPoint)
        || !Guest->BeginMoveTo(ApproachPoint, EGuestState::MovingToDiningSeat))
    {
        return false;
    }

    WaitUntilSeconds = -1.0;
    MoveDeadlineWorldSeconds =
        GetWorld()->GetTimeSeconds()
        + FMath::Max(1.0f, MovementTimeoutSeconds);
    return true;
}

bool UGuestDiningComponent::TrySitDown(double CurrentSeconds)
{
    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
    ADiningSeat* CurrentSeat = Seat.Get();

    if (!IsValid(Guest)
        || !IsValid(CurrentSeat)
        || !CurrentSeat->IsReservedBy(Guest, SeatReservationId))
    {
        return false;
    }

    UCharacterMovementComponent* Movement = Guest->GetCharacterMovement();

    AGuestAIController* Controller = Cast<AGuestAIController>(Guest->GetController());

    if (!IsValid(Movement) || !IsValid(Controller))
    {
        return false;
    }

    const FTransform SeatTransform = CurrentSeat->GetSeatTransform();
    const FRotator SeatRotation(0.0f, SeatTransform.Rotator().Yaw,0.0f);
    const FVector SeatLocation = SeatTransform.GetLocation()
        + SeatRotation.RotateVector(SeatCapsuleOffset * Guest->GetActorScale3D());

    // 앉을 의자를 제외한 벽, 가구, 다른 손님과의 충돌을 검사한다.
    if (!CanPlaceGuest(SeatLocation, CurrentSeat))
    {
        return false;
    }

    const float HalfHeight = Guest->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();

    SeatExitFloorLocation =
        Guest->GetActorLocation()
        - FVector(0.0, 0.0, HalfHeight);

    SavedMovementMode = static_cast<uint8>(Movement->MovementMode);
    SavedCustomMovementMode = Movement->CustomMovementMode;

    Guest->CancelAction();
    Controller->StopGuestAI();
    Guest->MoveTarget = nullptr;

    Movement->StopMovementImmediately();
    Movement->DisableMovement();

    bPlacedAtSeat = true;

    // 접근 이동이 끝난 뒤 착석 위치에 배치한다.
    if (!Guest->SetActorLocationAndRotation(
            SeatLocation,
            SeatRotation,
            false,
            nullptr,
            ETeleportType::TeleportPhysics))
    {
        RestoreSeatMovement();
        return false;
    }

    Controller->SetControlRotation(SeatRotation);
    Controller->UseWaitingAvoidance();

    // 캡슐은 가구 밖에 두고, 보이는 몸은 SeatPoint에 맞춘다.
    if (USkeletalMeshComponent* Mesh = Guest->GetMesh())
    {
        SavedSeatMeshLocation = Mesh->GetRelativeLocation();
        OffsetSeatMesh = Mesh;
        Mesh->SetRelativeLocation(SavedSeatMeshLocation - SeatCapsuleOffset);
    }

    Guest->GuestState = EGuestState::SittingDown;
    bStandUpCompleted = false;
    bSeatedPose = false;
    if (!PlayDiningMontage(SitDownMontage, false))
    {
        // 애니메이션을 재생할 수 없으면 바로 착석을 완료해 식사를 진행한다.
        FinishSitDown();
    }
    return true;
}

void UGuestDiningComponent::FinishSitDown()
{
    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
    ADiningSeat* CurrentSeat = Seat.Get();
    if (!IsValid(Guest) || !bPlacedAtSeat || !bVisitActive)
    {
        return;
    }
    bSeatedPose = true;
    const UGuestParty* Party = Guest->GetParty();
    const UGameClockSubsystem* Clock = GetWorld()->GetSubsystem<UGameClockSubsystem>();
    if (bReturning || !IsValid(CurrentSeat)
        || !CurrentSeat->IsReservedBy(Guest, SeatReservationId)
        || !IsValid(Party) || !Party->IsStaying()
        || Party->GetStayId() != VisitStayId || !Clock)
    {
        // 방문이 취소됐거나 복귀 중이면 다음 식당 갱신에서 퇴장 처리를 이어간다.
        NextReturnAttemptWorldSeconds = 0.0;
        return;
    }
    Guest->GuestState = EGuestState::Seated;
    const double CurrentSeconds = Clock->GetTotalGameSeconds();

    const float StayMinutes =
        MealType == EGuestMealType::Dinner ? DinnerStayGameMinutes : SeatStayGameMinutes;

    WaitUntilSeconds =
        CurrentSeconds + GameTime::MinutesToSeconds(FMath::Max(0.1f, StayMinutes));

    if ((MealType == EGuestMealType::Breakfast && !PlaceBreakfastPlateOnTable())
        || (MealType == EGuestMealType::Dinner && !CreateDinnerOrder(CurrentSeconds)))
    {
        BeginReturnToRoom();
    }
}

bool UGuestDiningComponent::PrepareForMovement()
{
    return !bPlacedAtSeat || TryLeaveSeat();
}

bool UGuestDiningComponent::TryLeaveSeat()
{
    if (!bPlacedAtSeat)
    {
        return true;
    }

    // 앉거나 일어나는 중에는 동작이 끝날 때까지 이동을 보류한다.
    // 이동 요청이 반복돼도 몽타주를 다시 시작하지 않는다.
    if (IsValid(ActiveDiningMontage))
    {
        return false;
    }

    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());

    if (!IsValid(Guest))
    {
        return false;
    }

    UNavigationSystemV1* Navigation =
        FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());

    FNavLocation ExitFloor;

    if (!Navigation
        || !Navigation->ProjectPointToNavigation(
            SeatExitFloorLocation,
            ExitFloor,
            FVector(30.0, 30.0, 200.0),
            &Guest->GetNavAgentPropertiesRef()))
    {
        return false;
    }

    // 원래 접근 위치에서 크게 벗어난 곳으로 나오지 않는다.
    if (FVector::DistSquared2D(
            SeatExitFloorLocation,
            ExitFloor.Location) > FMath::Square(10.0))
    {
        return false;
    }

    const float HalfHeight = Guest->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();

    const FVector ExitCenter =
        ExitFloor.Location
        + FVector(0.0, 0.0, HalfHeight + 5.0f);

    // 의자 앞을 다른 손님이 지나가고 있으면 기다린다.
    if (!CanPlaceGuest(ExitCenter, nullptr))
    {
        return false;
    }

    if (!bStandUpCompleted)
    {
        if (PlayDiningMontage(StandUpMontage, true))
        {
            return false;
        }
        bStandUpCompleted = true;
        bSeatedPose = false;
    }

    if (!Guest->SetActorLocation(
            ExitCenter,
            false,
            nullptr,
            ETeleportType::TeleportPhysics))
    {
        return false;
    }

    // 손님이 일어나 좌석 밖으로 나온 뒤 사용한 그릇을 반환한다.
    ClearDinnerPlate();
    RestoreSeatMovement();
    ReleaseSeatReservation();
    return true;
}

bool UGuestDiningComponent::CanPlaceGuest(const FVector& CapsuleCenter, const AActor* IgnoredActor) const
{
    const AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());

    UWorld* World = GetWorld();

    if (!IsValid(Guest) || !World || CapsuleCenter.ContainsNaN())
    {
        return false;
    }

    const UCapsuleComponent* Capsule = Guest->GetCapsuleComponent();

    const float Radius = Capsule->GetScaledCapsuleRadius();
    const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();

    FCollisionQueryParams Params;
    Params.AddIgnoredActor(Guest);

    if (IsValid(IgnoredActor))
    {
        Params.AddIgnoredActor(IgnoredActor);
    }

    if (World->OverlapBlockingTestByProfile(
            CapsuleCenter,
            FQuat::Identity,
            Capsule->GetCollisionProfileName(),
            FCollisionShape::MakeCapsule(Radius, HalfHeight),
            Params))
    {
        return false;
    }

    // 다른 손님이 도착할 예정인 자리도 비워 둔다.
    for (TActorIterator<AGuestCharacter> It(World); It; ++It)
    {
        const AGuestCharacter* Other = *It;

        if (!IsValid(Other)
            || Other == Guest
            || !Other->bHasReservedMoveLocation)
        {
            continue;
        }

        const UCapsuleComponent* OtherCapsule = Other->GetCapsuleComponent();

        const float OtherRadius = OtherCapsule->GetScaledCapsuleRadius();

        const float OtherHalfHeight = OtherCapsule->GetScaledCapsuleHalfHeight();

        const FVector OtherCenter =
            Other->ReservedMoveLocation
            + FVector(0.0, 0.0, OtherHalfHeight + 5.0f);

        const bool bHeightOverlaps =
            FMath::Abs(CapsuleCenter.Z - OtherCenter.Z)
            < HalfHeight + OtherHalfHeight;

        const float RequiredDistance =
            Radius + OtherRadius
            + AGuestCharacter::MoveAcceptanceRadius * 2.0f
            + 10.0f;

        if (bHeightOverlaps
            && FVector::DistSquared2D(CapsuleCenter, OtherCenter)
                < FMath::Square(RequiredDistance))
        {
            return false;
        }
    }

    return true;
}

void UGuestDiningComponent::RestoreSeatMovement()
{
    StopDiningMontage();
    // 퇴장, 방문 취소, 풀 반환 시 외형 위치를 원래대로 복구한다.
    if (USkeletalMeshComponent* Mesh = OffsetSeatMesh.Get())
    {
        Mesh->SetRelativeLocation(SavedSeatMeshLocation);
    }
    OffsetSeatMesh.Reset();
    bSeatedPose = false;
    bStandingUp = false;
    bStandUpCompleted = false;
    if (!bPlacedAtSeat)
    {
        return;
    }

    if (AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner()))
    {
        if (UCharacterMovementComponent* Movement =
            Guest->GetCharacterMovement())
        {
            Movement->SetMovementMode(
                static_cast<EMovementMode>(SavedMovementMode),
                SavedCustomMovementMode);
        }
    }

    bPlacedAtSeat = false;
}

bool UGuestDiningComponent::PlayDiningMontage(UAnimMontage* Montage, bool bInStandingUp)
{
    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
    UAnimInstance* Anim = IsValid(Guest) && Guest->GetMesh()
        ? Guest->GetMesh()->GetAnimInstance() : nullptr;
    if (!IsValid(Montage) || !IsValid(Anim))
    {
        return false;
    }
    const uint32 Serial = ++DiningAnimationSerial;
    if (Anim->Montage_Play(Montage) <= 0.0f)
    {
        return false;
    }
    ActiveDiningMontage = Montage;
    DiningAnimInstance = Anim;
    bStandingUp = bInStandingUp;
    FOnMontageBlendingOutStarted BlendOut;
    BlendOut.BindUObject(this, &UGuestDiningComponent::HandleDiningBlendOut, Serial);
    Anim->Montage_SetBlendingOutDelegate(BlendOut, Montage);
    FOnMontageEnded End;
    End.BindUObject(this, &UGuestDiningComponent::HandleDiningMontageEnded, Serial);
    Anim->Montage_SetEndDelegate(End, Montage);
    return true;
}

void UGuestDiningComponent::HandleDiningBlendOut(
    UAnimMontage* Montage, bool bInterrupted, uint32 Serial)
{
    if (Serial == DiningAnimationSerial && Montage == ActiveDiningMontage && !bInterrupted)
    {
        // 몽타주가 끝나며 자연스럽게 이어질 앉은 자세 또는 선 자세를 미리 선택한다.
        bSeatedPose = !bStandingUp;
    }
}

void UGuestDiningComponent::HandleDiningMontageEnded(UAnimMontage* Montage, bool bInterrupted, uint32 Serial)
{
    if (Serial != DiningAnimationSerial || Montage != ActiveDiningMontage)
    {
        return;
    }

    ActiveDiningMontage = nullptr;
    DiningAnimInstance.Reset();

    // 서빙 반응은 착석 완료 처리와 구분한다.
    const EFoodServeResult FinishedReaction = ActiveDinnerReaction;
    ActiveDinnerReaction = EFoodServeResult::None;

    if (FinishedReaction != EFoodServeResult::None)
    {
        bStandingUp = false;
        bStandUpCompleted = false;
        bSeatedPose = true;

        // 메뉴 불일치이거나 이미 복귀 요청을 받았다면 퇴장한다.
        if (FinishedReaction == EFoodServeResult::WrongOrder || bReturning)
        {
            BeginReturnToRoom();
        }

        // 정상 반응은 종료되거나 중단돼도 기존 식사 시간을 유지한다.
        return;
    }
    if (bInterrupted)
    {
        // 앉기나 일어서기가 중단되면 기존 복귀 절차를 따른다.
        // 의자에서 나갈 때의 충돌 검사는 그대로 수행한다.
        bStandUpCompleted = true;
        bSeatedPose = false;
        BeginReturnToRoom();
        return;
    }

    if (bStandingUp)
    {
        bStandUpCompleted = true;
        bSeatedPose = false;

        TryLeaveSeat();

        if (bReturning)
        {
            BeginReturnToRoom();
        }
    }
    else
    {
        FinishSitDown();

        if (bReturning)
        {
            BeginReturnToRoom();
        }
    }
}

void UGuestDiningComponent::StopDiningMontage()
{
    // 방문 종료나 풀 반환 시 반응 상태를 초기화한다.
    ActiveDinnerReaction = EFoodServeResult::None;
    
    ++DiningAnimationSerial;
    UAnimMontage* Montage = ActiveDiningMontage;
    UAnimInstance* Anim = DiningAnimInstance.Get();
    ActiveDiningMontage = nullptr;
    DiningAnimInstance.Reset();
    if (IsValid(Anim) && IsValid(Montage))
    {
        FOnMontageEnded EmptyEnd;
        FOnMontageBlendingOutStarted EmptyBlend;
        Anim->Montage_SetEndDelegate(EmptyEnd, Montage);
        Anim->Montage_SetBlendingOutDelegate(EmptyBlend, Montage);
        Anim->Montage_Stop(0.0f, Montage);
    }
}

void UGuestDiningComponent::ReleaseSeatReservation()
{
    if (ADiningSeat* CurrentSeat = Seat.Get())
    {
        CurrentSeat->Release(GetOwner(), SeatReservationId);
    }

    Seat.Reset();
    SeatReservationId.Invalidate();
}

// 석식 주문
bool UGuestDiningComponent::CreateDinnerOrder(double CurrentSeconds)
{
    if (DinnerOrderId.IsValid())
    {
        return true;
    }

    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());

    UFoodOrderSubsystem* Orders = GetWorld()->GetSubsystem<UFoodOrderSubsystem>();

    if (!IsValid(Guest)
        || !IsValid(Orders)
        || !IsValid(PendingDinnerFood.Get()))
    {
        return false;
    }

    DinnerOrderId = Orders->CreateRestaurantOrder(
        Guest,
        VisitStayId,
        DiningVisitId,
        PendingDinnerFood.Get(),
        CurrentSeconds);

    return DinnerOrderId.IsValid();
}

bool UGuestDiningComponent::CanTakeDinnerOrder() const
{
    FFoodOrderRecord Order;
    double CurrentSeconds = 0.0;

    return GetWaitingDinnerOrder(Order, CurrentSeconds)
        && Order.State == EFoodOrderState::PendingAcceptance;
}

bool UGuestDiningComponent::GetWaitingDinnerOrder(
    FFoodOrderRecord& OutOrder, double& OutCurrentSeconds) const
{
    OutOrder = FFoodOrderRecord();
    OutCurrentSeconds = 0.0;

    UWorld* World = GetWorld();
    const AGuestCharacter* Guest =
        Cast<AGuestCharacter>(GetOwner());

    if (!World
        || !bVisitActive
        || bReturning
        || !bPlacedAtSeat
        || MealType != EGuestMealType::Dinner
        || !DinnerOrderId.IsValid()
        || !IsValid(Guest)
        || Guest->IsActorBeingDestroyed()
        || Guest->GetGuestState() != EGuestState::Seated)
    {
        return false;
    }

    const UGuestParty* Party = Guest->GetParty();
    const ADiningSeat* CurrentSeat = Seat.Get();

    if (!IsValid(Party)
        || !Party->IsStaying()
        || Party->GetStayId() != VisitStayId
        || !IsValid(CurrentSeat)
        || CurrentSeat->IsActorBeingDestroyed()
        || !CurrentSeat->IsReservedBy(Guest, SeatReservationId))
    {
        return false;
    }

    const UGameClockSubsystem* Clock = World->GetSubsystem<UGameClockSubsystem>();

    if (!IsValid(Clock))
    {
        return false;
    }

    OutCurrentSeconds = Clock->GetTotalGameSeconds();
    const double CheckoutTime = Party->GetCheckoutTime();

    if ((!IsTutorialDinnerPending(GetWorld()) && OutCurrentSeconds >= WaitUntilSeconds)
        || (CheckoutTime >= 0.0 && OutCurrentSeconds >= CheckoutTime))
    {
        return false;
    }

    return GetDinnerOrder(OutOrder)
        && OutOrder.StayId == VisitStayId
        && OutOrder.VisitId == DiningVisitId;
}

bool UGuestDiningComponent::TakeDinnerOrder()
{
    FFoodOrderRecord Order;
    double CurrentSeconds = 0.0;

    // 아직 접수되지 않았고 대기 시간이 남은 주문만 받는다.
    if (!GetWaitingDinnerOrder(Order, CurrentSeconds)
        || Order.State != EFoodOrderState::PendingAcceptance)
    {
        return false;
    }

    UFoodOrderSubsystem* Orders =
        GetWorld()->GetSubsystem<UFoodOrderSubsystem>();

    if (!IsValid(Orders))
    {
        return false;
    }

    const double PreviousWaitUntilSeconds = WaitUntilSeconds;

    // 접수 알림에서도 새 대기 시간을 사용하도록 먼저 갱신한다.
    WaitUntilSeconds =
        CurrentSeconds
        + GameTime::MinutesToSeconds(
            FMath::Max(0.1f, DinnerServeWaitGameMinutes));

    if (!Orders->TryAcceptOrder(
        Order.OrderId,
        Cast<AGuestCharacter>(GetOwner()),
        Order.StayId,
        Order.VisitId))
    {
        // 주문 접수에 실패하면 기존 대기 시간을 유지한다.
        WaitUntilSeconds = PreviousWaitUntilSeconds;
        return false;
    }

    return true;
}

bool UGuestDiningComponent::GetDinnerOrder(FFoodOrderRecord& OutOrder) const
{
    OutOrder = FFoodOrderRecord();

    UWorld* World = GetWorld();

    if (!World || !DinnerOrderId.IsValid())
    {
        return false;
    }

    const UFoodOrderSubsystem* Orders =
        World->GetSubsystem<UFoodOrderSubsystem>();

    return IsValid(Orders)
        && Orders->GetOrder(DinnerOrderId, OutOrder);
}

bool UGuestDiningComponent::GetDinnerOrderUIData(
    const FGuid& ExpectedOrderId, FDinnerOrderUIData& OutData) const
{
    OutData = FDinnerOrderUIData();

    FFoodOrderRecord Order;
    double CurrentSeconds = 0.0;
    if (bDinnerServed
        || !GetWaitingDinnerOrder(Order, CurrentSeconds)
        || Order.OrderId != ExpectedOrderId
        || Order.State != EFoodOrderState::Accepted
        || Order.Service != EFoodOrderService::Restaurant
        || Order.Items.Num() != 1
        || !IsValid(Order.Items[0].Food.Get()))
    {
        return false;
    }

    const ADiningSeat* CurrentSeat = Seat.Get();
    if (!IsValid(CurrentSeat))
    {
        return false;
    }

    OutData.OrderId = Order.OrderId;
    OutData.TableNumber = CurrentSeat->GetTableNumber();
    OutData.SeatSide = CurrentSeat->GetSeatSide();
    OutData.MenuName = Order.Items[0].Food->DisplayName;
    OutData.bWaitTimePaused = IsTutorialDinnerPending(GetWorld());

    if (!OutData.bWaitTimePaused)
    {
        // 퇴실이 먼저 예정되어 있다면 퇴실까지 남은 시간을 표시한다.
        double Deadline = WaitUntilSeconds;
        const AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
        const UGuestParty* Party = Guest ? Guest->GetParty() : nullptr;
        if (IsValid(Party) && Party->GetCheckoutTime() >= 0.0)
        {
            Deadline = FMath::Min(Deadline, Party->GetCheckoutTime());
        }
        OutData.RemainingGameSeconds = FMath::Max(0.0, Deadline - CurrentSeconds);
    }

    return true;
}

bool UGuestDiningComponent::CanReceiveDinner(
    const AServingDishActor* IncomingPlate) const
{
    if (bDinnerServed || IsValid(DinnerPlate.Get()))
    {
        return false;
    }

    FFoodOrderRecord Order;
    double CurrentSeconds = 0.0;

    if (!GetWaitingDinnerOrder(Order, CurrentSeconds)
        || Order.State != EFoodOrderState::Accepted
        || Order.Guest.Get() != GetOwner()
        || GameTime::GetDayIndex(CurrentSeconds) != VisitDay)
    {
        return false;
    }

    USceneComponent* PlatePoint = Seat->GetPlatePoint();

    if (!IsValid(PlatePoint))
    {
        return false;
    }

    // 조식 접시나 다른 서빙용 그릇이 남아 있으면 겹쳐 놓지 않는다.
    for (USceneComponent* Child : PlatePoint->GetAttachChildren())
    {
        AActor* AttachedActor = IsValid(Child)
            ? Child->GetOwner()
            : nullptr;

        if (!IsValid(AttachedActor) || AttachedActor == IncomingPlate)
        {
            continue;
        }

        if (Cast<AServingDishActor>(AttachedActor) || Cast<AFoodPlateActor>(AttachedActor))
        {
            return false;
        }
    }

    return true;
}

AServingDishActor* UGuestDiningComponent::GetHeldDinnerPlate(
    AActor* Interactor, UHKCarryComponent*& OutCarry) const
{
    OutCarry = nullptr;

    if (!IsValid(Interactor) || Interactor->GetWorld() != GetWorld())
    {
        return nullptr;
    }

    OutCarry =
        Interactor->FindComponentByClass<UHKCarryComponent>();

    UPrimitiveComponent* HeldComponent = IsValid(OutCarry)
        ? OutCarry->GetCarriedComponent()
        : nullptr;

    AServingDishActor* Plate = IsValid(HeldComponent)
        ? Cast<AServingDishActor>(HeldComponent->GetOwner())
        : nullptr;

    return IsValid(Plate)
        && !Plate->IsActorBeingDestroyed()
        && Plate->MatchesLease(Plate->GetLeaseId())
        && HeldComponent == Plate->GetMesh()
        && Plate->IsCarried()
        ? Plate
        : nullptr;
}

bool UGuestDiningComponent::CanServeDinner(AActor* Interactor) const
{
    if (bServingDinner)
    {
        return false;
    }

    UHKCarryComponent* Carry = nullptr;
    const AServingDishActor* Plate = GetHeldDinnerPlate(Interactor, Carry);

    return IsValid(Plate)
        && CanReceiveDinner(Plate)
        && IsValid(Plate->GetServingFood());
}

bool UGuestDiningComponent::TryServeDinner(AActor* Interactor)
{
    if (!CanServeDinner(Interactor))
    {
        return false;
    }

    // 손에서 그릇을 놓는 도중 같은 서빙이 다시 실행되지 않게 한다.
    TGuardValue<bool> ServingGuard(bServingDinner, true);

    UHKCarryComponent* Carry = nullptr;
    AServingDishActor* Plate = GetHeldDinnerPlate(Interactor, Carry);

    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
    ADiningSeat* CurrentSeat = Seat.Get();

    UFoodOrderSubsystem* Orders =
        GetWorld()->GetSubsystem<UFoodOrderSubsystem>();

    UGameClockSubsystem* Clock =
        GetWorld()->GetSubsystem<UGameClockSubsystem>();

    if (!IsValid(Carry)
        || !IsValid(Plate)
        || !IsValid(Guest)
        || !IsValid(CurrentSeat)
        || !IsValid(Orders)
        || !IsValid(Clock))
    {
        return false;
    }

    USceneComponent* PlatePoint = CurrentSeat->GetPlatePoint();

    if (!IsValid(PlatePoint))
    {
        return false;
    }

    const FGuid ServingOrderId = DinnerOrderId;
    const FGuid ServingStayId = VisitStayId;
    const FGuid ServingVisitId = DiningVisitId;
    const FGuid PlateLease = Plate->GetLeaseId();

    const FTransform PreviousTransform = Plate->GetActorTransform();

    const TWeakObjectPtr<AServingDishActor> WeakPlate = Plate;
    const TWeakObjectPtr<UHKCarryComponent> WeakCarry = Carry;

    // 배치 실패 시 같은 대여 건의 그릇만 원래 상태로 돌린다.
    const auto RestorePlate = [WeakPlate, WeakCarry, PreviousTransform, PlateLease]()
    {
        AServingDishActor* RestoreTarget = WeakPlate.Get();

        if (!IsValid(RestoreTarget)
            || RestoreTarget->IsActorBeingDestroyed()
            || !RestoreTarget->MatchesLease(PlateLease)
            || RestoreTarget->IsCarried())
        {
            return;
        }

        RestoreTarget->DetachFromActor(
            FDetachmentTransformRules::KeepWorldTransform);

        RestoreTarget->SetActorTransform(
            PreviousTransform,
            false,
            nullptr,
            ETeleportType::TeleportPhysics);

        RestoreTarget->GetMesh()->SetSimulatePhysics(true);

        UHKCarryComponent* RestoreCarry = WeakCarry.Get();

        if (IsValid(RestoreCarry) && !RestoreCarry->IsCarrying())
        {
            RestoreCarry->TryPickup(RestoreTarget->GetMesh());
        }
    };

    if (!Carry->ReleaseForPlacement(Plate->GetMesh()))
    {
        RestorePlate();
        return false;
    }

    // 해제 이벤트에서 방문이나 그릇 상태가 바뀌었는지 확인한다.
    if (!IsValid(Plate)
        || Plate->IsActorBeingDestroyed()
        || !Plate->MatchesLease(PlateLease)
        || Plate->IsCarried()
        || !IsValid(CurrentSeat)
        || !IsValid(PlatePoint)
        || !IsValid(Orders)
        || !IsValid(Clock)
        || Seat.Get() != CurrentSeat
        || DinnerOrderId != ServingOrderId
        || VisitStayId != ServingStayId
        || DiningVisitId != ServingVisitId
        || !CanReceiveDinner(Plate))
    {
        RestorePlate();
        return false;
    }

    UFoodDefinition* ServedFood = Plate->GetServingFood();

    if (!IsValid(ServedFood))
    {
        RestorePlate();
        return false;
    }

    Plate->GetMesh()->SetSimulatePhysics(false);

    if (!Plate->AttachToComponent(
        PlatePoint,
        FAttachmentTransformRules::SnapToTargetNotIncludingScale))
    {
        RestorePlate();
        return false;
    }

    const double CurrentSeconds = Clock->GetTotalGameSeconds();
    FFoodOrderRecord ServedOrder;

    // 음식 종류가 달라도 제공을 완료하고 결과만 구분한다.
    if (!Plate->MatchesLease(PlateLease)
        || !CanReceiveDinner(Plate)
        || !Orders->TryMarkServed(
            ServingOrderId,
            Guest,
            ServingStayId,
            ServingVisitId,
            ServedFood,
            CurrentSeconds,
            ServedOrder))
    {
        RestorePlate();
        return false;
    }

    DinnerPlate = Plate;
    DinnerPlateLeaseId = PlateLease;
    bDinnerServed = true;

    // 정상 서빙은 음식을 받은 시점부터 식사 시간을 계산한다.
    WaitUntilSeconds =
        CurrentSeconds + FMath::Max(0.1f, DinnerEatGameMinutes) * 60.0;

    Plate->SetDinnerServed(true);

    if (UTutorialSubsystem* Tutorial =
        GetWorld()->GetSubsystem<UTutorialSubsystem>())
    {
        Tutorial->NotifyDinnerServed(ServedOrder);
    }

    // 접시와 손님 상태가 준비된 뒤 제공 결과를 전달한다.
    OnDinnerServed.Broadcast(ServedOrder);

    if (IsValid(Orders))
    {
        Orders->OnOrdersChanged.Broadcast();
    }

    // 제공이 확정된 음식의 결과에 따라 수입과 평판을 반영한다.
    if (UWorld* World = GetWorld())
    {
        if (ServedOrder.ServeResult == EFoodServeResult::Correct)
        {
            if (UHotelEconomySubsystem* Economy =
                World->GetSubsystem<UHotelEconomySubsystem>())
            {
                Economy->AddIncome(100.0f);
            }

            if (UHotelReputationSubsystem* Reputation =
                World->GetSubsystem<UHotelReputationSubsystem>())
            {
                Reputation->AddReputation(
                    EReputationReason::DinnerServedCorrectly);
            }
        }
        else if (ServedOrder.ServeResult == EFoodServeResult::WrongOrder)
        {
            if (UHotelReputationSubsystem* Reputation =
                World->GetSubsystem<UHotelReputationSubsystem>())
            {
                Reputation->AddReputation(
                    EReputationReason::DinnerWrongFoodServed);
            }
        }
    }

    // 이벤트 처리 중 방문이 끝나거나 손님이 재사용됐다면 반응을 시작하지 않는다.
    if (MatchesDinnerVisit(ServingStayId, ServingVisitId)
        && DinnerOrderId == ServingOrderId
        && bDinnerServed
        && !bReturning)
    {
        BeginDinnerReaction(ServedOrder.ServeResult);
    }

    return true;
}

void UGuestDiningComponent::BeginDinnerReaction(EFoodServeResult Result)
{
    if (Result != EFoodServeResult::Correct
        && Result != EFoodServeResult::WrongOrder)
    {
        return;
    }

    if (!bVisitActive
        || bReturning
        || !bPlacedAtSeat
        || !bDinnerServed
        || ActiveDinnerReaction != EFoodServeResult::None)
    {
        return;
    }

    const bool bWrongOrder = Result == EFoodServeResult::WrongOrder;

    // 다른 식당 동작이 진행 중이면 반응을 겹쳐 재생하지 않는다.
    if (IsValid(ActiveDiningMontage))
    {
        if (bWrongOrder)
        {
            BeginReturnToRoom();
        }

        return;
    }

    const TArray<TObjectPtr<UAnimMontage>>& Montages =
        bWrongOrder
            ? WrongDinnerReactionMontages
            : CorrectDinnerReactionMontages;

    // 비어 있는 항목을 제외하고 재생할 후보를 모은다.
    TArray<UAnimMontage*, TInlineAllocator<4>> Candidates;

    for (const TObjectPtr<UAnimMontage>& Montage : Montages)
    {
        if (IsValid(Montage.Get()))
        {
            Candidates.Add(Montage.Get());
        }
    }

    // 반응이 없으면 정상 서빙은 식사를 이어가고, 불일치는 퇴장한다.
    if (Candidates.IsEmpty())
    {
        if (bWrongOrder)
        {
            BeginReturnToRoom();
        }

        return;
    }

    const int32 RandomIndex = FMath::RandRange(0, Candidates.Num() - 1);

    ActiveDinnerReaction = Result;
    bSeatedPose = true;
    bStandUpCompleted = false;

    if (!PlayDiningMontage(Candidates[RandomIndex], false))
    {
        ActiveDinnerReaction = EFoodServeResult::None;

        // 재생에 실패해도 서빙 결과에 맞는 행동을 이어간다.
        if (bWrongOrder)
        {
            BeginReturnToRoom();
        }
    }
}
void UGuestDiningComponent::ClearDinnerPlate()
{
    AServingDishActor* Plate = DinnerPlate.Get();
    const FGuid ExpectedLease = DinnerPlateLeaseId;

    // 중복 호출되어도 같은 그릇을 다시 반환하지 않는다.
    DinnerPlate = nullptr;
    DinnerPlateLeaseId.Invalidate();

    if (!IsValid(Plate)
        || Plate->IsActorBeingDestroyed()
        || !Plate->MatchesLease(ExpectedLease)
        || Plate->IsCarried())
    {
        return;
    }

    UWorld* World = GetWorld();
    UServingDishPoolSubsystem* Pool = World
        ? World->GetSubsystem<UServingDishPoolSubsystem>()
        : nullptr;

    if (!Pool || !Pool->ReleaseDish(Plate, ExpectedLease))
    {
        // 월드 종료 등으로 풀을 사용할 수 없으면 그릇을 제거한다.
        Plate->Destroy();
    }
}

void UGuestDiningComponent::CancelDinnerOrder(EFoodOrderCancelReason Reason)
{
    if (!DinnerOrderId.IsValid())
    {
        return;
    }

    // 취소 이벤트에서 다시 호출돼도 같은 주문을 중복 처리하지 않는다.
    const FGuid OrderIdToCancel = DinnerOrderId;
    DinnerOrderId.Invalidate();

    UWorld* World = GetWorld();

    if (!IsValid(World))
    {
        return;
    }

    UFoodOrderSubsystem* Orders =
        World->GetSubsystem<UFoodOrderSubsystem>();

    if (!IsValid(Orders))
    {
        return;
    }

    FFoodOrderRecord Order;

    // 주문을 접수하지 않은 채 대기 시간이 끝난 경우만 감점한다.
    const bool bMissedDinnerOrder =
        Reason == EFoodOrderCancelReason::ServiceWaitExpired
        && Orders->GetOrder(OrderIdToCancel, Order)
        && Order.Service == EFoodOrderService::Restaurant
        && Order.State == EFoodOrderState::PendingAcceptance
        && Order.Guest.Get() == GetOwner()
        && Order.StayId == VisitStayId
        && Order.VisitId == DiningVisitId;

    Orders->CancelOrder(OrderIdToCancel, Reason);

    if (bMissedDinnerOrder && IsValid(World))
    {
        if (UHotelReputationSubsystem* Reputation =
            World->GetSubsystem<UHotelReputationSubsystem>())
        {
            Reputation->AddReputation(
                EReputationReason::DinnerOrderNotTaken);
        }
    }
}

// 객실 복귀와 방문 정리
void UGuestDiningComponent::BeginReturnToRoom()
{
    ClearBreakfastPlate();

    CancelDinnerOrder(EFoodOrderCancelReason::VisitEnded);

    bReturning = true;

    const double WorldNow = GetWorld()->GetTimeSeconds();

    // 이동을 시작하지 못하면 월드 시간 5초 뒤 다시 시도
    NextReturnAttemptWorldSeconds = WorldNow + 5.0;

    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());

    UGuestParty* Party = IsValid(Guest) ? Guest->GetParty() : nullptr;

    if (!IsValid(Guest)
        || !IsValid(Party)
        || Party->GetStayId() != VisitStayId
        || !Party->IsStaying())
    {
        return;
    }

    if (bPlacedAtSeat)
    {
        Guest->GuestState = EGuestState::LeavingDiningSeat;
    }

    // 앉아 있다면 이동을 시작하기 전에 의자 앞으로 나온다.
    if (!PrepareForMovement())
    {
        return;
    }

    ARoomActor* Room = Party->GetAssignedRoom();

    AActor* Target = IsValid(Room) ? Room->GetArrivalTarget() : nullptr;

    if (!IsValid(Target))
    {
        return;
    }

    Guest->CancelAction();

    if (!Guest->BeginMoveTo(Target, EGuestState::ReturningFromBuffet))
    {
        return;
    }

    ReleaseBuffetReservation();
    ReleaseSeatReservation();

    NextReturnAttemptWorldSeconds =
        WorldNow + FMath::Max(1.0f, MovementTimeoutSeconds);
}

void UGuestDiningComponent::ReleaseBuffetReservation()
{
    if (IBreakfastServingSource* Station = Cast<IBreakfastServingSource>(Buffet.Get()))
    {
        Station->LeaveQueue(GetOwner(), VisitId);
    }

    QueueTarget.Reset();
    Buffet.Reset();
    VisitId.Invalidate();
}

void UGuestDiningComponent::ClearVisit()
{
    ClearBreakfastPlate();
    ClearDinnerPlate();
    bDinnerServed = false;

    CancelDinnerOrder(EFoodOrderCancelReason::VisitEnded);

    RestoreSeatMovement();
    ReleaseSeatReservation();
    ReleaseBuffetReservation();

    MealType = EGuestMealType::None;
    PendingDinnerFood = nullptr;
    bFinishingBreakfast = false;

    DiningVisitId.Invalidate();
    VisitStayId.Invalidate();
    VisitDay = -1;

    bVisitActive = false;
    bReturning = false;
    bDinnerPrepared = false;

    WaitUntilSeconds = -1.0;
    MoveDeadlineWorldSeconds = -1.0;
    NextReturnAttemptWorldSeconds = -1.0;

    SeatExitFloorLocation = FVector::ZeroVector;

    // 당일 재방문을 막기 위해 조식, 석식 방문 기록은 유지
}

void UGuestDiningComponent::ResetForPool()
{
    ClearVisit();

    LastBreakfastStayId.Invalidate();
    LastBreakfastDay = -1;

    LastDinnerStayId.Invalidate();
    LastDinnerDay = -1;

    NextStartAttemptWorldSeconds = 0.0;
}

void UGuestDiningComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ResetForPool();

    Super::EndPlay(EndPlayReason);
}
