#include "Systems/Night/Night/Anomaly/Knock/HorseshoeActor.h"
#include "Core/GameFlow/HotelPhaseSubsystem.h"
#include "Systems/Night/Night/Anomaly/Knock/KnockDoorActor.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"

AHorseshoeActor::AHorseshoeActor()
{
	bRestUntilPickedUp = true;
	Mesh->BodyInstance.bUseCCD = true;
}

void AHorseshoeActor::BeginPlay()
{
	Super::BeginPlay();
	
	if (UHotelPhaseSubsystem* Phase = GetWorld()->GetSubsystem<UHotelPhaseSubsystem>())
	{
		Phase->OnDayStarted.AddDynamic(this, &ThisClass::HandleDayStarted);
	}
}

void AHorseshoeActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UHotelPhaseSubsystem* Phase = GetWorld()->GetSubsystem<UHotelPhaseSubsystem>())
	{
		Phase->OnDayStarted.RemoveAll(this);
	}
	if (GhostTimer.IsValid())
	{
		GetWorldTimerManager().ClearTimer(GhostTimer);
		if (EndPlayReason == EEndPlayReason::Destroyed)
		{
			HideDoorGhosts();
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AHorseshoeActor::NotifyPickedUp(AActor* InCarrier)
{
	Super::NotifyPickedUp(InCarrier);

	if (!bUsed)
	{
		GetWorldTimerManager().SetTimer(GhostTimer, this, &ThisClass::UpdateDoorGhosts, 0.05f, true, 0.0f);
	}
}

void AHorseshoeActor::UpdateDoorGhosts()
{
	for (TActorIterator<AKnockDoorActor> It(GetWorld()); It; ++It)
	{
		It->SetGhostVisible(It->CanAcceptHorseshoe(this));
	}
}

void AHorseshoeActor::HideDoorGhosts()
{
	for (TActorIterator<AKnockDoorActor> It(GetWorld()); It; ++It)
	{
		It->SetGhostVisible(false);
	}
}

void AHorseshoeActor::HandleDayStarted(int32 Day)
{
	if (bUsed)
	{
		Destroy();
	}
}

void AHorseshoeActor::NotifyReleased(bool bThrown)
{
	Super::NotifyReleased(bThrown);

	GetWorldTimerManager().ClearTimer(GhostTimer);
	HideDoorGhosts();

	if (bUsed)
	{
		return;
	}
	for (TActorIterator<AKnockDoorActor> It(GetWorld()); It; ++It)
	{
		if (It->TryPlaceHorseshoe(this))
		{
			break;
		}
	}
}