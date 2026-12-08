// PSTudoTela - RTX Video (Super Resolution e HDR) pelo processador de vídeo do Direct3D 11.
// Copyright (C) 2026 MrKitanoX. GPL-3.0 (ver LICENSE na raiz do projeto).
#include "rtx.h"
#include <cmath>

namespace {
// Interfaces públicas do driver da NVIDIA para o processador de vídeo (as mesmas usadas pelo Chromium e pelo VLC).
const GUID GUID_NV_VSR = {0xd43ce1b3, 0x1f4b, 0x48ac, {0xba, 0xee, 0xc3, 0xc2, 0x53, 0x75, 0xe6, 0xf7}};
const GUID GUID_NV_TRUEHDR = {0xfdd62bb4, 0x620b, 0x4fd7, {0x9a, 0xb3, 0x1e, 0x59, 0xd0, 0xd5, 0x44, 0xb3}};

struct ExtVsr {
    UINT versao, metodo, ligar;
};
struct ExtHdr {
    UINT versao, metodo;
    UINT ligar : 1;
    UINT reservado : 31;
};

constexpr UINT VSR_VERSAO = 1, VSR_METODO = 2;
constexpr UINT HDR_VERSAO = 4, HDR_METODO = 3;
}

bool Rtx::iniciar(IDXGIAdapter1* adaptador, ID3D12Device* d12, ID3D12Fence* cerca12) {
    DXGI_ADAPTER_DESC1 ad{};
    adaptador->GetDesc1(&ad);
    nvidia_ = ad.VendorId == 0x10DE;
    if (!nvidia_) return false;
    D3D_FEATURE_LEVEL niveis[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    HRESULT hr = D3D11CreateDevice(adaptador, D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                                   D3D11_CREATE_DEVICE_VIDEO_SUPPORT | D3D11_CREATE_DEVICE_BGRA_SUPPORT, niveis, 2,
                                   D3D11_SDK_VERSION, &dev, nullptr, &ctx);
    if (FAILED(hr)) {
        registrar("RTX Video: Direct3D 11 não abriu (" + hr_txt(hr) + ")");
        return false;
    }
    if (FAILED(dev.As(&dev_)) || FAILED(ctx.As(&ctx_)) || FAILED(dev.As(&vdev_)) || FAILED(ctx.As(&vctx_))) {
        registrar("RTX Video: o Direct3D 11 desta placa não tem processador de vídeo");
        return false;
    }
    HANDLE h = nullptr;
    hr = d12->CreateSharedHandle(cerca12, nullptr, GENERIC_ALL, nullptr, &h);
    if (SUCCEEDED(hr)) {
        hr = dev_->OpenSharedFence(h, IID_PPV_ARGS(&cerca_));
        CloseHandle(h);
    }
    if (FAILED(hr)) {
        registrar("RTX Video: cerca compartilhada falhou (" + hr_txt(hr) + ")");
        return false;
    }
    return true;
}

bool Rtx::montar(Passo& p, ID3D11Texture2D* ent, ID3D11Texture2D* sai, bool hdr, bool ligar_extensao,
                 HRESULT* hr_ext) {
    p.ok = false;
    p.en.Reset(); p.vp.Reset(); p.v_ent.Reset(); p.v_sai.Reset();
    D3D11_TEXTURE2D_DESC de{}, ds{};
    ent->GetDesc(&de);
    sai->GetDesc(&ds);
    D3D11_VIDEO_PROCESSOR_CONTENT_DESC cd{};
    cd.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
    cd.InputFrameRate = {60, 1};
    cd.InputWidth = de.Width;
    cd.InputHeight = de.Height;
    cd.OutputFrameRate = {60, 1};
    cd.OutputWidth = ds.Width;
    cd.OutputHeight = ds.Height;
    cd.Usage = D3D11_VIDEO_USAGE_OPTIMAL_QUALITY;
    HRESULT hr = vdev_->CreateVideoProcessorEnumerator(&cd, &p.en);
    if (FAILED(hr)) { registrar("RTX Video: enumerador " + hr_txt(hr)); return false; }
    UINT f_ent = 0, f_sai = 0;
    p.en->CheckVideoProcessorFormat(de.Format, &f_ent);
    p.en->CheckVideoProcessorFormat(ds.Format, &f_sai);
    if (!(f_ent & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_INPUT) || !(f_sai & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_OUTPUT)) {
        registrar("RTX Video: formato não aceito pelo processador de vídeo");
        return false;
    }
    hr = vdev_->CreateVideoProcessor(p.en.Get(), 0, &p.vp);
    if (FAILED(hr)) { registrar("RTX Video: processador " + hr_txt(hr)); return false; }
    D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC iv{};
    iv.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
    hr = vdev_->CreateVideoProcessorInputView(ent, p.en.Get(), &iv, &p.v_ent);
    if (FAILED(hr)) { registrar("RTX Video: entrada " + hr_txt(hr)); return false; }
    D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC ov{};
    ov.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
    hr = vdev_->CreateVideoProcessorOutputView(sai, p.en.Get(), &ov, &p.v_sai);
    if (FAILED(hr)) { registrar("RTX Video: saída " + hr_txt(hr)); return false; }
    RECT re{0, 0, LONG(de.Width), LONG(de.Height)}, rs{0, 0, LONG(ds.Width), LONG(ds.Height)};
    vctx_->VideoProcessorSetStreamFrameFormat(p.vp.Get(), 0, D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
    vctx_->VideoProcessorSetStreamSourceRect(p.vp.Get(), 0, TRUE, &re);
    vctx_->VideoProcessorSetStreamDestRect(p.vp.Get(), 0, TRUE, &rs);
    vctx_->VideoProcessorSetOutputTargetRect(p.vp.Get(), TRUE, &rs);
    vctx_->VideoProcessorSetStreamAutoProcessingMode(p.vp.Get(), 0, FALSE);
    vctx_->VideoProcessorSetStreamColorSpace1(p.vp.Get(), 0, de.Format == DXGI_FORMAT_NV12
                                                                   ? DXGI_COLOR_SPACE_YCBCR_STUDIO_G22_LEFT_P709
                                                                   : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709);
    vctx_->VideoProcessorSetOutputColorSpace1(p.vp.Get(), hdr ? DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020
                                                              : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709);
    HRESULT he = S_OK;
    if (hdr) {
        ExtHdr e{HDR_VERSAO, HDR_METODO, ligar_extensao ? 1u : 0u, 0};
        he = vctx_->VideoProcessorSetStreamExtension(p.vp.Get(), 0, &GUID_NV_TRUEHDR, sizeof(e), &e);
    } else {
        ExtVsr e{VSR_VERSAO, VSR_METODO, ligar_extensao ? 1u : 0u};
        he = vctx_->VideoProcessorSetStreamExtension(p.vp.Get(), 0, &GUID_NV_VSR, sizeof(e), &e);
    }
    if (hr_ext) *hr_ext = he;
    if (ligar_extensao && FAILED(he)) {
        registrar(std::string("RTX Video: o driver recusou a extensão ") + (hdr ? "HDR" : "VSR") + " (" + hr_txt(he) + ")");
        return false;
    }
    p.ok = true;
    return true;
}

double Rtx::diferenca(ID3D11Texture2D* a, ID3D11Texture2D* b) {
    D3D11_TEXTURE2D_DESC d{};
    a->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    d.MiscFlags = 0;
    ComPtr<ID3D11Texture2D> sa, sb;
    if (FAILED(dev_->CreateTexture2D(&d, nullptr, &sa)) || FAILED(dev_->CreateTexture2D(&d, nullptr, &sb))) return -1;
    ctx_->CopyResource(sa.Get(), a);
    ctx_->CopyResource(sb.Get(), b);
    D3D11_MAPPED_SUBRESOURCE ma{}, mb{};
    if (FAILED(ctx_->Map(sa.Get(), 0, D3D11_MAP_READ, 0, &ma))) return -1;
    if (FAILED(ctx_->Map(sb.Get(), 0, D3D11_MAP_READ, 0, &mb))) { ctx_->Unmap(sa.Get(), 0); return -1; }
    const bool dez = d.Format == DXGI_FORMAT_R10G10B10A2_UNORM;
    double soma = 0;
    for (UINT y = 0; y < d.Height; y++) {
        auto* la = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(ma.pData) + y * ma.RowPitch);
        auto* lb = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(mb.pData) + y * mb.RowPitch);
        for (UINT x = 0; x < d.Width; x++) {
            uint32_t pa = la[x], pb = lb[x];
            for (int c = 0; c < 3; c++) {
                int va = dez ? int((pa >> (10 * c)) & 1023) / 4 : int((pa >> (8 * c)) & 255);
                int vb = dez ? int((pb >> (10 * c)) & 1023) / 4 : int((pb >> (8 * c)) & 255);
                soma += std::abs(va - vb);
            }
        }
    }
    ctx_->Unmap(sa.Get(), 0);
    ctx_->Unmap(sb.Get(), 0);
    return soma / (double(d.Width) * d.Height * 3);
}

void Rtx::testar() {
    vsr_ = hdr_ = Disponivel::Nao;
    if (!dev_) return;
    // imagem de teste com bordas finas e degradê: o VSR deixa as bordas diferentes de uma ampliação comum
    const UINT w = 640, h = 360;
    std::vector<uint32_t> px(w * h);
    for (UINT y = 0; y < h; y++)
        for (UINT x = 0; x < w; x++) {
            uint32_t v = ((x / 3 + y / 3) & 1) ? 230 : 25;
            if ((x + 2 * y) % 17 < 2) v = 255;
            uint32_t r = v, g = (v + x) & 255, b = (y * 255) / h;
            px[y * w + x] = r | (g << 8) | (b << 16) | 0xFF000000u;
        }
    auto textura = [&](UINT tw, UINT th, DXGI_FORMAT f, const void* dados) {
        D3D11_TEXTURE2D_DESC d{};
        d.Width = tw; d.Height = th; d.MipLevels = 1; d.ArraySize = 1; d.Format = f;
        d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT;
        d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA sd{dados, tw * 4, 0};
        ComPtr<ID3D11Texture2D> t;
        dev_->CreateTexture2D(&d, dados ? &sd : nullptr, &t);
        return t;
    };
    auto ent = textura(w, h, DXGI_FORMAT_R8G8B8A8_UNORM, px.data());
    auto comum = textura(w * 2, h * 2, DXGI_FORMAT_R8G8B8A8_UNORM, nullptr);
    auto ia = textura(w * 2, h * 2, DXGI_FORMAT_R8G8B8A8_UNORM, nullptr);
    auto hdr_comum = textura(w, h, DXGI_FORMAT_R10G10B10A2_UNORM, nullptr);
    auto hdr_ia = textura(w, h, DXGI_FORMAT_R10G10B10A2_UNORM, nullptr);
    if (!ent || !comum || !ia || !hdr_comum || !hdr_ia) return;
    auto blt = [&](Passo& p, int vezes) {
        D3D11_VIDEO_PROCESSOR_STREAM st{};
        st.Enable = TRUE;
        st.pInputSurface = p.v_ent.Get();
        for (int i = 0; i < vezes; i++) vctx_->VideoProcessorBlt(p.vp.Get(), p.v_sai.Get(), 0, 1, &st);
    };
    Passo a, b;
    HRESULT he = S_OK;
    if (montar(a, ent.Get(), comum.Get(), false, false, nullptr) && montar(b, ent.Get(), ia.Get(), false, true, &he)) {
        blt(a, 1);
        blt(b, 4);
        double d = diferenca(comum.Get(), ia.Get());
        vsr_ = d > 0.05 ? Disponivel::Sim : Disponivel::Desligado;
        registrar("RTX Video Super Resolution: extensão " + hr_txt(he) + ", diferença no teste " + std::to_string(d));
    }
    // o driver só aplica o VSR num processador por vez: solta o do teste antes do próximo
    a = Passo{};
    b = Passo{};
    Passo c, e;
    if (montar(c, ent.Get(), hdr_comum.Get(), true, false, nullptr) &&
        montar(e, ent.Get(), hdr_ia.Get(), true, true, &he)) {
        blt(c, 1);
        blt(e, 4);
        double d = diferenca(hdr_comum.Get(), hdr_ia.Get());
        hdr_ = d > 0.05 ? Disponivel::Sim : Disponivel::Desligado;
        registrar("RTX Video HDR: extensão " + hr_txt(he) + ", diferença no teste " + std::to_string(d));
    }
}

bool Rtx::abrir(ID3D12Device* d12, ID3D12Resource* r, ComPtr<ID3D11Texture2D>& t) {
    HANDLE h = nullptr;
    HRESULT hr = d12->CreateSharedHandle(r, nullptr, GENERIC_ALL, nullptr, &h);
    if (FAILED(hr)) { registrar("RTX Video: textura não compartilhou (" + hr_txt(hr) + ")"); return false; }
    hr = dev_->OpenSharedResource1(h, IID_PPV_ARGS(&t));
    CloseHandle(h);
    if (FAILED(hr)) { registrar("RTX Video: textura não abriu no D3D11 (" + hr_txt(hr) + ")"); return false; }
    return true;
}

bool Rtx::preparar_vsr(ID3D12Device* d12, ID3D12Resource* ent, ID3D12Resource* sai) {
    if (!dev_) return false;
    if (p_vsr_.ok && p_vsr_.chave_ent == ent && p_vsr_.chave_sai == sai) return true;
    p_vsr_ = Passo{};
    if (!abrir(d12, ent, p_vsr_.ent) || !abrir(d12, sai, p_vsr_.sai)) return false;
    if (!montar(p_vsr_, p_vsr_.ent.Get(), p_vsr_.sai.Get(), false, true, nullptr)) return false;
    p_vsr_.chave_ent = ent;
    p_vsr_.chave_sai = sai;
    return true;
}

bool Rtx::preparar_hdr(ID3D12Device* d12, ID3D12Resource* ent, ID3D12Resource* sai) {
    if (!dev_) return false;
    if (p_hdr_.ok && p_hdr_.chave_ent == ent && p_hdr_.chave_sai == sai) return true;
    p_hdr_ = Passo{};
    if (!abrir(d12, ent, p_hdr_.ent) || !abrir(d12, sai, p_hdr_.sai)) return false;
    if (!montar(p_hdr_, p_hdr_.ent.Get(), p_hdr_.sai.Get(), true, true, nullptr)) return false;
    p_hdr_.chave_ent = ent;
    p_hdr_.chave_sai = sai;
    return true;
}

bool Rtx::rodar(Passo& p, uint64_t esperar, uint64_t sinal) {
    // espera e sinaliza sempre, mesmo sem processar: o DirectX 12 fica esperando o "sinal"
    ctx_->Wait(cerca_.Get(), esperar);
    HRESULT hr = E_FAIL;
    if (p.ok) {
        D3D11_VIDEO_PROCESSOR_STREAM st{};
        st.Enable = TRUE;
        st.pInputSurface = p.v_ent.Get();
        hr = vctx_->VideoProcessorBlt(p.vp.Get(), p.v_sai.Get(), 0, 1, &st);
    }
    ctx_->Signal(cerca_.Get(), sinal);
    ctx_->Flush();
    if (FAILED(hr)) {
        if (p.ok) registrar("RTX Video: processamento falhou (" + hr_txt(hr) + ")");
        p.ok = false;
        return false;
    }
    return true;
}

bool Rtx::rodar_vsr(uint64_t esperar, uint64_t sinal) { return rodar(p_vsr_, esperar, sinal); }
bool Rtx::rodar_hdr(uint64_t esperar, uint64_t sinal) { return rodar(p_hdr_, esperar, sinal); }

void Rtx::soltar() {
    p_vsr_ = Passo{};
    p_hdr_ = Passo{};
    if (ctx_) {
        ctx_->ClearState();
        ctx_->Flush();
    }
}
