#include "FoodService/Salad/SaladBowlActor.h"

#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "FoodService/Data/FoodDefinition.h"
#include "FoodService/Items/FoodItemActor.h"
#include "FoodService/Items/ServingDishActor.h"
#include "FoodService/Pool/ServingDishPoolSubsystem.h"
#include "FoodService/Pool/FoodPoolSubsystem.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKCarryComponent.h"

ASaladBowlActor::ASaladBowlActor()
{
	PrimaryActorTick.bCanEverTick = false;

	// 그릇 메시와 재료 메시는 BP에서 구성한다.
	// BP에서 메시를 끌어 넣어 만든 컴포넌트는 "<메시 이름>_StaticMeshComponent" 이름을 갖는다.
	HiddenOnStartComponentNames.Add(TEXT("salad_StaticMeshComponent"));
	CompletedComponentName = TEXT("salad_StaticMeshComponent");
}

void ASaladBowlActor::BeginPlay()
{
	Super::BeginPlay();
	ResetBowl();
}

void ASaladBowlActor::ResetBowl()
{
	AddedFoods.Reset();

	for (const FSaladBowlIngredient& Ingredient : Ingredients)
	{
		SetComponentShown(Ingredient.DisplayComponentName, false);
	}

	for (const FName ComponentName : HiddenOnStartComponentNames)
	{
		SetComponentShown(ComponentName, false);
	}

	SetComponentShown(CompletedComponentName, false);
}

bool ASaladBowlActor::HasAllIngredients() const
{
	if (Ingredients.IsEmpty())
	{
		return false;
	}

	for (const FSaladBowlIngredient& Ingredient : Ingredients)
	{
		if (!IsValid(Ingredient.Food.Get())
            || !AddedFoods.Contains(Ingredient.Food))
		{
			return false;
		}
	}

	return true;
}

AFoodItemActor* ASaladBowlActor::FindHeldFood(const AActor* Interactor)
{
	const UHKCarryComponent* Carry = IsValid(Interactor)
		? Interactor->FindComponentByClass<UHKCarryComponent>()
		: nullptr;
	UPrimitiveComponent* Held = Carry ? Carry->GetCarriedComponent() : nullptr;
	AFoodItemActor* Food = IsValid(Held) ? Cast<AFoodItemActor>(Held->GetOwner()) : nullptr;

	return IsValid(Food) && Held == Food->GetMesh() ? Food : nullptr;
}

const FSaladBowlIngredient* ASaladBowlActor::FindIngredient(const UFoodDefinition* Food) const
{
	if (!IsValid(Food))
	{
		return nullptr;
	}

	return Ingredients.FindByPredicate([Food](const FSaladBowlIngredient& Ingredient)
		{
			return Ingredient.Food == Food;
		});
}

bool ASaladBowlActor::CanAdd(const AFoodItemActor* Food) const
{
	return !bAdding
		&& IsValid(Food)
		&& Food->IsActiveFood()
		&& Food->GetCookState() != EFoodCookState::Cooking
		&& FindIngredient(Food->GetFoodDefinition()) != nullptr
		&& !AddedFoods.Contains(Food->GetFoodDefinition())
		&& GetWorld()
		&& GetWorld()->GetSubsystem<UFoodPoolSubsystem>();
}

bool ASaladBowlActor::CanInteract_Implementation(AActor* Interactor) const
{
    if (HasAllIngredients())
    {
        return CanTakeCompletedSalad(Interactor);
    }

	return CanAdd(FindHeldFood(Interactor));
}

bool ASaladBowlActor::CanInteractWhileCarrying_Implementation(AActor* Interactor) const
{
	return CanInteract_Implementation(Interactor);
}

FText ASaladBowlActor::GetInteractPrompt_Implementation(AActor* Interactor) const
{
    if (HasAllIngredients())
    {
        return NSLOCTEXT(
            "Food",
            "TakeCompletedSalad",
            "완성 샐러드 꺼내기");
    }

	return AddPrompt;
}

void ASaladBowlActor::Interact_Implementation(AActor* Interactor)
{
    if (HasAllIngredients())
    {
        TryTakeCompletedSalad(Interactor);
        return;
    }

	AFoodItemActor* Food = FindHeldFood(Interactor);
	if (!CanAdd(Food))
	{
		return;
	}

	TGuardValue<bool> AddingGuard(bAdding, true);

	UHKCarryComponent* Carry = Interactor->FindComponentByClass<UHKCarryComponent>();
	UFoodPoolSubsystem* Pool = GetWorld()->GetSubsystem<UFoodPoolSubsystem>();
	UFoodDefinition* Definition = Food->GetFoodDefinition();
	const FSaladBowlIngredient* Ingredient = FindIngredient(Definition);
	const FGuid Lease = Food->GetLeaseId();

	// 들고 있는 음식은 풀에 반환할 수 없으므로 손에서 먼저 놓는다.
	if (!Carry || !Ingredient || !Carry->ReleaseForPlacement(Food->GetMesh()))
	{
		return;
	}

	if (!Pool->ReleaseFood(Food, Lease))
	{
		// 반환에 실패하면 다시 손에 든다.
		if (IsValid(Food) && Food->MatchesLease(Lease) && !Food->IsCarried())
		{
			Food->GetMesh()->SetCollisionProfileName(TEXT("PhysicsActor"));
			Food->GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Food->GetMesh()->SetSimulatePhysics(true);
			Carry->TryPickup(Food->GetMesh());
		}
		return;
	}

	AddedFoods.Add(Definition);
	SetComponentShown(Ingredient->DisplayComponentName, true);

	OnIngredientAdded.Broadcast(Definition);

	if (HasAllIngredients())
	{
		// 재료가 모두 모이면 완성 샐러드 메시로 바꾼다.
		if (!CompletedComponentName.IsNone())
		{
			for (const FSaladBowlIngredient& Each : Ingredients)
			{
				SetComponentShown(Each.DisplayComponentName, false);
			}
			SetComponentShown(CompletedComponentName, true);
		}

		OnBowlFilled.Broadcast();
	}
}

bool ASaladBowlActor::CanTakeCompletedSalad(AActor* Interactor) const
{
    if (bAdding
        || !HasAllIngredients()
        || !ServingDishClass
        || !IsValid(CompletedFood.Get())
        || !IsValid(Interactor)
        || Interactor->GetWorld() != GetWorld())
    {
        return false;
    }

    const AServingDishActor* Defaults =
        ServingDishClass->GetDefaultObject<AServingDishActor>();

    if (Defaults->GetAllowedFood() != CompletedFood.Get())
    {
        return false;
    }

    const UHKCarryComponent* Carry =
        Interactor->FindComponentByClass<UHKCarryComponent>();

    return IsValid(Carry) && !Carry->IsCarrying();
}

bool ASaladBowlActor::TryTakeCompletedSalad(AActor* Interactor)
{
    if (!CanTakeCompletedSalad(Interactor))
    {
        return false;
    }

    // 꺼내기 도중 재료 추가나 중복 꺼내기를 막는다.
    TGuardValue<bool> AddingGuard(bAdding, true);

    UServingDishPoolSubsystem* DishPool =
        GetWorld()->GetSubsystem<UServingDishPoolSubsystem>();

    UFoodPoolSubsystem* FoodPool =
        GetWorld()->GetSubsystem<UFoodPoolSubsystem>();

    if (!IsValid(DishPool) || !IsValid(FoodPool))
    {
        return false;
    }

    const FTransform OutputTransform =
        ServingTransform * GetActorTransform();

    AServingDishActor* Dish = DishPool->AcquireDish(
        ServingDishClass,
        OutputTransform);

    if (!IsValid(Dish))
    {
        return false;
    }

    const FGuid DishLease = Dish->GetLeaseId();

    AFoodItemActor* Food = FoodPool->AcquireFood(
        CompletedFood.Get(),
        EFoodCookState::Cooked,
        OutputTransform);

    if (!IsValid(Food))
    {
        DishPool->ReleaseDish(Dish, DishLease);
        return false;
    }

    const FGuid FoodLease = Food->GetLeaseId();

    if (!Dish->TryPlacePreparedFood(Food))
    {
        FoodPool->ReleaseFood(Food, FoodLease);
        DishPool->ReleaseDish(Dish, DishLease);
        return false;
    }

    if (!Dish->Use_Implementation(Interactor))
    {
        // 그릇 반환 시 담긴 음식도 함께 정리한다.
        DishPool->ReleaseDish(Dish, DishLease);
        return false;
    }

    // 완성품을 손에 든 뒤에만 조립용 볼을 비운다.
    ResetBowl();
    return true;
}

void ASaladBowlActor::SetComponentShown(FName ComponentName, bool bShown)
{
	if (ComponentName.IsNone())
	{
		return;
	}

	TInlineComponentArray<UPrimitiveComponent*> Components(this);
	for (UPrimitiveComponent* Component : Components)
	{
		if (IsValid(Component) && Component->GetFName() == ComponentName)
		{
			Component->SetHiddenInGame(!bShown);
			Component->SetVisibility(bShown);
			// 그릇 안 재료는 보여주기용이다. 충돌과 시선 추적은 그릇 메시가 맡는다.
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			return;
		}
	}
}
