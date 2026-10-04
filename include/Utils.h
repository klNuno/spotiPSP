#pragma once
#include "Platform.h"
#include <string>
#include <vector>
using Headers = std::vector<std::string>;
bool start_pthread(void *(*fn)(void *), void *arg, size_t stack_size);
void curl_apply_tls(void *handle);
void curl_record_result(void *handle, int result, const char *operation);
std::string httpFailureMessage();
int download(const char *url, uint8_t **out, const char *method = "GET",
             std::string body = "", Headers headers = {}, long *status = nullptr);
int spclient_get(const char *url, const std::string &bearer, uint8_t **out,
    long *status = nullptr, const char *accept = nullptr,
    const std::string *body = nullptr, const char *contentType = nullptr);
int image_get(const char *url, uint8_t **out);
bool init_network();
void logLine(const char *format, ...);
void spotipsp_diagnostic(const char *stage);
#ifdef SPOTIPSP_DEVKIT
struct HttpProfile { uint64_t requests=0,connections=0,totalUs=0; };
HttpProfile httpProfile();
#endif
