# Pomar Defesa (Xbox 360 RGH/JTAG)

1. Crie um repositorio no GitHub e envie TODO o conteudo desta pasta, incluindo `.github`.
2. Ponha os PNG do jogo em `assets/`.
3. Aba **Actions** > **Gerar XEX**. A primeira vez demora (monta o compilador); depois usa cache.
4. Baixe o artefato **PomarDefesa** e copie os arquivos para uma pasta no console. Abra `default.xex`.

- `src/main.cpp`: o jogo. `src/video.cpp`: desenho (substitui o Direct3D9 do XDK).
- `original/main_xdk.cpp`: seu codigo original, so como referencia (nao e compilado).
- Build com o xsdk aberto (github.com/xenosworks/xsdk), sem o XDK da Microsoft.
