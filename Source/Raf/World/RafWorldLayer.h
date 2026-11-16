#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "HAL/PlatformTime.h"
#include "Misc/ScopeRWLock.h"
#include "Templates/Function.h"
#include <atomic>

/** What a layer has built and kept, for raf.World.Layers */
struct FRafLayerStats
{
	/** Pieces kept now */
	int32 PieceCount = 0;

	/** Memory those pieces take, roughly */
	int64 Bytes = 0;

	/** Pieces built since the layer was made, including ones built again after the cache was emptied */
	int64 BuildCount = 0;

	/** Seconds those builds took in all, on whichever threads built them */
	double BuildSeconds = 0.0;

	/** Reads the cache served without a build */
	int64 HitCount = 0;

	/** Times the cache was emptied for growing past its limit */
	int64 EmptiedCount = 0;
};

/**
 *  A layer: one kind of generated data, built in pieces by key. Every piece is a pure function of the seed, the
 *  settings and earlier layers, so it comes out the same whichever machine or thread builds it, in whatever order, and
 *  it never changes once built. The stages of a layer are the ordered steps that build one piece. A layer keeps its
 *  pieces in a TRafLayerCache, built on demand by whatever needs them. The tools see every layer through this
 *  interface (raf.World.Layers, raf.World.Verify). See the World README's "Plan: generation by layers".
 */
class IRafWorldLayer
{
public:

	virtual ~IRafWorldLayer() = default;

	/** Returns the layer's name, for the log */
	virtual const TCHAR* GetName() const = 0;

	/** Returns what the layer has built and kept */
	virtual FRafLayerStats GetStats() const = 0;

	/**
	 *  Builds every kept piece again from scratch, without touching this layer's cache, and compares each with the kept
	 *  one. Earlier layers are read through their caches, so check them first. Returns how many it compared, and adds a
	 *  description of each that differs to OutMismatches. A mismatch means a piece depends on more than its inputs, such
	 *  as which thread built it or what was built before. Pieces the cache dropped when it was emptied aren't checked.
	 */
	virtual int32 Verify(TArray<FString>& OutMismatches) const = 0;
};

/**
 *  The pieces of a layer by key, built on demand by whatever needs them, on any thread, and kept for whatever needs
 *  them next. A piece is built without the lock held, so other threads keep reading meanwhile. Two threads may build
 *  the same piece at once; the first one kept wins, which changes nothing, since a piece depends only on its key. Past
 *  MaxPieces the cache is emptied: every piece can be built again, so emptying it costs only time.
 */
template<typename KeyType, typename PieceType>
class TRafLayerCache
{
public:

	explicit TRafLayerCache(int32 InMaxPieces)
		: MaxPieces(FMath::Max(InMaxPieces, 1))
	{
	}

	/** Returns the piece at Key, building it with Build when it isn't kept */
	TSharedRef<const PieceType> Get(const KeyType& Key, TFunctionRef<TSharedRef<const PieceType>()> Build) const
	{
		{
			FReadScopeLock ReadLock(Lock);
			if (const TSharedRef<const PieceType>* const Found = Pieces.Find(Key))
			{
				HitCount.fetch_add(1, std::memory_order_relaxed);
				return *Found;
			}
		}

		const uint64 StartCycles = FPlatformTime::Cycles64();
		const TSharedRef<const PieceType> Built = Build();
		BuildCycles.fetch_add(FPlatformTime::Cycles64() - StartCycles, std::memory_order_relaxed);
		BuildCount.fetch_add(1, std::memory_order_relaxed);

		// past the limit the old pieces move out here and are freed once the lock is released, so readers don't wait on
		// thousands of frees. Readers hold their own references, so pieces in use outlive it.
		TMap<KeyType, TSharedRef<const PieceType>> Emptied;
		{
			FWriteScopeLock WriteLock(Lock);
			// another thread may have kept the same piece meanwhile, and the two are equal
			if (const TSharedRef<const PieceType>* const Found = Pieces.Find(Key))
			{
				return *Found;
			}
			if (Pieces.Num() >= MaxPieces)
			{
				Emptied = MoveTemp(Pieces);
				EmptiedCount.fetch_add(1, std::memory_order_relaxed);
			}
			Pieces.Add(Key, Built);
		}
		return Built;
	}

	/** Returns every piece kept now, with its key, for checking them */
	TArray<TPair<KeyType, TSharedRef<const PieceType>>> GetAll() const
	{
		FReadScopeLock ReadLock(Lock);
		TArray<TPair<KeyType, TSharedRef<const PieceType>>> All;
		All.Reserve(Pieces.Num());
		for (const TPair<KeyType, TSharedRef<const PieceType>>& Pair : Pieces)
		{
			All.Emplace(Pair.Key, Pair.Value);
		}
		return All;
	}

	/** Returns the counts, taking PieceBytes as each piece's memory */
	FRafLayerStats GetStats(int64 PieceBytes) const
	{
		FRafLayerStats Stats;
		{
			FReadScopeLock ReadLock(Lock);
			Stats.PieceCount = Pieces.Num();
		}
		Stats.Bytes = Stats.PieceCount * PieceBytes;
		Stats.BuildCount = BuildCount.load(std::memory_order_relaxed);
		Stats.BuildSeconds = FPlatformTime::ToSeconds64(BuildCycles.load(std::memory_order_relaxed));
		Stats.HitCount = HitCount.load(std::memory_order_relaxed);
		Stats.EmptiedCount = EmptiedCount.load(std::memory_order_relaxed);
		return Stats;
	}

private:

	/** Most pieces kept before the cache is emptied */
	const int32 MaxPieces;

	/** Guards Pieces: shared while finding, exclusive while keeping, and never held while building */
	mutable FRWLock Lock;

	/** The pieces kept, by key */
	mutable TMap<KeyType, TSharedRef<const PieceType>> Pieces;

	/** Counts for raf.World.Layers */
	mutable std::atomic<int64> HitCount{ 0 };
	mutable std::atomic<int64> BuildCount{ 0 };
	mutable std::atomic<uint64> BuildCycles{ 0 };
	mutable std::atomic<int64> EmptiedCount{ 0 };
};
