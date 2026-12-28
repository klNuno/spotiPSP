#pragma once

#include "Platform.h"
#include <atomic>
#include <mutex>  // NOLINT
#include <string>
#include <cstdint>

// Observable playback state shared between the cspot worker thread (writer) and
// the GUI thread (reader). This is the decoupling layer: the UI never touches
// cspot directly; Runtime.cpp translates its events into this model.
//
// cspot exposes no position getter, so position is interpolated locally from the
// last anchor (set on track load / seek / play-pause) plus elapsed wall time.
class PlayerModel {
 public:
    void setTrack(const std::string& name, const std::string& album,
                  const std::string& artist, const std::string& imageUrl,
                  int durationMs, const std::string& uri) {
        std::lock_guard<std::mutex> g(mutex_);
        uri_ = uri;
        tracks_++;
        name_ = name;
        album_ = album;
        artist_ = artist;
        imageUrl_ = imageUrl;
        durationMs_ = durationMs;
        positionAnchorMs_ = 0;
        anchorAtUs_ = nowUs();
    }

    void setPaused(bool paused) {
        std::lock_guard<std::mutex> g(mutex_);
        // Re-anchor at the current interpolated position so the clock freezes
        // (or resumes) cleanly across the state flip.
        positionAnchorMs_ = interpLocked();
        anchorAtUs_ = nowUs();
        paused_ = paused;
        pausedAtomic_.store(paused, std::memory_order_relaxed);
    }

    // From SEEK / LOAD / PLAYBACK_START events, or an optimistic local seek.
    void setPosition(int positionMs) {
        std::lock_guard<std::mutex> g(mutex_);
        positionAnchorMs_ = positionMs;
        anchorAtUs_ = nowUs();
    }

    // Hold the clock still between LOAD and PLAYBACK_START.
    void setLoading(bool loading) {
        std::lock_guard<std::mutex> g(mutex_);
        positionAnchorMs_ = interpLocked();
        anchorAtUs_ = nowUs();
        loading_ = loading;
        if (loading) error_.clear();
    }

    // Hold it too while the sound buffer refills. Called every frame.
    void setStalled(bool stalled) {
        if (stalled == stalledAtomic_.load(std::memory_order_relaxed)) return;
        std::lock_guard<std::mutex> g(mutex_);
        if (stalled == stalled_) return;
        positionAnchorMs_ = interpLocked();
        anchorAtUs_ = nowUs();
        stalled_ = stalled;
        stalledAtomic_.store(stalled, std::memory_order_relaxed);
    }

    void setError(std::string error) {
        std::lock_guard<std::mutex> g(mutex_);
        error_ = std::move(error);
    }

    void setVolume(int volume0_65535) { volume_.store(volume0_65535); }
    bool isPaused() const { return pausedAtomic_.load(std::memory_order_relaxed); }
    std::string currentUri() {
        std::lock_guard<std::mutex> g(mutex_);
        return uri_;
    }

    // Songs shown so far: the same one can come twice in a row.
    unsigned tracks() const { return tracks_.load(std::memory_order_relaxed); }

    struct Snapshot {
        std::string name, album, artist, imageUrl;
        std::string uri;          // spotify:track:<id>, "" for an episode
        std::string error;
        int durationMs = 0;
        int positionMs = 0;
        bool paused = true;
        bool loading = false;
        int volume = 32767;
    };

    Snapshot snapshot() {
        std::lock_guard<std::mutex> g(mutex_);
        Snapshot s;
        s.name = name_;
        s.uri = uri_;
        s.error = error_;
        s.album = album_;
        s.artist = artist_;
        s.imageUrl = imageUrl_;
        s.durationMs = durationMs_;
        s.positionMs = interpLocked();
        s.paused = paused_;
        s.loading = loading_;
        s.volume = volume_.load();
        return s;
    }

 private:
    static uint64_t nowUs() { return nowMicros(); }

    int interpLocked() {
        int pos = positionAnchorMs_;
        if (!paused_ && !loading_ && !stalled_) {
            pos += static_cast<int>((nowUs() - anchorAtUs_) / 1000);
        }
        if (durationMs_ > 0 && pos > durationMs_) pos = durationMs_;
        if (pos < 0) pos = 0;
        return pos;
    }

    std::mutex mutex_;
    std::string name_ = "Not playing";
    std::string uri_;
    std::string error_;
    std::string album_;
    std::string artist_;
    std::string imageUrl_;
    int durationMs_ = 0;
    int positionAnchorMs_ = 0;
    uint64_t anchorAtUs_ = 0;
    bool paused_ = true;
    bool loading_ = false;
    bool stalled_ = false;
    std::atomic<bool> pausedAtomic_{true};
    std::atomic<bool> stalledAtomic_{false};
    std::atomic<unsigned> tracks_{0};
    std::atomic<int> volume_{65535};   // Runtime.cpp starts at full digital volume.
};
