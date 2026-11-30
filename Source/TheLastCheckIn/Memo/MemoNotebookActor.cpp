#include "Memo/MemoNotebookActor.h"
#include "Memo/MemoNotebookWidget.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"

AMemoNotebookActor::AMemoNotebookActor()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    ReadingCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ReadingCamera"));
    ReadingCamera->SetupAttachment(PaperMesh);
    ReadingCamera->bUsePawnControlRotation = false;
    ReadingCamera->SetRelativeLocation(FVector(0.0f, 0.0f, 65.0f));
    ReadingCamera->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
    ReadingCamera->SetFieldOfView(50.0f);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> ClosedAsset(
        TEXT("/Game/Design/Assets/InteractiveProps/OldBook/StaticMeshes/book_close.book_close"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> OpenAsset(
        TEXT("/Game/Design/Assets/InteractiveProps/OldBook/StaticMeshes/book_open.book_open"));
    ClosedMesh = ClosedAsset.Object;
    OpenMesh = OpenAsset.Object;
    PaperMesh->SetStaticMesh(ClosedMesh);
    NotebookWidgetClass = UMemoNotebookWidget::StaticClass();
}

void AMemoNotebookActor::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    bOpened = bStartOpen;
    PaperMesh->SetStaticMesh(bOpened ? OpenMesh : ClosedMesh);
}

bool AMemoNotebookActor::CanInteract_Implementation(AActor* Interactor) const
{
    const APawn* Pawn = Cast<APawn>(Interactor);
    const APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
    if (!PC || !PC->IsLocalController()) return false;
    if (bReading) return ViewingPC.Get() == PC;
    FMemoDefinition Data;
    return OpenMesh && NotebookWidgetClass && TryGetReadableMemo(Data);
}

FText AMemoNotebookActor::GetInteractPrompt_Implementation(AActor* Interactor) const
{
    if (bReading) return NSLOCTEXT("MemoNotebook", "Exit", "수첩 읽기 종료");
    return bOpened ? NSLOCTEXT("MemoNotebook", "Read", "수첩 읽기")
        : NSLOCTEXT("MemoNotebook", "Open", "수첩 펼치기");
}

void AMemoNotebookActor::Interact_Implementation(AActor* Interactor)
{
    if (!CanInteract_Implementation(Interactor)) return;
    if (bReading) { CloseReader(); return; }
    if (!bOpened)
    {
        PaperMesh->SetStaticMesh(OpenMesh);
        bOpened = true;
        return;
    }
    OpenReader(Cast<APlayerController>(CastChecked<APawn>(Interactor)->GetController()));
}

bool AMemoNotebookActor::IsInteractionActive_Implementation(AActor* Interactor) const
{
    const APawn* Pawn = Cast<APawn>(Interactor);
    return bReading && Pawn && Pawn->GetController() == ViewingPC.Get();
}

void AMemoNotebookActor::OpenReader(APlayerController* PC)
{
    ReadingWidget = CreateWidget<UMemoNotebookWidget>(PC, NotebookWidgetClass);
    if (!ReadingWidget) return;
    ViewingPC = PC;
    PreviousViewTarget = PC->GetViewTarget();
    bPreviousMouseCursor = PC->bShowMouseCursor;
    bReading = true;
    bContentShown = false;
    BlendRemaining = FMath::Max(0.0f, CameraBlendSeconds);
    PC->SetIgnoreMoveInput(true);
    PC->SetIgnoreLookInput(true);
    PC->SetViewTargetWithBlend(this, BlendRemaining, VTBlend_Cubic, 0.0f, true);
    ReadingWidget->AddToViewport(100);
    ReadingWidget->InitializeNotebook(this);
    FInputModeUIOnly InputMode;
    InputMode.SetWidgetToFocus(ReadingWidget->TakeWidget());
    InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    PC->SetInputMode(InputMode);
    PC->bShowMouseCursor = true;
    SetActorTickEnabled(true);
}

void AMemoNotebookActor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bReading) return;
    APlayerController* PC = ViewingPC.Get();
    if (!PC || !PC->GetPawn() || PC->GetViewTarget() != this)
    {
        // During a blend GetViewTarget can still be the previous target.
        if (!PC || !PC->GetPawn() || BlendRemaining <= 0.0f) { CloseReader(); return; }
    }
    if (bContentShown) return;
    BlendRemaining -= DeltaSeconds;
    if (BlendRemaining > 0.0f) return;
    if (!DisplayPage(0))
    {
        CloseReader();
        return;
    }
    bContentShown = true;
    ConfirmRead();
}

void AMemoNotebookActor::CloseReader()
{
    if (!bReading) return;
    bReading = false;
    if (ReadingWidget) { ReadingWidget->RemoveFromParent(); ReadingWidget = nullptr; }
    if (APlayerController* PC = ViewingPC.Get())
    {
        AActor* Target = PreviousViewTarget.Get();
        if (!Target) Target = PC->GetPawn();
        if (Target) PC->SetViewTargetWithBlend(Target, 0.0f);
        PC->SetIgnoreMoveInput(false);
        PC->SetIgnoreLookInput(false);
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor = bPreviousMouseCursor;
    }
    ViewingPC.Reset();
    PreviousViewTarget.Reset();
    SetActorTickEnabled(false);
}

void AMemoNotebookActor::EndPlay(const EEndPlayReason::Type Reason)
{
    CloseReader();
    Super::EndPlay(Reason);
}

bool AMemoNotebookActor::DisplayPage(int32 PageIndex)
{
    FMemoDefinition Data;
    if (!ReadingWidget || !TryGetReadableMemo(Data))
    {
        return false;
    }

    const int32 PageCount = Data.Pages.IsEmpty()
        ? 1 : Data.Pages.Num();

    const int32 NewIndex =
        FMath::Clamp(PageIndex, 0, PageCount - 1);

    const FText& PageBody = Data.Pages.IsEmpty()
        ? Data.Body : Data.Pages[NewIndex];

    // 예: 야간 근무 수첩  (1 / 8)
    const FText PageTitle = FText::Format(
        NSLOCTEXT("MemoNotebook", "PageTitle",
            "{0}  ({1} / {2})"),
        Data.Title,
        FText::AsNumber(NewIndex + 1),
        FText::AsNumber(PageCount));

    if (!ReadingWidget->DisplayMemo(PageTitle, PageBody))
    {
        return false;
    }

    CurrentPageIndex = NewIndex;
    return true;
}

void AMemoNotebookActor::TurnPage(int32 Direction)
{
    // 카메라 이동 중에는 페이지를 넘기지 않습니다.
    if (!bReading || !bContentShown || Direction == 0)
    {
        return;
    }

    DisplayPage(CurrentPageIndex + (Direction > 0 ? 1 : -1));
}