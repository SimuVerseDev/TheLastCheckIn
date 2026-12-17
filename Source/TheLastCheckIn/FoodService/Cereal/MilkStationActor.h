#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/Interaction/Interactable.h"
#include "FoodService/Breakfast/BreakfastServingSource.h"
#include "MilkStationActor.generated.h"

class ACerealBowlActor;
class UArrowComponent;
class UBoxComponent;
class USceneComponent;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMilkStationChanged, int32, RemainingServings);

/*
시리얼 디스펜서 옆에 두는 우유 스테이션.
손님은 디스펜서에서 시리얼 그릇을 받은 뒤 여기 들러 우유를 붓고 좌석으로 간다.
플레이어는 우유팩(UMilkCartonComponent)을 든 채 E를 눌러 우유를 채운다.

손님 도착 판정에 쓰이도록 조식 제공처(IBreakfastServingSource)를 구현하지만,
대기열은 디스펜서가 맡으므로 대기열·음식 전달 함수는 쓰지 않는다.
*/
UCLASS()
class THELASTCHECKIN_API AMilkStationActor
	: public AActor
	, public IInteractable
	, public IBreakfastServingSource
{
	GENERATED_BODY()

public:
	AMilkStationActor();

	UFUNCTION(BlueprintPure, Category = "Food|Cereal")
	bool HasMilk() const
	{
		return RemainingServings > 0;
	}

	UFUNCTION(BlueprintPure, Category = "Food|Cereal")
	int32 GetRemainingServings() const
	{
		return RemainingServings;
	}

	// 손님이 머무르며 우유를 붓는 게임 시간(분)
	float GetPourGameMinutes() const
	{
		return PourGameMinutes;
	}

	// 그릇에 우유를 붓고 1인분 줄인다. 우유가 없거나 이미 부은 그릇이면 false.
	bool TryPourMilk(ACerealBowlActor* Bowl);

	// 상태를 직접 바꿀 때 사용 (테스트, 다음 날 초기화 등)
	UFUNCTION(BlueprintCallable, Category = "Food|Cereal")
	void SetRemainingServings(int32 NewServings);

	UPROPERTY(BlueprintAssignable, Category = "Food|Cereal")
	FOnMilkStationChanged OnMilkChanged;

	/*
	Interact : E키
	*/
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual bool CanInteractWhileCarrying_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(AActor* Interactor) const override;
	virtual void Interact_Implementation(AActor* Interactor) override;

	/*
	조식 제공처 : 손님 도착 판정용 (대기열은 디스펜서가 맡는다)
	*/
	virtual bool HasFood() const override;
	virtual bool TryJoinQueue(AActor* Requester, FGuid RequestId) override;
	virtual AActor* GetQueuePoint(AActor* Requester, FGuid RequestId) override;
	virtual void LeaveQueue(AActor* Requester, FGuid RequestId) override;
	virtual bool TryReserveServingPoint(AActor* Requester, FGuid RequestId) override;
	virtual void ReleaseServingPoint(AActor* Requester, FGuid RequestId) override;
	virtual AFoodPlateActor* TryTakeServing(
		AActor* Requester,
		FGuid RequestId,
		const FTransform& PlateTransform) override;
	virtual FRotator GetServingRotation() const override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	// 우유팩 모양 본체 (충돌·상호작용 대상). 우유가 없으면 숨긴다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> StationMesh;

	// 손님이 우유를 부을 때 서 있을 영역 (GuestArrivalArea 태그로 도착 판정)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> ArrivalArea;

	// 우유를 붓는 손님이 바라볼 방향
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UArrowComponent> ServingDirection;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cereal", meta = (ClampMin = "0.1", Units = "min"))
	float PourGameMinutes = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food|Cereal")
	FText FillPrompt = NSLOCTEXT("Food", "FillMilk", "우유 채우기");

	// 레벨에 배치할 때 처음부터 채워 둘 인분 (0이면 비어 있음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cereal", meta = (ClampMin = "0"))
	int32 StartServings = 0;

private:
	void RefreshAppearance();

	int32 RemainingServings = 0;
};
