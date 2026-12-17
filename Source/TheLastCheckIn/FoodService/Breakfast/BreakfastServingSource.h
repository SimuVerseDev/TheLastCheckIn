#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "BreakfastServingSource.generated.h"

class AActor;
class AFoodPlateActor;

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UBreakfastServingSource : public UInterface
{
	GENERATED_BODY()
};

/*
손님이 조식을 가져가는 곳 (뷔페 트레이, 시리얼 디스펜서 등).
손님은 이 인터페이스만 사용해 줄을 서고, 차례가 되면 접시를 받아 간다.
*/
class THELASTCHECKIN_API IBreakfastServingSource
{
	GENERATED_BODY()

public:
	// 손님이 가져갈 음식이 남아 있는지
	virtual bool HasFood() const = 0;

	/*
	손님 대기열
	*/
	virtual bool TryJoinQueue(AActor* Requester, FGuid RequestId) = 0;

	virtual AActor* GetQueuePoint(AActor* Requester, FGuid RequestId) = 0;

	virtual void LeaveQueue(AActor* Requester, FGuid RequestId) = 0;

	virtual bool TryReserveServingPoint(AActor* Requester, FGuid RequestId) = 0;

	virtual void ReleaseServingPoint(AActor* Requester, FGuid RequestId) = 0;

	/*
	손님 음식 전달
	*/
	virtual AFoodPlateActor* TryTakeServing(
		AActor* Requester,
		FGuid RequestId,
		const FTransform& PlateTransform) = 0;

	// 음식 앞에 선 손님이 바라볼 방향
	virtual FRotator GetServingRotation() const = 0;

	/*
	음식을 받은 뒤 마무리 (예: 시리얼에 우유 붓기). 기본값은 마무리 없이 바로 좌석으로 간다.
	*/
	// 접시를 받은 손님이 들를 곳 (이 인터페이스를 구현하고 GuestArrivalArea가 있는 액터). 없으면 nullptr.
	virtual AActor* GetFinishingStation(AActor* Requester, FGuid RequestId) const
	{
		return nullptr;
	}

	// 들를 곳에 도착한 뒤 머무를 게임 시간(분)
	virtual float GetFinishingGameMinutes() const
	{
		return 0.0f;
	}

	// 들를 곳에서 머무른 뒤 호출된다. 손님이 도착하지 못했으면 bArrived가 false다.
	virtual void FinishServing(AActor* Requester, FGuid RequestId, AFoodPlateActor* Plate, bool bArrived)
	{
	}
};
