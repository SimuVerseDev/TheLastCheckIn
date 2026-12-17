#include "FoodService/Cereal/CerealBoxComponent.h"

#include "GameFramework/Actor.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKCarryComponent.h"

UCerealBoxComponent::UCerealBoxComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UCerealBoxComponent* UCerealBoxComponent::FindHeldBy(const AActor* Interactor)
{
	const UHKCarryComponent* Carry = IsValid(Interactor)
		? Interactor->FindComponentByClass<UHKCarryComponent>()
		: nullptr;
	const UPrimitiveComponent* Held = Carry ? Carry->GetCarriedComponent() : nullptr;
	const AActor* HeldActor = IsValid(Held) ? Held->GetOwner() : nullptr;
	return HeldActor ? HeldActor->FindComponentByClass<UCerealBoxComponent>() : nullptr;
}
