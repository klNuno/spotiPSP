#include "TaskPriority.h"
#include "MercuryManager.h"
#include <algorithm>
#include <stdexcept>
#include "Logger.h"
#ifdef SPOTIPSP_DEVKIT
#include <atomic>
static std::atomic<int> testAudioKeyFailures{0};
void spotipsp_test_fail_keys(int count) { testAudioKeyFailures = count < 0 ? 0 : count > 10 ? 10 : count; }
#endif

void spotivita_fail_next_write();   // PlainConnection.cpp

std::map<MercuryType, std::string> MercuryTypeMap({
    {MercuryType::GET, "GET"},
    {MercuryType::SEND, "SEND"},
    {MercuryType::SUB, "SUB"},
    {MercuryType::UNSUB, "UNSUB"},
    });

MercuryManager::MercuryManager(std::unique_ptr<Session> session) {
    tempMercuryHeader = {};
    this->timeProvider = std::make_shared<TimeProvider>();
    this->callbacks = std::map<uint64_t, mercuryCallback>();
    this->subscriptions = std::map<std::string, mercuryCallback>();
    this->session = std::move(session);
    this->sequenceId = 0x00000001;
    this->audioChunkManager = std::make_unique<AudioChunkManager>();
    this->audioChunkSequence = 0;
    this->audioKeySequence = 1;   // 0: a free place in keys
    this->keysAfter = AudioChunk::clockMs();
    this->queue = std::vector<std::unique_ptr<Packet>>();
    queueSemaphore = std::make_unique<WrappedSemaphore>(200);
    lastPingAt = AudioChunk::clockMs();

    this->session->shanConn->conn->timeoutHandler = [this]() {
        return this->timeoutHandler();
    };
}

MercuryManager::~MercuryManager()
{
    //pb_release(Header_fields, &tempMercuryHeader);
}

bool MercuryManager::timeoutHandler()
{
    if (!isRunning) return true;
    if (networkUp && !networkUp()) return true;

    // Signed: the other threads write these dates, and "| 1" puts one up to a
    // millisecond ahead of the clock. Unsigned, that was a wait of 49 days.
    uint32_t asked = this->lastRequestAt, pinged = this->lastPingAt, now = AudioChunk::clockMs();
    if ((asked != 0 && int32_t(now - asked) > AUDIOCHUNK_TIMEOUT_MS) || this->audioChunkManager->isSilent(AUDIOCHUNK_TIMEOUT_MS))
    {
        CSPOT_LOG(info, "Reconnection required, no mercury response");
        return true;
    }

    if (int32_t(now - pinged) > PING_TIMEOUT_MS)
    {
        CSPOT_LOG(info, "Reconnection required, no ping received");
        return true;
    }
    return false;
}

// Before sending: an answer that came first was forgotten, and the link was
// dropped for its silence. The oldest question counts: each new one used to push
// the date back, and a dead link lasted 10 s on a PSP-3000 (2026-12-28).
void MercuryManager::awaitAnswer()
{
    uint32_t none = 0;
    this->lastRequestAt.compare_exchange_strong(none, AudioChunk::clockMs() | 1);
}

void MercuryManager::unregisterMercuryCallback(uint64_t seqId)
{
    std::lock_guard<std::recursive_mutex> callbackGuard(callbackMutex);
    auto element = this->callbacks.find(seqId);
    if (element != this->callbacks.end())
    {
        this->callbacks.erase(element);
    }
}

uint32_t MercuryManager::keyRest()
{
    int32_t left = int32_t(this->keysAfter - AudioChunk::clockMs());
    return left > 0 ? left : 0;
}

void MercuryManager::restKeys(uint32_t ms)
{
    if (keyRest() < ms) this->keysAfter = AudioChunk::clockMs() + ms;
}

bool MercuryManager::requestAudioKey(const std::vector<uint8_t> &trackId, const std::vector<uint8_t> &fileId, audioKeyCallback& audioCallback, const void *owner)
{
    std::array<uint8_t, 36> of{};
    std::copy_n(trackId.begin(), std::min<size_t>(trackId.size(), 16), of.begin());
    std::copy_n(fileId.begin(), std::min<size_t>(fileId.size(), 20), of.begin() + 16);
    std::lock_guard<std::recursive_mutex> callbackGuard(callbackMutex);
    Key *place = std::find_if(keys.begin(), keys.end(), [&](const Key &k) { return k.sequence && k.of == of; });
    if (place == keys.end())
        place = std::min_element(keys.begin(), keys.end(), [](const Key &a, const Key &b) { return a.sequence < b.sequence; });
    else if (place->given)
    {
        std::vector<uint8_t> answer(4);
        answer.insert(answer.end(), place->key.begin(), place->key.end());
        audioCallback(true, answer);
        return true;
    }
    std::lock_guard<std::mutex> guard(sessionMutex);
    if (!connected) return true;   // the song is loaded again once the link is back
    bool asked = keyAwaited && place->of == of && place->sequence == this->audioKeySequence - 1;
    // The song that asked for it only asks again when it has waited enough.
    bool coming = asked && owner != this->keyCallbackOwner && AudioChunk::clockMs() - keyAskedAt < KEY_PATIENCE_MS;
    if (!coming && keyRest()) return false;
    this->keyCallback = audioCallback;
    this->keyCallbackOwner = owner;
    if (coming) return true;
    *place = {this->audioKeySequence, asked ? place->sequence : 0, false, of, {}};
    keyAwaited = true;
    keyAskedAt = AudioChunk::clockMs();
    auto buffer = fileId;
    // Structure: [FILEID] [TRACKID] [4 BYTES SEQUENCE ID] [0x00, 0x00]
    buffer.insert(buffer.end(), trackId.begin(), trackId.end());
    auto audioKeySequence = pack<uint32_t>(htonl(this->audioKeySequence));
    buffer.insert(buffer.end(), audioKeySequence.begin(), audioKeySequence.end());
    auto suffix = std::vector<uint8_t>({ 0x00, 0x00 });
    buffer.insert(buffer.end(), suffix.begin(), suffix.end());

    // Bump audio key sequence
    this->audioKeySequence += 1;

    awaitAnswer();
    this->session->shanConn->sendPacket(static_cast<uint8_t>(MercuryType::AUDIO_KEY_REQUEST_COMMAND), buffer);
    return true;
}

// A finished track is deleted after the next one may already have asked for
// its key: clearing unconditionally dropped that request, and the skip stalled.
void MercuryManager::freeAudioKeyCallback(const void *owner)
{
    std::lock_guard<std::recursive_mutex> callbackGuard(callbackMutex);
    if (owner == nullptr || owner == this->keyCallbackOwner)
    {
        this->keyCallback = nullptr;
        this->keyCallbackOwner = nullptr;
    }
}

std::shared_ptr<AudioChunk> MercuryManager::fetchAudioChunk(std::vector<uint8_t> fileId, std::vector<uint8_t>& audioKey, uint16_t index)
{
    return this->fetchAudioChunk(fileId, audioKey, index * AUDIO_CHUNK_SIZE / 4, (index + 1) * AUDIO_CHUNK_SIZE / 4);
}

std::shared_ptr<AudioChunk> MercuryManager::fetchAudioChunk(std::vector<uint8_t> fileId, std::vector<uint8_t>& audioKey, uint32_t startPos, uint32_t endPos)
{
    std::unique_lock<std::mutex> guard(sessionMutex);
    linked.wait(guard, [this] { return connected || !isRunning; });
    auto sampleStartBytes = pack<uint32_t>(htonl(startPos));
    auto sampleEndBytes = pack<uint32_t>(htonl(endPos));

    auto buffer = pack<uint16_t>(htons(this->audioChunkSequence));
    auto hardcodedData = std::vector<uint8_t>(
        { 0x00, 0x01, // Channel num, currently just hardcoded to 1
         0x00, 0x00,
         0x00, 0x00, 0x00, 0x00, // bytes magic
         0x00, 0x00, 0x9C, 0x40,
         0x00, 0x02, 0x00, 0x00 });
    buffer.insert(buffer.end(), hardcodedData.begin(), hardcodedData.end());
    buffer.insert(buffer.end(), fileId.begin(), fileId.end());
    buffer.insert(buffer.end(), sampleStartBytes.begin(), sampleStartBytes.end());
    buffer.insert(buffer.end(), sampleEndBytes.begin(), sampleEndBytes.end());

    // Register before sending: a reply processed before registration matched
    // no chunk and was dropped, leaving its reader waiting.
    uint16_t sequence = this->audioChunkSequence;
    this->audioChunkSequence += 1;
    auto chunk = this->audioChunkManager->registerNewChunk(sequence, audioKey, startPos, endPos);
    if (!connected)
    {
        this->audioChunkManager->failAllChunks();   // stop() came instead of a link
        return chunk;
    }

    this->session->shanConn->sendPacket(static_cast<uint8_t>(MercuryType::AUDIO_CHUNK_REQUEST_COMMAND), buffer);
    return chunk;
}

bool MercuryManager::isConnected()
{
    std::lock_guard<std::mutex> guard(sessionMutex);
    return connected;
}

// On the receiving thread, the only other user of session.
void MercuryManager::reconnect()
{
    {
        std::lock_guard<std::mutex> guard(this->sessionMutex);
        connected = false;
        keyAwaited = false;
        if (this->session->authBlob != nullptr) this->lastAuthBlob = this->session->authBlob;
        this->session = nullptr;
    }
    this->lastRequestAt = 0;
    this->audioChunkManager->failAllChunks(true);
    // Handshakes: the decoder and the screen go first until the link is back.
    setTaskPriority(TaskPriority::Network);
    for (int failures = 0; isRunning;)
    {
        failures++;
        CSPOT_LOG(info, "Trying to reconnect...");
        try
        {
            if (connectNetwork) connectNetwork(failures > 1 && failures % 2 == 1);
            // Each try gives up the access point it fails on.
            if (networkUp && !networkUp()) throw std::runtime_error("no network");
            auto fresh = std::make_unique<Session>();
            fresh->connectWithRandomAp();
            failures = 0;   // the Wi-Fi works: whatever fails now, joining it again would not help
            // A refusal is no link: taken for one, it was lost at once and asked
            // for again without a pause.
            if (fresh->authenticate(this->lastAuthBlob).empty()) { refusals++; throw std::runtime_error("login refused"); }
            refusals = 0;
            fresh->shanConn->conn->timeoutHandler = [this]() {
                return this->timeoutHandler();
            };
            this->lastPingAt = AudioChunk::clockMs();
            {
                std::lock_guard<std::mutex> guard(this->sessionMutex);
                this->session = std::move(fresh);
                connected = true;
            }
            linked.notify_all();
            setTaskPriority(TaskPriority::Receive);
            CSPOT_LOG(info, "Reconnected successfuly :)");
            return;
        }
        catch (...)
        {
            int wait = refused() ? RECONNECTION_REFUSED_MS : RECONNECTION_RETRY_MS;
            CSPOT_LOG(info, "Reconnection failed, will retry in %d secs", wait / 1000);
            for (; wait > 0 && isRunning; wait -= 100) usleep(std::min(wait, 100) * 1000);
        }
    }
    setTaskPriority(TaskPriority::Receive);
}

bool MercuryManager::dropLink(bool writeOnly)
{
    std::lock_guard<std::mutex> guard(this->sessionMutex);
    if (!connected || this->session == nullptr || this->session->shanConn == nullptr ||
        this->session->shanConn->conn == nullptr || this->session->shanConn->conn->apSock < 0)
    {
        return false;
    }
    if (writeOnly)
    {
        CSPOT_LOG(info, "devkit: the next write on the AP link fails");
        spotivita_fail_next_write();
        return true;
    }
    CSPOT_LOG(info, "devkit: dropping the AP link");
    shutdown(this->session->shanConn->conn->apSock, SHUT_RDWR);
    return true;
}

void MercuryManager::runTask()
{
    setTaskPriority(TaskPriority::Receive);
    std::scoped_lock lock(this->runningMutex);
    // Listen for mercury replies and handle them accordingly
    isRunning = true;
    while (isRunning)
    {
        std::unique_ptr<Packet> packet;
        try
        {
            packet = this->session->shanConn->recvPacket();
        }
        catch (...)
        {
            if (!isRunning) break;
            // Reconnection required. reconnectedCallback (spirc subscribe) sends
            // Mercury packets and can itself throw on the freshly rebuilt link;
            // unguarded that unwinds out of this recv thread -> std::terminate
            // -> abort (a coredump-confirmed crash class). Contain it.
            this->reconnect();
            try {
                this->reconnectedCallback();
            } catch (...) {
                CSPOT_LOG(error, "reconnectedCallback threw (contained)");
            }
            continue;
        }
        if (static_cast<MercuryType>(packet->command) == MercuryType::PING) // @TODO: Handle time synchronization through ping
        {
            this->timeProvider->syncWithPingPacket(packet->data);

            this->lastPingAt = AudioChunk::clockMs();
            this->session->shanConn->sendPacket(0x49, packet->data);
        }
        else if (static_cast<MercuryType>(packet->command) == MercuryType::AUDIO_CHUNK_SUCCESS_RESPONSE)
        {
            this->lastRequestAt = 0;
            this->audioChunkManager->handleChunkData(std::move(packet->data), false);
        }
        else
        {
            {
                std::lock_guard<std::mutex> guard(queueMutex);
                this->queue.push_back(std::move(packet));
            }
            this->queueSemaphore->give();
        }
    }
}

void MercuryManager::stop() {
    std::scoped_lock stop(this->stopMutex); 
    CSPOT_LOG(debug, "Stopping mercury manager");
    {
        std::lock_guard<std::mutex> guard(sessionMutex);
        isRunning = false;
    }
    linked.notify_all();
    audioChunkManager->close();
    std::scoped_lock lock(this->runningMutex);
    CSPOT_LOG(debug, "mercury stopped");
}

void MercuryManager::wake() {
    queueSemaphore->give();
}

bool MercuryManager::flush() {
    std::lock_guard<std::mutex> guard(sessionMutex);
    return !connected || this->session->shanConn->conn->flush();
}

// One packet each time, and the loop around it slept: an answer that came
// behind a few others took a tenth of a second to be read.
void MercuryManager::updateQueue(long waitMs) {
    queueSemaphore->twait(waitMs);
    for (;;) {
        std::unique_ptr<Packet> packet;
        {
            std::lock_guard<std::mutex> guard(queueMutex);
            if (queue.empty()) break;
            packet = std::move(this->queue[0]);
            this->queue.erase(this->queue.begin());
        }
        {
            if(packet == nullptr){
                continue;
            }
            CSPOT_LOG(debug, "Received packet with code %d of length %d", packet->command, packet->data.size());
            switch (static_cast<MercuryType>(packet->command))
            {
            case MercuryType::COUNTRY_CODE_RESPONSE:
            {

                if (packet->data.size() < 2) break;
                memcpy(countryCode, packet->data.data(), 2);
                CSPOT_LOG(debug, "Received country code: %.2s", countryCode);
                break;
            }
            case MercuryType::PRODUCT_INFO:
            {
                // XML: <products><product><type>premium</type>...
                const std::string said(packet->data.begin(), packet->data.end());
                size_t from = said.find("<type>");
                size_t to = from == std::string::npos ? from : said.find("</type>", from += 6);
                if (to == std::string::npos) break;
                const std::string type = said.substr(from, std::min<size_t>(to - from, 24));
                notPremium = type != "premium";
                CSPOT_LOG(info, "account type: %s", type.c_str());
                break;
            }
            case MercuryType::AUDIO_KEY_FAILURE_RESPONSE:
            case MercuryType::AUDIO_KEY_SUCCESS_RESPONSE:
            {
                this->lastRequestAt = 0;

                if (packet->data.size() < 6) break;
                // First four bytes mark the sequence id
                auto seqId = ntohl(extract<uint32_t>(packet->data, 0));
                bool success = static_cast<MercuryType>(packet->command) == MercuryType::AUDIO_KEY_SUCCESS_RESPONSE && packet->data.size() >= 20;
#ifdef SPOTIPSP_DEVKIT
                if (success && testAudioKeyFailures.load() > 0) {
                    testAudioKeyFailures--;
                    success = false;
                    packet->data.resize(6);
                    packet->data[4] = 0;
                    packet->data[5] = 2;
                    CSPOT_LOG(info, "devkit: injected audio-key refusal");
                }
#endif
                std::lock_guard<std::recursive_mutex> callbackGuard(callbackMutex);
                // Kept even if the song was skipped since: it was paid for.
                const uint32_t last = this->audioKeySequence - 1;
                bool awaited = seqId == last;
                for (auto &key : keys)
                {
                    if (!seqId || key.given || (key.sequence != seqId && key.late != seqId)) continue;
                    if ((key.given = success))
                    {
                        std::copy_n(packet->data.begin() + 4, key.key.size(), key.key.begin());
                        awaited |= key.sequence == last;
                    }
                    else if (key.late == seqId) key.late = 0;   // the second request may do better
                    else key = {};
                }
                if (success) keyRefusals = 0;
                else if (ntohs(extract<uint16_t>(packet->data, 4)) == 2)
                {
                    // For every song: another one asked for at once is refused too.
                    if (keyRefusals < 3) keyRefusals++;
                    restKeys(KEY_REST_MS * keyRefusals);
                }
                // Once: a request made twice may be answered twice.
                if (awaited && keyAwaited.exchange(false) && this->keyCallback != nullptr)
                {
                    // A copy: the callback may request another key, which
                    // replaces keyCallback while it runs.
                    audioKeyCallback callback = this->keyCallback;
                    callback(success, packet->data);
                }
                break;
            }
            case MercuryType::AUDIO_CHUNK_FAILURE_RESPONSE:
            {
                CSPOT_LOG(error, "Audio Chunk failure!");
                this->audioChunkManager->handleChunkData(std::move(packet->data), true);
                this->lastRequestAt = 0;
                break;
            }
            case MercuryType::SEND:
            case MercuryType::SUB:
            case MercuryType::UNSUB:
            {
                this->lastRequestAt = 0;
                auto response = std::make_unique<MercuryResponse>(packet->data);
                if (response->parts.size() > 0)
                {
                    CSPOT_LOG(debug, " MercuryType::UNSUB response->parts[0].size() = %d", response->parts[0].size());
                }
                std::lock_guard<std::recursive_mutex> callbackGuard(callbackMutex);
                auto element = this->callbacks.find(response->sequenceId);
                if (element != this->callbacks.end())
                {
                    mercuryCallback callback = std::move(element->second);
                    this->callbacks.erase(element);
                    callback(std::move(response));
                }
                break;
            }
            case MercuryType::SUBRES:
            {
                auto response = std::make_unique<MercuryResponse>(packet->data);

                auto uri = std::string(response->mercuryHeader.uri);
                if (this->subscriptions.count(uri) > 0)
                {
                    this->subscriptions[uri](std::move(response));
                    //this->subscriptions.erase(std::string(response->mercuryHeader.uri));
                }
                break;
            }
            default:
                break;
            }
        }
    }
    flush();
}

void MercuryManager::handleQueue()
{
    while (isRunning)
    {
        this->updateQueue();
    }
    
    std::scoped_lock lock(this->stopMutex);
}

uint64_t MercuryManager::execute(MercuryType method, std::string uri, mercuryCallback& callback, mercuryCallback& subscription, mercuryParts& payload)
{
    if (!isRunning) return -1;
    std::lock_guard<std::recursive_mutex> callbackGuard(callbackMutex);
    std::lock_guard<std::mutex> guard(sessionMutex);
    if (!connected) return -1;
    // Construct mercury header

    CSPOT_LOG(debug, "executing MercuryType %s", MercuryTypeMap[method].c_str());
    pbPutString(uri, tempMercuryHeader.uri);
    pbPutString(MercuryTypeMap[method], tempMercuryHeader.method);

    tempMercuryHeader.has_method = true;
    tempMercuryHeader.has_uri = true;

    // GET and SEND are actually the same. Therefore the override
    // The difference between them is only in header's method
    if (method == MercuryType::GET)
    {
        method = MercuryType::SEND;
        // Something waits for this answer. Without a date, a song asked for on
        // a silent link kept loading until the ping was two minutes late.
        awaitAnswer();
    }

    auto headerBytes = pbEncode(Header_fields, &tempMercuryHeader);

    // Register a subscription when given method is called
    if (method == MercuryType::SUB)
    {
        this->subscriptions.insert({ uri, subscription });
    }

    this->callbacks.insert({ sequenceId, callback });

    // Structure: [Sequence size] [SequenceId] [0x1] [Payloads number]
    // [Header size] [Header] [Payloads (size + data)]

    // Pack sequenceId
    auto sequenceIdBytes = pack<uint64_t>(hton64(this->sequenceId));
    auto sequenceSizeBytes = pack<uint16_t>(htons(sequenceIdBytes.size()));

    sequenceIdBytes.insert(sequenceIdBytes.begin(), sequenceSizeBytes.begin(), sequenceSizeBytes.end());
    sequenceIdBytes.push_back(0x01);

    auto payloadNum = pack<uint16_t>(htons(payload.size() + 1));
    sequenceIdBytes.insert(sequenceIdBytes.end(), payloadNum.begin(), payloadNum.end());

    auto headerSizePayload = pack<uint16_t>(htons(headerBytes.size()));
    sequenceIdBytes.insert(sequenceIdBytes.end(), headerSizePayload.begin(), headerSizePayload.end());
    sequenceIdBytes.insert(sequenceIdBytes.end(), headerBytes.begin(), headerBytes.end());

    // Encode all the payload parts
    for (int x = 0; x < payload.size(); x++)
    {
        headerSizePayload = pack<uint16_t>(htons(payload[x].size()));
        sequenceIdBytes.insert(sequenceIdBytes.end(), headerSizePayload.begin(), headerSizePayload.end());
        sequenceIdBytes.insert(sequenceIdBytes.end(), payload[x].begin(), payload[x].end());
    }

    // Bump sequence id
    this->sequenceId += 1;

    this->session->shanConn->sendPacket(static_cast<std::underlying_type<MercuryType>::type>(method), sequenceIdBytes);

    return this->sequenceId - 1;
}

uint64_t MercuryManager::execute(MercuryType method, std::string uri, mercuryCallback& callback, mercuryParts& payload)
{
    mercuryCallback subscription = nullptr;
    return this->execute(method, uri, callback, subscription, payload);
}

uint64_t MercuryManager::execute(MercuryType method, std::string uri, mercuryCallback& callback, mercuryCallback& subscription)
{
    auto payload = mercuryParts(0);
    return this->execute(method, uri, callback, subscription, payload);
}

uint64_t MercuryManager::execute(MercuryType method, std::string uri, mercuryCallback& callback)
{
    auto payload = mercuryParts(0);
    return this->execute(method, uri, callback, payload);
}
