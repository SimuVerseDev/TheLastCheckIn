#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/Interaction/Interactable.h"
#include "ServingDishSupplyStation.generated.h"

class AServingDishActor;
class UStaticMeshComponent;
class USceneComponent;

UCLASS()
class THELASTCHECKIN_API AServingDishSupplyStation
    : public AActor, public IInteractable
{
    GENERATED_BODY()

public:
    AServingDishSupplyStation();

    virtual bool CanInteract_Implementation(
        AActor* Interactor) const override;

    virtual FText GetInteractPrompt_Implementation(
        AActor* Interactor) const override;

    virtual void Interact_Implementation(
        AActor* Interactor) override;

protected:
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Serving")
    TObjectPtr<UStaticMeshComponent> StationMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Serving")
    TObjectPtr<USceneComponent> PickupPoint;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Serving")
    TSubclassOf<AServingDishActor> DishClass;

private:
    bool bDispensing = false;
};
