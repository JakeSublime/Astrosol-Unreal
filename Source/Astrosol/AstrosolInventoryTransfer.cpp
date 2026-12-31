// Click-to-carry stack controls and the side-by-side container screen of UAstrosolInventoryWidget.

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
	const FLinearColor Panel(0.03f, 0.035f, 0.04f, 0.96f);
	const FLinearColor Text(0.86f, 0.88f, 0.86f, 1.0f);
	const FLinearColor Muted(0.58f, 0.60f, 0.58f, 1.0f);
	const FLinearColor Warn(0.95f, 0.42f, 0.30f, 1.0f);
	constexpr int32 ConverterIndex = 1;
	constexpr float IconShare = 0.82f;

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
	HoveredBackpackIndex = INDEX_NONE;
	ShowInventory();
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
	if (Key == Settings.QuickKey)
	{
		bQuickHeld = true;
	}
	// A focused button would otherwise swallow these keys.
	if (Key == Settings.CloseKey || Key == EKeys::Escape || (bTransfer && Settings.bCloseOnInteract && Key == Settings.InteractKey))
	{
		if (!bRepeat)
		{
			HandleCloseInventory();
		}
		return true;
	}
	if (Key == Settings.PickKey || Key == Settings.SplitKey || Key == Settings.MenuKey || Key == Settings.ClearHotbarKey)
	{
		return bRepeat || HandleStackKey(Key, FSlateApplication::Get().GetCursorPos(), IsQuickDown(Modifiers));
	}
	return false;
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
	if (Key == Settings.QuickKey)
	{
		bQuickHeld = true;
		return false;
	}
	return HandleStackKey(Key, ScreenPosition, IsQuickDown(Modifiers));
}

UAstrosolItemSlotWidget* UAstrosolInventoryWidget::FindSlotAt(const FVector2D& ScreenPosition) const
{
	using AstrosolTransferUi::IsUnder;
	auto Search = [&ScreenPosition](const TArray<TObjectPtr<UAstrosolItemSlotWidget>>& Group) -> UAstrosolItemSlotWidget*
	{
		for (UAstrosolItemSlotWidget* Cell : Group)
		{
			if (IsUnder(Cell, ScreenPosition))
			{
				return Cell;
			}
		}
		return nullptr;
	};
	if (bShowingCrafting)
	{
		return nullptr;
	}
	if (!bTransfer)
	{
		UAstrosolItemSlotWidget* Found = Search(BackpackSlots);
		return Found ? Found : Search(EquipSlots);
	}
	if (UAstrosolItemSlotWidget* Found = Search(TransferBackpackSlots))
	{
		return Found;
	}
	if (UAstrosolItemSlotWidget* Found = Search(TransferEquipSlots))
	{
		return Found;
	}
	return IsUnder(ContainerScroll, ScreenPosition) ? Search(ContainerSlots) : nullptr;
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

	const bool bInside = bTransfer
		? IsUnder(TransferLeft, ScreenPosition) || IsUnder(TransferRight, ScreenPosition) || IsUnder(TransferMiddle, ScreenPosition)
		: IsUnder(CardRoot, ScreenPosition);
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
	if (!SideOf(Kind, Index, Side))
	{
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
		}
	}
	else
	{
		Inventory->PickUp(Side, Index, Settings.SplitCount(Count));
	}
	AfterStackChange(Result, Target);
}

void UAstrosolInventoryWidget::AfterStackChange(EAstrosolStackResult Result, EAstrosolStackSide Target)
{
	if (TransferStatus)
	{
		FString Status;
		if (Result == EAstrosolStackResult::Full)
		{
			Status = Target == EAstrosolStackSide::Container ? TEXT("No room in storage") : TEXT("Backpack is full");
		}
		TransferStatus->SetText(FText::FromString(Status));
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
		const TArray<TObjectPtr<UAstrosolItemSlotWidget>>& Group = bTransfer ? TransferBackpackSlots : BackpackSlots;
		const UAstrosolItemSlotWidget* Sample = Group.Num() > 0 ? Group[0].Get() : nullptr;
		Size = (Sample ? Sample->GetIconSize() : 72.0f) * Settings.HeldIconScale;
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
	SelectedSlotKind = Kind;
	SelectedSlotIndex = Index;
	HoveredBackpackIndex = Kind == EAstrosolSlotKind::Backpack ? Index : INDEX_NONE;
	RefreshInfoWindows();
	ApplySelectionHighlights();
}

void UAstrosolInventoryWidget::HandleSlotUnhover(EAstrosolSlotKind Kind, int32 Index)
{
	if (Kind == EAstrosolSlotKind::Backpack && HoveredBackpackIndex == Index)
	{
		HoveredBackpackIndex = INDEX_NONE;
	}
	if (SelectedSlotKind == Kind && SelectedSlotIndex == Index)
	{
		SelectedSlotIndex = INDEX_NONE;
		RefreshInfoWindows();
		ApplySelectionHighlights();
	}
}

EAstrosolItemId UAstrosolInventoryWidget::InfoItemId() const
{
	const UAstrosolInventoryComponent* Inventory = GetInventory();
	if (Inventory && Inventory->IsHolding())
	{
		return Inventory->GetHeld().Id;
	}
	return SelectedSlotIndex != INDEX_NONE ? ItemIdForSlot(SelectedSlotKind, SelectedSlotIndex) : EAstrosolItemId::None;
}

void UAstrosolInventoryWidget::HandleTakeAll()
{
	MoveAll(EAstrosolStackSide::Container);
}

void UAstrosolInventoryWidget::HandleStoreAll()
{
	MoveAll(EAstrosolStackSide::Backpack);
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

FString UAstrosolInventoryWidget::HintText(bool bForTransfer) const
{
	using S = FAstrosolInventorySettings;
	const FString Pick = S::KeyLabel(Settings.PickKey);
	const FString Split = S::KeyLabel(Settings.SplitKey);
	const FString Step = FString::FromInt(Settings.PlaceStep);
	const FString Menu = S::KeyLabel(Settings.MenuKey);
	if (bForTransfer)
	{
		return FString::Printf(
			TEXT("%s: pick up or place     %s: split, or place %s while holding     %s + %s: move across     %s: menu"),
			*Pick, *Split, *Step, *S::KeyLabel(Settings.QuickKey), *Pick, *Menu);
	}
	return FString::Printf(
		TEXT("%s: pick up or place.  %s: split, or place %s while holding.\n%s: menu.  Click a hotbar slot while holding, or press 1-9, to assign.\n%s clears a hotbar slot."),
		*Pick, *Split, *Step, *Menu, *S::KeyLabel(Settings.ClearHotbarKey));
}

UTextBlock* UAstrosolInventoryWidget::MakeLabel(const FString& Text, const FLinearColor& Color, int32 Size)
{
	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Label->SetText(FText::FromString(Text));
	Label->SetColorAndOpacity(FSlateColor(Color));
	FSlateFontInfo Font = Label->GetFont();
	Font.Size = Size;
	Label->SetFont(Font);
	return Label;
}

UBorder* UAstrosolInventoryWidget::MakeTransferPanel(UVerticalBox* Content)
{
	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Panel->SetBrushColor(AstrosolTransferUi::Panel);
	Panel->SetPadding(FMargin(16.0f, 12.0f));
	Panel->SetContent(Content);
	return Panel;
}

UTexture2D* UAstrosolInventoryWidget::MakeArrowTexture(bool bLeft)
{
	constexpr int32 W = 128;
	constexpr int32 H = 80;
	UTexture2D* Texture = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
	if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() == 0)
	{
		AstrosolLogFailure(TEXT("AstrosolInventory arrow"), TEXT("UAstrosolInventoryWidget::MakeArrowTexture"), TEXT("Could not create the arrow texture"));
		return nullptr;
	}
	Texture->SRGB = true;
	Texture->LODGroup = TEXTUREGROUP_UI;
	FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
	FColor* Pixels = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	if (!Pixels)
	{
		AstrosolLogFailure(TEXT("AstrosolInventory arrow"), TEXT("UAstrosolInventoryWidget::MakeArrowTexture"), TEXT("Could not lock the arrow pixels"));
		return nullptr;
	}
	auto Inside = [](float X, float Y)
	{
		const float Off = FMath::Abs(Y - H * 0.5f);
		const bool bShaft = X >= 6.0f && X <= 70.0f && Off <= 13.0f;
		const bool bHead = X >= 68.0f && X <= 124.0f && Off <= 38.0f * (124.0f - X) / 56.0f;
		return bShaft || bHead;
	};
	for (int32 Y = 0; Y < H; ++Y)
	{
		for (int32 X = 0; X < W; ++X)
		{
			int32 Hits = 0;
			for (int32 Sub = 0; Sub < 4; ++Sub)
			{
				Hits += Inside(X + 0.25f + 0.5f * (Sub & 1), Y + 0.25f + 0.5f * (Sub >> 1)) ? 1 : 0;
			}
			Pixels[Y * W + (bLeft ? W - 1 - X : X)] = FColor(255, 255, 255, static_cast<uint8>(Hits * 255 / 4));
		}
	}
	Mip.BulkData.Unlock();
	Texture->UpdateResource();
	return Texture;
}

UWidget* UAstrosolInventoryWidget::MakeTransferButton(bool bTake)
{
	const FLinearColor Accent = Settings.Accent;
	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	FButtonStyle Style = Button->GetStyle();
	Style.SetNormal(FSlateRoundedBoxBrush(FLinearColor(0.07f, 0.075f, 0.08f, 1.0f), 8.0f, Accent, 2.0f));
	Style.SetHovered(FSlateRoundedBoxBrush(FLinearColor(Accent.R * 0.3f, Accent.G * 0.3f, Accent.B * 0.3f, 1.0f), 8.0f, Accent, 3.0f));
	Style.SetPressed(FSlateRoundedBoxBrush(FLinearColor(Accent.R * 0.5f, Accent.G * 0.5f, Accent.B * 0.5f, 1.0f), 8.0f, Accent, 3.0f));
	Style.SetNormalPadding(FMargin(8.0f, 10.0f));
	Style.SetPressedPadding(FMargin(8.0f, 11.0f, 8.0f, 9.0f));
	Button->SetStyle(Style);
	Button->SetToolTipText(FText::FromString(bTake
		? TEXT("Move everything into your backpack")
		: TEXT("Move everything in your backpack into storage")));

	UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UImage* Arrow = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	if (UTexture2D* Texture = bTake ? ArrowLeft.Get() : ArrowRight.Get())
	{
		Arrow->SetBrushFromTexture(Texture, false);
	}
	Arrow->SetColorAndOpacity(Accent);
	USizeBox* ArrowSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	const float ArrowWidth = FMath::Min(80.0f, Settings.ButtonColumnWidth - 56.0f);
	ArrowSize->SetWidthOverride(ArrowWidth);
	ArrowSize->SetHeightOverride(ArrowWidth * 0.625f);
	ArrowSize->SetContent(Arrow);
	Content->AddChildToVerticalBox(ArrowSize)->SetHorizontalAlignment(HAlign_Center);

	UTextBlock* Label = MakeLabel(bTake ? Settings.TakeAllLabel : Settings.StoreAllLabel, AstrosolTransferUi::Text, 14);
	Label->SetJustification(ETextJustify::Center);
	UVerticalBoxSlot* LabelSlot = Content->AddChildToVerticalBox(Label);
	LabelSlot->SetHorizontalAlignment(HAlign_Center);
	LabelSlot->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 0.0f));
	Button->SetContent(Content);
	if (bTake)
	{
		Button->OnClicked.AddDynamic(this, &UAstrosolInventoryWidget::HandleTakeAll);
	}
	else
	{
		Button->OnClicked.AddDynamic(this, &UAstrosolInventoryWidget::HandleStoreAll);
	}
	return Button;
}

void UAstrosolInventoryWidget::BuildTransfer()
{
	using namespace AstrosolTransferUi;
	const float Cell = Settings.CellSize;
	const float Gap = Settings.CellGap;
	const float Icon = Cell * IconShare;
	ArrowLeft = MakeArrowTexture(true);
	ArrowRight = MakeArrowTexture(false);

	UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TransferBackdrop"));
	Backdrop->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, Settings.BackdropOpacity));
	Backdrop->SetVisibility(ESlateVisibility::Collapsed);
	UCanvasPanelSlot* BackdropSlot = RootCanvas->AddChildToCanvas(Backdrop);
	BackdropSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
	BackdropSlot->SetOffsets(FMargin(0.0f));
	TransferBackdrop = Backdrop;

	auto MakeCell = [&](EAstrosolSlotKind Kind, int32 Index, TArray<TObjectPtr<UAstrosolItemSlotWidget>>& Group)
	{
		UAstrosolItemSlotWidget* Made = CreateWidget<UAstrosolItemSlotWidget>(this, UAstrosolItemSlotWidget::StaticClass());
		Made->SetupSlot(this, Kind, Index, Cell, Icon);
		Group.Add(Made);
		return Made;
	};
	auto MakeGrid = [&]()
	{
		UUniformGridPanel* Grid = WidgetTree->ConstructWidget<UUniformGridPanel>(UUniformGridPanel::StaticClass());
		Grid->SetSlotPadding(FMargin(Gap));
		return Grid;
	};
	auto MakeHeader = [&](UVerticalBox* Page, UTextBlock* Title) -> UOverlay*
	{
		UOverlay* Header = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
		Title->SetJustification(ETextJustify::Center);
		UOverlaySlot* TitleSlot = Header->AddChildToOverlay(Title);
		TitleSlot->SetHorizontalAlignment(HAlign_Center);
		TitleSlot->SetVerticalAlignment(VAlign_Center);
		TitleSlot->SetPadding(FMargin(36.0f, 0.0f));
		Page->AddChildToVerticalBox(Header)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
		return Header;
	};

	// Left: the player.
	UVerticalBox* Left = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	MakeHeader(Left, MakeLabel(TEXT("INVENTORY"), Text, 20));
	UHorizontalBox* EquipRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	const TCHAR* EquipLabels[] = { TEXT("Suit"), TEXT("Converter"), TEXT("Upgrade"), TEXT("Upgrade"), TEXT("Upgrade") };
	for (int32 Index = 0; Index < 5; ++Index)
	{
		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Column->AddChildToVerticalBox(MakeCell(EAstrosolSlotKind::Equipment, Index, TransferEquipSlots))->SetHorizontalAlignment(HAlign_Center);
		Column->AddChildToVerticalBox(MakeLabel(EquipLabels[Index], Muted, 10))->SetHorizontalAlignment(HAlign_Center);
		EquipRow->AddChildToHorizontalBox(Column)->SetPadding(FMargin(Gap, 0.0f));
	}
	UVerticalBoxSlot* EquipSlot = Left->AddChildToVerticalBox(EquipRow);
	EquipSlot->SetHorizontalAlignment(HAlign_Center);
	EquipSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
	UUniformGridPanel* LeftGrid = MakeGrid();
	for (int32 Index = 0; Index < AstrosolItems::BackpackSlots; ++Index)
	{
		LeftGrid->AddChildToUniformGrid(
			MakeCell(EAstrosolSlotKind::Backpack, Index, TransferBackpackSlots),
			Index / AstrosolItems::BackpackColumns,
			Index % AstrosolItems::BackpackColumns);
	}
	Left->AddChildToVerticalBox(LeftGrid)->SetHorizontalAlignment(HAlign_Center);
	TransferLeft = MakeTransferPanel(Left);

	// Right: the container.
	UVerticalBox* Right = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	TransferTitle = MakeLabel(TEXT(""), Text, 20);
	UOverlay* RightHeader = MakeHeader(Right, TransferTitle);
	if (UButton* Close = MakeTextButton(TEXT("CloseTransfer"), TEXT("X")))
	{
		Close->OnClicked.AddDynamic(this, &UAstrosolInventoryWidget::HandleCloseInventory);
		USizeBox* CloseSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		CloseSize->SetWidthOverride(28.0f);
		CloseSize->SetHeightOverride(28.0f);
		CloseSize->SetContent(Close);
		UOverlaySlot* CloseSlot = RightHeader->AddChildToOverlay(CloseSize);
		CloseSlot->SetHorizontalAlignment(HAlign_Right);
		CloseSlot->SetVerticalAlignment(VAlign_Center);
	}
	ContainerGrid = MakeGrid();
	ContainerScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
	ContainerScroll->AddChild(ContainerGrid);
	ContainerGridSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	ContainerGridSize->SetContent(ContainerScroll);
	Right->AddChildToVerticalBox(ContainerGridSize)->SetHorizontalAlignment(HAlign_Center);
	TransferRight = MakeTransferPanel(Right);

	// Middle: whole-inventory buttons.
	UVerticalBox* Middle = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Middle->AddChildToVerticalBox(MakeTransferButton(true));
	Middle->AddChildToVerticalBox(MakeTransferButton(false))->SetPadding(FMargin(0.0f, 20.0f, 0.0f, 0.0f));
	TransferStatus = MakeLabel(TEXT(""), Warn, 12);
	TransferStatus->SetJustification(ETextJustify::Center);
	TransferStatus->SetAutoWrapText(true);
	USizeBox* StatusSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	StatusSize->SetHeightOverride(40.0f);
	StatusSize->SetContent(TransferStatus);
	Middle->AddChildToVerticalBox(StatusSize)->SetPadding(FMargin(0.0f, 12.0f, 0.0f, 0.0f));
	USizeBox* MiddleSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	MiddleSize->SetWidthOverride(Settings.ButtonColumnWidth);
	MiddleSize->SetContent(Middle);
	TransferMiddle = MiddleSize;

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Row->AddChildToHorizontalBox(TransferLeft);
	UHorizontalBoxSlot* MiddleSlot = Row->AddChildToHorizontalBox(TransferMiddle);
	MiddleSlot->SetVerticalAlignment(VAlign_Center);
	MiddleSlot->SetPadding(FMargin(16.0f, 0.0f));
	Row->AddChildToHorizontalBox(TransferRight);

	// Below: item info and controls.
	UVerticalBox* Info = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	TransferInfoName = MakeLabel(TEXT(""), Settings.Accent, 15);
	TransferInfoBlurb = MakeLabel(TEXT(""), Text, 12);
	TransferInfoBlurb->SetAutoWrapText(true);
	Info->AddChildToVerticalBox(TransferInfoName);
	UVerticalBoxSlot* BlurbSlot = Info->AddChildToVerticalBox(TransferInfoBlurb);
	BlurbSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	BlurbSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 0.0f));
	UTextBlock* Hint = MakeLabel(HintText(true), Muted, 11);
	Hint->SetJustification(ETextJustify::Center);
	Hint->SetAutoWrapText(true);
	Info->AddChildToVerticalBox(Hint);
	USizeBox* InfoSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	InfoSize->SetHeightOverride(Settings.InfoStripHeight);
	InfoSize->SetClipping(EWidgetClipping::ClipToBounds);
	UBorder* InfoPanel = MakeTransferPanel(Info);
	InfoPanel->SetPadding(FMargin(16.0f, 8.0f));
	InfoSize->SetContent(InfoPanel);

	UVerticalBox* Whole = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Whole->AddChildToVerticalBox(Row)->SetHorizontalAlignment(HAlign_Center);
	Whole->AddChildToVerticalBox(InfoSize)->SetPadding(FMargin(0.0f, 12.0f, 0.0f, 0.0f));

	// Shrinks to fit small windows and stays clear of the hotbar.
	UScaleBox* Fit = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("TransferFit"));
	Fit->SetStretch(EStretch::ScaleToFit);
	Fit->SetStretchDirection(EStretchDirection::DownOnly);
	Fit->SetContent(Whole);
	Fit->SetVisibility(ESlateVisibility::Collapsed);
	UCanvasPanelSlot* FitSlot = RootCanvas->AddChildToCanvas(Fit);
	FitSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
	FitSlot->SetOffsets(FMargin(24.0f, 24.0f, 24.0f, Settings.BottomReserve));
	TransferRoot = Fit;
}

void UAstrosolInventoryWidget::BuildContainerSlots(int32 Count)
{
	if (ContainerSlots.Num() == Count)
	{
		return;
	}
	ContainerGrid->ClearChildren();
	ContainerSlots.Reset();
	const int32 Columns = Settings.ContainerColumns;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		UAstrosolItemSlotWidget* Made = CreateWidget<UAstrosolItemSlotWidget>(this, UAstrosolItemSlotWidget::StaticClass());
		if (!Made)
		{
			AstrosolLogFailure(TEXT("AstrosolInventory container slot"), TEXT("UAstrosolInventoryWidget::BuildContainerSlots"), TEXT("Failed to create a container slot"));
			continue;
		}
		Made->SetupSlot(this, EAstrosolSlotKind::Container, Index, Settings.CellSize, Settings.CellSize * AstrosolTransferUi::IconShare);
		ContainerGrid->AddChildToUniformGrid(Made, Index / Columns, Index % Columns);
		ContainerSlots.Add(Made);
	}
	const float Pitch = Settings.CellSize + Settings.CellGap * 2.0f;
	const int32 Rows = FMath::DivideAndRoundUp(Count, Columns);
	const bool bScrolls = Rows > Settings.ContainerMaxRows;
	ContainerScroll->SetScrollBarVisibility(bScrolls ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	ContainerGridSize->SetWidthOverride(FMath::Max(FMath::Min(Count, Columns) * Pitch, 280.0f) + (bScrolls ? 16.0f : 0.0f));
	ContainerGridSize->SetHeightOverride(FMath::Min(Rows, Settings.ContainerMaxRows) * Pitch);
}

void UAstrosolInventoryWidget::SetTransferShown(bool bShown)
{
	bTransfer = bShown && TransferRoot;
	const ESlateVisibility Card = bTransfer ? ESlateVisibility::Collapsed : ESlateVisibility::Visible;
	if (CardRoot)
	{
		CardRoot->SetVisibility(Card);
	}
	if (CardClose)
	{
		CardClose->SetVisibility(Card);
	}
	if (!TransferRoot)
	{
		return;
	}
	TransferRoot->SetVisibility(bTransfer ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	TransferBackdrop->SetVisibility(bTransfer ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	TransferStatus->SetText(FText::GetEmpty());
	const UAstrosolInventoryComponent* Inventory = GetInventory();
	if (const UAstrosolContainerComponent* Container = bTransfer && Inventory ? Inventory->GetOpenContainer() : nullptr)
	{
		TransferTitle->SetText(FText::FromString(Container->GetTitle().ToUpper()));
		BuildContainerSlots(Container->GetSlots().Num());
		ContainerScroll->ScrollToStart();
	}
}

void UAstrosolInventoryWidget::RefreshTransfer()
{
	const UAstrosolInventoryComponent* Inventory = GetInventory();
	if (!Inventory)
	{
		return;
	}
	auto Fill = [](const TArray<TObjectPtr<UAstrosolItemSlotWidget>>& Group, const TArray<FAstrosolItemStack>& Stacks)
	{
		for (UAstrosolItemSlotWidget* Cell : Group)
		{
			const int32 Index = Cell->GetSlotIndex();
			if (Stacks.IsValidIndex(Index) && !Stacks[Index].IsEmpty())
			{
				Cell->RefreshSlot(Stacks[Index].Id, Stacks[Index].Count);
			}
			else
			{
				Cell->RefreshSlot(EAstrosolItemId::None, 0);
			}
		}
	};
	Fill(TransferBackpackSlots, Inventory->GetBackpack());
	if (const UAstrosolContainerComponent* Container = Inventory->GetOpenContainer())
	{
		Fill(ContainerSlots, Container->GetSlots());
	}
	for (UAstrosolItemSlotWidget* Cell : TransferEquipSlots)
	{
		const EAstrosolItemId Id = ItemIdForSlot(EAstrosolSlotKind::Equipment, Cell->GetSlotIndex());
		Cell->RefreshSlot(Id, Id == EAstrosolItemId::None ? 0 : 1);
	}
}
