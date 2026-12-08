// PSTudoTela - monta a imagem final na tela (DirectX 12): vídeo, comparador e avisos.
// Copyright (C) 2026 MrKitanoX. GPL-3.0 (ver LICENSE na raiz do projeto).

struct Elemento            // aviso ou etiqueta: caixa arredondada com texto (textura só com a cobertura)
{
    float4 caixa;          // x, y, largura, altura (pixels da tela)
    float4 texto;          // origem x, y e tamanho do texto
    float4 extra;          // opacidade, raio da bolinha azul (0 = sem), x da bolinha, borda (0/1)
};

cbuffer Constantes : register(b0)
{
    int4     video;        // x0, y0, largura, altura da imagem na tela
    uint     modo;         // bit 0: tela HDR10, bit 1: imagem final já em HDR10, bit 2: comparador
    uint2    tamCru;       // tamanho do quadro cru (comparador)
    float    nitsSdr;      // brilho do branco SDR numa tela HDR
    Elemento el[3];        // 0 = aviso, 1 e 2 = etiquetas do comparador
};

Texture2D<float4> final_ : register(t0);
Texture2D<float4> cru    : register(t1);
Texture2D<float4> txt0   : register(t2);
Texture2D<float4> txt1   : register(t3);
Texture2D<float4> txt2   : register(t4);
SamplerState      linear_ : register(s0);

float4 Vs(uint id : SV_VertexID) : SV_Position
{
    float2 p = float2((id << 1) & 2, id & 2);
    return float4(p * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float3 srgbLinear(float3 c)
{
    return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

float3 pq(float3 nits)
{
    float3 y = pow(saturate(nits / 10000.0), 0.1593017578125);
    return pow((0.8359375 + 18.8515625 * y) / (1.0 + 18.6875 * y), 78.84375);
}

// cor SDR (sRGB) -> código HDR10 (PQ, BT.2020)
float3 paraHdr(float3 c)
{
    const float3x3 m = { 0.6274, 0.3293, 0.0433,
                         0.0691, 0.9195, 0.0114,
                         0.0164, 0.0880, 0.8956 };
    return pq(mul(m, srgbLinear(c)) * nitsSdr);
}

float cobertura(Texture2D<float4> t, Elemento e, float2 p)
{
    float2 q = p - e.texto.xy;
    if (any(q < 0.0) || any(q >= e.texto.zw)) return 0.0;
    return t.Load(int3(int2(q), 0)).r;
}

// desenha um elemento por cima de "cor" (valores SDR)
float3 elemento(float3 cor, Texture2D<float4> t, Elemento e, float2 p)
{
    float op = e.extra.x;
    if (op <= 0.0 || e.caixa.z <= 0.0) return cor;
    float raio = e.caixa.w * 0.5;
    float2 centro = e.caixa.xy + e.caixa.zw * 0.5;
    float2 d2 = abs(p - centro) - (e.caixa.zw * 0.5 - raio);
    float d = length(max(d2, 0.0)) + min(max(d2.x, d2.y), 0.0) - raio;
    float dentro = saturate(0.5 - d);
    if (dentro <= 0.0) return cor;
    float fundoA = e.extra.w > 0.5 ? 225.0 / 255.0 : 200.0 / 255.0;
    cor = lerp(cor, float3(10, 18, 34) / 255.0, fundoA * dentro * op);
    if (e.extra.w > 0.5) {                                   // borda fina
        float anel = saturate(0.5 - abs(d + 0.5)) ;
        cor = lerp(cor, 1.0, 50.0 / 255.0 * anel * op);
    }
    if (e.extra.y > 0.0) {                                   // bolinha azul
        float db = length(p - float2(e.caixa.x + e.extra.z, centro.y)) - e.extra.y;
        cor = lerp(cor, float3(0, 112, 209) / 255.0, saturate(0.5 - db) * op);
    }
    return lerp(cor, 1.0, cobertura(t, e, p) * op);
}

float4 Ps(float4 pos : SV_Position) : SV_Target
{
    float2 p = pos.xy;
    bool telaHdr = (modo & 1) != 0;
    bool finalHdr = (modo & 2) != 0;
    bool comparar = (modo & 4) != 0;
    float2 q = p - float2(video.xy);
    bool noVideo = all(q >= 0.0) && all(q < float2(video.zw));
    float3 cor = 0.0;            // SDR
    float3 corHdr = 0.0;         // só usado quando a imagem final já é HDR10
    bool usaHdr = false;
    if (noVideo) {
        int xm = video.z / 2;
        if (comparar && int(q.x) < xm) {
            cor = cru.SampleLevel(linear_, (q + 0.5) / float2(video.zw), 0).rgb;
        } else if (finalHdr) {
            corHdr = final_.Load(int3(int2(q), 0)).rgb;
            usaHdr = true;
        } else {
            cor = final_.Load(int3(int2(q), 0)).rgb;
        }
        if (comparar && abs(q.x - float(xm)) < 1.0) {
            cor = 1.0;
            usaHdr = false;
        }
    }
    bool temEl = false;
    [unroll] for (int i = 0; i < 3; i++) {
        Elemento e = el[i];
        if (e.extra.x > 0.0 && all(p >= e.caixa.xy - 1.0) && all(p < e.caixa.xy + e.caixa.zw + 1.0)) temEl = true;
    }
    if (temEl) {
        if (usaHdr) {            // o aviso fica por cima de uma imagem HDR: compõe no espaço PQ
            float3 base = corHdr;
            float3 sobre = elemento(float3(0, 0, 0), txt0, el[0], p);
            sobre = elemento(sobre, txt1, el[1], p);
            sobre = elemento(sobre, txt2, el[2], p);
            float3 so = elemento(float3(1, 1, 1), txt0, el[0], p);
            so = elemento(so, txt1, el[1], p);
            so = elemento(so, txt2, el[2], p);
            float a = saturate(so.r - sobre.r);             // quanto do fundo sobra
            return float4(lerp(paraHdr(sobre / max(1.0 - a, 1e-4)), base, a), 1.0);
        }
        cor = elemento(cor, txt0, el[0], p);
        cor = elemento(cor, txt1, el[1], p);
        cor = elemento(cor, txt2, el[2], p);
    }
    if (usaHdr) return float4(corHdr, 1.0);
    return float4(telaHdr ? paraHdr(cor) : cor, 1.0);
}
