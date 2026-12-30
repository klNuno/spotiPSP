#include "PairingProtocol.h"
#include "Config.h"
#include <cJSON.h>
#include <algorithm>
#include <cstring>
#include <mbedtls/base64.h>
#include <stdexcept>

namespace {
using Bytes = std::vector<uint8_t>;

Bytes unbase64(const std::string& value, size_t maximum) {
    if (value.empty() || value.size() > maximum * 2) throw std::invalid_argument("base64 size");
    size_t size = 0;
    int rc = mbedtls_base64_decode(nullptr, 0, &size,
        reinterpret_cast<const unsigned char*>(value.data()), value.size());
    if (rc != MBEDTLS_ERR_BASE64_BUFFER_TOO_SMALL || !size || size > maximum)
        throw std::invalid_argument("base64 format");
    Bytes result(size);
    if (mbedtls_base64_decode(result.data(), size, &size,
            reinterpret_cast<const unsigned char*>(value.data()), value.size()) != 0)
        throw std::invalid_argument("base64 format");
    result.resize(size);
    return result;
}

int hex(char value) {
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    throw std::invalid_argument("form escape");
}

std::string unescape(const std::string& value) {
    std::string result;
    for (size_t i = 0; i < value.size(); ++i) {
        char c = value[i];
        if (c == '%') {
            if (i + 2 >= value.size()) throw std::invalid_argument("form escape");
            c = char((hex(value[i + 1]) << 4) | hex(value[i + 2]));
            i += 2;
        } else if (c == '+') c = ' ';
        if (!c) throw std::invalid_argument("form null");
        result += c;
    }
    return result;
}

void form(const std::string& text, std::map<std::string, std::string>& result) {
    if (text.size() > 16384) throw std::invalid_argument("form size");
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('&', start);
        if (end == std::string::npos) end = text.size();
        auto item = text.substr(start, end - start);
        size_t equals = item.find('=');
        if (equals == std::string::npos) throw std::invalid_argument("form field");
        auto key = unescape(item.substr(0, equals));
        if (key.empty() || key.size() > 64 || result.size() >= 32 || result.count(key))
            throw std::invalid_argument("form field");
        result.emplace(key, unescape(item.substr(equals + 1)));
        start = end + 1;
    }
}

std::string jsonText(cJSON* root) {
    char* text = cJSON_PrintUnformatted(root);
    if (!text) { cJSON_Delete(root); throw std::bad_alloc(); }
    std::string result(text);
    free(text);
    cJSON_Delete(root);
    return result;
}

void validate(const std::string& username, const Bytes& data, int type) {
    if (username.empty() || username.size() >= sizeof(LoginCredentials{}.username) ||
        data.empty() || data.size() > sizeof(LoginCredentials{}.auth_data.bytes) ||
        type < 0 || type > 4)
        throw std::invalid_argument("credential format");
}

uint32_t integer(const Bytes& bytes, size_t& position) {
    if (position >= bytes.size()) throw std::invalid_argument("blob integer");
    uint32_t low = bytes[position++];
    if (!(low & 0x80)) return low;
    if (position >= bytes.size()) throw std::invalid_argument("blob integer");
    uint32_t high = bytes[position++];
    if (high & 0x80) throw std::invalid_argument("blob integer");
    return (low & 0x7f) | (high << 7);
}

void skip(const Bytes& bytes, size_t& position, size_t count) {
    if (position > bytes.size() || count > bytes.size() - position)
        throw std::invalid_argument("blob bounds");
    position += count;
}
}

PairingProtocol::PairingProtocol(std::string id, std::string name)
    : deviceId(std::move(id)), deviceName(std::move(name)) {
    crypto.dhInit();
}

std::shared_ptr<LoginBlob> PairingProtocol::stored(const std::string& json) {
    if (json.size() > 8192) return nullptr;
    cJSON* root = cJSON_Parse(json.c_str());
    if (!root) return nullptr;
    std::shared_ptr<LoginBlob> blob;
    try {
        auto user = cJSON_GetObjectItemCaseSensitive(root, "username");
        auto data = cJSON_GetObjectItemCaseSensitive(root, "authData");
        auto type = cJSON_GetObjectItemCaseSensitive(root, "authType");
        if (!cJSON_IsString(user) || !cJSON_IsString(data) || !cJSON_IsNumber(type) ||
            type->valuedouble != type->valueint) throw std::invalid_argument("credential format");
        auto decoded = unbase64(data->valuestring, 512);
        validate(user->valuestring, decoded, type->valueint);
        blob = std::make_shared<LoginBlob>();
        blob->username = user->valuestring;
        blob->authData = std::move(decoded);
        blob->authType = type->valueint;
    } catch (const std::exception&) { blob.reset(); }
    cJSON_Delete(root);
    return blob;
}

std::shared_ptr<LoginBlob> PairingProtocol::decode(const std::map<std::string, std::string>& fields) {
    auto user = fields.at("userName");
    if (user.empty() || user.size() >= sizeof(LoginCredentials{}.username))
        throw std::invalid_argument("username size");
    auto peer = unbase64(fields.at("clientKey"), Crypto::DhSize);
    peer.insert(peer.begin(), Crypto::DhSize - peer.size(), 0);
    Bytes minimum(Crypto::DhSize, 0); minimum.back() = 1;
    Bytes maximum(Crypto::DhPrime, Crypto::DhPrime + Crypto::DhSize); --maximum.back();
    if (!(minimum < peer && peer < maximum)) throw std::invalid_argument("public key range");
    auto wire = unbase64(fields.at("blob"), 8192);
    if (wire.size() <= 36) throw std::invalid_argument("encrypted blob size");
    auto shared = crypto.dhCalculateShared(peer);
    shared.erase(shared.begin(), std::find_if(shared.begin(), shared.end(), [](uint8_t byte) { return byte != 0; }));
    crypto.sha1Init(); crypto.sha1Update(shared);
    auto base = crypto.sha1FinalBytes(); base.resize(16);
    auto checksum = crypto.sha1HMAC(base, Bytes{'c','h','e','c','k','s','u','m'});
    auto encryption = crypto.sha1HMAC(base, Bytes{'e','n','c','r','y','p','t','i','o','n'});
    encryption.resize(16);
    Bytes cipher(wire.begin() + 16, wire.end() - 20);
    auto actual = crypto.sha1HMAC(checksum, cipher);
    unsigned difference = 0;
    for (size_t i = 0; i < 20; ++i) difference |= actual[i] ^ wire[wire.size() - 20 + i];
    if (difference) throw std::invalid_argument("blob checksum");
    Bytes iv(wire.begin(), wire.begin() + 16);
    crypto.aesCTRXcrypt(encryption, iv, cipher.data(), cipher.size());
    auto plain = unbase64(std::string(cipher.begin(), cipher.end()), 4096);
    if (plain.size() < 16 || plain.size() % 16) throw std::invalid_argument("secondary blob size");
    crypto.sha1Init(); crypto.sha1Update(deviceId);
    auto secret = crypto.sha1FinalBytes();
    auto baseKey = crypto.pbkdf2HmacSha1(secret, Bytes(user.begin(), user.end()), 256, 20);
    crypto.sha1Init(); crypto.sha1Update(baseKey);
    auto key = crypto.sha1FinalBytes();
    key.insert(key.end(), {0, 0, 0, 20});
    crypto.aesECBdecrypt(key, plain);
    for (size_t i = plain.size(); i > 16; --i) plain[i - 1] ^= plain[i - 17];
    size_t position = 1;
    size_t ignored = integer(plain, position);
    skip(plain, position, ignored);
    skip(plain, position, 1);
    auto type = integer(plain, position);
    skip(plain, position, 1);
    auto length = integer(plain, position);
    if (length > 512) throw std::invalid_argument("credential size");
    size_t start = position;
    skip(plain, position, length);
    Bytes auth(plain.begin() + start, plain.begin() + position);
    validate(user, auth, type);
    auto blob = std::make_shared<LoginBlob>();
    blob->username = std::move(user);
    blob->authData = std::move(auth);
    blob->authType = type;
    return blob;
}

PairingReply PairingProtocol::handle(const std::string& method, const std::string& target,
                                    const std::string& body) {
    PairingReply result;
    result.body = "{\"status\":102,\"spotifyError\":1,\"statusString\":\"ERROR-BAD-REQUEST\"}";
    try {
        auto query = target.find('?');
        if (target.substr(0, query) != "/spotify_info") { result.status = 404; return result; }
        std::map<std::string, std::string> fields;
        if (query != std::string::npos) form(target.substr(query + 1), fields);
        if (method == "GET" && fields.at("action") == "getInfo" && body.empty()) {
            cJSON* info = cJSON_CreateObject();
            if (!info) throw std::bad_alloc();
            cJSON_AddNumberToObject(info, "status", 101);
            cJSON_AddNumberToObject(info, "spotifyError", 0);
            for (auto field : std::map<std::string, std::string>{
                {"statusString","OK"}, {"version","2.9.0"}, {"libraryVersion","spotiPSP"},
                {"accountReq","PREMIUM"}, {"brandDisplayName","spotiPSP"},
                {"modelDisplayName","PlayStation Portable"}, {"voiceSupport","NO"},
                {"availability",""}, {"tokenType","default"}, {"groupStatus","NONE"},
                {"resolverVersion","1"}, {"scope","streaming"}, {"clientID",CLIENT_ID_ANDROID},
                {"activeUser",""}, {"deviceID",deviceId}, {"remoteName",deviceName},
                {"publicKey",crypto.base64Encode(crypto.publicKey)}, {"deviceType","SPEAKER"}})
                cJSON_AddStringToObject(info, field.first.c_str(), field.second.c_str());
            cJSON_AddNumberToObject(info, "productID", 0);
            cJSON_AddNumberToObject(info, "supported_capabilities", 1);
            cJSON_AddArrayToObject(info, "supported_drm_media_formats");
            cJSON_AddArrayToObject(info, "aliases");
            result.status = 200;
            result.body = jsonText(info);
        } else if (method == "POST") {
            std::map<std::string, std::string> posted;
            form(body, posted);
            for(auto &field : posted){
                if(fields.count(field.first)){
                    if(field.first=="action"&&fields.at(field.first)==field.second)continue;
                    throw std::invalid_argument("duplicate form field");
                }
                fields.emplace(field);
            }
            if (fields.at("action") != "addUser") return result;
            result.credentials = decode(fields);
            result.status = 200;
            result.body = "{\"status\":101,\"spotifyError\":0,\"statusString\":\"OK\"}";
        }
    } catch (const std::exception&) {
        result.credentials.reset();
    }
    return result;
}

std::vector<uint8_t> pairingAnnouncement(const std::string& id, const std::string& name,
                                       uint16_t port, const uint8_t ip[4], uint32_t ttl) {
    const std::string service = "_spotify-connect._tcp.local";
    const std::string instance = name + "-" + id.substr(0, 8) + "." + service;
    const std::string host = "spotipsp-" + id.substr(0, 8) + ".local";
    Bytes packet;
    auto u16 = [&](uint16_t v) { packet.push_back(v >> 8); packet.push_back(v & 255); };
    auto u32 = [&](uint32_t v) { u16(v >> 16); u16(v & 65535); };
    auto dnsName = [&](const std::string& value) {
        size_t start = 0;
        while (start < value.size()) {
            size_t end = value.find('.', start);
            if (end == std::string::npos) end = value.size();
            if (end - start > 63) throw std::invalid_argument("DNS label size");
            packet.push_back(end - start);
            packet.insert(packet.end(), value.begin() + start, value.begin() + end);
            start = end + 1;
        }
        packet.push_back(0);
    };
    auto record = [&](const std::string& owner, int type, int klass) {
        dnsName(owner); u16(type); u16(klass); u32(ttl);
        size_t length = packet.size(); u16(0); return length;
    };
    auto endRecord = [&](size_t length) {
        size_t size = packet.size() - length - 2;
        packet[length] = size >> 8; packet[length + 1] = size & 255;
    };
    u16(0); u16(0x8400); u16(0); u16(4); u16(0); u16(0);
    auto length = record(service, 12, 1); dnsName(instance); endRecord(length);
    length = record(instance, 33, 0x8001); u16(0); u16(0); u16(port); dnsName(host); endRecord(length);
    length = record(instance, 16, 0x8001);
    for (std::string field : {"VERSION=1.0", "CPath=/spotify_info", "Stack=SP"}) {
        packet.push_back(field.size()); packet.insert(packet.end(), field.begin(), field.end());
    }
    endRecord(length);
    record(host, 1, 0x8001); packet[packet.size() - 1] = 4;
    packet.insert(packet.end(), ip, ip + 4);
    return packet;
}
