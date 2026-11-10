#include "RafTerrainSurfaces.h"
#include "RafBiomeLibrary.h"
#include "RafBiomeSubsystem.h"
#include "Raf.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

const FName FRafTerrainSurfaces::SurfaceTableParameterName(TEXT("SurfaceTable"));
const FName FRafTerrainSurfaces::SurfaceTableWidthParameterName(TEXT("SurfaceTableWidth"));

void FRafTerrainSurfaces::Build(const URafBiomeLibrary* Library, int32 Seed, UMaterialInterface* TerrainMaterial, UObject& Owner, FRafBiomeAssets& OutAssets)
{
	Field.Reset();

	if (Library)
	{
		Field = MakeShared<const FRafBiomeField>(*Library, Seed, OutAssets);

		// one float pixel per column and row, read point by point, never filtered or compressed
		const int32 Width = Field->GetTableWidth();
		const TArray<FLinearColor>& Pixels = Field->GetTable();
		SurfaceTable = UTexture2D::CreateTransient(Width, FRafBiomeField::TableRows, PF_A32B32G32R32F);
		if (SurfaceTable)
		{
			SurfaceTable->SRGB = false;
			SurfaceTable->Filter = TF_Nearest;
			SurfaceTable->AddressX = TA_Clamp;
			SurfaceTable->AddressY = TA_Clamp;
			FTexture2DMipMap& Mip = SurfaceTable->GetPlatformData()->Mips[0];
			void* const Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
			FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num() * sizeof(FLinearColor));
			Mip.BulkData.Unlock();
			SurfaceTable->UpdateResource();
		}

		if (!TerrainMaterial)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: Biome Library is set but Terrain Material isn't, so the terrain shows the engine's default material instead of its surfaces. Use M_Terrain."), *Owner.GetName());
		}
		else
		{
			UTexture* ExistingTable = nullptr;
			if (!TerrainMaterial->GetTextureParameterValue(FHashedMaterialParameterInfo(SurfaceTableParameterName), ExistingTable))
			{
				UE_LOG(LogRaf, Warning, TEXT("%s: Terrain Material %s has no %s texture parameter, so it can't show the biomes' surfaces. Use M_Terrain."),
					*Owner.GetName(), *TerrainMaterial->GetName(), *SurfaceTableParameterName.ToString());
			}

			if (!MaterialInstance || MaterialInstance->Parent != TerrainMaterial)
			{
				MaterialInstance = UMaterialInstanceDynamic::Create(TerrainMaterial, &Owner);
			}
			MaterialInstance->SetTextureParameterValue(SurfaceTableParameterName, SurfaceTable);
			MaterialInstance->SetScalarParameterValue(SurfaceTableWidthParameterName, static_cast<float>(Width));
		}
	}

	++Version;
}

void FRafTerrainSurfaces::Reset()
{
	Field.Reset();
}

bool FRafTerrainSurfaces::UpdateView()
{
	const ERafBiomeView RequestedView = URafBiomeSubsystem::GetRequestedView();
	if (!Field.IsValid() || RequestedView == View)
	{
		return false;
	}

	View = RequestedView;
	++Version;
	return true;
}

UMaterialInterface* FRafTerrainSurfaces::GetMaterial(UMaterialInterface* TerrainMaterial) const
{
	if (MaterialInstance)
	{
		return MaterialInstance;
	}
	return TerrainMaterial;
}
