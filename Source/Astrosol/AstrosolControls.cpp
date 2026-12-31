#include "AstrosolControls.h"

#include "Astrosol.h"
#include "AstrosolGameConfig.h"

namespace AstrosolControls
{
	static TSet<FKey> GWristKeys;
	static bool bWristActive = false;

	static const TCHAR* SectionOf(EAstrosolControlGroup Group)
	{
		switch (Group)
		{
		case EAstrosolControlGroup::Wrist: return TEXT("wrist");
		case EAstrosolControlGroup::Inventory: return TEXT("inventory");
		default: return TEXT("binds");
		}
	}

	/** Pairs that act in different situations or on different targets. */
	static bool MayShare(const FString& A, const FString& B)
	{
		auto Pair = [&A, &B](const TCHAR* X, const TCHAR* Y) { return (A == X && B == Y) || (A == Y && B == X); };
		return Pair(TEXT("eject"), TEXT("interact"))
			|| Pair(TEXT("inventory_split"), TEXT("inventory_clear_hotbar"))
			|| Pair(TEXT("inventory_menu"), TEXT("inventory_clear_hotbar"))
			|| Pair(TEXT("inventory_close"), TEXT("inventory_interact_close"));
	}

	TSet<FKey> KeysOf(EAstrosolControlGroup Group)
	{
		TArray<TPair<FString, FString>> Entries;
		AstrosolGameConfig::GetSection(TEXT("controls.cfg"), SectionOf(Group), Entries);
		TSet<FKey> Keys;
		for (const auto& Entry : Entries)
		{
			Keys.Add(AstrosolGameConfig::GetBind(*Entry.Key, EKeys::Invalid));
		}
		Keys.Remove(EKeys::Invalid);
		return Keys;
	}

	void CheckConflicts()
	{
		for (EAstrosolControlGroup Group : { EAstrosolControlGroup::Play, EAstrosolControlGroup::Wrist, EAstrosolControlGroup::Inventory })
		{
			TArray<TPair<FString, FString>> Entries;
			AstrosolGameConfig::GetSection(TEXT("controls.cfg"), SectionOf(Group), Entries);
			TArray<FKey> Keys;
			for (const auto& Entry : Entries)
			{
				Keys.Add(AstrosolGameConfig::GetBind(*Entry.Key, EKeys::Invalid));
			}
			for (int32 A = 0; A < Keys.Num(); ++A)
			{
				for (int32 B = A + 1; B < Keys.Num(); ++B)
				{
					if (Keys[A].IsValid() && Keys[A] == Keys[B] && !MayShare(Entries[A].Key.ToLower(), Entries[B].Key.ToLower()))
					{
						AstrosolLogFailure(TEXT("AstrosolControls conflict"), TEXT("AstrosolControls::CheckConflicts"),
							FString::Printf(TEXT("[%s] %s and %s both use %s"), SectionOf(Group), *Entries[A].Key, *Entries[B].Key, *Keys[A].ToString()));
					}
				}
			}
		}
		GWristKeys = KeysOf(EAstrosolControlGroup::Wrist);
		// The key that holds the wrist up always stays with play.
		GWristKeys.Remove(AstrosolGameConfig::GetBind(TEXT("wrist_display"), EKeys::Q));
		bWristActive = false;
	}

	bool WristGroupUses(const FKey& Key) { return GWristKeys.Contains(Key); }
	bool IsTaken(const FKey& Key) { return bWristActive && GWristKeys.Contains(Key); }
	void SetWristGroupActive(bool bActive) { bWristActive = bActive; }
}
