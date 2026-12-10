// PSTudoTela - desenho na placa de vídeo com DirectX 12.
// Copyright (C) 2026 MrKitanoX. GPL-3.0 (ver LICENSE na raiz do projeto).
#pragma once
#include "comum.h"
#include "rtx.h"
#include <functional>

enum Ampliacao { AMP_SIMPLES = 0, AMP_FSR = 1, AMP_RTX = 2 };

struct Ajustes {
    bool ligado = false;          // atalho F: liga e desliga a ampliação escolhida
    int ampliacao = AMP_FSR;      // qual ampliação o F liga
    float nitidez = 0.5f;
    int faixa = 0;                // 1 = corrige o RGB limitado do PS3
    bool vsync = true;
    bool comparar = false;
    bool hdr = false;             // RTX Video HDR
    bool operator==(const Ajustes&) const = default;
};

struct QuadroNovo {               // quadro da placa na memória compartilhada
    const uint8_t* dados = nullptr;
    uint32_t w = 0, h = 0, stride = 0;
    std::function<bool()> ainda_valido;    // confere se o PSTudo não reescreveu a vaga durante a cópia
};

class Motor {
public:
    bool iniciar(HWND janela, uint32_t largura, uint32_t altura_total, uint32_t altura_tela, HMONITOR monitor);
    // Desenha e mostra. quadro = nullptr: redesenha o último (aviso animando, ajuste mudou).
    bool desenhar(const Ajustes& a, const QuadroNovo* quadro);
    void texto(int i, const std::wstring& t);      // 0 = aviso, 1 e 2 = etiquetas do comparador
    void opacidade_aviso(float o) { opac_aviso_ = o; }
    void pedir_foto(const std::wstring& caminho) { foto_ = caminho; }   // salva a próxima imagem em .bmp
    void encerrar();

    std::string nome_gpu;
    bool tela_hdr = false;        // o Windows está com HDR ligado neste monitor
    float nits_max = 0;
    bool tem_quadro() const { return in_w_ != 0; }
    const char* ampliacao_usada() const { return amp_usada_; }
    bool hdr_usado() const { return hdr_usado_; }
    HANDLE espera() const { return espera_troca_; }      // sinaliza quando cabe mais uma imagem na fila
    // medição do ritmo: qual Present apareceu na tela, em que batida do monitor e em que instante
    bool estatisticas(DXGI_FRAME_STATISTICS& st) const { return troca_ && SUCCEEDED(troca_->GetFrameStatistics(&st)); }
    UINT ultimo_present() const {
        UINT n = 0;
        if (troca_) troca_->GetLastPresentCount(&n);
        return n;
    }
    Rtx rtx;

private:
    struct Rec {
        ComPtr<ID3D12Resource> r;
        D3D12_RESOURCE_STATES s = D3D12_RESOURCE_STATE_COMMON;
        uint32_t w = 0, h = 0;
    };
    bool criar_textura(Rec& r, uint32_t w, uint32_t h, DXGI_FORMAT f, D3D12_RESOURCE_FLAGS fl, bool compartilhada);
    bool criar_buffer(Rec& r, uint64_t bytes);
    void mudar(Rec& r, D3D12_RESOURCE_STATES s);
    void barreiras();
    void esperar_gpu();
    bool ajustar_entrada(uint32_t w, uint32_t h, uint32_t stride);
    bool ajustar_saida(uint32_t vw, uint32_t vh, bool hdr);
    bool trocar_formato_tela(bool hdr);
    void descritores();
    D3D12_CPU_DESCRIPTOR_HANDLE cpu(int i) const;
    D3D12_GPU_DESCRIPTOR_HANDLE gpu(int i) const;
    void srv_tex(int i, ID3D12Resource* r, DXGI_FORMAT f);
    void uav_tex(int i, ID3D12Resource* r, DXGI_FORMAT f);
    void srv_buf(int i, ID3D12Resource* r, uint32_t bytes);
    void despachar(ID3D12PipelineState* pso, int srv, int uav, uint32_t gx, uint32_t gy, const void* c);
    void mandar_lista();
    void reabrir_lista();

    HWND janela_ = nullptr;
    uint32_t larg_ = 0, alt_total_ = 0, alt_tela_ = 0;
    ComPtr<IDXGIFactory6> fab_;
    ComPtr<IDXGIAdapter1> adap_;
    ComPtr<ID3D12Device> dev_;
    ComPtr<ID3D12CommandQueue> fila_;
    ComPtr<IDXGISwapChain4> troca_;
    HANDLE espera_troca_ = nullptr;
    bool rasgo_ok_ = false;
    bool troca_hdr_ = false;
    ComPtr<ID3D12DescriptorHeap> rtv_, heap_;
    UINT tam_rtv_ = 0, tam_desc_ = 0;
    ComPtr<ID3D12Resource> buffers_[3];
    D3D12_RESOURCE_STATES estado_buf_[3] = {};
    ComPtr<ID3D12CommandAllocator> aloc_[2];
    ComPtr<ID3D12GraphicsCommandList> lista_;
    ComPtr<ID3D12Fence> cerca_;
    HANDLE evento_ = nullptr;
    uint64_t valor_ = 0, valores_[2] = {};
    uint32_t vaga_ = 0;
    ComPtr<ID3D12Resource> upload_;
    uint8_t* upload_ptr_ = nullptr;
    ComPtr<ID3D12RootSignature> rs_calc_, rs_comp_;
    ComPtr<ID3D12PipelineState> pso_desemp_, pso_simples_, pso_easu_, pso_rcas_, pso_comp_sdr_, pso_comp_hdr_;
    std::vector<D3D12_RESOURCE_BARRIER> barr_;

    Rec ent_, src_, cru_, amp_, fin_, hdr_, osd_[3];
    uint32_t in_w_ = 0, in_h_ = 0, in_stride_ = 0;
    uint32_t vw_ = 0, vh_ = 0;
    std::wstring textos_[3];
    Bitmap bm_[3];
    bool texto_novo_[3] = {};
    float opac_aviso_ = 0;
    const char* amp_usada_ = "simples";
    bool hdr_usado_ = false;
    bool rtx_vsr_falhou_ = false, rtx_hdr_falhou_ = false;
    std::wstring foto_;
    void salvar_foto(ID3D12Resource* buf, const D3D12_PLACED_SUBRESOURCE_FOOTPRINT& fp, bool dez_bits);
};
