# kpmc

Utility mod scaffold para Minecraft no Windows, escrito em C++.

O output do build e uma DLL (`build/kpmc.dll`) pensada para ser carregada dentro de um processo Minecraft por uma ferramenta externa. Este projeto nao contem codigo Java.

## Requisitos

- Windows
- MinGW-w64 ou toolchain C++ compativel com `g++`
- JDK instalado para headers JNI (`jni.h`)

## Build

Defina `JAVA_HOME` apontando para o JDK e rode:

```powershell
mingw32-make JAVA_HOME="C:/Program Files/Java/jdk-21"
```

Ou, se `make` estiver disponivel:

```powershell
make JAVA_HOME="C:/Program Files/Java/jdk-21"
```

O artefato final fica em:

```text
build/kpmc.dll
```

## Organizacao

- `src/kpmc.cpp`: lifecycle da DLL, thread principal e unload automatico.
- `src/win.cpp`: deteccao da janela Minecraft/LWJGL no processo atual.
- `src/jvm.cpp`: descoberta da JVM, attach JNI, JVMTI e probe basico.
- `src/automapper.cpp`: heuristicas de runtime automapper e geracao de `kpmc-map.txt`.
- `src/gui.cpp`: contexto Dear ImGui e construcao da UI.
- `src/render_hook.cpp`: hook de `wglSwapBuffers`, backend Win32/OpenGL3 do ImGui e WndProc.
- `src/module.cpp`: base de modulo com enabled/disabled, `on_enable` e `on_disable`.
- `src/modules.cpp`: registry de modulos e renderizacao por categorias.
- `src/timer_module.cpp`: modulo Timer, slider de velocidade e lifecycle.
- `src/console_module.cpp`: modulo Debug/Console com `AllocConsole`, replay e mirror de logs.
- `src/log.cpp`: log e resolucao de arquivos em `%TEMP%`.
- `external/imgui`: Dear ImGui vendorizado.

## O que o scaffold faz

- Inicializa uma thread propria a partir do `DllMain`.
- Enumera janelas top-level do processo atual com WinAPI.
- Detecta janelas Minecraft/LWJGL por classe da window, com foco em classes como `GLFW30` e `LWJGL`.
- Localiza `jvm.dll` ja carregada no processo atual.
- Resolve `JNI_GetCreatedJavaVMs` dinamicamente com `GetProcAddress`.
- Anexa a thread nativa na JVM atual com `AttachCurrentThread`.
- Usa JVMTI para enumerar classes carregadas.
- Gera um relatorio inicial de runtime automapper com candidatos ranqueados.
- Inicializa um contexto Dear ImGui para a GUI interna.
- Hooka `opengl32!wglSwapBuffers` para renderizar a GUI no fim do frame.
- Mantem a DLL residente depois do automapper.
- Usa `\` para alternar a visibilidade da GUI.
- A GUI tem um botao `Unload` para solicitar o descarregamento da DLL.
- Registra modulos por categoria, todos com enabled/disabled.
- Inclui o modulo `Timer` em `Utility`, com speed de `0.50x` ate `2.00x` e default `1.00x`.
- Inclui o modulo `Console` em `Debug`, que abre um console Win32 e mostra todos os logs desde o inicio da aplicacao.
- Escreve logs em `%TEMP%\kpmc.log`.
- Escreve o relatorio de automapping em `%TEMP%\kpmc-map.txt`.

## Observacoes

Este scaffold assume que a DLL ja esta dentro do processo do Minecraft. Ele nao implementa injecao, driver, bypass, hook global ou manipulacao de processos externos.

Se `build/kpmc.dll` estiver injetada e carregada no Minecraft, o Windows pode bloquear a sobrescrita do arquivo. Feche/descarregue a DLL antes de rebuildar para o mesmo nome, ou gere um nome alternativo para teste.

O modulo `Timer` ja possui UI, estado e cleanup para `1.00x`. O automapper procura o timer a partir de nomes modernos/legiveis quando disponiveis: `net.minecraft.client.Timer`, `net.minecraft.client.render.RenderTickCounter`, `DeltaTracker$Timer` e intermediary `class_317`. No owner client, campos como `timer`, `renderTickCounter`, `field_1728` e `field_52750` sao priorizados. O relatorio `kpmc-map.txt` inclui a secao `[Timer candidate]` com owner, field, descriptor e campos float candidatos. A aplicacao real ainda depende de cache JNI para obter o objeto e escrever os fields resolvidos.
