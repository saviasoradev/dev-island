// Liquid glass: bends the real image behind the island at the edges, like a lens.
cbuffer C : register(b0) { float4 rect; float2 win; float radius, scale; float tint, hasBg, blurMix, shadow; float2 texel; float2 pad; };
Texture2D sharpT : register(t0); Texture2D blurT : register(t1); SamplerState S : register(s0);
struct V { float4 p : SV_Position; float2 uv : TEXCOORD; };
V vs(uint i : SV_VertexID) { V o; o.uv = float2((i << 1) & 2, i & 2); o.p = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1); return o; }
float4 blur(V v) : SV_Target {
  static const float w[5] = { .227027, .1945946, .1216216, .054054, .016216 };
  float3 c = sharpT.SampleLevel(S, v.uv, 0).rgb * w[0];
  [unroll] for (int i = 1; i < 5; i++) c += (sharpT.SampleLevel(S, v.uv + texel * i, 0).rgb + sharpT.SampleLevel(S, v.uv - texel * i, 0).rgb) * w[i];
  return float4(c, 1);
}
float sd(float2 p, float2 c, float2 h, float r) { float2 q = abs(p - c) - h + r; return min(max(q.x, q.y), 0) + length(max(q, 0)) - r; }
float4 ps(V v) : SV_Target {
  float2 p = v.p.xy, h = rect.zw * .5, c = rect.xy + h; float d = sd(p, c, h, radius);
  float sh = shadow * exp(-max(sd(p - float2(0, 5 * scale), c, h, radius), 0) / (9 * scale)); // soft shadow
  float a = saturate(.5 - d); if (a <= 0) return float4(0, 0, 0, sh);
  float2 e = float2(1, 0); float2 n = float2(sd(p + e, c, h, radius) - sd(p - e, c, h, radius), sd(p + e.yx, c, h, radius) - sd(p - e.yx, c, h, radius));
  n /= max(length(n), 1e-3);
  float t = -d, E = min(h.y * .8, 24 * scale), x = saturate(1 - t / E);
  float lens = 1 - sqrt(saturate(1 - x * x));           // slope of the rounded glass edge
  float2 off = -n * lens * min(h.y * 1.3, 52 * scale);
  float3 col;
  if (hasBg > .5) {
    float3 s, b; float ca = .07;                        // color separation only at the edge
    s.r = sharpT.SampleLevel(S, (p + off * (1 - ca)) / win, 0).r; s.g = sharpT.SampleLevel(S, (p + off) / win, 0).g; s.b = sharpT.SampleLevel(S, (p + off * (1 + ca)) / win, 0).b;
    b = blurT.SampleLevel(S, (p + off * .6) / win, 0).rgb;
    col = lerp(b, s, saturate(1 - blurMix) + blurMix * smoothstep(.35, 1, x) * .6);
    float l = dot(col, float3(.2126, .7152, .0722)); col = saturate(l + (col - l) * 1.45);
    float k = tint + (1 - tint) * .46 * smoothstep(.35, 1, l); // keep text readable on light backgrounds
    col = lerp(col, float3(.045, .047, .06), k * (1 - .35 * x * x));
  } else col = float3(.055, .057, .07);
  float2 L = normalize(float2(-.55, -.83)); float f = dot(n, L);
  float spec = pow(saturate(f), 2.5) + .65 * pow(saturate(-f), 3);
  float rim = smoothstep(2.0 * scale, .2, t) , glow = x * x * x;
  col += rim * (.10 + .75 * spec) + glow * (.03 + .13 * spec);
  col += (frac(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453) - .5) / 255;
  float A = hasBg > .5 ? 1 : .94; return float4(saturate(col) * A * a, A * a + sh * (1 - A * a));
}
