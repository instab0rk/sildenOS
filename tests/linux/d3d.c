/* A Windows program that draws with Direct3D 11 for steam.py: 200 times a colour, reads the last one back, and says which graphics it got. x86_64-w64-mingw32-gcc -O1 -o d3d.exe d3d.c -ld3d11 -ldxgi -ldxguid -luser32 */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <stdio.h>
#include <stdlib.h>
int main(void) {
    DXGI_SWAP_CHAIN_DESC s = { { 640, 480, { 60, 1 }, DXGI_FORMAT_R8G8B8A8_UNORM }, { 1, 0 }, DXGI_USAGE_RENDER_TARGET_OUTPUT, 1, 0, TRUE }; D3D_FEATURE_LEVEL l; IDXGISwapChain *sc; ID3D11Device *d; ID3D11DeviceContext *c; ID3D11Texture2D *b, *r; ID3D11RenderTargetView *v; D3D11_TEXTURE2D_DESC t; D3D11_MAPPED_SUBRESOURCE m; IDXGIDevice *gd; IDXGIAdapter *a; DXGI_ADAPTER_DESC ad; HRESULT h; int i; DWORD t0; MSG g;
    s.OutputWindow = CreateWindowA("STATIC", "Direct3D 11", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 660, 520, 0, 0, 0, 0);
    if (FAILED(h = D3D11CreateDeviceAndSwapChain(0, D3D_DRIVER_TYPE_HARDWARE, 0, 0, 0, 0, D3D11_SDK_VERSION, &s, &sc, &d, &l, &c))) { printf("no Direct3D 11: %lx\n", h); return 1; }
    ID3D11Device_QueryInterface(d, &IID_IDXGIDevice, (void **)&gd); IDXGIDevice_GetAdapter(gd, &a); IDXGIAdapter_GetDesc(a, &ad); printf("%d bits, feature level %x, %ls\n", (int)sizeof(void *) * 8, l, ad.Description);
    IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&b); ID3D11Device_CreateRenderTargetView(d, (void *)b, 0, &v); t0 = GetTickCount();
    for (i = 0; i < 200; i++) { float f[4] = { i / 200.f, .5f, .25f, 1 }; while (PeekMessage(&g, 0, 0, 0, PM_REMOVE)) DispatchMessage(&g); ID3D11DeviceContext_ClearRenderTargetView(c, v, f); if (i < 199) IDXGISwapChain_Present(sc, 0, 0); }
    ID3D11Texture2D_GetDesc(b, &t); t.Usage = D3D11_USAGE_STAGING; t.BindFlags = 0; t.CPUAccessFlags = D3D11_CPU_ACCESS_READ; t.MiscFlags = 0; ID3D11Device_CreateTexture2D(d, &t, 0, &r); ID3D11DeviceContext_CopyResource(c, (void *)r, (void *)b);
    if (FAILED(ID3D11DeviceContext_Map(c, (void *)r, 0, D3D11_MAP_READ, 0, &m))) { printf("nothing to read\n"); return 1; } t0 = GetTickCount() - t0; { unsigned px = *(unsigned *)m.pData; int right = (px >> 24) == 255 && abs((int)(px & 255) - 254) < 3 && abs((int)(px >> 8 & 255) - 128) < 3 && abs((int)(px >> 16 & 255) - 64) < 3; FILE *f = fopen("Z:\\tmp\\d3d.txt", "a"); if (f) fprintf(f, "%d bits, %ls: 200 pictures in %lu ms, the last one is %08x, %s\n", (int)sizeof(void *) * 8, ad.Description, t0, px, right ? "right" : "WRONG"), fclose(f); if (!right) return 3; } fflush(stdout); return 0;
}
