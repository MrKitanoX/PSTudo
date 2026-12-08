// PSTudoTela - RTX Video (Super Resolution e HDR) pelo processador de vídeo do Direct3D 11.
// Copyright (C) 2026 MrKitanoX. GPL-3.0 (ver LICENSE na raiz do projeto).
//
// O driver da NVIDIA liga o RTX Video quando o programa pede pela extensão do processador de vídeo
// (a mesma que o Chrome, o Edge e o VLC usam). Não precisa de SDK nem de DLL extra: só de uma GeForce RTX
// e de um driver recente. O motor roda em DirectX 12; as texturas e a cerca são compartilhadas com um
// dispositivo Direct3D 11 na mesma placa de vídeo só para este passo.
#pragma once
#include "comum.h"

enum class Disponivel { Nao = 0, Sim = 1, Desligado = 2 };   // Desligado: o driver aceitou, mas não mudou a imagem

class Rtx {
public:
    bool iniciar(IDXGIAdapter1* adaptador, ID3D12Device* d12, ID3D12Fence* cerca12);
    void testar();                      // descobre se o VSR e o HDR funcionam nesta placa/driver
    Disponivel vsr() const { return vsr_; }
    Disponivel hdr() const { return hdr_; }

    // Textura de entrada (RGBA8) -> saída (RGBA8, outro tamanho): Super Resolution.
    bool preparar_vsr(ID3D12Device* d12, ID3D12Resource* ent, ID3D12Resource* sai);
    // Textura SDR (RGBA8) -> HDR10 (R10G10B10A2, PQ/BT.2020), mesmo tamanho: RTX Video HDR.
    bool preparar_hdr(ID3D12Device* d12, ID3D12Resource* ent, ID3D12Resource* sai);
    // Espera a cerca chegar em "esperar", processa e sinaliza "sinal".
    bool rodar_vsr(uint64_t esperar, uint64_t sinal);
    bool rodar_hdr(uint64_t esperar, uint64_t sinal);
    void soltar();

private:
    struct Passo {
        ComPtr<ID3D11Texture2D> ent, sai;
        ComPtr<ID3D11VideoProcessorEnumerator> en;
        ComPtr<ID3D11VideoProcessor> vp;
        ComPtr<ID3D11VideoProcessorInputView> v_ent;
        ComPtr<ID3D11VideoProcessorOutputView> v_sai;
        ID3D12Resource* chave_ent = nullptr;
        ID3D12Resource* chave_sai = nullptr;
        bool ok = false;
    };
    bool montar(Passo& p, ID3D11Texture2D* ent, ID3D11Texture2D* sai, bool hdr, bool ligar_extensao, HRESULT* hr_ext);
    bool abrir(ID3D12Device* d12, ID3D12Resource* r, ComPtr<ID3D11Texture2D>& t);
    bool rodar(Passo& p, uint64_t esperar, uint64_t sinal);
    double diferenca(ID3D11Texture2D* a, ID3D11Texture2D* b);

    ComPtr<ID3D11Device5> dev_;
    ComPtr<ID3D11DeviceContext4> ctx_;
    ComPtr<ID3D11VideoDevice> vdev_;
    ComPtr<ID3D11VideoContext1> vctx_;
    ComPtr<ID3D11Fence> cerca_;
    Passo p_vsr_, p_hdr_;
    Disponivel vsr_ = Disponivel::Nao, hdr_ = Disponivel::Nao;
    bool nvidia_ = false;};
