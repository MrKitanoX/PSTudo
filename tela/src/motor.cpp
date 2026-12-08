// PSTudoTela - desenho na placa de vídeo com DirectX 12.
// Copyright (C) 2026 MrKitanoX. GPL-3.0 (ver LICENSE na raiz do projeto).
//
// Caminho de cada quadro da placa de captura:
//   memória compartilhada (BGR) -> upload -> Desempacota (RGBA + faixa de cor)
//   -> ampliação (simples, FSR 1 EASU ou RTX Video Super Resolution) -> RCAS (nitidez)
//   -> RTX Video HDR (opcional) -> composição na tela (comparador e avisos) -> Present.
#include "motor.h"
#include <algorithm>
#include <cmath>
#include <cstring>

#include "gerado/desempacota.h"
#include "gerado/simples.h"
#include "gerado/easu.h"
#include "gerado/rcas.h"
#include "gerado/compoe_vs.h"
#include "gerado/compoe_ps.h"

namespace {
constexpr uint64_t TAM_QUADRO = 3840ull * 2160 * 3 + 64;        // maior quadro aceito (4K BGR)
constexpr uint64_t OFS_OSD = (TAM_QUADRO + 0xFFFF) & ~0xFFFFull;
constexpr uint32_t OSD_W = 2048, OSD_H = 256;
constexpr uint64_t TAM_OSD = uint64_t(OSD_W) * 4 * OSD_H;
constexpr uint64_t TAM_VAGA = (OFS_OSD + 3 * TAM_OSD + 0xFFFF) & ~0xFFFFull;
constexpr D3D12_RESOURCE_STATES LEITURA = D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE;

// posições fixas no heap de descritores (cada passo usa uma tabela contínua)
enum {
    D_DESEMP_SRV = 0, D_DESEMP_UAV = 2,
    D_ESC_SRV = 4, D_ESC_UAV = 6,
    D_RCAS_SRV = 8, D_RCAS_UAV = 10,
    D_COMP_AMP = 12, D_COMP_FIN = 17, D_COMP_HDR = 22,
    D_TOTAL = 32
};

struct ConstProc {
    uint32_t tam_in[2], tam_out[2], stride, faixa;
    float nitidez;
    uint32_t pad;
};
struct ElementoC {
    float caixa[4], texto[4], extra[4];
};
struct ConstComp {
    int32_t video[4];
    uint32_t modo;
    uint32_t tam_cru[2];
    float nits_sdr;
    ElementoC el[3];
};
static_assert(sizeof(ConstProc) == 32, "layout do cbuffer de processamento");
static_assert(sizeof(ConstComp) == 176, "layout do cbuffer de composição");

D3D12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE t) {
    D3D12_HEAP_PROPERTIES h{};
    h.Type = t;
    return h;
}
}

D3D12_CPU_DESCRIPTOR_HANDLE Motor::cpu(int i) const {
    auto h = heap_->GetCPUDescriptorHandleForHeapStart();
    h.ptr += SIZE_T(i) * tam_desc_;
    return h;
}
D3D12_GPU_DESCRIPTOR_HANDLE Motor::gpu(int i) const {
    auto h = heap_->GetGPUDescriptorHandleForHeapStart();
    h.ptr += UINT64(i) * tam_desc_;
    return h;
}

void Motor::srv_tex(int i, ID3D12Resource* r, DXGI_FORMAT f) {
    D3D12_SHADER_RESOURCE_VIEW_DESC d{};
    d.Format = f;
    d.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    d.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    d.Texture2D.MipLevels = 1;
    dev_->CreateShaderResourceView(r, &d, cpu(i));
}
void Motor::uav_tex(int i, ID3D12Resource* r, DXGI_FORMAT f) {
    D3D12_UNORDERED_ACCESS_VIEW_DESC d{};
    d.Format = f;
    d.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
    dev_->CreateUnorderedAccessView(r, nullptr, &d, cpu(i));
}
void Motor::srv_buf(int i, ID3D12Resource* r, uint32_t bytes) {
    D3D12_SHADER_RESOURCE_VIEW_DESC d{};
    d.Format = DXGI_FORMAT_R32_TYPELESS;
    d.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
    d.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    d.Buffer.NumElements = std::max(1u, bytes / 4);
    d.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_RAW;
    dev_->CreateShaderResourceView(r, &d, cpu(i));
}

void Motor::descritores() {
    const auto R8 = DXGI_FORMAT_R8G8B8A8_UNORM, R10 = DXGI_FORMAT_R10G10B10A2_UNORM;
    srv_buf(D_DESEMP_SRV, ent_.r.Get(), uint32_t(ent_.r ? ent_.r->GetDesc().Width : 4));
    srv_tex(D_DESEMP_SRV + 1, nullptr, R8);
    uav_tex(D_DESEMP_UAV, src_.r.Get(), R8);
    uav_tex(D_DESEMP_UAV + 1, cru_.r.Get(), R8);
    srv_buf(D_ESC_SRV, nullptr, 4);
    srv_tex(D_ESC_SRV + 1, src_.r.Get(), R8);
    uav_tex(D_ESC_UAV, amp_.r.Get(), R8);
    uav_tex(D_ESC_UAV + 1, nullptr, R8);
    srv_buf(D_RCAS_SRV, nullptr, 4);
    srv_tex(D_RCAS_SRV + 1, amp_.r.Get(), R8);
    uav_tex(D_RCAS_UAV, fin_.r.Get(), R8);
    uav_tex(D_RCAS_UAV + 1, nullptr, R8);
    const struct { int base; ID3D12Resource* r; DXGI_FORMAT f; } comp[] = {
        {D_COMP_AMP, amp_.r.Get(), R8}, {D_COMP_FIN, fin_.r.Get(), R8}, {D_COMP_HDR, hdr_.r.Get(), R10}};
    for (auto& c : comp) {
        srv_tex(c.base, c.r, c.f);
        srv_tex(c.base + 1, cru_.r.Get(), R8);
        for (int i = 0; i < 3; i++) srv_tex(c.base + 2 + i, osd_[i].r.Get(), R8);
    }
}

bool Motor::criar_textura(Rec& r, uint32_t w, uint32_t h, DXGI_FORMAT f, D3D12_RESOURCE_FLAGS fl, bool compartilhada) {
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = w;
    d.Height = h;
    d.DepthOrArraySize = 1;
    d.MipLevels = 1;
    d.Format = f;
    d.SampleDesc.Count = 1;
    d.Flags = fl;
    // o Direct3D 11 (RTX Video) só abre textura compartilhada com UAV se ela tiver acesso simultâneo
    if (compartilhada && (fl & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS))
        d.Flags |= D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS;
    auto hp = heap(D3D12_HEAP_TYPE_DEFAULT);
    r = Rec{};
    HRESULT hr = dev_->CreateCommittedResource(&hp, compartilhada ? D3D12_HEAP_FLAG_SHARED : D3D12_HEAP_FLAG_NONE, &d,
                                               D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&r.r));
    if (FAILED(hr)) {
        registrar("Textura " + std::to_string(w) + "x" + std::to_string(h) + " falhou (" + hr_txt(hr) + ")");
        return false;
    }
    r.w = w;
    r.h = h;
    return true;
}

bool Motor::criar_buffer(Rec& r, uint64_t bytes) {
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = bytes;
    d.Height = 1;
    d.DepthOrArraySize = 1;
    d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    auto hp = heap(D3D12_HEAP_TYPE_DEFAULT);
    r = Rec{};
    return SUCCEEDED(dev_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COMMON,
                                                   nullptr, IID_PPV_ARGS(&r.r)));
}

void Motor::mudar(Rec& r, D3D12_RESOURCE_STATES s) {
    if (!r.r || r.s == s) return;
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = r.r.Get();
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = r.s;
    b.Transition.StateAfter = s;
    barr_.push_back(b);
    r.s = s;
}

void Motor::barreiras() {
    if (!barr_.empty()) lista_->ResourceBarrier(UINT(barr_.size()), barr_.data());
    barr_.clear();
}

void Motor::esperar_gpu() {
    uint64_t v = ++valor_;
    fila_->Signal(cerca_.Get(), v);
    if (cerca_->GetCompletedValue() < v) {
        cerca_->SetEventOnCompletion(v, evento_);
        WaitForSingleObject(evento_, 5000);
    }
}

bool Motor::iniciar(HWND janela, uint32_t largura, uint32_t altura_total, uint32_t altura_tela, HMONITOR monitor) {
    janela_ = janela;
    larg_ = largura;
    alt_total_ = altura_total;
    alt_tela_ = altura_tela;
    UINT flags_fab = 0;
    if (GetEnvironmentVariableW(L"PSTUDO_TELA_DEBUG", nullptr, 0)) {
        ComPtr<ID3D12Debug> dbg;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dbg)))) dbg->EnableDebugLayer();
        flags_fab = DXGI_CREATE_FACTORY_DEBUG;
    }
    HRESULT hr = CreateDXGIFactory2(flags_fab, IID_PPV_ARGS(&fab_));
    if (FAILED(hr) && flags_fab) hr = CreateDXGIFactory2(0, IID_PPV_ARGS(&fab_));   // sem as Ferramentas Gráficas
    if (FAILED(hr)) { registrar("DXGI: " + hr_txt(hr)); return false; }
    for (UINT i = 0; fab_->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                                                       IID_PPV_ARGS(&adap_)) != DXGI_ERROR_NOT_FOUND; i++) {
        DXGI_ADAPTER_DESC1 d{};
        adap_->GetDesc1(&d);
        if (!(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) &&
            SUCCEEDED(D3D12CreateDevice(adap_.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev_)))) {
            nome_gpu = w_utf8(d.Description);
            break;
        }
        adap_.Reset();
    }
    if (!dev_) { registrar("Nenhuma placa de vídeo com DirectX 12"); return false; }

    // o monitor está com HDR ligado?
    ComPtr<IDXGIOutput> saida;
    for (UINT i = 0; adap_->EnumOutputs(i, &saida) != DXGI_ERROR_NOT_FOUND; i++) {
        DXGI_OUTPUT_DESC od{};
        saida->GetDesc(&od);
        ComPtr<IDXGIOutput6> s6;
        if (od.Monitor == monitor && SUCCEEDED(saida.As(&s6))) {
            DXGI_OUTPUT_DESC1 d1{};
            s6->GetDesc1(&d1);
            tela_hdr = d1.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
            nits_max = d1.MaxLuminance;
        }
        saida.Reset();
    }

    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    qd.Priority = D3D12_COMMAND_QUEUE_PRIORITY_HIGH;
    if (FAILED(dev_->CreateCommandQueue(&qd, IID_PPV_ARGS(&fila_)))) {
        qd.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
        hr = dev_->CreateCommandQueue(&qd, IID_PPV_ARGS(&fila_));
        if (FAILED(hr)) { registrar("Fila: " + hr_txt(hr)); return false; }
    }
    BOOL rasgo = FALSE;
    fab_->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &rasgo, sizeof(rasgo));
    rasgo_ok_ = rasgo == TRUE;

    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = larg_;
    sd.Height = alt_total_;
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 3;
    sd.Scaling = DXGI_SCALING_NONE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT | (rasgo_ok_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);
    ComPtr<IDXGISwapChain1> sc1;
    hr = fab_->CreateSwapChainForHwnd(fila_.Get(), janela_, &sd, nullptr, nullptr, &sc1);
    if (FAILED(hr)) { registrar("Swap chain: " + hr_txt(hr)); return false; }
    sc1.As(&troca_);
    fab_->MakeWindowAssociation(janela_, DXGI_MWA_NO_ALT_ENTER);
    troca_->SetMaximumFrameLatency(1);
    espera_troca_ = troca_->GetFrameLatencyWaitableObject();

    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    hd.NumDescriptors = 3;
    dev_->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&rtv_));
    tam_rtv_ = dev_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    hd.NumDescriptors = D_TOTAL;
    hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    dev_->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap_));
    tam_desc_ = dev_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    troca_hdr_ = true;                      // força montar os buffers SDR
    if (!trocar_formato_tela(false)) return false;

    for (auto& a : aloc_) dev_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a));
    dev_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, aloc_[0].Get(), nullptr, IID_PPV_ARGS(&lista_));
    lista_->Close();
    hr = dev_->CreateFence(0, D3D12_FENCE_FLAG_SHARED, IID_PPV_ARGS(&cerca_));
    if (FAILED(hr)) { registrar("Cerca: " + hr_txt(hr)); return false; }
    evento_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    D3D12_RESOURCE_DESC ud{};
    ud.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    ud.Width = TAM_VAGA * 2;
    ud.Height = 1;
    ud.DepthOrArraySize = 1;
    ud.MipLevels = 1;
    ud.SampleDesc.Count = 1;
    ud.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    auto hu = heap(D3D12_HEAP_TYPE_UPLOAD);
    hr = dev_->CreateCommittedResource(&hu, D3D12_HEAP_FLAG_NONE, &ud, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                       IID_PPV_ARGS(&upload_));
    if (FAILED(hr)) { registrar("Upload: " + hr_txt(hr)); return false; }
    D3D12_RANGE nada{0, 0};
    upload_->Map(0, &nada, reinterpret_cast<void**>(&upload_ptr_));

    // assinaturas: cálculo (8 constantes, 2 SRV, 2 UAV) e composição (44 constantes, 5 SRV)
    D3D12_STATIC_SAMPLER_DESC am{};
    am.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    am.AddressU = am.AddressV = am.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    am.MaxLOD = D3D12_FLOAT32_MAX;
    am.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    auto assinatura = [&](std::vector<D3D12_ROOT_PARAMETER> p, ComPtr<ID3D12RootSignature>& rs) {
        D3D12_ROOT_SIGNATURE_DESC d{};
        d.NumParameters = UINT(p.size());
        d.pParameters = p.data();
        d.NumStaticSamplers = 1;
        d.pStaticSamplers = &am;
        ComPtr<ID3DBlob> blob, err;
        HRESULT h = D3D12SerializeRootSignature(&d, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err);
        if (FAILED(h)) {
            registrar(std::string("Assinatura: ") + (err ? static_cast<const char*>(err->GetBufferPointer()) : ""));
            return false;
        }
        return SUCCEEDED(dev_->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&rs)));
    };
    D3D12_DESCRIPTOR_RANGE r_srv2{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 0, 0, D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND};
    D3D12_DESCRIPTOR_RANGE r_uav2{D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 2, 0, 0, D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND};
    D3D12_DESCRIPTOR_RANGE r_srv5{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 5, 0, 0, D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND};
    D3D12_ROOT_PARAMETER pc[3]{};
    pc[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    pc[0].Constants.Num32BitValues = sizeof(ConstProc) / 4;
    pc[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    pc[1].DescriptorTable = {1, &r_srv2};
    pc[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    pc[2].DescriptorTable = {1, &r_uav2};
    if (!assinatura({pc[0], pc[1], pc[2]}, rs_calc_)) return false;
    D3D12_ROOT_PARAMETER pg[2]{};
    pg[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    pg[0].Constants.Num32BitValues = sizeof(ConstComp) / 4;
    pg[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    pg[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    pg[1].DescriptorTable = {1, &r_srv5};
    pg[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    if (!assinatura({pg[0], pg[1]}, rs_comp_)) return false;

    auto calc = [&](const BYTE* cs, size_t n, ComPtr<ID3D12PipelineState>& pso) {
        D3D12_COMPUTE_PIPELINE_STATE_DESC d{};
        d.pRootSignature = rs_calc_.Get();
        d.CS = {cs, n};
        HRESULT h = dev_->CreateComputePipelineState(&d, IID_PPV_ARGS(&pso));
        if (FAILED(h)) registrar("Shader: " + hr_txt(h));
        return SUCCEEDED(h);
    };
    if (!calc(g_desempacota, sizeof(g_desempacota), pso_desemp_) || !calc(g_simples, sizeof(g_simples), pso_simples_) ||
        !calc(g_easu, sizeof(g_easu), pso_easu_) || !calc(g_rcas, sizeof(g_rcas), pso_rcas_))
        return false;
    auto graf = [&](DXGI_FORMAT f, ComPtr<ID3D12PipelineState>& pso) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
        d.pRootSignature = rs_comp_.Get();
        d.VS = {g_compoe_vs, sizeof(g_compoe_vs)};
        d.PS = {g_compoe_ps, sizeof(g_compoe_ps)};
        d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        d.SampleMask = UINT_MAX;
        d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        d.RasterizerState.DepthClipEnable = TRUE;
        d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        d.NumRenderTargets = 1;
        d.RTVFormats[0] = f;
        d.SampleDesc.Count = 1;
        HRESULT h = dev_->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&pso));
        if (FAILED(h)) registrar("Shader de composição: " + hr_txt(h));
        return SUCCEEDED(h);
    };
    if (!graf(DXGI_FORMAT_R8G8B8A8_UNORM, pso_comp_sdr_) || !graf(DXGI_FORMAT_R10G10B10A2_UNORM, pso_comp_hdr_))
        return false;

    for (auto& o : osd_)
        if (!criar_textura(o, OSD_W, OSD_H, DXGI_FORMAT_R8G8B8A8_UNORM, D3D12_RESOURCE_FLAG_NONE, false)) return false;
    descritores();

    if (rtx.iniciar(adap_.Get(), dev_.Get(), cerca_.Get())) rtx.testar();
    return true;
}

bool Motor::trocar_formato_tela(bool hdr) {
    if (hdr == troca_hdr_) return true;
    if (fila_ && cerca_) esperar_gpu();
    for (auto& b : buffers_) b.Reset();
    const DXGI_FORMAT f = hdr ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM;
    HRESULT hr = troca_->ResizeBuffers(3, larg_, alt_total_, f,
                                       DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT |
                                           (rasgo_ok_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0));
    if (FAILED(hr)) { registrar("ResizeBuffers: " + hr_txt(hr)); return false; }
    const auto cs = hdr ? DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020 : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
    UINT suporte = 0;
    if (SUCCEEDED(troca_->CheckColorSpaceSupport(cs, &suporte)) &&
        (suporte & DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT))
        troca_->SetColorSpace1(cs);
    else if (hdr)
        registrar("A tela não aceitou o espaço de cor HDR10");
    for (UINT i = 0; i < 3; i++) {
        troca_->GetBuffer(i, IID_PPV_ARGS(&buffers_[i]));
        auto h = rtv_->GetCPUDescriptorHandleForHeapStart();
        h.ptr += SIZE_T(i) * tam_rtv_;
        dev_->CreateRenderTargetView(buffers_[i].Get(), nullptr, h);
        estado_buf_[i] = D3D12_RESOURCE_STATE_PRESENT;
    }
    troca_hdr_ = hdr;
    return true;
}

bool Motor::ajustar_entrada(uint32_t w, uint32_t h, uint32_t stride) {
    if (w == in_w_ && h == in_h_ && stride == in_stride_) return true;
    esperar_gpu();
    rtx.soltar();
    in_w_ = in_h_ = in_stride_ = 0;
    const uint64_t bytes = (uint64_t(stride) * h + 16 + 3) & ~3ull;
    if (!criar_buffer(ent_, bytes) ||
        !criar_textura(src_, w, h, DXGI_FORMAT_R8G8B8A8_UNORM,
                       D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS | D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, true) ||
        !criar_textura(cru_, w, h, DXGI_FORMAT_R8G8B8A8_UNORM, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, false)) {
        descritores();
        return false;
    }
    in_w_ = w;
    in_h_ = h;
    in_stride_ = stride;
    descritores();
    registrar("Motor: quadro da placa " + std::to_string(w) + "x" + std::to_string(h));
    return true;
}

bool Motor::ajustar_saida(uint32_t vw, uint32_t vh, bool hdr) {
    const bool falta_hdr = hdr && (!hdr_.r || hdr_.w != vw || hdr_.h != vh);
    if (vw == vw_ && vh == vh_ && !falta_hdr) return true;
    esperar_gpu();
    rtx.soltar();
    const auto fl = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS | D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    bool ok = true;
    if (vw != vw_ || vh != vh_) {
        ok = criar_textura(amp_, vw, vh, DXGI_FORMAT_R8G8B8A8_UNORM, fl, true) &&
             criar_textura(fin_, vw, vh, DXGI_FORMAT_R8G8B8A8_UNORM, fl, true);
        hdr_ = Rec{};
        vw_ = ok ? vw : 0;
        vh_ = ok ? vh : 0;
    }
    if (ok && hdr)
        ok = criar_textura(hdr_, vw, vh, DXGI_FORMAT_R10G10B10A2_UNORM, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, true);
    descritores();
    return ok;
}

void Motor::despachar(ID3D12PipelineState* pso, int srv, int uav, uint32_t gx, uint32_t gy, const void* c) {
    lista_->SetPipelineState(pso);
    lista_->SetComputeRootSignature(rs_calc_.Get());
    lista_->SetComputeRoot32BitConstants(0, sizeof(ConstProc) / 4, c, 0);
    lista_->SetComputeRootDescriptorTable(1, gpu(srv));
    lista_->SetComputeRootDescriptorTable(2, gpu(uav));
    lista_->Dispatch(gx, gy, 1);
}

void Motor::mandar_lista() {
    barreiras();
    lista_->Close();
    ID3D12CommandList* l[] = {lista_.Get()};
    fila_->ExecuteCommandLists(1, l);
}

void Motor::reabrir_lista() {
    lista_->Reset(aloc_[vaga_].Get(), nullptr);
    ID3D12DescriptorHeap* hs[] = {heap_.Get()};
    lista_->SetDescriptorHeaps(1, hs);
}

void Motor::texto(int i, const std::wstring& t) {
    if (i < 0 || i > 2 || t == textos_[i]) return;
    textos_[i] = t;
    const float s = std::max(1.0f, alt_tela_ / 1080.0f);
    bm_[i] = t.empty() ? Bitmap{} : desenhar_texto(t, int(std::lround(26 * s * (i ? 0.85f : 1.0f))));
    bm_[i].w = std::min<int>(bm_[i].w, OSD_W);
    bm_[i].h = std::min<int>(bm_[i].h, OSD_H);
    texto_novo_[i] = true;
}

bool Motor::desenhar(const Ajustes& a, const QuadroNovo* q) {
    vaga_ = (vaga_ + 1) % 2;
    if (cerca_->GetCompletedValue() < valores_[vaga_]) {
        cerca_->SetEventOnCompletion(valores_[vaga_], evento_);
        WaitForSingleObject(evento_, 2000);
    }
    uint8_t* up = upload_ptr_ + TAM_VAGA * vaga_;
    const uint64_t ofs_up = TAM_VAGA * vaga_;
    bool novo = false;
    uint64_t bytes = 0;
    if (q && q->dados && q->w && q->h) {
        bytes = uint64_t(q->stride) * q->h;
        if (bytes <= TAM_QUADRO && q->stride >= q->w * 3) {
            if (!ajustar_entrada(q->w, q->h, q->stride)) return false;
            std::memcpy(up, q->dados, size_t(bytes));
            novo = !q->ainda_valido || q->ainda_valido();
        }
    }
    // retângulo da imagem: cabe na tela mantendo a proporção
    uint32_t vw = 0, vh = 0, x0 = 0, y0 = 0;
    float esc = 1;
    if (in_w_) {
        esc = std::min(float(larg_) / in_w_, float(alt_tela_) / in_h_);
        vw = std::max(2u, uint32_t(std::lround(in_w_ * esc)));
        vh = std::max(2u, uint32_t(std::lround(in_h_ * esc)));
        x0 = (larg_ - vw) / 2;
        y0 = (alt_tela_ - vh) / 2;
    }
    const bool quer_hdr = a.hdr && tela_hdr && rtx.hdr() == Disponivel::Sim && !rtx_hdr_falhou_ && in_w_;
    if (in_w_ && !ajustar_saida(vw, vh, quer_hdr)) return false;
    if (!trocar_formato_tela(quer_hdr)) return false;

    aloc_[vaga_]->Reset();
    reabrir_lista();

    // textos novos dos avisos
    for (int i = 0; i < 3; i++) {
        if (!texto_novo_[i] || bm_[i].w <= 0 || bm_[i].h <= 0) {
            texto_novo_[i] = false;
            continue;
        }
        const uint32_t pitch = (bm_[i].w * 4 + 255) & ~255u;
        const uint64_t ofs = OFS_OSD + TAM_OSD * i;
        for (int y = 0; y < bm_[i].h; y++)
            std::memcpy(up + ofs + uint64_t(y) * pitch, bm_[i].px.data() + size_t(y) * bm_[i].w, size_t(bm_[i].w) * 4);
        mudar(osd_[i], D3D12_RESOURCE_STATE_COPY_DEST);
        barreiras();
        D3D12_TEXTURE_COPY_LOCATION de{}, para{};
        de.pResource = upload_.Get();
        de.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        de.PlacedFootprint.Offset = ofs_up + ofs;
        de.PlacedFootprint.Footprint = {DXGI_FORMAT_R8G8B8A8_UNORM, UINT(bm_[i].w), UINT(bm_[i].h), 1, pitch};
        para.pResource = osd_[i].r.Get();
        para.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        lista_->CopyTextureRegion(&para, 0, 0, 0, &de, nullptr);
        texto_novo_[i] = false;
    }

    int tabela = D_COMP_AMP;
    bool final_hdr = false;
    if (in_w_) {
        ConstProc c{{in_w_, in_h_}, {vw, vh}, in_stride_, uint32_t(a.faixa), a.nitidez, 0};
        const uint32_t gx_in = (in_w_ + 7) / 8, gy_in = (in_h_ + 7) / 8, gx = (vw + 7) / 8, gy = (vh + 7) / 8;
        if (novo) {
            mudar(ent_, D3D12_RESOURCE_STATE_COPY_DEST);
            barreiras();
            lista_->CopyBufferRegion(ent_.r.Get(), 0, upload_.Get(), ofs_up, bytes);
        }
        // sempre refaz a imagem: o custo é pequeno e os ajustes mudam na hora
        mudar(ent_, LEITURA);
        mudar(src_, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        mudar(cru_, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        barreiras();
        despachar(pso_desemp_.Get(), D_DESEMP_SRV, D_DESEMP_UAV, gx_in, gy_in, &c);

        int amp = (a.ligado && esc > 1.01f) ? a.ampliacao : AMP_SIMPLES;
        if (amp == AMP_RTX && (rtx.vsr() != Disponivel::Sim || rtx_vsr_falhou_)) amp = AMP_FSR;
        if (amp == AMP_RTX && !rtx.preparar_vsr(dev_.Get(), src_.r.Get(), amp_.r.Get())) {
            rtx_vsr_falhou_ = true;
            amp = AMP_FSR;
        }
        if (amp == AMP_RTX) {
            mudar(src_, D3D12_RESOURCE_STATE_COMMON);
            mudar(amp_, D3D12_RESOURCE_STATE_COMMON);
            mandar_lista();
            const uint64_t v1 = ++valor_, v2 = ++valor_;
            fila_->Signal(cerca_.Get(), v1);
            const bool ok = rtx.rodar_vsr(v1, v2);
            fila_->Wait(cerca_.Get(), v2);
            reabrir_lista();
            if (!ok) {
                rtx_vsr_falhou_ = true;
                amp = AMP_FSR;
            }
        }
        if (amp != AMP_RTX) {
            mudar(src_, LEITURA);
            mudar(amp_, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            barreiras();
            despachar(amp == AMP_FSR ? pso_easu_.Get() : pso_simples_.Get(), D_ESC_SRV, D_ESC_UAV, gx, gy, &c);
        }
        amp_usada_ = amp == AMP_RTX ? "rtx" : amp == AMP_FSR ? "fsr" : "simples";
        Rec* atual = &amp_;
        if (amp != AMP_SIMPLES && a.nitidez > 0.001f) {
            mudar(amp_, LEITURA);
            mudar(fin_, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            barreiras();
            despachar(pso_rcas_.Get(), D_RCAS_SRV, D_RCAS_UAV, gx, gy, &c);
            atual = &fin_;
            tabela = D_COMP_FIN;
        }
        if (quer_hdr && rtx.preparar_hdr(dev_.Get(), atual->r.Get(), hdr_.r.Get())) {
            mudar(*atual, D3D12_RESOURCE_STATE_COMMON);
            mudar(hdr_, D3D12_RESOURCE_STATE_COMMON);
            mandar_lista();
            const uint64_t v1 = ++valor_, v2 = ++valor_;
            fila_->Signal(cerca_.Get(), v1);
            const bool ok = rtx.rodar_hdr(v1, v2);
            fila_->Wait(cerca_.Get(), v2);
            reabrir_lista();
            if (ok) {
                tabela = D_COMP_HDR;
                final_hdr = true;
            } else {
                rtx_hdr_falhou_ = true;
            }
        } else if (quer_hdr) {
            rtx_hdr_falhou_ = true;
        }
        mudar(*atual, LEITURA);
        if (final_hdr) mudar(hdr_, LEITURA);
        mudar(cru_, LEITURA);
    }
    hdr_usado_ = final_hdr;
    for (auto& o : osd_) mudar(o, LEITURA);

    // composição na tela
    const UINT ib = troca_->GetCurrentBackBufferIndex();
    D3D12_RESOURCE_BARRIER bb{};
    bb.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    bb.Transition.pResource = buffers_[ib].Get();
    bb.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    bb.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    bb.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barr_.push_back(bb);
    barreiras();
    auto rtv = rtv_->GetCPUDescriptorHandleForHeapStart();
    rtv.ptr += SIZE_T(ib) * tam_rtv_;
    lista_->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    D3D12_VIEWPORT vp{0, 0, float(larg_), float(alt_total_), 0, 1};
    D3D12_RECT rc{0, 0, LONG(larg_), LONG(alt_total_)};
    lista_->RSSetViewports(1, &vp);
    lista_->RSSetScissorRects(1, &rc);

    ConstComp k{};
    k.video[0] = int32_t(x0);
    k.video[1] = int32_t(y0);
    k.video[2] = int32_t(vw);
    k.video[3] = int32_t(vh);
    k.modo = (troca_hdr_ ? 1u : 0u) | (final_hdr ? 2u : 0u) | (a.comparar && in_w_ ? 4u : 0u);
    k.tam_cru[0] = in_w_;
    k.tam_cru[1] = in_h_;
    k.nits_sdr = 203.0f;
    const float s = std::max(1.0f, alt_tela_ / 1080.0f);
    if (opac_aviso_ > 0 && bm_[0].w > 0) {
        const float padx = 22 * s, pady = 12 * s, m = 32 * s, cx = padx - 2 * s;
        const float pw = bm_[0].w + 2 * padx + 14 * s, ph = bm_[0].h + 2 * pady;
        const float x = larg_ - pw - m, y = m;
        k.el[0] = {{x, y, pw, ph}, {x + cx + 14 * s, y + pady, float(bm_[0].w), float(bm_[0].h)},
                   {opac_aviso_, 5 * s, cx, 1}};
    }
    if (a.comparar && in_w_) {
        const float m = 20 * s, px = 16 * s, py = 8 * s;
        for (int i = 1; i <= 2; i++) {
            if (bm_[i].w <= 0) continue;
            const float pw = bm_[i].w + 2 * px, ph = bm_[i].h + 2 * py;
            // embaixo da imagem: em cima fica o aviso
            const float x = i == 1 ? x0 + m : x0 + vw - m - pw, y = y0 + vh - m - ph;
            k.el[i] = {{x, y, pw, ph}, {x + px, y + py, float(bm_[i].w), float(bm_[i].h)}, {1, 0, 0, 0}};
        }
    }
    lista_->SetPipelineState(troca_hdr_ ? pso_comp_hdr_.Get() : pso_comp_sdr_.Get());
    lista_->SetGraphicsRootSignature(rs_comp_.Get());
    lista_->SetGraphicsRoot32BitConstants(0, sizeof(ConstComp) / 4, &k, 0);
    lista_->SetGraphicsRootDescriptorTable(1, gpu(tabela));
    lista_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    lista_->DrawInstanced(3, 1, 0, 0);
    ComPtr<ID3D12Resource> leitura;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    if (!foto_.empty()) {          // cópia da imagem que vai para a tela
        const auto desc = buffers_[ib]->GetDesc();
        UINT64 total = 0;
        dev_->GetCopyableFootprints(&desc, 0, 1, 0, &fp, nullptr, nullptr, &total);
        D3D12_RESOURCE_DESC rd{};
        rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        rd.Width = total;
        rd.Height = 1;
        rd.DepthOrArraySize = 1;
        rd.MipLevels = 1;
        rd.SampleDesc.Count = 1;
        rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        auto hr_ = heap(D3D12_HEAP_TYPE_READBACK);
        if (SUCCEEDED(dev_->CreateCommittedResource(&hr_, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST,
                                                    nullptr, IID_PPV_ARGS(&leitura)))) {
            bb.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
            bb.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
            barr_.push_back(bb);
            barreiras();
            D3D12_TEXTURE_COPY_LOCATION de{}, para{};
            de.pResource = buffers_[ib].Get();
            de.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            para.pResource = leitura.Get();
            para.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            para.PlacedFootprint = fp;
            lista_->CopyTextureRegion(&para, 0, 0, 0, &de, nullptr);
            bb.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
        } else {
            bb.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        }
    } else {
        bb.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    }
    bb.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    barr_.push_back(bb);
    mandar_lista();
    if (leitura) {
        esperar_gpu();
        salvar_foto(leitura.Get(), fp, troca_hdr_);
    }

    HRESULT hr = a.vsync ? troca_->Present(1, 0) : troca_->Present(0, rasgo_ok_ ? DXGI_PRESENT_ALLOW_TEARING : 0);
    valores_[vaga_] = ++valor_;
    fila_->Signal(cerca_.Get(), valores_[vaga_]);
    if (FAILED(hr)) {
        registrar("Present: " + hr_txt(hr) + (hr == DXGI_ERROR_DEVICE_REMOVED ? " (" + hr_txt(dev_->GetDeviceRemovedReason()) + ")" : ""));
        return false;
    }
    return true;
}

void Motor::salvar_foto(ID3D12Resource* buf, const D3D12_PLACED_SUBRESOURCE_FOOTPRINT& fp, bool dez_bits) {
    const std::wstring caminho = foto_;
    foto_.clear();
    uint8_t* p = nullptr;
    D3D12_RANGE r{0, SIZE_T(fp.Footprint.RowPitch) * fp.Footprint.Height};
    if (FAILED(buf->Map(0, &r, reinterpret_cast<void**>(&p)))) return;
    const uint32_t w = fp.Footprint.Width, h = std::min(fp.Footprint.Height, alt_tela_);
    const uint32_t linha = (w * 3 + 3) & ~3u;
    std::vector<uint8_t> bmp(54 + size_t(linha) * h, 0);
    auto u32 = [&](size_t o, uint32_t v) { std::memcpy(&bmp[o], &v, 4); };
    bmp[0] = 'B';
    bmp[1] = 'M';
    u32(2, uint32_t(bmp.size()));
    u32(10, 54);
    u32(14, 40);
    u32(18, w);
    u32(22, uint32_t(-int32_t(h)));          // de cima para baixo
    bmp[26] = 1;
    bmp[28] = 24;
    u32(34, linha * h);
    for (uint32_t y = 0; y < h; y++) {
        const uint32_t* src = reinterpret_cast<const uint32_t*>(p + size_t(y) * fp.Footprint.RowPitch);
        uint8_t* dst = &bmp[54 + size_t(y) * linha];
        for (uint32_t x = 0; x < w; x++) {
            const uint32_t v = src[x];
            uint32_t cr, cg, cb;
            if (dez_bits) {
                cr = ((v >> 0) & 1023) >> 2;
                cg = ((v >> 10) & 1023) >> 2;
                cb = ((v >> 20) & 1023) >> 2;
            } else {
                cr = v & 255;
                cg = (v >> 8) & 255;
                cb = (v >> 16) & 255;
            }
            dst[x * 3] = uint8_t(cb);
            dst[x * 3 + 1] = uint8_t(cg);
            dst[x * 3 + 2] = uint8_t(cr);
        }
    }
    D3D12_RANGE nada{0, 0};
    buf->Unmap(0, &nada);
    HANDLE f = CreateFileW(caminho.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        enviar("foto erro");
        return;
    }
    DWORD n = 0;
    WriteFile(f, bmp.data(), DWORD(bmp.size()), &n, nullptr);
    CloseHandle(f);
    enviar("foto ok " + w_utf8(caminho));
}

void Motor::encerrar() {
    if (fila_ && cerca_) esperar_gpu();
    rtx.soltar();
    if (evento_) CloseHandle(evento_);
    evento_ = nullptr;
}
