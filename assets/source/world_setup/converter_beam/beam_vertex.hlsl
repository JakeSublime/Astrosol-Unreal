// Places one vertex of the beam. Inputs:
// P local position, Beam xyz end offset, w length
// Cam xyz camera offset, w width scale
// Flow x time, y direction (+1 out, -1 in), z fade, w 1 when hitting a surface
// Surf xyz surface normal, w heat 0..1
// Look x brightness, y reach 0..1, z pulse speed cm/s
// Ring x radius of the circle on the surface, in cm
// Returns the offset from the muzzle. Data carries what the pixel shader needs.

float along = P.x * 0.1;
float across = P.y * 0.1;
float id = floor(P.z + 0.5);
float len = max(Beam.w, 1.0);
float3 axis = Beam.xyz / len;
float3 cam = Cam.xyz;
float w = Cam.w;
float t = Flow.x;
float dir = Flow.y;
float hit = Flow.w;
float heat = Surf.w;
float reach = Look.y;
float speed = Look.z;
float3 u, v;
BeamFrame(axis, u, v);

float3 pos = 0;
Data = float4(0, 0, 0, 0);

if (id < 0.5)
{
	// Main ribbon, turned to face the camera.
	float d = along * len * reach;
	float3 c = axis * d;
	float3 toCam = cam - c;
	float dist = length(toCam);
	float3 side = cross(axis, toCam / max(dist, 0.001));
	side = dot(side, side) > 1e-6 ? normalize(side) : u;
	float open = lerp(0.45, 1.0, smoothstep(0.0, 30.0, d));
	float halfW = 9.0 * w * open + dist * 0.012;
	pos = c + side * across * halfW;
	Data = float4(d, across * halfW, halfW, 0);
}
else if (id < 3.5)
{
	// Helical strands.
	float k = id - 1.0;
	float d = along * len * reach;
	float t01 = d / len;
	float s = dir > 0 ? d : len - d;
	float pulse = BeamPulse(s, t, speed);
	float env = BeamEnvelope(t01, len);
	float wob = 0.75 + 0.5 * BeamNoise(float2(s * 0.03 - t * speed * 0.02, k * 7.3));
	float r = (2.0 + 0.6 * k + 1.4 * pulse) * w * env * wob;
	float ang = s * 0.085 - t * (speed * 0.085 + 2.5) + k * 2.094;
	float3 radial = u * cos(ang) + v * sin(ang);
	float3 c = axis * d + radial * r;
	float3 toCam = cam - c;
	float dist = length(toCam);
	float3 side = cross(axis, toCam / max(dist, 0.001));
	side = dot(side, side) > 1e-6 ? normalize(side) : u;
	float halfW = 0.5 * w + dist * 0.0012;
	pos = c + side * across * halfW;
	float front = dot(radial, toCam / max(dist, 0.001));
	Data = float4(s, across, env * (0.55 + 0.45 * front) * (0.6 + 0.8 * pulse), k);
}
else if (id < 6.5)
{
	float2 q = float2(along * 2.0 - 1.0, across);
	float3 c, right, upv;
	float size;
	float show = 1.0;
	if (id < 4.5)
	{
		c = axis * 0.8;
		size = 4.2 * w;
	}
	else
	{
		c = axis * len;
		// The rim of the circle sits at 0.8 of its quad.
		size = id < 5.5 ? 22.0 * w * (0.85 + 0.35 * heat) : max(Ring.x, 1.0) / 0.8;
		show = hit * smoothstep(0.85, 1.0, reach);
	}
	float3 toCam = normalize(cam - c);
	if (id < 5.5)
	{
		BeamFrame(toCam, right, upv);
		c += toCam * (id < 4.5 ? 1.5 : size * 0.6);
	}
	else
	{
		BeamFrame(Surf.xyz, right, upv);
		c += Surf.xyz * 1.5;
	}
	pos = c + (right * q.x + upv * q.y) * size * step(0.001, show);
	Data = float4(q, show, 0);
}
else
{
	float2 q = float2(along * 2.0 - 1.0, across);
	float h1 = BeamHash(id);
	float h2 = BeamHash(id + 17.0);
	float h3 = BeamHash(id + 41.0);
	float3 c, vel;
	float size, stretch, life;
	if (id < 49.5)
	{
		// Motes riding along the beam.
		float rate = speed * (0.9 + 0.9 * h2) / len;
		float ph = frac(t * rate + h1);
		float t01 = dir > 0 ? ph : 1.0 - ph;
		float d = t01 * len;
		float env = BeamEnvelope(t01, len);
		float ang = h3 * 6.2832 + ph * (5.0 + 4.0 * h2);
		float r = (1.2 + 4.5 * h2 * h2) * w * (0.25 + 0.75 * env);
		c = axis * d + (u * cos(ang) + v * sin(ang)) * r;
		vel = axis * dir;
		size = (0.16 + 0.22 * h3) * w;
		stretch = 4.0 + 6.0 * h1;
		life = smoothstep(0.0, 0.12, ph) * (1.0 - smoothstep(0.85, 1.0, ph)) * step(t01, reach);
		// Fewer motes on a short beam.
		life *= step(BeamHash(id + 5.0), saturate(len / 350.0) * 0.8 + 0.2);
	}
	else
	{
		// Sparks at the impact.
		float rate = 1.4 + 1.6 * h2;
		float cyc = t * rate + h1 * 7.0;
		float ph = frac(cyc);
		float n = floor(cyc) + id * 3.1;
		float a1 = BeamHash(n) * 6.2832;
		float a2 = BeamHash(n + 0.37);
		float a3 = BeamHash(n + 0.71);
		float3 su, sv;
		BeamFrame(Surf.xyz, su, sv);
		float3 outv = normalize(Surf.xyz * (0.35 + 0.9 * a2) + (su * cos(a1) + sv * sin(a1)) * (0.6 + 0.6 * a3) - axis * 0.25);
		float3 c0 = axis * len + Surf.xyz * 1.0;
		bool pulled = dir < 0 && h3 < 0.6;
		if (pulled)
		{
			// Mining draws matter in from around the spot and down the beam.
			float3 from = c0 + (su * cos(a1) + sv * sin(a1)) * max(Ring.x, 6.0) * (0.5 + 0.6 * a2) + Surf.xyz * 2.0;
			float3 mid = c0 - axis * (10.0 + 10.0 * a3) + Surf.xyz * 8.0;
			float3 to = c0 - axis * min(len * 0.6, 70.0);
			float e = ph * ph;
			float3 p0 = lerp(lerp(from, mid, e), lerp(mid, to, e), e);
			float e2 = min(e + 0.05, 1.0);
			float3 p1 = lerp(lerp(from, mid, e2), lerp(mid, to, e2), e2);
			c = p0;
			vel = normalize(p1 - p0 + axis * -0.01);
			size = (0.22 + 0.28 * a3) * w;
			stretch = 2.0 + 5.0 * ph;
			life = smoothstep(0.0, 0.25, ph) * (1.0 - smoothstep(0.8, 1.0, ph));
		}
		else
		{
			float dist = (18.0 + 30.0 * a3) * w * (0.8 + 0.4 * heat);
			float e = 1.0 - (1.0 - ph) * (1.0 - ph);
			c = c0 + outv * dist * e - float3(0, 0, 8.0) * ph * ph;
			vel = normalize(outv - float3(0, 0, 0.6) * ph);
			size = (0.2 + 0.25 * a2) * w * (1.0 - 0.5 * ph);
			stretch = 9.0 * (1.0 - ph) + 2.0;
			life = (1.0 - ph) * smoothstep(0.0, 0.05, ph);
		}
		life *= hit * smoothstep(0.85, 1.0, reach);
	}
	float3 toCam = cam - c;
	float dist = max(length(toCam), 1.0);
	toCam /= dist;
	float3 longv = vel - toCam * dot(vel, toCam);
	float fore = length(longv);
	longv = fore > 1e-3 ? longv / fore : u;
	float3 side = normalize(cross(toCam, longv));
	float sz = max(size, dist * 0.0018) * 2.2 * step(0.001, life);
	pos = c + longv * q.x * sz * lerp(1.0, stretch, fore) + side * q.y * sz;
	Data = float4(q, life, h3);
}
return pos - P;
