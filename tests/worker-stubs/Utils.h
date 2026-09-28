#pragma once
#include <cstddef>
bool start_pthread(void *(*fn)(void *), void *arg, std::size_t stack);
