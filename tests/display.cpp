// SPDX-License-Identifier: GPL-3.0-only
// Exercise the production Reset hooks against real D3D9/D3D9Ex devices in a hidden
// window. Including the implementation lets the test attach an isolated device
// without loading a game or replacing the test executable's imports.
#include "../src/display.cpp"
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace crabe::di2 {
    bool sceneResizeAllowed = true;
    unsigned checkedWidth{}, checkedHeight{}, checkedThread{};
    void serviceGamma() noexcept {}
    void synchronizeRenderTargets(unsigned, unsigned) {}
    bool canResizeSceneTargets(unsigned width, unsigned height) {
        checkedWidth = width; checkedHeight = height; checkedThread = GetCurrentThreadId();
        return sceneResizeAllowed;
    }
}
using namespace crabe::di2;

namespace {
    int checks{};
    HRESULT STDMETHODCALLTYPE fakeDraw(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT) { return S_OK; }
    void check(bool ok, const char* message) {
        ++checks;
        if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
    }
    LRESULT CALLBACK testWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_SYSKEYDOWN && wParam == VK_RETURN) return 321;
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
    void pumpMessages() {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    enum class OwnerWait { Messages, Single, Multiple, NoService };
    template<class Fn> HRESULT onWorker(Fn operation, OwnerWait wait = OwnerWait::Messages) {
        std::atomic<bool> finished{};
        HRESULT result{};
        HANDLE completed = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        check(completed != nullptr, "the test worker's completion event exists");
        std::thread worker([&] {
            result = operation();
            finished.store(true);
            SetEvent(completed);
        });
        if (wait == OwnerWait::Single) {
            check(WaitForSingleObject(completed, 10000) == WAIT_OBJECT_0,
                  "the owner can service Reset while waiting for the renderer");
        } else if (wait == OwnerWait::Multiple) {
            HANDLE unsignalled = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            HANDLE handles[]{unsignalled, completed};
            check(unsignalled != nullptr, "the test wait set exists");
            check(WaitForMultipleObjects(2, handles, FALSE, 10000) == WAIT_OBJECT_0 + 1,
                  "multiple-object waits return the original event index after servicing Reset");
            CloseHandle(unsignalled);
        } else {
            const auto deadline = GetTickCount64() + 10000;
            while (!finished.load()) {
                if (wait == OwnerWait::Messages) pumpMessages();
                check(GetTickCount64() < deadline, "a Reset call does not deadlock the renderer");
                Sleep(1);
            }
        }
        worker.join();
        CloseHandle(completed);
        return result;
    }
    D3DPRESENT_PARAMETERS parameters(HWND hwnd, UINT width, UINT height) {
        D3DPRESENT_PARAMETERS pp{};
        pp.BackBufferWidth = width;
        pp.BackBufferHeight = height;
        pp.BackBufferFormat = D3DFMT_X8R8G8B8;
        pp.BackBufferCount = 3;
        pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
        pp.hDeviceWindow = hwnd;
        pp.Windowed = TRUE;
        pp.PresentationInterval = D3DPRESENT_INTERVAL_DEFAULT;
        return pp;
    }
    void expectBuffer(IDirect3DDevice9* active, UINT width, UINT height) {
        IDirect3DSurface9* surface{};
        check(SUCCEEDED(active->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &surface)) && surface,
              "the actual back buffer is available after Reset");
        D3DSURFACE_DESC desc{};
        const auto result = surface->GetDesc(&desc);
        surface->Release();
        check(SUCCEEDED(result) && desc.Width == width && desc.Height == height,
              "the runtime renders at the selected resolution");
        const auto snapshot = displaySnapshot();
        check(snapshot.width == width && snapshot.height == height,
              "input and projection hooks see the actual resolution");
    }
    void exercise(IDirect3D9* parent, IDirect3DDevice9* active, HWND hwnd, bool extended) {
        // The production code must forward exclusive-mode Alt+Enter to the game.
        deviceParent = parent;
        deviceParent->AddRef();
        deviceAdapter = 0;
        deviceFocus = hwnd;
        deviceThread = GetCurrentThreadId();
        deviceExtended = extended;
        device = active;
        options = Config{};
        traceRendering = extended; // Cover optional diagnostic hooks as well as normal play.
        requestedMode = Mode::Borderless;
        installResetWaitHooks(GetModuleHandleW(nullptr));
        check(waitSingleImport.slot && waitMultipleImport.slot, "the game's wait imports can service Reset");
        check(attachWindow(hwnd), "the device owner's window procedure is attached");
        managed = false; // Keep this test window hidden and preserve desktop placement.
        check(SendMessageW(hwnd, WM_SYSKEYDOWN, VK_RETURN, 1L << 29) == 321,
              "exclusive Alt+Enter keeps the game's window procedure");
        check(installDeviceMethods(active, extended), "the production D3D methods are hooked");
        refreshBuffer(active);

        if (extended) {
            const auto saved = drawIndexedMethods.front().original;
            drawIndexedMethods.front().original = reinterpret_cast<void*>(&fakeDraw);
            D3DVIEWPORT9 viewport{0, 0, 640, 480, 0.f, 1.f};
            for (unsigned i = 0; i < RenderTrace::sampleBudget + 10; ++i) {
                check(SUCCEEDED(active->SetViewport(&viewport)), "repeated diagnostic viewport accepted");
                traceDrawIndexed(active, D3DPT_TRIANGLELIST, 0, 0, 3, 0, 1);
            }
            check(renderTrace.samples == RenderTrace::sampleBudget && renderTrace.count == 1 && !renderTrace.pending,
                  "identical viewports exhaust the sampling budget independently of unique entries");
            drawIndexedMethods.front().original = saved;
        }

        unsigned change{};
        for (const auto size : {std::pair{3840u, 2160u}, {1280u, 720u}, {3840u, 2160u}}) {
            auto pp = parameters(hwnd, size.first, size.second);
            pp.Windowed = FALSE;
            pp.FullScreen_RefreshRateInHz = 240;
            const OwnerWait waits[]{OwnerWait::Single, OwnerWait::Multiple, OwnerWait::Messages};
            const auto result = onWorker([&] { return active->Reset(&pp); }, waits[change++]);
            check(SUCCEEDED(result), "a render-thread Reset succeeds on the device owner");
            check(pp.Windowed == FALSE && pp.FullScreen_RefreshRateInHz == 240,
                  "the engine's requested presentation mode survives dispatch");
            expectBuffer(active, size.first, size.second);
            if (extended && change == 1) {
                D3DVIEWPORT9 viewport{0, 0, 640, 480, 0.f, 1.f};
                check(SUCCEEDED(active->SetViewport(&viewport)), "diagnostic viewport accepted after reset");
                check(renderTrace.samples == 0 && renderTrace.count == 0 && renderTrace.pending &&
                      renderTrace.generation == traceGeneration.load(), "a successful reset rearms the trace budget");
            }
        }
        if (extended) {
            auto pp = parameters(hwnd, 2560, 1440);
            auto ex = static_cast<IDirect3DDevice9Ex*>(active);
            check(SUCCEEDED(onWorker([&] { return ex->ResetEx(&pp, nullptr); }, OwnerWait::Single)),
                  "a render-thread ResetEx also runs on the device owner");
            expectBuffer(active, 2560, 1440);
        }
        auto refused = parameters(hwnd, 1280, 720);
        const auto refusedInput = refused;
        sceneResizeAllowed = false;
        for (const auto size : {std::pair{0u, 720u}, {1280u, 0u}, {0u, 0u}}) {
            auto partial = parameters(hwnd, size.first, size.second);
            check(onWorker([&] { return active->Reset(&partial); }) == D3DERR_INVALIDCALL,
                  "partially zero dimensions still pass through the scene-cache guard");
            check(checkedWidth == (size.first ? size.first : bufferWidth.load()) &&
                  checkedHeight == (size.second ? size.second : bufferHeight.load()) && checkedThread == deviceThread,
                  "scene-cache guard receives final dimensions on the device owner thread");
            if (extended) {
                check(onWorker([&] { return static_cast<IDirect3DDevice9Ex*>(active)->ResetEx(&partial, nullptr); }) == D3DERR_INVALIDCALL,
                      "ResetEx also guards normalized dimensions");
                check(checkedWidth == (size.first ? size.first : bufferWidth.load()) &&
                      checkedHeight == (size.second ? size.second : bufferHeight.load()), "ResetEx normalized guard");
            }
        }
        check(onWorker([&] { return active->Reset(&refused); }) == D3DERR_INVALIDCALL,
              "a scene cache refusal prevents a mismatched presentation resize");
        check(!std::memcmp(&refused, &refusedInput, sizeof(refused)),
              "a scene cache refusal keeps the requested parameters unchanged");
        expectBuffer(active, extended ? 2560u : 3840u, extended ? 1440u : 2160u);
        sceneResizeAllowed = true;

        auto invalid = parameters(hwnd, 3840, 2160);
        invalid.BackBufferCount = UINT_MAX;
        const auto unchanged = invalid;
        check(FAILED(onWorker([&] { return active->Reset(&invalid); })),
              "a genuine runtime error is returned to the engine");
        check(!std::memcmp(&invalid, &unchanged, sizeof(invalid)),
              "a failed Reset does not report successful parameters");
        auto recovered = parameters(hwnd, 3840, 2160);
        check(SUCCEEDED(onWorker([&] { return active->Reset(&recovered); })),
              "the next Reset stays hooked after a runtime failure");
        expectBuffer(active, 3840, 2160);

        auto cancelled = parameters(hwnd, 1280, 720);
        const auto cancelledInput = cancelled;
        check(onWorker([&] { return active->Reset(&cancelled); }, OwnerWait::NoService) == D3DERR_INVALIDCALL,
              "an unresponsive owner cancels an unstarted Reset");
        check(!std::memcmp(&cancelled, &cancelledInput, sizeof(cancelled)),
              "a cancelled dispatch leaves the engine's parameters untouched");
        pumpMessages();
        expectBuffer(active, 3840, 2160);
        check(resetRequests.empty(), "timed-out messages retain no requests or caller pointers");

        HANDLE timed = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        check(timed != nullptr, "the timeout test event exists");
        SetEvent(resetWakeEvent); // A stale wakeup must not restart the game's timeout.
        const auto started = GetTickCount64();
        check(WaitForSingleObject(timed, 50) == WAIT_TIMEOUT, "private reset events are not returned as game events");
        const auto elapsed = GetTickCount64() - started;
        check(elapsed >= 45 && elapsed < 1000, "the original finite wait timeout is preserved");
        HANDLE ready = CreateEventW(nullptr, FALSE, TRUE, nullptr);
        HANDLE all[]{ready, timed};
        check(ready != nullptr && WaitForMultipleObjects(2, all, TRUE, 0) == WAIT_TIMEOUT,
              "wait-all keeps its atomic acquisition behavior");
        check(WaitForSingleObject(ready, 0) == WAIT_OBJECT_0,
              "a failed wait-all does not consume an auto-reset event");
        CloseHandle(ready);
        CloseHandle(timed);

        active->Release();
        removeDisplayHooks();
    }
}

int main() {
    FrameStats stats;
    stats.frequency = 1000;
    for (unsigned i = 1; i <= 8; ++i) {
        stats.frame(i * 10); stats.presented(2);
        check(stats.completed == i && stats.frames == i - 1 && stats.presentAverage() == 2.,
              "Present average counts calls independently of frame intervals");
    }
    stats.report("test boundary");
    check(!stats.last && !stats.completed && !stats.frames, "measurement boundary excludes inactive gaps");
    check(MH_Initialize() == MH_OK, "MinHook initializes");
    WNDCLASSW cls{};
    cls.lpfnWndProc = testWindowProc;
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = L"LiteralCrabResetRegression";
    check(RegisterClassW(&cls) != 0, "the test window class registers");
    HWND hwnd = CreateWindowW(cls.lpszClassName, L"LiteralCrab Reset regression", WS_OVERLAPPEDWINDOW,
                              0, 0, 640, 480, nullptr, nullptr, cls.hInstance, nullptr);
    check(hwnd != nullptr, "the hidden test window exists");
    IDirect3D9Ex* parentEx{};
    if (FAILED(Direct3DCreate9Ex(D3D_SDK_VERSION, &parentEx))) {
        std::puts("SKIP: a D3D9Ex runtime is unavailable");
        DestroyWindow(hwnd);
        return 77;
    }
    auto pp = parameters(hwnd, 1600, 1024);
    IDirect3DDevice9Ex* ex{};
    if (FAILED(parentEx->CreateDeviceEx(0, D3DDEVTYPE_HAL, hwnd, D3DCREATE_HARDWARE_VERTEXPROCESSING,
                                       &pp, nullptr, &ex))) {
        std::puts("SKIP: a hardware D3D9Ex device is unavailable");
        parentEx->Release();
        DestroyWindow(hwnd);
        return 77;
    }
    auto native = parameters(hwnd, 3840, 2160);
    check(onWorker([&] { return ex->Reset(&native); }) == D3DERR_INVALIDCALL,
          "the native render-thread Reset reproduces the startup failure");
    exercise(parentEx, ex, hwnd, true);
    parentEx->Release();

    IDirect3D9* parent = Direct3DCreate9(D3D_SDK_VERSION);
    check(parent != nullptr, "the legacy D3D9 factory is available");
    pp = parameters(hwnd, 1600, 1024);
    IDirect3DDevice9* legacy{};
    check(SUCCEEDED(parent->CreateDevice(0, D3DDEVTYPE_HAL, hwnd, D3DCREATE_HARDWARE_VERTEXPROCESSING,
                                         &pp, &legacy)), "a legacy D3D9 device can be created");
    exercise(parent, legacy, hwnd, false);
    parent->Release();
    DestroyWindow(hwnd);
    MH_Uninitialize();
    std::printf("PASS: %d display/Reset checks\n", checks);
}
