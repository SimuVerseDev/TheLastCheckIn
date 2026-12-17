#include "Systems/Day/Housekeeping/Objects/Blanket/HKBlanketActor.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKCarryComponent.h"
#include "ProceduralMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"

AHKBlanketActor::AHKBlanketActor()
{
	PrimaryActorTick.bCanEverTick = true;

	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("BlanketMesh"));
	RootComponent = Mesh;
	Mesh->bUseAsyncCooking = true;
	GrabPrompt = NSLOCTEXT("Housekeeping", "BlanketGrapPrompt", "잡기");
}

void AHKBlanketActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	InitParticles();
	BuildConstraints();
	ComputeParticleNormals();
	BuildMesh(true);
}

void AHKBlanketActor::BeginPlay()
{
	Super::BeginPlay();
	InitParticles();
	BuildConstraints();
}

void AHKBlanketActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (DeltaTime <= 0.0f)
	{
		return;
	}

	if (bMakingBed)
	{
		MakeElapsed += DeltaTime;
		const float Alpha = FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(MakeElapsed / MakeDuration, 0.0f, 1.0f));
		for (int32 I = 0; I < Positions.Num(); ++I)
		{
			Positions[I] = FMath::Lerp(MakeStartPositions[I], MakeTargetPositions[I], Alpha);
			PrevPositions[I] = Positions[I];
		}
		if (Alpha >= 1.0f)
		{
			bMakingBed = false;
		}
		ComputeParticleNormals();
		BuildMesh(false);
		return;
	}

	if (GrabbedIndex == INDEX_NONE && !IsPlayerNearby())
	{
		return;
	}

	// 프레임이 느려져도 계산량이 늘지 않도록 상한 적용 (렉 -> 서브스텝 증가 -> 렉 악순환 방지)
	const float SimDelta = FMath::Min(DeltaTime, MaxSimDeltaTime);
	const int32 NumSteps = FMath::Clamp(FMath::CeilToInt(SimDelta / 0.016f), 1, MaxSubSteps);
	const float SubStep = SimDelta / NumSteps;
	for (int32 S = 0; S < NumSteps; ++S)
	{
		Step(SubStep);
	}

	ComputeParticleNormals();
	BuildMesh(false);

	UpdateSleep(DeltaTime, SubStep);
}

void AHKBlanketActor::WakeUp()
{
	SleepTimer = 0.0f;
	AwakeTimer = 0.0f;
	SetActorTickEnabled(true);
}

void AHKBlanketActor::UpdateSleep(float DeltaTime, float SubStep)
{
	if (GrabbedIndex != INDEX_NONE || bMakingBed || SleepDelay <= 0.0f)
	{
		SleepTimer = 0.0f;
		AwakeTimer = 0.0f;
		return;
	}

	AwakeTimer += DeltaTime;

	const float Threshold = SleepSpeed * SubStep;
	const float ThresholdSq = Threshold * Threshold;
	bool bStill = true;
	for (int32 I = 0; I < Positions.Num(); ++I)
	{
		if (FVector::DistSquared(Positions[I], PrevPositions[I]) > ThresholdSq)
		{
			bStill = false;
			break;
		}
	}
	SleepTimer = bStill ? SleepTimer + DeltaTime : 0.0f;

	const bool bTimedOut = MaxAwakeTime > 0.0f && AwakeTimer >= MaxAwakeTime;
	if (SleepTimer >= SleepDelay || bTimedOut)
	{
		// Grab / MakeBed / Scramble 시 WakeUp으로 다시 켜짐
		PrevPositions = Positions;
		SleepTimer = 0.0f;
		AwakeTimer = 0.0f;
		SetActorTickEnabled(false);
	}
}

bool AHKBlanketActor::IsPlayerNearby() const
{
	if (SimulationDistance <= 0.0f)
	{
		return true;
	}
	const UWorld* World = GetWorld();
	if (!World)
	{
		return true;
	}

	const FVector Center = Positions.IsValidIndex(Positions.Num() / 2) ? Positions[Positions.Num() / 2] : GetActorLocation();
	const float MaxDistSq = SimulationDistance * SimulationDistance;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (Pawn && FVector::DistSquared(Pawn->GetActorLocation(), Center) <= MaxDistSq)
		{
			return true;
		}
	}
	return false;
}

float AHKBlanketActor::GetSpreadRatio() const
{
	if (Positions.Num() != (SegmentsX + 1) * (SegmentsY + 1))
	{
		return 0.0f;
	}

	const FVector Scale = GetActorScale3D();
	const float RestX = Size.X * Scale.X;
	const float RestY = Size.Y * Scale.Y;
	const FVector& C00 = Positions[ToIndex(0, 0)];
	const FVector& C10 = Positions[ToIndex(SegmentsX, 0)];
	const FVector& C01 = Positions[ToIndex(0, SegmentsY)];
	const FVector& C11 = Positions[ToIndex(SegmentsX, SegmentsY)];

	const float RatioX = FMath::Min(FVector::Dist(C00, C10), FVector::Dist(C01, C11)) / RestX;
	const float RatioY = FMath::Min(FVector::Dist(C00, C01), FVector::Dist(C10, C11)) / RestY;
	return FMath::Min(RatioX, RatioY);
}

void AHKBlanketActor::InitParticles()
{
	const int32 CountX = SegmentsX + 1;
	const int32 CountY = SegmentsY + 1;
	const int32 Total = CountX * CountY;

	Positions.SetNum(Total);
	PrevPositions.SetNum(Total);
	ParticleNormals.SetNumUninitialized(Total);
	Contacts.Init(0, Total);

	const float DX = Size.X / SegmentsX;
	const float DY = Size.Y / SegmentsY;
	const FVector Origin = FVector(-Size.X * 0.5f, -Size.Y * 0.5f, 0.0f);

	for (int32 Y = 0; Y < CountY; ++Y)
	{
		for (int32 X = 0; X < CountX; ++X)
		{
			const int32 Idx = ToIndex(X, Y);
			const FVector LocalPos = Origin + FVector(X * DX, Y * DY, 0.0f);
			const FVector WorldPos = ActorToWorld().TransformPosition(LocalPos);

			Positions[Idx] = WorldPos;
			PrevPositions[Idx] = WorldPos;
		}
	}
}

void AHKBlanketActor::BuildConstraints()
{
	Constraints.Empty();

	const int32 CountX = SegmentsX + 1;
	const int32 CountY = SegmentsY + 1;

	auto AddConstraint = [this](int32 A, int32 B, float Stiffness)
	{
		FDistanceConstraint C;
		C.A = A;
		C.B = B;
		C.RestLength = FVector::Dist(Positions[A], Positions[B]);
		C.Stiffness = Stiffness;
		Constraints.Add(C);
	};

	for (int32 Y = 0; Y < CountY; ++Y)
	{
		for (int32 X = 0; X < CountX; ++X)
		{
			const int32 Idx = ToIndex(X, Y);

			// Stretch (바로 옆 점)
			if (X + 1 < CountX) AddConstraint(Idx, ToIndex(X + 1, Y), StretchStiffness);
			if (Y + 1 < CountY) AddConstraint(Idx, ToIndex(X, Y + 1), StretchStiffness);

			// Shear (대각선 점)
			if (X + 1 < CountX && Y + 1 < CountY)
			{
				AddConstraint(Idx, ToIndex(X + 1, Y + 1), ShearStiffness);
				AddConstraint(ToIndex(X + 1, Y), ToIndex(X, Y + 1), ShearStiffness);
			}

			// Bend (두 칸 건너 점 - 접힘 방지)
			if (X + 2 < CountX) AddConstraint(Idx, ToIndex(X + 2, Y), BendStiffness);
			if (Y + 2 < CountY) AddConstraint(Idx, ToIndex(X, Y + 2), BendStiffness);
		}
	}
}

void AHKBlanketActor::Step(float Dt)
{
	const int32 Total = Positions.Num();
	const FVector Gravity(0.0f, 0.0f, -980.05f);
	const float MaxStep = MaxParticleSpeed * Dt;
	const float MinStepSq = FMath::Square(RestSpeed * Dt);

	for (int32 I = 0; I < Total; ++I)
	{
		if (I == GrabbedIndex)
		{
			continue; // 잡힌 점은 외부에서 제어
		}

		const FVector Temp = Positions[I];
		FVector Velocity = (Positions[I] - PrevPositions[I]) * (1.0f - Damping);
		if (!Contacts[I])
		{
			Velocity.X *= 1.0f - AirDrag;
			Velocity.Y *= 1.0f - AirDrag;
		}
		Velocity = Velocity.GetClampedToMaxSize(MaxStep);
		if (Velocity.SizeSquared() < MinStepSq)
		{
			Velocity = FVector::ZeroVector;
		}
		Positions[I] += Velocity + Gravity * (Dt * Dt);
		PrevPositions[I] = Temp;
	}

	if (GrabbedIndex != INDEX_NONE && Positions.IsValidIndex(GrabbedIndex))
	{
		PrevPositions[GrabbedIndex] = Positions[GrabbedIndex];
		Positions[GrabbedIndex] += (GrabTarget - Positions[GrabbedIndex]).GetClampedToMaxSize(MaxGrabSpeed * Dt);
	}

	for (int32 Iter = 0; Iter < SolverIterations; ++Iter)
	{
		SolveConstraints();

	}
	SolveTether();
	SolveCollisions();
}

void AHKBlanketActor::SolveConstraints()
{
	for (const FDistanceConstraint& C : Constraints)
	{
		if (C.A == GrabbedIndex && C.B == GrabbedIndex) continue;

		FVector& PosA = Positions[C.A];
		FVector& PosB = Positions[C.B];

		const FVector Delta = PosB - PosA;
		const float Dist = Delta.Size();
		if (Dist < KINDA_SMALL_NUMBER) continue;

		const float Diff = (Dist - C.RestLength) / Dist;
		const float Stiffness = Diff < 0.0f ? C.Stiffness * CompressionStiffness : C.Stiffness;
		const FVector Correction = Delta * (Diff * 0.5f * Stiffness);

		if (C.A != GrabbedIndex) PosA += Correction;
		if (C.B != GrabbedIndex) PosB -= Correction;
	}
}

void AHKBlanketActor::SolveTether()
{
	if (GrabbedIndex == INDEX_NONE || !Positions.IsValidIndex(GrabbedIndex))
	{
		return;
	}

	const int32 CountX = SegmentsX + 1;
	const int32 GrabX = GrabbedIndex % CountX;
	const int32 GrabY = GrabbedIndex / CountX;
	const FVector Scale = GetActorScale3D();
	const float DX = Size.X * Scale.X / SegmentsX;
	const float DY = Size.Y * Scale.Y / SegmentsY;
	const FVector Anchor = Positions[GrabbedIndex];

	for (int32 I = 0; I < Positions.Num(); ++I)
	{
		if (I == GrabbedIndex)
		{
			continue;
		}

		const float RestDist = FVector2D((I % CountX - GrabX) * DX, (I / CountX - GrabY) * DY).Size();
		const float MaxDist = RestDist * TetherSlack;
		const FVector ToParticle = Positions[I] - Anchor;
		const float Dist = ToParticle.Size();
		if (Dist > MaxDist && Dist > KINDA_SMALL_NUMBER)
		{
			Positions[I] = Anchor + ToParticle * (MaxDist / Dist);
		}
	}
}

void AHKBlanketActor::SolveCollisions()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	
	/*
	고정된 물체(ECC_WorldStatic)와 움직이는 물체(ECC_WorldDynamic)를 대상으로 충돌을 감지, 자기자신은 제외
	*/
	FCollisionResponseParams ResponseParams(ECR_Ignore);
	ResponseParams.CollisionResponse.SetResponse(ECC_WorldStatic, ECR_Block);
	ResponseParams.CollisionResponse.SetResponse(ECC_WorldDynamic, ECR_Block);
	
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(HKBlanketCollision), false, this);
	
	const float SurfaceOffset = Thickness * 0.5f + CollisionOffset;

	/*
	각 파티클이 이전 위치에서 현재 위치로 이동한 궤적을 바탕으로 라인 트레이스 발사
	*/
	for (int32 I = 0; I < Positions.Num(); ++I)
	{
		if (I == GrabbedIndex)
		{
			continue;
		}
		FVector& Pos = Positions[I];
		const FVector Start = PrevPositions[I];
		const FVector Move = Pos - Start;
		
		if (Move.IsNearlyZero())
		{
			continue;
		}
		const FVector End = Pos + Move.GetSafeNormal() * SurfaceOffset;

		FHitResult Hit;
		
		bool bContact = World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldDynamic, Params, ResponseParams);
		if (!bContact)
		{
			const FVector ProbeEnd = Pos - FVector::UpVector * (SurfaceOffset + ContactTolerance);
			bContact = World->LineTraceSingleByChannel(Hit, Pos, ProbeEnd, ECC_WorldDynamic, Params, ResponseParams);
		}
		Contacts[I] = bContact ? 1 : 0;
		if (!bContact)
		{
			continue;
		}
		const FVector Normal = Hit.ImpactNormal;
		FVector NewPos = Pos;
		const float Height = FVector::DotProduct(Pos - Hit.ImpactPoint, Normal);
		if (Height < SurfaceOffset)
		{
			NewPos = ResolvePush(Hit.ImpactPoint, Normal, Pos + Normal * (SurfaceOffset - Height), Params, ResponseParams);
		}
		const FVector Slide = FVector::VectorPlaneProject(NewPos - Start, Normal);
		if (Normal.Z >= FloorNormalZ)
		{
			if (Slide.Size() < StaticFrictionDistance)
			{
				NewPos -= Slide;
			}
			else
			{
				NewPos -= Slide * Friction;
			}
		}
		Pos = NewPos;
		PrevPositions[I] = NewPos - FVector::VectorPlaneProject(NewPos - Start, Normal);
	}
}

FVector AHKBlanketActor::ResolvePush(const FVector& SurfacePoint, const FVector& Normal, const FVector& Target,
	const FCollisionQueryParams& Params, const FCollisionResponseParams& ResponseParams) const
{
	FHitResult Block;
	const FVector From = SurfacePoint + Normal * 0.1f;
	if (GetWorld()->LineTraceSingleByChannel(Block, From, Target, ECC_WorldDynamic, Params, ResponseParams))
	{
		return (SurfacePoint + Block.ImpactPoint) * 0.5f;
	}
	return Target;
}

int32 AHKBlanketActor::FindParticleNearRay(const FVector& RayStart, const FVector& RayEnd, float Radius) const
{
	int32 BestIndex = INDEX_NONE;
	float BestDistSq = Radius * Radius;

	for (int32 I = 0; I < Positions.Num(); ++I)
	{
		const FVector& P = Positions[I];
		const float DistSq = FMath::PointDistToSegmentSquared(P, RayStart, RayEnd);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			BestIndex = I;
		}
	}
	return BestIndex;
}

void AHKBlanketActor::Grab(int32 ParticleIndex)
{
	if (!bMakingBed && Positions.IsValidIndex(ParticleIndex))
	{
		GrabbedIndex = ParticleIndex;
		GrabTarget = Positions[ParticleIndex];
		WakeUp();
		OnGrabbed.Broadcast(this); 
	}
}

void AHKBlanketActor::SetGrabTarget(const FVector& WorldLocation)
{
	GrabTarget = WorldLocation;
}

void AHKBlanketActor::Release(const FVector& Velocity)
{
	if (GrabbedIndex != INDEX_NONE && Positions.IsValidIndex(GrabbedIndex))
	{
		// 놓을 때 속도 반영 (최대 속도 제한)
		const FVector ClampedVel = Velocity.GetClampedToMaxSize(MaxReleaseSpeed);
		PrevPositions[GrabbedIndex] = Positions[GrabbedIndex] - (ClampedVel * 0.016f);
	}
	GrabbedIndex = INDEX_NONE;
	WakeUp();
}

/*
IInteractable
*/
bool AHKBlanketActor::CanInteract_Implementation(AActor* Interactor) const
{
	return false;
}

bool AHKBlanketActor::CanUse_Implementation(AActor* Interactor) const
{
	const UHKCarryComponent* Carry = Interactor ? Interactor->FindComponentByClass<UHKCarryComponent>() : nullptr;
	return Carry && !Carry->IsCarrying() && !IsGrabbed() && !bMakingBed;
}

FText AHKBlanketActor::GetUsePrompt_Implementation(AActor* Interactor) const
{
	return GrabPrompt;
}

bool AHKBlanketActor::Use_Implementation(AActor* Interactor)
{
	UHKCarryComponent* Carry = Interactor ? Interactor->FindComponentByClass<UHKCarryComponent>() : nullptr;
	return Carry && !IsGrabbed() && Carry->TryPickup(Mesh);
}

void AHKBlanketActor::ComputeParticleNormals()
{
	const int32 CountX = SegmentsX + 1;
	const int32 CountY = SegmentsY + 1;
	ParticleNormals.Init(FVector::ZeroVector, Positions.Num());

	for (int32 Y = 0; Y < SegmentsY; ++Y)
	{
		for (int32 X = 0; X < SegmentsX; ++X)
		{
			const int32 I00 = ToIndex(X, Y);
			const int32 I10 = ToIndex(X + 1, Y);
			const int32 I01 = ToIndex(X, Y + 1);
			const int32 I11 = ToIndex(X + 1, Y + 1);

			const FVector QuadNormal = (Positions[I11] - Positions[I00]).Cross(Positions[I01] - Positions[I10]);
			ParticleNormals[I00] += QuadNormal;
			ParticleNormals[I10] += QuadNormal;
			ParticleNormals[I01] += QuadNormal;
			ParticleNormals[I11] += QuadNormal;
		}
	}

	const bool bFirst = SmoothedNormals.Num() != ParticleNormals.Num();
	if (bFirst)
	{
		SmoothedNormals.Init(FVector::UpVector, ParticleNormals.Num());
	}

	for (int32 I = 0; I < ParticleNormals.Num(); ++I)
	{
		const FVector Prev = SmoothedNormals[I];
		const FVector N = ParticleNormals[I].GetSafeNormal();

		if (N.IsNearlyZero())
		{
			SmoothedNormals[I] = Prev;
		}
		else if (bFirst || FVector::DotProduct(N, Prev) <= 0.0f)
		{
			SmoothedNormals[I] = N;
		}
		else
		{
			SmoothedNormals[I] = FMath::Lerp(Prev, N, NormalSmoothing).GetSafeNormal(SMALL_NUMBER, N);
		}
		ParticleNormals[I] = SmoothedNormals[I];
	}
}

void AHKBlanketActor::BuildTriangles()
{
	const int32 NumGrid = (SegmentsX + 1) * (SegmentsY + 1);
	MeshTriangles.Reset();

	for (int32 Y = 0; Y < SegmentsY; ++Y)
	{
		for (int32 X = 0; X < SegmentsX; ++X)
		{
			const int32 I00 = ToIndex(X, Y);
			const int32 I10 = ToIndex(X + 1, Y);
			const int32 I01 = ToIndex(X, Y + 1);
			const int32 I11 = ToIndex(X + 1, Y + 1);

			MeshTriangles.Append({ I00, I11, I10, I00, I01, I11 });
			MeshTriangles.Append({ NumGrid + I00, NumGrid + I10, NumGrid + I11, NumGrid + I00, NumGrid + I11, NumGrid + I01 });
		}
	}

	TArray<int32> Border;
	for (int32 X = 0; X < SegmentsX; ++X) Border.Add(ToIndex(X, 0));
	for (int32 Y = 0; Y < SegmentsY; ++Y) Border.Add(ToIndex(SegmentsX, Y));
	for (int32 X = SegmentsX; X > 0; --X) Border.Add(ToIndex(X, SegmentsY));
	for (int32 Y = SegmentsY; Y > 0; --Y) Border.Add(ToIndex(0, Y));

	for (int32 I = 0; I < Border.Num(); ++I)
	{
		const int32 A = Border[I];
		const int32 B = Border[(I + 1) % Border.Num()];
		MeshTriangles.Append({ A, B, NumGrid + A, B, NumGrid + B, NumGrid + A });
	}
}

void AHKBlanketActor::BuildMesh(bool bCreate)
{
	const int32 CountX = SegmentsX + 1;
	const int32 CountY = SegmentsY + 1;
	const int32 NumGrid = CountX * CountY;
	const float HalfThickness = Thickness * 0.5f;
	const FTransform WorldToLocal = ActorToWorld().Inverse();

	MeshVertices.SetNum(NumGrid * 2);
	MeshNormals.SetNum(NumGrid * 2);
	MeshUVs.SetNum(NumGrid * 2);

	for (int32 Y = 0; Y < CountY; ++Y)
	{
		for (int32 X = 0; X < CountX; ++X)
		{
			const int32 Idx = ToIndex(X, Y);
			const FVector Normal = ParticleNormals[Idx];
			const FVector2D UV(static_cast<float>(X) / SegmentsX, static_cast<float>(Y) / SegmentsY);

			MeshVertices[Idx] = WorldToLocal.TransformPosition(Positions[Idx] + Normal * HalfThickness);
			MeshNormals[Idx] = WorldToLocal.TransformVectorNoScale(Normal);
			MeshUVs[Idx] = UV;

			MeshVertices[NumGrid + Idx] = WorldToLocal.TransformPosition(Positions[Idx] - Normal * HalfThickness);
			MeshNormals[NumGrid + Idx] = -MeshNormals[Idx];
			MeshUVs[NumGrid + Idx] = UV;
		}
	}

	if (bCreate || MeshTriangles.Num() == 0)
	{
		BuildTriangles();
	}

	if (bCreate || Mesh->GetNumSections() == 0)
	{
		Mesh->CreateMeshSection(0, MeshVertices, MeshTriangles, MeshNormals, MeshUVs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		if (Material)
		{
			Mesh->SetMaterial(0, Material);
		}
	}
	else
	{
		Mesh->UpdateMeshSection(0, MeshVertices, MeshNormals, MeshUVs, TArray<FColor>(), TArray<FProcMeshTangent>());
	}
}

void AHKBlanketActor::MakeBed(const FTransform& Target, float Duration)
{
	GrabbedIndex = INDEX_NONE;

	const int32 CountX = SegmentsX + 1;
	const int32 CountY = SegmentsY + 1;
	const FVector Scale = GetActorScale3D();
	const float DX = Size.X * Scale.X / SegmentsX;
	const float DY = Size.Y * Scale.Y / SegmentsY;
	const FVector Origin(-Size.X * Scale.X * 0.5f, -Size.Y * Scale.Y * 0.5f, 0.0f);

	MakeStartPositions = Positions;
	MakeTargetPositions.SetNum(Positions.Num());
	for (int32 Y = 0; Y < CountY; ++Y)
	{
		for (int32 X = 0; X < CountX; ++X)
		{
			MakeTargetPositions[ToIndex(X, Y)] = Target.TransformPosition(Origin + FVector(X * DX, Y * DY, 0.0f));
		}
	}

	MakeElapsed = 0.0f;
	MakeDuration = FMath::Max(Duration, KINDA_SMALL_NUMBER);
	bMakingBed = true;
	WakeUp();
}

void AHKBlanketActor::Scramble(FRandomStream& Random, const FVector& Center, float MaxOffset)
{
	GrabbedIndex = INDEX_NONE;
	bMakingBed = false;

	const int32 LayersX = Random.RandRange(1, 3);
	const int32 LayersY = Random.RandRange(1, 2);
	const FVector Scale = GetActorScale3D();
	const float FoldX = Size.X * Scale.X / LayersX;
	const float FoldY = Size.Y * Scale.Y / LayersY;
	const float DX = Size.X * Scale.X / SegmentsX;
	const float DY = Size.Y * Scale.Y / SegmentsY;
	const float LayerGap = Thickness * 0.5f;

	const FQuat Yaw(FVector::UpVector, FMath::DegreesToRadians(Random.FRandRange(0.0f, 360.0f)));
	const FVector2D Offset2D = FVector2D(Random.FRandRange(-1.0f, 1.0f), Random.FRandRange(-1.0f, 1.0f)) * MaxOffset;
	const FVector Base = Center + FVector(Offset2D, 0.0f);

	/*
	아코디언 접기 : 홀수 겹은 좌표를 뒤집어서 접힌 면이 이어지게 함 (점 사이 거리 유지)
	*/
	auto Fold = [](float Coord, float FoldSize, int32 NumLayers, int32& OutLayer)
	{
		OutLayer = FMath::Min(FMath::FloorToInt(Coord / FoldSize), NumLayers - 1);
		const float Local = Coord - OutLayer * FoldSize;
		return (OutLayer % 2 == 1) ? FoldSize - Local : Local;
	};

	for (int32 Y = 0; Y <= SegmentsY; ++Y)
	{
		for (int32 X = 0; X <= SegmentsX; ++X)
		{
			int32 LayerX = 0;
			int32 LayerY = 0;
			const float U = Fold(X * DX, FoldX, LayersX, LayerX);
			const float V = Fold(Y * DY, FoldY, LayersY, LayerY);
			const int32 Layer = LayerY * LayersX + LayerX;

			const FVector Local(U - FoldX * 0.5f, V - FoldY * 0.5f, Layer * LayerGap);
			const int32 Idx = ToIndex(X, Y);
			Positions[Idx] = Base + Yaw.RotateVector(Local);
			PrevPositions[Idx] = Positions[Idx];
		}
	}
	WakeUp();
}