/* SPDX-License-Identifier: GPL-3.0-only
 * MinHook freezes the process's other threads for every enabled hook. The LiteralCrab change
 * lists them with a process snapshot instead of a system-wide one. Both lists must agree. */
#include "../src/minhook/hook.c"
#include <stdio.h>

static int failures = 0;
#define CHECK(value) do { if (!(value)) { printf("FAIL line %d: %s\n", __LINE__, #value); ++failures; } } while (0)

static volatile LONG stop = 0, wrong = 0, calls = 0;

__declspec(noinline) static int __cdecl sample(int value)
{
    volatile int result = value;
    result += 1;
    return result;
}
static int(__cdecl *original)(int) = NULL;
static int __cdecl detour(int value) { return original(value) + 100; }

static DWORD WINAPI worker(LPVOID context)
{
    /* Runs through the patched bytes while the hook is switched on and off. */
    (void)context;
    while (!stop)
    {
        int(__cdecl *volatile target)(int) = sample;
        const int result = target(1);
        if (result != 2 && result != 102)
            InterlockedIncrement(&wrong);
        InterlockedIncrement(&calls);
    }
    return 0;
}

static BOOL listed(const FROZEN_THREADS *threads, DWORD id)
{
    UINT index;
    for (index = 0; index < threads->size; ++index)
        if (threads->pItems[index] == id)
            return TRUE;
    return FALSE;
}

int main(void)
{
    enum { count = 6 };
    HANDLE threads[count];
    DWORD ids[count];
    FROZEN_THREADS found = {0};
    HANDLE snapshot;
    THREADENTRY32 entry;
    UINT system = 0, index;

    CHECK(MH_Initialize() == MH_OK);
    for (index = 0; index < count; ++index)
    {
        threads[index] = CreateThread(NULL, 0, worker, NULL, 0, &ids[index]);
        CHECK(threads[index] != NULL);
    }
    while (calls < 1000)
        Sleep(1);

    CHECK(EnumerateProcessThreads(&found));
    CHECK(!listed(&found, GetCurrentThreadId()));
    for (index = 0; index < count; ++index)
        CHECK(listed(&found, ids[index]));

    /* Same set as the original system-wide walk. */
    snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    CHECK(snapshot != INVALID_HANDLE_VALUE);
    entry.dwSize = sizeof(entry);
    if (snapshot != INVALID_HANDLE_VALUE)
    {
        BOOL more;
        for (more = Thread32First(snapshot, &entry); more; more = Thread32Next(snapshot, &entry))
            if (entry.th32OwnerProcessID == GetCurrentProcessId() && entry.th32ThreadID != GetCurrentThreadId())
            {
                ++system;
                CHECK(listed(&found, entry.th32ThreadID));
            }
        CloseHandle(snapshot);
    }
    CHECK(found.size == system && found.size <= found.capacity);
    HeapFree(g_hHeap, 0, found.pItems);

    CHECK(MH_CreateHook((LPVOID)&sample, (LPVOID)&detour, (LPVOID *)&original) == MH_OK);
    for (index = 0; index < 50; ++index)
    {
        CHECK(MH_EnableHook((LPVOID)&sample) == MH_OK);
        CHECK(sample(1) == 102);
        CHECK(MH_DisableHook((LPVOID)&sample) == MH_OK);
        CHECK(sample(1) == 2);
    }
    /* Every worker still runs: none was left suspended. */
    stop = 1;
    CHECK(WaitForMultipleObjects(count, threads, TRUE, 10000) == WAIT_OBJECT_0);
    CHECK(wrong == 0);
    for (index = 0; index < count; ++index)
        CloseHandle(threads[index]);
    CHECK(MH_Uninitialize() == MH_OK);
    if (failures)
        return 1;
    printf("PASS: thread lists agree (%u threads); hook toggled under load, %ld calls\n", system, (long)calls);
    return 0;
}
