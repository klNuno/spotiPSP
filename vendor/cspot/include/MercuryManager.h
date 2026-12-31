#ifndef MERCURY_MANAGER_H
#define MERCURY_MANAGER_H

#include <array>
#include <map>
#include <string>
#include <functional>
#include <vector>
#include <mutex>
#include <condition_variable>
#include "ShannonConnection.h"
#include "MercuryResponse.h"
#include "Packet.h"
#include "Utils.h"
#include "MercuryManager.h"
#include "AudioChunk.h"
#include "AudioChunkManager.h"
#include <atomic>
#include "Task.h"
#include "WrappedSemaphore.h"
#include "TimeProvider.h"
#include "Session.h"
#include <NanoPBHelper.h>
#include "protobuf/mercury.pb.h"
#include <stdint.h>
#include <memory>

#ifndef AUDIOCHUNK_TIMEOUT_MS
#define AUDIOCHUNK_TIMEOUT_MS (5 * 1000)
#endif
#ifndef RECONNECTION_RETRY_MS
#define RECONNECTION_RETRY_MS (5 * 1000)
#endif
#ifndef RECONNECTION_REFUSED_MS
#define RECONNECTION_REFUSED_MS (60 * 1000)   // once the account was refused three times in a row
#endif
#ifndef KEY_REST_MS
#define KEY_REST_MS (10 * 1000)   // after a refusal, then twice and three times this
#endif
#ifndef KEY_PATIENCE_MS
// Without an answer, then it is asked for again. More than AUDIOCHUNK_TIMEOUT_MS:
// a silent link is seen first, and a new request would hide it.
#define KEY_PATIENCE_MS (8 * 1000)
#endif
#define PING_TIMEOUT_MS (2 * 60 * 1000 + 5000)

typedef std::function<void(std::unique_ptr<MercuryResponse>)> mercuryCallback;
typedef std::function<void(bool, std::vector<uint8_t>)> audioKeyCallback;
typedef std::function<void()> voidCallback;

#define AUDIO_CHUNK_SIZE 0x20000

enum class MercuryType : uint8_t
{
  SUB = 0xb3,
  UNSUB = 0xb4,
  SUBRES = 0xb5,
  SEND = 0xb2,
  GET = 0xFF, // Shitty workaround, it's value is actually same as SEND
  PING = 0x04,
  PONG_ACK = 0x4a,
  AUDIO_CHUNK_REQUEST_COMMAND = 0x08,
  AUDIO_CHUNK_SUCCESS_RESPONSE = 0x09,
  AUDIO_CHUNK_FAILURE_RESPONSE = 0x0A,
  AUDIO_KEY_REQUEST_COMMAND = 0x0C,
  AUDIO_KEY_SUCCESS_RESPONSE = 0x0D,
  AUDIO_KEY_FAILURE_RESPONSE = 0x0E,
  COUNTRY_CODE_RESPONSE = 0x1B,
  PRODUCT_INFO = 0x50,
};

extern std::map<MercuryType, std::string> MercuryTypeMap;

class MercuryManager : public Task
{
public:
  // The Wi-Fi goes away while the console sleeps and nothing brings it back.
  // connectNetwork does, before each attempt to reach Spotify again.
  std::function<bool()> networkUp;
  // True: leave the network first, two attempts in a row went nowhere.
  std::function<void(bool)> connectNetwork;
private:
  Header tempMercuryHeader;
  std::map<uint64_t, mercuryCallback> callbacks;
  // Guards session and connected. Never held while a new link is made: the
  // thread of the buttons sends too, and must not wait for the Wi-Fi.
  std::mutex sessionMutex;
  std::condition_variable linked;
  bool connected = true;
  std::mutex runningMutex;
  std::mutex stopMutex;
  std::map<std::string, mercuryCallback> subscriptions;
  std::unique_ptr<Session> session;
  std::shared_ptr<LoginBlob> lastAuthBlob; 
  std::unique_ptr<AudioChunkManager> audioChunkManager;
  std::vector<std::unique_ptr<Packet>> queue;
  std::mutex queueMutex;
  std::unique_ptr<WrappedSemaphore> queueSemaphore;
  // AudioChunk::clockMs(): a ping changes the synced clock, and with it every
  // date taken before.
  // The oldest key or GET without an answer, 0 for none. Audio chunks have their own dates.
  std::atomic<uint32_t> lastRequestAt{0};
  std::atomic<uint32_t> lastPingAt;
  uint64_t sequenceId;
  uint32_t audioKeySequence;
  audioKeyCallback keyCallback;
  const void *keyCallbackOwner = nullptr;
  // Spotify rations keys: about 15 in a row, then one every 30 s. The last ones
  // are kept, by song and file.
  // late: the request before, whose answer did not come and still may.
  struct Key { uint32_t sequence, late; bool given; std::array<uint8_t, 36> of; std::array<uint8_t, 16> key; };
  std::array<Key, 32> keys{};
  std::atomic<bool> keyAwaited{false};
  uint32_t keyAskedAt = 0;           // clockMs()
  std::atomic<uint32_t> keysAfter;   // clockMs()
  unsigned keyRefusals = 0;          // in a row
  // Spotivita: callbacks and keyCallback are called on the cspot thread
  // (updateQueue) while the player thread deletes a finished track, which
  // unregisters them. Taken before sessionMutex, held while a callback
  // runs, so a track's destructor waits for its callback to return.
  std::recursive_mutex callbackMutex;

  void runTask();
  void awaitAnswer();
public:
  MercuryManager(std::unique_ptr<Session> session);
  ~MercuryManager();
  std::atomic<bool> isRunning = false;
  std::atomic<int> refusals = 0;
  voidCallback reconnectedCallback;
  uint16_t audioChunkSequence;
  std::shared_ptr<TimeProvider> timeProvider;
  char countryCode[2] = {};   // zeros until Spotify says it
  std::atomic<bool> notPremium = false;   // true only once Spotify says so

  bool timeoutHandler();
  // While the link is down these send nothing and return at once. Once it is
  // back, reconnectedCallback has to ask again for what still matters.
  uint64_t execute(MercuryType method, std::string uri, mercuryCallback &callback, mercuryCallback &subscription, mercuryParts &payload);
  uint64_t execute(MercuryType method, std::string uri, mercuryCallback &callback, mercuryCallback &subscription);
  uint64_t execute(MercuryType method, std::string uri, mercuryCallback &callback, mercuryParts &payload);
  uint64_t execute(MercuryType method, std::string uri, mercuryCallback &callback);
  // Waits this long for a packet, a wake() or neither, then handles all that came.
  void updateQueue(long waitMs = 10);
  void wake();
  // True when nothing waits to be sent. Never waits.
  bool flush();
  void stop();
  void handleQueue();
  // False while no key may be asked for: ask again later. One that was given is
  // called back at once, and one on its way is not asked for twice.
  bool requestAudioKey(const std::vector<uint8_t> &trackId, const std::vector<uint8_t> &fileId, audioKeyCallback &audioCallback, const void *owner = nullptr);
  uint32_t keyRest();                // ms until the next one may be asked for
  void restKeys(uint32_t ms);
  bool isConnected();
  // The server answers, and turns the account down each time.
  bool refused() const { return refusals >= 3; }
  // These wait for the link: for the decoder's thread.
  std::shared_ptr<AudioChunk> fetchAudioChunk(std::vector<uint8_t> fileId, std::vector<uint8_t> &audioKey, uint16_t index);
  std::shared_ptr<AudioChunk> fetchAudioChunk(std::vector<uint8_t> fileId, std::vector<uint8_t> &audioKey, uint32_t startPos, uint32_t endPos);
  void unregisterAudioCallback(uint16_t seqId);
  void unregisterMercuryCallback(uint64_t seqId);
  // Clears the key callback if owner set it (any owner when null).
  void freeAudioKeyCallback(const void *owner = nullptr);
  void reconnect();
  // Spotivita devkit: shuts the AP socket down, as a Wi-Fi loss would, or with
  // writeOnly makes the next send fail. False while a reconnect runs.
  bool dropLink(bool writeOnly = false);
};

#endif
