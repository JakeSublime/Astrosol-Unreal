// Input and click-to-carry stack controls of UAstrosolInventoryWidget.

#include "AstrosolInventoryWidget.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolHudWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "Styling/SlateTypes.h"

namespace AstrosolTransferUi
{
	constexpr int32 ConverterIndex = 1;

	bool IsUnder(const UWidget* Widget, const FVector2D& At)
	{
		return Widget && Widget->IsVisible() && Widget->GetCachedGeometry().IsUnderLocation(At);
	}

	/** False for slots that cannot give or take a stack. */
	bool SideOf(EAstrosolSlotKind Kind, int32 Index, EAstrosolStackSide& OutSide)
	{
		switch (Kind)
		{
		case EAstrosolSlotKind::Backpack:
			OutSide = EAstrosolStackSide::Backpack;
			return true;
		case EAstrosolSlotKind::Container:
			OutSide = EAstrosolStackSide::Container;
			return true;
		case EAstrosolSlotKind::Equipment:
			OutSide = EAstrosolStackSide::Converter;
			return Index == ConverterIndex;
		default:
			return false;
		}
	}

	EAstrosolStackSide OtherSide(EAstrosolStackSide Side)
	{
		return Side == EAstrosolStackSide::Backpack ? EAstrosolStackSide::Container : EAstrosolStackSide::Backpack;
	}

	class FListener : public IInputProcessor
	{
	public:
		explicit FListener(UAstrosolInventoryWidget* InWidget) : Widget(InWidget) {}

		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

		virtual bool HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
		{
			if (UAstrosolInventoryWidget* Target = Widget.Get())
			{
				Target->HandlePointerMove(MouseEvent.GetScreenSpacePosition());
			}
			return false;
		}

		virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
		{
			UAstrosolInventoryWidget* Target = Widget.Get();
			return Target && Target->HandlePointerDown(MouseEvent.GetEffectingButton(), MouseEvent.GetScreenSpacePosition(), MouseEvent.GetModifierKeys());
		}

		// Fast repeated clicks arrive as double clicks and must still count.
		virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
		{
			return HandleMouseButtonDownEvent(SlateApp, MouseEvent);
		}

		virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& SlateApp, const FPointerEvent& InWheelEvent, const FPointerEvent* InGestureEvent) override
		{
			UAstrosolInventoryWidget* Target = Widget.Get();
			if (!Target || InGestureEvent || InWheelEvent.GetWheelDelta() == 0.0f) return false;
			return Target->HandleWheel(InWheelEvent.GetWheelDelta() > 0.0f ? EKeys::MouseScrollUp : EKeys::MouseScrollDown, InWheelEvent.GetScreenSpacePosition());
		}

		virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
		{
			UAstrosolInventoryWidget* Target = Widget.Get();
			return Target && Target->HandleKeyDown(InKeyEvent.GetKey(), InKeyEvent.IsRepeat(), InKeyEvent.GetModifierKeys());
		}

		virtual bool HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
		{
			UAstrosolInventoryWidget* Target = Widget.Get();
			return Target && Target->HandleKeyUp(InKeyEvent.GetKey());
		}

		virtual const TCHAR* GetDebugName() const override { return TEXT("AstrosolInventory"); }

	private:
		TWeakObjectPtr<UAstrosolInventoryWidget> Widget;
	};
}

UAstrosolInventoryComponent* UAstrosolInventoryWidget::GetInventory() const
{
	const AAstrosolCharacter* Character = OwnerCharacter.Get();
	return Character ? Character->GetInventory() : nullptr;
}

void UAstrosolInventoryWidget::StartListening()
{
	bQuickHeld = false;
	BuildScreen();
	SetRenderOpacity(0.0f);
	AstrosolUi::Fade(this, 1.0f, AstrosolUi::Theme().FadeSeconds);
	if (!Listener && FSlateApplication::IsInitialized())
	{
		Listener = MakeShared<AstrosolTransferUi::FListener>(this);
		if (!FSlateApplication::Get().RegisterInputPreProcessor(Listener))
		{
			Listener.Reset();
			AstrosolLogFailure(
				TEXT("AstrosolInventory input"),
				TEXT("UAstrosolInventoryWidget::StartListening"),
				TEXT("Could not listen for inventory clicks"));
		}
	}
}

void UAstrosolInventoryWidget::ReleaseListener()
{
	if (Listener && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(Listener);
	}
	Listener.Reset();
}

void UAstrosolInventoryWidget::StopListening()
{
	// The listener stays registered, because closing can happen inside one of its calls.
	// It ignores input while the screen is closed.
	bQuickHeld = false;
	HideActionMenu();
	LeaveSearch();
	if (CustomScreen)
	{
		CustomScreen->ScreenClosed();
		CustomScreen->RemoveFromParent();
		CustomScreen = nullptr;
	}
	if (UAstrosolInventoryComponent* Inventory = GetInventory())
	{
		Inventory->ReturnHeld();
	}
	RefreshHeld();
}

bool UAstrosolInventoryWidget::IsListening() const
{
	const AAstrosolCharacter* Character = OwnerCharacter.Get();
	return Character && Character->IsInventoryOpen() && !Character->IsCheatMenuOpen() && GetInventory() && RootCanvas;
}

bool UAstrosolInventoryWidget::IsQuickDown(const FModifierKeysState& Modifiers) const
{
	const FKey& Key = Settings.QuickKey;
	if (Key == EKeys::LeftShift || Key == EKeys::RightShift) return Modifiers.IsShiftDown();
	if (Key == EKeys::LeftControl || Key == EKeys::RightControl) return Modifiers.IsControlDown();
	if (Key == EKeys::LeftAlt || Key == EKeys::RightAlt) return Modifiers.IsAltDown();
	return bQuickHeld;
}

void UAstrosolInventoryWidget::HandlePointerMove(const FVector2D& ScreenPosition)
{
	const UAstrosolInventoryComponent* Inventory = GetInventory();
	if (!Inventory || !Inventory->IsHolding())
	{
		return;
	}
	if (UAstrosolHudWidget* Hud = OwnerCharacter->GetHudWidget())
	{
		Hud->MoveHeldStack(ScreenPosition);
	}
}

bool UAstrosolInventoryWidget::HandleKeyDown(const FKey& Key, bool bRepeat, const FModifierKeysState& Modifiers)
{
	if (!IsListening())
	{
		return false;
	}
	const bool bBack = Key == EKeys::Escape || Key == Settings.PauseKey;
	if (IsTyping())
	{
		// Typing owns every other key, so letters never reach play binds.
		if (Key == EKeys::Escape || Key == EKeys::Tab || Key == Settings.CloseKey || Key == EKeys::Enter)
		{
			if (!bRepeat) LeaveSearch();
			return true;
		}
		return false;
	}
	if (Key == Settings.QuickKey)
	{
		bQuickHeld = true;
	}
	if (Key == Settings.CloseKey || bBack || (bTransfer && Settings.bCloseOnInteract && Key == Settings.InteractKey))
	{
		if (!bRepeat)
		{
			OwnerCharacter->CloseInventory();
		}
		return true;
	}
	if (Key == Settings.QuickKey)
	{
		return true;
	}
	if (CustomScreen)
	{
		return false;
	}
	if (Key == Settings.SearchKey && SearchField)
	{
		if (!bRepeat) SearchField->SetKeyboardFocus();
		return true;
	}
	if (Key == Settings.ScrollUpKey || Key == Settings.ScrollDownKey)
	{
		HandleWheel(Key, FSlateApplication::Get().GetCursorPos());
		return true;
	}
	if (Key == Settings.PickKey || Key == Settings.SplitKey || Key == Settings.MenuKey || Key == Settings.ClearHotbarKey)
	{
		if (!bRepeat) HandleStackKey(Key, FSlateApplication::Get().GetCursorPos(), IsQuickDown(Modifiers));
		return true;
	}
	return false;
}

bool UAstrosolInventoryWidget::HandleWheel(const FKey& Key, const FVector2D& ScreenPosition)
{
	if (!IsListening() || CustomScreen)
	{
		return false;
	}
	if (Key == EKeys::MouseScrollUp || Key == EKeys::MouseScrollDown)
	{
		// The default wheel goes straight to the list under the cursor.
		if (Key == Settings.ScrollUpKey || Key == Settings.ScrollDownKey) return false;
		return true;
	}
	for (UScrollBox* Scroll : Scrolls)
	{
		if (!IsValid(Scroll)) continue;
		if (AstrosolTransferUi::IsUnder(Scroll, ScreenPosition))
		{
			const float Step = AstrosolUi::Theme().SlotSize * (Key == Settings.ScrollUpKey ? -1.0f : 1.0f);
			Scroll->SetScrollOffset(FMath::Clamp(Scroll->GetScrollOffset() + Step, 0.0f, Scroll->GetScrollOffsetOfEnd()));
			break;
		}
	}
	return true;
}

bool UAstrosolInventoryWidget::HandleKeyUp(const FKey& Key)
{
	if (Key == Settings.QuickKey)
	{
		bQuickHeld = false;
	}
	return false;
}

bool UAstrosolInventoryWidget::HandlePointerDown(const FKey& Key, const FVector2D& ScreenPosition, const FModifierKeysState& Modifiers)
{
	if (!IsListening() || !RootCanvas->GetCachedGeometry().IsUnderLocation(ScreenPosition))
	{
		return false;
	}
	if (IsTyping() && !AstrosolTransferUi::IsUnder(SearchField, ScreenPosition))
	{
		LeaveSearch();
	}
	if (Key == Settings.QuickKey)
	{
		bQuickHeld = true;
		return false;
	}
	if (CustomScreen)
	{
		return false;
	}
	return HandleStackKey(Key, ScreenPosition, IsQuickDown(Modifiers));
}

UAstrosolItemSlotWidget* UAstrosolInventoryWidget::FindSlotAt(const FVector2D& ScreenPosition) const
{
	using AstrosolTransferUi::IsUnder;
	for (const FGrid& Grid : Grids)
	{
		if (Grid.Clip && !IsUnder(Grid.Clip, ScreenPosition))
		{
			continue;
		}
		for (UAstrosolItemSlotWidget* Cell : Grid.Cells)
		{
			if (IsUnder(Cell, ScreenPosition))
			{
				return Cell;
			}
		}
	}
	return nullptr;
}

bool UAstrosolInventoryWidget::HandleStackKey(const FKey& Key, const FVector2D& ScreenPosition, bool bQuick)
{
	using namespace AstrosolTransferUi;
	UAstrosolInventoryComponent* Inventory = GetInventory();
	if (IsUnder(ActionMenu, ScreenPosition))
	{
		return false;
	}
	const bool bPick = Key == Settings.PickKey;
	const bool bSplit = Key == Settings.SplitKey;
	const bool bMenu = Key == Settings.MenuKey;
	const bool bClear = Key == Settings.ClearHotbarKey;
	if (!bPick && !bSplit && !bMenu && !bClear)
	{
		return false;
	}
	const bool bMenuWasOpen = ActionMenu && ActionMenu->IsVisible();
	HideActionMenu();

	UAstrosolHudWidget* Hud = OwnerCharacter->GetHudWidget();
	const int32 HotbarIndex = Hud ? Hud->HotbarIndexAtScreenPosition(ScreenPosition) : INDEX_NONE;
	if (HotbarIndex != INDEX_NONE)
	{
		if (Inventory->IsHolding() && (bPick || bSplit))
		{
			const bool bAssigned = Inventory->AssignHeldToHotbar(HotbarIndex, true);
			AfterStackChange(bAssigned ? EAstrosolStackResult::Done : EAstrosolStackResult::Full, EAstrosolStackSide::Backpack);
		}
		else if (bClear && !Inventory->IsHolding())
		{
			Inventory->ClearHotbarSlot(HotbarIndex);
			AfterStackChange(EAstrosolStackResult::Done, EAstrosolStackSide::Backpack);
		}
		return true;
	}

	if (!bPick && !bSplit && !bMenu)
	{
		return false;
	}
	if (const UAstrosolItemSlotWidget* Cell = FindSlotAt(ScreenPosition))
	{
		if (!bMenuWasOpen || bMenu)
		{
			HandleSlotKey(Key, Cell->GetSlotKind(), Cell->GetSlotIndex(), ScreenPosition, bQuick);
		}
		return true;
	}

	const bool bInside = IsUnder(FrameRoot, ScreenPosition);
	if (!bInside && Inventory->IsHolding() && (bPick || bSplit))
	{
		if (Settings.bReturnOnOutsideClick)
		{
			Inventory->ReturnHeld();
			AfterStackChange(EAstrosolStackResult::Done, EAstrosolStackSide::Backpack);
		}
		return true;
	}
	return false;
}

void UAstrosolInventoryWidget::HandleSlotKey(const FKey& Key, EAstrosolSlotKind Kind, int32 Index, const FVector2D& ScreenPosition, bool bQuick)
{
	using namespace AstrosolTransferUi;
	UAstrosolInventoryComponent* Inventory = GetInventory();
	EAstrosolStackSide Side = EAstrosolStackSide::Backpack;
	const EAstrosolItemId Clicked = ItemIdForSlot(Kind, Index);
	if (!SideOf(Kind, Index, Side))
	{
		PinnedItem = Clicked;
		PinnedIndex = INDEX_NONE;
		RefreshDetails();
		return;
	}
	const bool bGrid = Side != EAstrosolStackSide::Converter;
	const int32 Count = Inventory->GetStack(Side, Index).Count;
	EAstrosolStackResult Result = EAstrosolStackResult::Nothing;
	EAstrosolStackSide Target = Side;

	if (Key == Settings.MenuKey)
	{
		if (!Inventory->IsHolding() && bGrid && Inventory->CanUseStack(Side, Index)
			&& (Side == EAstrosolStackSide::Backpack || Settings.bUseFromContainer))
		{
			ShowActionMenu(Side, Index, ScreenPosition);
		}
		return;
	}

	if (!Inventory->IsHolding() && Clicked != EAstrosolItemId::None)
	{
		// The details panel keeps the last item clicked.
		PinnedItem = Clicked;
		PinnedSide = Side;
		PinnedIndex = bGrid ? Index : INDEX_NONE;
	}
	if (Inventory->IsHolding())
	{
		if (Key == Settings.PickKey)
		{
			Result = Inventory->PlaceHeld(Side, Index, Inventory->GetHeld().Count, Settings.bSwapOnPlace);
			if (Result == EAstrosolStackResult::Nothing && bGrid && !AstrosolStacks::CanAdd(
				Side == EAstrosolStackSide::Backpack ? Inventory->GetBackpack() : Inventory->GetOpenContainer()->GetSlots(),
				Inventory->GetHeld().Id))
			{
				Result = EAstrosolStackResult::Full;
			}
		}
		else
		{
			// One step never swaps, even when it is the last item held.
			const FAstrosolItemStack There = Inventory->GetStack(Side, Index);
			if (!bGrid || There.IsEmpty() || There.Id == Inventory->GetHeld().Id)
			{
				Result = Inventory->PlaceHeld(Side, Index, Settings.PlaceStep, false);
			}
		}
	}
	else if (Key == Settings.PickKey)
	{
		if (bQuick && bTransfer && bGrid)
		{
			Result = Inventory->QuickMove(Side, Index);
			Target = OtherSide(Side);
		}
		else
		{
			Inventory->PickUp(Side, Index, Count);
			if (Inventory->IsHolding()) PinnedIndex = INDEX_NONE;
		}
	}
	else
	{
		Inventory->PickUp(Side, Index, Settings.SplitCount(Count));
		if (Inventory->IsHolding()) PinnedIndex = INDEX_NONE;
	}
	if (Result == EAstrosolStackResult::Done && bGrid && Target == Side)
	{
		PinnedItem = Inventory->GetStack(Side, Index).Id;
		PinnedSide = Side;
		PinnedIndex = PinnedItem != EAstrosolItemId::None ? Index : INDEX_NONE;
	}
	AfterStackChange(Result, Target);
}

void UAstrosolInventoryWidget::AfterStackChange(EAstrosolStackResult Result, EAstrosolStackSide Target)
{
	if (StatusText)
	{
		FString Status;
		if (Result == EAstrosolStackResult::Full)
		{
			Status = Target == EAstrosolStackSide::Container ? TEXT("No room in storage") : TEXT("Backpack is full");
		}
		StatusText->SetText(FText::FromString(Status));
	}
	RefreshInventory();
	RefreshHeld();
	if (UAstrosolHudWidget* Hud = OwnerCharacter ? OwnerCharacter->GetHudWidget() : nullptr)
	{
		Hud->RefreshHud();
	}
}

void UAstrosolInventoryWidget::RefreshHeld()
{
	UAstrosolHudWidget* Hud = OwnerCharacter ? OwnerCharacter->GetHudWidget() : nullptr;
	const UAstrosolInventoryComponent* Inventory = GetInventory();
	if (!Hud || !Inventory)
	{
		return;
	}
	const FAstrosolItemStack& Held = Inventory->GetHeld();
	float Size = 0.0f;
	if (Inventory->IsHolding())
	{
		const UAstrosolItemSlotWidget* Sample = Grids.Num() > 0 && Grids[0].Cells.Num() > 0 ? Grids[0].Cells[0] : nullptr;
		Size = AstrosolUi::Theme().IconSize() * Settings.HeldIconScale;
		if (Sample)
		{
			// The container screen shrinks to fit small windows, and the HUD does not.
			const float SlotScale = Sample->GetCachedGeometry().GetAccumulatedLayoutTransform().GetScale();
			const float HudScale = Hud->GetCachedGeometry().GetAccumulatedLayoutTransform().GetScale();
			if (SlotScale > KINDA_SMALL_NUMBER && HudScale > KINDA_SMALL_NUMBER)
			{
				Size *= SlotScale / HudScale;
			}
		}
	}
	Hud->SetHeldStack(Held.Id, Held.Count, Size, Settings.HeldOpacity);
	if (Inventory->IsHolding() && FSlateApplication::IsInitialized())
	{
		Hud->MoveHeldStack(FSlateApplication::Get().GetCursorPos());
	}
}

void UAstrosolInventoryWidget::HandleSlotHover(EAstrosolSlotKind Kind, int32 Index)
{
	HoverKind = Kind;
	HoverIndex = Index;
	RefreshDetails();
}

void UAstrosolInventoryWidget::HandleSlotUnhover(EAstrosolSlotKind Kind, int32 Index)
{
	if (HoverKind == Kind && HoverIndex == Index)
	{
		HoverIndex = INDEX_NONE;
		RefreshDetails();
	}
}

int32 UAstrosolInventoryWidget::GetHoveredBackpackIndex() const
{
	if (!FSlateApplication::IsInitialized() || IsTyping())
	{
		return INDEX_NONE;
	}
	const UAstrosolItemSlotWidget* Under = FindSlotAt(FSlateApplication::Get().GetCursorPos());
	return Under && Under->GetSlotKind() == EAstrosolSlotKind::Backpack ? Under->GetSlotIndex() : INDEX_NONE;
}

void UAstrosolInventoryWidget::MoveAll(EAstrosolStackSide From)
{
	HideActionMenu();
	if (UAstrosolInventoryComponent* Inventory = GetInventory())
	{
		const int32 Left = Inventory->MoveAllStacks(From);
		AfterStackChange(Left > 0 ? EAstrosolStackResult::Full : EAstrosolStackResult::Done, AstrosolTransferUi::OtherSide(From));
	}
}

FString UAstrosolInventoryWidget::HintText() const
{
	using S = FAstrosolInventorySettings;
	const FString Pick = S::KeyLabel(Settings.PickKey);
	TArray<FString> Hints;
	Hints.Add(Pick + TEXT("  Pick up / place"));
	Hints.Add(FString::Printf(TEXT("%s  Split / place %d"), *S::KeyLabel(Settings.SplitKey), Settings.PlaceStep));
	if (bTransfer) Hints.Add(FString::Printf(TEXT("%s+%s  Move across"), *S::KeyLabel(Settings.QuickKey), *Pick));
	Hints.Add(S::KeyLabel(Settings.MenuKey) + TEXT("  Use menu"));
	if (!bTransfer) Hints.Add(FString::Printf(TEXT("1-9  Assign hotbar      %s  Clear hotbar"), *S::KeyLabel(Settings.ClearHotbarKey)));
	if (SearchField) Hints.Add(S::KeyLabel(Settings.SearchKey) + TEXT("  Search"));
	if (QueueBar) Hints.Add(TEXT("Click queued craft  Cancel"));
	Hints.Add(S::KeyLabel(Settings.CloseKey) + TEXT("  Close"));
	return FString::Join(Hints, TEXT("      "));
}
