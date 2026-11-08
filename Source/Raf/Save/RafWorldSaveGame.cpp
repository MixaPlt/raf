#include "RafWorldSaveGame.h"
#include "Serialization/CustomVersion.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UObject/UnrealType.h"
#include "Raf.h"

namespace RafWorldSaveGamePrivate
{
	/** Layout of what WriteFields writes: a version header, then the fields. Change it only with a way to read the old one. */
	constexpr int32 FieldsFormat = 1;
}

void URafWorldSaveGame::WriteFields(const UObject& Object, TArray<uint8>& OutData)
{
	// the fields first: the header records the engine versions they used, which are only known afterwards
	TArray<uint8> Fields;
	FMemoryWriter FieldsWriter(Fields, true);
	{
		// object references become paths, so they survive the trip to disk
		FObjectAndNameAsStringProxyArchive Archive(FieldsWriter, false);
		Archive.ArIsSaveGame = true;

		// values equal to the defaults are written too, so changing a default later never changes a saved value
		Archive.ArNoDelta = true;

		// only the reflected fields, never a class's own Serialize code, which can differ between editor and packaged builds
		Object.SerializeScriptProperties(Archive);
	}

	// tagged fields are read according to the versions they were written with, so a save survives engine upgrades.
	// A saving archive collects only the custom versions its serialization used, which keeps this small
	int32 Format = RafWorldSaveGamePrivate::FieldsFormat;
	FPackageFileVersion EngineVersion = FieldsWriter.UEVer();
	int32 LicenseeVersion = FieldsWriter.LicenseeUEVer();
	FCustomVersionContainer CustomVersions = FieldsWriter.GetCustomVersions();

	OutData.Reset();
	FMemoryWriter Writer(OutData, true);
	Writer << Format;
	Writer << EngineVersion;
	Writer << LicenseeVersion;
	CustomVersions.Serialize(Writer, ECustomVersionSerializationFormat::Latest);
	Writer.Serialize(Fields.GetData(), Fields.Num());
}

bool URafWorldSaveGame::ReadFields(UObject& Object, const TArray<uint8>& Data)
{
	if (Data.IsEmpty())
	{
		return true;
	}

	FMemoryReader Reader(Data, true);

	int32 Format = 0;
	Reader << Format;
	if (Reader.IsError() || Format != RafWorldSaveGamePrivate::FieldsFormat)
	{
		UE_LOG(LogRaf, Warning, TEXT("Save: can't read the saved fields of '%s' (format %d)"), *Object.GetPathName(), Format);
		return false;
	}

	FPackageFileVersion EngineVersion;
	int32 LicenseeVersion = 0;
	FCustomVersionContainer CustomVersions;
	Reader << EngineVersion;
	Reader << LicenseeVersion;
	CustomVersions.Serialize(Reader, ECustomVersionSerializationFormat::Latest);
	if (Reader.IsError())
	{
		UE_LOG(LogRaf, Warning, TEXT("Save: the saved fields of '%s' are damaged"), *Object.GetPathName());
		return false;
	}

	// set before the proxy is made, which takes the reader's state
	Reader.SetUEVer(EngineVersion);
	Reader.SetLicenseeUEVer(LicenseeVersion);
	Reader.SetCustomVersions(CustomVersions);

	FObjectAndNameAsStringProxyArchive Archive(Reader, true);
	Archive.ArIsSaveGame = true;
	Archive.ArNoDelta = true;

	// assets that were moved or renamed are found through their redirectors and [CoreRedirects]
	Archive.bResolveRedirectors = true;
	Archive.bResolveCoreRedirects = true;

	Object.SerializeScriptProperties(Archive);

	if (Archive.IsError() || Reader.IsError())
	{
		UE_LOG(LogRaf, Warning, TEXT("Save: some saved fields of '%s' couldn't be read"), *Object.GetPathName());
		return false;
	}

	return true;
}

bool URafWorldSaveGame::HasSaveGameFields(const UStruct* Class)
{
	if (!Class)
	{
		return false;
	}

	for (TFieldIterator<FProperty> It(Class); It; ++It)
	{
		if (It->HasAnyPropertyFlags(CPF_SaveGame))
		{
			return true;
		}
	}

	return false;
}
