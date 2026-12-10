#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"
#include "Core/GameFlow/HotelPhaseSubsystem.h"
#include "Core/Time/GameClockSubsystem.h"
#include "FoodService/Data/DiningTypes.h"
#include "Systems/Day/Rooms/RoomActor.h"
#include "Systems/Day/Tutorial/TutorialSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTutorialNotebookDinnerTest,
    "TheLastCheckIn.Tutorial.NotebookDinner",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTutorialNotebookDinnerTest::RunTest(const FString& Parameters)
{
    const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false)
        .CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
    auto* Tutorial = World->GetSubsystem<UTutorialSubsystem>();
    auto* Phase = World->GetSubsystem<UHotelPhaseSubsystem>();
    TArray<ARoomActor*> Rooms;
    UDataTable* RoomTypes = NewObject<UDataTable>(World);
    RoomTypes->RowStruct = FRoomTypeRow::StaticStruct();
    RoomTypes->AddRow(TEXT("Test"), FRoomTypeRow());
    for (int32 Index = 0; Index < 5; ++Index)
    {
        auto* Room = World->SpawnActor<ARoomActor>();
        FindFProperty<FIntProperty>(ARoomActor::StaticClass(), TEXT("RoomNumber"))
            ->SetPropertyValue_InContainer(Room, 201 + Index);
        auto* Handle = FindFProperty<FStructProperty>(ARoomActor::StaticClass(), TEXT("RoomTypeRow"))
            ->ContainerPtrToValuePtr<FDataTableRowHandle>(Room);
        Handle->DataTable = RoomTypes;
        Handle->RowName = TEXT("Test");
        FindFProperty<FObjectPropertyBase>(ARoomActor::StaticClass(), TEXT("ArrivalTarget"))
            ->SetObjectPropertyValue_InContainer(Room, Room);
        Room->UnlockRoom();
        Rooms.Add(Room);
    }

    // This fixture tests reporting and transitions, without housekeeping actors.
    AddExpectedError(TEXT("Missing housekeeping volume"), EAutomationExpectedErrorFlags::Contains, 4);
    Phase->StartRun();
    TestEqual(TEXT("Day one waits for the notebook"), Tutorial->GetCurrentStep(), ETutorialStep::NotStarted);
    TestFalse(TEXT("Quest stays hidden before reading"), Tutorial->IsTutorialActive());
    TestFalse(TEXT("Cannot skip notebook by completing cleaning"), Tutorial->CompleteStep(ETutorialStep::CleanRoom));

    for (ARoomActor* Room : Rooms)
    {
        const FGuid StayId = FGuid::NewGuid();
        const int32 BeforeAssignment = Tutorial->GetCheckedInTeamCount();
        Tutorial->NotifyRoomAssigned(Room, StayId);
        TestEqual(TEXT("Unassigned room cannot count"), Tutorial->GetCheckedInTeamCount(), BeforeAssignment);
        TestTrue(TEXT("Early reservation succeeds"), Room->TryReserve(StayId));
        Tutorial->NotifyRoomAssigned(Room, StayId);
        TestEqual(TEXT("Assignment counts before arrival"), Tutorial->GetCheckedInTeamCount(), BeforeAssignment + 1);
        Tutorial->NotifyRoomAssigned(Room, StayId);
        TestTrue(TEXT("Early check-in succeeds"), Room->MarkOccupied(StayId));
        Room->OnOccupied.Broadcast(Room, StayId);
    }
    TestEqual(TEXT("Pre-notebook check-ins counted once per stay"), Tutorial->GetCheckedInTeamCount(), 5);
    TestEqual(TEXT("Early check-in does not start the tutorial"), Tutorial->GetCurrentStep(), ETutorialStep::NotStarted);
    Tutorial->NotifyNotebookRead();
    TestEqual(TEXT("Reading starts cleaning"), Tutorial->GetCurrentStep(), ETutorialStep::CleanRoom);
    TestTrue(TEXT("Quest becomes active"), Tutorial->IsTutorialActive());

    FFoodOrderRecord Order;
    Order.OrderId = FGuid::NewGuid();
    Order.StayId = FGuid::NewGuid();
    Order.State = EFoodOrderState::Served;
    Order.Service = EFoodOrderService::Restaurant;
    Tutorial->NotifyDinnerServed(Order);
    TestEqual(TEXT("Serving before the dinner objective is ignored"), Tutorial->GetServedDinnerCount(), 0);

    // Isolate the new check-in -> dinner transition from the housekeeping fixture.
    auto* StepProperty = FindFProperty<FEnumProperty>(UTutorialSubsystem::StaticClass(), TEXT("CurrentStep"));
    StepProperty->GetUnderlyingProperty()->SetIntPropertyValue(
        StepProperty->ContainerPtrToValuePtr<void>(Tutorial), static_cast<int64>(ETutorialStep::CheckInGuest));
    TestTrue(TEXT("Five teams complete check-in"), Tutorial->CompleteStep(ETutorialStep::CheckInGuest));
    TestEqual(TEXT("Dinner follows check-in"), Tutorial->GetCurrentStep(), ETutorialStep::ServeDinner);
    Tutorial->NotifyNotebookRead();
    TestEqual(TEXT("Rereading does not reset progress"), Tutorial->GetCurrentStep(), ETutorialStep::ServeDinner);
    TestFalse(TEXT("Cannot skip serving"), Tutorial->CompleteStep(ETutorialStep::ServeDinner));

    Order.State = EFoodOrderState::Accepted;
    Tutorial->NotifyDinnerServed(Order);
    TestEqual(TEXT("Taking an order alone does not count"), Tutorial->GetServedDinnerCount(), 0);
    Order.State = EFoodOrderState::Served;
    Order.ServeResult = EFoodServeResult::WrongOrder;
    Tutorial->NotifyDinnerServed(Order);
    TestEqual(TEXT("Wrong food still counts as provided"), Tutorial->GetServedDinnerCount(), 1);
    Tutorial->NotifyDinnerServed(Order);
    TestEqual(TEXT("Duplicate served notification counts once"), Tutorial->GetServedDinnerCount(), 1);
    Order.OrderId = FGuid::NewGuid();
    Tutorial->NotifyDinnerServed(Order);
    TestEqual(TEXT("Another dish for the same team counts"), Tutorial->GetServedDinnerCount(), 2);
    TestEqual(TEXT("Legacy team count remains distinct"), Tutorial->GetServedDinnerTeamCount(), 1);
    TestEqual(TEXT("Two dishes are not enough"), Tutorial->GetCurrentStep(), ETutorialStep::ServeDinner);

    Order.StayId = FGuid::NewGuid();
    Order.ServeResult = EFoodServeResult::Correct;
    Order.OrderId.Invalidate();
    Tutorial->NotifyDinnerServed(Order);
    TestEqual(TEXT("Missing order identity cannot count"), Tutorial->GetServedDinnerCount(), 2);
    Order.OrderId = FGuid::NewGuid();
    Tutorial->NotifyDinnerServed(Order);
    TestEqual(TEXT("Three dishes finish dinner"), Tutorial->GetServedDinnerCount(), 3);
    TestEqual(TEXT("CCTV follows dinner"), Tutorial->GetCurrentStep(), ETutorialStep::ViewCCTV);
    Order.StayId = FGuid::NewGuid();
    Order.OrderId = FGuid::NewGuid();
    Tutorial->NotifyDinnerServed(Order);
    TestEqual(TEXT("Later serving cannot change the completed objective"), Tutorial->GetServedDinnerCount(), 3);

    auto* Clock = World->GetSubsystem<UGameClockSubsystem>();
    const double PreviousSeconds = Clock->GetTotalGameSeconds();
    Clock->StartClock(86400.0, 60.0);
    Clock->OnTimeAdvanced.Broadcast(PreviousSeconds, 86400.0);
    Phase->RequestSleepSettlement();
    Phase->ConfirmSettlement();
    TestEqual(TEXT("Settlement starts day two"), Phase->GetCurrentDay(), 2);
    Tutorial->NotifyNotebookRead();
    TestFalse(TEXT("Notebook does not restart tutorial on day two"), Tutorial->IsTutorialActive());
    World->DestroyWorld(false);
    return true;
}
#endif
