// PSTudoTela - passos de processamento (compute shaders, DirectX 12).
// Copyright (C) 2026 MrKitanoX. GPL-3.0 (ver LICENSE na raiz do projeto).
//
// EASU e RCAS: AMD FidelityFX Super Resolution 1 (licença MIT, ver THIRD_PARTY_NOTICES.md),
// portados da versão GLSL que o PSTudo já usava.
//
// Cada passo é compilado com um ponto de entrada diferente (fxc /E).

cbuffer Constantes : register(b0)
{
    uint2  tamIn;      // tamanho do quadro da placa
    uint2  tamOut;     // tamanho da imagem na tela
    uint   stride;     // bytes por linha do quadro (BGR)
    uint   faixa;      // 1 = sinal limitado (16-235): estica para 0-255
    float  nitidez;    // RCAS: 0 = desligada, 1 = máximo
    uint   pad0;
};

ByteAddressBuffer      entrada  : register(t0);   // Desempacota: quadro BGR de 24 bits
Texture2D<float4>      fonte    : register(t1);   // demais passos
SamplerState           linear_  : register(s0);
RWTexture2D<unorm float4> saida  : register(u0);
RWTexture2D<unorm float4> saida2 : register(u1);

// ------------------------------------------------------------------ 1. desempacota BGR -> RGBA
uint byteEm(uint a, uint b, uint p)
{
    return p < 4 ? (a >> (8 * p)) & 255 : (b >> (8 * (p - 4))) & 255;
}

[numthreads(8, 8, 1)]
void Desempacota(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= tamIn.x || id.y >= tamIn.y) return;
    uint ofs = id.y * stride + id.x * 3;
    uint base = ofs & ~3u;
    uint p = ofs & 3u;
    uint a = entrada.Load(base);
    uint b = entrada.Load(base + 4);
    float3 c = float3(byteEm(a, b, p + 2), byteEm(a, b, p + 1), byteEm(a, b, p)) / 255.0;
    saida2[id.xy] = float4(c, 1.0);                       // cru: o comparador mostra este
    if (faixa == 1) c = saturate((c - 16.0 / 255.0) * (255.0 / 219.0));
    saida[id.xy] = float4(c, 1.0);
}

// ------------------------------------------------------------------ 2a. ampliação simples (bilinear)
[numthreads(8, 8, 1)]
void Simples(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= tamOut.x || id.y >= tamOut.y) return;
    float2 uv = (float2(id.xy) + 0.5) / float2(tamOut);
    float2 esc = float2(tamIn) / float2(tamOut);
    float3 c;
    if (esc.x > 1.5) {          // reduzindo bastante: média de 4 pontos evita serrilhado
        float2 d = 0.25 / float2(tamOut);
        c = (fonte.SampleLevel(linear_, uv + float2(-d.x, -d.y), 0).rgb +
             fonte.SampleLevel(linear_, uv + float2(d.x, -d.y), 0).rgb +
             fonte.SampleLevel(linear_, uv + float2(-d.x, d.y), 0).rgb +
             fonte.SampleLevel(linear_, uv + d, 0).rgb) * 0.25;
    } else {
        c = fonte.SampleLevel(linear_, uv, 0).rgb;
    }
    saida[id.xy] = float4(c, 1.0);
}

// ------------------------------------------------------------------ 2b. FSR 1 EASU
float3 px(int2 p) { return fonte.Load(int3(clamp(p, int2(0, 0), int2(tamIn) - 1), 0)).rgb; }
float rcpLo(float a) { return asfloat(0x7ef07ebbu - asuint(a)); }
float rsqLo(float a) { return asfloat(0x5f347d74u - (asuint(a) >> 1u)); }
float lum(float3 c) { return c.b * 0.5 + (c.r * 0.5 + c.g); }

void tap(inout float3 aC, inout float aW, float2 off, float2 dir, float2 len, float lob, float clp, float3 c)
{
    float2 v = float2(off.x * dir.x + off.y * dir.y, off.x * (-dir.y) + off.y * dir.x) * len;
    float d2 = min(v.x * v.x + v.y * v.y, clp);
    float wB = 2.0 / 5.0 * d2 - 1.0;
    float wA = lob * d2 - 1.0;
    wB *= wB; wA *= wA;
    wB = 25.0 / 16.0 * wB - (25.0 / 16.0 - 1.0);
    float w = wB * wA;
    aC += c * w; aW += w;
}

void setF(inout float2 dir, inout float len, float w, float lA, float lB, float lC, float lD, float lE)
{
    float dc = lD - lC, cb = lC - lB;
    float lenX = rcpLo(max(abs(dc), abs(cb)));
    float dirX = lD - lB;
    dir.x += dirX * w;
    lenX = saturate(abs(dirX) * lenX);
    len += lenX * lenX * w;
    float ec = lE - lC, ca = lC - lA;
    float lenY = rcpLo(max(abs(ec), abs(ca)));
    float dirY = lE - lA;
    dir.y += dirY * w;
    lenY = saturate(abs(dirY) * lenY);
    len += lenY * lenY * w;
}

[numthreads(8, 8, 1)]
void Easu(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= tamOut.x || id.y >= tamOut.y) return;
    float2 ip = float2(id.xy);
    float2 esc = float2(tamIn) / float2(tamOut);
    float2 pp = ip * esc + (0.5 * esc - 0.5);
    float2 fp = floor(pp);
    pp -= fp;
    int2 f = int2(fp);
    float3 b = px(f + int2(0, -1)), c = px(f + int2(1, -1));
    float3 e = px(f + int2(-1, 0)), F = px(f), g = px(f + int2(1, 0)), h = px(f + int2(2, 0));
    float3 i = px(f + int2(-1, 1)), j = px(f + int2(0, 1)), k = px(f + int2(1, 1)), l = px(f + int2(2, 1));
    float3 n = px(f + int2(0, 2)), o = px(f + int2(1, 2));
    float bL = lum(b), cL = lum(c), eL = lum(e), fL = lum(F), gL = lum(g), hL = lum(h);
    float iL = lum(i), jL = lum(j), kL = lum(k), lL = lum(l), nL = lum(n), oL = lum(o);
    float2 dir = 0.0;
    float len = 0.0;
    setF(dir, len, (1.0 - pp.x) * (1.0 - pp.y), bL, eL, fL, gL, jL);
    setF(dir, len, pp.x * (1.0 - pp.y), cL, fL, gL, hL, kL);
    setF(dir, len, (1.0 - pp.x) * pp.y, fL, iL, jL, kL, nL);
    setF(dir, len, pp.x * pp.y, gL, jL, kL, lL, oL);
    float2 dir2 = dir * dir;
    float dirR = dir2.x + dir2.y;
    bool zro = dirR < 1.0 / 32768.0;
    dirR = zro ? 1.0 : rsqLo(dirR);
    dir.x = zro ? 1.0 : dir.x;
    dir *= dirR;
    len = len * 0.5;
    len *= len;
    float stretch = (dir.x * dir.x + dir.y * dir.y) * rcpLo(max(abs(dir.x), abs(dir.y)));
    float2 len2 = float2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len);
    float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
    float clp = rcpLo(lob);
    float3 mn4 = min(min(F, g), min(j, k));
    float3 mx4 = max(max(F, g), max(j, k));
    float3 aC = 0.0;
    float aW = 0.0;
    tap(aC, aW, float2(0.0, -1.0) - pp, dir, len2, lob, clp, b);
    tap(aC, aW, float2(1.0, -1.0) - pp, dir, len2, lob, clp, c);
    tap(aC, aW, float2(-1.0, 1.0) - pp, dir, len2, lob, clp, i);
    tap(aC, aW, float2(0.0, 1.0) - pp, dir, len2, lob, clp, j);
    tap(aC, aW, float2(0.0, 0.0) - pp, dir, len2, lob, clp, F);
    tap(aC, aW, float2(-1.0, 0.0) - pp, dir, len2, lob, clp, e);
    tap(aC, aW, float2(1.0, 1.0) - pp, dir, len2, lob, clp, k);
    tap(aC, aW, float2(2.0, 1.0) - pp, dir, len2, lob, clp, l);
    tap(aC, aW, float2(2.0, 0.0) - pp, dir, len2, lob, clp, h);
    tap(aC, aW, float2(1.0, 0.0) - pp, dir, len2, lob, clp, g);
    tap(aC, aW, float2(1.0, 2.0) - pp, dir, len2, lob, clp, o);
    tap(aC, aW, float2(0.0, 2.0) - pp, dir, len2, lob, clp, n);
    saida[id.xy] = float4(min(mx4, max(mn4, aC / aW)), 1.0);
}

// ------------------------------------------------------------------ 3. FSR 1 RCAS (nitidez sem halos)
float3 pxo(int2 p) { return fonte.Load(int3(clamp(p, int2(0, 0), int2(tamOut) - 1), 0)).rgb; }

[numthreads(8, 8, 1)]
void Rcas(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= tamOut.x || id.y >= tamOut.y) return;
    int2 p = int2(id.xy);
    float3 e = pxo(p);
    float3 b = pxo(p + int2(0, -1)), d = pxo(p + int2(-1, 0)), f = pxo(p + int2(1, 0)), h = pxo(p + int2(0, 1));
    float3 mn4 = min(min(b, d), min(f, h));
    float3 mx4 = max(max(b, d), max(f, h));
    float3 hitMin = mn4 / (4.0 * mx4 + 1e-5);
    float3 hitMax = (1.0 - mx4) / (4.0 * mn4 - 4.0 - 1e-5);
    float3 lobeRGB = max(-hitMin, hitMax);
    float lobe = max(-0.1875, min(max(lobeRGB.r, max(lobeRGB.g, lobeRGB.b)), 0.0)) * nitidez;
    saida[id.xy] = float4(saturate((lobe * (b + d + f + h) + e) / (4.0 * lobe + 1.0)), 1.0);
}
