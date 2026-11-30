#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GuestDataTypes.generated.h"

//손님의 현재 행동 단계
UENUM(BlueprintType)
enum class EGuestState : uint8
{
	MovingToCounter UMETA(DisplayName = "Moving To Counter"),
	WaitingForCheckIn UMETA(DisplayName = "Waiting for Check In"),
	MovingToRoom UMETA(DisplayName = "Moving To Room"),
	Staying UMETA(DisplayName = "Staying"),

	MovingToLobby UMETA(DisplayName = "Moving To Lobby"),
	ReadyToExit UMETA(DisplayName = "Ready to Exit"),

	MovingToExit UMETA(DisplayName = "Moving To Exit"),
	ExitCompleted UMETA(DisplayName = "Exit Completed"),

	WaitingForCheckoutRequest UMETA(DisplayName = "Waiting For Checkout Request"),


	MovingToBuffet UMETA(DisplayName = "Moving To Buffet"),
	WaitingAtBuffet UMETA(DisplayName = "Waiting At Buffet"),
	ReturningFromBuffet UMETA(DisplayName = "Returning From Buffet"),

	// 풀 대기.
	Inactive UMETA(DisplayName = "Inactive"),

	// 뷔페 줄 이동과 대기.
	MovingToBuffetQueue UMETA(DisplayName = "Moving To Buffet Queue"),
	WaitingInBuffetQueue UMETA(DisplayName = "Waiting In Buffet Queue"),

	// 좌석 이동, 착석 준비, 이용, 퇴장.
	MovingToDiningSeat UMETA(DisplayName = "Moving To Dining Seat"),
	ReadyToSit UMETA(DisplayName = "Ready To Sit"),
	Seated UMETA(DisplayName = "Seated"),
	LeavingDiningSeat UMETA(DisplayName = "Leaving Dining Seat"),
	// 기존 BP에 저장된 상태 번호가 바뀌지 않도록 새 상태는 끝에 추가한다.
	SittingDown UMETA(DisplayName = "Sitting Down"),
};

// 손님의 퇴실 방식 선택지 (자동, 플레이어의 요청, 랜덤) :
UENUM(BlueprintType)
enum class EGuestCheckoutPolicy : uint8
{
	Automatic UMETA(DisplayName = "Automatic"),
	RequireRequest UMETA(DisplayName = "Require Request"),
	Random UMETA(DisplayName = "Random")
};

// 행동 설정 테이블
USTRUCT(BlueprintType)
struct THELASTCHECKIN_API FGuestBehaviorRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Checkout")
	EGuestCheckoutPolicy CheckoutPolicy = EGuestCheckoutPolicy::Random;

	// 손님의 잔류 확률
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Checkout",
		meta=(ClampMin ="0.0", ClampMax ="1.0"))
	float StayBehindChance = 0.0f;
};

// 손님 유형 테이블
USTRUCT(BlueprintType)
struct THELASTCHECKIN_API FGuestTypeRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement",
		meta = (ClampMin ="0.0"))
	float WalkSpeed = 200.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Behavior")
	FDataTableRowHandle BehaviorRow;
};
