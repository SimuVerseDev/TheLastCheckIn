#pragma once

#include "CoreMinimal.h"
#include "AITypes.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "GuestYieldComponent.generated.h"

class AGuestCharacter;
class UCharacterMovementComponent;

// 손님끼리 이동을 막으면 한 명이 잠시 길을 비우도록 처리한다.
UCLASS(ClassGroup = (Guests))
class THELASTCHECKIN_API UGuestYieldComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGuestYieldComponent();

	// 이동 중에만 정체 검사를 시작한다.
	void StartMonitoring();

	// 타이머와 양보 이동을 정리하고, 필요하면 기존 이동을 재개한다.
	void ResetRecovery(bool bResumeMove);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// 정상적으로 이동 중이며 양보할 수 있는 상태인지 확인한다.
	bool CanYield() const;

	// 진행 방향을 막고 있는 손님을 찾는다.
	AGuestCharacter* FindBlockingGuest() const;

	// 옆이나 뒤에서 안전하게 이동할 수 있는 위치를 찾는다.
	bool FindYieldLocation(
		const AGuestCharacter* OtherGuest,
		FVector& OutLocation) const;

	// 기존 이동을 잠시 멈추고 비켜서기를 시작한다.
	bool TryBeginYield(AGuestCharacter* OtherGuest);

	// 일정 간격으로 이동 진전을 확인한다.
	void CheckProgress();

	// 양보 위치 도착과 상대방 통과 여부를 확인한다.
	void UpdateYield();

	// 이 컴포넌트에서 요청한 양보 이동만 제거한다.
	void RemoveYieldMotion();

	FTimerHandle ProgressTimerHandle;
	FTimerHandle YieldTimerHandle;

	bool bYielding = false;
	bool bPreviousSteeringSuspended = false;

	FAIRequestID PausedMoveId = FAIRequestID::InvalidRequest;
	FAIRequestID ObservedMoveId = FAIRequestID::InvalidRequest;

	TWeakObjectPtr<AGuestCharacter> YieldingTo;
	TWeakObjectPtr<UCharacterMovementComponent> YieldMovement;

	// 엔진에서 0은 유효하지 않은 루트 모션 번호다.
	uint16 YieldMotionId = 0;

	FVector ProgressLocation = FVector::ZeroVector;
	FVector YieldLocation = FVector::ZeroVector;

	double ProgressStartedAt = -1.0;
	double NextAttemptAt = 0.0;
	double YieldMoveDeadline = -1.0;
	double HoldUntil = -1.0;
};