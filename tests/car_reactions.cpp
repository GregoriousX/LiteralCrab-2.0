// SPDX-License-Identifier: GPL-3.0-only
#include "../src/car_reactions.cpp"
#include "engine_profile.hpp"
#include <cstdio>
#include <cstdlib>

using namespace crabe::di2;
namespace {
void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

// Model the two message lists, including owner-first cleanup. A detached
// listener will retain its back pointer and fail the final ownership checks.
struct Pair {
    Handler* head{};
    void add(Handler* handler) {
        handler->pair = this;
        handler->next = head;
        head = handler;
    }
    void clear() {
        while (head) {
            Handler* old = head;
            head = old->next;
            old->next = nullptr;
            old->pair = nullptr;
        }
    }
};
struct Car {
    Pair hits, contacts;
    Handler ai{}, impact{}, other{};
    void start() {
        impact.vtable = &hits;
        impact.monitor = this;
        impact.rules = 1;
        hits.add(&ai);
        hits.add(&impact);
        contacts.add(&other);
    }
    void subscribe() {
        registerPulse(this, nullptr, &impact, "PulseMadeContact", &contacts);
        check(hits.head == &impact && impact.next == &ai && impact.pair == &hits, "AI impact chain retained");
        check(contacts.head != &impact && contacts.head->next == &other, "independent pulse chain");
        check(contacts.head->monitor == this && contacts.head->vtable == impact.vtable,
              "both callbacks reach the same monitor");
    }
};
void __fastcall attach(void* dispatcher, void*, Handler* handler, const char* message, void* owner) {
    auto* car = static_cast<Car*>(dispatcher);
    check(owner == &car->contacts && !std::strcmp(message, "PulseMadeContact"), "dispatcher arguments");
    check(!handler->pair && !handler->next && !handler->deleteWhenDefunct && handler->rules == 1,
          "new handler starts unlinked and component-owned");
    car->contacts.add(handler);
}
void __fastcall destroy(Handler* handler, void*) {
    if (!handler->pair) return;
    auto** link = &static_cast<Pair*>(handler->pair)->head;
    while (*link && *link != handler) link = &(*link)->next;
    check(*link == handler, "no stale handler during teardown");
    *link = handler->next;
    handler->pair = nullptr;
    handler->next = nullptr;
}

void checkLifetime() {
    registerHandler = reinterpret_cast<Register>(reinterpret_cast<std::uintptr_t>(&attach));
    destroyHandler = reinterpret_cast<Destroy>(reinterpret_cast<std::uintptr_t>(&destroy));
    for (int repeat = 0; repeat < 100; ++repeat) {
        Car cars[3]{};
        for (auto& car : cars) {
            car.start();
            car.subscribe();
            car.subscribe();
        }
        cars[1].hits.clear();
        cars[1].contacts.clear();
        check(!cars[1].ai.pair, "owner can still reach AI");
        destroyImpact(&cars[1].impact, nullptr);
        destroyImpact(&cars[0].impact, nullptr);
        check(cars[0].hits.head == &cars[0].ai && cars[0].contacts.head == &cars[0].other,
              "car cleanup preserves both other handlers");
        destroyHandler(&cars[0].ai);
        destroyHandler(&cars[2].ai);
        check(cars[2].contacts.head->monitor == &cars[2], "other car remains attached");
        destroyImpact(&cars[2].impact, nullptr);
        for (auto& car : cars) {
            car.contacts.clear();
            check(!car.impact.pair && !car.ai.pair && !car.other.pair && !car.hits.head, "clean teardown");
        }
        check(!pulses, "all pulse handlers released");
    }
    Handler uninitialized{};
    destroyImpact(&uninitialized, nullptr);
}

// Read the shipped image as data only. Copy the relevant bytes into a
// non-executable test image and rebase just the verified absolute operands.
void checkImage(const char* path) {
    HMODULE image = LoadLibraryExA(path, nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    check(image != nullptr, "map installed image without running it");
    const auto* source = reinterpret_cast<const unsigned char*>(reinterpret_cast<std::uintptr_t>(image) & ~3u);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(source + reinterpret_cast<const IMAGE_DOS_HEADER*>(source)->e_lfanew);
    check(nt->OptionalHeader.SizeOfImage == GameProfile::sizeOfImage, "expected image size");
    auto* copy = static_cast<unsigned char*>(VirtualAlloc(nullptr, GameProfile::sizeOfImage,
                                                         MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    check(copy != nullptr, "allocate scratch image");
    const auto base = reinterpret_cast<std::uintptr_t>(copy);
    for (unsigned rva : {0x8F0206u, 0x8EAF0Bu, 0x8E8F3Fu, registerRva, destroyRva, 0x12926FCu})
        std::memcpy(copy + rva, source + rva, 96);
    for (unsigned operand : {0x8F0220u, 0x8F024Au, 0x8F0229u, 0x8F0253u, 0x8EAF1Bu, 0x1292708u}) {
        unsigned value{};
        std::memcpy(&value, copy + operand, 4);
        value += base - nt->OptionalHeader.ImageBase;
        std::memcpy(copy + operand, &value, 4);
    }
    FreeLibrary(image);
    check(matchesCarReactions(base), "Gold Edition registration, handler layout and destructor");
    for (unsigned offset : {pulseCall, destroyCall, 0x8F0220u, 0x8F024Au, 0x8F020Bu, 0x1292708u}) {
        copy[offset] ^= 1;
        check(!matchesCarReactions(base), "reject changed layout");
        copy[offset] ^= 1;
    }
    DWORD old{};
    check(VirtualProtect(copy, GameProfile::sizeOfImage, PAGE_READONLY, &old) != 0, "protect scratch image");
    installCarReactions(reinterpret_cast<HMODULE>(copy));
    check(callsTo(base, pulseCall, reinterpret_cast<std::uintptr_t>(&registerPulse) - base) &&
          callsTo(base, destroyCall, reinterpret_cast<std::uintptr_t>(&destroyImpact) - base),
          "both calls redirect to their bridges");
    check(callsTo(base, 0x8F022E, registerRva) && callsTo(base, 0x8E8F54, destroyRva),
          "original impact registration and adjacent destructor unchanged");
    for (unsigned rva : {pulseCall, destroyCall}) {
        MEMORY_BASIC_INFORMATION info{};
        check(VirtualQuery(copy + rva, &info, sizeof(info)) && info.Protect == PAGE_READONLY, "protection restored");
    }
    VirtualFree(copy, 0, MEM_RELEASE);
}
}

int main() {
    checkLifetime();
    if (const char* path = std::getenv("DI2_EXE"); path && *path) checkImage(path);
    else std::puts("SKIP installed image check (DI2_EXE unset)");
    std::puts("PASS car message registration and teardown");
}
