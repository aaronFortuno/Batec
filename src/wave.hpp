#pragma once
#include <windows.h>
#include <array>
#include <atomic>
#include <string>
#include <thread>
#include <mutex>
#include <condition_variable>
constexpr UINT WAVE_READY = WM_APP + 2;
using Peaks = std::array<float, 1024>;

// Single producer. New requests supersede outstanding work, even during decoding.
class Wave {
    std::mutex guard;
    std::condition_variable changed;
    std::thread worker;
    std::atomic<unsigned> generation{0};
    std::wstring pending;
    HWND owner{};
    bool done=false;
    Peaks published{};
    unsigned finished=0;
    void run();
public:
    void request(HWND window, const std::wstring& file);
    bool take(Peaks& dest);
    void stop();
};
