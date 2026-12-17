#include "Systems/Day/Shop/ShopPlacementComponent.h"
#include "Core/UI/UILayers.h"
#include "Systems/Day/Shop/ShopPurchaseSubsystem.h"
#include "Systems/Day/Shop/ShopPlacedProductComponent.h"
#include "Core/Interaction/InteractionExtension.h"
#include "Core/Interaction/PlayerInteractionComponent.h"
#include "Combat/CrowbarCombatComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SViewport.h"
#include "Core/GameFlow/HotelPhaseSubsystem.h"
#include "InputCoreTypes.h"
#include "Systems/Day/Desktop/DesktopWidget.h"
#include "Systems/Day/Shop/BellBoardPlacementComponent.h"
#include "Systems/Night/Night/Anomaly/Bell/BellActor.h"
#include "Camera/CameraActor.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "GameFramework/PawnMovementComponent.h"
#include "Engine/DataTable.h"
#include "EngineUtils.h"
#include "Systems/Night/Night/Anomaly/Knock/HorseshoeActor.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKCarryComponent.h"
#include "Core/Interaction/Interactable.h"

namespace
{
	bool HasGameFocus(const UShopPlacementComponent* Placement)
	{
		if (!IsValid(Placement) || !Placement->GetWorld()) return false;
		auto* Client = Placement->GetWorld()->GetGameViewport();
		const auto Viewport = Client ? Client->GetGameViewportWidget() : nullptr;
		return Viewport && Viewport->HasAnyUserFocus().IsSet();
	}
	// Intercept only placement controls, before Enhanced Input and the PIE Escape shortcut.
	// Mouse motion and movement keys still reach the normal player input mappings.
	class FShopPlacementInputProcessor final : public IInputProcessor, public TSharedFromThis<FShopPlacementInputProcessor>
	{
	public:
		explicit FShopPlacementInputProcessor(UShopPlacementComponent* InPlacement) : Placement(InPlacement) {}
		
		void RetryFocusAfterPurchase() { bRetryPurchaseFocus = true; }
		
		virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override
		{
			const bool bRetryFocus = bRetryPurchaseFocus;
			bRetryPurchaseFocus = false;

			if (!Placement.IsValid() || !Placement->HasPlacementInteraction())
				return;

			if (HasGameFocus(Placement.Get()))
				return;

			if (bRetryFocus)
			{
				Placement->ApplyPlacementInput();
				return;
			}

			Placement->CancelPlacement();
		}
		virtual bool HandleKeyDownEvent(
	FSlateApplication&,
	const FKeyEvent& Event) override
		{
			if (IsActive() && Placement->IsBellPlacement())
			{
				const auto KeepAlive = AsShared();

				if (Event.GetKey() == EKeys::Escape && !Event.IsRepeat())
				{
					Placement->CancelPlacement();
				}

				// 종 배치 중에는 일반 게임 키 입력을 전달하지 않습니다.
				return true;
			}

			return HandlePress(Event.GetKey(), Event.IsRepeat());
		}

		virtual bool HandleKeyUpEvent(
			FSlateApplication&,
			const FKeyEvent& Event) override
		{
			if (IsActive() && Placement->IsBellPlacement())
			{
				return true;
			}

			return IsActive()
				&& Placement->HasPlacementInteraction()
				&& IsPlacementKey(Event.GetKey());
		}
		
		virtual bool HandleMouseButtonDownEvent(
	FSlateApplication&,
	const FPointerEvent& Event) override
		{
			if (!IsActive()) return false;

			if (Event.GetEffectingButton() != EKeys::LeftMouseButton)
			{
				return Placement->IsBellPlacement();
			}

			const auto KeepAlive = AsShared();

			bEatLeftRelease = Placement->HandlePlacementPress();
			return bEatLeftRelease;
		}
		
		virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication&, const FPointerEvent& Event) override
		{
			return HandleMouseButtonDownEvent(FSlateApplication::Get(), Event);
		}
		virtual bool HandleMouseButtonUpEvent(
	FSlateApplication&,
	const FPointerEvent& Event) override
		{
			if (Event.GetEffectingButton() != EKeys::LeftMouseButton)
			{
				return IsActive() && Placement->IsBellPlacement();
			}

			const auto KeepAlive = AsShared();

			const bool bConsumed = bEatLeftRelease;
			bEatLeftRelease = false;

			if (bConsumed && Placement.IsValid())
			{
				Placement->HandlePlacementRelease();
			}

			return bConsumed;
		}
		
		virtual bool HandleMouseWheelOrGestureEvent(
	FSlateApplication&,
	const FPointerEvent&,
	const FPointerEvent*) override
		{
			return IsActive() && Placement->IsBellPlacement();
		}
	private:
		TWeakObjectPtr<UShopPlacementComponent> Placement;
		bool bEatLeftRelease = false;
		bool bRetryPurchaseFocus = false; 
		static bool IsPlacementKey(FKey Key)
		{
			return Key == EKeys::Escape || Key == EKeys::LeftMouseButton || Key == EKeys::Q || Key == EKeys::E;
		}
		bool IsActive() const
		{
			// Do not intercept editor shortcuts or another UI after it takes focus.
			return HasGameFocus(Placement.Get());
		}
		bool HandlePress(FKey Key, bool bRepeat)
		{
			if (!IsPlacementKey(Key) || !IsActive() || !Placement->HasPlacementInteraction()) return false;
			// Gameplay callbacks may end play and unregister this processor during dispatch.
			const auto KeepAlive = AsShared();
			if (!bRepeat)
			{
				if (Key == EKeys::Escape) Placement->CancelPlacement();
				else if (Key == EKeys::LeftMouseButton) Placement->HandlePlacementPress();
				else Placement->RotatePreview(Key == EKeys::Q ? -15 : 15);
			}
			return true;
		}
	};
}

TSharedRef<SWidget> UShopPlacementWidget::RebuildWidget()
{
	SetIsFocusable(false);
	SetVisibility(ESlateVisibility::Collapsed);
	if (!WidgetTree) WidgetTree = NewObject<UWidgetTree>(this);
	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	auto* Panel = WidgetTree->ConstructWidget<UBorder>();
	Panel->SetBrushColor(FLinearColor(0, 0, 0, 0.85f));
	Panel->SetVisibility(ESlateVisibility::HitTestInvisible);
	auto* PanelSlot = Root->AddChildToCanvas(Panel);
	PanelSlot->SetAnchors(FAnchors(0.5f, 1.0f));
	PanelSlot->SetAlignment(FVector2D(0.5f, 1.0f));
	PanelSlot->SetPosition(FVector2D(0, -35));
	PanelSlot->SetSize(FVector2D(850, 100));
	Status = WidgetTree->ConstructWidget<UTextBlock>();
	Status->SetJustification(ETextJustify::Center);
	Status->SetAutoWrapText(true);
	Panel->AddChild(Status);
	return Super::RebuildWidget();
}

void UShopPlacementWidget::SetStatus(const FText& Text)
{
	if (Status) Status->SetText(Text);
	// 안내가 없으면 배경까지 숨기되, 배치 상태를 관리하는 위젯은 유지합니다.
	SetVisibility(Text.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void UShopPlacementWidget::NativeDestruct()
{
	if (Placement) Placement->CancelPlacement();
	Super::NativeDestruct();
}

UShopPlacementComponent::UShopPlacementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UShopPlacementComponent::BeginPlay()
{
	Super::BeginPlay();
	Purchase = GetWorld()->GetSubsystem<UShopPurchaseSubsystem>();
	EnsurePlacementInput();
	if (auto* Phase = GetWorld()->GetSubsystem<UHotelPhaseSubsystem>())
		Phase->OnPhaseChanged.AddDynamic(this, &UShopPlacementComponent::HandlePhaseChanged);
}

void UShopPlacementComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	CancelPlacement();
	if (PlacementInput && FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(PlacementInput);
	PlacementInput.Reset();
	if (auto* Phase = GetWorld()->GetSubsystem<UHotelPhaseSubsystem>())
		Phase->OnPhaseChanged.RemoveDynamic(this, &UShopPlacementComponent::HandlePhaseChanged);
	Super::EndPlay(Reason);
}

void UShopPlacementComponent::HandlePhaseChanged(EHotelPhase OldPhase, EHotelPhase NewPhase)
{
	if (NewPhase == EHotelPhase::Settlement) CancelPlacement();
}

bool UShopPlacementComponent::PurchaseAndPlace(
	UDataTable* Table,
	FName ProductId,
	UUserWidget* ShopToClose,
	FText& Error)
{
	Error = FText::GetEmpty();

	auto* PC = Cast<APlayerController>(GetOwner());
	auto* Phase = GetWorld()->GetSubsystem<UHotelPhaseSubsystem>();

	if (!PC
		|| !PC->IsLocalPlayerController()
		|| !PC->GetPawn()
		|| HasPlacementInteraction()
		|| (Phase && Phase->GetCurrentPhase() == EHotelPhase::Settlement))
	{
		Error = NSLOCTEXT(
			"Shop", "CannotPlace",
			"지금은 상품을 배치할 수 없습니다.");
		return false;
	}

	const FShopProductRow* Row =
		Table && Table->GetRowStruct() == FShopProductRow::StaticStruct()
		? Table->FindRow<FShopProductRow>(
			ProductId, TEXT("Placement"), false)
		: nullptr;

	if (!Row)
	{
		Error = NSLOCTEXT(
			"Shop", "MissingProductRow",
			"상품 데이터를 찾을 수 없습니다.");
		return false;
	}

	const bool bWantsBell =
		Row->PlacementMode == EShopPlacementMode::BellBoard;

	const UClass* RowClass = bWantsBell || Row->ActorClass.IsNull() ? nullptr : Row->ActorClass.LoadSynchronous();
	const bool bToHand = RowClass && RowClass->IsChildOf<AHorseshoeActor>();
	if (bToHand)
	{
		const UHKCarryComponent* Carry = PC->GetPawn()->FindComponentByClass<UHKCarryComponent>();
		if (!Carry || Carry->IsCarrying())
		{
			Error = NSLOCTEXT(
				"Shop", "HandsFull",
				"손에 든 물건을 먼저 내려놓으세요.");
			return false;
		}
	}

	UBellBoardPlacementComponent* Board = nullptr;

	// 차감 전에 사용할 보드, 카메라, 빈자리를 검사합니다.
	if (bWantsBell)
	{
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (It->IsActorBeingDestroyed())
			{
				continue;
			}

			auto* Candidate =
				It->FindComponentByClass<UBellBoardPlacementComponent>();

			if (!IsValid(Candidate))
			{
				continue;
			}

			Candidate->RefreshBells();

			if (!Candidate->GetPlacementCamera()
				|| !Candidate->HasEmptySlot())
			{
				continue;
			}

			// 현재 구성은 사용할 종 보드 하나를 전제로 합니다.
			if (Board)
			{
				Error = NSLOCTEXT(
					"Shop", "MultipleBellBoards",
					"사용 가능한 종 보드가 여러 개입니다. 보드 설정을 확인하세요.");
				return false;
			}

			Board = Candidate;
		}

		if (!Board)
		{
			Error = NSLOCTEXT(
				"Shop", "NoAvailableBellBoard",
				"설치할 빈자리 또는 연결된 종 보드 카메라가 없습니다.");
			return false;
		}
	}

	Purchase = GetWorld()->GetSubsystem<UShopPurchaseSubsystem>();

	if (!Purchase || !Purchase->BeginPurchase(Table, ProductId, Error))
	{
		return false;
	}

	if (bToHand)
	{
		return PurchaseToHand(PC, ShopToClose, Error);
	}

	bOwnsPurchase = true;
	bBellPlacement = bWantsBell;
	ActiveBellBoard = Board;
	PlacementPawn = PC->GetPawn();

	const FShopProductRow Product = Purchase->GetPendingProduct();

	UStaticMesh* PreviewMesh =
		bBellPlacement ? nullptr : Product.PreviewMesh.Get();

	if (!CreatePreview(PreviewMesh, Purchase->GetPendingSpawnScale())
		|| !OpenControls())
	{
		CancelPlacement();

		Error = NSLOCTEXT(
			"Shop", "PreviewFailed",
			"배치 화면을 열 수 없어 구매 금액을 환불했습니다.");
		return false;
	}

	if (bBellPlacement)
	{
		Preview->SetActorHiddenInGame(true);

		BellPreviewClapper = NewObject<UStaticMeshComponent>(
			Preview.Get());

		Preview->AddInstanceComponent(BellPreviewClapper.Get());

		BellPreviewClapper->SetupAttachment(
			Preview->GetRootComponent());

		BellPreviewClapper->SetMobility(EComponentMobility::Movable);
		BellPreviewClapper->SetCollisionEnabled(
			ECollisionEnabled::NoCollision);
		BellPreviewClapper->SetCanEverAffectNavigation(false);

		// 몸체와 추의 월드 Transform을 각각 그대로 적용합니다.
		BellPreviewClapper->SetAbsolute(true, true, true);
		BellPreviewClapper->RegisterComponent();
	}

	// 데스크탑이 가진 입력 잠금을 먼저 해제합니다.
	if (auto* Desktop = Cast<UDesktopWidget>(ShopToClose))
	{
		Desktop->CloseDesktop();
	}
	else if (ShopToClose)
	{
		ShopToClose->RemoveFromParent();
	}

	bPreviousCursor = PC->bShowMouseCursor;
	bChangedCursor = true;

	if (bBellPlacement)
	{
		ACameraActor* Camera =
			IsValid(Board) ? Board->GetPlacementCamera() : nullptr;

		if (!Camera)
		{
			CancelPlacement();

			Error = NSLOCTEXT(
				"Shop", "BellCameraLost",
				"종 보드 카메라를 사용할 수 없어 구매를 취소했습니다.");
			return false;
		}

		PreviousViewTarget = PC->GetViewTarget();
		ActiveBellCamera = Camera;
		bBellViewActive = true;

		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);

		if (UPawnMovementComponent* Movement =
			PC->GetPawn()->GetMovementComponent())
		{
			Movement->StopMovementImmediately();
		}

		BellBlendRemaining = 0.35f;

		PC->SetViewTargetWithBlend(
			Camera,
			BellBlendRemaining,
			VTBlend_Cubic,
			0.0f,
			true);
	}

	ApplyPlacementInput();
	EnsurePlacementInput();

	if (PlacementInput)
	{
		auto* Processor =
			static_cast<FShopPlacementInputProcessor*>(
				PlacementInput.Get());

		Processor->RetryFocusAfterPurchase();
	}

	Yaw = PC->GetControlRotation().Yaw;
	UpdatePreview();

	return true;
}

void UShopPlacementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	
	if (bBellPlacement)
	{
		auto* Board = ActiveBellBoard.Get();
		auto* Camera = ActiveBellCamera.Get();

		if (!IsValid(Board)
			|| !IsValid(Board->GetOwner())
			|| Board->GetOwner()->IsActorBeingDestroyed()
			|| !IsValid(Camera)
			|| Camera->IsActorBeingDestroyed()
			|| Board->GetPlacementCamera() != Camera)
		{
			CancelPlacement();
			return;
		}

		BellBlendRemaining =
			FMath::Max(0.0f, BellBlendRemaining - DeltaTime);
	}
	
	if (bHoldingProduct)
	{
		UpdateRelocationHold(DeltaTime);
		return;
	}
	if (!IsPlacing()) return;
	auto* PC = Cast<APlayerController>(GetOwner());
	const bool bTransactionValid = RelocatingProduct ? IsValid(RelocatingProduct) && RelocatingProduct->IsRelocating()
		: bAwaitingFailureDismissal || (Purchase && Purchase->HasPendingPurchase());
	if (!IsValid(Preview) || !bTransactionValid || !PlacementPawn.IsValid() ||
		!PC || PC->GetPawn() != PlacementPawn.Get() || !Controls || !Controls->IsInViewport())
	{
		CancelPlacement();
		return;
	}
	if (!bAwaitingFailureDismissal) UpdatePreview();
}

void UShopPlacementComponent::EnsurePlacementInput()
{
	auto* PC = Cast<APlayerController>(GetOwner());
	if (!PlacementInput && PC && PC->IsLocalPlayerController() && FSlateApplication::IsInitialized())
	{
		PlacementInput = MakeShared<FShopPlacementInputProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(PlacementInput, 0);
	}
}

bool UShopPlacementComponent::CreatePreview(UStaticMesh* Mesh, const FVector& Scale)
{
	// 종은 슬롯을 선택한 뒤 기존 종의 정상 메시를 적용합니다.
	if (!Mesh && !bBellPlacement) return false;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.OverrideLevel = GetWorld()->PersistentLevel;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Preview = GetWorld()->SpawnActor<AStaticMeshActor>(Params);
	if (!Preview) return false;
	auto* Component = Preview->GetStaticMeshComponent();
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetStaticMesh(Mesh);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCanEverAffectNavigation(false);
	Preview->SetActorScale3D(Scale);
	Preview->SetActorEnableCollision(false);
	Preview->SetActorTickEnabled(false);
	return true;
}

bool UShopPlacementComponent::OpenControls()
{
	if (!Controls) Controls = CreateWidget<UShopPlacementWidget>(Cast<APlayerController>(GetOwner()));
	if (!Controls) return false;
	Controls->Placement = this;
	if (!Controls->IsInViewport()) Controls->AddToViewport(UILayer::ShopPlacement);
	return true;
}

UShopPlacedProductComponent* UShopPlacementComponent::FindRelocationTarget() const
{
	auto* PC = Cast<APlayerController>(GetOwner());
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn || PC->IsMoveInputIgnored() || PC->IsLookInputIgnored()) return nullptr;
	if (auto* Phase = GetWorld()->GetSubsystem<UHotelPhaseSubsystem>())
		if (Phase->GetCurrentPhase() == EHotelPhase::Settlement) return nullptr;
	if (auto* Combat = Pawn->FindComponentByClass<UCrowbarCombatComponent>()) if (Combat->IsEquipped()) return nullptr;
	if (auto* Interaction = Pawn->FindComponentByClass<UPlayerInteractionComponent>()) if (Interaction->HasActiveInteraction()) return nullptr;
	for (UActorComponent* Component : Pawn->GetComponents())
		if (const auto* Extension = Cast<IInteractionExtension>(Component)) if (Extension->BlocksFocus()) return nullptr;
	FVector Start;
	FRotator View;
	PC->GetPlayerViewPoint(Start, View);
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ShopRelocationTarget), false, Pawn);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + View.Vector() * 350, ECC_Visibility, Query)) return nullptr;
	AActor* Actor = Hit.GetActor();
	auto* Product = Actor ? Actor->FindComponentByClass<UShopPlacedProductComponent>() : nullptr;
	return Product && Product->CanRelocate() ? Product : nullptr;
}

bool UShopPlacementComponent::HandlePlacementPress()
{
	// 구매 직후 최초 배치는 기존처럼 클릭으로 확정합니다.
	if (IsPlacing())
	{
		if (!RelocatingProduct)
		{
			ConfirmPlacement();
		}
		return true;
	}

	if (bHoldingProduct)
	{
		return true;
	}

	UShopPlacedProductComponent* Target = FindRelocationTarget();
	if (!Target)
	{
		// 상점 물건이 아니면 기존 상호작용이 입력을 처리합니다.
		return false;
	}

	HoldCandidate = Target;
	PlacementPawn = CastChecked<APlayerController>(GetOwner())->GetPawn();

	// 길게 누르는 대기 없이 즉시 재배치를 시작합니다.
	BeginRelocation();

	// 대상 물건의 클릭은 여기서 처리했으므로 소비합니다.
	return true;
}

void UShopPlacementComponent::UpdateRelocationHold(float DeltaTime)
{
	auto* PC = Cast<APlayerController>(GetOwner());
	if (!PC || !PlacementPawn.IsValid() || PC->GetPawn() != PlacementPawn.Get() || !HoldCandidate.IsValid() ||
		FindRelocationTarget() != HoldCandidate.Get() || !Controls || !Controls->IsInViewport())
	{
		CancelPlacement();
		return;
	}
	HoldElapsed += FMath::Max(0.0f, DeltaTime);
	const float Duration = FMath::Max(0.1f, RelocationHoldSeconds);
	if (HoldElapsed >= Duration) { BeginRelocation(); return; }
	Controls->SetStatus(FText::Format(NSLOCTEXT("Shop", "RelocationProgress", "잡는 중… {0}%\n좌클릭을 계속 누르세요. Esc: 취소"),
		FText::AsNumber(FMath::FloorToInt(HoldElapsed / Duration * 100))));
}

bool UShopPlacementComponent::BeginRelocation()
{
	auto* Product = HoldCandidate.Get();
	if (!Product || !Product->BeginRelocation()) { ClosePlacement(); return false; }
	RelocatingProduct = Product;
	bHoldingProduct = false;
	HoldCandidate.Reset();
	AActor* Actor = Product->GetOwner();
	if (!CreatePreview(Product->GetPreviewMesh(), Actor->GetActorScale3D()) || !OpenControls())
	{
		CancelPlacement();
		return false;
	}
	Yaw = Actor->GetActorRotation().Yaw;
	UpdatePreview();
	return true;
}

bool UShopPlacementComponent::HandlePlacementRelease()
{
	if (bHoldingProduct) { ClosePlacement(); return true; }
	if (RelocatingProduct) { ConfirmPlacement(); return true; }
	return false;
}

void UShopPlacementComponent::UpdatePreview()
{
	if (bBellPlacement)
	{
		UpdateBellPreview();
		return;
	}
	
	bValidPlacement = false;
	auto* PC = Cast<APlayerController>(GetOwner());
	if (!PC || !IsValid(Preview) || !PlacementPawn.IsValid()) return;
	FVector Origin, Direction;
	int32 Width = 0, Height = 0;
	PC->GetViewportSize(Width, Height);
	// Use a fixed point relative to the camera, not the hidden cursor's old desktop position.
	if (Width <= 0 || Height <= 0 || !PC->DeprojectScreenPositionToWorld(Width * 0.50f, Height * 0.5f, Origin, Direction))
	{
		FRotator View;
		PC->GetPlayerViewPoint(Origin, View);
		const FRotationMatrix Axes(View);
		Direction = (View.Vector() + Axes.GetUnitAxis(EAxis::Y) * 0.3f - Axes.GetUnitAxis(EAxis::Z) * 0.5f).GetSafeNormal();
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ShopPlacement), false, PlacementPawn.Get());
	Query.AddIgnoredActor(Preview);
	if (IsValid(RelocatingProduct)) Query.AddIgnoredActor(RelocatingProduct->GetOwner());
	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * 800, ECC_Visibility, Query);
	const FRotator Rotation(0, Yaw, 0);
	const auto Bounds = Preview->GetStaticMeshComponent()->GetStaticMesh()->GetBounds();
	const FVector Scale = Preview->GetActorScale3D().GetAbs();
	const FVector Target = bHit ? Hit.ImpactPoint : Origin + Direction * 180;
	const FVector Pivot = Target + FVector(0, 0, 1 + (Bounds.BoxExtent.Z - Bounds.Origin.Z) * Scale.Z);
	Preview->SetActorLocationAndRotation(Pivot, Rotation);
	if (bHit && Hit.ImpactNormal.Z >= 0.7f && FVector::Dist2D(Target, PlacementPawn->GetActorLocation()) <= 350)
	{
		FCollisionQueryParams OverlapQuery(SCENE_QUERY_STAT(ShopOverlap), false, Preview);
		if (IsValid(RelocatingProduct)) OverlapQuery.AddIgnoredActor(RelocatingProduct->GetOwner());
		const FVector Extent = (Bounds.BoxExtent * Scale - FVector(2)).ComponentMax(FVector(1));
		const FVector Center = Preview->GetActorTransform().TransformPosition(Bounds.Origin);
		// Room/quest trigger volumes overlap pawns and must not count as solid furniture or walls.
		bValidPlacement = !GetWorld()->OverlapBlockingTestByChannel(Center, Rotation.Quaternion(), ECC_Pawn,
			FCollisionShape::MakeBox(Extent), OverlapQuery);
	}
	if (Controls && RelocatingProduct)
		Controls->SetStatus(bValidPlacement
			? FText::GetEmpty()
			: NSLOCTEXT("Shop", "RelocateBlockedStatus", "배치 불가: 가까운 빈 바닥을 선택하세요."));
	else if (Controls)
		Controls->SetStatus(bValidPlacement
			? FText::GetEmpty()
			: NSLOCTEXT("Shop", "FreeLookInvalidLocationStatus", "배치 불가: 이동하거나 시점을 돌려 가까운 빈 바닥을 선택하세요."));
}

void UShopPlacementComponent::RotatePreview(float Degrees)
{
	if (bBellPlacement) return;
	Yaw = FMath::UnwindDegrees(Yaw + Degrees);
	UpdatePreview();
}

bool UShopPlacementComponent::ConfirmPlacement()
{
	if (bBellPlacement)
	{
		if (!Purchase || !Purchase->HasPendingPurchase())
		{
			return false;
		}

		// 클릭 순간의 위치와 슬롯 상태를 다시 확인합니다.
		UpdateBellPreview();

		auto* Board = ActiveBellBoard.Get();
		auto* Bell = SelectedBell.Get();

		if (!bValidPlacement
			|| !IsValid(Board)
			|| !Board->CanPlaceAt(Bell))
		{
			return false;
		}

		FText Error;

		if (!Purchase->ConfirmBellPurchase(Board, Bell, Error))
		{
			if (Controls)
			{
				Controls->SetStatus(Error);
			}
			return false;
		}

		ClosePlacement();
		return true;
	}
	
	if (RelocatingProduct)
	{
		UpdatePreview();
		const bool bMoved = bValidPlacement && IsValid(Preview) && IsValid(RelocatingProduct) &&
			RelocatingProduct->FinishRelocation(Preview->GetActorTransform());
		ClosePlacement(); // Also rolls back an invalid release.
		return bMoved;
	}
	if (!Purchase || !Purchase->HasPendingPurchase()) return false;
	UpdatePreview(); // Validate again at the moment of confirmation.
	if (!bValidPlacement || !Purchase || !IsValid(Preview)) return false;
	FText Error;
	AActor* Product = Purchase->ConfirmPurchase(Preview->GetActorTransform(), Error);
	if (!Product && Controls)
	{
		// Keep the refunded failure visible until Esc; there is no active reservation now.
		Controls->SetStatus(Error);
		bAwaitingFailureDismissal = true;
		if (Preview) Preview->SetActorHiddenInGame(true);
		return false;
	}
	ClosePlacement();
	return Product != nullptr;
}

bool UShopPlacementComponent::PurchaseToHand(APlayerController* PC, UUserWidget* ShopToClose, FText& Error)
{
	FVector ViewLocation;
	FRotator ViewRotation;
	PC->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FTransform SpawnTransform(FRotator(0.0f, ViewRotation.Yaw, 0.0f), ViewLocation + ViewRotation.Vector() * 80.0f);

	AActor* Product = Purchase->ConfirmPurchase(SpawnTransform, Error, true);
	if (!Product)
	{
		return false;
	}

	if (auto* Desktop = Cast<UDesktopWidget>(ShopToClose))
	{
		Desktop->CloseDesktop();
	}
	else if (ShopToClose)
	{
		ShopToClose->RemoveFromParent();
	}

	APawn* Pawn = PC->GetPawn();
	const UHKCarryComponent* Carry = Pawn ? Pawn->FindComponentByClass<UHKCarryComponent>() : nullptr;
	if (Carry && !Carry->IsCarrying() && Product->Implements<UInteractable>())
	{
		IInteractable::Execute_Use(Product, Pawn);
	}
	return true;
}

void UShopPlacementComponent::CancelPlacement()
{
	if (Purchase && bOwnsPurchase) Purchase->CancelPurchase();
	ClosePlacement();
}

void UShopPlacementComponent::ClosePlacement()
{
	CloseBellView();
	
	if (IsValid(RelocatingProduct)) RelocatingProduct->CancelRelocation();
	RelocatingProduct = nullptr;
	HoldCandidate.Reset();
	bHoldingProduct = false;
	HoldElapsed = 0;
	bAwaitingFailureDismissal = false;
	bOwnsPurchase = false;
	if (IsValid(Preview)) Preview->Destroy();
	Preview = nullptr;
	bValidPlacement = false;
	PlacementPawn.Reset();
	auto* PC = Cast<APlayerController>(GetOwner());
	if (Controls)
	{
		Controls->Placement = nullptr;
		Controls->RemoveFromParent();
		Controls = nullptr;
	}
	if (PC && bChangedCursor)
	{
		auto* Client = GetWorld()->GetGameViewport();
		const auto Viewport = Client ? Client->GetGameViewportWidget() : nullptr;
		if (Viewport && Viewport->HasAnyUserFocus().IsSet()) PC->bShowMouseCursor = bPreviousCursor;
	}
	bChangedCursor = false;
}

void UShopPlacementComponent::ApplyPlacementInput()
{
	auto* PC = Cast<APlayerController>(GetOwner());
	if (!PC) return;

	if (bBellPlacement)
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(
			EMouseLockMode::DoNotLock);

		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}
	else
	{
		FInputModeGameOnly Mode;
		Mode.SetConsumeCaptureMouseDown(false);

		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = false;
	}

	UWidgetBlueprintLibrary::SetFocusToGameViewport();
}

void UShopPlacementComponent::UpdateBellPreview()
{
	bValidPlacement = false;
	SelectedBell.Reset();

	if (IsValid(Preview))
	{
		Preview->SetActorHiddenInGame(true);
	}

	auto* PC = Cast<APlayerController>(GetOwner());
	auto* Board = ActiveBellBoard.Get();

	if (!PC || !IsValid(Preview) || !IsValid(Board))
	{
		return;
	}

	if (BellBlendRemaining > 0.0f)
	{
		if (Controls)
		{
			Controls->SetStatus(NSLOCTEXT(
				"Shop", "BellCameraMoving",
				"종 보드로 이동 중입니다.   |   Esc: 취소 및 환불"));
		}
		return;
	}

	ABellActor* Bell = Board->FindEmptyBellUnderCursor(PC);

	if (!Board->CanPlaceAt(Bell))
	{
		if (Controls)
		{
			Controls->SetStatus(NSLOCTEXT(
				"Shop", "SelectBellSlot",
				"종을 치운 빈자리에 마우스를 올리세요.\n"
				"좌클릭: 설치   |   Esc: 취소 및 전액 환불"));
		}
		return;
	}

	UStaticMesh* BodyMesh = Bell->GetPlacementBodyMesh();

	if (!BodyMesh)
	{
		if (Controls)
		{
			Controls->SetStatus(NSLOCTEXT(
				"Shop", "MissingBellBody",
				"이 종의 정상 메시를 찾을 수 없습니다.   |   Esc: 취소"));
		}
		return;
	}

	Preview->GetStaticMeshComponent()->SetStaticMesh(BodyMesh);
	Preview->SetActorTransform(Bell->GetPlacementBodyTransform());

	if (BellPreviewClapper)
	{
		UStaticMesh* ClapperMesh = Bell->GetPlacementClapperMesh();

		BellPreviewClapper->SetStaticMesh(ClapperMesh);
		BellPreviewClapper->SetWorldTransform(
			Bell->GetPlacementClapperTransform());
		BellPreviewClapper->SetVisibility(ClapperMesh != nullptr);
	}

	Preview->SetActorHiddenInGame(false);

	SelectedBell = Bell;
	bValidPlacement = true;

	if (Controls)
	{
		Controls->SetStatus(FText::Format(
			NSLOCTEXT(
				"Shop", "ConfirmBellSlot",
				"{0}호 종 설치\n"
				"좌클릭: 설치 확정   |   Esc: 취소 및 전액 환불"),
			FText::AsNumber(
				Bell->GetRoomNumber(),
				&FNumberFormattingOptions::DefaultNoGrouping())));
	}
}

void UShopPlacementComponent::CloseBellView()
{
	auto* PC = Cast<APlayerController>(GetOwner());

	if (PC && bBellViewActive)
	{
		AActor* ReturnTarget = PreviousViewTarget.Get();

		if (!IsValid(ReturnTarget)
			|| ReturnTarget->IsActorBeingDestroyed())
		{
			ReturnTarget = PC->GetPawn();
		}

		if (IsValid(ReturnTarget))
		{
			// 종료 시에는 즉시 복귀해 입력과 화면 시점을 맞춥니다.
			PC->SetViewTarget(ReturnTarget);
		}

		// 이 배치 모드에서 추가한 잠금만 해제합니다.
		PC->SetIgnoreMoveInput(false);
		PC->SetIgnoreLookInput(false);

		// 다른 UI가 포커스를 가져간 경우 해당 UI의 입력 모드는 유지합니다.
		if (HasGameFocus(this))
		{
			FInputModeGameOnly Mode;
			Mode.SetConsumeCaptureMouseDown(false);
			PC->SetInputMode(Mode);
		}
	}

	bBellViewActive = false;
	bBellPlacement = false;
	BellBlendRemaining = 0.0f;

	SelectedBell.Reset();
	ActiveBellBoard.Reset();
	ActiveBellCamera.Reset();
	PreviousViewTarget.Reset();
	BellPreviewClapper = nullptr;
}
