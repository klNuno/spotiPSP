#include "WebSocket.h"
#include "ConnectWatch.h"
#include "API.h"
#include "Utils.h"
#include <ApResolve.h>
#include <TaskPriority.h>
#include <Logger.h>
#include <cJSON.h>
#include "Platform.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

// TLS handshakes and cJSON on a whole cluster (see NetWorker.cpp).
const int WATCH_STACK_SIZE = 0x80000;
// The dealer drops a connection that stays silent; the web player pings
// every 30 s. Nothing to say is not a fault: only a ping without an answer is.
const uint64_t PING_US = 30ULL * 1000000ULL, ANSWER_US = 45ULL * 1000000ULL, HELD_US = 60ULL * 1000000ULL;
// A cluster with a long queue runs to a few hundred KB; anything past this is
// not one.

uint64_t nowUs() { return nowMicros(); }

std::string str(cJSON *o, const char *key) {
    cJSON *v = o != NULL ? cJSON_GetObjectItemCaseSensitive(o, key) : NULL;
    return cJSON_IsString(v) && v->valuestring != NULL ? std::string(v->valuestring) : std::string();
}

// Protobuf JSON writes int64 as a string, int32 as a number.
int64_t num(cJSON *o, const char *key) {
    cJSON *v = o != NULL ? cJSON_GetObjectItemCaseSensitive(o, key) : NULL;
    if (cJSON_IsNumber(v)) return static_cast<int64_t>(v->valuedouble);
    if (cJSON_IsString(v) && v->valuestring != NULL) return strtoll(v->valuestring, NULL, 10);
    return 0;
}

bool flag(cJSON *o, const char *key) {
    cJSON *v = o != NULL ? cJSON_GetObjectItemCaseSensitive(o, key) : NULL;
    return cJSON_IsTrue(v);
}

std::string jsonQuote(const std::string &s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c < 0x20) {
            char buf[8];
            snprintf(buf, sizeof(buf), "\\u%04x", c);
            out += buf;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out + "\"";
}

// "spotify:image:<hex>" or a bare hex id to a CDN URL.
std::string imageUrl(const std::string &s) {
    if (s.empty() || s.compare(0, 8, "https://") == 0) return s;
    size_t colon = s.rfind(':');
    return "https://i.scdn.co/image/" + (colon == std::string::npos ? s : s.substr(colon + 1));
}

}  // namespace

void ConnectWatch::start(const std::string &me) {
    if (started_.exchange(true)) return;
    view_.mine(me);
    char id[41];
    unsigned int seed = static_cast<unsigned int>(nowUs());
    for (int i = 0; i < 40; i++) id[i] = "0123456789abcdef"[rand_r(&seed) % 16];
    id[40] = '\0';
    hobsId_ = std::string("hobs_") + id;
    if (!start_pthread(threadMain, this, WATCH_STACK_SIZE)) {
        CSPOT_LOG(error, "connect watch: thread creation failed");
    }
}

void *ConnectWatch::threadMain(void *arg) {
    static_cast<ConnectWatch *>(arg)->loop();
    return nullptr;
}

void ConnectWatch::setStatus(const std::string &s) {
    std::lock_guard<std::mutex> g(mutex_);
    status_ = s;
}

void ConnectWatch::loop() {
    setTaskPriority(TaskPriority::Network);
    int failures = 0;
    while (true) {
        if (!api_->has_token()) {
            sceKernelDelayThread(1000 * 1000);
            continue;
        }
        uint64_t began = nowUs();
        int before = clusters_;
        session();
        // One that told something is asked again soon: the screen forgets the
        // other device after 20 s (ConnectView).
        if (nowUs() - began > HELD_US) failures = 0;
        else if (clusters_ != before && failures > 1) failures = 1;
        failures = failures < 6 ? failures + 1 : 6;
        sceKernelDelayThread(static_cast<SceUInt>(5 << (failures - 1)) * 1000 * 1000 / 2);
    }
}

// One websocket connection, until it drops. False when it never connected.
bool ConnectWatch::session() {
    setStatus("connecting"); WebSocket socket;
    if(hosts_.empty())hosts_=resolveServers("dealer","dealer.spotify.com:443");
    // Kept only if it holds: the next one is tried otherwise.
    std::string host=hosts_.front();hosts_.erase(hosts_.begin());
    if(!socket.connect(host.substr(0,host.find(":443")), "/?access_token="+api_->access_token())) {
        logLine("Connect dealer: %s",socket.failure.empty()?"no answer":socket.failure.c_str());
        setStatus("connection failed"); return false;
    }
    setStatus("connected"); logLine("Connect dealer connected: %s",host.c_str());
    uint64_t ping=nowUs(),heard=ping,began=ping;const char *why=nullptr;int words=0,system=0;
    while(true) {
        std::string message;int result=socket.receive(message);
        if(result<0){system=errno;break;}
        if(result==1){words++;heard=nowUs();if(!handleMessage(socket,message)){why="observer refused";break;}continue;}
        if(ping>heard){if(nowUs()-ping>ANSWER_US){why="silent";break;}}
        else if(nowUs()-heard>PING_US){if(!socket.send("{\"type\":\"ping\"}")){why="ping not sent";break;}ping=nowUs();}
        sceKernelDelayThread(50000);
    }
    uint64_t end=nowUs();
    logLine("Connect dealer lost after %u s: %s, errno %d, %d messages, the last one %u s ago",unsigned((end-began)/1000000),why?why:socket.failure.c_str(),system,words,unsigned((end-heard)/1000000));
    if(end-began>HELD_US)hosts_.insert(hosts_.begin(),host);
    {std::lock_guard<std::mutex> g(mutex_);connectionId_.clear();view_.lost(nowUs());}
    setStatus("disconnected");return true;
}

bool ConnectWatch::handleMessage(WebSocket &socket, const std::string &msg) {
    cJSON *root = cJSON_Parse(msg.c_str());
    if (root == NULL) return true;
    bool keep = true;
    {
        std::lock_guard<std::mutex> g(mutex_);
        messages_++;
    }
    std::string uri = str(root, "uri"), type = str(root, "type");
    // Whoever asks waits for a word, before anything else is done. This observer
    // cannot play, and says so: the player listens elsewhere (SpircController).
    if (type == "request") socket.send("{\"type\":\"reply\",\"key\":" + jsonQuote(str(root, "key")) + ",\"payload\":{\"success\":false}}");
    else if (type == "ping") socket.send("{\"type\":\"pong\"}");
    std::string connId = str(cJSON_GetObjectItemCaseSensitive(root, "headers"), "Spotify-Connection-Id");
    if (!connId.empty()) {
        {
            std::lock_guard<std::mutex> g(mutex_);
            connectionId_ = connId;
        }
        keep = registerObserver();
    } else if (uri == "hm://connect-state/v1/cluster") {
        cJSON *payloads = cJSON_GetObjectItemCaseSensitive(root, "payloads");
        cJSON *first = cJSON_IsArray(payloads) ? cJSON_GetArrayItem(payloads, 0) : NULL;
        if (cJSON_IsObject(first)) {
            applyCluster(cJSON_GetObjectItemCaseSensitive(first, "cluster"));
        } else if (first != NULL) {
            setStatus("cluster update in an unknown encoding");
        }
    }
    cJSON_Delete(root);
    return keep;
}

// False when Spotify refused it: the session ends and the loop retries later.
bool ConnectWatch::registerObserver() {
    std::string connId;
    {
        std::lock_guard<std::mutex> g(mutex_);
        connId = connectionId_;
    }
    static const char body[] =
        "{\"member_type\":\"CONNECT_STATE\",\"device\":{\"device_info\":{\"capabilities\":"
        "{\"can_be_player\":false,\"hidden\":true}}}}";
    ApiResult r = api_->connect_state("PUT", "devices/" + hobsId_, body, connId);
    if (!r.ok()) {
        setStatus("register failed: HTTP " + std::to_string(r.status));
        return false;
    }
    setStatus("listening");
    cJSON *cluster = cJSON_Parse(r.body.c_str());
    if (cluster != NULL) {
        applyCluster(cluster);
        cJSON_Delete(cluster);
    }
    return true;
}

void ConnectWatch::applyCluster(cJSON *cluster) {
    if (!cJSON_IsObject(cluster)) return;
    ConnectState s;
    s.valid = true;
    s.activeId = str(cluster, "active_device_id");
    cJSON *devices = cJSON_GetObjectItemCaseSensitive(cluster, "devices");
    cJSON *dev = s.activeId.empty() ? NULL : cJSON_GetObjectItemCaseSensitive(devices, s.activeId.c_str());
    s.deviceName = str(dev, "name");
    s.deviceType = str(dev, "device_type");
    if (cJSON_GetObjectItemCaseSensitive(dev, "volume") != NULL) {
        s.volume = static_cast<int>(num(dev, "volume"));
    }

    cJSON *ps = cJSON_GetObjectItemCaseSensitive(cluster, "player_state");
    cJSON *track = cJSON_GetObjectItemCaseSensitive(ps, "track");
    cJSON *meta = cJSON_GetObjectItemCaseSensitive(track, "metadata");
    s.trackUri = str(track, "uri");
    s.title = str(meta, "title");
    s.artist = str(meta, "artist_name");
    s.imageUrl = imageUrl(str(meta, "image_url"));
    s.durationMs = static_cast<int>(num(ps, "duration"));
    s.playing = flag(ps, "is_playing") && !flag(ps, "is_paused");
    // Where the track was at `timestamp`, moved on to the server's now.
    int64_t pos = num(ps, "position_as_of_timestamp");
    int64_t at = num(ps, "timestamp"), server = num(cluster, "server_timestamp_ms");
    if (s.playing && at > 0 && server > at) pos += server - at;
    s.positionMs = s.durationMs > 0 && pos > s.durationMs ? s.durationMs : pos;
    s.receivedAtUs = nowUs();

    std::string list;
    cJSON *d = NULL;
    cJSON_ArrayForEach(d, devices) {
        if (d->string == NULL) continue;
        if (!list.empty()) list += ", ";
        list += std::string(d->string) + "=" + str(d, "name") + "/" + str(d, "device_type");
    }
    s.devices = list;

#ifdef SPOTIPSP_DEVKIT
    char *printed = cJSON_PrintUnformatted(cluster);
#endif
    std::lock_guard<std::mutex> g(mutex_);
    clusters_++;
    auto &old = view_.look(s.receivedAtUs);
    if (s.activeId != old.activeId || s.playing != old.playing || s.trackUri != old.trackUri) {
        CSPOT_LOG(info, "cluster: %s %s %s", s.deviceName.empty() ? "(none)" : s.deviceName.c_str(),
                  s.playing ? "playing" : "paused", s.trackUri.c_str());
    }
    view_.apply(s, s.receivedAtUs);
#ifdef SPOTIPSP_DEVKIT
    if (printed != NULL) {
        sample_.assign(printed, strnlen(printed, 6000));
        free(printed);
    }
#endif
}

ConnectState ConnectWatch::snapshot() const {
    std::lock_guard<std::mutex> g(mutex_);
    return view_.look(nowUs());
}

void ConnectWatch::claim() {
    std::lock_guard<std::mutex> g(mutex_);
    view_.claim(nowUs());
}

void ConnectWatch::expect(const std::string &action, int64_t value) {
    std::lock_guard<std::mutex> g(mutex_);
    view_.expect(action, value, nowUs());
}

std::string ConnectWatch::debugJson() const {
    std::lock_guard<std::mutex> g(mutex_);
    const ConnectState &s = view_.look(nowUs());
    return "{\"status\":" + jsonQuote(status_) +
           ",\"messages\":" + std::to_string(messages_) +
           ",\"clusters\":" + std::to_string(clusters_) +
           ",\"active\":" + jsonQuote(s.activeId) +
           ",\"device\":" + jsonQuote(s.deviceName) +
           ",\"type\":" + jsonQuote(s.deviceType) +
           ",\"track\":" + jsonQuote(s.trackUri) +
           ",\"title\":" + jsonQuote(s.title) +
           ",\"artist\":" + jsonQuote(s.artist) +
           ",\"image\":" + jsonQuote(s.imageUrl) +
           ",\"duration_ms\":" + std::to_string(s.durationMs) +
           ",\"position_ms\":" + std::to_string(s.positionMs) +
           ",\"playing\":" + (s.playing ? "true" : "false") +
           ",\"volume\":" + std::to_string(s.volume) +
           ",\"devices\":" + jsonQuote(s.devices) +
           ",\"sample\":" + jsonQuote(sample_) + "}";
}

bool ConnectWatch::command(const std::string &targetId, const std::string &endpoint, int64_t valueMs) {
    if (targetId.empty()) return false;
    std::string body = "{\"command\":{\"endpoint\":" + jsonQuote(endpoint);
    if (valueMs >= 0) body += ",\"value\":" + std::to_string(valueMs);
    body += "}}";
    ApiResult r = api_->connect_state("POST", "player/command/from/" + hobsId_ + "/to/" + targetId,
                                      body, "");
    return r.ok();
}

bool ConnectWatch::transfer(const std::string &targetId) {
    ConnectState s = snapshot();
    if (s.activeId.empty() || s.activeId == targetId) return false;
    ApiResult r = api_->connect_state("POST", "connect/transfer/from/" + s.activeId + "/to/" + targetId,
                                      "{\"transfer_options\":{\"restore_paused\":\"restore\"}}", "");
    return r.ok();
}

void ConnectWatch::inject(ConnectState s) {
    std::lock_guard<std::mutex> g(mutex_);
    s.valid = true;
    s.receivedAtUs = nowUs();
    view_.freeze(s);
}

void ConnectWatch::release() {
    std::lock_guard<std::mutex> g(mutex_);
    view_.thaw();
}
