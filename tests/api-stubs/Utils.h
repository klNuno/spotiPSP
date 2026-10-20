#pragma once
#include <cstdint>
#include <string>
#include <vector>
using Headers = std::vector<std::string>;
int download(const char *, uint8_t **, const char * = "GET", std::string = "", Headers = {}, long * = nullptr);
int spclient_get(const char *, const std::string &, uint8_t **, long *, const char *, const std::string *, const char *);
