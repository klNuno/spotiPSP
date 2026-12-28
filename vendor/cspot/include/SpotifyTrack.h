#ifndef SPOTIFYTRACK_H
#define SPOTIFYTRACK_H

#include <memory>
#include <vector>
#include "MercuryManager.h"
#include "Utils.h"
#include "MercuryResponse.h"
#include "Crypto.h"
#include <functional>
#include "ChunkedAudioStream.h"
#include "TrackReference.h"
#include "NanoPBHelper.h"
#include "protobuf/metadata.pb.h"
#include <cassert>
#include <atomic>

struct TrackInfo {
    std::string name;
    std::string album;
    std::string artist;
    std::string imageUrl;
    int duration;
    // Hex gid of the track, "" for an episode: the app links it to its album
    // and artists.
    std::string gid;
};

typedef std::function<void(TrackInfo&)> trackChangedCallback;

class SpotifyTrack
{
private:
    std::shared_ptr<MercuryManager> manager;
    void trackInformationCallback(std::unique_ptr<MercuryResponse> response);
    void episodeInformationCallback(std::unique_ptr<MercuryResponse> response);
    void askInformation();
    void describe(TrackInfo what);
    void keyAnswered(bool given, const std::vector<uint8_t> &answer);
    void fail(int code);
    bool countryListContains(char *countryList, char *country);
    bool canPlayTrack(int altIndex);
    void unavailable(const char *reason);
    Track trackInfo;
    Episode episodeInfo;

    std::vector<uint8_t> fileId, keyId;   // the key goes with the version played
    int32_t length = 0;
    unsigned keyRefusals = 0;     // lost answers too
    uint32_t askedAt = 0;         // for what the song is or its key, 0 when no answer is awaited
    const bool episode;
    bool wantsKey = false, waitTold = false, described = false;
    uint32_t startMs;
    bool paused;
    TrackInfo info;
public:
    SpotifyTrack(std::shared_ptr<MercuryManager> manager, std::shared_ptr<TrackReference> trackRef, uint32_t position_ms, bool isPaused);
    ~SpotifyTrack();
    // failedTrackCallback, beside the codes of Spotify
    static constexpr int Unavailable = -2;   // withdrawn, not for this country, or without a file
    static constexpr int Waiting = -3;       // not a failure: Spotify gives no key for now, the song still loads
    static constexpr int Silent = -4;        // its stream gave no sound
    static constexpr int Refused = 1;        // no key for this account, ever
    uint64_t reqSeqNum = -1;
    std::atomic<bool> loaded = false;
    const std::vector<uint8_t> gid;
    const AudioFormat format;                // asked for
    std::atomic<bool> failed = false;
    /** Asks for the key once Spotify allows it. Call often, on the thread of the commands. */
    void update();
    /** For a song prepared without callbacks: says now what they missed. */
    void start(uint32_t position_ms, bool isPaused);
    std::function<void()> loadedTrackCallback;
    std::function<void(int)> failedTrackCallback;
    std::unique_ptr<ChunkedAudioStream> audioStream;
    trackChangedCallback trackInfoReceived;
};


#endif
