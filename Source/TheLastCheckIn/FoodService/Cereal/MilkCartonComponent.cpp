#include "FoodService/Cereal/MilkCartonComponent.h"

#include "GameFramework/Actor.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKCarryComponent.h"

UMilkCartonComponent::UMilkCartonComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UMilkCartonComponent* UMilkCartonComponent::FindHeldBy(const AActor* Interactor)
{
	const UHKCarryComponent* Carry = IsValid(Interactor)
		? Interactor->FindComponentByClass<UHKCarryComponent>()
		: nullptr;
	const UPrimitiveComponent* Held = Carry ? Carry->GetCarriedComponent() : nullptr;
	const AActor* HeldActor = IsValid(Held) ? Held->GetOwner() : nullptr;
	return HeldActor ? HeldActor->FindComponentByClass<UMilkCartonComponent>() : nullptr;
}
