#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// The optional launcher creates a private directory per game. Only the worker
// touches disk. One outstanding question, one bounded mono PCM mailbox.
namespace buzz_narrator {
using Clock = std::chrono::steady_clock;
inline bool external() {
    static const bool on = [] {
        const auto* path = std::getenv("BUZZ_NARRATOR_DIR");
        return path && *path;
    }();
    return on;
}
inline std::atomic<bool> active{external()};
inline bool enabled() {return active.load();}
inline const std::filesystem::path& directory(){
    static const auto dir=[]{
        if(external())return std::filesystem::u8path(std::getenv("BUZZ_NARRATOR_DIR"));
        return std::filesystem::temp_directory_path()/("buzz-piper-"+std::to_string(Clock::now().time_since_epoch().count()));
    }();
    return dir;
}
inline std::atomic<int> volume{[]{
    const char* text=std::getenv("BUZZ_NARRATOR_VOLUME");
    if (!text || !*text) return 100;
    char* end=nullptr;
    auto n=std::strtol(text,&end,10);
    return !*end && n>=0 && n<=100 ? int(n) : 100;
}()};
inline std::atomic<uint64_t> current{0};
inline std::atomic<uint64_t> lastStarted{0};
inline std::atomic<Clock::time_point> startBy{};
inline void present() {
    Clock::time_point empty{};
    startBy.compare_exchange_strong(empty, Clock::now()+std::chrono::seconds(4));
}
struct Mailbox {
    std::atomic<bool> ready{false};
    uint64_t serial = 0;
    std::vector<int16_t> pcm;
    // Only the mixer advances the cursor. The producer owns pcm while !ready.
    size_t cursor = 0;
    bool active() {
        if (!ready.load(std::memory_order_acquire)) return false;
        if (serial == current.load()) {
            if (cursor) return true;
            const auto deadline = startBy.load();
            if (deadline == Clock::time_point{}) return false;
            if (Clock::now() <= deadline) return true;
        }
        ready.store(false, std::memory_order_release);
        return false;
    }
    float sample() {
        if (!cursor) lastStarted.store(serial);
        const auto value = pcm[cursor++] / 32768.f;
        if (cursor == pcm.size()) ready.store(false, std::memory_order_release);
        return value;
    }
};
inline Mailbox box;

struct Worker {
    std::filesystem::path dir;
    std::mutex mutex;
    std::condition_variable changed;
    std::string line;
    Clock::time_point deadline;
    bool stopping = false;
    std::thread thread;
    explicit Worker(std::filesystem::path root) : dir(std::move(root)), thread([this]{ run(); }) {}
    ~Worker() {
        { std::lock_guard lock(mutex); stopping = true; }
        changed.notify_one();
        thread.join();
    }
    void submit(std::string text) {
        std::lock_guard lock(mutex);
        ++current;
        startBy.store({});
        line = std::move(text);
        deadline = Clock::now() + std::chrono::seconds(45);
        changed.notify_one();
    }
    void run() {
        using namespace std::chrono_literals;
        std::unique_lock lock(mutex);
        uint64_t seen = 0;
        while (true) {
            changed.wait(lock,[&]{return stopping || current.load()!=seen;});
            if (stopping) return;
            seen = current.load();
            auto until = deadline;
            auto text = line;
            if (text.empty()) continue;
            lock.unlock();
            try {
                auto tmp = dir/"pending";
                std::ofstream out(tmp,std::ios::binary);
                out << seen << '\n' << text;
                out.close();
                if (out) std::filesystem::rename(tmp,dir/"question");
                auto reply = dir/(std::to_string(seen)+".pcm");
                while (out && Clock::now()<until && seen==current.load()) {
                    std::unique_lock wait(mutex);
                    if (changed.wait_for(wait,20ms,[&]{return stopping || current.load()!=seen;})) break;
                    wait.unlock();
                    if (box.ready.load(std::memory_order_acquire)) continue;
                    std::ifstream in(reply,std::ios::binary|std::ios::ate);
                    if (!in) continue;
                    const auto bytes = in.tellg();
                    if (bytes<=0 || bytes>48000*2*30 || bytes%2) break;
                    box.pcm.resize(size_t(bytes)/2);
                    in.seekg(0);
                    if (!in.read(reinterpret_cast<char*>(box.pcm.data()),bytes)) break;
                    box.serial = seen;
                    box.cursor = 0;
                    box.ready.store(true,std::memory_order_release);
                    // QA only. The mixer must not log or touch the filesystem.
                    if (std::getenv("BUZZ_NARRATOR_TRACE")) {
                        std::unique_lock traceLock(mutex);
                        while (!stopping && current.load()==seen && lastStarted.load()!=seen &&
                               box.ready.load() && Clock::now()<until)
                            changed.wait_for(traceLock,20ms);
                        traceLock.unlock();
                        std::ofstream(dir/"playback.log",std::ios::app)
                            << seen << (lastStarted.load()==seen ? " started" : " skipped") << '\n';
                    }
                    break;
                }
            } catch (const std::exception& e) {
                std::fprintf(stderr,"[narrator] %s\n",e.what());
            }
            lock.lock();
        }
    }
};
inline void submit(std::string text) {
    if (!enabled()) return;
    if (!volume.load()) text.clear();
    static Worker worker(directory());
    worker.submit(std::move(text));
}
}
