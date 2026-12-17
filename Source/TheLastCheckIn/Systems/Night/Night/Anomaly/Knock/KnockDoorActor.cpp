#include "Systems/Night/Night/Anomaly/Knock/KnockDoorActor.h"
#include "Systems/Night/Night/Anomaly/Knock/HorseshoeActor.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Systems/Day/Rooms/RoomActor.h"
#include "Components/SphereComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Materials/MaterialInterface.h"
#include "Core/Reputation/HotelReputationSubsystem.h"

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
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GhostMaterial(
		TEXT("/Game/Systems/Night/Night/_BP/Knock/M_HorseshoeGhost.M_HorseshoeGhost"));
	if (GhostMaterial.Succeeded())
	{
		DropPreview->SetMaterial(0, GhostMaterial.Object);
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
}

void AKnockDoorActor::SetGhostVisible(bool bVisible)
{
	DropPreview->SetHiddenInGame(!bVisible);
}

bool AKnockDoorActor::IsPlaceableDoor() const
{
	return bCanOpen ? !LinkedDoor.IsNull() : Room != nullptr;
}

bool AKnockDoorActor::CanAcceptHorseshoe(const AHorseshoeActor* Horseshoe) const
{
	if (!IsValid(Horseshoe) || Horseshoe->IsUsed() || PlacedHorseshoe.IsValid() || !IsPlaceableDoor())
	{
		return false;
	}
	const FVector Offset = Horseshoe->GetActorLocation() - DropPoint->GetComponentLocation();
	return Offset.SizeSquared2D() <= FMath::Square(DropRadius) && FMath::Abs(Offset.Z) <= DropHeight;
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
	if (!CanAcceptHorseshoe(Horseshoe))
	{
		return false;
	}

	Horseshoe->GetMesh()->SetSimulatePhysics(false);
	Horseshoe->SetActorLocationAndRotation(DropPoint->GetComponentLocation(), DropPoint->GetComponentRotation());
	Horseshoe->MarkUsed();
	PlacedHorseshoe = Horseshoe;
	SetGhostVisible(false);

	if (!bAwaitingHorseshoe)
	{
		if (UHotelReputationSubsystem* Reputation = GetWorld()->GetSubsystem<UHotelReputationSubsystem>())
		{
			Reputation->AddReputation(EReputationReason::HorseshoeWrongDoor);
		}
		return true;
	}

	SetAwaitingHorseshoe(false);
	StopKnock();
	OnHorseshoePlaced.Broadcast(this);
	return true;
}
