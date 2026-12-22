#pragma once
#include "data.h"
#include <d3d11_4.h>
#include <d2d1_3.h>
#include <dwrite_3.h>
#include <dxgi1_6.h>
#include <dcomp.h>
#include <wincodec.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
struct Col { float r, g, b, a = 1; };
enum Al { LEFT, CENTER, RIGHT };
class Gfx {
  ComPtr<ID3D11Device> dev; ComPtr<ID3D11DeviceContext> dc; ComPtr<IDXGISwapChain1> sc; ComPtr<IDCompositionDevice> dcomp; ComPtr<IDCompositionTarget> target; ComPtr<IDCompositionVisual> visual; ComPtr<IDCompositionEffectGroup> fx; float alpha = 1;
  ComPtr<ID3D11VertexShader> vs; ComPtr<ID3D11PixelShader> glass, blur; ComPtr<ID3D11Buffer> cb; ComPtr<ID3D11SamplerState> smp; ComPtr<ID3D11RenderTargetView> rtv, bRtv[2]; ComPtr<ID3D11BlendState> blend;
  ComPtr<ID3D11Texture2D> bg, bTex[2]; ComPtr<ID3D11ShaderResourceView> bgS, bS[2]; ComPtr<IDXGIOutputDuplication> dup; ComPtr<IDXGIOutput> out;
  ComPtr<IWICImagingFactory> wic; ComPtr<ID2D1Factory1> d2f; ComPtr<ID2D1Bitmap1> back, logos[4], art; std::map<int, ComPtr<IDWriteTextFormat>> fmts; ComPtr<ID2D1StrokeStyle> roundCap;
  ComPtr<ID3D11Texture2D> peek; unsigned long long lastHash = 0; unsigned long long hash(const D2D1_RECT_F&); i64 dupRetry = 0; bool blurDirty = true; RECT mon = {};
  struct TextC { ComPtr<IDWriteTextLayout> l; float width; unsigned used; }; std::unordered_map<std::wstring, TextC> texts; unsigned frame = 0; std::map<int, ComPtr<ID2D1LinearGradientBrush>> edges; TextC& cached(const std::wstring&, float w, float size, int weight, int al, int fam);
  void pass(ID3D11PixelShader*, ID3D11RenderTargetView*, ID3D11ShaderResourceView*, ID3D11ShaderResourceView*, float w, float h);
public:
  ComPtr<ID2D1DeviceContext> d2; ComPtr<IDWriteFactory> dw; ComPtr<ID2D1SolidColorBrush> br;
  int W_ = 0, H_ = 0; float scale = 1; bool hasBg = false; int captured = 0;
  bool init(HWND, int w, int h, float scale, RECT monitor);
  bool capture(POINT origin, const D2D1_RECT_F& island, bool force, bool busy = false); // true if something changed under the island
  void dropCapture() { dup.Reset(); hasBg = false; }
  bool loadBg(const wchar_t* png); bool save(const wchar_t* png);
  void begin(const D2D1_RECT_F& r, float radius, float tint, float blurMix); bool end(bool vsync); void opacity(float a) { if (fx && a != alpha) { alpha = a; fx->SetOpacity(a); dcomp->Commit(); } }
  IDWriteTextFormat* font(float size, int weight, int family = 0);
  ComPtr<IDWriteTextLayout> layout(const std::wstring&, float w, float size, int weight, int family = 0, bool wrap = false);
  float text(const std::wstring&, float x, float y, float w, float size, int weight, Col, Al = LEFT, int family = 0);
  float measure(const std::wstring&, float size, int weight, int family = 0);
  void fill(D2D1_RECT_F, float r, Col); void chip(D2D1_RECT_F, float r, float strength, Col tint = { 1, 1, 1 }); void logo(int, float x, float y, float s, float a = 1); void ring(float cx, float cy, float r, float pct, Col);
  bool setArt(const std::vector<unsigned char>&); void artTile(D2D1_RECT_F, float r); Col accent = { .75f, .60f, 1 };
  ComPtr<ID2D1Bitmap1> fromIcon(HICON); void bmp(ID2D1Bitmap1* b, float x, float y, float s) { D2D1_RECT_F r = { x, y, x + s, y + s }; d2->DrawBitmap(b, &r, 1, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC); }
  void line(const std::vector<D2D1_POINT_2F>&, float base, Col);
};
