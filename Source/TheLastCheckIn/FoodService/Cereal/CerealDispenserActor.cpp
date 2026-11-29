#include "FoodService/Cereal/CerealDispenserActor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "FoodService/Cereal/CerealBoxComponent.h"
#include "FoodService/Data/FoodDefinition.h"
#include "FoodService/Items/FoodItemActor.h"
#include "FoodService/Items/FoodPlateActor.h"
#include "FoodService/Placement/FoodSnapSlotComponent.h"
#include "FoodService/Pool/FoodPoolSubsystem.h"
#include "Housekeeping/Core/Carry/HKCarryComponent.h"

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
	UFoodPoolSubsystem* Pool = GetWorld()->GetSubsystem<UFoodPoolSubsystem>();
	UFoodSnapSlotComponent* Slot = Plate->GetFoodSlot();

	if (!Pool || !IsValid(Slot))
	{
		return;
	}

	TGuardValue<bool> ServeGuard(bServing, true);

	AFoodItemActor* Food = Pool->AcquireFood(
		CurrentFood,
		EFoodCookState::Cooked,
		Slot->GetComponentTransform());

	if (!IsValid(Food))
	{
		return;
	}

	// 접시에 담지 못하면 음식을 바로 풀에 돌려주고 남은 양은 그대로 둔다.
	if (!Slot->TryPlaceFood(Food))
	{
		Pool->ReleaseFood(Food, Food->GetLeaseId());
		return;
	}

	--RemainingServings;
	OnCerealServed.Broadcast(RemainingServings);

	if (RemainingServings <= 0)
	{
		Empty();
		OnCerealEmptied.Broadcast();
	}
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
