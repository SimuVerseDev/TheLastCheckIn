#pragma once

#include "CoreMinimal.h"
#include "DiningTypes.generated.h"

class AGuestCharacter;
class UFoodDefinition;

UENUM(BlueprintType)
enum class EGuestMealType : uint8
{
    None,
    Breakfast,
    Dinner
};

UENUM(BlueprintType)
enum class EFoodOrderService : uint8
{
    Restaurant,
    RoomService
};

UENUM(BlueprintType)
enum class EFoodOrderState : uint8
{
    PendingAcceptance, // 주문 접수 대기.
    Accepted,          // 주문 접수 완료.
    Cancelled,         // 주문 취소.
    Served             // 음식 제공 완료.
};

UENUM(BlueprintType)
enum class EFoodServeResult : uint8
{
    None,       // 아직 제공하지 않음.
    Correct,    // 주문한 음식 제공.
    WrongOrder  // 주문과 다른 음식 제공.
};

UENUM(BlueprintType)
enum class EFoodOrderCancelReason : uint8
{
    None,
    VisitEnded,        // 식당 방문 종료.
    PreviewTimeEnded,  // 기존 주문 기록과의 호환을 위해 유지.
    ServiceWaitExpired // 음식 제공 대기 시간 초과.
};

USTRUCT(BlueprintType)
struct THELASTCHECKIN_API FFoodOrderLine
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Food Order")
    TObjectPtr<UFoodDefinition> Food = nullptr;

    // 현재 주문 수량은 항상 1개다.
    UPROPERTY(BlueprintReadOnly, Category = "Food Order")
    int32 Quantity = 1;
};

USTRUCT(BlueprintType)
struct THELASTCHECKIN_API FFoodOrderRecord
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Food Order")
    FGuid OrderId;

    UPROPERTY(BlueprintReadOnly, Category = "Food Order")
    TWeakObjectPtr<AGuestCharacter> Guest;

    // 풀에서 재사용된 손님의 이전 주문과 구분한다.
    UPROPERTY(BlueprintReadOnly, Category = "Food Order")
    FGuid StayId;

    UPROPERTY(BlueprintReadOnly, Category = "Food Order")
    FGuid VisitId;

    UPROPERTY(BlueprintReadOnly, Category = "Food Order")
    EFoodOrderService Service = EFoodOrderService::Restaurant;

    // 기존 주문 UI에서 사용하며, 현재는 음식 하나만 저장한다.
    UPROPERTY(BlueprintReadOnly, Category = "Food Order")
    TArray<FFoodOrderLine> Items;

    UPROPERTY(BlueprintReadOnly, Category = "Food Order")
    EFoodOrderState State = EFoodOrderState::PendingAcceptance;

    UPROPERTY(BlueprintReadOnly, Category = "Food Order")
    EFoodOrderCancelReason CancelReason = EFoodOrderCancelReason::None;

    UPROPERTY(BlueprintReadOnly, Category = "Food Order")
    double CreatedAtSeconds = 0.0;

    // 플레이어가 실제로 제공한 음식.
    UPROPERTY(BlueprintReadOnly, Category = "Food Order")
    TObjectPtr<UFoodDefinition> ServedFood = nullptr;

    UPROPERTY(BlueprintReadOnly, Category = "Food Order")
    EFoodServeResult ServeResult = EFoodServeResult::None;

    UPROPERTY(BlueprintReadOnly, Category = "Food Order")
    double ServedAtSeconds = 0.0;
};
