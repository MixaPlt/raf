#include "RafWaterSubsystem.h"
#include "RafAirVolumeComponent.h"
#include "RafWaterPhysicsVolume.h"
#include "Raf.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Stats/Stats.h"

namespace RafWater
{
#if !UE_BUILD_SHIPPING
	TAutoConsoleVariable<bool> CVarDebugWater(
		TEXT("raf.Water.Debug"),
		false,
		TEXT("Draws, from this machine's state, every air volume's shapes, labeled with its owner's and its own name, and above each character whether it's in air (and which volume) or water, its movement mode and its net role."));
#endif

	/** Radius of the sphere a point is asked about with: small, so the answer is the point's own */
	constexpr float PointRadius = 1.0f;

	/** How far above a character's capsule its raf.Water.Debug label goes, clear of raf.Vehicles.Debug's at 40 cm */
	constexpr double DebugLabelHeight = 60.0;

	/** Returns the character's net role as a word, as raf.Vehicles.Debug shows it */
	const TCHAR* GetRoleName(ENetRole Role)
	{
		switch (Role)
		{
		case ROLE_Authority: return TEXT("authority");
		case ROLE_AutonomousProxy: return TEXT("autonomous");
		case ROLE_SimulatedProxy: return TEXT("simulated");
		default: return TEXT("none");
		}
	}

	/** Returns "<owner>.<component>", the name raf.Water.Debug shows for a volume */
	FString GetVolumeName(const URafAirVolumeComponent& Volume)
	{
		return FString::Printf(TEXT("%s.%s"), *GetNameSafe(Volume.GetOwner()), *Volume.GetName());
	}

	/** Returns "air (<volume>), Walking, authority" or the like for a character, asked about at its capsule's center, the point swimming will use */
	FString DescribeCharacter(const URafWaterSubsystem& Water, const ACharacter& Character, bool& bOutInWater)
	{
		const FVector Center = Character.GetActorLocation();
		bOutInWater = Water.IsInWater(Center);
		const URafAirVolumeComponent* const Volume = Water.FindAirVolumeAt(Center);
		const UCharacterMovementComponent* const Movement = Character.GetCharacterMovement();

		const TCHAR* const Where = bOutInWater ? TEXT("water") : TEXT("air");
		return FString::Printf(TEXT("%s%s, %s, %s"), Where, Volume ? *FString::Printf(TEXT(" (%s)"), *GetVolumeName(*Volume)) : TEXT(""),
			Movement ? *Movement->GetMovementName() : TEXT("no movement"), GetRoleName(Character.GetLocalRole()));
	}

#if !UE_BUILD_SHIPPING
	/** Returns "[host]" or "[client]", so the log shows which PIE window reported */
	const TCHAR* MachineTag(const UWorld* World)
	{
		return (World && World->GetNetMode() == NM_Client) ? TEXT("[client]") : TEXT("[host]");
	}

	/** raf.Water.List: logs this machine's air volumes and each character's state, so a test can compare the windows in the log */
	void List(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const URafWaterSubsystem* const Water = URafWaterSubsystem::Get(World);
		if (!Water)
		{
			Ar.Log(TEXT("raf.Water.List: this world has no water subsystem. It needs a game or PIE world."));
			return;
		}

		const TCHAR* const Tag = MachineTag(World);
		UE_LOG(LogRaf, Display, TEXT("%s raf.Water.List: outside air volumes is %s; %d air volumes"), Tag,
			Water->IsWorldUnderwater() ? TEXT("water") : TEXT("air"), Water->GetAirVolumes().Num());

		for (const TWeakObjectPtr<URafAirVolumeComponent>& Entry : Water->GetAirVolumes())
		{
			const URafAirVolumeComponent* const Volume = Entry.Get();
			if (!Volume)
			{
				continue;
			}

			TArray<UPrimitiveComponent*> Shapes;
			Volume->GetShapes(Shapes);
			FBox Bounds(ForceInit);
			for (const UPrimitiveComponent* const Shape : Shapes)
			{
				Bounds += Shape->Bounds.GetBox();
			}
			UE_LOG(LogRaf, Display, TEXT("%s   volume %s: %d shapes, bounds from %s to %s"), Tag, *GetVolumeName(*Volume), Shapes.Num(),
				*Bounds.Min.ToCompactString(), *Bounds.Max.ToCompactString());
		}

		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			bool bInWater = false;
			const FString State = DescribeCharacter(*Water, **It, bInWater);
			UE_LOG(LogRaf, Display, TEXT("%s   %s at %s: %s"), Tag, *It->GetName(), *It->GetActorLocation().ToCompactString(), *State);
		}
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice ListCommand(
		TEXT("raf.Water.List"),
		TEXT("raf.Water.List: logs to LogRaf, from this machine's state, whether the world outside air volumes is water, every air volume with its shapes' bounds, and for each character whether it's in air (and which volume) or water, its movement mode and its net role."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&List));
#endif

	/** Draws one shape of an air volume where it is in the world, in front of everything: shapes reach the walls' outer faces */
	void DrawShape(const UWorld* World, const UPrimitiveComponent& Shape, const FColor& Color)
	{
		const FTransform& Transform = Shape.GetComponentTransform();
		if (const UBoxComponent* const Box = Cast<UBoxComponent>(&Shape))
		{
			DrawDebugBox(World, Transform.GetLocation(), Box->GetScaledBoxExtent(), Transform.GetRotation(), Color, false, -1.0f, SDPG_Foreground);
		}
		else if (const USphereComponent* const Sphere = Cast<USphereComponent>(&Shape))
		{
			DrawDebugSphere(World, Transform.GetLocation(), Sphere->GetScaledSphereRadius(), 16, Color, false, -1.0f, SDPG_Foreground);
		}
		else if (const UCapsuleComponent* const Capsule = Cast<UCapsuleComponent>(&Shape))
		{
			DrawDebugCapsule(World, Transform.GetLocation(), Capsule->GetScaledCapsuleHalfHeight(), Capsule->GetScaledCapsuleRadius(), Transform.GetRotation(), Color, false, -1.0f, SDPG_Foreground);
		}
		else
		{
			// a static mesh's simple collision, or any other shape: its bounds
			DrawDebugBox(World, Shape.Bounds.Origin, Shape.Bounds.BoxExtent, Color, false, -1.0f, SDPG_Foreground);
		}
	}
}

URafWaterSubsystem* URafWaterSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* const World = (GEngine && WorldContext) ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<URafWaterSubsystem>() : nullptr;
}

bool URafWaterSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

bool URafWaterSubsystem::IsInWater(const FVector& Point) const
{
	TArray<URafAirVolumeComponent*, TInlineAllocator<4>> Volumes;
	FindAirVolumesAt(Point, Volumes);

	// outside every volume the world decides. Inside, the volumes do, and air wins where they overlap
	if (Volumes.IsEmpty())
	{
		return bWorldUnderwater;
	}
	for (const URafAirVolumeComponent* const Volume : Volumes)
	{
		if (Volume->HasAirAt(Point))
		{
			return false;
		}
	}
	return true;
}

URafAirVolumeComponent* URafWaterSubsystem::FindAirVolumeAt(const FVector& Point) const
{
	TArray<URafAirVolumeComponent*, TInlineAllocator<4>> Volumes;
	FindAirVolumesAt(Point, Volumes);
	return Volumes.IsEmpty() ? nullptr : Volumes[0];
}

void URafWaterSubsystem::SetWorldUnderwater(bool bUnderwater)
{
	bWorldUnderwater = bUnderwater;
}

APhysicsVolume* URafWaterSubsystem::GetWaterPhysicsVolume() const
{
	return WaterPhysicsVolume;
}

void URafWaterSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// each machine makes its own: it's the same everywhere and has no state, so nothing replicates or saves it. Before
	// any actor begins play or the world save restores anyone
	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags |= RF_Transient;
	WaterPhysicsVolume = InWorld.SpawnActor<ARafWaterPhysicsVolume>(SpawnParams);
	if (!WaterPhysicsVolume)
	{
		UE_LOG(LogRaf, Error, TEXT("RafWaterSubsystem: couldn't spawn the water physics volume, so nobody can swim in %s."), *InWorld.GetMapName());
	}
}

void URafWaterSubsystem::RegisterAirVolume(URafAirVolumeComponent& Volume)
{
	AirVolumes.AddUnique(&Volume);
}

void URafWaterSubsystem::UnregisterAirVolume(URafAirVolumeComponent& Volume)
{
	AirVolumes.RemoveAll([&Volume](const TWeakObjectPtr<URafAirVolumeComponent>& Entry) { return !Entry.IsValid() || Entry.Get() == &Volume; });
}

void URafWaterSubsystem::FindAirVolumesAt(const FVector& Point, TArray<URafAirVolumeComponent*, TInlineAllocator<4>>& OutVolumes) const
{
	const UWorld* const World = GetWorld();
	if (!World)
	{
		return;
	}

	// an object query matches on the shape's object type alone, so the preset can ignore every channel
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Point, FQuat::Identity, FCollisionObjectQueryParams(RafObjectChannel_AirVolume),
		FCollisionShape::MakeSphere(RafWater::PointRadius), FCollisionQueryParams(SCENE_QUERY_STAT(RafAirVolume), false));

	for (const FOverlapResult& Overlap : Overlaps)
	{
		UPrimitiveComponent* const Shape = Overlap.GetComponent();
		if (URafAirVolumeComponent* const Volume = URafAirVolumeComponent::FindVolumeOf(Shape))
		{
			OutVolumes.AddUnique(Volume);
		}
		else if (Shape && !WarnedShapes.Contains(Shape))
		{
			// the preset alone holds no air, and the air volume's own checks can't see a shape outside every volume
			WarnedShapes.Add(Shape);
			UE_LOG(LogRaf, Warning, TEXT("%s: %s has the %s preset but no air volume above it, so it holds no air."),
				*GetNameSafe(Shape->GetOwner()), *Shape->GetName(), *URafAirVolumeComponent::ShapeCollisionProfile.ToString());
		}
	}
}

void URafWaterSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

#if !UE_BUILD_SHIPPING
	if (RafWater::CVarDebugWater.GetValueOnGameThread())
	{
		DrawDebug();
	}
#endif
}

TStatId URafWaterSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URafWaterSubsystem, STATGROUP_Tickables);
}

void URafWaterSubsystem::DrawDebug() const
{
#if ENABLE_DRAW_DEBUG
	UWorld* const World = GetWorld();
	if (!World)
	{
		return;
	}

	for (const TWeakObjectPtr<URafAirVolumeComponent>& Entry : AirVolumes)
	{
		const URafAirVolumeComponent* const Volume = Entry.Get();
		if (!Volume)
		{
			continue;
		}

		TArray<UPrimitiveComponent*> Shapes;
		Volume->GetShapes(Shapes);
		FBox Bounds(ForceInit);
		for (const UPrimitiveComponent* const Shape : Shapes)
		{
			RafWater::DrawShape(World, *Shape, FColor::Green);
			Bounds += Shape->Bounds.GetBox();
		}

		// at the top, clear of raf.VehicleParts.Debug's label at the hull's center. 0 draws for one frame; a negative duration
		// would never expire
		const FVector LabelLocation = Bounds.IsValid ? FVector(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z) : Volume->GetComponentLocation();
		DrawDebugString(World, LabelLocation, RafWater::GetVolumeName(*Volume), nullptr, FColor::Green, 0.0f, true);
	}

	for (TActorIterator<ACharacter> It(World); It; ++It)
	{
		const ACharacter* const Character = *It;
		bool bInWater = false;
		const FString Label = RafWater::DescribeCharacter(*this, *Character, bInWater);

		const double HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		DrawDebugString(World, Character->GetActorLocation() + FVector(0.0, 0.0, HalfHeight + RafWater::DebugLabelHeight), Label, nullptr,
			bInWater ? FColor::Cyan : FColor::Green, 0.0f, true);
	}
#endif
}
