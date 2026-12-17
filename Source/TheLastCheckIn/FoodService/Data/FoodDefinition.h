#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "FoodDefinition.generated.h"

class UStaticMesh;
class USoundBase;

UENUM(BlueprintType)
enum class EFoodCookState : uint8
{
    Raw,
    Cooking,
    Cooked
};

UCLASS(BlueprintType)
class THELASTCHECKIN_API UFoodDefinition : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food")
    FName FoodId;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food")
    FText DisplayName;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Appearance")
    TObjectPtr<UStaticMesh> RawMesh;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Appearance")
    TObjectPtr<UStaticMesh> CookedMesh;

    // 음식의 실제 크기. 접시와 트레이의 배율을 상속하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Appearance")
    FVector MeshScale = FVector::OneVector;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cooking")
    bool bRequiresCooking = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cooking",
        meta = (ClampMin = "0.1", Units = "min"))
    float CookingGameMinutes = 5.0f;

    // 조리 중 반복 재생할 소리. 지정하지 않으면 소리 없이 조리한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Audio")
    TObjectPtr<USoundBase> CookingLoopSound;

    // 조리할 때 음식을 놓는 방향. 세워진 식빵은 Roll을 90도로 설정해 눕힌다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cooking")
    FRotator CookingRotation = FRotator::ZeroRotator;
};
