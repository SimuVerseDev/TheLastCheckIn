#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/Interaction/Interactable.h"
#include "FoodService/Breakfast/BreakfastServingSource.h"
#include "CerealDispenserActor.generated.h"

class AFoodPlateActor;
class AMilkStationActor;
class UArrowComponent;
class UBoxComponent;
class UServingQueueComponent;
class UCerealBoxComponent;
class UFoodDefinition;
class UMaterialInterface;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCerealDispenserFilled);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCerealDispenserServed, int32, RemainingServings);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCerealDispenserEmptied);

/*
시리얼 박스(UCerealBoxComponent)를 든 채 E를 누르면 박스의 인분만큼 채워진다.
빈 접시를 든 채 E를 누르면 시리얼 음식 한 개가 접시에 담기고 남은 양이 줄어든다.
조식 제공처(IBreakfastServingSource)이기도 해서, 손님이 대기열에 섰다가 직접 시리얼을 접시에 받아 간다.
*/
UCLASS()
class THELASTCHECKIN_API ACerealDispenserActor
	: public AActor
	, public IInteractable
	, public IBreakfastServingSource
{
	GENERATED_BODY()

public:
	ACerealDispenserActor();

	UFUNCTION(BlueprintPure, Category = "Food|Cereal")
	bool IsFilled() const
	{
		return RemainingServings > 0;
	}

	UFUNCTION(BlueprintPure, Category = "Food|Cereal")
	int32 GetRemainingServings() const
	{
		return RemainingServings;
	}

	UFUNCTION(BlueprintPure, Category = "Food|Cereal")
	UFoodDefinition* GetCurrentFood() const
	{
		return CurrentFood.Get();
	}

	// 상태를 직접 바꿀 때 사용 (테스트, 다음 날 초기화 등). 채울 때는 StartCerealFood를 StartServings만큼 채운다.
	UFUNCTION(BlueprintCallable, Category = "Food|Cereal")
	void SetFilled(bool bNewFilled);

	UPROPERTY(BlueprintAssignable, Category = "Food|Cereal")
	FOnCerealDispenserFilled OnCerealFilled;

	UPROPERTY(BlueprintAssignable, Category = "Food|Cereal")
	FOnCerealDispenserServed OnCerealServed;

	UPROPERTY(BlueprintAssignable, Category = "Food|Cereal")
	FOnCerealDispenserEmptied OnCerealEmptied;

	/*
	Interact : E키
	*/
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual bool CanInteractWhileCarrying_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(AActor* Interactor) const override;
	virtual void Interact_Implementation(AActor* Interactor) override;

	/*
	조식 제공처 : 손님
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
	virtual AActor* GetFinishingStation(AActor* Requester, FGuid RequestId) const override;
	virtual float GetFinishingGameMinutes() const override;
	virtual void FinishServing(
		AActor* Requester,
		FGuid RequestId,
		AFoodPlateActor* Plate,
		bool bArrived) override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	// 디스펜서 본체 (충돌·상호작용 대상)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> DispenserMesh;

	// 통 안에 담긴 시리얼. 비어 있을 때는 숨겨져 있다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> CerealFillMesh;

	// 손님이 시리얼을 받을 때 서 있을 영역 (GuestArrivalArea 태그로 도착 판정)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> ArrivalArea;

	// 시리얼을 받는 손님이 바라볼 방향
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UArrowComponent> ServingDirection;

	// 손님 대기열. 레벨에서 대기 위치(TargetPoint)를 맨 앞부터 지정한다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UServingQueueComponent> ServingQueue;

	// 손님이 시리얼을 받아 들고 갈 접시 BP
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cereal")
	TSubclassOf<AFoodPlateActor> GuestPlateClass;

	// 시리얼을 받은 손님이 들러 우유를 부을 곳. 비어 있거나 우유가 없으면 바로 좌석으로 간다.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Food|Cereal")
	TObjectPtr<AMilkStationActor> MilkStation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food|Cereal")
	FText FillPrompt = NSLOCTEXT("Food", "FillCereal", "시리얼 채우기");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food|Cereal")
	FText ServePrompt = NSLOCTEXT("Food", "ServeCereal", "시리얼 담기");

	// 레벨에 배치할 때 처음부터 채워 둘지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cereal")
	bool bStartFilled = false;

	// 처음부터 채워 두거나 SetFilled(true)로 채울 때 쓰는 음식과 인분
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cereal")
	TObjectPtr<UFoodDefinition> StartCerealFood;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cereal", meta = (ClampMin = "1"))
	int32 StartServings = 6;

private:
	// 박스로 채울 수 있는지 (비어 있고, 박스에 조리 없이 먹을 수 있는 음식이 지정돼 있어야 한다)
	bool CanFillFrom(const UCerealBoxComponent* Box) const;

	// 손에 든 접시에 담을 수 있는지
	bool CanServeTo(const AFoodPlateActor* Plate) const;

	void Fill(UFoodDefinition* Food, int32 Servings, UStaticMesh* BoxFillMesh);
	void ServeTo(AFoodPlateActor* Plate);
	void Empty();

	// 풀에서 시리얼을 꺼내 접시 슬롯에 담고 1인분을 줄인다. 실패하면 음식을 풀에 돌려준다.
	bool PlaceServingOn(AFoodPlateActor* Plate);

	// 박스 메시가 있으면 그 메시로, 없으면 BP 기본 메시·머티리얼로 되돌린다.
	void ApplyFillMesh(UStaticMesh* BoxFillMesh);

	// Interactor가 손에 든 접시 (없으면 nullptr)
	static AFoodPlateActor* FindHeldPlate(const AActor* Interactor);

	static bool IsServableFood(const UFoodDefinition* Food);

	// 우유 스테이션에 들러야 하는지 (연결돼 있고 우유가 남아 있을 때)
	bool ShouldVisitMilkStation() const;

	// BP에 지정된 기본 시리얼 메시와 머티리얼 오버라이드 (BeginPlay에서 저장)
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> DefaultFillMesh;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> DefaultFillMaterials;

	UPROPERTY(Transient)
	TObjectPtr<UFoodDefinition> CurrentFood;

	int32 RemainingServings = 0;

	bool bServing = false;
};
