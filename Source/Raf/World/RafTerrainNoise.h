#pragma once

#include "CoreMinimal.h"

/**
 *  Raf's own seeded noise, in double precision, shared by the terrain field and the biomes. Every function depends
 *  only on its arguments, so every machine gets the same values. FMath::PerlinNoise2D/3D works in float, can't be
 *  seeded and repeats every 256 units, which an endless world would show.
 *
 *  Changing any of these changes the terrain and biomes of every world, saved worlds included.
 */
namespace RafTerrainNoise
{
	/** SplitMix64's finalizer: spreads every bit of Value over the whole result */
	inline uint64 Mix(uint64 Value)
	{
		Value ^= Value >> 30;
		Value *= 0xBF58476D1CE4E5B9ull;
		Value ^= Value >> 27;
		Value *= 0x94D049BB133111EBull;
		Value ^= Value >> 31;
		return Value;
	}

	/** Hash of the lattice point X, Y in the noise layer LayerSeed */
	inline uint64 HashPoint(uint64 LayerSeed, int64 X, int64 Y)
	{
		return Mix(LayerSeed ^ Mix(static_cast<uint64>(X) ^ Mix(static_cast<uint64>(Y) + 0x9E3779B97F4A7C15ull)));
	}

	/** Hash of the lattice point X in the noise layer LayerSeed */
	inline uint64 HashPoint(uint64 LayerSeed, int64 X)
	{
		return Mix(LayerSeed ^ Mix(static_cast<uint64>(X) + 0x632BE59BD9B4E019ull));
	}

	/** Hash of the lattice point X, Y, Z in the noise layer LayerSeed */
	inline uint64 HashPoint(uint64 LayerSeed, int64 X, int64 Y, int64 Z)
	{
		return Mix(LayerSeed ^ Mix(static_cast<uint64>(X) ^ Mix(static_cast<uint64>(Y) ^ Mix(static_cast<uint64>(Z) + 0xD6E8FEB86659FD93ull))));
	}

	/** Maps 53 bits of a hash to [0, 1) */
	inline double ToUnit(uint64 Hash)
	{
		return static_cast<double>(Hash >> 11) * (1.0 / 9007199254740992.0);
	}

	/** Perlin's quintic fade curve: smooth in value, slope and curvature at lattice points */
	inline double Fade(double T)
	{
		return T * T * T * (T * (T * 6.0 - 15.0) + 10.0);
	}

	/** 16 evenly spaced unit directions for the 2D noise gradients */
	inline constexpr double GradientDirections[16][2] = {
		{ 1.0, 0.0 }, { 0.9238795325112867, 0.3826834323650898 }, { 0.7071067811865476, 0.7071067811865476 }, { 0.3826834323650898, 0.9238795325112867 },
		{ 0.0, 1.0 }, { -0.3826834323650898, 0.9238795325112867 }, { -0.7071067811865476, 0.7071067811865476 }, { -0.9238795325112867, 0.3826834323650898 },
		{ -1.0, 0.0 }, { -0.9238795325112867, -0.3826834323650898 }, { -0.7071067811865476, -0.7071067811865476 }, { -0.3826834323650898, -0.9238795325112867 },
		{ 0.0, -1.0 }, { 0.3826834323650898, -0.9238795325112867 }, { 0.7071067811865476, -0.7071067811865476 }, { 0.9238795325112867, -0.3826834323650898 }
	};

	/** The 12 edge directions of a cube, Perlin's gradients for 3D noise */
	inline constexpr double GradientDirections3D[12][3] = {
		{ 1.0, 1.0, 0.0 }, { -1.0, 1.0, 0.0 }, { 1.0, -1.0, 0.0 }, { -1.0, -1.0, 0.0 },
		{ 1.0, 0.0, 1.0 }, { -1.0, 0.0, 1.0 }, { 1.0, 0.0, -1.0 }, { -1.0, 0.0, -1.0 },
		{ 0.0, 1.0, 1.0 }, { 0.0, -1.0, 1.0 }, { 0.0, 1.0, -1.0 }, { 0.0, -1.0, -1.0 }
	};

	/** Dot product of the gradient at lattice point X, Y with the offset Dx, Dy from it */
	inline double Gradient2D(uint64 LayerSeed, int64 X, int64 Y, double Dx, double Dy)
	{
		const double* const Direction = GradientDirections[HashPoint(LayerSeed, X, Y) & 15];
		return Direction[0] * Dx + Direction[1] * Dy;
	}

	/** Dot product of the gradient at lattice point X, Y, Z with the offset Dx, Dy, Dz from it */
	inline double Gradient3D(uint64 LayerSeed, int64 X, int64 Y, int64 Z, double Dx, double Dy, double Dz)
	{
		const double* const Direction = GradientDirections3D[HashPoint(LayerSeed, X, Y, Z) % 12];
		return Direction[0] * Dx + Direction[1] * Dy + Direction[2] * Dz;
	}

	/** 2D gradient (Perlin) noise, roughly in -1..1, with features about one unit apart */
	inline double Perlin2D(uint64 LayerSeed, double X, double Y)
	{
		const double FloorX = FMath::FloorToDouble(X);
		const double FloorY = FMath::FloorToDouble(Y);
		const int64 X0 = static_cast<int64>(FloorX);
		const int64 Y0 = static_cast<int64>(FloorY);
		const double Fx = X - FloorX;
		const double Fy = Y - FloorY;

		const double N00 = Gradient2D(LayerSeed, X0, Y0, Fx, Fy);
		const double N10 = Gradient2D(LayerSeed, X0 + 1, Y0, Fx - 1.0, Fy);
		const double N01 = Gradient2D(LayerSeed, X0, Y0 + 1, Fx, Fy - 1.0);
		const double N11 = Gradient2D(LayerSeed, X0 + 1, Y0 + 1, Fx - 1.0, Fy - 1.0);

		const double U = Fade(Fx);
		const double V = Fade(Fy);

		// with unit gradients 2D Perlin noise stays within about ±0.71, so scale it to about ±1
		return FMath::Lerp(FMath::Lerp(N00, N10, U), FMath::Lerp(N01, N11, U), V) * UE_DOUBLE_SQRT_2;
	}

	/** 3D gradient (Perlin) noise, roughly in -1..1, with features about one unit apart */
	inline double Perlin3D(uint64 LayerSeed, double X, double Y, double Z)
	{
		const double FloorX = FMath::FloorToDouble(X);
		const double FloorY = FMath::FloorToDouble(Y);
		const double FloorZ = FMath::FloorToDouble(Z);
		const int64 X0 = static_cast<int64>(FloorX);
		const int64 Y0 = static_cast<int64>(FloorY);
		const int64 Z0 = static_cast<int64>(FloorZ);
		const double Fx = X - FloorX;
		const double Fy = Y - FloorY;
		const double Fz = Z - FloorZ;

		const double N000 = Gradient3D(LayerSeed, X0, Y0, Z0, Fx, Fy, Fz);
		const double N100 = Gradient3D(LayerSeed, X0 + 1, Y0, Z0, Fx - 1.0, Fy, Fz);
		const double N010 = Gradient3D(LayerSeed, X0, Y0 + 1, Z0, Fx, Fy - 1.0, Fz);
		const double N110 = Gradient3D(LayerSeed, X0 + 1, Y0 + 1, Z0, Fx - 1.0, Fy - 1.0, Fz);
		const double N001 = Gradient3D(LayerSeed, X0, Y0, Z0 + 1, Fx, Fy, Fz - 1.0);
		const double N101 = Gradient3D(LayerSeed, X0 + 1, Y0, Z0 + 1, Fx - 1.0, Fy, Fz - 1.0);
		const double N011 = Gradient3D(LayerSeed, X0, Y0 + 1, Z0 + 1, Fx, Fy - 1.0, Fz - 1.0);
		const double N111 = Gradient3D(LayerSeed, X0 + 1, Y0 + 1, Z0 + 1, Fx - 1.0, Fy - 1.0, Fz - 1.0);

		const double U = Fade(Fx);
		const double V = Fade(Fy);
		const double W = Fade(Fz);

		const double Bottom = FMath::Lerp(FMath::Lerp(N000, N100, U), FMath::Lerp(N010, N110, U), V);
		const double Top = FMath::Lerp(FMath::Lerp(N001, N101, U), FMath::Lerp(N011, N111, U), V);
		return FMath::Lerp(Bottom, Top, W);
	}

	/** 1D gradient noise in -1..1, with features about one unit apart */
	inline double Perlin1D(uint64 LayerSeed, double X)
	{
		const double FloorX = FMath::FloorToDouble(X);
		const int64 X0 = static_cast<int64>(FloorX);
		const double Fx = X - FloorX;
		const double Slope0 = ToUnit(HashPoint(LayerSeed, X0)) * 2.0 - 1.0;
		const double Slope1 = ToUnit(HashPoint(LayerSeed, X0 + 1)) * 2.0 - 1.0;

		// 1D gradient noise stays within ±0.5, so scale it to ±1
		return FMath::Lerp(Slope0 * Fx, Slope1 * (Fx - 1.0), Fade(Fx)) * 2.0;
	}

	/** Layered 2D noise (fractional Brownian motion), roughly in -1..1. Each layer is twice as fine as the one before. */
	inline double Fbm2D(uint64 LayerSeed, double X, double Y, int32 Layers, double Roughness)
	{
		double Sum = 0.0;
		double Total = 0.0;
		double Amplitude = 1.0;
		double Frequency = 1.0;
		for (int32 Layer = 0; Layer < Layers; ++Layer)
		{
			Sum += Amplitude * Perlin2D(Mix(LayerSeed + Layer), X * Frequency, Y * Frequency);
			Total += Amplitude;
			Amplitude *= Roughness;
			Frequency *= 2.0;
		}
		return Total > 0.0 ? Sum / Total : 0.0;
	}

	/** Layered 3D noise (fractional Brownian motion), roughly in -1..1. Each layer is twice as fine as the one before. */
	inline double Fbm3D(uint64 LayerSeed, double X, double Y, double Z, int32 Layers, double Roughness)
	{
		double Sum = 0.0;
		double Total = 0.0;
		double Amplitude = 1.0;
		double Frequency = 1.0;
		for (int32 Layer = 0; Layer < Layers; ++Layer)
		{
			Sum += Amplitude * Perlin3D(Mix(LayerSeed + Layer), X * Frequency, Y * Frequency, Z * Frequency);
			Total += Amplitude;
			Amplitude *= Roughness;
			Frequency *= 2.0;
		}
		return Total > 0.0 ? Sum / Total : 0.0;
	}

	/** Layered ridge noise in 0..1, with sharp crests where the underlying noise crosses zero */
	inline double Ridged2D(uint64 LayerSeed, double X, double Y, int32 Layers)
	{
		double Sum = 0.0;
		double Total = 0.0;
		double Amplitude = 1.0;
		double Frequency = 1.0;
		for (int32 Layer = 0; Layer < Layers; ++Layer)
		{
			const double Ridge = FMath::Clamp(1.0 - FMath::Abs(Perlin2D(Mix(LayerSeed + Layer), X * Frequency, Y * Frequency)), 0.0, 1.0);
			Sum += Amplitude * Ridge * Ridge;
			Total += Amplitude;
			Amplitude *= 0.5;
			Frequency *= 2.0;
		}
		return Total > 0.0 ? Sum / Total : 0.0;
	}

	/** Like FMath::Min, but blends A and B where they're within Smoothing of each other (polynomial smooth minimum) */
	inline double SmoothMin(double A, double B, double Smoothing)
	{
		if (Smoothing <= 0.0)
		{
			return FMath::Min(A, B);
		}

		const double H = FMath::Max(Smoothing - FMath::Abs(A - B), 0.0) / Smoothing;
		return FMath::Min(A, B) - H * H * Smoothing * 0.25;
	}

	/** Small deterministic random number generator (SplitMix64), for placing worms */
	struct FRandom
	{
		uint64 State;

		explicit FRandom(uint64 InSeed) : State(InSeed) {}

		/** Returns 64 random bits */
		uint64 NextBits()
		{
			State += 0x9E3779B97F4A7C15ull;
			return Mix(State);
		}

		/** Returns a number in [0, 1) */
		double NextUnit()
		{
			return ToUnit(NextBits());
		}

		/** Returns a number in [Min, Max) */
		double Range(double Min, double Max)
		{
			return Min + (Max - Min) * NextUnit();
		}
	};
}
