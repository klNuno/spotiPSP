#include "Catalog.h"
#include "Proto.h"
#include <cJSON.h>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {

const char *IMAGE_BASE = "https://i.scdn.co/image/";
// Rows show 48 px art: the smallest source at least this wide.
const int ROW_IMAGE_MIN = 60;
const int HEADER_IMAGE_MIN = 300;

// ---------------------------------------------------------------- protobuf

// Inner cover_group { image=1 { file_id=1, size=2 } }: the default size (0,
// about 300 px), else the first image.
std::string coverFromGroupBody(const PbField &group) {
    PbField best{nullptr, 0};
    pbForEach(group, [&](int field, int wt, uint64_t, PbField img) {
        if (field != 1 || wt != 2) return true;
        PbField id{nullptr, 0};
        uint64_t size = 0;
        bool hasSize = false;
        pbForEach(img, [&](int f, int w, uint64_t v, PbField b) {
            if (f == 1 && w == 2 && !id.first) id = b;
            else if (f == 2 && w == 0 && !hasSize) { size = v; hasSize = true; }
        });
        if (!id.first) return true;
        bool isDefault = size == 0;
        if (!best.second || isDefault) best = id;
        return !isDefault;
    });
    return best.second ? IMAGE_BASE + bytes_to_hex(best.first, best.second) : std::string();
}

std::string coverFromGroup(const PbField &msg) {
    PbField group{nullptr, 0};
    pbForEach(msg, [&](int field, int wt, uint64_t, PbField b) {
        if (field == 17 && wt == 2) { group = b; return false; }
        return true;
    });
    return group.first ? coverFromGroupBody(group) : std::string();
}

// { gid=1, name=2 } of an artist or album.
Link linkOf(const PbField &msg, const char *prefix) {
    Link l;
    PbField gid{nullptr, 0}, name{nullptr, 0};
    pbForEach(msg, [&](int field, int wt, uint64_t, PbField b) {
        if (field == 1 && wt == 2 && !gid.first) gid = b;
        else if (field == 2 && wt == 2 && !name.first) name = b;
        return !gid.first || !name.first;
    });
    if (gid.first) {
        std::string id = gid_to_base62(gid.first, gid.second);
        if (!id.empty()) {
            l.uri.reserve(strlen(prefix) + id.size());
            l.uri.append(prefix);
            l.uri.append(id);
        }
    }
    if (name.first) l.name.assign(reinterpret_cast<const char*>(name.first), name.second);
    return l;
}

TrackMeta parseTrackMetaField(const PbField &all) {
    TrackMeta m;
    bool hasName = false, hasAlbum = false, hasDuration = false;
    pbForEach(all, [&](int field, int wt, uint64_t v, PbField b) {
        if (field == 2 && wt == 2 && !hasName) {
            m.name.assign(reinterpret_cast<const char*>(b.first), b.second);
            hasName = true;
        } else if (field == 3 && wt == 2 && !hasAlbum) {
            m.albumLink = linkOf(b, "spotify:album:");
            m.album = m.albumLink.name;
            m.coverUrl = coverFromGroup(b);
            hasAlbum = true;
        } else if (field == 4 && wt == 2) {
            Link l = linkOf(b, "spotify:artist:");
            if (!l.name.empty()) {
                if (!m.artist.empty()) m.artist += ", ";
                m.artist += l.name;
                m.artists.push_back(std::move(l));
            }
        } else if (field == 7 && wt == 0 && !hasDuration) {
            m.durationMs = pbZigzag(v);
            hasDuration = true;
        }
    });
    return m;
}

// ---------------------------------------------------------------- JSON

// Dotted path of object keys: "data.searchV2.tracksV2", without heap allocs.
cJSON *jget(cJSON *o, const char *path) {
    if (!o || !path) return nullptr;
    const char *dot = strchr(path, '.');
    if (!dot) return cJSON_GetObjectItemCaseSensitive(o, path);
    const char *s = path;
    while (o != nullptr) {
        dot = strchr(s, '.');
        if (!dot) return cJSON_GetObjectItemCaseSensitive(o, s);
        size_t len = static_cast<size_t>(dot - s);
        if (len < 64) {
            char key[64];
            memcpy(key, s, len);
            key[len] = '\0';
            o = cJSON_GetObjectItemCaseSensitive(o, key);
        } else {
            o = cJSON_GetObjectItemCaseSensitive(o, std::string(s, len).c_str());
        }
        s = dot + 1;
    }
    return o;
}

const char *jstrPtr(cJSON *o, const char *path) {
    cJSON *v = jget(o, path);
    return cJSON_IsString(v) && v->valuestring ? v->valuestring : nullptr;
}

std::string jstr(cJSON *o, const char *path) {
    const char *s = jstrPtr(o, path);
    return s ? std::string(s) : std::string();
}

// Numbers, and the counts Spotify sends as strings ("playcount").
int64_t jnum(cJSON *o, const char *path) {
    cJSON *v = jget(o, path);
    if (cJSON_IsNumber(v)) return static_cast<int64_t>(v->valuedouble);
    if (cJSON_IsString(v) && v->valuestring) return strtoll(v->valuestring, nullptr, 10);
    return 0;
}

// sources: [{url, width, height}]. The smallest one at least `want` wide, else
// the largest. Some lists leave the sizes out; their 64 px album cover is
// recognised by its URL.
std::string pickImage(cJSON *sources, int want) {
    if (!cJSON_IsArray(sources)) return std::string();
    const char *best = nullptr, *largest = nullptr, *small = nullptr, *any = nullptr;
    int bestW = 0, largestW = 0;
    cJSON *s = nullptr;
    cJSON_ArrayForEach(s, sources) {
        const char *url = jstrPtr(s, "url");
        if (!url || !*url) continue;
        if (!any) any = url;
        int w = static_cast<int>(jnum(s, "width"));
        if (w >= want && (bestW == 0 || w < bestW)) {
            best = url;
            bestW = w;
        }
        if (w > largestW) {
            largest = url;
            largestW = w;
        }
        if (w == 0 && want <= 64 && strstr(url, "ab67616d00004851") != nullptr) small = url;
    }
    if (best) return best;
    if (small) return small;
    return largest ? largest : (any ? any : std::string());
}

// {items: [{uri, profile: {name}}]}
std::vector<Link> readArtists(cJSON *artists) {
    std::vector<Link> out;
    cJSON *items = cJSON_GetObjectItemCaseSensitive(artists, "items");
    if (!cJSON_IsArray(items)) return out;
    cJSON *a = nullptr;
    cJSON_ArrayForEach(a, items) {
        Link l{jstr(a, "uri"), jstr(a, "profile.name")};
        if (!l.name.empty()) out.push_back(std::move(l));
    }
    return out;
}

std::string joinNames(const std::vector<Link> &links) {
    std::string out;
    for (size_t i = 0; i < links.size() && i < 3; i++) {
        if (i) out += ", ";
        out += links[i].name;
    }
    return out;
}

const char *releaseType(const char *t) {
    if (!t) return "Album";
    if (strcmp(t, "SINGLE") == 0) return "Single";
    if (strcmp(t, "EP") == 0) return "EP";
    if (strcmp(t, "COMPILATION") == 0) return "Compilation";
    return "Album";
}

CatalogItem trackItem(cJSON *t) {
    CatalogItem it;
    it.kind = CatalogItem::TRACK;
    it.uri = jstr(t, "uri");
    it.name = jstr(t, "name");
    it.metadataReady = !it.name.empty();
    it.durationMs = static_cast<int>(jnum(t, "duration.totalMilliseconds"));
    it.artists = readArtists(cJSON_GetObjectItemCaseSensitive(t, "artists"));
    cJSON *album = cJSON_GetObjectItemCaseSensitive(t, "albumOfTrack");
    it.album.uri = jstr(album, "uri");
    it.album.name = jstr(album, "name");
    it.imageUrl = pickImage(jget(album, "coverArt.sources"), ROW_IMAGE_MIN);
    it.playable = !cJSON_IsFalse(jget(t, "playability.playable"));
    it.subtitle = joinNames(it.artists);
    return it;
}

CatalogItem artistItem(cJSON *a) {
    CatalogItem it;
    it.kind = CatalogItem::ARTIST;
    it.uri = jstr(a, "uri");
    it.name = jstr(a, "profile.name");
    it.imageUrl = pickImage(jget(a, "visuals.avatarImage.sources"), ROW_IMAGE_MIN);
    it.subtitle = "Artist";
    return it;
}

// An album of search results ("Daft Punk, 2001") or of an artist page
// ("Album, 2001"; "The Weeknd, 2016" for an appearance).
CatalogItem albumItem(cJSON *a, bool byArtist) {
    CatalogItem it;
    it.kind = CatalogItem::ALBUM;
    it.uri = jstr(a, "uri");
    it.name = jstr(a, "name");
    it.artists = readArtists(cJSON_GetObjectItemCaseSensitive(a, "artists"));
    it.imageUrl = pickImage(jget(a, "coverArt.sources"), ROW_IMAGE_MIN);
    int64_t year = jnum(a, "date.year");
    std::string first = byArtist && !it.artists.empty() ? joinNames(it.artists)
                                                        : std::string(releaseType(jstrPtr(a, "type")));
    it.subtitle = year > 0 ? first + ", " + std::to_string(year) : std::move(first);
    return it;
}

CatalogItem playlistItem(cJSON *p) {
    CatalogItem it;
    it.kind = CatalogItem::PLAYLIST;
    it.uri = jstr(p, "uri");
    it.name = jstr(p, "name");
    cJSON *imgItems = jget(p, "images.items");
    cJSON *first = cJSON_IsArray(imgItems) ? imgItems->child : nullptr;
    it.imageUrl = pickImage(cJSON_GetObjectItemCaseSensitive(first, "sources"), ROW_IMAGE_MIN);
    const char *owner = jstrPtr(p, "ownerV2.data.name");
    it.subtitle = (!owner || !*owner) ? std::string("Playlist") : std::string("By ") + owner;
    return it;
}

void addItem(ItemList *out, CatalogItem &&it) {
    if (!it.uri.empty() && !it.name.empty()) out->items.push_back(std::move(it));
}

// {totalCount, items: [{releases: {items: [release]}}]}
bool readReleases(cJSON *list, bool byArtist, ItemList *out) {
    cJSON *items = cJSON_GetObjectItemCaseSensitive(list, "items");
    if (!cJSON_IsArray(items)) return false;
    out->total = static_cast<int>(jnum(list, "totalCount"));
    cJSON *el = nullptr;
    cJSON_ArrayForEach(el, items) {
        cJSON *relItems = jget(el, "releases.items");
        cJSON *r = cJSON_IsArray(relItems) ? relItems->child : nullptr;
        if (r != nullptr) addItem(out, albumItem(r, byArtist));
    }
    return true;
}

const char *releasesPath(ArtistSection s) {
    switch (s) {
        case AS_ALBUMS: return "data.artistUnion.discography.albums";
        case AS_SINGLES: return "data.artistUnion.discography.singles";
        case AS_COMPILATIONS: return "data.artistUnion.discography.compilations";
        case AS_APPEARS_ON: return "data.artistUnion.relatedContent.appearsOn";
        default: return nullptr;
    }
}

}  // namespace

// BatchedExtensionResponse: extended_metadata=2 { extension_data=3 {
// header=1, entity_uri=2, extension_data=3 (Any) { value=2 } } }.
std::map<std::string, std::string> parseExtendedEntities(const std::string &body) {
    std::map<std::string, std::string> out;
    const uint8_t *data = reinterpret_cast<const uint8_t*>(body.data());
    pbForEach(data, data + body.size(), [&](int f1, int w1, uint64_t, PbField arr) {
        if (f1 != 2 || w1 != 2) return;
        pbForEach(arr, [&](int f2, int w2, uint64_t, PbField d) {
            if (f2 != 3 || w2 != 2) return;
            PbField uri{nullptr, 0}, any{nullptr, 0};
            pbForEach(d, [&](int f3, int w3, uint64_t, PbField b) {
                if (f3 == 2 && w3 == 2 && !uri.first) uri = b;
                else if (f3 == 3 && w3 == 2 && !any.first) any = b;
                return !uri.first || !any.first;
            });
            if (!uri.first || !any.first) return;
            pbForEach(any, [&](int f4, int w4, uint64_t, PbField val) {
                if (f4 == 2 && w4 == 2) {
                    out[pbString(uri)] = pbString(val);
                    return false;
                }
                return true;
            });
        });
    });
    return out;
}

// metadata Track: name=2, album=3 { gid=1, name=2, cover_group=17 },
// artist=4 { gid=1, name=2 }, duration=7 (sint32).
TrackMeta parseTrackMeta(const std::string &msg) {
    return parseTrackMetaField({reinterpret_cast<const uint8_t*>(msg.data()), msg.size()});
}

void parseExtendedMetadata(const std::string &body, std::map<std::string, TrackMeta> *out) {
    const uint8_t *data = reinterpret_cast<const uint8_t*>(body.data());
    pbForEach(data, data + body.size(), [&](int f1, int w1, uint64_t, PbField arr) {
        if (f1 != 2 || w1 != 2) return;
        pbForEach(arr, [&](int f2, int w2, uint64_t, PbField d) {
            if (f2 != 3 || w2 != 2) return;
            PbField uri{nullptr, 0}, any{nullptr, 0};
            pbForEach(d, [&](int f3, int w3, uint64_t, PbField b) {
                if (f3 == 2 && w3 == 2 && !uri.first) uri = b;
                else if (f3 == 3 && w3 == 2 && !any.first) any = b;
                return !uri.first || !any.first;
            });
            if (!uri.first || !any.first) return;
            pbForEach(any, [&](int f4, int w4, uint64_t, PbField val) {
                if (f4 == 2 && w4 == 2) {
                    (*out)[pbString(uri)] = parseTrackMetaField(val);
                    return false;
                }
                return true;
            });
        });
    });
}

// metadata Album: name=2, artist=3 { gid=1, name=2 }, type=4 (1 album,
// 2 single, 3 compilation, 4 EP), date=6 { year=1 (sint32) },
// disc=11 { track=3 { gid=1 } }, cover_group=17.
bool parseAlbumMeta(const std::string &msg, AlbumMeta *out) {
    static const char *kTypes[] = {"Album", "Album", "Single", "Compilation", "EP"};
    bool hasName = false, hasType = false, hasDate = false, hasCover = false;
    uint64_t type = 0;
    const uint8_t *data = reinterpret_cast<const uint8_t*>(msg.data());
    pbForEach(data, data + msg.size(), [&](int field, int wt, uint64_t v, PbField b) {
        if (field == 2 && wt == 2 && !hasName) {
            out->name.assign(reinterpret_cast<const char*>(b.first), b.second);
            hasName = true;
        } else if (field == 3 && wt == 2) {
            Link l = linkOf(b, "spotify:artist:");
            if (!l.name.empty()) out->artists.push_back(std::move(l));
        } else if (field == 4 && wt == 0 && !hasType) {
            type = v;
            hasType = true;
        } else if (field == 6 && wt == 2 && !hasDate) {
            hasDate = true;
            pbForEach(b, [&](int f, int w, uint64_t y, PbField) {
                if (f == 1 && w == 0) { out->year = pbZigzag(y); return false; }
                return true;
            });
        } else if (field == 11 && wt == 2) {
            pbForEach(b, [&](int f, int w, uint64_t, PbField t) {
                if (f != 3 || w != 2) return;
                pbForEach(t, [&](int tf, int tw, uint64_t, PbField gid) {
                    if (tf == 1 && tw == 2) {
                        std::string id = gid_to_base62(gid.first, gid.second);
                        if (!id.empty()) out->trackUris.push_back("spotify:track:" + id);
                        return false;
                    }
                    return true;
                });
            });
        } else if (field == 17 && wt == 2 && !hasCover) {
            out->coverUrl = coverFromGroupBody(b);
            hasCover = true;
        }
    });
    if (!hasName) {
        *out = AlbumMeta();
        return false;
    }
    out->type = type < 5 ? kTypes[type] : "Album";
    return true;
}

// Read by its addresses: "uri":"spotify:playlist:...", then, before the next
// one, "lastPlayedTime" in milliseconds, as a number or as text.
std::vector<Played> parseRecentlyPlayed(const std::string &json) {
    std::vector<Played> out;
    static const char kUri[] = "\"uri\"", kTime[] = "\"lastPlayedTime\"";
    for (size_t at = json.find(kUri); at != std::string::npos;) {
        size_t next = json.find(kUri, at + 1), from = json.find('"', at + sizeof(kUri) - 1);
        size_t to = from == std::string::npos ? from : json.find('"', from + 1);
        if (to == std::string::npos) break;
        Played p;
        p.uri = json.substr(from + 1, to - from - 1);
        bool user = p.uri.compare(0, 13, "spotify:user:") == 0;
        if (user && p.uri.size() > 11 && p.uri.compare(p.uri.size() - 11, 11, ":collection") == 0) p.uri = "spotify:collection:tracks";
        // Eight of them are kept in the settings: nothing long, nothing to escape.
        bool plain = p.uri.size() <= 64 && std::all_of(p.uri.begin(), p.uri.end(), [](unsigned char c) { return isalnum(c) || c == ':'; });
        size_t time = json.find(kTime, to);
        if (time != std::string::npos && time < next) {
            time = json.find_first_of("0123456789", time + sizeof(kTime) - 1);
            if (time != std::string::npos) p.at = static_cast<uint32_t>(strtoull(json.c_str() + time, nullptr, 10) / 1000);
        }
        for (const char *kind : {"spotify:playlist:", "spotify:album:", "spotify:artist:", "spotify:collection:tracks"}) {
            if (plain && p.uri.compare(0, strlen(kind), kind) == 0) { out.push_back(p); break; }
        }
        at = next;
    }
    return out;
}

std::vector<Played> mergePlayed(std::vector<Played> a, const std::vector<Played> &b, size_t most) {
    a.insert(a.end(), b.begin(), b.end());
    std::stable_sort(a.begin(), a.end(), [](const Played &x, const Played &y) { return x.at > y.at; });
    std::vector<Played> out;
    for (auto &p : a) {
        if (out.size() >= most) break;
        if (std::none_of(out.begin(), out.end(), [&](const Played &o) { return o.uri == p.uri; })) out.push_back(std::move(p));
    }
    return out;
}

bool parseSearch(SearchKind kind, const std::string &json, ItemList *out) {
    static const char *kPaths[SEARCH_KINDS] = {
        "data.searchV2.tracksV2", "data.searchV2.artists", "data.searchV2.albumsV2",
        "data.searchV2.playlists",
    };
    cJSON *root = cJSON_Parse(json.c_str());
    cJSON *list = jget(root, kPaths[kind]);
    cJSON *items = cJSON_GetObjectItemCaseSensitive(list, "items");
    bool ok = cJSON_IsArray(items);
    if (ok) {
        out->total = static_cast<int>(jnum(list, "totalCount"));
        cJSON *it = nullptr;
        cJSON_ArrayForEach(it, items) {
            switch (kind) {
                case SEARCH_TRACKS: addItem(out, trackItem(jget(it, "item.data"))); break;
                case SEARCH_ARTISTS: addItem(out, artistItem(jget(it, "data"))); break;
                case SEARCH_ALBUMS: addItem(out, albumItem(jget(it, "data"), true)); break;
                default: addItem(out, playlistItem(jget(it, "data"))); break;
            }
        }
    }
    cJSON_Delete(root);
    return ok;
}

// queryArtistOverview: data.artistUnion { uri, profile.name,
// visuals.avatarImage, stats.monthlyListeners, discography { topTracks,
// albums, singles, compilations }, relatedContent { appearsOn, featuringV2,
// relatedArtists } }.
bool parseArtistOverview(const std::string &json, ArtistInfo *out) {
    cJSON *root = cJSON_Parse(json.c_str());
    cJSON *a = jget(root, "data.artistUnion");
    out->name = jstr(a, "profile.name");
    bool ok = !out->name.empty();
    if (ok) {
        out->uri = jstr(a, "uri");
        out->imageUrl = pickImage(jget(a, "visuals.avatarImage.sources"), HEADER_IMAGE_MIN);
        out->monthlyListeners = jnum(a, "stats.monthlyListeners");

        cJSON *top = jget(a, "discography.topTracks.items");
        if (cJSON_IsArray(top)) {
            cJSON *el = nullptr;
            cJSON_ArrayForEach(el, top) {
                cJSON *t = cJSON_GetObjectItemCaseSensitive(el, "track");
                CatalogItem it = trackItem(t);
                int64_t plays = jnum(t, "playcount");
                if (plays > 0) it.subtitle = groupDigits(plays) + " plays";
                addItem(&out->sections[AS_POPULAR], std::move(it));
            }
        }
        out->sections[AS_POPULAR].total = static_cast<int>(out->sections[AS_POPULAR].items.size());

        for (int s = AS_ALBUMS; s <= AS_APPEARS_ON; s++) {
            const char *path = releasesPath(static_cast<ArtistSection>(s));
            readReleases(jget(root, path), s == AS_APPEARS_ON, &out->sections[s]);
        }

        cJSON *pl = jget(a, "relatedContent.featuringV2");
        cJSON *items = cJSON_GetObjectItemCaseSensitive(pl, "items");
        if (cJSON_IsArray(items)) {
            cJSON *el = nullptr;
            cJSON_ArrayForEach(el, items) {
                addItem(&out->sections[AS_PLAYLISTS], playlistItem(jget(el, "data")));
            }
        }
        out->sections[AS_PLAYLISTS].total = static_cast<int>(out->sections[AS_PLAYLISTS].items.size());

        cJSON *rel = jget(a, "relatedContent.relatedArtists.items");
        if (cJSON_IsArray(rel)) {
            cJSON *el = nullptr;
            cJSON_ArrayForEach(el, rel) {
                addItem(&out->sections[AS_RELATED], artistItem(el));
            }
        }
        out->sections[AS_RELATED].total = static_cast<int>(out->sections[AS_RELATED].items.size());
    }
    cJSON_Delete(root);
    return ok;
}

bool parseReleases(ArtistSection section, const std::string &json, ItemList *out) {
    const char *path = releasesPath(section);
    if (path == nullptr) return false;
    cJSON *root = cJSON_Parse(json.c_str());
    bool ok = readReleases(jget(root, path), section == AS_APPEARS_ON, out);
    cJSON_Delete(root);
    return ok;
}

std::string groupDigits(int64_t n) {
    uint64_t u = n < 0 ? static_cast<uint64_t>(-(n + 1)) + 1 : static_cast<uint64_t>(n);
    char buf[32];
    int pos = sizeof(buf);
    int count = 0;
    do {
        if (count && count % 3 == 0) buf[--pos] = ',';
        buf[--pos] = static_cast<char>('0' + (u % 10));
        u /= 10;
        count++;
    } while (u != 0);
    if (n < 0) buf[--pos] = '-';
    return std::string(buf + pos, sizeof(buf) - pos);
}
