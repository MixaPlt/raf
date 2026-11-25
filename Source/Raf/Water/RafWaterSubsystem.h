#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RafWaterSubsystem.generated.h"

class APhysicsVolume;
class ARafWaterPhysicsVolume;
class URafAirVolumeComponent;

/**
 *  Says where water is and where air is, by the same rule on every machine. Air is declared by air volumes
 *  (URafAirVolumeComponent); while a world generator plays, everything outside them is water. Holds the water physics
 *  volume that swimmers report to the engine's movement. Draws raf.Water.Debug.
 */
UCLASS()
class URafWaterSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:

	/** Returns the water subsystem of WorldContext's world, or null */
	static URafWaterSubsystem* Get(const UObject* WorldContext);

	/** Returns whether Point is in water. The same rule on every machine. */
	UFUNCTION(BlueprintPure, Category="Water")
	bool IsInWater(const FVector& Point) const;

	/** Returns the air volume Point is inside, or null. Where volumes overlap, either. */
	UFUNCTION(BlueprintPure, Category="Water")
	URafAirVolumeComponent* FindAirVolumeAt(const FVector& Point) const;

	/** Every machine: sets whether everything outside air volumes is water. The world generator turns it on while it plays. */
	void SetWorldUnderwater(bool bUnderwater);

	/** Returns whether everything outside air volumes is water */
	bool IsWorldUnderwater() const { return bWorldUnderwater; }

	/** Called by an air volume when it begins play */
	void RegisterAirVolume(URafAirVolumeComponent& Volume);

	/** Called by an air volume when it ends play */
	void UnregisterAirVolume(URafAirVolumeComponent& Volume);

	/** Returns the air volumes in play on this machine */
	const TArray<TWeakObjectPtr<URafAirVolumeComponent>>& GetAirVolumes() const { return AirVolumes; }

	/** Returns the physics volume a character in water reports to the engine's movement, or null before play starts */
	APhysicsVolume* GetWaterPhysicsVolume() const;

	//~ Begin UTickableWorldSubsystem
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	//~ End UTickableWorldSubsystem

protected:

	/** Only game and PIE worlds have water */
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:

	/** Fills OutVolumes with the air volumes whose shapes contain Point */
	void FindAirVolumesAt(const FVector& Point, TArray<URafAirVolumeComponent*, TInlineAllocator<4>>& OutVolumes) const;

	/** Draws the air volumes and each character's state for raf.Water.Debug */
	void DrawDebug() const;

	/** Air volumes in play */
	TArray<TWeakObjectPtr<URafAirVolumeComponent>> AirVolumes;

	/** Whether everything outside air volumes is water */
	bool bWorldUnderwater = false;

	/** Shapes with the AirVolume preset and no air volume above them, already warned about */
	mutable TSet<TWeakObjectPtr<UPrimitiveComponent>> WarnedShapes;

	/** The water the engine's movement sees. Spawned on each machine when play starts; not replicated or saved. */
	UPROPERTY(Transient)
	TObjectPtr<ARafWaterPhysicsVolume> WaterPhysicsVolume;
};
