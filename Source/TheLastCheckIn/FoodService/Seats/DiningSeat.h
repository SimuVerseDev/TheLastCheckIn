#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FoodService/Data/DiningTypes.h"
#include "DiningSeat.generated.h"

class ATargetPoint;
class UArrowComponent;
class USceneComponent;
class UStaticMeshComponent;

UCLASS()
class THELASTCHECKIN_API ADiningSeat : public AActor
{
    GENERATED_BODY()

public:
    ADiningSeat();

    int32 GetTableNumber() const { return TableNumber; }
    EDiningSeatSide GetSeatSide() const { return SeatSide; }

    // 비어 있는 좌석을 예약한다.
    bool TryReserve(AActor* Guest, const FGuid& ReservationId);

    // 해당 손님이 예약한 좌석인지 확인한다.
    bool IsReservedBy(const AActor* Guest, const FGuid& ReservationId) const;

    // 예약한 손님과 예약 번호가 일치할 때만 해제한다.
    void Release(const AActor* Guest, const FGuid& ReservationId);

    ATargetPoint* GetApproachPoint() const;

    FTransform GetSeatTransform() const;
    
    USceneComponent* GetPlatePoint() const
    {
        return PlatePoint.Get();
    }
    

protected:
    // 같은 테이블에 배치한 좌석에는 같은 번호를 지정한다.
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Dining|Order UI", meta = (ClampMin = "1"))
    int32 TableNumber = 0;

    // 테이블 기준으로 고정된 L/R 구분. 카메라 방향과는 무관하다.
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Dining|Order UI")
    EDiningSeatSide SeatSide = EDiningSeatSide::Unassigned;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dining")
    TObjectPtr<USceneComponent> SceneRoot;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dining")
    TObjectPtr<UStaticMeshComponent> ChairMesh;

    // 착석 기준 위치와 손님이 바라볼 방향. 캡슐 보정은 GuestDiningComponent에서 적용한다.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dining")
    TObjectPtr<UArrowComponent> SeatPoint;

    // 의자에 앉기 전과 일어난 직후에 서 있을 위치.
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Dining")
    TObjectPtr<ATargetPoint> ApproachPoint;
    
    // 이 좌석의 손님이 접시를 놓는 식탁 위치.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dining")
    TObjectPtr<USceneComponent> PlatePoint;

private:
    UPROPERTY(Transient)
    TWeakObjectPtr<AActor> ReservedGuest;

    FGuid ActiveReservationId;
};
