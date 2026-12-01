# MIX AURA — Plugin VST3 (Windows 64 bits) — JUCE + C++

Conversão nativa do MIX AURA (versão web) para plugin **VST3 x64**, pronto para o **FL Studio**.
Motor de áudio 100% em C++ (sem navegador, sem JavaScript) e interface nativa JUCE com o dragão animado.

## Como gerar o .vst3 (mais fácil: GitHub)

1. Envie o projeto completo para um repositório GitHub, incluindo a pasta oculta `.github`.
2. O workflow **Build MIX AURA VST3 (Windows x64)** roda a cada push ou pull request (ou pode ser iniciado em *Actions → Run workflow*). Ele usa Windows Server 2022 com Visual Studio 2022 x64.
3. Ao terminar (~10–15 min na primeira vez), baixe o artefato **MIX-AURA-VST3-Windows-x64-ZIP**.
4. Extraia o ZIP e copie a pasta `MIX AURA.vst3` para `C:\Program Files\Common Files\VST3\`.
5. No FL Studio: *Options → Manage plugins → Find installed plugins*. O MIX AURA aparece em **Effects**.

## Compilar no seu PC (Windows)

Requisitos: **Visual Studio 2022** (workload "Desenvolvimento para desktop com C++"), **CMake 3.22+** e **Git**.

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target MixAura_VST3
```

Resultado: `build\MixAura_artefacts\Release\VST3\MIX AURA.vst3`.
O JUCE 8.0.4 é baixado automaticamente pelo CMake (ou coloque uma cópia do JUCE na pasta `JUCE/` para compilar offline).
Também é gerada uma versão **Standalone** (`--target MixAura_Standalone`) para testar com o microfone sem DAW.

## Identificação do plugin

| Item | Valor |
|---|---|
| Nome | MIX AURA |
| Fabricante | MIX AURA (código `Mxau`) |
| Código do plugin | `MxAd` |
| Bundle ID | `com.mixaura.dragon` |
| Formato | VST3 (Fx / Dynamics / EQ / Reverb), Windows x64, runtime estático |

## Estrutura

```
CMakeLists.txt                  projeto JUCE/CMake
.github/workflows/build-vst3.yml  compilação automática no GitHub (Windows Server 2022, VS2022 x64)
Resources/                      dragão (imagem), fontes Cinzel / Manrope / JetBrains Mono
Source/PluginProcessor.*        AudioProcessor: parâmetros, presets, estado, MÁGICA, BPM
Source/PluginEditor.*           AudioProcessorEditor: layout completo da interface
Source/dsp/                     motor de áudio em tempo real (MixAuraEngine)
Source/params/                  parâmetros, 30 presets, MÁGICA, Assistente
Source/gui/                     dragão animado + fogo, knobs, EQ, painéis
```

## Cadeia de áudio (igual à versão web)

Gate → HPF (CLEAN) → EQ paramétrico 6 bandas → Tom (Weight, Clarity/Mud, Presence, Bright, Air) →
Supressor de ressonâncias dinâmico (CLEAN, FFT) → De-esser dinâmico → Compressor (DYNAMICS) →
Saturação CLEAN + SATURATION (oversampling 4x) → Width M/S + Delay (sync/livre) + Reverb (convolução) + Modulation (chorus) →
Master (bus comp) → Gain → Output → Limiter → Clipper oversampled 4x (teto em dBTP).

- Filtros com as mesmas fórmulas do Web Audio → curvas idênticas às da versão web.
- Todos os parâmetros têm suavização (sem estalos) e podem ser automatizados no FL Studio.
- Latência: apenas a dos filtros de oversampling IIR (poucas amostras), informada ao host — o FL compensa automaticamente.
- Bypass suave e ligado ao bypass do host.
- Presets: 30 presets de fábrica (lista de presets do FL Studio e menu PRESET) + salvar/carregar presets do usuário (`Documentos\MIX AURA\Presets\*.mixaura`). O estado completo (incluindo aparência do dragão) é salvo no projeto do FL.

## Diferenças em relação à versão web (por limitação técnica de plugin)

- **Botões Microfone / Arquivo / ZIP**: num plugin quem fornece o áudio é o FL Studio (a faixa/mixer), então esses botões não existem no VST3. Para usar o microfone sem DAW, use a versão Standalone.
- **BPM AUTO**: no plugin, segue o andamento do projeto do FL Studio (mais preciso). Se o host não informar, usa a detecção por ataques da versão web.
- **Ícones/emoji** (🐉, 🔥, ❄) foram trocados por texto/ícones desenhados, porque fontes de plugin não têm emoji.
- **Cores dos temas** são aplicadas por matriz de cor (mesma matemática do `hue-rotate`/`saturate` do CSS). Com várias instâncias abertas com temas diferentes, os detalhes da interface (não o dragão) seguem o último tema escolhido.
- **Compressor/limiter**: o compressor do navegador tem 6 ms de lookahead (latência); aqui não — para não adicionar latência. O ganho de compensação automático foi mantido.
