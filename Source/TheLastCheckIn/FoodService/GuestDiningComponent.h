#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FoodService/Data/DiningTypes.h"
#include "GuestDiningComponent.generated.h"

class ADiningSeat;
class AGuestCharacter;
class ATargetPoint;
class UFoodDefinition;
class AFoodPlateActor;
class AServingDishActor;
class UAnimMontage;
class UAnimInstance;
class USkeletalMeshComponent;
class UHKCarryComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
    FDinnerServed,
    const FFoodOrderRecord&,
    Order);

// 손님 한 명의 식당 이동, 착석, 주문, 객실 복귀를 관리
UCLASS(ClassGroup = (Guests), meta = (BlueprintSpawnableComponent))
class THELASTCHECKIN_API UGuestDiningComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UGuestDiningComponent();

    // 방문 준비와 출발.
    bool TryStartBreakfast(
        const TArray<TObjectPtr<AActor>>& Stations,
        const TArray<TObjectPtr<ADiningSeat>>& Seats,
        double CurrentSeconds);

    // 이 손님이 출발하기 전에 좌석과 메뉴를 확보한다.
    bool PrepareDinner(
        const TArray<TObjectPtr<ADiningSeat>>& Seats,
        const TArray<TObjectPtr<UFoodDefinition>>& Menu,
        double CurrentSeconds);

    bool StartPreparedDinner();

    // 객실에서 대기 중이며 식사나 이상행동에 참여하지 않는지 확인한다.
    bool IsAvailableForDining(double CurrentSeconds) const
    {
        return GetGuestReadyToVisit(CurrentSeconds) != nullptr;
    }

    // 현재 투숙 중 오늘 석식에 이미 출발했는지 확인한다.
    bool HasVisitedDinner(double CurrentSeconds) const;

    // 출발 전이면 예약을 해제하고, 출발 후이면 객실로 복귀한다.
    void CancelDinnerDeparture();

    void AdvanceDining(double CurrentSeconds, bool bBreakfastOpen);

    UFUNCTION(BlueprintPure, Category = "Guests|Dining")
    bool IsBusy() const
    {
        return bVisitActive;
    }

    // 주문 조회와 접수.
    UFUNCTION(BlueprintPure, Category = "Guests|Dining")
    bool CanTakeDinnerOrder() const;

    UFUNCTION(BlueprintCallable, Category = "Guests|Dining")
    bool TakeDinnerOrder();

    UFUNCTION(BlueprintPure, Category = "Guests|Dining")
    bool GetDinnerOrder(FFoodOrderRecord& OutOrder) const;

    // 현재 접수된 주문의 좌석, 메뉴, 남은 게임 시간을 조회한다.
    bool GetDinnerOrderUIData(const FGuid& ExpectedOrderId, FDinnerOrderUIData& OutData) const;

    UFUNCTION(BlueprintPure, Category = "Guests|Dining")
    bool CanServeDinner(AActor* Interactor) const;

    UFUNCTION(BlueprintCallable, Category = "Guests|Dining")
    bool TryServeDinner(AActor* Interactor);

    // 음식 제공이 완료되면 주문과 제공 결과를 전달한다.
    UPROPERTY(BlueprintAssignable, Category = "Guests|Dining")
    FDinnerServed OnDinnerServed;

    // 주문에 기록된 투숙 번호와 현재 석식 방문 번호를 확인한다.
    bool MatchesDinnerVisit(const FGuid& StayId, const FGuid& InVisitId) const
    {
        return bVisitActive
            && MealType == EGuestMealType::Dinner
            && VisitStayId == StayId
            && DiningVisitId == InVisitId;
    }

    // 외부 이동 요청과 풀 반환.
    bool PrepareForMovement();
    void ResetForPool();

    UFUNCTION(BlueprintPure, Category = "Guests|Dining")
    bool ShouldUseSeatedPose() const { return bSeatedPose; }

protected:
    UPROPERTY(EditAnywhere, Category = "Dining|Animation")
    TObjectPtr<UAnimMontage> SitDownMontage;

    UPROPERTY(EditAnywhere, Category = "Dining|Animation")
    TObjectPtr<UAnimMontage> StandUpMontage;

    // 착석 방향 기준 캡슐 위치 보정(X: 앞, Y: 오른쪽, Z: 위). 메시는 반대로 옮겨 앉는 위치를 유지한다.
    UPROPERTY(EditAnywhere, Category = "Dining|Seat", meta = (Units = "cm"))
    FVector SeatCapsuleOffset = FVector::ZeroVector;

    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    
    // 손님 기준으로 접시를 들고 이동할 위치와 회전.
    UPROPERTY(EditAnywhere, Category = "Dining|Breakfast")
    FTransform BreakfastCarryTransform = FTransform(
        FRotator::ZeroRotator,
        FVector(40.0, 0.0, 0.0),
        FVector::OneVector);

    // 뷔페 앞에서 음식을 담는 데 사용하는 게임 시간.
    UPROPERTY(EditAnywhere, Category = "Dining|Preview",
        meta = (ClampMin = "0.1", Units = "min"))
    float BuffetWaitGameMinutes = 5.0f;

    // 조식 착석 후 머무를 게임 시간.
    UPROPERTY(EditAnywhere, Category = "Dining|Seat",
        meta = (ClampMin = "0.1", Units = "min"))
    float SeatStayGameMinutes = 30.0f;

    // 착석 후 주문을 접수받을 때까지 기다리는 게임 시간.
    UPROPERTY(EditAnywhere, Category = "Dining|Dinner",
        meta = (ClampMin = "0.1", Units = "min"))
    float DinnerStayGameMinutes = 30.0f;

    // 주문 접수 후 음식이 나올 때까지 기다리는 게임 시간.
    UPROPERTY(EditAnywhere, Category = "Dining|Dinner",
        meta = (ClampMin = "0.1", Units = "min"))
    float DinnerServeWaitGameMinutes = 60.0f;

    // 음식을 받은 뒤 식사하는 게임 시간.
    UPROPERTY(EditAnywhere, Category = "Dining|Dinner",
        meta = (ClampMin = "0.1", Units = "min"))
    float DinnerEatGameMinutes = 30.0f;

    // 이동이 끝나지 않으면 복귀를 시도할 월드 시간.
    UPROPERTY(EditAnywhere, Category = "Dining|Movement",
        meta = (ClampMin = "1.0", Units = "s"))
    float MovementTimeoutSeconds = 60.0f;
    
    // 주문과 다른 음식을 받았을 때 무작위로 재생할 반응.
    UPROPERTY(EditAnywhere, Category = "Dining|Animation")
    TArray<TObjectPtr<UAnimMontage>> WrongDinnerReactionMontages;
    
    // 주문한 음식을 받았을 때 무작위로 재생할 반응.
    UPROPERTY(EditAnywhere, Category = "Dining|Animation")
    TArray<TObjectPtr<UAnimMontage>> CorrectDinnerReactionMontages;

private:
    // 착석, 투숙, 좌석 예약, 대기 시간을 확인하고 현재 주문을 조회한다.
    bool GetWaitingDinnerOrder(
        FFoodOrderRecord& OutOrder, double& OutCurrentSeconds) const;

    // 플레이어가 들고 있는 서빙용 그릇을 조회한다.
    AServingDishActor* GetHeldDinnerPlate(
        AActor* Interactor, UHKCarryComponent*& OutCarry) const;

    // 주문 접수가 끝났고 그릇을 놓을 수 있는지 확인한다.
    bool CanReceiveDinner(const AServingDishActor* IncomingPlate = nullptr) const;

    // 손님이 사용한 그릇과 음식을 풀에 반환한다.
    void ClearDinnerPlate();

    UPROPERTY(Transient)
    TObjectPtr<AServingDishActor> DinnerPlate;

    // 그릇이 재사용되어도 이전 손님이 반환하지 못하게 한다.
    FGuid DinnerPlateLeaseId;

    bool bDinnerServed = false;
    bool bServingDinner = false;

    // 조식과 석식에 공통으로 적용할 출발 조건과 방문 기록.
    AGuestCharacter* GetGuestReadyToVisit(double CurrentSeconds) const;
    void BeginVisit(EGuestMealType InMealType, const FGuid& StayId, int64 DayIndex);

    // 조식 줄서기.
    void UpdateQueue(double WorldNow);
    
    // 조식 접시 수령, 식탁 배치, 정리.
    bool TryCollectBreakfast();

    // 접시를 받은 뒤 들를 곳(예: 우유 스테이션)이 있으면 이동을 시작한다.
    bool TryBeginBreakfastFinishing(double WorldNow);
    void UpdateBreakfastFinishing(double CurrentSeconds, double WorldNow);
    void FinishBreakfastServing(bool bArrived);

    // 접시를 받은 뒤 들를 곳으로 가는 중이거나 머무는 중.
    bool bFinishingBreakfast = false;
    bool PlaceBreakfastPlateOnTable();
    void ClearBreakfastPlate();

    UPROPERTY(Transient)
    TObjectPtr<AFoodPlateActor> BreakfastPlate;

    // 좌석 예약, 이동, 착석, 퇴장.
    bool TryReserveSeat(const TArray<TObjectPtr<ADiningSeat>>& Seats);

    void BeginMoveToSeat();
    bool TryMoveToSeat(AGuestCharacter* Guest, ATargetPoint* ApproachPoint);
    bool TrySitDown(double CurrentSeconds);
    bool TryLeaveSeat();
    void FinishSitDown();
    bool PlayDiningMontage(UAnimMontage* Montage, bool bStandingUp);
    void HandleDiningBlendOut(UAnimMontage* Montage, bool bInterrupted, uint32 Serial);
    void HandleDiningMontageEnded(UAnimMontage* Montage, bool bInterrupted, uint32 Serial);
    void StopDiningMontage();

    bool CanPlaceGuest(const FVector& CapsuleCenter, const AActor* IgnoredActor) const;

    void RestoreSeatMovement();
    void ReleaseSeatReservation();

    // 석식 주문 생성과 취소.
    bool CreateDinnerOrder(double CurrentSeconds);
    void CancelDinnerOrder(EFoodOrderCancelReason Reason);

    // 객실 복귀와 방문 정리.
    void BeginReturnToRoom();
    void ReleaseBuffetReservation();
    void ClearVisit();

    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly,
        Category = "Dining",
        meta = (AllowPrivateAccess = "true"))
    EGuestMealType MealType = EGuestMealType::None;

    UPROPERTY(Transient)
    // 조식을 받을 곳 (IBreakfastServingSource를 구현한 뷔페·디스펜서 등).
    TWeakObjectPtr<AActor> Buffet;

    UPROPERTY(Transient)
    TWeakObjectPtr<AActor> QueueTarget;

    UPROPERTY(Transient)
    TWeakObjectPtr<ADiningSeat> Seat;

    UPROPERTY(Transient)
    TObjectPtr<UFoodDefinition> PendingDinnerFood;

    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly,
        Category = "Dining|Order",
        meta = (AllowPrivateAccess = "true"))
    FGuid DinnerOrderId;

    // 뷔페 이용 예약 번호.
    FGuid VisitId;

    // 좌석 예약 번호.
    FGuid SeatReservationId;

    // 식당 방문 전체를 구분하는 번호.
    FGuid DiningVisitId;

    FGuid VisitStayId;
    int64 VisitDay = -1;

    // 조식과 석식의 당일 방문 기록은 각각 관리한다.
    FGuid LastBreakfastStayId;
    int64 LastBreakfastDay = -1;

    FGuid LastDinnerStayId;
    int64 LastDinnerDay = -1;

    double WaitUntilSeconds = -1.0;
    double MoveDeadlineWorldSeconds = -1.0;
    double NextReturnAttemptWorldSeconds = -1.0;
    double NextStartAttemptWorldSeconds = 0.0;

    FVector SeatExitFloorLocation = FVector::ZeroVector;
    FVector SavedSeatMeshLocation = FVector::ZeroVector;
    TWeakObjectPtr<USkeletalMeshComponent> OffsetSeatMesh;

    uint8 SavedMovementMode = 0;
    uint8 SavedCustomMovementMode = 0;

    bool bVisitActive = false;
    bool bReturning = false;
    bool bPlacedAtSeat = false;
    bool bSeatedPose = false;
    bool bStandingUp = false;
    bool bStandUpCompleted = false;
    uint32 DiningAnimationSerial = 0;
    TWeakObjectPtr<UAnimInstance> DiningAnimInstance;

    UPROPERTY(Transient)
    TObjectPtr<UAnimMontage> ActiveDiningMontage;

    // 좌석과 메뉴를 확보하고 출발을 기다리는 상태.
    bool bDinnerPrepared = false;
    
    // 서빙 결과에 맞는 반응을 무작위로 재생한다.
    void BeginDinnerReaction(EFoodServeResult Result);

    // 현재 재생 중인 반응을 구분한다.
    EFoodServeResult ActiveDinnerReaction = EFoodServeResult::None;
};
