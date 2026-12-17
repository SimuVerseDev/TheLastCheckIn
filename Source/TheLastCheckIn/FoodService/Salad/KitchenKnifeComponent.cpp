#include "FoodService/Salad/KitchenKnifeComponent.h"

#include "GameFramework/Actor.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKCarryComponent.h"

UKitchenKnifeComponent::UKitchenKnifeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UKitchenKnifeComponent* UKitchenKnifeComponent::FindHeldBy(const AActor* Interactor)
{
	const UHKCarryComponent* Carry = IsValid(Interactor)
		? Interactor->FindComponentByClass<UHKCarryComponent>()
		: nullptr;
	const UPrimitiveComponent* Held = Carry ? Carry->GetCarriedComponent() : nullptr;
	const AActor* HeldActor = IsValid(Held) ? Held->GetOwner() : nullptr;
	return HeldActor ? HeldActor->FindComponentByClass<UKitchenKnifeComponent>() : nullptr;
}
