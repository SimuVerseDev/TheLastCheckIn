#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BellBoardPlacementComponent.generated.h"

class ABellActor;
class ACameraActor;
class APlayerController;

/**
 * 종 보드에 추가하는 배치 지원 컴포넌트.
 * 기존 Child Actor 종을 설치 슬롯으로 사용합니다.
 */
UCLASS(ClassGroup=(Shop), meta=(BlueprintSpawnableComponent))
class THELASTCHECKIN_API UBellBoardPlacementComponent
	: public UActorComponent
{
	GENERATED_BODY()

public:
	UBellBoardPlacementComponent();

	// 보드 아래의 종 Child Actor 목록을 다시 수집합니다.
	// 구매 배치를 시작할 때도 호출합니다.
	UFUNCTION(BlueprintCallable, Category="Shop|Bell Board")
	void RefreshBells();

	// 설치 가능한 빈자리가 하나라도 있는지 확인합니다.
	UFUNCTION(BlueprintPure, Category="Shop|Bell Board")
	bool HasEmptySlot() const;

	// 이 보드에 속한 종이며, 치워진 빈자리인지 확인합니다.
	bool CanPlaceAt(const ABellActor* Bell) const;

	// 커서 근처의 가장 가까운 빈자리를 반환합니다.
	// 선택 가능한 자리가 없으면 nullptr입니다.
	UFUNCTION(BlueprintCallable, Category="Shop|Bell Board")
	ABellActor* FindEmptyBellUnderCursor(
		APlayerController* PC) const;

	UFUNCTION(BlueprintPure, Category="Shop|Bell Board")
	ACameraActor* GetPlacementCamera() const;

	// 선택 판정에 사용할 종 몸체 중심 위치입니다.
	// 종을 치운 상태에서도 위치는 유지됩니다.
	FVector GetSlotWorldLocation(const ABellActor* Bell) const;

protected:
	virtual void BeginPlay() override;

	// 레벨에 배치된 보드 인스턴스에서 연결합니다.
	UPROPERTY(
		EditInstanceOnly,
		BlueprintReadOnly,
		Category="Shop|Bell Board")
	TObjectPtr<ACameraActor> PlacementCamera;

	// 화면 높이 1080 기준의 선택 반경.
	// 실제 화면 높이에 비례해서 적용합니다.
	UPROPERTY(
		EditAnywhere,
		BlueprintReadOnly,
		Category="Shop|Bell Board",
		meta=(ClampMin="1.0"))
	float SelectionRadiusAt1080p = 55.0f;

private:
	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<ABellActor>> Bells;
};