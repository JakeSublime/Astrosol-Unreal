#ifndef ASTROSOL_BEAM_COMMON
#define ASTROSOL_BEAM_COMMON
// Shared helpers for the matter converter beam.
// Every vertex of SM_ConverterBeam carries its role in its position:
// x = along 0..10, y = across -10..10, z = element id.

float BeamHash(float n) { return frac(sin(n * 127.1 + 311.7) * 43758.5453); }

float BeamNoise(float2 p)
{
	float2 i = floor(p);
	float2 f = frac(p);
	f = f * f * (3.0 - 2.0 * f);
	float a = frac(sin(dot(i, float2(127.1, 311.7))) * 43758.5453);
	float b = frac(sin(dot(i + float2(1, 0), float2(127.1, 311.7))) * 43758.5453);
	float c = frac(sin(dot(i + float2(0, 1), float2(127.1, 311.7))) * 43758.5453);
	float d = frac(sin(dot(i + float2(1, 1), float2(127.1, 311.7))) * 43758.5453);
	return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

void BeamFrame(float3 axis, out float3 u, out float3 v)
{
	float3 up = abs(axis.z) < 0.95 ? float3(0, 0, 1) : float3(1, 0, 0);
	u = normalize(cross(up, axis));
	v = cross(axis, u);
}

// Comet-shaped pulses. s is distance in cm measured along the flow.
// Returns a bright head with a tail trailing behind it.
float BeamPulse(float s, float t, float speed)
{
	const float spacing = 70.0;
	float p = frac((s - t * speed) / spacing);
	float tail = saturate(p / 0.8);
	float head = tail * tail * tail * (1.0 - smoothstep(0.8, 0.95, p));
	return head;
}

// How wide the strands open along the beam.
float BeamEnvelope(float t01, float len)
{
	float d0 = t01 * len;
	float d1 = (1.0 - t01) * len;
	return smoothstep(0.0, 28.0, d0) * smoothstep(0.0, 22.0, d1);
}

#endif
