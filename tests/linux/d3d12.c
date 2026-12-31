/* A Windows program that draws with Direct3D 12 for steam.py: 200 times a colour with sync, 200 without, reads the last one back, and says which graphics it got. x86_64-w64-mingw32-gcc -O1 -o d3d12.exe d3d12.c -ld3d12 -ldxgi -ldxguid -luser32 */
#define COBJMACROS
#define WIDL_C_INLINE_WRAPPERS
#include <windows.h>
#include <initguid.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <stdio.h>
#include <stdlib.h>
#define OK(e) do { HRESULT h_ = (e); if (FAILED(h_)) { say("Direct3D 12: %s: %lx\n", #e, h_); return 1; } } while (0)
#define N 3
static void say(const char *f, ...) { va_list a; FILE *o = fopen("Z:\\tmp\\d3d.txt", "a"); va_start(a, f); vprintf(f, a); va_end(a); va_start(a, f); if (o) vfprintf(o, f, a), fclose(o); va_end(a); fflush(stdout); }
int main(void) {
    static const D3D_FEATURE_LEVEL lv[] = { 0xc200, D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0, D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 }; IDXGIFactory4 *f; IDXGIAdapter1 *a; DXGI_ADAPTER_DESC1 ad; ID3D12Device *d = 0; ID3D12CommandQueue *q; IDXGISwapChain1 *s1; IDXGISwapChain3 *s; ID3D12DescriptorHeap *hp; ID3D12Resource *b[N], *rb; ID3D12CommandAllocator *al[N];
    ID3D12GraphicsCommandList *c; ID3D12Fence *fe; UINT64 done[N] = { 0 }, v = 0; HANDLE ev = CreateEventA(0, 0, 0, 0); D3D12_CPU_DESCRIPTOR_HANDLE rt; UINT step, i, k = 0, px; MSG g; DWORD t[3] = { 0 }; RECT r; HWND w = CreateWindowA("STATIC", "Direct3D 12", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 660, 520, 0, 0, 0, 0); HRESULT h = E_FAIL; void *m;
    OK(CreateDXGIFactory2(0, &IID_IDXGIFactory4, (void **)&f)); OK(IDXGIFactory4_EnumAdapters1(f, 0, &a)); IDXGIAdapter1_GetDesc1(a, &ad);
    for (i = 0; i < 5 && FAILED(h = D3D12CreateDevice((IUnknown *)a, lv[i], &IID_ID3D12Device, (void **)&d)); i++); if (FAILED(h)) { say("no Direct3D 12 on %ls: %lx\n", ad.Description, h); return 1; } say("Direct3D 12, feature level %x, %ls\n", lv[i], ad.Description);
    D3D12_COMMAND_QUEUE_DESC qd = { D3D12_COMMAND_LIST_TYPE_DIRECT }; OK(ID3D12Device_CreateCommandQueue(d, &qd, &IID_ID3D12CommandQueue, (void **)&q)); GetClientRect(w, &r);
    DXGI_SWAP_CHAIN_DESC1 sd = { r.right, r.bottom, DXGI_FORMAT_R8G8B8A8_UNORM, 0, { 1, 0 }, DXGI_USAGE_RENDER_TARGET_OUTPUT, N, DXGI_SCALING_STRETCH, DXGI_SWAP_EFFECT_FLIP_DISCARD }; OK(IDXGIFactory4_CreateSwapChainForHwnd(f, (IUnknown *)q, w, &sd, 0, 0, &s1)); OK(IDXGISwapChain1_QueryInterface(s1, &IID_IDXGISwapChain3, (void **)&s));
    D3D12_DESCRIPTOR_HEAP_DESC hd = { D3D12_DESCRIPTOR_HEAP_TYPE_RTV, N }; OK(ID3D12Device_CreateDescriptorHeap(d, &hd, &IID_ID3D12DescriptorHeap, (void **)&hp)); step = ID3D12Device_GetDescriptorHandleIncrementSize(d, D3D12_DESCRIPTOR_HEAP_TYPE_RTV); rt = ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(hp);
    for (i = 0; i < N; i++) { D3D12_CPU_DESCRIPTOR_HANDLE x = { rt.ptr + i * step }; OK(IDXGISwapChain3_GetBuffer(s, i, &IID_ID3D12Resource, (void **)&b[i])); ID3D12Device_CreateRenderTargetView(d, b[i], 0, x); OK(ID3D12Device_CreateCommandAllocator(d, D3D12_COMMAND_LIST_TYPE_DIRECT, &IID_ID3D12CommandAllocator, (void **)&al[i])); }
    OK(ID3D12Device_CreateCommandList(d, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, al[0], 0, &IID_ID3D12GraphicsCommandList, (void **)&c)); OK(ID3D12GraphicsCommandList_Close(c)); OK(ID3D12Device_CreateFence(d, 0, 0, &IID_ID3D12Fence, (void **)&fe));
    D3D12_HEAP_PROPERTIES hh = { D3D12_HEAP_TYPE_READBACK }; D3D12_RESOURCE_DESC bd = { D3D12_RESOURCE_DIMENSION_BUFFER, 0, 1 << 24, 1, 1, 1, 0, { 1, 0 }, D3D12_TEXTURE_LAYOUT_ROW_MAJOR }; OK(ID3D12Device_CreateCommittedResource(d, &hh, 0, &bd, D3D12_RESOURCE_STATE_COPY_DEST, 0, &IID_ID3D12Resource, (void **)&rb));
    for (t[0] = GetTickCount(), i = 0; i < 400; i++) {
        float col[4] = { (i % 200) / 200.f, .5f, .25f, 1 }; D3D12_CPU_DESCRIPTOR_HANDLE x; if (i == 200) t[1] = GetTickCount(); while (PeekMessage(&g, 0, 0, 0, PM_REMOVE)) DispatchMessage(&g); k = IDXGISwapChain3_GetCurrentBackBufferIndex(s); x.ptr = rt.ptr + k * step;
        if (ID3D12Fence_GetCompletedValue(fe) < done[k]) { OK(ID3D12Fence_SetEventOnCompletion(fe, done[k], ev)); WaitForSingleObject(ev, INFINITE); } OK(ID3D12CommandAllocator_Reset(al[k])); OK(ID3D12GraphicsCommandList_Reset(c, al[k], 0));
        D3D12_RESOURCE_BARRIER ba = { D3D12_RESOURCE_BARRIER_TYPE_TRANSITION }; ba.Transition.pResource = b[k]; ba.Transition.Subresource = 0; ba.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT; ba.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET; ID3D12GraphicsCommandList_ResourceBarrier(c, 1, &ba); ID3D12GraphicsCommandList_ClearRenderTargetView(c, x, col, 0, 0);
        ba.Transition.StateBefore = ba.Transition.StateAfter; if (i == 399) { D3D12_TEXTURE_COPY_LOCATION to = { rb, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT }, from = { b[k], D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX }; D3D12_BOX box = { 5, 5, 0, 6, 6, 1 }; to.PlacedFootprint.Footprint = (D3D12_SUBRESOURCE_FOOTPRINT){ DXGI_FORMAT_R8G8B8A8_UNORM, 1, 1, 1, 256 };
            ba.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE; ID3D12GraphicsCommandList_ResourceBarrier(c, 1, &ba); ID3D12GraphicsCommandList_CopyTextureRegion(c, &to, 0, 0, 0, &from, &box); ba.Transition.StateBefore = ba.Transition.StateAfter; }
        ba.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT; ID3D12GraphicsCommandList_ResourceBarrier(c, 1, &ba); OK(ID3D12GraphicsCommandList_Close(c)); ID3D12CommandQueue_ExecuteCommandLists(q, 1, (ID3D12CommandList **)&c); OK(IDXGISwapChain3_Present(s, i < 200, 0)); OK(ID3D12CommandQueue_Signal(q, fe, done[k] = ++v)); }
    t[2] = GetTickCount(); OK(ID3D12Fence_SetEventOnCompletion(fe, v, ev)); WaitForSingleObject(ev, INFINITE); OK(ID3D12Resource_Map(rb, 0, 0, &m)); px = *(UINT *)m;
    { int right = (px >> 24) == 255 && abs((int)(px & 255) - 254) < 3 && abs((int)(px >> 8 & 255) - 128) < 3 && abs((int)(px >> 16 & 255) - 64) < 3; Sleep(1000); say("Direct3D 12: 200 pictures with sync in %lu ms, 200 without in %lu ms, the last one is %08x, %s\n", t[1] - t[0], t[2] - t[1], px, right ? "right" : "WRONG"); return right ? 0 : 3; }
}
