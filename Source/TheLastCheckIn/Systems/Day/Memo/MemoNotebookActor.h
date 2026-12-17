#pragma once

#include "CoreMinimal.h"
#include "Systems/Day/Memo/MemoPaperActor.h"
#include "MemoNotebookActor.generated.h"

class UCameraComponent;
class UMemoNotebookWidget;
class UStaticMesh;

/** A desk notebook: open the cover, then read from a fixed camera. */
UCLASS()
class THELASTCHECKIN_API AMemoNotebookActor : public AMemoPaperActor
{
    GENERATED_BODY()
public:
    AMemoNotebookActor();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool CanInteract_Implementation(AActor* Interactor) const override;
    virtual FText GetInteractPrompt_Implementation(AActor* Interactor) const override;
    virtual void Interact_Implementation(AActor* Interactor) override;
    virtual bool IsInteractionActive_Implementation(AActor* Interactor) const override;

    UFUNCTION(BlueprintCallable, Category="Memo|Notebook")
    void CloseReader();
    
    UFUNCTION(BlueprintCallable, Category="Memo|Notebook")
    void TurnPage(int32 Direction);
    
    UFUNCTION(BlueprintCallable, Category="Memo|Notebook")
    void CloseNotebook();

protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Memo|Notebook")
    TObjectPtr<UCameraComponent> ReadingCamera;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Memo|Notebook")
    TObjectPtr<UStaticMesh> ClosedMesh;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Memo|Notebook")
    TObjectPtr<UStaticMesh> OpenMesh;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Memo|Notebook")
    bool bStartOpen = false;
    UPROPERTY(EditAnywhere, Category="Memo|Notebook", meta=(ClampMin="0.0"))
    float CameraBlendSeconds = 0.3f;
    UPROPERTY(EditDefaultsOnly, Category="Memo|Notebook")
    TSubclassOf<UMemoNotebookWidget> NotebookWidgetClass;

private:
    void OpenReader(APlayerController* PC);
    UPROPERTY(Transient)
    TObjectPtr<UMemoNotebookWidget> ReadingWidget;
    TWeakObjectPtr<APlayerController> ViewingPC;
    TWeakObjectPtr<AActor> PreviousViewTarget;
    bool bOpened = false;
    bool bReading = false;
    bool bContentShown = false;
    bool bPreviousMouseCursor = false;
    float BlendRemaining = 0.0f;
    
    bool DisplayPage(int32 PageIndex);

    int32 CurrentPageIndex = 0;
};
