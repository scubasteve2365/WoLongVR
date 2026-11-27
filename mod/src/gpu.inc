// WoLongVR. Copyright (c) 2026 scubasteve2365. MIT licence.
// GPU time per draw for the performance lines (TECHNIQUES "Performance log lines"): a timestamp on the game's own queue
// when a draw starts (RENDER_EXEC) and one just before its Present, read back a few frames later. Never waited on:
// a result that is not ready yet is simply read on a later frame.
namespace gpu {
static ID3D12Device* g_dev;
static ID3D12QueryHeap* g_heap;
static ID3D12Resource* g_readback;
static ID3D12Fence* g_fence;
static uint64_t g_fenceValue = 0;
static const int kSlots = 64;  // pairs of timestamps (begin, end)
static ID3D12CommandAllocator* g_alloc[kSlots * 2];
static ID3D12GraphicsCommandList* g_list[kSlots * 2];
static uint64_t g_done[kSlots];   // fence value after the end stamp
static int g_kind[kSlots];        // 0 left, 1 right, 2 HUD, 3 flat
static bool g_open = false;
static int g_at = 0, g_readAt = 0;
static uint64_t g_freq = 0;
static bool g_ok = false, g_tried = false;
static std::mutex g_mx;
static double g_sum[4], g_max[4]; static uint32_t g_n[4];
static std::atomic<float> g_ema[4];
static uint64_t g_lastEnd = 0;               // GPU tick of the last end stamp read
static double g_busySum = 0; static uint32_t g_busyN = 0;  // GPU busy per draw: begin moved past the previous end (idle gaps removed)  // smoothed ms per draw kind, for the adaptive tick rate

static bool Init(ID3D12CommandQueue* q) {
    g_tried = true;
    if (FAILED(q->GetDevice(__uuidof(ID3D12Device), (void**)&g_dev))) return false;
    if (FAILED(q->GetTimestampFrequency(&g_freq)) || !g_freq) return false;
    D3D12_QUERY_HEAP_DESC hd{}; hd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP; hd.Count = kSlots * 2;
    if (FAILED(g_dev->CreateQueryHeap(&hd, __uuidof(ID3D12QueryHeap), (void**)&g_heap))) return false;
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; rd.Width = kSlots * 2 * 8; rd.Height = 1; rd.DepthOrArraySize = 1;
    rd.MipLevels = 1; rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, __uuidof(ID3D12Resource), (void**)&g_readback))) return false;
    if (FAILED(g_dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), (void**)&g_fence))) return false;
    for (int i = 0; i < kSlots * 2; i++) {
        if (FAILED(g_dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), (void**)&g_alloc[i]))) return false;
        if (FAILED(g_dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_alloc[i], nullptr, __uuidof(ID3D12GraphicsCommandList), (void**)&g_list[i]))) return false;
        g_list[i]->Close();
    }
    Log("GPU timing on the game's queue ready (%llu ticks a second)", (unsigned long long)g_freq);
    return true;
}
static void Stamp(ID3D12CommandQueue* q, int index, bool resolve) {
    ID3D12GraphicsCommandList* l = g_list[index];
    g_alloc[index]->Reset();
    l->Reset(g_alloc[index], nullptr);
    l->EndQuery(g_heap, D3D12_QUERY_TYPE_TIMESTAMP, index);
    if (resolve) l->ResolveQueryData(g_heap, D3D12_QUERY_TYPE_TIMESTAMP, index - 1, 2, g_readback, (index - 1) * 8);
    l->Close();
    ID3D12CommandList* ls[] = {l};
    q->ExecuteCommandLists(1, ls);
}
// Called at the start of a draw and just before its Present, on the presenting thread.
static void Begin(ID3D12CommandQueue* q) {
    if (!q) return;
    if (!g_tried && !Init(q)) { Log("GPU timing not available"); return; }
    if (!g_heap) return;
    int s = g_at;
    if (g_fence->GetCompletedValue() < g_done[s]) { g_open = false; return; }  // slot still in flight: skip this draw
    Stamp(q, s * 2, false);
    g_open = true;
}
static void End(ID3D12CommandQueue* q, int kind) {
    if (!g_open || !g_heap) return;
    int s = g_at;
    Stamp(q, s * 2 + 1, true);
    q->Signal(g_fence, ++g_fenceValue);
    g_done[s] = g_fenceValue; g_kind[s] = kind;
    g_at = (s + 1) % kSlots;
    g_open = false;
    // Read every finished slot behind us.
    uint64_t done = g_fence->GetCompletedValue();
    void* p = nullptr; D3D12_RANGE r{0, kSlots * 16};
    while (g_readAt != g_at && g_done[g_readAt] && g_done[g_readAt] <= done) {
        if (!p && FAILED(g_readback->Map(0, &r, &p))) break;
        const uint64_t* t = (const uint64_t*)p + g_readAt * 2;
        if (t[1] > t[0]) {
            double ms = double(t[1] - t[0]) * 1000.0 / g_freq;
            { uint64_t b0 = t[0] > g_lastEnd ? t[0] : g_lastEnd; if (t[1] > b0) { std::lock_guard<std::mutex> lk2(g_mx); g_busySum += double(t[1] - b0) * 1000.0 / g_freq; g_busyN++; } g_lastEnd = t[1]; }
            int k = g_kind[g_readAt];
            std::lock_guard<std::mutex> lk(g_mx);
            g_sum[k] += ms; g_n[k]++; if (ms > g_max[k]) g_max[k] = ms;
            float e = g_ema[k].load(); g_ema[k] = e > 0 ? e * 0.95f + (float)ms * 0.05f : (float)ms;
        }
        g_done[g_readAt] = 0;
        g_readAt = (g_readAt + 1) % kSlots;
    }
    if (p) { D3D12_RANGE none{0, 0}; g_readback->Unmap(0, &none); }
}
static double TakeBusy() { std::lock_guard<std::mutex> lk(g_mx); double r = g_busyN ? g_busySum / g_busyN : 0; g_busySum = 0; g_busyN = 0; return r; }
static float PairMs() { return g_ema[0].load() + g_ema[1].load(); }
static void TakeLine(char* out, size_t n) {
    std::lock_guard<std::mutex> lk(g_mx);
    static const char* names[4] = {"left", "right", "hud", "flat"};
    int at = 0; out[0] = 0;
    for (int k = 0; k < 4; k++) if (g_n[k]) at += snprintf(out + at, n - at, " %s %.2f/%.2f ms", names[k], g_sum[k] / g_n[k], g_max[k]);
    for (int k = 0; k < 4; k++) { g_sum[k] = g_max[k] = 0; g_n[k] = 0; }
}
}  // namespace gpu
