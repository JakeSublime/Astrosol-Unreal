#include "AstrosolUi.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolCraftRecipes.h"
#include "AstrosolFlashlightComponent.h"
#include "AstrosolGameConfig.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolJumpJetComponent.h"
#include "AstrosolMachine.h"
#include "AstrosolPowerGrid.h"
#include "AstrosolRoom.h"
#include "AstrosolSoundBoard.h"
#include "AstrosolSurvivalComponent.h"
#include "AstrosolUiIcons.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Containers/Ticker.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Engine/Texture2D.h"
#include "Fonts/CompositeFont.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "UObject/StrongObjectPtr.h"

namespace AstrosolUiPrivate
{
	void Fail(const TCHAR* Where, const FString& Why)
	{
		AstrosolLogFailure(TEXT("AstrosolUi"), Where, Why);
	}

	FAstrosolUiTheme GTheme;
	bool bThemeLoaded = false;
	TStrongObjectPtr<UFont> GFont;
	TMap<FString, TWeakObjectPtr<UTexture2D>> GIcons;
	TMap<FString, TSharedPtr<FJsonObject>> GTemplates;
	TMap<FName, TSharedPtr<FJsonObject>> GObjectUi;

	const TCHAR* FaceNames[] = { TEXT("Regular"), TEXT("Medium"), TEXT("Bold"), TEXT("Numbers") };

	FName OwnerKeyOf(FName Key)
	{
		FString Text = Key.ToString();
		if (!Key.IsNone() && !Text.Contains(TEXT(":")))
		{
			Text = TEXT("astrosol:") + Text;
		}
		return Key.IsNone() ? Key : FName(*Text);
	}

	FString ObjectPath(const FString& Path)
	{
		return Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPaths::GetBaseFilename(Path);
	}

	FLinearColor Color(const TCHAR* Key, const TCHAR* Fallback)
	{
		FLinearColor Out = FLinearColor::White;
		AstrosolUi::ParseColor(Fallback, Out);
		const FString Raw = AstrosolGameConfig::GetString(Key, FString());
		if (!Raw.IsEmpty() && !AstrosolUi::ParseColor(Raw, Out))
		{
			Fail(TEXT("Config/ui.cfg"), FString::Printf(TEXT("%s '%s' is not a #RRGGBB color"), Key, *Raw));
		}
		return Out;
	}

	float Num(const TCHAR* Key, float Fallback, float Min, float Max)
	{
		const float Value = AstrosolGameConfig::GetFloat(Key, Fallback);
		if (Value < Min || Value > Max)
		{
			Fail(TEXT("Config/ui.cfg"), FString::Printf(TEXT("%s %.2f is outside %.2f to %.2f"), Key, Value, Min, Max));
		}
		return FMath::Clamp(Value, Min, Max);
	}

	void LoadFonts()
	{
		const TCHAR* Keys[] = { TEXT("ui_font_regular"), TEXT("ui_font_medium"), TEXT("ui_font_bold"), TEXT("ui_font_numbers") };
		const TCHAR* Defaults[] = {
			TEXT("/Game/Astrosol/UI/Fonts/FF_Barlow_Regular"), TEXT("/Game/Astrosol/UI/Fonts/FF_Barlow_Medium"),
			TEXT("/Game/Astrosol/UI/Fonts/FF_Barlow_SemiBold"), TEXT("/Game/Astrosol/UI/Fonts/FF_IBMPlexMono_Medium") };
		UFont* Font = NewObject<UFont>(GetTransientPackage(), NAME_None, RF_Transient);
		Font->FontCacheType = EFontCacheType::Runtime;
		FCompositeFont& Composite = Font->GetMutableInternalCompositeFont();
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FString Path = AstrosolGameConfig::GetString(Keys[Index], Defaults[Index]);
			FTypefaceEntry Entry{ FName(FaceNames[Index]) };
			if (Path.StartsWith(TEXT("/Game/")) || Path.StartsWith(TEXT("/Engine/")))
			{
				UFontFace* Face = LoadObject<UFontFace>(nullptr, *ObjectPath(Path));
				if (!Face)
				{
					Fail(TEXT("AstrosolUi fonts"), FString::Printf(TEXT("%s: no font face at %s"), Keys[Index], *Path));
					GFont.Reset();
					return;
				}
				Entry.Font = FFontData(Face);
			}
			else
			{
				const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Path);
				if (!IFileManager::Get().FileExists(*File))
				{
					Fail(TEXT("AstrosolUi fonts"), FString::Printf(TEXT("%s: no font file at %s"), Keys[Index], *File));
					GFont.Reset();
					return;
				}
				Entry.Font = FFontData(File, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
			}
			Composite.DefaultTypeface.Fonts.Add(Entry);
		}
		// Symbols Barlow lacks come from the engine font.
		const FSlateFontInfo Engine = FCoreStyle::GetDefaultFontStyle("Regular", 12);
		if (const FCompositeFont* Fallback = Engine.GetCompositeFont())
		{
			Composite.FallbackTypeface.Typeface = Fallback->DefaultTypeface;
		}
		GFont.Reset(Font);
	}

	struct FFade
	{
		TWeakObjectPtr<UWidget> Widget;
		float To = 1.0f;
		float Rate = 1.0f;
	};
	TArray<FFade> GFades;
	FTSTicker::FDelegateHandle GFadeTicker;

	bool TickFades(float Delta)
	{
		for (int32 Index = GFades.Num() - 1; Index >= 0; --Index)
		{
			FFade& Fade = GFades[Index];
			UWidget* Widget = Fade.Widget.Get();
			if (!Widget)
			{
				GFades.RemoveAtSwap(Index);
				continue;
			}
			const float Now = FMath::FInterpConstantTo(Widget->GetRenderOpacity(), Fade.To, FMath::Min(Delta, 0.05f), Fade.Rate);
			Widget->SetRenderOpacity(Now);
			if (FMath::IsNearlyEqual(Now, Fade.To))
			{
				GFades.RemoveAtSwap(Index);
			}
		}
		if (GFades.Num() == 0)
		{
			GFadeTicker.Reset();
			return false;
		}
		return true;
	}

	FString Str(const FJsonObject& Json, const TCHAR* Field, const FString& Fallback = FString())
	{
		FString Out;
		return Json.TryGetStringField(Field, Out) ? Out : Fallback;
	}

	float Number(const FJsonObject& Json, const TCHAR* Field, float Fallback)
	{
		double Out = Fallback;
		Json.TryGetNumberField(Field, Out);
		return static_cast<float>(Out);
	}

	TSharedPtr<FJsonObject> Obj(const FJsonObject& Json, const TCHAR* Field)
	{
		const TSharedPtr<FJsonObject>* Out = nullptr;
		return Json.TryGetObjectField(Field, Out) && Out ? *Out : nullptr;
	}

	const TCHAR* BlockTypes[] = {
		TEXT("grid"), TEXT("equipment"), TEXT("transfer"), TEXT("recipes"), TEXT("queue"), TEXT("details"),
		TEXT("progress"), TEXT("gauge"), TEXT("readout"), TEXT("switch"), TEXT("button"), TEXT("tabs"), TEXT("heading"), TEXT("text") };

	TArray<FAstrosolUiBlock> ReadBlocks(const FJsonObject& Json, const TCHAR* Field, const FString& Where, int32 Depth = 0)
	{
		TArray<FAstrosolUiBlock> Blocks;
		const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
		if (Depth > 3 || !Json.TryGetArrayField(Field, Array) || !Array)
		{
			return Blocks;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Array)
		{
			const TSharedPtr<FJsonObject>* Inner = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(Inner) || !Inner || !Inner->IsValid())
			{
				Fail(TEXT("AstrosolUi blocks"), FString::Printf(TEXT("%s: an entry in '%s' is not an object"), *Where, Field));
				continue;
			}
			const FJsonObject& B = **Inner;
			FAstrosolUiBlock Block;
			Block.Type = Str(B, TEXT("type")).ToLower();
			bool bKnown = false;
			for (const TCHAR* Type : BlockTypes)
			{
				bKnown |= Block.Type == Type;
			}
			if (!bKnown)
			{
				Fail(TEXT("AstrosolUi blocks"), FString::Printf(TEXT("%s: unknown block type '%s'"), *Where, *Block.Type));
				continue;
			}
			Block.Label = Str(B, TEXT("label"));
			Block.Bind = Str(B, TEXT("bind")).ToLower();
			Block.Action = Str(B, TEXT("action")).ToLower();
			Block.Unit = Str(B, TEXT("unit"));
			Block.Region = Str(B, TEXT("region"), TEXT("middle")).ToLower();
			Block.Columns = FMath::Clamp(FMath::RoundToInt(Number(B, TEXT("columns"), 0)), 0, 12);
			Block.MaxRows = FMath::Clamp(FMath::RoundToInt(Number(B, TEXT("max_rows"), 0)), 0, 12);
			Block.Width = FMath::Clamp(Number(B, TEXT("width"), 0), 0.0f, 1200.0f);
			Block.Max = FMath::Max(Number(B, TEXT("max"), 100), KINDA_SMALL_NUMBER);
			const bool bReads = Block.Type == TEXT("progress") || Block.Type == TEXT("gauge") || Block.Type == TEXT("readout") || Block.Type == TEXT("switch");
			if (bReads && !AstrosolUiData::HasValue(Block.Bind))
			{
				Fail(TEXT("AstrosolUi blocks"), FString::Printf(TEXT("%s: %s has unknown bind '%s'"), *Where, *Block.Type, *Block.Bind));
				continue;
			}
			if (Block.Type == TEXT("switch") && Block.Action.IsEmpty())
			{
				Block.Action = Block.Bind;
			}
			if ((Block.Type == TEXT("switch") || Block.Type == TEXT("button")) && !AstrosolUiData::HasAction(Block.Action))
			{
				Fail(TEXT("AstrosolUi blocks"), FString::Printf(TEXT("%s: %s has unknown action '%s'"), *Where, *Block.Type, *Block.Action));
				continue;
			}
			if (Block.Type == TEXT("text") && !Block.Bind.IsEmpty() && !AstrosolUiData::HasText(Block.Bind))
			{
				Fail(TEXT("AstrosolUi blocks"), FString::Printf(TEXT("%s: text has unknown bind '%s'"), *Where, *Block.Bind));
				continue;
			}
			if (Block.Type == TEXT("tabs"))
			{
				const TArray<TSharedPtr<FJsonValue>>* Tabs = nullptr;
				if (B.TryGetArrayField(TEXT("tabs"), Tabs) && Tabs)
				{
					for (const TSharedPtr<FJsonValue>& Tab : *Tabs)
					{
						const TSharedPtr<FJsonObject>* TabObj = nullptr;
						if (Tab.IsValid() && Tab->TryGetObject(TabObj) && TabObj && TabObj->IsValid())
						{
							FAstrosolUiBlock Page;
							Page.Label = Str(**TabObj, TEXT("label"));
							Page.Children = ReadBlocks(**TabObj, TEXT("blocks"), Where, Depth + 1);
							Block.Children.Add(MoveTemp(Page));
						}
					}
				}
			}
			Blocks.Add(MoveTemp(Block));
		}
		return Blocks;
	}

	void ApplyScreen(const FJsonObject& Json, const FString& Where, FAstrosolUiScreen& Screen)
	{
		Screen.Title = Str(Json, TEXT("title"), Screen.Title);
		Screen.Subtitle = Str(Json, TEXT("subtitle"), Screen.Subtitle);
		const FString Accent = Str(Json, TEXT("accent"));
		if (!Accent.IsEmpty() && !AstrosolUi::ParseColor(Accent, Screen.Accent))
		{
			Fail(TEXT("AstrosolUi screen"), FString::Printf(TEXT("%s: accent '%s' is not a #RRGGBB color"), *Where, *Accent));
		}
		if (Json.HasField(TEXT("left"))) Screen.Left = ReadBlocks(Json, TEXT("left"), Where);
		if (Json.HasField(TEXT("middle"))) Screen.Middle = ReadBlocks(Json, TEXT("middle"), Where);
		if (Json.HasField(TEXT("right"))) Screen.Right = ReadBlocks(Json, TEXT("right"), Where);
	}

	FAstrosolUiBlock Simple(const TCHAR* Type, const TCHAR* Bind = TEXT(""))
	{
		FAstrosolUiBlock Block;
		Block.Type = Type;
		Block.Bind = Bind;
		return Block;
	}
}

// ---------------------------------------------------------------- Data

namespace AstrosolUiData
{
	static TMap<FString, TFunction<float(AAstrosolCharacter&)>> GValues;
	static TMap<FString, TFunction<FString(AAstrosolCharacter&)>> GTexts;
	static TMap<FString, TFunction<void(AAstrosolCharacter&)>> GActions;
	static bool bReady = false;

	static void Ensure()
	{
		if (bReady)
		{
			return;
		}
		bReady = true;
		auto Stat = [](const TCHAR* Name, float (UAstrosolSurvivalComponent::*Get)() const)
		{
			GValues.Add(Name, [Get](AAstrosolCharacter& P) { return P.GetSurvival() ? (P.GetSurvival()->*Get)() : 0.0f; });
		};
		Stat(TEXT("suit.health"), &UAstrosolSurvivalComponent::GetHealth);
		Stat(TEXT("suit.hunger"), &UAstrosolSurvivalComponent::GetHunger);
		Stat(TEXT("suit.thirst"), &UAstrosolSurvivalComponent::GetThirst);
		Stat(TEXT("suit.oxygen"), &UAstrosolSurvivalComponent::GetOxygen);
		Stat(TEXT("suit.energy"), &UAstrosolSurvivalComponent::GetSuitEnergy);
		Stat(TEXT("suit.integrity"), &UAstrosolSurvivalComponent::GetSuitIntegrity);
		Stat(TEXT("suit.hydrogen"), &UAstrosolSurvivalComponent::GetHydrogen);
		Stat(TEXT("suit.dose"), &UAstrosolSurvivalComponent::GetRadiationDose);
		Stat(TEXT("suit.rads"), &UAstrosolSurvivalComponent::GetRadsPerSecond);
		Stat(TEXT("suit.core_temp"), &UAstrosolSurvivalComponent::GetCoreTempC);
		Stat(TEXT("world.temp"), &UAstrosolSurvivalComponent::GetExposureTempC);
		Stat(TEXT("world.altitude"), &UAstrosolSurvivalComponent::GetElevationMeters);
		GValues.Add(TEXT("suit.climate"), [](AAstrosolCharacter& P) { return P.GetSurvival() && P.GetSurvival()->IsClimateControlOn() ? 1.0f : 0.0f; });
		GActions.Add(TEXT("suit.climate"), [](AAstrosolCharacter& P) { if (P.GetSurvival()) P.GetSurvival()->SetClimateControl(!P.GetSurvival()->IsClimateControlOn()); });
		GValues.Add(TEXT("suit.flashlight"), [](AAstrosolCharacter& P) { return P.GetFlashlight() && P.GetFlashlight()->IsSwitchedOn() ? 1.0f : 0.0f; });
		GActions.Add(TEXT("suit.flashlight"), [](AAstrosolCharacter& P) { if (P.GetFlashlight()) P.GetFlashlight()->Toggle(); });
		GValues.Add(TEXT("suit.jump_jet"), [](AAstrosolCharacter& P) { return P.GetJumpJet() && P.GetJumpJet()->IsOn() ? 1.0f : 0.0f; });
		GActions.Add(TEXT("suit.jump_jet"), [](AAstrosolCharacter& P) { if (P.GetJumpJet()) P.GetJumpJet()->Toggle(); });
		GValues.Add(TEXT("craft.progress"), [](AAstrosolCharacter& P) { return P.GetInventory() ? P.GetInventory()->GetCraftProgress() * 100.0f : 0.0f; });
		GValues.Add(TEXT("craft.queued"), [](AAstrosolCharacter& P) { return P.GetInventory() ? static_cast<float>(P.GetInventory()->GetCraftQueue().Num()) : 0.0f; });
		GValues.Add(TEXT("power.generation"), [](AAstrosolCharacter& P)
		{
			AAstrosolMachine* Machine = P.GetInventory() ? P.GetInventory()->GetOpenMachine() : nullptr;
			UAstrosolPowerGrid* Grid = UAstrosolPowerGrid::Get(&P);
			return (Machine && Grid) ? Grid->GridGeneration(Machine) : 0.0f;
		});
		GValues.Add(TEXT("power.load"), [](AAstrosolCharacter& P)
		{
			AAstrosolMachine* Machine = P.GetInventory() ? P.GetInventory()->GetOpenMachine() : nullptr;
			UAstrosolPowerGrid* Grid = UAstrosolPowerGrid::Get(&P);
			return (Machine && Grid) ? Grid->GridLoad(Machine) : 0.0f;
		});
		GValues.Add(TEXT("power.storage"), [](AAstrosolCharacter& P)
		{
			AAstrosolMachine* Machine = P.GetInventory() ? P.GetInventory()->GetOpenMachine() : nullptr;
			UAstrosolPowerGrid* Grid = UAstrosolPowerGrid::Get(&P);
			return (Machine && Grid) ? Grid->GridStorage(Machine) : 0.0f;
		});
		GValues.Add(TEXT("power.cables"), [](AAstrosolCharacter& P)
		{
			AAstrosolMachine* Machine = P.GetInventory() ? P.GetInventory()->GetOpenMachine() : nullptr;
			UAstrosolPowerGrid* Grid = UAstrosolPowerGrid::Get(&P);
			return (Machine && Grid) ? static_cast<float>(Grid->GridCables(Machine)) : 0.0f;
		});
		GValues.Add(TEXT("machine.powered"), [](AAstrosolCharacter& P)
		{
			AAstrosolMachine* Machine = P.GetInventory() ? P.GetInventory()->GetOpenMachine() : nullptr;
			UAstrosolPowerGrid* Grid = UAstrosolPowerGrid::Get(&P);
			const bool bGrid = Machine && Grid && Grid->HasSupply(Machine);
			const bool bSuit = Machine && Machine->IsSuitPowerOn();
			return (bGrid || bSuit) ? 1.0f : 0.0f;
		});
		GValues.Add(TEXT("machine.suit_power"), [](AAstrosolCharacter& P)
		{
			AAstrosolMachine* Machine = P.GetInventory() ? P.GetInventory()->GetOpenMachine() : nullptr;
			return (Machine && Machine->IsSuitPowerOn()) ? 1.0f : 0.0f;
		});
		GActions.Add(TEXT("machine.suit_power"), [](AAstrosolCharacter& P)
		{
			AAstrosolMachine* Machine = P.GetInventory() ? P.GetInventory()->GetOpenMachine() : nullptr;
			if (Machine)
			{
				Machine->SetSuitPower(!Machine->IsSuitPowerOn());
			}
		});
		GTexts.Add(TEXT("room.status"), [](AAstrosolCharacter& P)
		{
			AAstrosolMachine* Machine = P.GetInventory() ? P.GetInventory()->GetOpenMachine() : nullptr;
			UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(&P);
			return Rooms ? Rooms->StatusText(Machine) : FString(TEXT("Searching."));
		});
		GTexts.Add(TEXT("room.reason"), [](AAstrosolCharacter& P)
		{
			AAstrosolMachine* Machine = P.GetInventory() ? P.GetInventory()->GetOpenMachine() : nullptr;
			UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(&P);
			return Rooms ? Rooms->ReasonText(Machine) : FString(TEXT("Searching."));
		});
		GValues.Add(TEXT("room.volume"), [](AAstrosolCharacter& P)
		{
			AAstrosolMachine* Machine = P.GetInventory() ? P.GetInventory()->GetOpenMachine() : nullptr;
			UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(&P);
			const FAstrosolRoom* Room = Rooms ? Rooms->FindRoomForMachine(Machine) : nullptr;
			return Room ? Room->VolumeM3 : 0.0f;
		});
		GValues.Add(TEXT("room.oxygen"), [](AAstrosolCharacter& P)
		{
			AAstrosolMachine* Machine = P.GetInventory() ? P.GetInventory()->GetOpenMachine() : nullptr;
			UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(&P);
			const FAstrosolRoom* Room = Rooms ? Rooms->FindRoomForMachine(Machine) : nullptr;
			return Room ? Room->OxygenM3 : 0.0f;
		});
		GValues.Add(TEXT("room.temp"), [](AAstrosolCharacter& P)
		{
			AAstrosolMachine* Machine = P.GetInventory() ? P.GetInventory()->GetOpenMachine() : nullptr;
			UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(&P);
			const FAstrosolRoom* Room = Rooms ? Rooms->FindRoomForMachine(Machine) : nullptr;
			return Room ? Room->TempC : 0.0f;
		});
		GValues.Add(TEXT("room.cells"), [](AAstrosolCharacter& P)
		{
			AAstrosolMachine* Machine = P.GetInventory() ? P.GetInventory()->GetOpenMachine() : nullptr;
			UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(&P);
			const FAstrosolRoom* Room = Rooms ? Rooms->FindRoomForMachine(Machine) : nullptr;
			return Room ? static_cast<float>(Room->CellCount) : 0.0f;
		});
		GActions.Add(TEXT("close"), [](AAstrosolCharacter& P) { P.CloseInventory(); });
		GActions.Add(TEXT("take_all"), [](AAstrosolCharacter& P) { if (P.GetInventory()) P.GetInventory()->MoveAllStacks(EAstrosolStackSide::Container); });
		GActions.Add(TEXT("store_all"), [](AAstrosolCharacter& P) { if (P.GetInventory()) P.GetInventory()->MoveAllStacks(EAstrosolStackSide::Backpack); });
	}

	void RegisterValue(const FString& Name, TFunction<float(AAstrosolCharacter&)> Read) { Ensure(); GValues.Add(Name.ToLower(), MoveTemp(Read)); }
	void RegisterText(const FString& Name, TFunction<FString(AAstrosolCharacter&)> Read) { Ensure(); GTexts.Add(Name.ToLower(), MoveTemp(Read)); }
	void RegisterAction(const FString& Name, TFunction<void(AAstrosolCharacter&)> Run) { Ensure(); GActions.Add(Name.ToLower(), MoveTemp(Run)); }
	bool HasValue(const FString& Name) { Ensure(); return GValues.Contains(Name); }
	bool HasText(const FString& Name) { Ensure(); return GTexts.Contains(Name); }
	bool HasAction(const FString& Name) { Ensure(); return GActions.Contains(Name); }

	bool Read(const FString& Name, AAstrosolCharacter* Player, float& Out)
	{
		Ensure();
		const auto* Fn = GValues.Find(Name);
		if (!Fn || !Player) return false;
		Out = (*Fn)(*Player);
		return true;
	}

	bool ReadText(const FString& Name, AAstrosolCharacter* Player, FString& Out)
	{
		Ensure();
		const auto* Fn = GTexts.Find(Name);
		if (!Fn || !Player) return false;
		Out = (*Fn)(*Player);
		return true;
	}

	bool Run(const FString& Name, AAstrosolCharacter* Player)
	{
		Ensure();
		const auto* Fn = GActions.Find(Name);
		if (!Fn || !Player) return false;
		(*Fn)(*Player);
		return true;
	}
}

// ---------------------------------------------------------------- Theme

namespace AstrosolUi
{
	using namespace AstrosolUiPrivate;

	bool ParseColor(const FString& Text, FLinearColor& Out)
	{
		FString Hex = Text.TrimStartAndEnd();
		Hex.RemoveFromStart(TEXT("#"));
		if (Hex.Len() != 6 && Hex.Len() != 8) return false;
		for (TCHAR C : Hex)
		{
			if (!FChar::IsHexDigit(C)) return false;
		}
		Out = FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
		return true;
	}

	FLinearColor Alpha(FLinearColor Color, float A) { Color.A = A; return Color; }
	FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, float T) { return FMath::Lerp(A, B, T); }

	void ReloadTheme()
	{
		FAstrosolUiTheme& T = GTheme;
		T.Panel = Color(TEXT("ui_panel_color"), TEXT("#2B2E33"));
		T.Raised = Color(TEXT("ui_raised_color"), TEXT("#35393F"));
		T.Slot = Color(TEXT("ui_slot_color"), TEXT("#23262A"));
		T.Line = Color(TEXT("ui_line_color"), TEXT("#4A4F57"));
		T.Text = Color(TEXT("ui_text_color"), TEXT("#F2F4F7"));
		T.Muted = Color(TEXT("ui_muted_color"), TEXT("#A3A9B2"));
		T.Accent = Color(TEXT("ui_accent_color"), TEXT("#4DA3FF"));
		T.Warning = Color(TEXT("ui_warning_color"), TEXT("#F2A33A"));
		T.Danger = Color(TEXT("ui_danger_color"), TEXT("#F0605A"));
		T.TitleSize = Num(TEXT("ui_text_title"), 18, 6, 48);
		T.HeadingSize = Num(TEXT("ui_text_heading"), 12, 6, 48);
		T.BodySize = Num(TEXT("ui_text_body"), 12, 6, 48);
		T.SmallSize = Num(TEXT("ui_text_small"), 10, 6, 48);
		T.NumberSize = Num(TEXT("ui_text_numbers"), 10, 6, 48);
		T.SlotSize = Num(TEXT("ui_slot_px"), 72, 40, 160);
		T.SlotGap = Num(TEXT("ui_slot_gap_px"), 6, 0, 24);
		T.IconShare = Num(TEXT("ui_icon_share"), 0.8f, 0.3f, 1);
		T.Padding = Num(TEXT("ui_padding_px"), 20, 0, 64);
		T.ColumnGap = Num(TEXT("ui_column_gap_px"), 24, 0, 96);
		T.Corner = Num(TEXT("ui_corner_px"), 3, 0, 24);
		T.DetailsWidth = Num(TEXT("ui_details_width_px"), 340, 200, 800);
		T.BodyHeight = Num(TEXT("ui_body_height_px"), 600, 300, 1400);
		T.BottomReserve = Num(TEXT("ui_bottom_reserve_px"), 130, 0, 500);
		T.PanelOpacity = Num(TEXT("ui_panel_opacity"), 0.94f, 0, 1);
		T.HudOpacity = Num(TEXT("ui_hud_opacity"), 0.78f, 0, 1);
		T.GroxOpacity = Num(TEXT("ui_grox_opacity"), 0.4f, 0, 1);
		T.BackdropOpacity = Num(TEXT("ui_backdrop_opacity"), 0.35f, 0, 1);
		T.Blur = Num(TEXT("ui_blur"), 6, 0, 50);
		T.FadeSeconds = Num(TEXT("ui_fade_s"), 0.14f, 0, 2);
		T.HoverSeconds = Num(TEXT("ui_hover_s"), 0.1f, 0, 2);
		LoadFonts();
		GIcons.Reset();
		bThemeLoaded = true;
	}

	const FAstrosolUiTheme& Theme()
	{
		if (!bThemeLoaded) ReloadTheme();
		return GTheme;
	}

	FSlateFontInfo Font(float Size, EAstrosolFont Face, int32 Spacing)
	{
		Theme();
		FSlateFontInfo Info = GFont.IsValid()
			? FSlateFontInfo(GFont.Get(), Size, FName(FaceNames[static_cast<int32>(Face)]))
			: FCoreStyle::GetDefaultFontStyle(Face == EAstrosolFont::Bold ? "Bold" : "Regular", Size);
		Info.LetterSpacing = Spacing;
		return Info;
	}

	FSlateBrush Box(const FLinearColor& Fill, const FLinearColor& Edge, float EdgeWidth, float Radius)
	{
		return FSlateRoundedBoxBrush(Fill, Radius < 0.0f ? Theme().Corner : Radius, Edge, EdgeWidth);
	}

	FSlateBrush PanelBrush(float Opacity)
	{
		return Box(Alpha(Theme().Panel, Opacity), Theme().Line, 1.0f);
	}

	FSlateBrush SlotBrush(bool bSelected, const FLinearColor& Accent, float Opacity)
	{
		const FAstrosolUiTheme& T = Theme();
		return bSelected
			? Box(Alpha(Mix(T.Slot, Accent, 0.14f), Opacity), Accent, 1.5f)
			: Box(Alpha(T.Slot, Opacity), Alpha(T.Line, 0.8f), 1.0f);
	}

	void StyleField(UEditableTextBox* Field, float Size, const FLinearColor& Accent)
	{
		if (!Field) return;
		const FAstrosolUiTheme& T = Theme();
		FEditableTextBoxStyle Style = Field->GetWidgetStyle();
		Style.SetBackgroundImageNormal(Box(T.Slot, T.Line, 1.0f));
		Style.SetBackgroundImageHovered(Box(T.Slot, T.Muted, 1.0f));
		Style.SetBackgroundImageFocused(Box(T.Slot, Accent, 1.0f));
		Style.SetBackgroundImageReadOnly(Box(T.Slot, T.Line, 1.0f));
		Style.SetForegroundColor(FSlateColor(T.Text));
		Style.SetFocusedForegroundColor(FSlateColor(T.Text));
		Style.SetReadOnlyForegroundColor(FSlateColor(T.Muted));
		Style.SetBackgroundColor(FSlateColor(FLinearColor::White));
		Style.SetFont(Font(Size));
		Style.TextStyle.SetColorAndOpacity(FSlateColor(T.Text));
		Style.SetPadding(FMargin(8.0f, 5.0f));
		Field->SetWidgetStyle(Style);
		Field->SetForegroundColor(T.Text);
	}

	void StyleScroll(UScrollBox* Scroll)
	{
		if (!Scroll) return;
		const FAstrosolUiTheme& T = Theme();
		FScrollBoxStyle Style = Scroll->GetWidgetStyle();
		Style.SetTopShadowBrush(FSlateNoResource());
		Style.SetBottomShadowBrush(FSlateNoResource());
		Style.SetLeftShadowBrush(FSlateNoResource());
		Style.SetRightShadowBrush(FSlateNoResource());
		Scroll->SetWidgetStyle(Style);
		FScrollBarStyle Bar = Scroll->GetWidgetBarStyle();
		Bar.SetVerticalBackgroundImage(Box(Alpha(T.Slot, 0.6f)));
		Bar.SetVerticalTopSlotImage(FSlateNoResource());
		Bar.SetVerticalBottomSlotImage(FSlateNoResource());
		Bar.SetNormalThumbImage(Box(T.Line));
		Bar.SetHoveredThumbImage(Box(T.Muted));
		Bar.SetDraggedThumbImage(Box(T.Accent));
		Scroll->SetWidgetBarStyle(Bar);
		Scroll->SetScrollbarThickness(FVector2D(4.0f, 4.0f));
		Scroll->SetScrollbarPadding(FMargin(6.0f, 0.0f, 0.0f, 0.0f));
		Scroll->SetAllowOverscroll(false);
		Scroll->SetAllowRightClickDragScrolling(false);
		Scroll->SetIsFocusable(false);
	}

	UTexture2D* Icon(const FString& Name)
	{
		if (Name.IsEmpty()) return nullptr;
		if (const TWeakObjectPtr<UTexture2D>* Found = GIcons.Find(Name))
		{
			if (Found->IsValid()) return Found->Get();
		}
		const FString Path = Name.StartsWith(TEXT("/")) ? ObjectPath(Name) : ObjectPath(TEXT("/Game/Astrosol/UI/Icons/T_Ui_") + Name);
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *Path);
		if (!Texture)
		{
			Fail(TEXT("AstrosolUi icon"), FString::Printf(TEXT("No interface icon at %s"), *Path));
		}
#if WITH_EDITOR
		if (Texture) Texture->BlockOnAnyAsyncBuild();
#endif
		GIcons.Add(Name, Texture);
		return Texture;
	}

	void SetItemIcon(UImage* Image, EAstrosolItemId Id, float Size)
	{
		if (!Image) return;
		UTexture2D* Texture = Id != EAstrosolItemId::None ? AstrosolLoadItemIcon(Id) : nullptr;
		if (!Texture)
		{
			Image->SetVisibility(ESlateVisibility::Hidden);
			return;
		}
		FSlateBrush Brush;
		Brush.SetResourceObject(Texture);
		Brush.ImageSize = FVector2D(Size, Size);
		Image->SetBrush(Brush);
		Image->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	void FillRecipeIcon(UWidgetTree* Tree, UCanvasPanel* Canvas, EAstrosolRecipeId RecipeId, float Size)
	{
		if (!Tree || !Canvas) return;
		Canvas->ClearChildren();
		const FAstrosolCraftRecipe* Recipe = RecipeId != EAstrosolRecipeId::None ? AstrosolCraft::FindRecipe(RecipeId) : nullptr;
		if (!Recipe) return;
		const int32 Count = Recipe->Outputs.Num();
		const int32 Columns = FMath::Max(1, FMath::CeilToInt(FMath::Sqrt(static_cast<float>(Count))));
		const int32 Rows = FMath::DivideAndRoundUp(Count, Columns);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			float Each = Size;
			FVector2D At = FVector2D::ZeroVector;
			if (Count == 2)
			{
				// Side by side, with the first output in front and a little lower.
				Each = Size * 0.74f;
				const float Travel = Size - Each;
				At = Index == 0 ? FVector2D(0.0f, Travel) : FVector2D(Travel, 0.0f);
			}
			else if (Count > 2)
			{
				Each = Size / Columns;
				const int32 Row = Index / Columns;
				const int32 InRow = FMath::Min(Columns, Count - Row * Columns);
				At = FVector2D((Size - InRow * Each) * 0.5f + (Index % Columns) * Each, (Size - Rows * Each) * 0.5f + Row * Each);
			}
			UImage* Image = Tree->ConstructWidget<UImage>(UImage::StaticClass());
			SetItemIcon(Image, Recipe->Outputs[Index].Id, Each);
			UCanvasPanelSlot* Place = Canvas->AddChildToCanvas(Image);
			Place->SetPosition(At);
			Place->SetSize(FVector2D(Each, Each));
			Place->SetZOrder(Count - Index);
		}
	}

	void Click(const UObject* Context)
	{
		if (UAstrosolSoundBoard* Board = Context ? UAstrosolSoundBoard::Get(Context) : nullptr)
		{
			Board->PlayUiClick();
		}
	}

	void Fade(UWidget* Widget, float To, float Seconds)
	{
		if (!Widget) return;
		GFades.RemoveAll([Widget](const FFade& F) { return F.Widget.Get() == Widget; });
		if (Seconds <= 0.0f || FMath::IsNearlyEqual(Widget->GetRenderOpacity(), To))
		{
			Widget->SetRenderOpacity(To);
			return;
		}
		GFades.Add({ Widget, To, 1.0f / Seconds });
		if (!GFadeTicker.IsValid())
		{
			GFadeTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&TickFades));
		}
	}

	FString TierName(EAstrosolCraftTier Tier)
	{
		static const TCHAR* Names[] = { TEXT("Survival"), TEXT("Basic"), TEXT("Intermediate"), TEXT("Advanced"), TEXT("Ultimate") };
		return Names[FMath::Clamp(static_cast<int32>(Tier), 0, 4)];
	}

	// ------------------------------------------------------------ Content

	void ResetScreens()
	{
		GTemplates.Reset();
		GObjectUi.Reset();
		bThemeLoaded = false;
	}

	void AddTemplate(const FString& Id, const TSharedPtr<FJsonObject>& Json)
	{
		GTemplates.Add(Id.ToLower(), Json);
	}

	void AddObjectUi(FName OwnerKey, const TSharedPtr<FJsonObject>& Json)
	{
		GObjectUi.Add(OwnerKeyOf(OwnerKey), Json);
	}

	bool HasObjectUi(FName OwnerKey)
	{
		return GObjectUi.Contains(OwnerKeyOf(OwnerKey));
	}

	FAstrosolUiScreen Resolve(FName OwnerKey, const FString& FallbackTemplate)
	{
		FAstrosolUiScreen Screen;
		Screen.Accent = Theme().Accent;
		const TSharedPtr<FJsonObject>* Found = GObjectUi.Find(OwnerKeyOf(OwnerKey));
		const TSharedPtr<FJsonObject> Own = Found ? *Found : nullptr;
		const FString Where = OwnerKey.IsNone() ? FallbackTemplate : OwnerKey.ToString();

		bool bShared = true;
		if (Own) Own->TryGetBoolField(TEXT("use_shared"), bShared);
		if (!bShared)
		{
			Screen.CustomWidget = Str(*Own, TEXT("widget"));
			Screen.bCustom = !Screen.CustomWidget.IsEmpty();
			if (Screen.bCustom) return Screen;
			Fail(TEXT("AstrosolUi screen"), FString::Printf(TEXT("%s: use_shared is false but no widget is named"), *Where));
		}

		Screen.Template = (Own ? Str(*Own, TEXT("template"), FallbackTemplate) : FallbackTemplate).ToLower();
		const TSharedPtr<FJsonObject>* Template = GTemplates.Find(Screen.Template);
		if (!Template)
		{
			Fail(TEXT("AstrosolUi screen"), FString::Printf(TEXT("%s: no template assets/content/UI/%s.json"), *Where, *Screen.Template));
			Screen.Template = FallbackTemplate;
			Template = GTemplates.Find(FallbackTemplate);
		}
		if (Template)
		{
			ApplyScreen(**Template, Screen.Template, Screen);
		}
		else
		{
			// Keep the inventory usable when the template files are missing.
			Screen.Left = { Simple(TEXT("equipment")), Simple(TEXT("grid"), TEXT("backpack")) };
			if (FallbackTemplate == TEXT("storage")) Screen.Middle = { Simple(TEXT("grid"), TEXT("container")), Simple(TEXT("transfer")) };
			else Screen.Middle = { Simple(TEXT("recipes")), Simple(TEXT("queue")) };
			Screen.Right = { Simple(TEXT("details")) };
		}
		if (Own)
		{
			if (const TSharedPtr<FJsonObject> Overrides = Obj(*Own, TEXT("overrides")))
			{
				ApplyScreen(*Overrides, Where, Screen);
			}
			for (FAstrosolUiBlock& Block : ReadBlocks(*Own, TEXT("add"), Where))
			{
				TArray<FAstrosolUiBlock>& Into = Block.Region == TEXT("left") ? Screen.Left : (Block.Region == TEXT("right") ? Screen.Right : Screen.Middle);
				Into.Add(MoveTemp(Block));
			}
		}
		return Screen;
	}

	// ------------------------------------------------------------ Layout

	UVerticalBoxSlot* Add(UVerticalBox* Box, UWidget* Child, const FMargin& Pad, bool bFill, EHorizontalAlignment Align)
	{
		UVerticalBoxSlot* S = Box->AddChildToVerticalBox(Child);
		S->SetPadding(Pad);
		S->SetHorizontalAlignment(Align);
		if (bFill) S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		return S;
	}

	UHorizontalBoxSlot* Add(UHorizontalBox* Box, UWidget* Child, const FMargin& Pad, bool bFill, EVerticalAlignment Align)
	{
		UHorizontalBoxSlot* S = Box->AddChildToHorizontalBox(Child);
		S->SetPadding(Pad);
		S->SetVerticalAlignment(Align);
		if (bFill) S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		return S;
	}

	UOverlaySlot* Layer(UOverlay* Box, UWidget* Child, EHorizontalAlignment H, EVerticalAlignment V, const FMargin& Pad)
	{
		UOverlaySlot* S = Box->AddChildToOverlay(Child);
		S->SetHorizontalAlignment(H);
		S->SetVerticalAlignment(V);
		S->SetPadding(Pad);
		return S;
	}

	void SetText(UTextBlock* Label, const FString& Value)
	{
		if (Label && !Label->GetText().ToString().Equals(Value, ESearchCase::CaseSensitive))
		{
			Label->SetText(FText::FromString(Value));
		}
	}

	void Show(UWidget* Widget, bool bShown, ESlateVisibility Shown)
	{
		if (Widget) Widget->SetVisibility(bShown ? Shown : ESlateVisibility::Collapsed);
	}
}

// ---------------------------------------------------------------- Button

UAstrosolUiButton::UAstrosolUiButton(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	InitIsFocusable(false);
	if (!HasAnyFlags(RF_ClassDefaultObject))
	{
		OnClicked.AddDynamic(this, &UAstrosolUiButton::HandlePress);
		OnHovered.AddDynamic(this, &UAstrosolUiButton::HandleHover);
		OnUnhovered.AddDynamic(this, &UAstrosolUiButton::HandleLeave);
	}
}

void UAstrosolUiButton::HandlePress()
{
	AstrosolUi::Click(this);
	// The callback may rebuild the widgets that own this button.
	TFunction<void()> Run = OnPress;
	if (Run) Run();
}

void UAstrosolUiButton::HandleHover()
{
	bOver = true;
	AstrosolUi::Fade(Glow, 1.0f, AstrosolUi::Theme().HoverSeconds);
}

void UAstrosolUiButton::HandleLeave()
{
	bOver = false;
	AstrosolUi::Fade(Glow, 0.0f, AstrosolUi::Theme().HoverSeconds);
}

void UAstrosolUiButton::SetLook(EAstrosolButtonLook InLook, const FLinearColor& InAccent)
{
	if (bStyled && Look == InLook && Accent == InAccent) return;
	bStyled = true;
	Look = InLook;
	Accent = InAccent;
	Apply();
}

void UAstrosolUiButton::Apply()
{
	using namespace AstrosolUi;
	const FAstrosolUiTheme& T = Theme();
	FSlateBrush Normal, Pressed;
	FLinearColor Ink = T.Text;
	FMargin Pad(12.0f, 6.0f);
	switch (Look)
	{
	case EAstrosolButtonLook::Primary:
		Normal = Box(Mix(Accent, FLinearColor::Black, 0.35f), Accent, 1.0f);
		Pressed = Box(Mix(Accent, FLinearColor::Black, 0.55f), Accent, 1.0f);
		Pad = FMargin(16.0f, 8.0f);
		break;
	case EAstrosolButtonLook::Quiet:
		Normal = Box(FLinearColor::Transparent);
		Pressed = Box(Alpha(FLinearColor::White, 0.1f));
		Ink = T.Muted;
		Pad = FMargin(10.0f, 5.0f);
		break;
	case EAstrosolButtonLook::Selected:
		Normal = Box(Mix(T.Slot, Accent, 0.16f), Accent, 1.0f);
		Pressed = Normal;
		Pad = FMargin(10.0f, 5.0f);
		break;
	case EAstrosolButtonLook::TileSelected:
		Normal = SlotBrush(true, Accent);
		Pressed = Normal;
		Pad = FMargin(0.0f);
		break;
	case EAstrosolButtonLook::Tile:
		Normal = SlotBrush(false, Accent);
		Pressed = SlotBrush(true, Accent);
		Pad = FMargin(0.0f);
		break;
	default:
		Normal = Box(T.Raised, T.Line, 1.0f);
		Pressed = Box(T.Slot, Accent, 1.0f);
		break;
	}
	FButtonStyle Style = GetStyle();
	Style.SetNormal(Normal);
	Style.SetHovered(Glow ? Normal : Box(Mix(T.Raised, FLinearColor::White, 0.06f), Accent, 1.0f));
	Style.SetPressed(Pressed);
	Style.SetDisabled(Box(Alpha(T.Slot, 0.6f), Alpha(T.Line, 0.5f), 1.0f));
	Style.SetNormalPadding(Pad);
	Style.SetPressedPadding(Pad);
	SetStyle(Style);
	if (Label) Label->SetColorAndOpacity(FSlateColor(Ink));
}

void UAstrosolUiCustomScreen::CloseScreen()
{
	if (AAstrosolCharacter* Player = Cast<AAstrosolCharacter>(GetOwningPlayerPawn()))
	{
		Player->CloseInventory();
	}
}

// ---------------------------------------------------------------- Kit

UTextBlock* FAstrosolUiKit::Text(const FString& Value, float Size, const FLinearColor& Color, EAstrosolFont Face) const
{
	UTextBlock* Label = Make<UTextBlock>();
	Label->SetText(FText::FromString(Value));
	Label->SetColorAndOpacity(FSlateColor(Color));
	Label->SetFont(AstrosolUi::Font(Size, Face));
	return Label;
}

UTextBlock* FAstrosolUiKit::Heading(const FString& Value) const
{
	const FAstrosolUiTheme& T = AstrosolUi::Theme();
	UTextBlock* Label = Text(Value.ToUpper(), T.HeadingSize, T.Muted);
	Label->SetFont(AstrosolUi::Font(T.HeadingSize, EAstrosolFont::Bold, 80));
	return Label;
}

UTextBlock* FAstrosolUiKit::Body(const FString& Value) const { return Text(Value, AstrosolUi::Theme().BodySize, AstrosolUi::Theme().Text); }
UTextBlock* FAstrosolUiKit::Note(const FString& Value) const { return Text(Value, AstrosolUi::Theme().SmallSize, AstrosolUi::Theme().Muted); }
UTextBlock* FAstrosolUiKit::Number(const FString& Value) const { return Text(Value, AstrosolUi::Theme().NumberSize, AstrosolUi::Theme().Text, EAstrosolFont::Numbers); }

UBorder* FAstrosolUiKit::Panel(UWidget* Content, const FSlateBrush& Brush, const FMargin& Pad) const
{
	UBorder* Border = Make<UBorder>();
	Border->SetBrush(Brush);
	Border->SetPadding(Pad);
	if (Content) Border->SetContent(Content);
	return Border;
}

UWidget* FAstrosolUiKit::Frame(UWidget* Content, const FMargin& Pad) const
{
	const FAstrosolUiTheme& T = AstrosolUi::Theme();
	UBorder* Border = Panel(Content, AstrosolUi::PanelBrush(T.PanelOpacity), Pad);
	if (T.Blur <= 0.0f) return Border;
	UBackgroundBlur* Blur = Make<UBackgroundBlur>();
	Blur->SetBlurStrength(T.Blur);
	Blur->SetCornerRadius(FVector4(T.Corner, T.Corner, T.Corner, T.Corner));
	Blur->SetApplyAlphaToBlur(true);
	Blur->SetPadding(FMargin(0.0f));
	Blur->SetHorizontalAlignment(HAlign_Fill);
	Blur->SetVerticalAlignment(VAlign_Fill);
	Blur->SetContent(Border);
	return Blur;
}

USizeBox* FAstrosolUiKit::Sized(UWidget* Content, float Width, float Height) const
{
	USizeBox* Size = Make<USizeBox>();
	if (Width > 0.0f) Size->SetWidthOverride(Width);
	if (Height > 0.0f) Size->SetHeightOverride(Height);
	if (Content) Size->SetContent(Content);
	return Size;
}

UWidget* FAstrosolUiKit::Divider(bool bVertical) const
{
	UImage* Line = Make<UImage>();
	Line->SetColorAndOpacity(AstrosolUi::Alpha(AstrosolUi::Theme().Line, 0.7f));
	Line->SetDesiredSizeOverride(FVector2D(1.0f, 1.0f));
	return bVertical ? Sized(Line, 1.0f) : Sized(Line, 0.0f, 1.0f);
}

UImage* FAstrosolUiKit::Glyph(const FString& Name, float Size, const FLinearColor& Color) const
{
	UImage* Image = Make<UImage>();
	FSlateBrush Brush;
	UTexture2D* Texture = AstrosolUi::Icon(Name);
	Brush.SetResourceObject(Texture);
	Brush.ImageSize = FVector2D(Size, Size);
	Image->SetBrush(Brush);
	Image->SetColorAndOpacity(Color);
	Image->SetVisibility(Texture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	return Image;
}

UWidget* FAstrosolUiKit::ItemIcon(EAstrosolItemId Id, float Size) const
{
	UImage* Image = Make<UImage>();
	AstrosolUi::SetItemIcon(Image, Id, Size);
	return Sized(Image, Size, Size);
}

UAstrosolUiButton* FAstrosolUiKit::Button(const FString& Label, EAstrosolButtonLook Look, TFunction<void()> OnPress, const FString& GlyphName) const
{
	const FAstrosolUiTheme& T = AstrosolUi::Theme();
	UAstrosolUiButton* B = Make<UAstrosolUiButton>();
	B->OnPress = MoveTemp(OnPress);
	UHorizontalBox* Row = Make<UHorizontalBox>();
	if (!GlyphName.IsEmpty())
	{
		AstrosolUi::Add(Row, Glyph(GlyphName, 16.0f, Look == EAstrosolButtonLook::Normal ? Accent : T.Text), FMargin(0, 0, Label.IsEmpty() ? 0.0f : 8.0f, 0));
	}
	if (!Label.IsEmpty())
	{
		UTextBlock* Ink = Text(Label, T.BodySize, T.Text, EAstrosolFont::Medium);
		B->SetLabel(Ink);
		AstrosolUi::Add(Row, Ink);
	}
	B->SetLook(Look, Accent);
	if (UButtonSlot* S = Cast<UButtonSlot>(B->SetContent(Row)))
	{
		S->SetPadding(FMargin(0.0f));
		S->SetHorizontalAlignment(HAlign_Center);
		S->SetVerticalAlignment(VAlign_Center);
	}
	return B;
}

UAstrosolUiButton* FAstrosolUiKit::Tile(UWidget* Content, TFunction<void()> OnPress, const FMargin& Pad) const
{
	UAstrosolUiButton* B = Make<UAstrosolUiButton>();
	B->OnPress = MoveTemp(OnPress);
	UOverlay* Stack = Make<UOverlay>();
	UBorder* Glow = Panel(nullptr, AstrosolUi::Box(AstrosolUi::Alpha(Accent, 0.16f)), FMargin(0.0f));
	Glow->SetVisibility(ESlateVisibility::HitTestInvisible);
	Glow->SetRenderOpacity(0.0f);
	AstrosolUi::Layer(Stack, Glow);
	AstrosolUi::Layer(Stack, Content, HAlign_Fill, VAlign_Fill, Pad);
	B->SetGlow(Glow);
	B->SetLook(EAstrosolButtonLook::Tile, Accent);
	if (UButtonSlot* S = Cast<UButtonSlot>(B->SetContent(Stack)))
	{
		S->SetPadding(FMargin(0.0f));
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Fill);
	}
	return B;
}

UProgressBar* FAstrosolUiKit::Bar(const FLinearColor& Fill) const
{
	UProgressBar* B = Make<UProgressBar>();
	FProgressBarStyle Style;
	Style.SetBackgroundImage(AstrosolUi::Box(AstrosolUi::Theme().Slot, FLinearColor::Transparent, 0.0f, 1.0f));
	Style.SetFillImage(AstrosolUi::Box(FLinearColor::White, FLinearColor::Transparent, 0.0f, 1.0f));
	Style.SetMarqueeImage(FSlateNoResource());
	Style.SetEnableFillAnimation(false);
	B->SetWidgetStyle(Style);
	B->SetFillColorAndOpacity(Fill);
	B->SetBorderPadding(FVector2D::ZeroVector);
	B->SetPercent(0.0f);
	return B;
}

UScrollBox* FAstrosolUiKit::Scroll(UWidget* Content) const
{
	UScrollBox* S = Make<UScrollBox>();
	AstrosolUi::StyleScroll(S);
	if (Content) S->AddChild(Content);
	return S;
}

UHorizontalBox* FAstrosolUiKit::HeaderRow(const FString& Title, UTextBlock*& OutValue) const
{
	UHorizontalBox* Row = Make<UHorizontalBox>();
	AstrosolUi::Add(Row, Heading(Title), FMargin(0.0f), true);
	OutValue = Number(TEXT(""));
	OutValue->SetColorAndOpacity(FSlateColor(AstrosolUi::Theme().Muted));
	AstrosolUi::Add(Row, OutValue);
	return Row;
}
