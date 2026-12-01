#include "FoodService/Cereal/MilkStationActor.h"

#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "FoodService/Cereal/CerealBowlActor.h"
#include "FoodService/Cereal/MilkCartonComponent.h"

AMilkStationActor::AMilkStationActor()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	StationMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StationMesh"));
	StationMesh->SetupAttachment(SceneRoot);
	StationMesh->SetCollisionProfileName(TEXT("BlockAll"));
	StationMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	// 디스펜서·뷔페와 같은 방식으로 손님 도착 영역과 바라볼 방향을 둔다.
	ArrivalArea = CreateDefaultSubobject<UBoxComponent>(TEXT("ArrivalArea"));
	ArrivalArea->SetupAttachment(SceneRoot);
	ArrivalArea->SetBoxExtent(FVector(80.0, 80.0, 120.0));
	ArrivalArea->SetRelativeLocation(FVector(150.0, 0.0, 0.0));
	ArrivalArea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ArrivalArea->SetGenerateOverlapEvents(false);
	ArrivalArea->ComponentTags.Add(TEXT("GuestArrivalArea"));

	ServingDirection = CreateDefaultSubobject<UArrowComponent>(TEXT("ServingDirection"));
	ServingDirection->SetupAttachment(SceneRoot);
	ServingDirection->SetHiddenInGame(true);
	ServingDirection->SetCanEverAffectNavigation(false);
}

void AMilkStationActor::BeginPlay()
{
	Super::BeginPlay();

	SetRemainingServings(StartServings);
}

void AMilkStationActor::SetRemainingServings(int32 NewServings)
{
	RemainingServings = FMath::Max(0, NewServings);
	RefreshAppearance();
	OnMilkChanged.Broadcast(RemainingServings);
}

bool AMilkStationActor::TryPourMilk(ACerealBowlActor* Bowl)
{
	if (!HasMilk() || !IsValid(Bowl) || !Bowl->PourMilk())
	{
		return false;
	}

	SetRemainingServings(RemainingServings - 1);
	return true;
}

void AMilkStationActor::RefreshAppearance()
{
	// 우유팩이 놓여 있을 때만 보인다. 충돌은 남겨 둬서 비어 있어도 채우기 판정은 된다.
	StationMesh->SetVisibility(HasMilk(), true);
}

/*
Interact : E키
*/
bool AMilkStationActor::CanInteractWhileCarrying_Implementation(AActor* Interactor) const
{
	return CanInteract_Implementation(Interactor);
}

bool AMilkStationActor::CanInteract_Implementation(AActor* Interactor) const
{
	return !HasMilk() && UMilkCartonComponent::FindHeldBy(Interactor) != nullptr;
}

FText AMilkStationActor::GetInteractPrompt_Implementation(AActor* Interactor) const
{
	return FillPrompt;
}

void AMilkStationActor::Interact_Implementation(AActor* Interactor)
{
	if (!CanInteract_Implementation(Interactor))
	{
		return;
	}

	const UMilkCartonComponent* Carton = UMilkCartonComponent::FindHeldBy(Interactor);
	SetRemainingServings(Carton->GetServingsPerCarton());
}

/*
조식 제공처 : 손님 도착 판정용
*/
bool AMilkStationActor::HasFood() const
{
	return HasMilk();
}

bool AMilkStationActor::TryJoinQueue(AActor* Requester, FGuid RequestId)
{
	return false;
}

AActor* AMilkStationActor::GetQueuePoint(AActor* Requester, FGuid RequestId)
{
	return nullptr;
}

void AMilkStationActor::LeaveQueue(AActor* Requester, FGuid RequestId)
{
}

bool AMilkStationActor::TryReserveServingPoint(AActor* Requester, FGuid RequestId)
{
	return false;
}

void AMilkStationActor::ReleaseServingPoint(AActor* Requester, FGuid RequestId)
{
}

AFoodPlateActor* AMilkStationActor::TryTakeServing(
	AActor* Requester,
	FGuid RequestId,
	const FTransform& PlateTransform)
{
	return nullptr;
}

FRotator AMilkStationActor::GetServingRotation() const
{
	const float Yaw = IsValid(ServingDirection)
		? ServingDirection->GetComponentRotation().Yaw
		: GetActorRotation().Yaw;

	// 좌우 방향만 적용한다.
	return FRotator(0.0f, Yaw, 0.0f);
}
