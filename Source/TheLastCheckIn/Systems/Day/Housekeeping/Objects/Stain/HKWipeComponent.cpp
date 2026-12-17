#include "Systems/Day/Housekeeping/Objects/Stain/HKWipeComponent.h"
#include "Systems/Day/Housekeeping/Objects/Stain/HKStainActor.h"
#include "Systems/Day/Housekeeping/Objects/Stain/HKStainDirtComponent.h"
#include "Systems/Day/Housekeeping/Objects/Stain/HKWipeToolComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

UHKWipeComponent::UHKWipeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;

	/*
	sound
	*/
	static ConstructorHelpers::FObjectFinder<USoundBase> WipeFinder(TEXT("/Game/Systems/Day/HouseKeeping/Sounds/SW_HK_Wipe"));
	if (WipeFinder.Succeeded())
	{
		WipeLoopSound = WipeFinder.Object;
	}
}

void UHKWipeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EndWipe();
	Super::EndPlay(EndPlayReason);
}

void UHKWipeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AHKStainActor* StainActor = Stain.Get();
	const UHKWipeToolComponent* ToolComponent = Tool.Get();
	UPrimitiveComponent* Body = GetToolBody();
	const APlayerController* PC = GetPlayerController();
	if (!StainActor || !ToolComponent || !Body || !PC
		|| ToolComponent->GetUser() != GetOwner() || StainActor->GetStain()->GetAmount() <= 0.0f)
	{
		EndWipe();
		return;
	}

	/*
	시선 기준으로 얼룩 표면 위의 가로·세로 축 - 마우스 위로 밀면 화면 위(바닥이면 앞)로 이동
	*/
	const FVector Normal = StainActor->GetSurfaceNormal();
	FVector Right = FVector::VectorPlaneProject(PC->GetControlRotation().RotateVector(FVector::RightVector), Normal).GetSafeNormal();
	if (Right.IsNearlyZero())
	{
		Right = FVector::VectorPlaneProject(FVector::RightVector, Normal).GetSafeNormal();
	}
	const FVector Up = FVector::CrossProduct(Right, Normal);

	float MouseX = 0.0f;
	float MouseY = 0.0f;
	PC->GetInputMouseDelta(MouseX, MouseY);
	const FVector Center = StainActor->GetWipeCenter() + Normal * ToolComponent->GetSurfaceOffset();
	FVector2D NewOffset = WipeOffset + FVector2D(MouseX, MouseY) * MouseSensitivity;
	const float Radius = StainActor->GetWipeRadius();
	if (NewOffset.Size() > Radius)
	{
		NewOffset = NewOffset.GetSafeNormal() * Radius;
	}

	/*
	얼룩 중심 → 목표 지점 사이에 벽이 있으면 벽 앞(WallMargin)에서 멈춤
	*/
	if (!NewOffset.IsNearlyZero())
	{
		const FVector Dir = (Right * NewOffset.X + Up * NewOffset.Y).GetSafeNormal();
		const FVector TraceEnd = Center + Dir * (NewOffset.Size() + WallMargin);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(HKWipeWallClamp), false);
		Params.AddIgnoredActor(GetOwner());
		Params.AddIgnoredActor(Body->GetOwner());
		Params.AddIgnoredActor(StainActor);
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Center, TraceEnd, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			const float Allowed = FMath::Max(Hit.Distance - WallMargin, 0.0f);
			NewOffset = NewOffset.GetSafeNormal() * FMath::Min(NewOffset.Size(), Allowed);
		}
	}

	const float Moved = FVector2D::Distance(NewOffset, WipeOffset);
	WipeOffset = NewOffset;

	const FVector Location = Center + Right * WipeOffset.X + Up * WipeOffset.Y;
	const FRotator Rotation = FRotationMatrix::MakeFromZX(Normal, Up).Rotator();
	Body->SetWorldLocationAndRotation(Location, Rotation, false, nullptr, ETeleportType::TeleportPhysics);

	StainActor->GetStain()->AddWipe(Moved * ToolComponent->GetWipeMultiplier());

	/*
	sound
	*/
	if (WipeAudio)
	{
		const float Speed = DeltaTime > 0.0f ? Moved / DeltaTime : 0.0f;
		const float Target = FMath::Clamp(Speed / FullVolumeSpeed, 0.0f, 1.0f);
		WipeVolume = FMath::FInterpTo(WipeVolume, Target, DeltaTime, VolumeInterpSpeed);
		WipeAudio->SetVolumeMultiplier(FMath::Max(WipeVolume, 0.001f));
	}
}

bool UHKWipeComponent::BeginWipe(AHKStainActor* InStain, UHKWipeToolComponent* InTool)
{
	APlayerController* PC = GetPlayerController();
	if (IsWiping() || !InStain || !InTool || !PC)
	{
		return false;
	}
	Stain = InStain;
	Tool = InTool;
	UPrimitiveComponent* Body = GetToolBody();
	if (!Body)
	{
		Stain.Reset();
		Tool.Reset();
		return false;
	}
	WipeOffset = FVector2D::ZeroVector;
	Body->SetSimulatePhysics(false);
	PC->SetIgnoreLookInput(true);
	LookLockedPC = PC;
	bWiping = true;
	SetComponentTickEnabled(true);

	if (WipeLoopSound)
	{
		WipeVolume = 0.0f;
		WipeAudio = UGameplayStatics::SpawnSound2D(this, WipeLoopSound, 0.001f);
	}
	return true;
}

void UHKWipeComponent::StopWipeSound()
{
	if (WipeAudio)
	{
		WipeAudio->FadeOut(0.15f, 0.0f);
		WipeAudio = nullptr;
	}
	WipeVolume = 0.0f;
}

void UHKWipeComponent::EndWipe()
{
	if (!IsWiping())
	{
		return;
	}
	if (UPrimitiveComponent* Body = GetToolBody())
	{
		Body->SetSimulatePhysics(true);
	}
	// 시작 시 잠근 PC에서 해제 (도중에 빙의가 풀려도 잠금이 남지 않도록)
	if (APlayerController* PC = LookLockedPC.Get())
	{
		PC->SetIgnoreLookInput(false);
	}
	StopWipeSound();
	bWiping = false;
	LookLockedPC.Reset();
	Stain.Reset();
	Tool.Reset();
	SetComponentTickEnabled(false);
}

UPrimitiveComponent* UHKWipeComponent::GetToolBody() const
{
	const UHKWipeToolComponent* ToolComponent = Tool.Get();
	const AActor* ToolActor = ToolComponent ? ToolComponent->GetOwner() : nullptr;
	return ToolActor ? Cast<UPrimitiveComponent>(ToolActor->GetRootComponent()) : nullptr;
}

APlayerController* UHKWipeComponent::GetPlayerController() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn ? Pawn->GetController<APlayerController>() : nullptr;
}
