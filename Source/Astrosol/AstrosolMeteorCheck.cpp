// -AstrosolMeteorShots: one launch mines a small and a large meteor through the real aim and
// mine path, saves captures to temp/meteor_shots, writes what happened to the log, and quits.

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolControls.h"
#include "AstrosolDevFlags.h"
#include "AstrosolDevTools.h"
#include "AstrosolMeteor.h"
#include "AstrosolMeteorField.h"
#include "AstrosolMeteorLayout.h"
#include "AstrosolMiningComponent.h"
#include "AstrosolPickup.h"
#include "AstrosolSave.h"
#include "AstrosolSurvivalComponent.h"
#include "AstrosolWorldLayout.h"
#include "Camera/CameraComponent.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "VoxelVector.h"
#include "VoxelWorld.h"

bool AstrosolControls::MeteorCheckWanted()
{
#if UE_BUILD_SHIPPING
	return false;
#else
	static const bool bWanted = FParse::Param(FCommandLine::Get(), TEXT("AstrosolMeteorShots"));
	return bWanted;
#endif
}

namespace AstrosolMeteorCheckPrivate
{
	struct FGoal
	{
		FString Name;
		uint64 Key = 0;
		FVector At = FVector::ZeroVector;
		double GroundZ = 0.0;
		double Radius = 0.0;
	};

	struct FRun
	{
		TArray<FGoal> Goals;
		int32 Goal = 0;
		int32 Step = 0;
		double Wait = 3.0;
		double Total = 0.0;
		double Held = 0.0;
		int32 Before = 0;
		int32 Expected = INDEX_NONE;
		FVector ChunkStart = FVector::ZeroVector;
		FVector Stand = FVector::ZeroVector;
		int32 SavedMined = 0;
		int32 SavedChunks = 0;
	};

	void FindGoals(AVoxelWorld* VoxelWorld, const FVector& From, TArray<FGoal>& Out)
	{
		const TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout = FAstrosolWorldLayout::Find(VoxelWorld);
		const int32 Layer = Layout ? Layout->FindLayer(AstrosolMeteorLayout::LayerName()) : INDEX_NONE;
		if (Layer == INDEX_NONE)
		{
			return;
		}
		const FVoxelVector Local = VoxelWorld->GlobalToLocalFloat(From);
		const FIntPoint Middle(FMath::FloorToInt32(static_cast<double>(Local.X) / AstrosolMeteorLayout::CellSize), FMath::FloorToInt32(static_cast<double>(Local.Y) / AstrosolMeteorLayout::CellSize));
		FGoal Small, Middle21, Large;
		double BestSmall = TNumericLimits<double>::Max();
		double BestLarge = 0.0;
		double BestMiddle = TNumericLimits<double>::Max();
		for (int32 Y = -45; Y <= 45; ++Y)
		{
			for (int32 X = -45; X <= 45; ++X)
			{
				const FAstrosolWorldFeatureCellRef Cell = Layout->GetCell(Layer, Middle + FIntPoint(X, Y));
				for (const FAstrosolWorldFeature& Feature : Cell->Features)
				{
					FGoal Goal;
					Goal.Key = Feature.Key;
					Goal.At = VoxelWorld->LocalToGlobalFloat(FVoxelVector(Feature.VoxelLocation));
					Goal.GroundZ = VoxelWorld->LocalToGlobalFloat(FVoxelVector(FVector(Feature.VoxelLocation.X, Feature.VoxelLocation.Y, Feature.GroundZ))).Z;
					const double Diameter = AstrosolMeteorKind::DiameterM(Feature.Variant, Feature.Scale);
					Goal.Radius = Diameter * 50.0;
					const double Dist = FVector::Dist(Goal.At, From);
					if (Diameter > 3.5 && Diameter <= 5.0 && Dist < BestSmall)
					{
						BestSmall = Dist;
						Small = Goal;
						Small.Name = FString::Printf(TEXT("small_%.1fm"), Diameter);
					}
					if (Diameter > 15.0 && Diameter < 23.0 && Dist < BestMiddle)
					{
						BestMiddle = Dist;
						Middle21 = Goal;
						Middle21.Name = FString::Printf(TEXT("mid_%.1fm"), Diameter);
					}
					if (Diameter > BestLarge)
					{
						BestLarge = Diameter;
						Large = Goal;
						Large.Name = FString::Printf(TEXT("large_%.1fm"), Diameter);
					}
				}
			}
		}
		if (Small.Key != 0)
		{
			Out.Add(Small);
		}
		if (Middle21.Key != 0)
		{
			Out.Add(Middle21);
		}
		if (Large.Key != 0)
		{
			Out.Add(Large);
		}
	}
}

void AstrosolControls::StartMeteorCheck(AAstrosolCharacter* Player)
{
	using namespace AstrosolMeteorCheckPrivate;
	TSharedRef<FRun> Run = MakeShared<FRun>();
	TWeakObjectPtr<AAstrosolCharacter> Self(Player);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Run, Self](float Delta)
	{
		AAstrosolCharacter* P = Self.Get();
		UAstrosolMeteorField* Field = UAstrosolMeteorField::Get(P);
		AVoxelWorld* VoxelWorld = nullptr;
		if (P)
		{
			for (TActorIterator<AVoxelWorld> It(P->GetWorld()); It; ++It)
			{
				VoxelWorld = *It;
			}
		}
		if (!P || !Field || !VoxelWorld)
		{
			return false;
		}
		Run->Total += Delta;
		auto Say = [](const FString& Line) { UE_LOG(LogAstrosol, Display, TEXT("MeteorCheck %s"), *Line); };
		if (Run->Total > 480.0)
		{
			Say(TEXT("ran out of time"));
			FPlatformMisc::RequestExit(false);
			return false;
		}
		if (P->IsSpawnHeld() || (Run->Wait -= Delta) > 0.0)
		{
			return true;
		}
		UAstrosolMiningComponent* Mining = P->GetMining();
		P->GetSurvival()->DevSetStat(EAstrosolDevStat::SuitEnergy, 100.0f);
		if (Run->Goals.Num() == 0)
		{
			FindGoals(VoxelWorld, P->GetActorLocation(), Run->Goals);
			for (const FGoal& Goal : Run->Goals)
			{
				Say(FString::Printf(TEXT("goal %s at %s"), *Goal.Name, *Goal.At.ToString()));
			}
			if (Run->Goals.Num() == 0)
			{
				Say(TEXT("found no meteor"));
				FPlatformMisc::RequestExit(false);
				return false;
			}
			return true;
		}
		if (Run->Goal >= Run->Goals.Num())
		{
			FPlatformMisc::RequestExit(false);
			return false;
		}
		const FGoal& Goal = Run->Goals[Run->Goal];
		const FAstrosolMeteorState* State = Field->FindState(Goal.Key);
		auto Shot = [&Goal](const TCHAR* Name)
		{
			FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("temp/meteor_shots") / (Goal.Name + TEXT("_") + Name)) + TEXT(".png"), false, false);
		};
		auto LookAt = [P](const FVector& At) { P->GetController()->SetControlRotation((At - P->GetFirstPersonCamera()->GetComponentLocation()).Rotation()); };
		auto Counts = [&]()
		{
			TArray<FAstrosolMinedMeteor> Mined;
			TArray<FAstrosolMeteorChunkRecord> Chunks;
			Field->CopyForSave(Mined, Chunks);
			int32 Pieces = 0;
			for (const FAstrosolMinedMeteor& Meteor : Mined)
			{
				Pieces += Meteor.Removed.Num();
			}
			return FIntPoint(Pieces, Chunks.Num());
		};
		auto RocksNear = [&]()
		{
			FString Out;
			for (TActorIterator<AAstrosolPickup> It(P->GetWorld()); It; ++It)
			{
				if (FVector::Dist2D(It->GetActorLocation(), Goal.At) < Goal.Radius + 1500.0)
				{
					Out += FString::Printf(TEXT(" [out %.1f m, up %.1f m]"),
						FVector::Dist2D(It->GetActorLocation(), Goal.At) / 100.0, (It->GetActorLocation().Z - Goal.GroundZ) / 100.0);
				}
			}
			return Out;
		};
		const FVector Aim = Goal.At + FVector(0.0, 0.0, FMath::Min(0.0, 150.0 - Goal.Radius * 0.5));
		Run->Wait = 0.5;
		switch (Run->Step)
		{
		case 0:
			P->GetDevTools()->SetNoclip(true);
			Run->Stand = FVector(Goal.At.X - Goal.Radius - 220.0, Goal.At.Y, FMath::Max(Aim.Z, Goal.GroundZ + 250.0));
			P->GetDevTools()->TeleportTo(Run->Stand / 100.0);
			AstrosolDevFlags::SetInstantMine(false);
			Run->Wait = 6.0;
			break;
		case 1:
			LookAt(Aim);
			if (!State || !State->Shape)
			{
				return true;
			}
			Say(FString::Printf(TEXT("%s: %d pieces, %d grounded, cut in %.0f ms, problem '%s'"),
				*Goal.Name, State->Shape->Pieces.Num(), State->Grounded.Num(), State->Shape->BuildMs, *State->Shape->Problem));
			Run->Wait = 8.0;
			break;
		case 2:
			Shot(TEXT("1_whole"));
			break;
		case 3:
			Run->Before = State->Removed.Num();
			Run->Held = 0.0;
			Say(FString::Printf(TEXT("%s: aiming at '%s'"), *Goal.Name, *Mining->DescribeAim()));
			Run->Expected = Mining->GetAimedMeteor().Piece;
			Mining->SetMineHeld(true);
			Run->Wait = 0.0;
			break;
		case 4:
			Run->Held += Delta;
			Run->Wait = 0.0;
			if (State && State->Removed.Num() == Run->Before && Run->Held < 20.0)
			{
				return true;
			}
			Mining->SetMineHeld(false);
			Say(FString::Printf(TEXT("%s: first mine after %.1f s removed %d piece(s), aimed piece gone %d, took %.1f ms"),
				*Goal.Name, Run->Held, State->Removed.Num() - Run->Before, State->Removed.Contains(Run->Expected), Field->GetLastMineMs()));
			Run->Wait = 0.25;
			break;
		case 5:
			Shot(TEXT("2_first_mine"));
			Run->Wait = 4.0;
			break;
		case 6:
		{
			Shot(TEXT("3_settled"));
			TArray<FAstrosolMinedMeteor> Mined;
			TArray<FAstrosolMeteorChunkRecord> Chunks;
			Field->CopyForSave(Mined, Chunks);
			for (const FAstrosolMeteorChunkRecord& Chunk : Chunks)
			{
				const FVector Home = State->ToWorld.TransformPosition(State->Shape->Pieces[Chunk.Piece].Centroid);
				const FVector Now = Chunk.Transform.TransformPosition(State->Shape->Pieces[Chunk.Piece].Centroid);
				Say(FString::Printf(TEXT("%s: chunk moved %.1f m, now %.1f m above the ground"),
					*Goal.Name, FVector::Dist(Home, Now) / 100.0, (Now.Z - Goal.GroundZ) / 100.0));
				LookAt(Now);
			}
			Say(FString::Printf(TEXT("%s: rocks%s"), *Goal.Name, *RocksNear()));
			break;
		}
		case 7:
			Shot(TEXT("4_dropped"));
			break;
		case 8:
			// A fallen chunk is under the crosshair: break the aimed half, then look again.
			Say(FString::Printf(TEXT("%s: now aiming at '%s'"), *Goal.Name, *Mining->DescribeAim()));
			Run->Held = Mining->GetAimedMeteor().bChunk ? 1.0 : 0.0;
			if (Run->Held > 0.0)
			{
				AstrosolDevFlags::SetInstantMine(true);
				Mining->SetMineHeld(true);
				Run->Wait = 0.15;
			}
			break;
		case 9:
			Mining->SetMineHeld(false);
			if (Run->Held > 0.0)
			{
				Say(FString::Printf(TEXT("%s: after one chunk mine, loose chunks %d, aim '%s'"), *Goal.Name, Counts().Y, *Mining->DescribeAim()));
			}
			Run->Wait = 2.0;
			break;
		case 10:
			Shot(TEXT("5_half"));
			break;
		case 11:
			// Hold the tool straight ahead and dig.
			AstrosolDevFlags::SetInstantMine(true);
			P->GetDevTools()->TeleportTo(Run->Stand / 100.0);
			LookAt(Aim);
			Mining->SetMineHeld(true);
			Run->Held = 0.0;
			Run->Wait = 0.0;
			break;
		case 12:
		{
			Run->Held += Delta;
			Run->Wait = 0.0;
			// Move toward the middle of the rock whenever there is room ahead.
			const FVector Eye = P->GetFirstPersonCamera()->GetComponentLocation();
			const FVector Dir = (Goal.At - Eye).GetSafeNormal();
			FHitResult Ahead;
			FCollisionQueryParams Params(NAME_None, true, P);
			P->GetWorld()->LineTraceSingleByChannel(Ahead, Eye, Eye + Dir * 400.0, ECC_Visibility, Params);
			if (!Ahead.bBlockingHit && FVector::Dist(Goal.At, Eye) > 150.0)
			{
				P->SetActorLocation(P->GetActorLocation() + Dir * 300.0 * Delta, false, nullptr, ETeleportType::TeleportPhysics);
			}
			P->GetController()->SetControlRotation(Dir.Rotation() + FRotator(FMath::Cos(Run->Held * 3.0) * 9.0, FMath::Sin(Run->Held * 3.0) * 9.0, 0.0));
			if (Run->Held < 20.0)
			{
				return true;
			}
			Mining->SetMineHeld(false);
			Say(FString::Printf(TEXT("%s: dug in, %d pieces gone, %d loose chunks, took %.1f ms"),
				*Goal.Name, State ? State->Removed.Num() : -1, Counts().Y, Field->GetLastMineMs()));
			LookAt(Goal.At);
			break;
		}
		case 13:
			Shot(TEXT("6_inside_ahead"));
			break;
		case 14:
			P->GetController()->SetControlRotation(FRotator(0.0, 180.0, 0.0));
			break;
		case 15:
			Shot(TEXT("7_inside_back"));
			break;
		case 16:
			P->GetDevTools()->TeleportTo((Goal.At - FVector(Goal.Radius * 1.3 + 500.0, Goal.Radius * 0.6, 0.0) + FVector(0, 0, Goal.Radius * 0.6)) / 100.0);
			Run->Wait = 1.5;
			break;
		case 17:
			LookAt(Goal.At);
			break;
		case 18:
			Shot(TEXT("8_hole"));
			break;
		case 19:
			if (State && State->Shape && State->Actor.IsValid())
			{
				// Cut the rock in two at mid height, so its top is held by nothing.
				Run->Before = State->Removed.Num();
				const double Level = Goal.At.Z + Goal.Radius * 0.4;
				FAstrosolMeteorTarget Target;
				Target.Actor = State->Actor.Get();
				Target.Key = Goal.Key;
				TArray<int32> Cut;
				for (int32 Piece = 0; Piece < State->Shape->Pieces.Num(); ++Piece)
				{
					const FBox Box = State->Shape->Pieces[Piece].Bounds.TransformBy(State->ToWorld);
					if (Box.Min.Z <= Level && Box.Max.Z >= Level && !State->Removed.Contains(Piece))
					{
						Cut.Add(Piece);
					}
				}
				for (int32 Piece : Cut)
				{
					const FAstrosolMeteorState* Now = Field->FindState(Goal.Key);
					if (Now && !Now->Removed.Contains(Piece))
					{
						Target.Piece = Piece;
						Field->Mine(Target, FVector::ZeroVector, FVector::ForwardVector);
					}
				}
				State = Field->FindState(Goal.Key);
				Say(FString::Printf(TEXT("%s: cut a band of %d pieces, %d left hanging"), *Goal.Name, Cut.Num(), State ? State->Loose.Num() : -1));
			}
			Run->Wait = 0.6;
			break;
		case 20:
			Shot(TEXT("9_top_falling"));
			Run->Wait = 7.0;
			break;
		case 21:
			Say(FString::Printf(TEXT("%s: after the fall, %d pieces gone, %d still hanging, %d loose chunks"),
				*Goal.Name, State ? State->Removed.Num() : -1, State ? State->Loose.Num() : -1, Counts().Y));
			Shot(TEXT("10_top_fell"));
			break;
		case 22:
		{
			const FIntPoint Count = Counts();
			Run->SavedMined = Count.X;
			Run->SavedChunks = Count.Y;
			UAstrosolSaveSubsystem* Save = UAstrosolSaveSubsystem::Get(P);
			const bool bSaved = Save && Save->SaveNow();
			const bool bLoaded = bSaved && Save->LoadNow();
			Say(FString::Printf(TEXT("%s: saved %d, loaded %d"), *Goal.Name, bSaved, bLoaded));
			Run->Wait = 8.0;
			break;
		}
		case 23:
		{
			const FIntPoint Count = Counts();
			Say(FString::Printf(TEXT("%s: pieces gone %d before and %d after the load, loose chunks %d before and %d after"),
				*Goal.Name, Run->SavedMined, Count.X, Run->SavedChunks, Count.Y));
			P->GetDevTools()->SetNoclip(true);
			P->GetDevTools()->TeleportTo((Goal.At - FVector(Goal.Radius * 1.3 + 500.0, Goal.Radius * 0.6, 0.0) + FVector(0, 0, Goal.Radius * 0.6)) / 100.0);
			Run->Wait = 2.0;
			break;
		}
		case 24:
			LookAt(Goal.At);
			break;
		case 25:
			Shot(TEXT("11_loaded"));
			Run->Wait = 1.0;
			break;
		default:
			++Run->Goal;
			Run->Step = 0;
			return true;
		}
		++Run->Step;
		return true;
	}));
}
