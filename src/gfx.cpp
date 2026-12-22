#include "gfx.h"
#include "../build/vs.h"
#include "../build/blur.h"
#include "../build/ps.h"
#include <math.h>
#include <algorithm>
struct CB { float rect[4], win[2], radius, scale, tint, hasBg, blurMix, shadow, texel[2], pad[2]; };
static const int M = 0;
#define OK(x) if (FAILED(x)) return false
bool Gfx::init(HWND h, int w, int hh, float s, RECT m) {
  W_ = w; H_ = hh; scale = s; mon = m; ComPtr<IDXGIFactory2> f; OK(CreateDXGIFactory2(0, IID_PPV_ARGS(&f)));
  ComPtr<IDXGIAdapter1> ad, use; // pick the adapter that drives the screen, capture only works on that one
  for (UINT i = 0; !use && f->EnumAdapters1(i, &ad) != DXGI_ERROR_NOT_FOUND; i++) { ComPtr<IDXGIOutput> o; for (UINT k = 0; ad->EnumOutputs(k, &o) != DXGI_ERROR_NOT_FOUND; k++) { DXGI_OUTPUT_DESC d; o->GetDesc(&d); if (EqualRect(&d.DesktopCoordinates, &mon)) { use = ad; out = o; break; } o.Reset(); } ad.Reset(); }
  UINT fl = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_SINGLETHREADED | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS;
  OK(D3D11CreateDevice(use.Get(), use ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, 0, fl, 0, 0, D3D11_SDK_VERSION, &dev, 0, &dc));
  ComPtr<IDXGIDevice1> xd; dev.As(&xd); xd->SetMaximumFrameLatency(1); if (!use) { ComPtr<IDXGIAdapter> a; xd->GetAdapter(&a); ComPtr<IDXGIFactory2> f2; a->GetParent(IID_PPV_ARGS(&f2)); f = f2; }
  DXGI_SWAP_CHAIN_DESC1 d = {}; d.Width = w; d.Height = hh; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
  ComPtr<IDXGIDevice> xg; dev.As(&xg); OK(f->CreateSwapChainForComposition(dev.Get(), &d, 0, &sc));
  OK(DCompositionCreateDevice(xg.Get(), IID_PPV_ARGS(&dcomp))); OK(dcomp->CreateTargetForHwnd(h, TRUE, &target)); OK(dcomp->CreateVisual(&visual)); visual->SetContent(sc.Get()); OK(dcomp->CreateEffectGroup(&fx)); fx->SetOpacity(1.f); visual->SetEffect(fx.Get()); target->SetRoot(visual.Get()); dcomp->Commit();
  ComPtr<ID3D11Texture2D> bb; OK(sc->GetBuffer(0, IID_PPV_ARGS(&bb))); OK(dev->CreateRenderTargetView(bb.Get(), 0, &rtv));
  D2D1_FACTORY_OPTIONS fo = {}; OK(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &fo, (void**)d2f.GetAddressOf()));
  ComPtr<ID2D1Device> dd; OK(d2f->CreateDevice(xg.Get(), &dd)); dd->SetMaximumTextureMemory(8 << 20); OK(dd->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2));
  ComPtr<IDXGISurface> sf; bb.As(&sf); auto bp = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96 * s, 96 * s);
  OK(d2->CreateBitmapFromDxgiSurface(sf.Get(), &bp, &back)); d2->SetTarget(back.Get()); d2->SetDpi(96 * s, 96 * s); d2->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); d2->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1), &br);
  d2f->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND), 0, 0, &roundCap);
  OK(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.GetAddressOf()));
  dev->CreateVertexShader(g_vs, sizeof g_vs, 0, &vs); dev->CreatePixelShader(g_blur, sizeof g_blur, 0, &blur); dev->CreatePixelShader(g_ps, sizeof g_ps, 0, &glass);
  D3D11_BUFFER_DESC b = { sizeof(CB), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER }; dev->CreateBuffer(&b, 0, &cb);
  D3D11_SAMPLER_DESC sd = {}; sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_MIRROR; sd.MaxLOD = D3D11_FLOAT32_MAX; dev->CreateSamplerState(&sd, &smp);
  D3D11_TEXTURE2D_DESC t = {}; t.Width = w; t.Height = hh; t.MipLevels = t.ArraySize = 1; t.Format = DXGI_FORMAT_B8G8R8A8_UNORM; t.SampleDesc.Count = 1; t.BindFlags = D3D11_BIND_SHADER_RESOURCE; dev->CreateTexture2D(&t, 0, &bg); dev->CreateShaderResourceView(bg.Get(), 0, &bgS);
  t.Width = w / 4; t.Height = hh / 4; t.BindFlags |= D3D11_BIND_RENDER_TARGET; for (int i = 0; i < 2; i++) { dev->CreateTexture2D(&t, 0, &bTex[i]); dev->CreateShaderResourceView(bTex[i].Get(), 0, &bS[i]); dev->CreateRenderTargetView(bTex[i].Get(), 0, &bRtv[i]); }
  OK(CoCreateInstance(CLSID_WICImagingFactory, 0, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
  for (int i = 0; i < 4; i++) {
    HRSRC r = FindResourceW(0, MAKEINTRESOURCEW(101 + i), RT_RCDATA); if (!r) return false; ComPtr<IWICStream> st; wic->CreateStream(&st); st->InitializeFromMemory((BYTE*)LockResource(LoadResource(0, r)), SizeofResource(0, r));
    ComPtr<IWICBitmapDecoder> de; OK(wic->CreateDecoderFromStream(st.Get(), 0, WICDecodeMetadataCacheOnLoad, &de)); ComPtr<IWICBitmapFrameDecode> fr; de->GetFrame(0, &fr); ComPtr<IWICFormatConverter> cv; wic->CreateFormatConverter(&cv); cv->Initialize(fr.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, 0, 0, WICBitmapPaletteTypeCustom); OK(d2->CreateBitmapFromWicBitmap(cv.Get(), 0, &logos[i]));
  }
  return true;
}
// Our own drawing also raises "changed" events. If the pixels behind are the same, do not redraw.
unsigned long long Gfx::hash(const D2D1_RECT_F& r) {
  if (!peek) { D3D11_TEXTURE2D_DESC d; bg->GetDesc(&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; dev->CreateTexture2D(&d, 0, &peek); }
  D3D11_BOX b = { (UINT)std::max(0.f, r.left), 0, 0, (UINT)std::min((float)W_, r.right), (UINT)std::min((float)H_, r.bottom), 1 }; if (b.right <= b.left || b.bottom <= b.top) return 0;
  dc->CopySubresourceRegion(peek.Get(), 0, 0, 0, 0, bg.Get(), 0, &b); D3D11_MAPPED_SUBRESOURCE m; if (FAILED(dc->Map(peek.Get(), 0, D3D11_MAP_READ, 0, &m))) return ++lastHash;
  unsigned long long h = 1469598103934665603ULL ^ b.left ^ ((unsigned long long)b.bottom << 20); for (UINT y = 0; y < b.bottom; y++) { auto p = (const unsigned long long*)((BYTE*)m.pData + y * m.RowPitch); for (UINT x = 0; x < (b.right - b.left) / 2; x++) h = (h ^ p[x]) * 1099511628211ULL; } dc->Unmap(peek.Get(), 0); return h;
}
bool Gfx::capture(POINT o, const D2D1_RECT_F& isl, bool force, bool busy) {
  if (!out) return false; bool changed = false;
  if (!dup) { i64 n = nowMs(); if (n < dupRetry) return false; dupRetry = n + 2000; ComPtr<IDXGIOutput1> o1; out.As(&o1); if (FAILED(o1->DuplicateOutput(dev.Get(), &dup))) { bool had = hasBg; hasBg = false; return had; } force = true; }
  DXGI_OUTDUPL_FRAME_INFO fi; ComPtr<IDXGIResource> res; HRESULT hr = dup->AcquireNextFrame(force ? 60 : 0, &fi, &res);
  if (hr == DXGI_ERROR_WAIT_TIMEOUT) return false; if (FAILED(hr)) { dup.Reset(); dupRetry = 0; return false; }
  RECT win = { o.x - mon.left, o.y - mon.top, o.x - mon.left + W_, o.y - mon.top + H_ }; bool hit = force || !hasBg, copy = hit;
  if (!copy && fi.LastPresentTime.QuadPart && fi.TotalMetadataBufferSize) {
    static std::vector<char> meta; if (meta.size() < fi.TotalMetadataBufferSize) meta.resize(fi.TotalMetadataBufferSize); UINT n = 0;
    RECT ir = { win.left + (LONG)isl.left, win.top, win.left + (LONG)isl.right, win.top + (LONG)isl.bottom }, x;
    auto test = [&](const RECT& r) { if (IntersectRect(&x, &r, &win)) copy = true; if (IntersectRect(&x, &r, &ir)) hit = true; };
    if (SUCCEEDED(dup->GetFrameMoveRects((UINT)meta.size(), (DXGI_OUTDUPL_MOVE_RECT*)meta.data(), &n))) for (UINT i = 0; i < n / sizeof(DXGI_OUTDUPL_MOVE_RECT); i++) test(((DXGI_OUTDUPL_MOVE_RECT*)meta.data())[i].DestinationRect);
    if (SUCCEEDED(dup->GetFrameDirtyRects((UINT)meta.size(), (RECT*)meta.data(), &n))) for (UINT i = 0; i < n / sizeof(RECT); i++) test(((RECT*)meta.data())[i]);
  }
  if (copy) { ComPtr<ID3D11Texture2D> t; res.As(&t); D3D11_TEXTURE2D_DESC td; t->GetDesc(&td); D3D11_BOX b = { (UINT)std::max(0L, win.left), (UINT)std::max(0L, win.top), 0, (UINT)std::min<LONG>(win.right, td.Width), (UINT)std::min<LONG>(win.bottom, td.Height), 1 };
    if (td.Format == DXGI_FORMAT_B8G8R8A8_UNORM && b.right > b.left && b.bottom > b.top) { dc->CopySubresourceRegion(bg.Get(), 0, b.left - win.left, b.top - win.top, 0, t.Get(), 0, &b); captured++; if (hit && busy) changed = true; /* already drawing during animations, do not wait for the graphics card */ else if (hit) { auto k = hash(isl); changed = force || !hasBg || k != lastHash; lastHash = k; } blurDirty = hasBg = true; } }
  dup->ReleaseFrame(); return changed;
}
void Gfx::pass(ID3D11PixelShader* p, ID3D11RenderTargetView* r, ID3D11ShaderResourceView* a, ID3D11ShaderResourceView* b, float w, float h) {
  ID3D11ShaderResourceView* nul[2] = {}; dc->PSSetShaderResources(0, 2, nul); dc->OMSetRenderTargets(1, &r, 0); D3D11_VIEWPORT v = { 0, 0, w, h, 0, 1 }; dc->RSSetViewports(1, &v); dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); dc->VSSetShader(vs.Get(), 0, 0); dc->PSSetShader(p, 0, 0);
  ID3D11ShaderResourceView* s[2] = { a, b }; dc->PSSetShaderResources(0, 2, s); dc->PSSetSamplers(0, 1, smp.GetAddressOf()); dc->PSSetConstantBuffers(0, 1, cb.GetAddressOf()); dc->Draw(3, 0); dc->PSSetShaderResources(0, 2, nul);
}
void Gfx::begin(const D2D1_RECT_F& r, float radius, float tint, float blurMix) {
  CB c = {}; c.win[0] = (float)W_; c.win[1] = (float)H_;
  if (hasBg && blurDirty) { float w = (float)(W_ / 4), h = (float)(H_ / 4); for (int i = 0; i < 6; i++) { float k = i < 2 ? 1.f : i < 4 ? 1.6f : 2.2f; c.texel[0] = i % 2 ? 0 : k / w; c.texel[1] = i % 2 ? k / h : 0; dc->UpdateSubresource(cb.Get(), 0, 0, &c, 0, 0); pass(blur.Get(), bRtv[i % 2].Get(), i ? bS[1 - i % 2].Get() : bgS.Get(), 0, w, h); } blurDirty = false; }
  c.rect[0] = r.left * scale; c.rect[1] = r.top * scale; c.rect[2] = (r.right - r.left) * scale; c.rect[3] = (r.bottom - r.top) * scale; c.radius = radius * scale; c.scale = scale; c.tint = tint; c.hasBg = hasBg; c.blurMix = blurMix; c.shadow = .34f;
  dc->UpdateSubresource(cb.Get(), 0, 0, &c, 0, 0); pass(glass.Get(), rtv.Get(), bgS.Get(), bS[1].Get(), (float)W_, (float)H_); ID3D11RenderTargetView* n = 0; dc->OMSetRenderTargets(1, &n, 0); d2->BeginDraw();
}
bool Gfx::end(bool vsync) { if (++frame % 128 == 0) for (auto i = texts.begin(); i != texts.end();) if (frame - i->second.used > 128) i = texts.erase(i); else ++i; bool ok = SUCCEEDED(d2->EndDraw()); return SUCCEEDED(sc->Present(vsync ? 1 : 0, 0)) && ok; }
IDWriteTextFormat* Gfx::font(float size, int weight, int fam) {
  auto& f = fmts[(int)(size * 10) * 10000 + weight * 10 + fam]; if (!f) { static const wchar_t* N[] = { L"Segoe UI Variable Text", L"Cascadia Mono", L"Segoe Fluent Icons", L"Segoe UI Variable Display" }; dw->CreateTextFormat(N[fam], 0, (DWRITE_FONT_WEIGHT)weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-US", &f); } return f.Get();
}
ComPtr<IDWriteTextLayout> Gfx::layout(const std::wstring& s, float w, float size, int weight, int fam, bool wrap) {
  ComPtr<IDWriteTextLayout> l; dw->CreateTextLayout(s.data(), (UINT)s.size(), font(size, weight, fam), std::max(0.f, w), 4000, &l);
  if (!wrap) { l->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); ComPtr<IDWriteInlineObject> el; dw->CreateEllipsisTrimmingSign(l.Get(), &el); DWRITE_TRIMMING t = { DWRITE_TRIMMING_GRANULARITY_CHARACTER }; l->SetTrimming(&t, el.Get()); } else l->SetWordWrapping(DWRITE_WORD_WRAPPING_EMERGENCY_BREAK); return l;
}
// Avoid laying out the same text every frame: layouts are kept and dropped when unused for a while.
Gfx::TextC& Gfx::cached(const std::wstring& s, float w, float size, int weight, int al, int fam) {
  static std::wstring k; k.assign(s); k += L'\1'; k += (wchar_t)(size * 10); k += (wchar_t)weight; k += (wchar_t)(al * 8 + fam + 1); k += (wchar_t)((int)(w * 8) & 0x7fff) ; k += (wchar_t)((int)(w * 8) >> 15); auto& c = texts[k];
  if (!c.l) { c.l = layout(s, w, size, weight, fam); c.l->SetTextAlignment(al == RIGHT ? DWRITE_TEXT_ALIGNMENT_TRAILING : al == CENTER ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_LEADING); DWRITE_TEXT_METRICS m; c.l->GetMetrics(&m); c.width = m.widthIncludingTrailingWhitespace; } c.used = frame; return c;
}
float Gfx::text(const std::wstring& s, float x, float y, float w, float size, int weight, Col c, Al a, int fam) { if (s.empty()) return 0; auto& t = cached(s, std::max(0.f, w), size, weight, a, fam); br->SetColor({ c.r, c.g, c.b, c.a }); d2->DrawTextLayout({ x, y }, t.l.Get(), br.Get()); return t.width; }
float Gfx::measure(const std::wstring& s, float size, int weight, int fam) { return s.empty() ? 0 : ceilf(cached(s, 4000, size, weight, LEFT, fam).width); }
void Gfx::fill(D2D1_RECT_F r, float rad, Col c) { br->SetColor({ c.r, c.g, c.b, c.a }); d2->FillRoundedRectangle({ r, rad, rad }, br.Get()); }
void Gfx::chip(D2D1_RECT_F r, float rad, float k, Col t) { // glass on glass: light fill and an edge that catches the light
  fill(r, rad, { t.r, t.g, t.b, .115f * k }); auto& b = edges[(int)(k * 200)]; float w = std::min(r.right - r.left, 260.f); if (!b) { D2D1_GRADIENT_STOP s[3] = { { 0, { 1, 1, 1, std::min(1.f, .42f * k) } }, { .5f, { 1, 1, 1, .05f * k } }, { 1, { 1, 1, 1, .24f * k } } }; ComPtr<ID2D1GradientStopCollection> g; d2->CreateGradientStopCollection(s, 3, &g); d2->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({ 0, 0 }, { 1, 1 }), g.Get(), &b); }
  b->SetStartPoint({ r.left, r.top }); b->SetEndPoint({ r.left + w * .5f, r.bottom }); D2D1_RECT_F q = { r.left + .5f, r.top + .5f, r.right - .5f, r.bottom - .5f }; d2->DrawRoundedRectangle({ q, rad - .5f, rad - .5f }, b.Get(), 1);
}
void Gfx::logo(int i, float x, float y, float s, float a) { D2D1_RECT_F r = { x, y, x + s, y + s }; d2->DrawBitmap(logos[i].Get(), &r, a, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC); }
void Gfx::ring(float cx, float cy, float r, float p, Col c) {
  br->SetColor({ 1, 1, 1, .16f }); d2->DrawEllipse({ { cx, cy }, r, r }, br.Get(), 2); if (p <= 0) return; br->SetColor({ c.r, c.g, c.b, 1 }); if (p >= 99.5f) { d2->DrawEllipse({ { cx, cy }, r, r }, br.Get(), 2); return; }
  float a = p / 100 * 6.2831853f; ComPtr<ID2D1PathGeometry1> g; d2f->CreatePathGeometry(&g); ComPtr<ID2D1GeometrySink> s; g->Open(&s); s->BeginFigure({ cx, cy - r }, D2D1_FIGURE_BEGIN_HOLLOW); s->AddArc({ { cx + r * sinf(a), cy - r * cosf(a) }, { r, r }, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, p > 50 ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL }); s->EndFigure(D2D1_FIGURE_END_OPEN); s->Close(); d2->DrawGeometry(g.Get(), br.Get(), 2, roundCap.Get());
}
void Gfx::line(const std::vector<D2D1_POINT_2F>& p, float base, Col c) {
  if (p.size() < 2) return; for (int k = 0; k < 2; k++) { ComPtr<ID2D1PathGeometry1> g; d2f->CreatePathGeometry(&g); ComPtr<ID2D1GeometrySink> s; g->Open(&s); if (k) s->BeginFigure(p[0], D2D1_FIGURE_BEGIN_HOLLOW); else { s->BeginFigure({ p[0].x, base }, D2D1_FIGURE_BEGIN_FILLED); s->AddLine(p[0]); } s->AddLines(p.data() + 1, (UINT)p.size() - 1); if (!k) s->AddLine({ p.back().x, base }); s->EndFigure(k ? D2D1_FIGURE_END_OPEN : D2D1_FIGURE_END_CLOSED); s->Close();
    br->SetColor({ c.r, c.g, c.b, k ? 1 : .16f }); if (k) d2->DrawGeometry(g.Get(), br.Get(), 1.8f, roundCap.Get()); else d2->FillGeometry(g.Get(), br.Get()); }
}
// Album cover: crop to a square, shrink, and use its strongest vivid color as the accent.
bool Gfx::setArt(const std::vector<unsigned char>& d) {
  art.Reset(); accent = { .75f, .60f, 1 }; if (d.empty()) return false; ComPtr<IWICStream> st; wic->CreateStream(&st); OK(st->InitializeFromMemory((BYTE*)d.data(), (DWORD)d.size())); ComPtr<IWICBitmapDecoder> de; OK(wic->CreateDecoderFromStream(st.Get(), 0, WICDecodeMetadataCacheOnDemand, &de)); ComPtr<IWICBitmapFrameDecode> fr; OK(de->GetFrame(0, &fr));
  UINT w = 0, h = 0; fr->GetSize(&w, &h); int s = (int)std::min(w, h); if (s < 8) return false; WICRect c = { (int)(w - s) / 2, (int)(h - s) / 2, s, s };
  const int N = 224; ComPtr<IWICBitmapClipper> cl; wic->CreateBitmapClipper(&cl); OK(cl->Initialize(fr.Get(), &c)); ComPtr<IWICBitmapScaler> z; wic->CreateBitmapScaler(&z); OK(z->Initialize(cl.Get(), N, N, WICBitmapInterpolationModeFant)); ComPtr<IWICFormatConverter> cv; wic->CreateFormatConverter(&cv); OK(cv->Initialize(z.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, 0, 0, WICBitmapPaletteTypeCustom));
  std::vector<BYTE> px(N * N * 4); OK(cv->CopyPixels(0, N * 4, (UINT)px.size(), px.data())); double r = 0, g = 0, b = 0, t = 0;
  for (size_t i = 0; i < px.size(); i += 16) { int B = px[i], G = px[i + 1], R = px[i + 2], mx = std::max({ B, G, R }), mn = std::min({ B, G, R }); double k = pow((mx - mn) / 255., 2) * mx + 1e-4; r += R * k; g += G * k; b += B * k; t += k; }
  float m = (float)std::max({ r, g, b, 1e-6 }), k = .3f; auto f = [&](double v) { return k + (1 - k) * (float)v / m; }; accent = { f(r), f(g), f(b) }; auto bp = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)); return SUCCEEDED(d2->CreateBitmap(D2D1::SizeU(N, N), px.data(), N * 4, &bp, &art));
}
ComPtr<ID2D1Bitmap1> Gfx::fromIcon(HICON h) { ComPtr<ID2D1Bitmap1> o; ComPtr<IWICBitmap> b; if (FAILED(wic->CreateBitmapFromHICON(h, &b))) return o; ComPtr<IWICFormatConverter> c; wic->CreateFormatConverter(&c); c->Initialize(b.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, 0, 0, WICBitmapPaletteTypeCustom); d2->CreateBitmapFromWicBitmap(c.Get(), 0, &o); return o; }
void Gfx::artTile(D2D1_RECT_F r, float rad) {
  float w = r.right - r.left; if (!art) { fill(r, rad, { accent.r, accent.g, accent.b, .25f }); text(L"\uE8D6", r.left, r.top + w * .27f, w, w * .44f, 400, accent, CENTER, 2); return; }
  ComPtr<ID2D1BitmapBrush1> b; d2->CreateBitmapBrush(art.Get(), D2D1::BitmapBrushProperties1(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC), &b); if (!b) return; float k = w / art->GetSize().width; b->SetTransform(D2D1::Matrix3x2F::Scale(k, k) * D2D1::Matrix3x2F::Translation(r.left, r.top)); d2->FillRoundedRectangle({ r, rad, rad }, b.Get());
}
bool Gfx::loadBg(const wchar_t* f) { // render test: fixed background
  ComPtr<IWICBitmapDecoder> d; OK(wic->CreateDecoderFromFilename(f, 0, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &d)); ComPtr<IWICBitmapFrameDecode> fr; d->GetFrame(0, &fr); ComPtr<IWICBitmapScaler> z; wic->CreateBitmapScaler(&z); z->Initialize(fr.Get(), W_, H_, WICBitmapInterpolationModeFant); ComPtr<IWICFormatConverter> c; wic->CreateFormatConverter(&c); c->Initialize(z.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, 0, 0, WICBitmapPaletteTypeCustom);
  std::vector<BYTE> px(W_ * H_ * 4); OK(c->CopyPixels(0, W_ * 4, (UINT)px.size(), px.data())); dc->UpdateSubresource(bg.Get(), 0, 0, px.data(), W_ * 4, 0); hasBg = blurDirty = true; return true;
}
bool Gfx::save(const wchar_t* f) { // blends the last frame with the background and saves it
  auto read = [&](ID3D11Texture2D* t) { D3D11_TEXTURE2D_DESC d; t->GetDesc(&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.MiscFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; ComPtr<ID3D11Texture2D> s; dev->CreateTexture2D(&d, 0, &s); dc->CopyResource(s.Get(), t); D3D11_MAPPED_SUBRESOURCE m; std::vector<BYTE> v(W_ * H_ * 4); if (SUCCEEDED(dc->Map(s.Get(), 0, D3D11_MAP_READ, 0, &m))) { for (int y = 0; y < H_; y++) memcpy(&v[y * W_ * 4], (BYTE*)m.pData + y * m.RowPitch, W_ * 4); dc->Unmap(s.Get(), 0); } return v; };
  ComPtr<ID3D11Texture2D> bb; sc->GetBuffer(0, IID_PPV_ARGS(&bb)); auto a = read(bb.Get()), b = read(bg.Get()); for (size_t i = 0; i < a.size(); i += 4) { int k = 255 - a[i + 3]; for (int c = 0; c < 3; c++) a[i + c] = (BYTE)std::min(255, a[i + c] + b[i + c] * k / 255); a[i + 3] = 255; }
  ComPtr<IWICStream> s; wic->CreateStream(&s); OK(s->InitializeFromFilename(f, GENERIC_WRITE)); ComPtr<IWICBitmapEncoder> e; wic->CreateEncoder(GUID_ContainerFormatPng, 0, &e); e->Initialize(s.Get(), WICBitmapEncoderNoCache); ComPtr<IWICBitmapFrameEncode> fr; e->CreateNewFrame(&fr, 0); fr->Initialize(0); fr->SetSize(W_, H_); GUID p = GUID_WICPixelFormat32bppBGRA; fr->SetPixelFormat(&p); fr->WritePixels(H_, W_ * 4, (UINT)a.size(), a.data()); fr->Commit(); return SUCCEEDED(e->Commit());
}
