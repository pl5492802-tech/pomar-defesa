#include <stdlib.h>
#include <string.h>

#include "video.h"
#include "default_shaders.h"      // gerado na compilacao a partir de jogo.vert e jogo.frag
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/shader.h"
#include "xsdk/text.h"
#include "xsdk/texture.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_THREAD_LOCALS
#include "stb_image.h"

struct Tex { XsdkTexture t; };
struct VG { float x, y, r, g, b, a, u, v; };

enum { BLOCOS = 16, POR_BLOCO = 6144 };      // multiplo de 3

static uint32_t largura, altura, endereco;
static XsdkShader vs, ps;
static XsdkBlendState mistura;
static XsdkDepthStencilState profundidade;
static XsdkRasterState raster;
static XsdkSamplerState amostra;
static Tex branca;
static volatile uint32_t* anel;
static uint32_t bloco, usados, cercas[BLOCOS];
static VG lote[POR_BLOCO];
static int nv;
static const Tex* atual;

static bool CriarTextura(Tex* tx, int w, int h, const uint32_t* argb) {
  if (!NT_SUCCESS(xsdk_texture_create(&tx->t, XSDK_FORMAT_A8R8G8B8, w, h, 1, true))) return false;
  xsdk_texture_upload(&tx->t, 0, argb, w * 4);
  xsdk_gpu_invalidate(tx->t.address, tx->t.size_bytes);
  return true;
}

Tex* TexCarregar(const char* caminho) {
  int w, h, n;
  unsigned char* p = stbi_load(caminho, &w, &h, &n, 4);
  if (!p) { xsdk_log_write("pomar: sem %s", caminho); return 0; }
  uint32_t* px = (uint32_t*)p;
  for (int i = 0; i < w * h; i++) {            // RGBA do PNG vira ARGB
    const unsigned char* c = p + i * 4;
    uint32_t v = (uint32_t)c[3] << 24 | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2];
    px[i] = v;
  }
  Tex* t = (Tex*)calloc(1, sizeof(Tex));
  if (t && !CriarTextura(t, w, h, px)) { free(t); t = 0; }
  stbi_image_free(p);
  return t;
}

bool VideoAbrir() {
  if (!NT_SUCCESS(xsdk_gpu_open())) return false;
  if (!NT_SUCCESS(xsdk_present_open(XSDK_DISPLAY_720P, 2, 1, &largura, &altura))) return false;
  if (!NT_SUCCESS(xsdk_text_open())) return false;
  static const XsdkVertexElement formato[] = {
    { .usage = XSDK_USAGE_POSITION, .format = XSDK_VERTEX_FLOAT2, .offset_bytes = 0 },
    { .usage = XSDK_USAGE_COLOR,    .format = XSDK_VERTEX_FLOAT4, .offset_bytes = 8 },
    { .usage = XSDK_USAGE_TEXCOORD, .format = XSDK_VERTEX_FLOAT2, .offset_bytes = 24 },
  };
  const uint32_t passo[] = { sizeof(VG) };
  if (!NT_SUCCESS(xsdk_shader_load(&vs, jogo_vert.container, jogo_vert.container_bytes)) ||
      !NT_SUCCESS(xsdk_shader_load(&ps, jogo_frag.container, jogo_frag.container_bytes)) ||
      !NT_SUCCESS(xsdk_shader_set_vertex_layout(&vs, formato, 3, passo))) return false;
  XsdkSampler s = {};
  s.mag_filter = XSDK_FILTER_LINEAR; s.min_filter = XSDK_FILTER_LINEAR; s.mip_filter = XSDK_FILTER_POINT;
  s.address_u = XSDK_ADDRESS_CLAMP; s.address_v = XSDK_ADDRESS_CLAMP; s.address_w = XSDK_ADDRESS_CLAMP;
  xsdk_texture_sampler_state(&amostra, &s);
  XsdkBlend b = {};
  b.color_source = XSDK_BLEND_SRC_ALPHA; b.color_dest = XSDK_BLEND_ONE_MINUS_SRC_ALPHA; b.color_op = XSDK_BLEND_OP_ADD;
  b.alpha_source = XSDK_BLEND_ONE; b.alpha_dest = XSDK_BLEND_ONE_MINUS_SRC_ALPHA; b.alpha_op = XSDK_BLEND_OP_ADD;
  b.write_mask = XSDK_WRITE_ALL;
  xsdk_gpu_blend_state(&mistura, &b);
  XsdkDepthStencil d = {}; d.depth_test = false;
  xsdk_gpu_depth_stencil_state(&profundidade, &d);
  XsdkRaster r = {}; r.cull = XSDK_CULL_NONE;
  xsdk_gpu_raster_state(&raster, &r);
  const uint32_t um[1] = { 0xFFFFFFFFu };
  if (!CriarTextura(&branca, 1, 1, um)) return false;
  anel = xsdk_gpu_alloc(BLOCOS * POR_BLOCO * sizeof(VG));
  return anel != 0;
}

void Flush() {
  if (!nv) return;
  if (usados + nv > POR_BLOCO) {
    // bloco cheio: passa ao proximo, so depois que a GPU tiver passado por ele
    cercas[bloco] = xsdk_gpu_fence();
    bloco = (bloco + 1) % BLOCOS;
    usados = 0;
    if (cercas[bloco] && !NT_SUCCESS(xsdk_gpu_wait(cercas[bloco], 1000))) xsdk_log_write("pomar: a GPU demorou");
  }
  volatile uint32_t* dst = anel + (bloco * POR_BLOCO + usados) * (sizeof(VG) / 4);
  const uint32_t bytes = nv * sizeof(VG);
  memcpy((void*)dst, lote, bytes);
  const uint32_t end = xsdk_gpu_address(dst);
  xsdk_gpu_invalidate(end, bytes);
  xsdk_gpu_set_shaders(&vs, &ps);
  xsdk_built_shader_set_literals(&jogo_vert);
  xsdk_built_shader_set_literals(&jogo_frag);
  xsdk_gpu_set_texture(JOGO_FRAG_SAMPLER_0_0, &(atual ? atual : &branca)->t, &amostra);
  xsdk_gpu_set_blend(&mistura);
  xsdk_gpu_set_depth_stencil(&profundidade);
  xsdk_gpu_set_raster(&raster);
  xsdk_gpu_set_vertices(0, end, bytes);
  xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, nv);
  usados += nv;
  nv = 0;
}

void Vert(const Tex* t, float x, float y, float u, float v, uint32_t c) {
  if (t != atual) { Flush(); atual = t; }
  else if (nv == POR_BLOCO) Flush();           // sempre em fronteira de triangulo
  VG g = { x / 640.f - 1.f, 1.f - y / 360.f,
           ((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f, (c >> 24) / 255.f, u, v };
  lote[nv++] = g;
}

void TextoBitmap(int x, int y, int escala, uint32_t argb, const char* t) {
  char u[256]; int n = 0;                      // Latin-1 para UTF-8
  for (const unsigned char* p = (const unsigned char*)t; *p && n < 253; p++) {
    if (*p < 128) u[n++] = *p;
    else { u[n++] = (char)(0xC0 | (*p >> 6)); u[n++] = (char)(0x80 | (*p & 63)); }
  }
  u[n] = 0;
  Flush();
  xsdk_text_draw(x, y, escala, argb, u);
}

bool VideoComecar() {
  if (!NT_SUCCESS(xsdk_present_begin(&endereco, 5000))) return false;
  xsdk_gpu_set_target(largura, altura);
  return true;
}

void VideoTerminar() {
  Flush();
  xsdk_gpu_resolve(endereco, largura, altura, 0xFF000000);
  xsdk_present_end();
}
