#include "Night/Anomaly/Knock/KnockDoorActor.h"
#include "Night/Anomaly/Knock/HorseshoeActor.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Rooms/RoomActor.h"
#include "Components/SphereComponent.h"
#include "UObject/ConstructorHelpers.h"

AKnockDoorActor::AKnockDoorActor()
{
	PrimaryActorTick.bCanEverTick = false;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	KnockAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("KnockAudio"));
	DropPoint = CreateDefaultSubobject<USceneComponent>(TEXT("DropPoint"));

	KnockAudio->SetupAttachment(GetRootComponent());
	KnockAudio->bAutoActivate = false;
	DropPoint->SetupAttachment(GetRootComponent());

	DropPreview = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DropPreview"));
	DropPreview->SetupAttachment(DropPoint);
	DropPreview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DropPreview->SetCastShadow(false);
	DropPreview->SetHiddenInGame(true);
	DropPreview->SetRelativeScale3D(FVector(0.15f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> HorseshoeMesh(
		TEXT("/Game/Design/Assets/InteractiveProps/horseshoe/StaticMeshes/horseshoe.horseshoe"));
	if (HorseshoeMesh.Succeeded())
	{
		DropPreview->SetStaticMesh(HorseshoeMesh.Object);
	}

#if WITH_EDITORONLY_DATA
	DropRadiusPreview = CreateDefaultSubobject<USphereComponent>(TEXT("DropRadiusPreview"));
	DropRadiusPreview->SetupAttachment(DropPoint);
	DropRadiusPreview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DropRadiusPreview->SetHiddenInGame(true);
	DropRadiusPreview->bIsEditorOnly = true;
	DropRadiusPreview->ShapeColor = FColor::Green;
#endif
}

void AKnockDoorActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
#if WITH_EDITORONLY_DATA
	if (DropRadiusPreview)
	{
		DropRadiusPreview->SetSphereRadius(DropRadius);
	}
#endif
}

void AKnockDoorActor::SetAwaitingHorseshoe(bool bInAwaiting)
{
	bAwaitingHorseshoe = bInAwaiting;
	DropPreview->SetHiddenInGame(!bInAwaiting);
}

bool AKnockDoorActor::IsOpen() const
{
	const AActor* Door = LinkedDoor.Get();
	if (!Door)
	{
		return false;
	}

	if (const FBoolProperty* Prop = FindFProperty<FBoolProperty>(Door->GetClass(), TEXT("bIsOpen")))
	{
		return Prop->GetPropertyValue_InContainer(Door);
	}
	return false;
}

void AKnockDoorActor::PlayKnock()
{
	if (KnockSound)
	{
		KnockAudio->SetSound(KnockSound);
		KnockAudio->Play();
	}
}

void AKnockDoorActor::StopKnock()
{
	KnockAudio->Stop();
}

bool AKnockDoorActor::TryPlaceHorseshoe(AHorseshoeActor* Horseshoe)
{
	if (!bAwaitingHorseshoe || !IsValid(Horseshoe) || Horseshoe->IsUsed())
	{
		return false;
	}
	const float DistSq = FVector::DistSquared(Horseshoe->GetActorLocation(), DropPoint->GetComponentLocation());
	if (DistSq > FMath::Square(DropRadius))
	{
		return false;
	}

	// fix
	Horseshoe->GetMesh()->SetSimulatePhysics(false);
	Horseshoe->SetActorLocationAndRotation(DropPoint->GetComponentLocation(), DropPoint->GetComponentRotation());
	Horseshoe->MarkUsed();

	SetAwaitingHorseshoe(false);
	StopKnock();
	OnHorseshoePlaced.Broadcast(this);
	return true;
}
