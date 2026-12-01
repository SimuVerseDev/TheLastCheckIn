#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ServingQueueComponent.generated.h"

class ATargetPoint;

/*
조식 제공처의 손님 대기열과 음식 앞 자리 예약을 관리한다.
음식이 남아 있는지는 소유 액터가 판단해서 호출 전에 확인한다.
*/
UCLASS(ClassGroup = (Food), meta = (BlueprintSpawnableComponent))
class THELASTCHECKIN_API UServingQueueComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UServingQueueComponent();

	bool TryJoinQueue(AActor* Requester, FGuid RequestId);

	AActor* GetQueuePoint(AActor* Requester, FGuid RequestId);

	void LeaveQueue(AActor* Requester, FGuid RequestId);

	// 맨 앞 손님만 음식 앞 자리를 예약할 수 있다.
	bool TryReserveServingPoint(AActor* Requester, FGuid RequestId);

	void ReleaseServingPoint(AActor* Requester, FGuid RequestId);

	bool OwnsReservation(AActor* Requester, FGuid RequestId) const;

protected:
	// 맨 앞부터 순서대로 지정한다.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Food|Queue")
	TArray<TObjectPtr<ATargetPoint>> QueuePoints;

private:
	struct FQueueEntry
	{
		TWeakObjectPtr<AActor> Guest;
		FGuid VisitId;
	};

	void RemoveInvalidQueueGuests();

	bool IsValidRequester(const AActor* Requester, FGuid RequestId) const;

	TArray<FQueueEntry> WaitingQueue;

	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> ReservedGuest;

	FGuid ReservationId;
};
