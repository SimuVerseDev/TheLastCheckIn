#include "Systems/Day/Shop/BellBoardPlacementComponent.h"

#include "Systems/Night/Night/Anomaly/Bell/BellActor.h"
#include "Camera/CameraActor.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"

UBellBoardPlacementComponent::UBellBoardPlacementComponent()
{
	// 배치 중인 ShopPlacementComponent에서 필요할 때 조회합니다.
	PrimaryComponentTick.bCanEverTick = false;
}

void UBellBoardPlacementComponent::BeginPlay()
{
	Super::BeginPlay();

	RefreshBells();
}

void UBellBoardPlacementComponent::RefreshBells()
{
	Bells.Reset();

	AActor* Board = GetOwner();
	if (!IsValid(Board))
	{
		return;
	}

	// BP_RoomBellSet 아래의 Child Actor를 재귀적으로 수집합니다.
	TArray<AActor*> ChildActors;
	Board->GetAllChildActors(ChildActors, true);

	for (AActor* ChildActor : ChildActors)
	{
		ABellActor* Bell = Cast<ABellActor>(ChildActor);

		if (!IsValid(Bell) || Bell->IsActorBeingDestroyed())
		{
			continue;
		}

		Bells.AddUnique(TWeakObjectPtr<ABellActor>(Bell));
	}
}

bool UBellBoardPlacementComponent::HasEmptySlot() const
{
	for (const TWeakObjectPtr<ABellActor>& WeakBell : Bells)
	{
		const ABellActor* Bell = WeakBell.Get();

		if (IsValid(Bell)
			&& !Bell->IsActorBeingDestroyed()
			&& Bell->GetBellState() == EBellState::Removed)
		{
			return true;
		}
	}

	return false;
}

bool UBellBoardPlacementComponent::CanPlaceAt(
	const ABellActor* Bell) const
{
	if (!IsValid(Bell)
		|| Bell->IsActorBeingDestroyed()
		|| Bell->GetBellState() != EBellState::Removed)
	{
		return false;
	}

	// 다른 보드의 종에 잘못 설치하지 않도록 소속도 확인합니다.
	for (const TWeakObjectPtr<ABellActor>& WeakBell : Bells)
	{
		if (WeakBell.Get() == Bell)
		{
			return true;
		}
	}

	return false;
}

ACameraActor*
UBellBoardPlacementComponent::GetPlacementCamera() const
{
	ACameraActor* Camera = PlacementCamera.Get();

	if (!IsValid(Camera)
		|| Camera->IsActorBeingDestroyed()
		|| Camera->GetWorld() != GetWorld())
	{
		return nullptr;
	}

	return Camera;
}

FVector UBellBoardPlacementComponent::GetSlotWorldLocation(
	const ABellActor* Bell) const
{
	if (!IsValid(Bell))
	{
		return FVector::ZeroVector;
	}

	// 현재 ABellActor의 InteractBox는 종 몸체 중심에 있습니다.
	// Removed 상태에서는 충돌만 꺼지고 컴포넌트는 남습니다.
	static const FName InteractBoxName(TEXT("InteractBox"));

	TArray<USceneComponent*> SceneComponents;
	Bell->GetComponents<USceneComponent>(SceneComponents);

	for (USceneComponent* Component : SceneComponents)
	{
		if (IsValid(Component)
			&& Component->GetFName() == InteractBoxName)
		{
			return Component->GetComponentLocation();
		}
	}

	// 해당 컴포넌트를 찾지 못한 경우의 대체 위치입니다.
	return Bell->GetActorLocation();
}

ABellActor*
UBellBoardPlacementComponent::FindEmptyBellUnderCursor(
	APlayerController* PC) const
{
	if (!IsValid(PC)
		|| !PC->IsLocalController()
		|| PC->GetWorld() != GetWorld())
	{
		return nullptr;
	}

	float MouseX = 0.0f;
	float MouseY = 0.0f;

	if (!PC->GetMousePosition(MouseX, MouseY))
	{
		return nullptr;
	}

	int32 ViewportWidth = 0;
	int32 ViewportHeight = 0;
	PC->GetViewportSize(ViewportWidth, ViewportHeight);

	if (ViewportWidth <= 0 || ViewportHeight <= 0)
	{
		return nullptr;
	}

	// 커서가 게임 화면 밖에 있으면 선택하지 않습니다.
	if (MouseX < 0.0f || MouseY < 0.0f
		|| MouseX >= ViewportWidth
		|| MouseY >= ViewportHeight)
	{
		return nullptr;
	}

	const FVector2D MousePosition(MouseX, MouseY);

	const float ScreenScale =
		static_cast<float>(ViewportHeight) / 1080.0f;

	const float SelectionRadius =
		FMath::Max(1.0f, SelectionRadiusAt1080p)
		* ScreenScale;

	double BestDistanceSquared =
		FMath::Square(static_cast<double>(SelectionRadius));

	ABellActor* BestBell = nullptr;

	for (const TWeakObjectPtr<ABellActor>& WeakBell : Bells)
	{
		ABellActor* Bell = WeakBell.Get();

		if (!CanPlaceAt(Bell))
		{
			continue;
		}

		FVector2D ScreenPosition;

		// false: GetMousePosition과 같은 전체 뷰포트 좌표 사용.
		const bool bProjected =
			PC->ProjectWorldLocationToScreen(
				GetSlotWorldLocation(Bell),
				ScreenPosition,
				false);

		if (!bProjected)
		{
			continue;
		}

		// 화면 바깥에 있는 슬롯은 제외합니다.
		if (ScreenPosition.X < 0.0
			|| ScreenPosition.Y < 0.0
			|| ScreenPosition.X >= ViewportWidth
			|| ScreenPosition.Y >= ViewportHeight)
		{
			continue;
		}

		const double DistanceSquared =
			(ScreenPosition - MousePosition).SizeSquared();

		if (DistanceSquared < BestDistanceSquared)
		{
			BestDistanceSquared = DistanceSquared;
			BestBell = Bell;
		}
	}

	return BestBell;
}