#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Engine/DeveloperSettings.h"
#include "ShopProduct.generated.h"

class UStaticMesh;
class UTexture2D;

UENUM(BlueprintType)
enum class EShopProductCategory : uint8
{
	Furniture,
	Tool
};

// 상품을 구매한 뒤 어떤 방식으로 배치할지 구분합니다.
UENUM(BlueprintType)
enum class EShopPlacementMode : uint8
{
	// 기존 방식: 바닥에 자유롭게 배치
	FreePlacement UMETA(DisplayName = "Free Placement"),

	// 종 보드 정면 시점에서 빈 종 자리를 선택해 설치
	BellBoard UMETA(DisplayName = "Bell Board")
};



USTRUCT(BlueprintType)
struct THELASTCHECKIN_API FShopProductRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) EShopProductCategory Category = EShopProductCategory::Furniture;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1")) int32 Price = 100;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<UTexture2D> Icon;
	// 배치 중 보여줄 미리보기 메시
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<UStaticMesh> PreviewMesh;
	// 비어 있으면 PreviewMesh를 사용하는 StaticMeshActor 생성
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftClassPtr<AActor> ActorClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.01")) float Scale = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bAvailable = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SortOrder = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EShopPlacementMode PlacementMode =
		EShopPlacementMode::FreePlacement;
};

/** Configure the catalog without modifying a map or placed actor. */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Hotel Shop"))
class THELASTCHECKIN_API UShopSettings : public UDeveloperSettings
{
	GENERATED_BODY()
public:
	UPROPERTY(Config, EditAnywhere, Category="Products", meta=(RequiredAssetDataTags="RowStructure=/Script/TheLastCheckIn.ShopProductRow"))
	TSoftObjectPtr<UDataTable> ProductTable;
};
