// Camada de video: substitui o Direct3D9 do XDK pelo xsdk.
#pragma once
#include <stdint.h>

struct Tex;                       // textura na memoria da GPU

bool VideoAbrir();
bool VideoComecar();              // inicio do quadro
void VideoTerminar();             // fim do quadro (mostra na tela)
Tex* TexCarregar(const char* caminho);   // PNG; devolve 0 se nao existir
void Vert(const Tex* t, float x, float y, float u, float v, uint32_t argb);  // t=0: cor lisa
void Flush();
void TextoBitmap(int x, int y, int escala, uint32_t argb, const char* latin1);  // fonte reserva
