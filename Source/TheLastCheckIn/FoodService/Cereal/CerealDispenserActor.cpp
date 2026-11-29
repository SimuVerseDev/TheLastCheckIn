#include "FoodService/Cereal/CerealDispenserActor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "FoodService/Cereal/CerealBoxComponent.h"

ACerealDispenserActor::ACerealDispenserActor()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	DispenserMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DispenserMesh"));
	DispenserMesh->SetupAttachment(SceneRoot);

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
	bFilled = bNewFilled;
	if (!bFilled)
	{
		// 비우면 다음 채우기를 위해 기본 시리얼로 되돌린다.
		ApplyFillMesh(nullptr);
	}
	// BP에서 붙인 자식 메시까지 함께 숨기거나 보인다.
	CerealFillMesh->SetVisibility(bFilled, true);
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
Interactable
*/
bool ACerealDispenserActor::CanInteractWhileCarrying_Implementation(AActor* Interactor) const
{
	return CanInteract_Implementation(Interactor);
}

bool ACerealDispenserActor::CanInteract_Implementation(AActor* Interactor) const
{
	return !bFilled && UCerealBoxComponent::FindHeldBy(Interactor) != nullptr;
}

FText ACerealDispenserActor::GetInteractPrompt_Implementation(AActor* Interactor) const
{
	return FillPrompt;
}

void ACerealDispenserActor::Interact_Implementation(AActor* Interactor)
{
	if (!CanInteract_Implementation(Interactor))
	{
		return;
	}

	// 박스에 시리얼 메시가 지정돼 있으면 그 종류로 채운다.
	const UCerealBoxComponent* Box = UCerealBoxComponent::FindHeldBy(Interactor);
	ApplyFillMesh(Box->GetFillMesh());

	SetFilled(true);
	OnCerealFilled.Broadcast();
}
