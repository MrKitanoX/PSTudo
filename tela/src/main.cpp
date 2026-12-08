// PSTudoTela - motor DirectX 12 da aba Tela do PSTudo.
// Copyright (C) 2026 MrKitanoX. GPL-3.0 (ver LICENSE na raiz do projeto).
//
// O PSTudo (Python) abre este programa e conversa com ele assim:
//   - quadros da placa: memória compartilhada (--memoria) + evento (--evento) a cada quadro novo;
//   - comandos: uma linha por comando na entrada padrão (ampliacao, nitidez, faixa, vsync, comparar, hdr,
//     aviso, rotulos, foto, teclas_sair, sair);
//   - respostas: uma linha por evento na saída padrão (pronto, estado, tecla, log, fechou).
#include "comum.h"
#include "motor.h"
#include <timeapi.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace {
std::mutex trava_saida;
std::mutex trava_cmd;
std::deque<std::string> comandos;
HANDLE ev_cmd = nullptr;
bool rodando = true;
std::vector<WPARAM> teclas_sair = {VK_ESCAPE};   // o PSTudo troca com "teclas_sair <vk> <vk>"

LRESULT CALLBACK janela_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (std::find(teclas_sair.begin(), teclas_sair.end(), w) != teclas_sair.end()) {
            rodando = false;
            return 0;
        }
        if (!(l & (1 << 30))) {     // ignora a repetição de tecla segurada
            auto preso = [](int vk) { return (GetKeyState(vk) & 0x8000) ? std::string(" 1") : std::string(" 0"); };
            enviar("tecla " + std::to_string(w) + preso(VK_CONTROL) + preso(VK_SHIFT) + preso(VK_MENU));
        }
        return 0;
    case WM_SYSCHAR:
        return 0;                   // sem o bipe do Alt+tecla
    case WM_LBUTTONDBLCLK:
        rodando = false;
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) {
            SetCursor(nullptr);
            return TRUE;
        }
        break;
    case WM_CLOSE:
        rodando = false;
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

void ler_entrada() {
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    std::string buf;
    char tmp[4096];
    DWORD n = 0;
    while (ReadFile(in, tmp, sizeof(tmp), &n, nullptr) && n > 0) {
        buf.append(tmp, n);
        size_t p;
        while ((p = buf.find('\n')) != std::string::npos) {
            std::string linha = buf.substr(0, p);
            buf.erase(0, p + 1);
            if (!linha.empty() && linha.back() == '\r') linha.pop_back();
            std::lock_guard<std::mutex> g(trava_cmd);
            comandos.push_back(linha);
        }
        SetEvent(ev_cmd);
    }
    std::lock_guard<std::mutex> g(trava_cmd);
    comandos.push_back("sair");      // o PSTudo fechou: fecha junto
    SetEvent(ev_cmd);
}

std::wstring argumento(int argc, wchar_t** argv, const wchar_t* nome) {
    for (int i = 1; i + 1 < argc; i++)
        if (wcscmp(argv[i], nome) == 0) return argv[i + 1];
    return L"";
}
bool tem(int argc, wchar_t** argv, const wchar_t* nome) {
    for (int i = 1; i < argc; i++)
        if (wcscmp(argv[i], nome) == 0) return true;
    return false;
}
}

void enviar(const std::string& linha) {
    std::lock_guard<std::mutex> g(trava_saida);
    std::string s = linha;
    for (auto& c : s)
        if (c == '\n' || c == '\r') c = ' ';
    s += '\n';
    DWORD n = 0;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s.data(), DWORD(s.size()), &n, nullptr);
}

void registrar(const std::string& texto) { enviar("log " + texto); }

std::string hr_txt(HRESULT hr) {
    char b[16];
    snprintf(b, sizeof(b), "0x%08X", unsigned(hr));
    return b;
}

std::wstring utf8_w(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

std::string w_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

Bitmap desenhar_texto(const std::wstring& texto, int altura_px) {
    Bitmap b;
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT f = CreateFontW(-altura_px, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                          CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI Semibold");
    HGDIOBJ antiga = SelectObject(dc, f);
    SIZE tam{};
    GetTextExtentPoint32W(dc, texto.c_str(), int(texto.size()), &tam);
    TEXTMETRICW tm{};
    GetTextMetricsW(dc, &tm);
    b.w = std::max<int>(1, tam.cx + 2);
    b.h = std::max<int>(1, tm.tmHeight);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = b.w;
    bi.bmiHeader.biHeight = -b.h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ antigo_bmp = SelectObject(dc, bmp);
    std::memset(bits, 0, size_t(b.w) * b.h * 4);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TextOutW(dc, 1, 0, texto.c_str(), int(texto.size()));
    GdiFlush();
    b.px.assign(static_cast<uint32_t*>(bits), static_cast<uint32_t*>(bits) + size_t(b.w) * b.h);
    for (auto& p : b.px) {         // cobertura no canal R (o GDI pinta em tons de cinza)
        uint32_t v = std::max({p & 255, (p >> 8) & 255, (p >> 16) & 255});
        p = v | (v << 8) | (v << 16) | 0xFF000000u;
    }
    SelectObject(dc, antigo_bmp);
    SelectObject(dc, antiga);
    DeleteObject(bmp);
    DeleteObject(f);
    DeleteDC(dc);
    return b;
}

int wmain(int argc, wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    timeBeginPeriod(1);
    const std::wstring nome_mem = argumento(argc, argv, L"--memoria");
    const std::wstring nome_ev = argumento(argc, argv, L"--evento");
    const bool compativel = tem(argc, argv, L"--compativel");

    // memória compartilhada com os quadros
    HANDLE ev_quadro = nullptr;
    const CabecalhoQuadros* cab = nullptr;
    if (!nome_mem.empty()) {
        HANDLE mapa = OpenFileMappingW(FILE_MAP_READ, FALSE, nome_mem.c_str());
        if (mapa) cab = static_cast<const CabecalhoQuadros*>(MapViewOfFile(mapa, FILE_MAP_READ, 0, 0, 0));
        if (!cab || cab->magia != MAGIA_QUADROS) {
            enviar("erro memoria");
            return 2;
        }
        ev_quadro = OpenEventW(SYNCHRONIZE, FALSE, nome_ev.c_str());
    }
    if (!ev_quadro) ev_quadro = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    ev_cmd = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    // janela sem borda cobrindo o monitor principal
    HMONITOR mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    const RECT r = mi.rcMonitor;
    const uint32_t larg = r.right - r.left, alt = r.bottom - r.top;
    // 1 pixel a mais que o monitor: o Windows não trata como tela cheia exclusiva (Discord e OBS capturam)
    const uint32_t alt_total = alt + (compativel ? 1 : 0);
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    int hz = 60;
    if (EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1)
        hz = int(dm.dmDisplayFrequency);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = janela_proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"PSTudoTela";
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    RegisterClassExW(&wc);
    HWND janela = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"PSTudo — Tela", WS_POPUP, r.left, r.top,
                                  int(larg), int(alt_total), nullptr, nullptr, wc.hInstance, nullptr);
    if (!janela) {
        enviar("erro janela");
        return 3;
    }

    Motor motor;
    if (!motor.iniciar(janela, larg, alt_total, alt, mon)) {
        enviar("erro motor");
        DestroyWindow(janela);
        return 4;
    }
    ShowWindow(janela, SW_SHOW);
    SetForegroundWindow(janela);
    std::thread(ler_entrada).detach();

    auto disp = [](Disponivel d) { return std::to_string(int(d)); };
    enviar("pronto larg=" + std::to_string(larg) + " alt=" + std::to_string(alt) + " hz=" + std::to_string(hz) +
           " tela_hdr=" + std::to_string(motor.tela_hdr ? 1 : 0) + " nits=" + std::to_string(int(motor.nits_max)) +
           " vsr=" + disp(motor.rtx.vsr()) + " rtxhdr=" + disp(motor.rtx.hdr()) + " gpu=" + motor.nome_gpu);

    Ajustes aj;
    std::wstring aviso;
    double t_aviso = -10;
    LARGE_INTEGER freq, t;
    QueryPerformanceFrequency(&freq);
    auto agora = [&] {
        QueryPerformanceCounter(&t);
        return double(t.QuadPart) / double(freq.QuadPart);
    };
    uint64_t ultimo_seq = 0;
    int mostradas = 0;
    double t_fps = agora();
    bool sujo = true;

    while (rodando) {
        const double idade = agora() - t_aviso;
        const bool animando = !aviso.empty() && idade < 1.3;
        HANDLE hs[2] = {ev_quadro, ev_cmd};
        const DWORD espera = animando ? (aj.vsync ? 0 : 8) : 50;
        MsgWaitForMultipleObjectsEx(2, hs, espera, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        // comandos do PSTudo
        std::deque<std::string> cmds;
        {
            std::lock_guard<std::mutex> g(trava_cmd);
            cmds.swap(comandos);
        }
        for (auto& c : cmds) {
            const size_t sp = c.find(' ');
            const std::string k = c.substr(0, sp), v = sp == std::string::npos ? "" : c.substr(sp + 1);
            const int n = v.empty() ? 0 : std::atoi(v.c_str());
            if (k == "sair") rodando = false;
            else if (k == "ligado") aj.ligado = n != 0;
            else if (k == "ampliacao") aj.ampliacao = std::clamp(n, 0, 2);
            else if (k == "nitidez") aj.nitidez = float(std::clamp(std::atof(v.c_str()), 0.0, 1.0));
            else if (k == "faixa") aj.faixa = n ? 1 : 0;
            else if (k == "vsync") aj.vsync = n != 0;
            else if (k == "comparar") aj.comparar = n != 0;
            else if (k == "hdr") aj.hdr = n != 0;
            else if (k == "teclas_sair") {
                teclas_sair.clear();
                const char* p = v.c_str();
                char* fim = nullptr;
                for (long t = std::strtol(p, &fim, 10); fim != p; t = std::strtol(p, &fim, 10)) {
                    if (t > 0) teclas_sair.push_back(WPARAM(t));
                    p = fim;
                }
            }
            else if (k == "aviso") {
                aviso = utf8_w(v);
                motor.texto(0, aviso);
                t_aviso = agora();
            } else if (k == "foto") {
                motor.pedir_foto(utf8_w(v));
            } else if (k == "rotulos") {
                const size_t tab = v.find('\t');
                motor.texto(1, utf8_w(v.substr(0, tab)));
                motor.texto(2, tab == std::string::npos ? L"" : utf8_w(v.substr(tab + 1)));
            }
            sujo = true;
        }
        if (!rodando) break;
        // quadro novo da placa?
        QuadroNovo q;
        bool novo = false;
        if (cab && cab->seq != ultimo_seq) {
            const uint32_t v = cab->ultima;
            if (v < cab->vagas && v < 8) {
                const VagaQuadro* s = &cab->vaga[v];
                const uint64_t fim = s->seq_fim;
                MemoryBarrier();
                q.dados = reinterpret_cast<const uint8_t*>(cab) + INICIO_DADOS + size_t(v) * cab->bytes_vaga;
                q.w = s->w;
                q.h = s->h;
                q.stride = s->stride;
                q.ainda_valido = [s, fim] {
                    MemoryBarrier();
                    return s->seq_ini == fim;
                };
                novo = fim != 0 && uint64_t(q.stride) * q.h <= cab->bytes_vaga;
                ultimo_seq = cab->seq;
            }
        }
        const double id2 = agora() - t_aviso;
        motor.opacidade_aviso(aviso.empty() || id2 > 1.25 ? 0.0f : id2 < 1.0 ? 1.0f : float(1.0 - (id2 - 1.0) / 0.25));
        if (novo || sujo || animando) {
            WaitForSingleObjectEx(motor.espera(), 100, TRUE);
            if (!motor.desenhar(aj, novo ? &q : nullptr)) {
                enviar("erro desenho");
                break;
            }
            if (novo) mostradas++;
            sujo = false;
        }
        const double ag = agora();
        if (ag - t_fps >= 1.0) {
            enviar("estado fps=" + std::to_string(mostradas / (ag - t_fps)) + " amp=" + motor.ampliacao_usada() +
                   " hdr=" + std::to_string(motor.hdr_usado() ? 1 : 0));
            mostradas = 0;
            t_fps = ag;
        }
    }
    motor.encerrar();
    DestroyWindow(janela);
    enviar("fechou");
    timeEndPeriod(1);
    return 0;
}
