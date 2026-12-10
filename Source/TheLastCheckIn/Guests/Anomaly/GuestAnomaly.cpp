#include "Guests/Anomaly/GuestAnomaly.h"
#include "TheLastCheckIn.h"
#include "Guests/Anomaly/GuestAnomalyComponent.h"
#include "Guests/Anomaly/GuestAnomalyDefinition.h"
#include "Guests/Anomaly/GuestActionLocation.h"
#include "Guests/GuestCharacter.h"
#include "Guests/Party/GuestParty.h"
#include "Systems/Night/Night/Anomaly/AnomalyManagerSubsystem.h"
#include "Core/Time/GameClockSubsystem.h"
#include "Core/Time/GameTimeMath.h"
#include "Core/GameFlow/HotelPhaseSubsystem.h"
#include "Core/Reputation/HotelReputationSubsystem.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace
{
    template <typename T>
    //배열의 순서를 무작위로 섞는 함수
    void ShuffleItems(TArray<T>& Items)
    {
        for (int32 Index = Items.Num() - 1; Index > 0; --Index)
        {
            Items.Swap(Index, FMath::RandRange(0, Index));
        }
    }
}

AGuestAnomaly::AGuestAnomaly()
{
    PrimaryActorTick.bCanEverTick = false;

    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AGuestAnomaly::BeginPlay()
{
    Super::BeginPlay();

    UWorld* World = GetWorld();

    if (!World)
    {
        return;
    }

    Clock = World->GetSubsystem<UGameClockSubsystem>();

    if (IsValid(Clock))
    {
        Clock->OnTimeAdvanced.AddUniqueDynamic(
            this,
            &AGuestAnomaly::HandleTimeAdvanced);
    }

    if (UAnomalyManagerSubsystem* Manager =
        World->GetSubsystem<UAnomalyManagerSubsystem>())
    {
        // 플레이 중 생성된 사건도 등록
        Manager->RegisterAnomaly(this);

        if (AnomalyId.IsNone() ||
            Manager->FindAnomaly(AnomalyId) != this)
        {
            UE_LOG(
                LogGuests,
                Warning,
                TEXT("Guest anomaly needs a unique AnomalyId: %s"),
                *GetName());
        }
    }

    if (bAutomaticStart && bAutoSchedule)
    {
        UE_LOG(
            LogGuests,
            Warning,
            TEXT("Guest anomaly has both bAutomaticStart and bAutoSchedule enabled; it can be started by itself and by the anomaly manager: %s"),
            *GetName());
    }

    bReady = true;
    ScheduleNextStart();
}

bool AGuestAnomaly::IsInsideStartWindow() const
{
    if (!bUseStartTimeWindow)
    {
        return true;
    }

    if (!IsValid(Clock))
    {
        return false;
    }

    const int32 CurrentMinute =
        Clock->GetHour() * 60 + Clock->GetMinute();

    const int32 StartMinute =
        FMath::Clamp(StartWindowMinute, 0, 1439);

    const int32 EndMinute =
        FMath::Clamp(EndWindowMinute, 0, 1439);

    // 같은 시각이면 하루 전체 허용
    if (StartMinute == EndMinute)
    {
        return true;
    }

    if (StartMinute < EndMinute)
    {
        return CurrentMinute >= StartMinute
            && CurrentMinute < EndMinute;
    }

    // 자정을 넘는 시간대
    return CurrentMinute >= StartMinute
        || CurrentMinute < EndMinute;
}

void AGuestAnomaly::CollectCandidates(TArray<UGuestAnomalyComponent*>& OutGuests, TArray<AActor*>& OutPoints) const
{
    OutGuests.Reset();
    OutPoints.Reset();

    UWorld* World = GetWorld();

    if (!World || !IsValid(Definition))
    {
        return;
    }

    for (const TObjectPtr<AActor>& PointRef : ActionPoints)
    {
        AActor* Point = PointRef.Get();

        if (!IsValid(Point)
            || Point->IsActorBeingDestroyed()
            || Point->GetWorld() != World)
        {
            continue;
        }

        if (bSelectZoneFirst)
        {
            const AGuestActionPoint* ActionPoint =
                Cast<AGuestActionPoint>(Point);

            // 플레이어가 있는 구역이나 이미 예약된 지점은 제외
            if (!IsValid(ActionPoint) || !ActionPoint->IsAvailable())
            {
                continue;
            }
        }

        const bool bReserved =
            Participants.ContainsByPredicate(
                [Point](const FGuestAnomalyParticipant& Participant)
                {
                    return Participant.ContextActor.Get() == Point;
                });

        if (!bReserved)
        {
            OutPoints.AddUnique(Point);
        }
    }

    if (OutPoints.IsEmpty())
    {
        return;
    }

    for (TActorIterator<AGuestCharacter> It(World); It; ++It)
    {
        AGuestCharacter* Guest = *It;

        if (!IsValid(Guest) || Guest->IsActorBeingDestroyed())
        {
            continue;
        }

        UGuestAnomalyComponent* Component =
            Guest->GetAnomalyComponent();

        if (!IsValid(Component)
            || !Component->CanStartFor(Definition.Get(), OutPoints[0]))
        {
            continue;
        }

        const bool bAlreadyParticipating =
            Participants.ContainsByPredicate(
                [Component](const FGuestAnomalyParticipant& Participant)
                {
                    return Participant.Component.Get() == Component;
                });

        if (bAlreadyParticipating)
        {
            continue;
        }

        UGuestParty* Party = Guest->GetParty();

        if (bExcludeGuestsPastCheckout && IsValid(Party))
        {
            const double CheckoutTime = Party->GetCheckoutTime();

            if (CheckoutTime >= 0.0
                && (!IsValid(Clock)
                    || Clock->GetTotalGameSeconds() >= CheckoutTime))
            {
                continue;
            }
        }

        OutGuests.Add(Component);
    }
}

void AGuestAnomaly::SelectRandomZone(TArray<AActor*>& Points) const
{
    if (!bSelectZoneFirst)
    {
        return;
    }

    TMap<AGuestActionZone*, TArray<AActor*>> PointsByZone;

    for (AActor* Actor : Points)
    {
        AGuestActionPoint* Point = Cast<AGuestActionPoint>(Actor);

        if (!IsValid(Point) || !Point->IsAvailable())
        {
            continue;
        }

        PointsByZone.FindOrAdd(Point->Zone.Get()).Add(Point);
    }

    Points.Reset();

    if (PointsByZone.IsEmpty())
    {
        return;
    }

    TArray<AGuestActionZone*> Zones;
    PointsByZone.GetKeys(Zones);

    const int32 ZoneIndex =
        FMath::RandRange(0, Zones.Num() - 1);

    // 지점 수에 관계없이 각 구역을 같은 확률로 선택
    // 이후 지점 추첨에는 선택된 구역의 지점만 사용
    Points = MoveTemp(
        PointsByZone.FindChecked(Zones[ZoneIndex]));
}

bool AGuestAnomaly::CanStartAnomaly() const
{
    UWorld* World = GetWorld();

    if (!World ||
        !bReady ||
        bEndingPlay ||
        IsActorBeingDestroyed() ||
        bChangingIncident ||
        bEvaluationQueued ||
        IsRunning() ||
        !Participants.IsEmpty() ||
        AnomalyId.IsNone() ||
        !IsValid(Definition) ||
        !IsInsideStartWindow())
    {
        return false;
    }

    if (const UHotelPhaseSubsystem* Phase =
        World->GetSubsystem<UHotelPhaseSubsystem>())
    {
        if (Phase->GetCurrentPhase() == EHotelPhase::Settlement)
        {
            return false;
        }
    }

    const UAnomalyManagerSubsystem* Manager =
        World->GetSubsystem<UAnomalyManagerSubsystem>();

    if (!Manager || Manager->FindAnomaly(AnomalyId) != this)
    {
        return false;
    }

    TArray<UGuestAnomalyComponent*> Guests;
    TArray<AActor*> Points;
    CollectCandidates(Guests, Points);

    return !Guests.IsEmpty() && !Points.IsEmpty();
}

void AGuestAnomaly::BindParticipant(const FGuestAnomalyParticipant& Participant)
{
    if (UGuestAnomalyComponent* Component =
        Participant.Component.Get())
    {
        Component->OnResolved.AddUniqueDynamic(
            this,
            &AGuestAnomaly::HandleParticipantResolved);

        Component->OnCancelled.AddUniqueDynamic(
            this,
            &AGuestAnomaly::HandleParticipantCancelled);
    }

    if (AGuestCharacter* Guest = Participant.Guest.Get())
    {
        Guest->OnEndPlay.AddUniqueDynamic(
            this,
            &AGuestAnomaly::HandleParticipantActorEndPlay);
    }

    if (AActor* Point = Participant.ContextActor.Get())
    {
        Point->OnEndPlay.AddUniqueDynamic(
            this,
            &AGuestAnomaly::HandleParticipantActorEndPlay);
    }
}

void AGuestAnomaly::UnbindParticipant(const FGuestAnomalyParticipant& Participant)
{
    if (UGuestAnomalyComponent* Component =
        Participant.Component.Get())
    {
        Component->OnResolved.RemoveDynamic(
            this,
            &AGuestAnomaly::HandleParticipantResolved);

        Component->OnCancelled.RemoveDynamic(
            this,
            &AGuestAnomaly::HandleParticipantCancelled);
    }

    if (AGuestCharacter* Guest = Participant.Guest.Get())
    {
        Guest->OnEndPlay.RemoveDynamic(
            this,
            &AGuestAnomaly::HandleParticipantActorEndPlay);
    }

    if (AActor* Point = Participant.ContextActor.Get())
    {
        Point->OnEndPlay.RemoveDynamic(
            this,
            &AGuestAnomaly::HandleParticipantActorEndPlay);
    }
}

bool AGuestAnomaly::TryAddParticipant()
{
    if (Participants.Num() >= FMath::Max(1, MaxParticipants))
    {
        return false;
    }

    TArray<UGuestAnomalyComponent*> Guests;
    TArray<AActor*> Points;

    CollectCandidates(Guests, Points);

    // 구역을 먼저 선택한 뒤 해당 구역 안에서 지점을 선택
    SelectRandomZone(Points);

    ShuffleItems(Guests);
    ShuffleItems(Points);

    for (UGuestAnomalyComponent* Component : Guests)
    {
        for (AActor* Point : Points)
        {
            if (!IsValid(Component)
                || !IsValid(Point)
                || !Component->CanStartFor(Definition.Get(), Point))
            {
                continue;
            }

            if (!Component->StartAnomaly(Definition.Get(), Point))
            {
                continue;
            }

            FGuestAnomalyParticipant Participant;

            Participant.Guest =
                Cast<AGuestCharacter>(Component->GetOwner());

            Participant.Component = Component;
            Participant.ContextActor = Point;

            Participant.ParticipationId = Component->GetParticipationId();
            
            Participant.bResolved = Component->IsResolutionSucceeded();

            Participants.Add(Participant);
            BindParticipant(Participant);

            // 시작 중 즉시 해결된 경우도 확인
            QueueEvaluation();

            UE_LOG(
                LogGuests,
                Log,
                TEXT("Guest anomaly participant added: %s, total=%d"),
                *GetNameSafe(Component->GetOwner()),
                Participants.Num());

            return true;
        }
    }

    return false;
}

bool AGuestAnomaly::StartAnomaly()
{
    if (!CanStartAnomaly())
    {
        return false;
    }

    TGuardValue<bool> Guard(bChangingIncident, true);

    ClearEvaluation();

    bHadParticipantFailure = false;

    // 첫 참여자의 실행이 성공해야 사건 활성화
    if (!TryAddParticipant())
    {
        return false;
    }

    if (!Super::StartAnomaly())
    {
        CleanupParticipants(false);
        return false;
    }

    if (bEndingPlay || IsActorBeingDestroyed() || !IsRunning())
    {
        CleanupParticipants(false);
        return false;
    }

    ScheduleNextSpread();
    QueueEvaluation();

    return true;
}

bool AGuestAnomaly::IsSameParticipation(const FGuestAnomalyParticipant& Participant) const
{
    const UGuestAnomalyComponent* Component =
        Participant.Component.Get();

    return IsValid(Component)
        && Participant.ParticipationId.IsValid()
        && Component->GetParticipationId() == Participant.ParticipationId;
}

bool AGuestAnomaly::AreParticipantsValid() const
{
    if (Participants.IsEmpty())
    {
        return false;
    }

    for (const FGuestAnomalyParticipant& Participant : Participants)
    {
        // 해결된 참여자는 이동 상태 검사 제외
        if (Participant.bResolved)
        {
            continue;
        }
        
        if (!Participant.Guest.IsValid() ||
            !Participant.ContextActor.IsValid() ||
            !IsSameParticipation(Participant))
        {
            return false;
        }

        if (Participant.Guest->IsActorBeingDestroyed() ||
            Participant.ContextActor->IsActorBeingDestroyed() ||
            !Participant.Component->IsBusy())
        {
            return false;
        }
    }

    return true;
}

bool AGuestAnomaly::AreAllParticipantsResolved() const
{
    if (!AreParticipantsValid())
    {
        return false;
    }

    for (const FGuestAnomalyParticipant& Participant : Participants)
    {
        if (!Participant.bResolved)
        {
            return false;
        }
    }

    return true;
}

void AGuestAnomaly::HandleParticipantResolved(UGuestAnomalyComponent* Component)
{
    if (!IsValid(Component))
    {
        return;
    }

    for (FGuestAnomalyParticipant& Participant : Participants)
    {
        if (Participant.Component.Get() == Component
            && Participant.ParticipationId == Component->GetParticipationId())
        {
            Participant.bResolved = true;
            QueueEvaluation();
            return;
        }
    }
}

void AGuestAnomaly::HandleParticipantCancelled(UGuestAnomalyComponent* Component)
{
    if (bEndingPlay || !IsValid(Component))
    {
        return;
    }

    const int32 Index = Participants.IndexOfByPredicate(
        [Component](const FGuestAnomalyParticipant& Participant)
        {
            return Participant.Component.Get() == Component
                && Participant.ParticipationId
                    == Component->GetParticipationId();
        });

    if (Index == INDEX_NONE || Participants[Index].bResolved)
    {
        return;
    }

    // 실패한 손님만 사건에서 분리한다.
    UnbindParticipant(Participants[Index]);
    Participants.RemoveAt(Index);
    bHadParticipantFailure = true;

    // 콜백이 끝난 뒤 남은 참여자 상태를 평가한다.
    QueueEvaluation();
}

void AGuestAnomaly::HandleParticipantActorEndPlay(AActor* Actor,EEndPlayReason::Type EndPlayReason)
{
    QueueEvaluation();
}

void AGuestAnomaly::QueueEvaluation(bool bRequestFailure)
{
    UWorld* World = GetWorld();

    if (bEndingPlay || !World)
    {
        return;
    }

    bFailureRequested |= bRequestFailure;

    if (bEvaluationQueued)
    {
        return;
    }

    bEvaluationQueued = true;

    EvaluationTimer =
        World->GetTimerManager().SetTimerForNextTick(
            this,
            &AGuestAnomaly::EvaluateIncident);
}

void AGuestAnomaly::EvaluateIncident()
{
    EvaluationTimer.Invalidate();
    bEvaluationQueued = false;

    if (bEndingPlay)
    {
        return;
    }

    if (bChangingIncident)
    {
        QueueEvaluation();
        return;
    }

    if (!IsRunning())
    {
        bFailureRequested = false;
        return;
    }

    if (bFailureRequested || !AreParticipantsValid())
    {
        Fail();
        return;
    }

    if (AreAllParticipantsResolved())
    {
        if (bHadParticipantFailure)
        {
            Fail();
        }
        else
        {
            Resolve();
        }
    }
}

void AGuestAnomaly::ClearEvaluation()
{
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(EvaluationTimer);
    }

    EvaluationTimer.Invalidate();
    bEvaluationQueued = false;
    bFailureRequested = false;
}

void AGuestAnomaly::CleanupParticipants(bool bResolved)
{
    ClearEvaluation();

    // 사건 종료 후 객실 복귀 유지
    const bool bReturnToRoom = !bEndingPlay;

    TArray<FGuestAnomalyParticipant> OldParticipants =
        MoveTemp(Participants);

    Participants.Reset();

    // 정리 중 발생하는 취소 이벤트는 다시 받지 않는다.
    for (const FGuestAnomalyParticipant& Participant : OldParticipants)
    {
        UnbindParticipant(Participant);
    }

    for (const FGuestAnomalyParticipant& Participant : OldParticipants)
    {
        if (!IsSameParticipation(Participant))
        {
            continue;
        }

        UGuestAnomalyComponent* Component =
            Participant.Component.Get();

        if (!IsValid(Component) || !Component->IsBusy())
        {
            continue;
        }

        if (bReturnToRoom)
        {
            // 이미 복귀 중인 손님은 기존 복귀를 계속한다.
            Component->ReturnToRoomAfterIncidentEnd();
        }
        else if (bResolved &&
            Component->GetPhase() == EGuestAnomalyPhase::Resolved)
        {
            Component->FinishIncident();
        }
        else
        {
            Component->CancelAnomaly();
        }
    }
}

void AGuestAnomaly::ScheduleNextStart()
{
    if (!IsValid(Clock) || !Clock->IsClockRunning())
    {
        NextStartGameSeconds = -1.0;
        return;
    }

    const float MinMinutes =
        FMath::Max(0.1f, MinStartIntervalGameMinutes);

    const float MaxMinutes =
        FMath::Max(MinMinutes, MaxStartIntervalGameMinutes);

    NextStartGameSeconds =
        Clock->GetTotalGameSeconds()
        + GameTime::MinutesToSeconds(FMath::FRandRange(MinMinutes, MaxMinutes));
}

void AGuestAnomaly::ScheduleNextSpread()
{
    if (!IsValid(Clock) || !Clock->IsClockRunning())
    {
        NextSpreadGameSeconds = -1.0;
        return;
    }

    NextSpreadGameSeconds =
        Clock->GetTotalGameSeconds()
        + GameTime::MinutesToSeconds(FMath::Max(0.1f, SpreadIntervalGameMinutes));
}

bool AGuestAnomaly::Resolve()
{
    if (bEndingPlay ||
        bChangingIncident ||
        bFailureRequested ||
        !IsRunning() ||
        !AreAllParticipantsResolved())
    {
        return false;
    }

    TGuardValue<bool> Guard(bChangingIncident, true);

    ClearEvaluation();

    if (!Super::Resolve())
    {
        return false;
    }
    
    
    // 사건 해결 보상
    if (UHotelReputationSubsystem* Reputation =
        GetWorld()->GetSubsystem<UHotelReputationSubsystem>())
    {
        Reputation->AddReputation(EReputationReason::AnomalyGuestHandled);
    }

    NextSpreadGameSeconds = -1.0;
    CleanupParticipants(true);
    ScheduleNextStart();

    return true;
}

bool AGuestAnomaly::Fail()
{
    if (bEndingPlay || !IsRunning())
    {
        return false;
    }

    if (bChangingIncident)
    {
        QueueEvaluation(true);
        return false;
    }

    TGuardValue<bool> Guard(bChangingIncident, true);

    ClearEvaluation();

    if (!Super::Fail())
    {
        return false;
    }

    NextSpreadGameSeconds = -1.0;
    CleanupParticipants(false);
    ScheduleNextStart();

    return true;
}

void AGuestAnomaly::HandleTimeAdvanced(double PreviousSeconds,double CurrentSeconds)
{
    if (!bReady ||
        bEndingPlay ||
        bChangingIncident ||
        bEvaluationQueued ||
        !IsValid(Clock) ||
        !Clock->IsClockRunning())
    {
        return;
    }

    // 호텔 시계를 과거로 초기화한 경우
    if (CurrentSeconds < PreviousSeconds)
    {
        ScheduleNextStart();
        ScheduleNextSpread();
        return;
    }

    if (const UHotelPhaseSubsystem* Phase =
        GetWorld()->GetSubsystem<UHotelPhaseSubsystem>())
    {
        if (Phase->GetCurrentPhase() == EHotelPhase::Settlement)
        {
            if (IsRunning())
            {
                Fail();
            }

            return;
        }
    }

    if (IsRunning())
    {
        if (Participants.Num() >= FMath::Max(1, MaxParticipants))
        {
            return;
        }

        if (NextSpreadGameSeconds < 0.0)
        {
            ScheduleNextSpread();
            return;
        }

        if (CurrentSeconds < NextSpreadGameSeconds)
        {
            return;
        }

        ScheduleNextSpread();

        if (!bAllowSpreadOutsideWindow && !IsInsideStartWindow())
        {
            return;
        }

        // 추가 참여 직전 상태 재확인
        if (!AreParticipantsValid())
        {
            QueueEvaluation(true);
            return;
        }

        if (AreAllParticipantsResolved())
        {
            QueueEvaluation();
            return;
        }

        TGuardValue<bool> Guard(bChangingIncident, true);
        TryAddParticipant();
        return;
    }

    if (!bAutomaticStart)
    {
        return;
    }

    if (NextStartGameSeconds < 0.0)
    {
        ScheduleNextStart();
        return;
    }

    if (CurrentSeconds < NextStartGameSeconds)
    {
        return;
    }

    // 후보가 없어도 다음 시도를 예약
    ScheduleNextStart();

    if (!CanStartAnomaly())
    {
        return;
    }

    if (UAnomalyManagerSubsystem* Manager =
        GetWorld()->GetSubsystem<UAnomalyManagerSubsystem>())
    {
        Manager->StartAnomalyById(AnomalyId);
    }
}

void AGuestAnomaly::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    bEndingPlay = true;
    bReady = false;

    TGuardValue<bool> Guard(bChangingIncident, true);

    if (IsValid(Clock))
    {
        Clock->OnTimeAdvanced.RemoveDynamic(
            this,
            &AGuestAnomaly::HandleTimeAdvanced);
    }

    ClearEvaluation();

    // 플레이 중 사건 액터가 제거됨
    if (IsRunning() &&
        (EndPlayReason == EEndPlayReason::Destroyed ||
         EndPlayReason == EEndPlayReason::RemovedFromWorld))
    {
        Super::Fail();
    }

    CleanupParticipants(false);

    Super::EndPlay(EndPlayReason);
}
