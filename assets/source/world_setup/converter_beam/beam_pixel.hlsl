// Shades the beam as premultiplied color. Bloom is off in this game, so the
// halo is drawn here, and some coverage keeps the beam readable on bright ground.
// Cover is the opacity output.

float id = floor(Id + 0.5);
float len = max(Beam.w, 1.0);
float w = Cam.w;
float t = Flow.x;
float dir = Flow.y;
float fade = Flow.z;
float hit = Flow.w;
float heat = Surf.w;
float speed = Look.z;

float3 deep = Tint.rgb * float3(0.25, 0.45, 1.0);
float3 body = Tint.rgb;
float3 pale = lerp(Tint.rgb, float3(1, 1, 1), 0.55);
float3 hot = float3(0.85, 0.95, 1.0);

float3 col = 0;
float cover = 0;
float soft = 6.0;

if (id < 0.5)
{
	float d = Data.x;
	float x = Data.y;
	float halfW = Data.z;
	float s = dir > 0 ? d : len - d;
	float pulse = BeamPulse(s, t, speed);
	float flowS = s - t * speed * 1.6;
	float n1 = BeamNoise(float2(flowS * 0.06, t * 1.3));
	float n2 = BeamNoise(float2(flowS * 0.21, 9.0 + t * 3.0));
	float wobble = (n1 - 0.5) * 0.5 * w * BeamEnvelope(d / len, len);
	float r = abs(x - wobble);
	float open = lerp(0.6, 1.0, smoothstep(0.0, 20.0, d));
	float px = max(fwidth(x), 1e-4);

	float coreR = max((0.2 + 0.2 * pulse + 0.05 * n2) * w * open, px * 0.8);
	float bodyR = (0.6 + 0.8 * pulse + 0.25 * n1) * w * open;
	float haloR = (1.5 + 1.3 * pulse) * w * open + halfW * 0.08;

	float core = exp(-(r * r) / (coreR * coreR));
	float mid = exp(-(r * r) / (bodyR * bodyR));
	float edge = saturate(1.0 - abs(x) / halfW);
	float halo = exp(-r / haloR) * edge * edge;
	float sheath = exp(-(r * r) / (bodyR * bodyR * 5.0));
	float streak = 0.7 + 0.6 * BeamNoise(float2(flowS * 0.05, x * 2.2));
	float flick = 0.92 + 0.08 * sin(t * 37.0) * sin(t * 23.0);

	float ends = smoothstep(0.0, 1.5, d);
	ends *= lerp(1.0 - smoothstep(len * 0.55, len, d), 1.0, hit);
	ends *= 1.0 - smoothstep(len * Look.y - 12.0, len * Look.y, d) * (1.0 - step(0.999, Look.y));

	float gain = (0.8 + 0.7 * pulse + 0.25 * heat) * flick;
	col = deep * (halo * 0.45 + sheath * 0.55) * streak + body * mid * 1.1 * streak * gain + hot * core * (2.2 + 3.5 * pulse);
	cover = saturate(mid * 0.95 + sheath * 0.6 + halo * 0.3) * ends;
	col *= ends;
	soft = 3.0;
}
else if (id < 3.5)
{
	float x = Data.y;
	float g = exp(-x * x * 5.0) * (1.0 - x * x);
	float dash = 0.35 + 0.65 * smoothstep(0.25, 0.75, BeamNoise(float2((Data.x - t * speed * 1.3) * 0.05, Data.w * 13.0)));
	float a = g * Data.z * dash;
	a *= lerp(1.0 - smoothstep(len * 0.55, len, dir > 0 ? Data.x : len - Data.x), 1.0, hit);
	col = lerp(body, pale, saturate(g * g * Data.z * 0.8)) * a * 1.8;
	cover = saturate(a * 1.1);
	soft = 3.0;
}
else if (id < 4.5)
{
	float r = length(Data.xy);
	float pulse = 0.85 + 0.15 * sin(t * 21.0);
	float g = exp(-r * r * 18.0);
	float h = exp(-r * 5.0) * saturate(1.0 - r);
	col = (hot * g * 2.5 + body * h * 1.4) * pulse;
	cover = saturate(g * 0.7 + h * 0.4);
	soft = 1.0;
}
else if (id < 5.5)
{
	float2 q = Data.xy;
	float r = length(q);
	float ang = atan2(q.y, q.x);
	float edge = saturate(1.0 - r);
	float g = exp(-r * r * 90.0);
	float m = exp(-r * r * 22.0);
	float h = exp(-r * 5.0) * edge * edge;
	float rays = pow(saturate(0.5 + 0.5 * sin(ang * 6.0 + t * 1.7)), 12.0) + 0.6 * pow(saturate(0.5 + 0.5 * sin(ang * 9.0 - t * 2.3)), 16.0);
	rays *= exp(-r * 5.0) * edge;
	float flick = 0.85 + 0.3 * BeamNoise(float2(t * 14.0, 3.0));
	float gain = (0.9 + 0.5 * heat) * flick * Data.z;
	col = (hot * g * 4.0 + lerp(body, pale, 0.2) * m * 1.4 + deep * h * 1.3 + pale * rays * 0.8) * gain;
	cover = saturate(g + m * 0.9 + h * 0.9 + rays * 0.5) * Data.z;
	soft = 4.0;
}
else if (id < 6.5)
{
	float2 q = Data.xy;
	float r = length(q);
	float ang = atan2(q.y, q.x);
	float edge = 1.0 - smoothstep(0.85, 1.0, r);
	// Keep lines about the same thickness in cm at every size.
	float cm = 0.8 / max(Ring.x, 1.0);
	float px = max(fwidth(r), 1e-4);
	float rings = 0;
	for (int i = 0; i < 3; i++)
	{
		float ph = frac(t * 1.3 + i / 3.0);
		float rr = dir > 0 ? ph : 1.0 - ph;
		float rad = 0.1 + 0.68 * rr;
		float th = max(max((0.6 + 0.6 * rr) * cm, 0.02), px);
		rings += exp(-((r - rad) * (r - rad)) / (th * th)) * sin(ph * 3.1416);
	}
	float swirl = BeamNoise(float2(cos(ang + t * 2.0 - r * 5.0) * 2.0 + r * 3.0, sin(ang + t * 2.0 - r * 5.0) * 2.0));
	rings *= 0.4 + 1.0 * swirl;
	// A steady rim marks how far the mine has come.
	float rimTh = max(max(0.9 * cm, 0.022), px);
	float rim = dir < 0 ? exp(-((r - 0.8) * (r - 0.8)) / (rimTh * rimTh)) : 0.0;
	float rimGlow = dir < 0 ? exp(-abs(r - 0.8) / (rimTh * 4.0)) : 0.0;
	float pool = exp(-r * r * 6.0);
	float spot = exp(-r * r * 60.0);
	float gain = (0.8 + 0.5 * heat) * Data.z * edge;
	col = (body * rings * 1.3 + deep * pool * 1.0 + hot * spot * 2.5 + lerp(body, pale, 0.35 + 0.4 * heat) * rim * 2.0 + deep * rimGlow * 0.6) * gain;
	cover = saturate(rings * 0.85 + pool * 0.65 + spot + rim + rimGlow * 0.5) * Data.z * edge;
	soft = 2.0;
}
else
{
	float r2 = dot(Data.xy, Data.xy);
	float g = exp(-r2 * 9.0);
	float h = exp(-r2 * 3.0) * saturate(1.0 - r2);
	float a = Data.z;
	col = (lerp(pale, hot, Data.w) * g * 2.8 + body * h * 1.4) * a;
	cover = saturate(g + h * 0.9) * a;
	soft = 2.0;
}

float depthFade = saturate((SceneZ - PixelZ) / soft);
float k = fade * depthFade;
Cover = saturate(cover * k);
return max(col, 0) * k * Look.x;
