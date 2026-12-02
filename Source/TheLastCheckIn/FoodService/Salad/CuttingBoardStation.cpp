#include "FoodService/Salad/CuttingBoardStation.h"

#include "Components/BoxComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "FoodService/Data/FoodDefinition.h"
#include "FoodService/Items/FoodItemActor.h"
#include "FoodService/Placement/FoodPlacement.h"
#include "FoodService/Placement/FoodSnapSlotComponent.h"
#include "FoodService/Pool/FoodPoolSubsystem.h"
#include "FoodService/Salad/KitchenKnifeComponent.h"
#include "UObject/ConstructorHelpers.h"

ACuttingBoardStation::ACuttingBoardStation()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	BoardMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BoardMesh"));
	BoardMesh->SetupAttachment(SceneRoot);
	BoardMesh->SetCollisionProfileName(TEXT("BlockAll"));
	BoardMesh->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultBoardMesh(
		TEXT("/Game/Design/Assets/Restaurant/bamboo_cutting_board_3d_model/StaticMeshes/bamboo_cutting_board_3d_model.bamboo_cutting_board_3d_model"));
	if (DefaultBoardMesh.Succeeded())
	{
		BoardMesh->SetStaticMesh(DefaultBoardMesh.Object);
	}

	// 공급대와 같은 방식: 시선 추적만 막아 도마 위 음식을 바라봐도 도마가 선택된다.
	InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
	InteractionBounds->SetupAttachment(SceneRoot);
	InteractionBounds->SetRelativeLocation(FVector(0.0, 0.0, 6.0));
	InteractionBounds->SetBoxExtent(FVector(20.0, 12.0, 6.0));
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionBounds->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	InteractionBounds->SetGenerateOverlapEvents(false);
	InteractionBounds->SetCanEverAffectNavigation(false);

	// 손질 대상 여부는 CutRules로 판단하므로 슬롯 규칙은 Any로 둔다.
	CutSlot = CreateDefaultSubobject<UFoodSnapSlotComponent>(TEXT("CutSlot"));
	CutSlot->SetupAttachment(SceneRoot);
	CutSlot->SetRelativeLocation(FVector(0.0, 0.0, 2.0));
	CutSlot->Rule = EFoodSlotRule::Any;
	CutSlot->bAllowPickup = true;

	// 범위만 표시한다. 검사는 TryAutoSnap에서 직접 겹침 질의로 한다.
	SnapArea = CreateDefaultSubobject<UBoxComponent>(TEXT("SnapArea"));
	SnapArea->SetupAttachment(SceneRoot);
	SnapArea->SetRelativeLocation(FVector(0.0, 0.0, 10.0));
	SnapArea->SetBoxExtent(FVector(40.0, 28.0, 15.0));
	SnapArea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SnapArea->SetGenerateOverlapEvents(false);
	SnapArea->SetCanEverAffectNavigation(false);
	SnapArea->ShapeColor = FColor::Green;
}

void ACuttingBoardStation::BeginPlay()
{
	Super::BeginPlay();

	if (bAutoSnap && GetWorld())
	{
		GetWorldTimerManager().SetTimer(
			AutoSnapTimer, this, &ACuttingBoardStation::TryAutoSnap,
			FMath::Max(0.05f, AutoSnapInterval), true);
	}
}

void ACuttingBoardStation::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorld())
	{
		GetWorldTimerManager().ClearTimer(AutoSnapTimer);
	}

	Super::EndPlay(EndPlayReason);
}

void ACuttingBoardStation::TryAutoSnap()
{
	if (!bAutoSnap || bCutting || GetFood() || !IsValid(CutSlot.Get()) || !IsValid(SnapArea.Get()))
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 바닥에 떨어진 음식은 PhysicsActor 프로필(PhysicsBody 오브젝트 타입)로 물리 시뮬레이션 중이다.
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_PhysicsBody);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(CuttingBoardAutoSnap), false, this);

	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(
		Overlaps,
		SnapArea->GetComponentLocation(),
		SnapArea->GetComponentQuat(),
		ObjectParams,
		FCollisionShape::MakeBox(SnapArea->GetScaledBoxExtent()),
		QueryParams);

	for (const FOverlapResult& Overlap : Overlaps)
	{
		AFoodItemActor* Food = Cast<AFoodItemActor>(Overlap.GetActor());
		if (!IsValid(Food)
			|| !Food->IsActiveFood()
			|| Food->IsCarried()
			|| Food->GetCurrentSlot()
			|| Overlap.GetComponent() != Food->GetMesh()
			|| Food->GetMesh()->GetPhysicsLinearVelocity().Size() > AutoSnapMaxSpeed
			|| !FindRule(Food->GetFoodDefinition())
			|| !CutSlot->CanAccept(Food))
		{
			continue;
		}

		if (CutSlot->TryPlaceFood(Food))
		{
			return;
		}
	}
}

AFoodItemActor* ACuttingBoardStation::GetFood() const
{
	return IsValid(CutSlot.Get()) ? CutSlot->GetFood() : nullptr;
}

const FFoodCutRule* ACuttingBoardStation::FindRule(const UFoodDefinition* RawFood) const
{
	if (!IsValid(RawFood))
	{
		return nullptr;
	}

	return CutRules.FindByPredicate([RawFood](const FFoodCutRule& Rule)
		{
			return Rule.RawFood == RawFood && IsValid(Rule.CutFood);
		});
}

bool ACuttingBoardStation::CanPlaceHeldFood(AActor* Interactor) const
{
	if (!IsValid(CutSlot.Get()) || GetFood())
	{
		return false;
	}

	const AFoodItemActor* Held = FoodPlacement::GetHeldFood(Interactor);
	return IsValid(Held)
		&& FindRule(Held->GetFoodDefinition()) != nullptr
		&& CutSlot->CanAccept(Held);
}

bool ACuttingBoardStation::CanCut(AActor* Interactor) const
{
	const AFoodItemActor* Food = GetFood();
	return !bCutting
		&& IsValid(Food)
		&& Food->IsActiveFood()
		&& FindRule(Food->GetFoodDefinition()) != nullptr
		&& UKitchenKnifeComponent::FindHeldBy(Interactor) != nullptr
		&& GetWorld()
		&& GetWorld()->GetSubsystem<UFoodPoolSubsystem>();
}

// E키: 원재료 올리기 / 칼을 들고 있으면 자르기
bool ACuttingBoardStation::CanInteract_Implementation(AActor* Interactor) const
{
	return CanCut(Interactor) || CanPlaceHeldFood(Interactor);
}

bool ACuttingBoardStation::CanInteractWhileCarrying_Implementation(AActor* Interactor) const
{
	// 두 경우 모두 무언가를 든 상태에서 이루어진다.
	return CanInteract_Implementation(Interactor);
}

FText ACuttingBoardStation::GetInteractPrompt_Implementation(AActor* Interactor) const
{
	return CanCut(Interactor) ? CutPrompt : PlacePrompt;
}

void ACuttingBoardStation::Interact_Implementation(AActor* Interactor)
{
	if (CanCut(Interactor))
	{
		CutCurrentFood();
		return;
	}

	if (CanPlaceHeldFood(Interactor))
	{
		FoodPlacement::TryPlaceHeldFood(Interactor, CutSlot.Get());
	}
}

void ACuttingBoardStation::CutCurrentFood()
{
	AFoodItemActor* RawFood = GetFood();
	const FFoodCutRule* Rule = IsValid(RawFood) ? FindRule(RawFood->GetFoodDefinition()) : nullptr;
	UFoodPoolSubsystem* Pool = GetWorld() ? GetWorld()->GetSubsystem<UFoodPoolSubsystem>() : nullptr;

	if (!Rule || !Pool)
	{
		return;
	}

	TGuardValue<bool> CuttingGuard(bCutting, true);

	const FGuid RawLease = RawFood->GetLeaseId();

	// 손질본을 먼저 꺼내 두고, 성공했을 때만 원재료를 반환한다.
	AFoodItemActor* CutFood = Pool->AcquireFood(
		Rule->CutFood, EFoodCookState::Raw, CutSlot->GetComponentTransform());

	if (!IsValid(CutFood))
	{
		return;
	}

	if (!Pool->ReleaseFood(RawFood, RawLease))
	{
		Pool->ReleaseFood(CutFood, CutFood->GetLeaseId());
		return;
	}

	if (!CutSlot->TryPlaceFood(CutFood))
	{
		// 슬롯 배치에 실패하면 도마 위에 떨어뜨려 플레이어가 직접 집을 수 있게 한다.
		CutFood->GetMesh()->SetSimulatePhysics(true);
	}

	// 손질본 생성과 원재료 반환에 성공한 경우에만 소리를 낸다.
	if (IsValid(CutSound.Get()))
	{
		UGameplayStatics::PlaySoundAtLocation(
			this, CutSound.Get(), CutSlot->GetComponentLocation(),
			FRotator::ZeroRotator, 1.0f, 1.0f, 0.0f,
			CutSoundAttenuation.Get());
	}

	OnFoodCut.Broadcast(CutFood);
}

AActor* ACuttingBoardStation::FindUseTarget(AActor* Interactor) const
{
	if (!IsValid(Interactor))
	{
		return nullptr;
	}

	AFoodItemActor* Food = GetFood();
	if (IsValid(Food) && IInteractable::Execute_CanUse(Food, Interactor))
	{
		return Food;
	}

	UWorld* World = GetWorld();
	if (!World || !IsValid(InteractionBounds.Get()))
	{
		return nullptr;
	}

	// 도마 위에 놓인 물건은 InteractionBounds에 가려 시선이 닿지 않으므로 범위 안을 직접 찾는다.
	// 위로 조금 솟은 물건도 잡히도록 높이를 약간 넉넉하게 잡는다.
	const FVector Center = InteractionBounds->GetComponentLocation();
	const FVector Extent = InteractionBounds->GetScaledBoxExtent() + FVector(0.0, 0.0, 4.0);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(CuttingBoardUseTarget), false, this);
	QueryParams.AddIgnoredActor(Interactor);

	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(
		Overlaps,
		Center,
		InteractionBounds->GetComponentQuat(),
		FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects),
		FCollisionShape::MakeBox(Extent),
		QueryParams);

	AActor* Best = nullptr;
	double BestDistSq = TNumericLimits<double>::Max();

	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Candidate = Overlap.GetActor();
		if (!IsValid(Candidate)
			|| Candidate == this
			|| Candidate->IsA<ACuttingBoardStation>()
			|| !Candidate->Implements<UInteractable>()
			|| !IInteractable::Execute_CanUse(Candidate, Interactor))
		{
			continue;
		}

		const double DistSq = FVector::DistSquared(Candidate->GetActorLocation(), Center);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Candidate;
		}
	}

	return Best;
}

bool ACuttingBoardStation::CanUse_Implementation(AActor* Interactor) const
{
	// InteractionBounds가 도마 위 물건을 가리므로 그 물건의 집기 기능을 대신 호출한다.
	return FindUseTarget(Interactor) != nullptr;
}

FText ACuttingBoardStation::GetUsePrompt_Implementation(AActor* Interactor) const
{
	AActor* Target = FindUseTarget(Interactor);
	if (!IsValid(Target) || Target == GetFood())
	{
		return TakePrompt;
	}

	// 칼·그릇 등은 그 물건의 안내 문구를 그대로 보여 준다.
	return IInteractable::Execute_GetUsePrompt(Target, Interactor);
}

bool ACuttingBoardStation::Use_Implementation(AActor* Interactor)
{
	AActor* Target = FindUseTarget(Interactor);
	if (!IsValid(Target))
	{
		return false;
	}

	return IInteractable::Execute_Use(Target, Interactor);
}
