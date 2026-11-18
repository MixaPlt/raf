#pragma once

#include "CoreMinimal.h"
#include "Async/ManualResetEvent.h"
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

	/** Memory those pieces take, as they count it, with the cache's own share */
	int64 Bytes = 0;

	/** Pieces built since the layer was made, including ones built again after the cache was emptied */
	int64 BuildCount = 0;

	/**
	 *  Seconds those builds took in all, on whichever threads built them, less the time they spent building or waiting for
	 *  earlier layers' pieces, which those layers count
	 */
	double BuildSeconds = 0.0;

	/** Reads the cache served without a build */
	int64 HitCount = 0;

	/** Reads that waited for another thread to finish building the same piece, rather than build it again */
	int64 WaitCount = 0;

	/** Seconds those reads waited, in all */
	double WaitSeconds = 0.0;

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
	 *  What pieces must agree on among themselves goes in CheckAgreement, not here.
	 */
	virtual int32 Verify(TArray<FString>& OutMismatches) const = 0;

	/**
	 *  Checks what the kept pieces must agree on among themselves, beyond each building the same again, and adds a
	 *  description of each problem to OutProblems. A problem means a bug in how pieces are built, not that they depend
	 *  on the thread or the order. Most layers have nothing to check.
	 */
	virtual void CheckAgreement(TArray<FString>& OutProblems) const {}

	/** Returns a sentence on what's particular to this layer's pieces, for raf.World.Layers, or nothing */
	virtual FString GetDetails() const { return FString(); }
};

/**
 *  Cycles the current thread has spent, inside the layer build it's running, building or waiting for other layers'
 *  pieces. Every TRafLayerCache shares it, so a build's own time leaves out the earlier layers it needed.
 */
inline uint64& GetRafLayerNestedCycles()
{
	static thread_local uint64 Cycles = 0;
	return Cycles;
}

/**
 *  The pieces of a layer by key, built on demand by whatever needs them, on any thread, and kept for whatever needs
 *  them next. A piece is built without the lock held, so other threads keep reading meanwhile, and built once: a thread
 *  that needs a piece another thread is building waits for it. That can't deadlock, because a build reads only earlier
 *  layers, never its own. Past MaxBytes the cache is emptied: every piece can be built again, so emptying it costs
 *  only time.
 *
 *  PieceType must have `int64 GetAllocatedBytes() const`, the memory a piece takes, for the limit and the stats.
 */
template<typename KeyType, typename PieceType>
class TRafLayerCache
{
public:

	explicit TRafLayerCache(int64 InMaxBytes)
		: MaxBytes(FMath::Max<int64>(InMaxBytes, 1))
	{
	}

	/** Returns the piece at Key, building it with Build when it isn't kept, or waiting for the thread that's building it */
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

		// kept meanwhile, being built by another thread, or this thread's to build
		TSharedPtr<FFlight> Flight;
		bool bBuildHere = false;
		{
			FWriteScopeLock WriteLock(Lock);
			if (const TSharedRef<const PieceType>* const Found = Pieces.Find(Key))
			{
				HitCount.fetch_add(1, std::memory_order_relaxed);
				return *Found;
			}
			if (const TSharedRef<FFlight>* const Existing = Flights.Find(Key))
			{
				Flight = *Existing;
			}
			else
			{
				Flight = Flights.Add(Key, MakeShared<FFlight>());
				bBuildHere = true;
			}
		}
		if (!bBuildHere)
		{
			// a build this thread is running doesn't count the wait as its own work
			const uint64 WaitStart = FPlatformTime::Cycles64();
			Flight->Done.Wait();
			const uint64 Waited = FPlatformTime::Cycles64() - WaitStart;
			WaitCount.fetch_add(1, std::memory_order_relaxed);
			WaitCycles.fetch_add(Waited, std::memory_order_relaxed);
			GetRafLayerNestedCycles() += Waited;
			return Flight->Piece.ToSharedRef();
		}

		// timed without the earlier layers' pieces it builds or waits for, which count for them, and then counted whole
		// for any build this one runs inside
		uint64& Nested = GetRafLayerNestedCycles();
		const uint64 OuterNested = Nested;
		Nested = 0;
		const uint64 StartCycles = FPlatformTime::Cycles64();
		const TSharedRef<const PieceType> Built = Build();
		const uint64 Elapsed = FPlatformTime::Cycles64() - StartCycles;
		BuildCycles.fetch_add(Elapsed - FMath::Min(Nested, Elapsed), std::memory_order_relaxed);
		Nested = OuterNested + Elapsed;
		BuildCount.fetch_add(1, std::memory_order_relaxed);
		const int64 PieceBytes = Built->GetAllocatedBytes() + OverheadBytes;

		// past the limit the old pieces move out here and are freed once the lock is released, so readers don't wait on
		// thousands of frees. Readers hold their own references, so pieces in use outlive it.
		TMap<KeyType, TSharedRef<const PieceType>> Emptied;
		{
			FWriteScopeLock WriteLock(Lock);
			if (!Pieces.IsEmpty() && KeptBytes + PieceBytes > MaxBytes)
			{
				Emptied = MoveTemp(Pieces);
				KeptBytes = 0;
				EmptiedCount.fetch_add(1, std::memory_order_relaxed);
			}
			Pieces.Add(Key, Built);
			KeptBytes += PieceBytes;
			Flight->Piece = Built;
			Flights.Remove(Key);
		}
		// after the lock, so the waiters woken find it free
		Flight->Done.Notify();
		return Built;
	}

	/** Returns the piece at Key if it's kept, without building it */
	TSharedPtr<const PieceType> Find(const KeyType& Key) const
	{
		FReadScopeLock ReadLock(Lock);
		const TSharedRef<const PieceType>* const Found = Pieces.Find(Key);
		return Found ? TSharedPtr<const PieceType>(*Found) : nullptr;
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

	/** Returns the counts */
	FRafLayerStats GetStats() const
	{
		FRafLayerStats Stats;
		{
			FReadScopeLock ReadLock(Lock);
			Stats.PieceCount = Pieces.Num();
			Stats.Bytes = KeptBytes;
		}
		Stats.BuildCount = BuildCount.load(std::memory_order_relaxed);
		Stats.BuildSeconds = FPlatformTime::ToSeconds64(BuildCycles.load(std::memory_order_relaxed));
		Stats.HitCount = HitCount.load(std::memory_order_relaxed);
		Stats.WaitCount = WaitCount.load(std::memory_order_relaxed);
		Stats.WaitSeconds = FPlatformTime::ToSeconds64(WaitCycles.load(std::memory_order_relaxed));
		Stats.EmptiedCount = EmptiedCount.load(std::memory_order_relaxed);
		return Stats;
	}

private:

	/** A piece being built: the thread building it sets Piece, then Done, and threads that need it meanwhile wait on Done */
	struct FFlight
	{
		UE::FManualResetEvent Done;
		TSharedPtr<const PieceType> Piece;
	};

	/** What a kept piece costs beyond its own memory, roughly: its entry in the map and its shared reference's controller */
	static constexpr int64 OverheadBytes = sizeof(KeyType) + sizeof(TSharedRef<const PieceType>) + 32;

	/** Memory the kept pieces may take before the cache is emptied */
	const int64 MaxBytes;

	/** Guards Pieces, Flights and KeptBytes: shared while finding, exclusive while changing, and never held while building */
	mutable FRWLock Lock;

	/** The pieces kept, by key */
	mutable TMap<KeyType, TSharedRef<const PieceType>> Pieces;

	/** The pieces being built now, by key */
	mutable TMap<KeyType, TSharedRef<FFlight>> Flights;

	/** Memory the kept pieces take, with OverheadBytes each */
	mutable int64 KeptBytes = 0;

	/** Counts for raf.World.Layers */
	mutable std::atomic<int64> HitCount{ 0 };
	mutable std::atomic<int64> WaitCount{ 0 };
	mutable std::atomic<uint64> WaitCycles{ 0 };
	mutable std::atomic<int64> BuildCount{ 0 };
	mutable std::atomic<uint64> BuildCycles{ 0 };
	mutable std::atomic<int64> EmptiedCount{ 0 };
};
