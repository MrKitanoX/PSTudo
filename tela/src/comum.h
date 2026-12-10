// PSTudoTela - motor DirectX 12 da aba Tela do PSTudo.
// Copyright (C) 2026 MrKitanoX. GPL-3.0 (ver LICENSE na raiz do projeto).
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <wrl/client.h>
#include <d3d12.h>
#include <d3d11_4.h>
#include <dxgi1_6.h>
#include <cstdint>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;

// Linhas para o PSTudo (saída padrão). Seguro para várias threads.
void enviar(const std::string& linha);
void registrar(const std::string& texto);       // "log ..." (vai para o registro do PSTudo)
std::string hr_txt(HRESULT hr);
std::wstring utf8_w(const std::string& s);
std::string w_utf8(const std::wstring& s);

// Texto desenhado pelo GDI: cobertura (0-255) no canal R de cada pixel BGRA.
struct Bitmap {
    int w = 0, h = 0;
    std::vector<uint32_t> px;
};
Bitmap desenhar_texto(const std::wstring& texto, int altura_px);

// Bloco de memória compartilhada com o PSTudo: cada quadro da placa chega aqui (BGR, 24 bits).
#pragma pack(push, 1)
struct VagaQuadro {
    volatile uint64_t seq_ini;      // escrito antes dos dados
    volatile uint64_t seq_fim;      // escrito depois dos dados
    volatile uint32_t w, h, stride;
    uint32_t pad_t;
    volatile double t;              // versão 2: horário alisado do quadro na placa (QPC em segundos; 0 = sem)
    uint8_t pad[64 - 40];
};
struct CabecalhoQuadros {
    uint32_t magia;                 // 'PSTT'
    uint32_t versao;                // 1 ou 2 (2 = cada vaga traz o horário do quadro)
    uint32_t vagas;
    uint32_t bytes_vaga;
    volatile uint32_t ultima;       // vaga do quadro mais novo
    uint32_t pad0;
    volatile uint64_t seq;          // número do quadro mais novo
    uint8_t pad1[64 - 32];
    VagaQuadro vaga[8];
};
#pragma pack(pop)
constexpr uint32_t MAGIA_QUADROS = 0x54545350;
constexpr size_t INICIO_DADOS = 4096;
