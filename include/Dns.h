#pragma once
#include <netinet/in.h>
#include <cstddef>
#include <cstdint>
// The question for the IPv4 address of a name. 0 when it can not be asked for.
size_t dnsQuestion(const char *name, uint16_t id, uint8_t *out, size_t room);
enum class DnsReply { NotOurs, Found, NoSuchName, Failed };
// What a packet from the network answers to that question.
DnsReply dnsReply(const uint8_t *question, size_t asked, const uint8_t *packet, size_t size, in_addr &out);
// The name servers of the connection: how many it has, 2 at most. None yet for
// a moment after the address of the PSP has come.
int nameServers(in_addr out[2]);
// Asks them in turn, 5 s at most in all.
bool askNameServers(const char *name, in_addr &out);
