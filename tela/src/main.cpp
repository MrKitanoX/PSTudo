// PSTudoTela - motor DirectX 12 da aba Tela do PSTudo.
// Copyright (C) 2026 MrKitanoX. GPL-3.0 (ver LICENSE na raiz do projeto).
//
// O PSTudo (Python) abre este programa e conversa com ele assim:
//   - quadros da placa: memória compartilhada (--memoria) + evento (--evento) a cada quadro novo;
//   - comandos: uma linha por comando na entrada padrão (ampliacao, nitidez, faixa, vsync, comparar, hdr,
//     aviso, rotulos, foto, teclas_sair, sair);
//   - respostas: uma linha por evento na saída padrão (pronto, estado, tecla, log, fechou).
//
// Ritmo: a placa USB entrega cada quadro com alguns milissegundos de tremida, e o PSTudo ainda gasta um
// pouco para converter e passar adiante. Mostrar cada quadro no instante em que chega deixa os intervalos
// na tela irregulares (num monitor de 200 Hz, o quadro cai às vezes uma batida antes, às vezes uma depois).
// O PSTudo manda junto o horário "alisado" do quadro (reta pelas entregas mais rápidas) e aqui cada quadro
// vai para a tela nesse horário + uma folga pequena, medida sem parar (quase a maior tremida recente).
#include "comum.h"
#include "motor.h"
#include <timeapi.h>
#include <avrt.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <deque>
#include <mutex>
#include <numeric>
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
    // --janela x y largura altura: janela comum, atrás das outras (só para os testes de ritmo)
    const std::wstring jan_teste = argumento(argc, argv, L"--janela");
    RECT r_teste{};
    const bool teste = !jan_teste.empty() &&
                       swscanf_s(jan_teste.c_str(), L"%ld,%ld,%ld,%ld", &r_teste.left, &r_teste.top, &r_teste.right,
                                 &r_teste.bottom) == 4;
    // a thread que mostra os quadros tem prioridade (o Windows dá preferência a ela, como num jogo)
    DWORD tarefa_mm = 0;
    HANDLE mm = AvSetMmThreadCharacteristicsW(L"Games", &tarefa_mm);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);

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
    const RECT r = teste ? RECT{r_teste.left, r_teste.top, r_teste.left + r_teste.right, r_teste.top + r_teste.bottom}
                         : mi.rcMonitor;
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
    HWND janela = CreateWindowExW(teste ? WS_EX_NOACTIVATE : WS_EX_APPWINDOW, wc.lpszClassName, L"PSTudo — Tela", WS_POPUP, r.left, r.top,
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
    if (teste) {
        ShowWindow(janela, SW_SHOWNOACTIVATE);
        SetWindowPos(janela, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    } else {
        ShowWindow(janela, SW_SHOW);
        SetForegroundWindow(janela);
    }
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

    // ---- ritmo (ver o começo do arquivo)
    bool ritmo = true;                       // "ritmo 0" volta ao jeito antigo (mostra assim que chega)
    double folga = 0.004;                    // espera depois do horário do quadro (segundos)
    std::deque<double> atrasos;              // chegada aqui - horário do quadro, dos últimos ~3 s
    int desde_folga = 0;
    QuadroNovo pend;                         // quadro esperando a hora dele
    bool tem_pend = false;
    double alvo_pend = 0;
    HANDLE relogio = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!relogio) relogio = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    auto armar = [&](double quando) {
        LARGE_INTEGER d;
        d.QuadPart = -std::max<LONGLONG>(1, LONGLONG((quando - agora()) * 1e7));    // relativo, em 100 ns
        SetWaitableTimer(relogio, &d, 0, nullptr, nullptr, FALSE);
    };
    auto percentil = [](std::vector<double> v, double p) {
        if (v.empty()) return 0.0;
        const size_t k = std::min(v.size() - 1, size_t(p * double(v.size() - 1) + 0.5));
        std::nth_element(v.begin(), v.begin() + k, v.end());
        return v[k];
    };

    // ---- medição (vai para o registro do PSTudo a cada 5 s)
    std::vector<double> med_atraso, med_present, med_tela;
    std::vector<int> med_batidas;
    int med_perdidos = 0, med_novos = 0;
    double t_med = agora(), t_ult_present = 0;
    std::deque<UINT> ids_novos;              // Presents que levaram um quadro novo da placa
    UINT ult_visto = 0, ult_id_tela = 0, ult_refresh = 0;
    LONGLONG ult_qpc = 0;
    auto medir_tela = [&] {
        DXGI_FRAME_STATISTICS st{};
        if (!motor.estatisticas(st) || st.PresentCount == ult_visto) return;
        ult_visto = st.PresentCount;
        auto it = std::find(ids_novos.begin(), ids_novos.end(), st.PresentCount);
        if (it == ids_novos.end()) return;
        if (ult_id_tela && it != ids_novos.begin() && *(it - 1) == ult_id_tela && ult_qpc) {
            med_tela.push_back(double(st.SyncQPCTime.QuadPart - ult_qpc) / double(freq.QuadPart));
            med_batidas.push_back(int(st.SyncRefreshCount - ult_refresh));
        }
        ult_id_tela = st.PresentCount;
        ult_refresh = st.SyncRefreshCount;
        ult_qpc = st.SyncQPCTime.QuadPart;
    };
    auto mostrar = [&](const QuadroNovo* q) {
        WaitForSingleObjectEx(motor.espera(), 100, TRUE);
        if (!motor.desenhar(aj, q)) return false;
        if (q) {
            mostradas++;
            med_novos++;
            const double ag = agora();
            if (t_ult_present > 0 && ag - t_ult_present < 0.25) med_present.push_back(ag - t_ult_present);
            t_ult_present = ag;
            ids_novos.push_back(motor.ultimo_present());
            if (ids_novos.size() > 32) ids_novos.pop_front();
        }
        return true;
    };
    auto relatorio = [&] {
        auto ms = [](double s) {
            char b[16];
            snprintf(b, sizeof(b), "%.1f", s * 1000);
            return std::string(b);
        };
        auto resumo = [&](const std::vector<double>& v) {
            if (v.empty()) return std::string("-");
            const double m = std::accumulate(v.begin(), v.end(), 0.0) / v.size();
            double d = 0;
            for (double x : v) d += (x - m) * (x - m);
            d = std::sqrt(d / v.size());
            return ms(m) + " ms (desvio " + ms(d) + ", máx " + ms(*std::max_element(v.begin(), v.end())) + ")";
        };
        std::string bat;
        if (!med_batidas.empty()) {
            std::vector<int> c(16, 0);
            for (int b : med_batidas) c[std::clamp(b, 0, 15)]++;
            for (int i = 0; i < 16; i++)
                if (c[i]) bat += (bat.empty() ? "" : " ") + std::to_string(i) + "x" + std::to_string(c[i]);
        }
        const double dur = std::max(0.001, agora() - t_med);
        registrar("Ritmo " + std::string(ritmo ? "ligado" : "desligado") + ": " +
                  std::to_string(int(std::lround(med_novos / dur))) + " quadros/s; chegada atrás do horário: p50 " +
                  ms(percentil(med_atraso, 0.5)) + " p95 " + ms(percentil(med_atraso, 0.95)) + " máx " +
                  ms(med_atraso.empty() ? 0 : *std::max_element(med_atraso.begin(), med_atraso.end())) +
                  " ms; folga " + ms(folga) + " ms; Present a cada " + resumo(med_present) + "; na tela a cada " +
                  resumo(med_tela) + (bat.empty() ? "" : " em batidas [" + bat + "]") + "; pulados " +
                  std::to_string(med_perdidos));
        med_atraso.clear();
        med_present.clear();
        med_tela.clear();
        med_batidas.clear();
        med_perdidos = med_novos = 0;
        t_med = agora();
    };

    while (rodando) {
        const double idade = agora() - t_aviso;
        const bool animando = !aviso.empty() && idade < 1.3;
        HANDLE hs[3] = {ev_quadro, ev_cmd, relogio};
        const DWORD espera = animando ? (aj.vsync ? 0 : 8) : 50;
        MsgWaitForMultipleObjectsEx(3, hs, espera, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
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
            else if (k == "ritmo") ritmo = n != 0;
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
        double t_quadro = 0;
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
                t_quadro = cab->versao >= 2 ? s->t : 0.0;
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
        if (novo) {
            const double ag = agora();
            const double atras = ag - t_quadro;
            // horário com sentido (mesmo relógio, quadro recente): entra no ritmo
            const bool com_hora = t_quadro > 0 && atras > -0.02 && atras < 0.25;
            if (com_hora) {
                med_atraso.push_back(atras);
                atrasos.push_back(atras);
                if (atrasos.size() > 180) atrasos.pop_front();
                if (++desde_folga >= 15 && atrasos.size() >= 30) {
                    desde_folga = 0;
                    // quase a maior tremida recente + 1 ms; sobe na hora, desce devagar
                    const double alvo = std::clamp(percentil(std::vector<double>(atrasos.begin(), atrasos.end()), 0.97) +
                                                       0.001, 0.0, 0.014);
                    folga = alvo > folga ? alvo : folga + (alvo - folga) * 0.15;
                }
            }
            if (tem_pend) {                      // o anterior ainda esperava: chegou outro antes da hora dele
                med_perdidos++;
                tem_pend = false;
            }
            const double alvo = t_quadro + folga;
            if (ritmo && com_hora && alvo - ag > 0.0003) {
                pend = q;
                tem_pend = true;
                alvo_pend = alvo;
                armar(alvo);
            } else {
                if (!mostrar(&q)) {
                    enviar("erro desenho");
                    break;
                }
                sujo = false;
            }
        }
        if (tem_pend && agora() >= alvo_pend - 0.0002) {
            tem_pend = false;
            if (!mostrar(&pend)) {
                enviar("erro desenho");
                break;
            }
            sujo = false;
        } else if (!tem_pend && (sujo || animando)) {
            if (!mostrar(nullptr)) {
                enviar("erro desenho");
                break;
            }
            sujo = false;
        }
        medir_tela();
        const double ag = agora();
        if (ag - t_fps >= 1.0) {
            enviar("estado fps=" + std::to_string(mostradas / (ag - t_fps)) + " amp=" + motor.ampliacao_usada() +
                   " hdr=" + std::to_string(motor.hdr_usado() ? 1 : 0));
            mostradas = 0;
            t_fps = ag;
        }
        if (ag - t_med >= 5.0) {
            if (med_novos) relatorio();
            else t_med = ag;
        }
    }
    if (relogio) CloseHandle(relogio);
    if (mm) AvRevertMmThreadCharacteristics(mm);
    motor.encerrar();
    DestroyWindow(janela);
    enviar("fechou");
    timeEndPeriod(1);
    return 0;
}
