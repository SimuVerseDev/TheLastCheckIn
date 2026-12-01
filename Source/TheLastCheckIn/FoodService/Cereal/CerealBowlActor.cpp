#include "FoodService/Cereal/CerealBowlActor.h"

#include "Components/StaticMeshComponent.h"

ACerealBowlActor::ACerealBowlActor()
{
	PickupPrompt = NSLOCTEXT("Food", "PickupCerealBowl", "시리얼 그릇 들기");

	MilkMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MilkMesh"));
	MilkMesh->SetupAttachment(Mesh);
	MilkMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MilkMesh->SetCanEverAffectNavigation(false);

	// 에디터에서도 우유를 붓기 전에는 보이지 않는다.
	MilkMesh->SetVisibility(false);
}

void ACerealBowlActor::BeginPlay()
{
	Super::BeginPlay();

	bHasMilk = false;
	MilkMesh->SetVisibility(false);
}

bool ACerealBowlActor::PourMilk()
{
	if (bHasMilk || !GetFood())
	{
		return false;
	}

	bHasMilk = true;
	MilkMesh->SetHiddenInGame(false);
	MilkMesh->SetVisibility(true);
	return true;
}
