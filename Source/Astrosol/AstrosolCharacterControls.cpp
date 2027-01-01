// Grouped controls, the pause menu, and the automated UI capture of AAstrosolCharacter.

#include "AstrosolCharacter.h"

#include "Astrosol.h"
#include "AstrosolControls.h"
#include "AstrosolCraftRecipes.h"
#include "AstrosolDevFlags.h"
#include "AstrosolDevTools.h"
#include "AstrosolDropPod.h"
#include "AstrosolMoonGenerator.h"
#include "AstrosolSurvivalComponent.h"
#include "AstrosolTerrainMaterials.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "VoxelContainers/VoxelStaticArray.h"
#include "VoxelData/VoxelData.h"
#include "VoxelGenerators/VoxelGeneratorInstance.h"
#include "VoxelItemStack.h"
#include "VoxelMaterial.h"
#include "VoxelUtilities/VoxelMaterialUtilities.h"
#include "VoxelVector.h"
#include "VoxelWorld.h"
#include "AstrosolGameConfig.h"
#include "AstrosolHudWidget.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolInventoryWidget.h"
#include "AstrosolItemContainer.h"
#include "AstrosolMiningComponent.h"
#include "AstrosolPauseWidget.h"
#include "AstrosolSuitComponent.h"
#include "AstrosolUi.h"
#include "Components/InputComponent.h"
#include "Containers/Ticker.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

bool AstrosolControls::UiCaptureWanted()
{
#if UE_BUILD_SHIPPING
		return false;
#else
		static const bool bWanted = FParse::Param(FCommandLine::Get(), TEXT("AstrosolUiShots")) || AstrosolControls::MeteorCheckWanted();
		return bWanted;
#endif
}

void AAstrosolCharacter::BindPlayKey(UInputComponent* Input, const FKey& Key, void (AAstrosolCharacter::*Handler)())
{
	FInputKeyBinding& Bind = Input->BindKey(Key, IE_Pressed, this, Handler);
	// A shared key must still reach the wrist binding.
	if (AstrosolControls::WristGroupUses(Key)) Bind.bConsumeInput = false;
	TWeakObjectPtr<AAstrosolCharacter> Self(this);
	Bind.KeyDelegate.GetDelegateForManualSet().BindLambda([Self, Key, Handler]()
	{
		if (Self.IsValid() && !AstrosolControls::IsTaken(Key))
		{
			(Self.Get()->*Handler)();
		}
	});
}

void AAstrosolCharacter::BindGroupedKeys(UInputComponent* Input)
{
	using AstrosolGameConfig::GetBind;
	AstrosolControls::CheckConflicts();

	PauseKey = GetBind(TEXT("pause"), EKeys::P);
	Input->BindKey(PauseKey, IE_Pressed, this, &AAstrosolCharacter::HandleEscape).bExecuteWhenPaused = true;
	if (PauseKey != EKeys::Escape)
	{
		Input->BindKey(EKeys::Escape, IE_Pressed, this, &AAstrosolCharacter::HandleEscape).bExecuteWhenPaused = true;
	}

	BindPlayKey(Input, GetBind(TEXT("hotbar_next"), EKeys::MouseScrollDown), &AAstrosolCharacter::HotbarNext);
	BindPlayKey(Input, GetBind(TEXT("hotbar_previous"), EKeys::MouseScrollUp), &AAstrosolCharacter::HotbarPrevious);

	const TPair<FKey, void (AAstrosolCharacter::*)()> Wrist[] = {
		{ GetBind(TEXT("wrist_cursor"), EKeys::R), &AAstrosolCharacter::ToggleWristCursor },
		{ GetBind(TEXT("wrist_next_page"), EKeys::MouseScrollDown), &AAstrosolCharacter::WristNextPage },
		{ GetBind(TEXT("wrist_previous_page"), EKeys::MouseScrollUp), &AAstrosolCharacter::WristPreviousPage } };
	for (const auto& Entry : Wrist)
	{
		// Never consume, so the same key still reaches play while the wrist is down.
		Input->BindKey(Entry.Key, IE_Pressed, this, Entry.Value).bConsumeInput = false;
	}

	// Enhanced Input actions have no single key to check, so remember theirs.
	TakenJumpKey = GetBind(TEXT("jump"), EKeys::SpaceBar);
	TakenUseKey = GetBind(TEXT("mine"), EKeys::LeftMouseButton);
	TakenInventoryKey = GetBind(TEXT("toggle_inventory"), EKeys::Tab);
	TakenMoveKeys = { GetBind(TEXT("move_forward"), EKeys::W), GetBind(TEXT("move_back"), EKeys::S),
		GetBind(TEXT("move_left"), EKeys::A), GetBind(TEXT("move_right"), EKeys::D) };
}

bool AAstrosolCharacter::IsWristGroupActive() const
{
	return Suit && Suit->IsWristRaised() && !bInventoryOpen && !bCheatMenuOpen && !bPauseOpen;
}

void AAstrosolCharacter::SetWristRaised(bool bRaised)
{
	AstrosolControls::SetWristGroupActive(bRaised && !bInventoryOpen && !bCheatMenuOpen && !bPauseOpen);
	if (!bRaised)
	{
		bWristCursorWanted = false;
	}
	SetWristCursor(bRaised && bWristCursorWanted);
}

void AAstrosolCharacter::ToggleWristCursor()
{
	if (IsWristGroupActive())
	{
		bWristCursorWanted = !bWristCursorWanted;
		SetWristCursor(bWristCursorWanted);
	}
}

void AAstrosolCharacter::WristNextPage() { if (IsWristGroupActive()) Suit->StepWristPage(1); }
void AAstrosolCharacter::WristPreviousPage() { if (IsWristGroupActive()) Suit->StepWristPage(-1); }

void AAstrosolCharacter::StepHotbar(int32 Step)
{
	if (!Inventory || bInventoryOpen || bCheatMenuOpen || bPauseOpen || bDropPodControlsLocked)
	{
		return;
	}
	const int32 Count = AstrosolItems::HotbarSlots;
	SelectHotbar((Inventory->GetSelectedHotbar() + Step + Count) % Count);
}

void AAstrosolCharacter::HotbarNext() { StepHotbar(1); }
void AAstrosolCharacter::HotbarPrevious() { StepHotbar(-1); }

void AAstrosolCharacter::SetPauseMenuOpen(bool bOpen)
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController || bPauseOpen == bOpen)
	{
		return;
	}
	if (bOpen && !PauseWidget)
	{
		PauseWidget = CreateWidget<UAstrosolPauseWidget>(PlayerController, UAstrosolPauseWidget::StaticClass());
		if (!PauseWidget)
		{
			AstrosolLogFailure(TEXT("AstrosolCharacter pause menu"), TEXT("AAstrosolCharacter::SetPauseMenuOpen"), TEXT("Failed to create the pause menu"));
			return;
		}
		PauseWidget->Build();
	}
	bPauseOpen = bOpen;
	if (bOpen)
	{
		if (Mining) Mining->StopMiningInput();
		if (Suit) Suit->SetWristHeld(false);
		bSprintHeld = false;
		SetWristRaised(false);
		PauseWidget->AddToViewport(200);
		PauseWidget->SetRenderOpacity(0.0f);
		AstrosolUi::Fade(PauseWidget, 1.0f, AstrosolUi::Theme().FadeSeconds);
	}
	else if (PauseWidget)
	{
		PauseWidget->RemoveFromParent();
	}
	if (!PlayerController->SetPause(bOpen) && bOpen)
	{
		AstrosolLogFailure(TEXT("AstrosolCharacter pause menu"), TEXT("AAstrosolCharacter::SetPauseMenuOpen"), TEXT("The game refused to pause"));
	}
	ApplyCursorMode();
	if (HudWidget) HudWidget->RefreshHud();
}

namespace AstrosolCapture
{
	int32 MaterialAt(const FVoxelGeneratorInstance& Gen, const FAstrosolTerrainTable& Table, int32 X, int32 Y, int32 Z)
	{
		const FVoxelMaterial M = Gen.GetMaterial(X, Y, Z, 0, FVoxelItemStack::Empty);
		const TVoxelStaticArray<float, 4> S = FVoxelUtilities::GetMultiIndexStrengths(M);
		const int32 I[4] = { M.GetMultiIndex_Index0(), M.GetMultiIndex_Index1(), M.GetMultiIndex_Index2(), M.GetMultiIndex_Index3() };
		int32 Best = 0;
		for (int32 C = 0; C < 4; ++C)
		{
			if (S[C] > 0.05f && Table.IsOre(I[C])) return I[C];
			if (S[C] > S[Best]) Best = C;
		}
		return I[Best];
	}

	/** Counts ore in the ground nearby and finds a cave wall that shows some. */
	bool FindOreWall(AVoxelWorld* World, const FVector& From, FVector& OutStand, FVector& OutLook)
	{
		if (!World || !World->IsCreated()) return false;
		const TVoxelSharedRef<FVoxelGeneratorInstance> Instance = World->GetData().Generator;
		if (!Instance->Class || !Instance->Class->IsChildOf(UAstrosolMoonGenerator::StaticClass())) return false;
		const FAstrosolMoonGeneratorInstance& Gen = static_cast<const FAstrosolMoonGeneratorInstance&>(Instance.Get());
		const FAstrosolTerrainTable& Table = AstrosolTerrainMaterials::Get();
		const FVoxelVector L = World->GlobalToLocalFloat(From);
		const int32 Ox = FMath::RoundToInt(L.X), Oy = FMath::RoundToInt(L.Y);
		TMap<int32, int32> Counts;
		int32 Total = 0;
		for (int32 X = -150; X < 150; X += 5)
			for (int32 Y = -150; Y < 150; Y += 5)
			{
				const int32 Top = FMath::FloorToInt(Gen.SampleHeightUncached(Ox + X, Oy + Y));
				for (int32 D = 6; D < 250; D += 6) { Counts.FindOrAdd(MaterialAt(Gen, Table, Ox + X, Oy + Y, Top - D))++; ++Total; }
			}
		for (const auto& Pair : Counts)
			UE_LOG(LogAstrosol, Display, TEXT("UiShots ore: %s %.3f%%"), *Table.KeyFor(Pair.Key).ToString(), 100.0 * Pair.Value / Total);

		auto Air = [&Gen](const FIntVector& V) { return Gen.GetValueImpl(V.X, V.Y, V.Z, 0, FVoxelItemStack::Empty) > 0.0f; };
		const FIntVector Dirs[4] = { {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0} };
		for (int32 Ring = 0; Ring < 400; Ring += 6)
			for (int32 A = 0; A < 48; ++A)
			{
				const int32 X = Ox + FMath::RoundToInt(Ring * FMath::Cos(A * UE_TWO_PI / 48)), Y = Oy + FMath::RoundToInt(Ring * FMath::Sin(A * UE_TWO_PI / 48));
				const int32 Top = FMath::FloorToInt(Gen.SampleHeightUncached(X, Y));
				for (int32 D = 12; D < 120; D += 3)
				{
					const FIntVector V(X, Y, Top - D);
					if (!Air(V)) continue;
					for (const FIntVector& Dir : Dirs)
						for (int32 K = 1; K < 12; ++K)
						{
							const FIntVector W = V + Dir * K;
							if (Air(W)) continue;
							const FIntVector In = W + Dir, Stand = W - Dir * 5;
							const int32 Mat = MaterialAt(Gen, Table, In.X, In.Y, In.Z);
							if (Table.IsOre(Mat) && Air(Stand) && Air(Stand + FIntVector(0, 0, 2)) && Air(Stand - FIntVector(0, 0, 1)))
							{
								UE_LOG(LogAstrosol, Display, TEXT("UiShots ore wall: %s at depth %d"), *Table.KeyFor(Mat).ToString(), D);
								OutStand = World->LocalToGlobal(Stand);
								OutLook = World->LocalToGlobal(W);
								return true;
							}
							break;
						}
				}
			}
		UE_LOG(LogAstrosol, Warning, TEXT("UiShots ore wall: none found"));
		return false;
	}
}

void AAstrosolCharacter::StartUiCapture()
{
	if (!AstrosolControls::UiCaptureWanted())
	{
		return;
	}
	if (AstrosolControls::MeteorCheckWanted())
	{
		AstrosolControls::StartMeteorCheck(this);
		return;
	}
	// -AstrosolUiShots: one launch photographs every screen and quits.
	struct FRun { int32 Step = 0; double Wait = 0; double Total = 0; FVector Stand, Look; bool bWall = false; };
	TSharedRef<FRun> Run = MakeShared<FRun>();
	TWeakObjectPtr<AAstrosolCharacter> Self(this);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Run, Self](float Delta)
	{
		AAstrosolCharacter* P = Self.Get();
		if (!P) return false;
		Run->Total += Delta;
		if (Run->Total > 240) { FPlatformMisc::RequestExit(false); return false; }
		if (P->bSpawnHeld || !P->Inventory || !P->InventoryWidget) return true;
		if ((Run->Wait -= Delta) > 0) return true;
		auto Shot = [](const TCHAR* Name)
		{
			FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("temp/ui_shots") / Name) + TEXT(".png"), true, false);
		};
		UAstrosolInventoryComponent* Inv = P->Inventory;
		auto Give = [Inv](const TCHAR* Key, int32 Count) { Inv->AddItem(AstrosolItems::ItemIdFromKey(Key), Count); };
		auto LookAt = [P](const FVector& At) { P->GetController()->SetControlRotation((At - P->FirstPersonCamera->GetComponentLocation()).Rotation()); };
		AAstrosolDropPod* Pod = P->DropPod.Get();
		Run->Wait = 1.0;
		switch (Run->Step++)
		{
		case 0:
			Give(TEXT("regolith"), 40); Give(TEXT("native_iron"), 30); Give(TEXT("iron_ingot"), 12);
			Give(TEXT("copper_ingot"), 8); Give(TEXT("water"), 6); Give(TEXT("ice"), 10);
			Give(TEXT("breccia_sand"), 4); Give(TEXT("regolith_sand"), 3);
			P->Survival->DevSetStat(EAstrosolDevStat::Thirst, 8.0f);
			Inv->AssignHotbarItem(0, AstrosolItems::ItemIdFromKey(TEXT("water")));
			Inv->AssignHotbarItem(1, AstrosolItems::ItemIdFromKey(TEXT("regolith")));
			Run->Wait = 4.0;
			break;
		case 1: Shot(TEXT("1_hud")); break;
		case 2:
		{
			TArray<EAstrosolRecipeId> Ids;
			AstrosolCraft::RecipesForCrafter(Inv->GetCrafterTier(), Ids);
			EAstrosolRecipeId Pick = EAstrosolRecipeId::None;
			for (EAstrosolRecipeId Id : Ids)
			{
				if (Inv->GetMaxCrafts(Id) >= 3) { Pick = Id; break; }
			}
			Inv->QueueRecipe(Pick, 3);
			P->Survival->DevSetStat(EAstrosolDevStat::Thirst, 100.0f);
			for (EAstrosolRecipeId Id : Ids)
			{
				if (AstrosolCraft::OptionsFor(Id, Inv->GetCrafterTier()).Num() > 1 && Inv->PlanGroupCrafts(Id).Num() > Inv->GetMaxCrafts(Id))
				{
					UE_LOG(LogAstrosol, Display, TEXT("UiShots group: recipes=%d one=%d all=%d"), Ids.Num(), Inv->GetMaxCrafts(Id), Inv->PlanGroupCrafts(Id).Num());
					Pick = Id;
					break;
				}
			}
			P->SetInventoryOpen(true);
			P->InventoryWidget->SelectRecipe(Pick);
			break;
		}
		case 3: Shot(TEXT("2_crafter")); break;
		case 4:
		{
			P->SetInventoryOpen(false);
			UAstrosolContainerComponent* Box = NewObject<UAstrosolContainerComponent>(P);
			Box->Setup(TEXT("Supply locker"), 30, TEXT("drop_pod_locker"));
			AstrosolStacks::Add(Box->EditSlots(), AstrosolStacks::Make(AstrosolItems::ItemIdFromKey(TEXT("oxygen")), 3));
			AstrosolStacks::Add(Box->EditSlots(), AstrosolStacks::Make(AstrosolItems::ItemIdFromKey(TEXT("med_kit")), 2));
			P->OpenContainer(Box);
			P->InventoryWidget->HandleSlotHover(EAstrosolSlotKind::Container, 0);
			break;
		}
		case 5: Shot(TEXT("3_storage")); break;
		case 6: P->SetInventoryOpen(false); P->SetCheatMenuOpen(true); break;
		case 7: Shot(TEXT("4_debug")); break;
		case 8: P->SetCheatMenuOpen(false); P->SetPauseMenuOpen(true); break;
		case 9: Shot(TEXT("5_pause")); break;
		case 10:
			P->SetPauseMenuOpen(false);
			P->HotbarNext();
			P->WristPressed();
			Run->Wait = 2.5;
			break;
		case 11:
		{
			const bool bLockedFirst = !P->bWristCursor;
			P->WristNextPage();
			P->ToggleWristCursor();
			const bool bFreed = P->bWristCursor;
			P->ToggleWristCursor();
			UE_LOG(LogAstrosol, Display, TEXT("UiShots check: hotbar=%d wrist=%d locked=%d freed=%d relocked=%d"),
				Inv->GetSelectedHotbar(), P->IsWristGroupActive(), bLockedFirst, bFreed, !P->bWristCursor);
			break;
		}
		case 12: Shot(TEXT("6_wrist")); break;
		case 13:
			P->WristReleased();
			Run->bWall = AstrosolCapture::FindOreWall(P->FindVoxelWorld(), P->GetActorLocation(), Run->Stand, Run->Look);
			if (Run->bWall && P->DevTools)
			{
				P->DevTools->SetNoclip(true);
				P->DevTools->TeleportTo(Run->Stand / 100.0);
				P->ToggleFlashlight();
				Run->Wait = 12.0;
			}
			break;
		case 14: if (Run->bWall) LookAt(Run->Look); break;
		case 15: if (Run->bWall) Shot(TEXT("7_ore")); break;
		case 16:
			if (Run->bWall && P->DevTools) { P->ToggleFlashlight(); P->DevTools->SetNoclip(false); P->DevTools->TeleportToSurface(); }
			P->bDropPodPending = true;
			P->bDropPodControlsLocked = true;
			P->Survival->SetPodLifeSupport(true, AAstrosolDropPod::CabinTempC());
			P->StartDropPod();
			Run->Wait = 3.0;
			break;
		case 17: if (Pod) { Pod->CaptureSkipTo(false); LookAt(Pod->CaptureScreenPoint(1) * 0.5 + Pod->CaptureScreenPoint(0) * 0.5 - FVector(0, 0, 6)); } break;
		case 18: if (Pod) Shot(TEXT("8_pod_console")); break;
		case 19: if (Pod) LookAt(Pod->CaptureScreenPoint(3)); break;
		case 20: if (Pod) Shot(TEXT("9_pod_wall")); break;
		case 21: if (Pod) Pod->CaptureSkipTo(true); break;
		case 22: if (Pod) Shot(TEXT("10_pod_dark")); break;
		default: FPlatformMisc::RequestExit(false); return false;
		}
		return true;
	}));
}
