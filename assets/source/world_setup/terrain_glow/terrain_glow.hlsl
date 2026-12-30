// Scene-referred neighborhood spill. SceneTexture nodes undo pre-exposure on
// PostProcessInput0; custom SceneTextureLookup does not, so taps undo it here.
// SceneTextureLookup takes buffer UVs, not viewport UVs.

float3 Scene = SceneColor.rgb;
float Depth = SceneDepth.r;
float Stencil = CustomStencil.r;
float CustomZ = CustomDepth.r;

// Exclude a stenciled pixel only when that custom-depth surface is the visible one.
bool bCenterExcluded = (Stencil > 0.5) && (CustomZ > 0.0) && (CustomZ <= Depth + 12.0);

float3 Spill = float3(0.0, 0.0, 0.0);
float AspectSafe = max(Aspect, 0.01);
float Radius = max(Spread, 0.0);
float2 Pixel = ViewportUV * View.ViewSizeAndInvSize.xy;
float Ign = frac(52.9829189 * frac(dot(Pixel, float2(0.06711056, 0.00583715))));
float Rot = Ign * 6.28318530718;
float3 SunDir = normalize(SunDirection.xyz);
float ThresholdSafe = max(Threshold, 0.05);
// White ground under the full sun peaks near 15. Unlit beams and lamps go higher.
float MaxDiffuseLuma = 16.0;

[unroll]
for (int i = 0; i < 12; i++)
{
	float Ring = sqrt((float(i) + 0.5) / 12.0);
	float Angle = float(i) * 2.39996322973 + Rot;
	float2 SampleViewport = ViewportUV + float2(cos(Angle) * Radius * Ring / AspectSafe, sin(Angle) * Radius * Ring);
	if (SampleViewport.x < 0.0 || SampleViewport.x > 1.0 || SampleViewport.y < 0.0 || SampleViewport.y > 1.0)
	{
		continue;
	}

	float2 DepthUV = GlowBufferUV(SampleViewport, 1);
	float SampleDepth = SceneTextureLookup(DepthUV, 1, false).r;
	if (SampleDepth >= 4900000.0)
	{
		continue;
	}

	float2 StencilUV = GlowBufferUV(SampleViewport, 25);
	float SampleStencil = SceneTextureLookup(StencilUV, 25, false).r;
	float2 CustomUV = GlowBufferUV(SampleViewport, 13);
	float SampleCustomZ = SceneTextureLookup(CustomUV, 13, false).r;
	bool bSampleExcluded = (SampleStencil > 0.5) && (SampleCustomZ > 0.0) && (SampleCustomZ <= SampleDepth + 12.0);
	if (bSampleExcluded)
	{
		continue;
	}

	if (FlashlightOn > 0.5 && SampleDepth < FlashlightSkipCm)
	{
		continue;
	}

	float2 ColorUV = GlowBufferUV(SampleViewport, 14);
	float3 SampleRGB = SceneTextureLookup(ColorUV, 14, true).rgb * View.OneOverPreExposure;
	float2 NormalUV = GlowBufferUV(SampleViewport, 8);
	float3 Normal = normalize(SceneTextureLookup(NormalUV, 8, false).rgb);
	float NdotL = saturate(dot(Normal, SunDir));
	if (NdotL <= 0.02)
	{
		continue;
	}

	float Luma = dot(SampleRGB, float3(0.2126, 0.7152, 0.0722));
	float MaxC = max(SampleRGB.r, max(SampleRGB.g, SampleRGB.b));
	float MinC = min(SampleRGB.r, min(SampleRGB.g, SampleRGB.b));
	float Sat = (MaxC - MinC) / max(MaxC, 1.0e-3);
	// Mining beam is unlit blue, reach 6 m. Reject saturated or implausibly bright taps.
	bool bBlueBeam = (SampleRGB.b > SampleRGB.r * 1.25) && (SampleRGB.b > SampleRGB.g * 1.05) && (Sat > 0.28) && (SampleRGB.b > 0.18);
	bool bTooBright = (Luma > MaxDiffuseLuma) || (MaxC > 20.0);
	if (bBlueBeam || bTooBright)
	{
		continue;
	}

	float Excess = max(Luma - ThresholdSafe, 0.0);
	float Linear = Excess / (Excess + ThresholdSafe);
	float Weight = Linear * saturate(NdotL * 2.0) * (1.5 - Ring);
	Spill += SampleRGB * Weight;
}

float Amount = max(GlowAmount, 0.0);
// Averaging over every tap keeps the falloff soft past edges.
float3 Aura = Spill * (2.0 / 12.0) * Amount * float3(1.0, 0.97, 0.90);
// Do not paint spill onto the visible suit, held items, converter, or drop pod.
float SelfMask = bCenterExcluded ? 0.0 : 1.0;
return Scene + Aura * SelfMask;
