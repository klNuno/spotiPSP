#pragma once
#include "Platform.h"
#include <functional>
#include <string>
#include <vector>
using Headers = std::vector<std::string>;
bool start_pthread(void *(*fn)(void *), void *arg, size_t stack_size);
void curl_apply_tls(void *handle);
// Reads the root certificates before the first connection needs them.
void warm_tls();
void curl_record_result(void *handle, int result, const char *operation);
std::string httpFailureMessage();
int download(const char *url, uint8_t **out, const char *method = "GET",
             std::string body = "", Headers headers = {}, long *status = nullptr);
// The seconds that Spotify asked this thread to wait in the last answer that
// download() got (429 or 503), 0 if none.
int retryAfter();
// Where an address leads, asked for without going there. "" on any failure.
std::string redirect_of(const char *url);
// The last certificate refused was so for its dates only, or the PSP lives before 2026.
bool clockWrong();
int spclient_get(const char *url, const std::string &bearer, uint8_t **out,
    long *status = nullptr, const char *accept = nullptr,
    const std::string *body = nullptr, const char *contentType = nullptr);
int image_get(const char *url, uint8_t **out);
// Joins the Wi-Fi unless it already has it: the saved connection that worked
// last, then the others, within 45 s (30 with only one).
// `again`: leaves it first, for a connection through which nothing comes.
bool init_network(bool again = false);
// The console's own window to choose a network, or to add one: `window` shows
// it. False if it could not be: the Wi-Fi is being joined at this moment.
bool chooseWifi(const std::function<bool()> &window);
// Why the last init_network() failed.
enum class WifiProblem { None, SwitchOff, NoProfile, NotJoined };
WifiProblem wifiProblem();
// The name of the network it is on, "" when none.
std::string wifiName();
// What the firmware said of the Wi-Fi since the last call, in the log.
void logWifi();
// Signal, memory of the stack and processor time, for the log.
std::string wifiReport();
// Percent of the processor each thread took since the last call, by priority.
std::string threadReport();
// The PSP's own "WLAN Power Save" setting.
bool wifiSaving();
bool network_up();
void logLine(const char *format, ...);
// Writes buffered log lines now; called before exit.
void logFlush();
void spotipsp_diagnostic(const char *stage);
void spotipsp_decode_sample(uint32_t micros, uint32_t bytes);
struct DecodeStats { uint32_t micros=0, bytes=0; };
// Decoder time and PCM bytes since the previous call.
DecodeStats takeDecodeStats();
#ifdef SPOTIPSP_DEVKIT
// The first line of a file next to the program, "" without it.
std::string flagLine(const char *name);
// server.flag: the address of an invented Spotify, asked for every host.
std::string served(const char *url);
struct HttpProfile { uint64_t requests=0,connections=0,totalUs=0; };
HttpProfile httpProfile();
#endif
