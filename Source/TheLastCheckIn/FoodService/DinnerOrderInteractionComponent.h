#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/GameFlow/Enums/HotelPhaseTypes.h"
#include "TimerManager.h"
#include "DinnerOrderInteractionComponent.generated.h"

class ACameraActor;
class APawn;
class APlayerController;
class UCameraComponent;
class UFoodOrderSubsystem;
class UHotelPhaseSubsystem;
class UInputComponent;
class UPhoneSubtitleWidget;

// 석식 주문의 카메라 전환, 입력 잠금, 주문 접수와 복귀를 관리
UCLASS(ClassGroup = (Food), meta = (BlueprintSpawnableComponent))
class THELASTCHECKIN_API UDinnerOrderInteractionComponent
    : public UActorComponent
{
    GENERATED_BODY()

public:
    UDinnerOrderInteractionComponent();

    // 주문 가능한 손님인지, 플레이어가 다른 상호작용 중인지 확인한다.
    bool CanStart(AActor* Interactor) const;

    // BP에 설정한 카메라 구도로 주문 연출을 시작한다.
    bool Start(AActor* Interactor);

    // 연출을 중단하고 카메라와 입력을 복구한다.
    // 이미 접수된 주문은 취소하지 않는다.
    UFUNCTION(BlueprintCallable, Category = "Food|Order")
    void Cancel();

    UFUNCTION(BlueprintPure, Category = "Food|Order")
    bool IsPlaying() const
    {
        return Stage != EOrderCameraStage::Idle;
    }

protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    // 주문 카메라의 Component Tags에 같은 값을 넣는다.
    UPROPERTY(EditAnywhere, Category = "Food|Order|Camera")
    FName CameraTag = TEXT("DinnerOrderCamera");

    // 카메라 전환 시간. 게임 시계가 아닌 월드 시간 기준이다.
    UPROPERTY(EditAnywhere, Category = "Food|Order|Camera",
        meta = (ClampMin = "0.01", Units = "s"))
    float CameraBlendTime = 0.4f;

    // 카메라 전환 후 주문 대사를 표시하는 시간. 월드 시간 기준이다.
    UPROPERTY(EditAnywhere, Category = "Food|Order|Camera",
        meta = (ClampMin = "0.1", Units = "s"))
    float OrderViewDuration = 1.5f;

private:
    enum class EOrderCameraStage : uint8
    {
        Idle,
        MovingToGuest,
        ViewingGuest,
        AcceptingOrder,
        Returning
    };

    UCameraComponent* FindOrderCamera() const;

    // 플레이어와 주문 카메라를 계속 사용할 수 있는지 확인한다.
    bool IsSessionValid() const;

    // 처음 선택한 주문이 아직 접수 대기 상태인지 확인한다.
    bool IsOriginalOrderPending() const;

    // 일회성 타이머가 순서대로 호출하는 연출 단계.
    void BeginOrderView();
    void CompleteOrder();
    void Finish();

    // 연출 중에만 구독하는 이벤트.
    UFUNCTION()
    void HandleOrdersChanged();

    UFUNCTION()
    void HandlePhaseChanged(EHotelPhase OldPhase, EHotelPhase NewPhase);

    UFUNCTION()
    void HandlePawnChanged(APawn* OldPawn, APawn* NewPawn);

    TWeakObjectPtr<APlayerController> PlayerController;
    TWeakObjectPtr<APawn> PlayerPawn;
    TWeakObjectPtr<AActor> PreviousViewTarget;
    TWeakObjectPtr<AActor> ReturnViewTarget;

    TWeakObjectPtr<UFoodOrderSubsystem> Orders;
    TWeakObjectPtr<UHotelPhaseSubsystem> Phase;

    UPROPERTY(Transient)
    TObjectPtr<ACameraActor> ViewCamera;

    UPROPERTY(Transient)
    TObjectPtr<UInputComponent> InputBlocker;
    
    // 이번 주문 연출에서 숨긴 플레이어
    UPROPERTY(Transient)
    TObjectPtr<AActor> HiddenPlayerForOrder;

    // 손님이 풀에서 재사용되어도 다른 주문과 혼동하지 않도록 저장한다.
    FGuid OriginalOrderId;

    // 각 연출 단계에서 재사용하는 일회성 타이머.
    FTimerHandle SequenceTimer;

    EOrderCameraStage Stage = EOrderCameraStage::Idle;
    
    // 주문 종료나 취소 시 화면의 대사를 제거한다.
    void HideOrderSubtitle();

    // 전화와 같은 스타일로 표시하는 주문 대사.
    UPROPERTY(Transient)
    TObjectPtr<UPhoneSubtitleWidget> OrderSubtitleWidget;
};