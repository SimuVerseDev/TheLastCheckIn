#include "FoodService/Cereal/CerealDispenserActor.h"

#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "FoodService/Breakfast/ServingQueueComponent.h"
#include "FoodService/Cereal/CerealBowlActor.h"
#include "FoodService/Cereal/CerealBoxComponent.h"
#include "FoodService/Cereal/MilkStationActor.h"
#include "FoodService/Data/FoodDefinition.h"
#include "FoodService/Items/FoodItemActor.h"
#include "FoodService/Items/FoodPlateActor.h"
#include "FoodService/Placement/FoodSnapSlotComponent.h"
#include "FoodService/Pool/FoodPoolSubsystem.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKCarryComponent.h"

ACerealDispenserActor::ACerealDispenserActor()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	DispenserMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DispenserMesh"));
	DispenserMesh->SetupAttachment(SceneRoot);
	DispenserMesh->SetCollisionProfileName(TEXT("BlockAll"));
	DispenserMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	CerealFillMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CerealFillMesh"));
	CerealFillMesh->SetupAttachment(DispenserMesh);
	CerealFillMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CerealFillMesh->SetCanEverAffectNavigation(false);

	// 뷔페와 같은 방식으로 손님 도착 영역과 바라볼 방향을 둔다.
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

	ServingQueue = CreateDefaultSubobject<UServingQueueComponent>(TEXT("ServingQueue"));
}

void ACerealDispenserActor::BeginPlay()
{
	Super::BeginPlay();

	DefaultFillMesh = CerealFillMesh->GetStaticMesh();
	DefaultFillMaterials = CerealFillMesh->OverrideMaterials;

	SetFilled(bStartFilled);
}

void ACerealDispenserActor::SetFilled(bool bNewFilled)
{
	if (bNewFilled && IsServableFood(StartCerealFood))
	{
		Fill(StartCerealFood, StartServings, nullptr);
		return;
	}

	Empty();
}

/*
채우기 / 담기 / 비우기
*/
void ACerealDispenserActor::Fill(UFoodDefinition* Food, int32 Servings, UStaticMesh* BoxFillMesh)
{
	CurrentFood = Food;
	RemainingServings = FMath::Max(1, Servings);

	ApplyFillMesh(BoxFillMesh);

	// BP에서 붙인 자식 메시까지 함께 보인다.
	CerealFillMesh->SetVisibility(true, true);
}

void ACerealDispenserActor::ServeTo(AFoodPlateActor* Plate)
{
	TGuardValue<bool> ServeGuard(bServing, true);

	PlaceServingOn(Plate);
}

bool ACerealDispenserActor::PlaceServingOn(AFoodPlateActor* Plate)
{
	UFoodPoolSubsystem* Pool = GetWorld()->GetSubsystem<UFoodPoolSubsystem>();
	UFoodSnapSlotComponent* Slot = IsValid(Plate) ? Plate->GetFoodSlot() : nullptr;

	if (!Pool || !IsValid(Slot) || !HasFood())
	{
		return false;
	}

	AFoodItemActor* Food = Pool->AcquireFood(
		CurrentFood,
		EFoodCookState::Cooked,
		Slot->GetComponentTransform());

	if (!IsValid(Food))
	{
		return false;
	}

	// 접시에 담지 못하면 음식을 바로 풀에 돌려주고 남은 양은 그대로 둔다.
	if (!Slot->TryPlaceFood(Food))
	{
		Pool->ReleaseFood(Food, Food->GetLeaseId());
		return false;
	}

	--RemainingServings;
	OnCerealServed.Broadcast(RemainingServings);

	if (RemainingServings <= 0)
	{
		Empty();
		OnCerealEmptied.Broadcast();
	}

	return true;
}

void ACerealDispenserActor::Empty()
{
	RemainingServings = 0;
	CurrentFood = nullptr;

	// 다음 채우기를 위해 기본 시리얼로 되돌린다.
	ApplyFillMesh(nullptr);
	CerealFillMesh->SetVisibility(false, true);
}

void ACerealDispenserActor::ApplyFillMesh(UStaticMesh* BoxFillMesh)
{
	// SetStaticMesh는 머티리얼 오버라이드를 남기므로 직접 정리한다.
	CerealFillMesh->EmptyOverrideMaterials();

	if (BoxFillMesh)
	{
		CerealFillMesh->SetStaticMesh(BoxFillMesh);
		return;
	}

	CerealFillMesh->SetStaticMesh(DefaultFillMesh);
	for (int32 Index = 0; Index < DefaultFillMaterials.Num(); ++Index)
	{
		if (DefaultFillMaterials[Index])
		{
			CerealFillMesh->SetMaterial(Index, DefaultFillMaterials[Index]);
		}
	}
}

/*
판정
*/
bool ACerealDispenserActor::IsServableFood(const UFoodDefinition* Food)
{
	// 디스펜서는 조리된 상태로 꺼내므로 조리가 필요 없는 음식만 받는다.
	return IsValid(Food)
		&& !Food->FoodId.IsNone()
		&& !Food->bRequiresCooking
		&& IsValid(Food->CookedMesh.Get());
}

bool ACerealDispenserActor::CanFillFrom(const UCerealBoxComponent* Box) const
{
	return !IsFilled()
		&& IsValid(Box)
		&& IsServableFood(Box->GetCerealFood());
}

bool ACerealDispenserActor::CanServeTo(const AFoodPlateActor* Plate) const
{
	if (bServing || !IsFilled() || !IsServableFood(CurrentFood) || !IsValid(Plate))
	{
		return false;
	}

	const UFoodSnapSlotComponent* Slot = Plate->GetFoodSlot();
	return IsValid(Slot) && Slot->GetFood() == nullptr;
}

AFoodPlateActor* ACerealDispenserActor::FindHeldPlate(const AActor* Interactor)
{
	const UHKCarryComponent* Carry = IsValid(Interactor)
		? Interactor->FindComponentByClass<UHKCarryComponent>()
		: nullptr;
	const UPrimitiveComponent* Held = Carry ? Carry->GetCarriedComponent() : nullptr;
	return IsValid(Held) ? Cast<AFoodPlateActor>(Held->GetOwner()) : nullptr;
}

/*
Interact : E키
*/
bool ACerealDispenserActor::CanInteractWhileCarrying_Implementation(AActor* Interactor) const
{
	return CanInteract_Implementation(Interactor);
}

bool ACerealDispenserActor::CanInteract_Implementation(AActor* Interactor) const
{
	return CanFillFrom(UCerealBoxComponent::FindHeldBy(Interactor))
		|| CanServeTo(FindHeldPlate(Interactor));
}

FText ACerealDispenserActor::GetInteractPrompt_Implementation(AActor* Interactor) const
{
	return CanServeTo(FindHeldPlate(Interactor)) ? ServePrompt : FillPrompt;
}

void ACerealDispenserActor::Interact_Implementation(AActor* Interactor)
{
	if (AFoodPlateActor* Plate = FindHeldPlate(Interactor); CanServeTo(Plate))
	{
		ServeTo(Plate);
		return;
	}

	const UCerealBoxComponent* Box = UCerealBoxComponent::FindHeldBy(Interactor);
	if (CanFillFrom(Box))
	{
		Fill(Box->GetCerealFood(), Box->GetServingsPerBox(), Box->GetFillMesh());
		OnCerealFilled.Broadcast();
	}
}

/*
조식 제공처 : 손님
*/
bool ACerealDispenserActor::HasFood() const
{
	return IsFilled() && IsServableFood(CurrentFood);
}

bool ACerealDispenserActor::TryJoinQueue(AActor* Requester, FGuid RequestId)
{
	return HasFood() && ServingQueue->TryJoinQueue(Requester, RequestId);
}

AActor* ACerealDispenserActor::GetQueuePoint(AActor* Requester, FGuid RequestId)
{
	return ServingQueue->GetQueuePoint(Requester, RequestId);
}

void ACerealDispenserActor::LeaveQueue(AActor* Requester, FGuid RequestId)
{
	ServingQueue->LeaveQueue(Requester, RequestId);
}

bool ACerealDispenserActor::TryReserveServingPoint(AActor* Requester, FGuid RequestId)
{
	return HasFood() && ServingQueue->TryReserveServingPoint(Requester, RequestId);
}

void ACerealDispenserActor::ReleaseServingPoint(AActor* Requester, FGuid RequestId)
{
	ServingQueue->ReleaseServingPoint(Requester, RequestId);
}

AFoodPlateActor* ACerealDispenserActor::TryTakeServing(
	AActor* Requester,
	FGuid RequestId,
	const FTransform& PlateTransform)
{
	if (bServing
		|| !HasFood()
		|| !ServingQueue->OwnsReservation(Requester, RequestId)
		|| Requester->GetWorld() != GetWorld()
		|| !IsValid(Requester->GetRootComponent())
		|| !GuestPlateClass
		|| PlateTransform.ContainsNaN())
	{
		return nullptr;
	}

	TGuardValue<bool> ServeGuard(bServing, true);

	FActorSpawnParameters Params;
	Params.Owner = Requester;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;

	AFoodPlateActor* Plate = GetWorld()->SpawnActor<AFoodPlateActor>(
		GuestPlateClass,
		PlateTransform,
		Params);

	if (!IsValid(Plate))
	{
		return nullptr;
	}

	Plate->SetGuestOwned();

	// 접시 부착이나 시리얼 담기에 실패하면 접시를 지우고 남은 양은 그대로 둔다.
	if (!Plate->AttachToComponent(
			Requester->GetRootComponent(),
			FAttachmentTransformRules::KeepWorldTransform)
		|| !PlaceServingOn(Plate))
	{
		Plate->Destroy();
		return nullptr;
	}

	// 우유를 부으러 가는 손님은 마무리할 때까지 자리를 잡아 둬서 다음 손님이 겹치지 않게 한다.
	if (!ShouldVisitMilkStation())
	{
		ServingQueue->ReleaseServingPoint(Requester, RequestId);
	}

	return Plate;
}

bool ACerealDispenserActor::ShouldVisitMilkStation() const
{
	return IsValid(MilkStation)
		&& !MilkStation->IsActorBeingDestroyed()
		&& MilkStation->GetWorld() == GetWorld()
		&& MilkStation->HasMilk();
}

AActor* ACerealDispenserActor::GetFinishingStation(AActor* Requester, FGuid RequestId) const
{
	// 접시를 받은 뒤에도 자리를 잡고 있는 손님만 우유 스테이션으로 보낸다.
	return ServingQueue->OwnsReservation(Requester, RequestId) && ShouldVisitMilkStation()
		? MilkStation.Get()
		: nullptr;
}

float ACerealDispenserActor::GetFinishingGameMinutes() const
{
	return IsValid(MilkStation) ? MilkStation->GetPourGameMinutes() : 0.0f;
}

void ACerealDispenserActor::FinishServing(
	AActor* Requester,
	FGuid RequestId,
	AFoodPlateActor* Plate,
	bool bArrived)
{
	if (!ServingQueue->OwnsReservation(Requester, RequestId))
	{
		return;
	}

	// 도착하지 못했거나 그 사이 우유가 떨어지면 우유 없이 좌석으로 간다.
	if (bArrived && IsValid(MilkStation))
	{
		MilkStation->TryPourMilk(Cast<ACerealBowlActor>(Plate));
	}

	ServingQueue->ReleaseServingPoint(Requester, RequestId);
}

FRotator ACerealDispenserActor::GetServingRotation() const
{
	const float Yaw = IsValid(ServingDirection)
		? ServingDirection->GetComponentRotation().Yaw
		: GetActorRotation().Yaw;

	// 좌우 방향만 적용한다.
	return FRotator(0.0f, Yaw, 0.0f);
}
