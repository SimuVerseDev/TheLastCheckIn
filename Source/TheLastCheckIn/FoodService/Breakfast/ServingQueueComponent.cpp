#include "FoodService/Breakfast/ServingQueueComponent.h"

#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UServingQueueComponent::UServingQueueComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UServingQueueComponent::IsValidRequester(const AActor* Requester, FGuid RequestId) const
{
	return IsValid(Requester)
		&& !Requester->IsActorBeingDestroyed()
		&& Requester->GetWorld() == GetWorld()
		&& RequestId.IsValid();
}

void UServingQueueComponent::RemoveInvalidQueueGuests()
{
	WaitingQueue.RemoveAll([](const FQueueEntry& Entry)
	{
		const AActor* Guest = Entry.Guest.Get();
		return !IsValid(Guest) || Guest->IsActorBeingDestroyed();
	});
}

bool UServingQueueComponent::TryJoinQueue(AActor* Requester, FGuid RequestId)
{
	RemoveInvalidQueueGuests();

	if (!IsValidRequester(Requester, RequestId) || QueuePoints.IsEmpty())
	{
		return false;
	}

	// 비어 있거나 중복된 대기 위치에는 손님을 배정하지 않는다.
	TSet<ATargetPoint*> UsedPoints;
	for (const TObjectPtr<ATargetPoint>& PointRef : QueuePoints)
	{
		ATargetPoint* Point = PointRef.Get();
		if (!IsValid(Point) || Point->IsActorBeingDestroyed()
			|| Point->GetWorld() != GetWorld() || UsedPoints.Contains(Point))
		{
			return false;
		}
		UsedPoints.Add(Point);
	}

	for (const FQueueEntry& Entry : WaitingQueue)
	{
		if (Entry.Guest.Get() == Requester)
		{
			return Entry.VisitId == RequestId;
		}
	}

	if (ReservedGuest.Get() == Requester || WaitingQueue.Num() >= QueuePoints.Num())
	{
		return false;
	}

	WaitingQueue.Add({Requester, RequestId});
	return true;
}

AActor* UServingQueueComponent::GetQueuePoint(AActor* Requester, FGuid RequestId)
{
	RemoveInvalidQueueGuests();

	const int32 Index = WaitingQueue.IndexOfByPredicate(
		[Requester, RequestId](const FQueueEntry& Entry)
		{
			return Entry.Guest.Get() == Requester && Entry.VisitId == RequestId;
		});

	if (!QueuePoints.IsValidIndex(Index))
	{
		return nullptr;
	}

	ATargetPoint* Point = QueuePoints[Index].Get();
	return IsValid(Point) && !Point->IsActorBeingDestroyed() ? Point : nullptr;
}

void UServingQueueComponent::LeaveQueue(AActor* Requester, FGuid RequestId)
{
	WaitingQueue.RemoveAll([Requester, RequestId](const FQueueEntry& Entry)
	{
		return Entry.Guest.Get() == Requester && Entry.VisitId == RequestId;
	});

	ReleaseServingPoint(Requester, RequestId);
}

bool UServingQueueComponent::TryReserveServingPoint(AActor* Requester, FGuid RequestId)
{
	RemoveInvalidQueueGuests();

	if (!IsValidRequester(Requester, RequestId))
	{
		return false;
	}

	if (ReservedGuest.IsValid() && !ReservedGuest->IsActorBeingDestroyed())
	{
		return OwnsReservation(Requester, RequestId);
	}

	if (WaitingQueue.IsEmpty()
		|| WaitingQueue[0].Guest.Get() != Requester
		|| WaitingQueue[0].VisitId != RequestId)
	{
		return false;
	}

	ReservedGuest = Requester;
	ReservationId = RequestId;

	// 음식 앞으로 이동하는 손님을 빼고 뒤 손님들의 순서를 당긴다.
	WaitingQueue.RemoveAt(0);

	return true;
}

void UServingQueueComponent::ReleaseServingPoint(AActor* Requester, FGuid RequestId)
{
	// 손님과 방문 번호가 모두 일치해야 예약을 해제한다.
	if (ReservedGuest.Get() == Requester
		&& RequestId.IsValid()
		&& ReservationId == RequestId)
	{
		ReservedGuest.Reset();
		ReservationId.Invalidate();
	}
}

bool UServingQueueComponent::OwnsReservation(AActor* Requester, FGuid RequestId) const
{
	return IsValid(Requester)
		&& !Requester->IsActorBeingDestroyed()
		&& ReservedGuest.Get() == Requester
		&& RequestId.IsValid()
		&& ReservationId == RequestId;
}
