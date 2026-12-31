// SPDX-License-Identifier: GPL-3.0-or-later
#include <infiltratr/file_providers_v1.h>

namespace {
// Only the test record belongs to this sample. Never claim a real MP3 file.
constexpr char signature[] = "sample-audio-mp3\n";
constexpr size_t prefix = sizeof signature - 1;

int32_t probe(const InfiltratrFileSourceV1 *source)
{
    if (!source || !source->read_at) return INFILTRATR_FILE_INVALID;
    if (source->size_bytes != prefix + 2) return INFILTRATR_FILE_NO_MATCH;
    char bytes[prefix];
    const auto status = source->read_at(source->context, 0, bytes, prefix);
    if (status != INFILTRATR_FILE_OK) return status;
    for (size_t i = 0; i < prefix; ++i)
        if (bytes[i] != signature[i]) return INFILTRATR_FILE_NO_MATCH;
    return INFILTRATR_FILE_OK;
}

// A bounded pool keeps each open independent without a runtime allocator.
struct Reader {
    bool busy;
    uint8_t data[2];
    unsigned position;
};
Reader readers[8]{};

void close_reader(void *handle)
{
    if (handle) __atomic_clear(&static_cast<Reader *>(handle)->busy, __ATOMIC_RELEASE);
}

int32_t open_reader(const InfiltratrFileSourceV1 *source, void **out, InfiltratrAudioInfoV1 *info)
{
    if (!out) return INFILTRATR_FILE_INVALID;
    *out = nullptr;
    if (!info) return INFILTRATR_FILE_INVALID;
    const auto status = probe(source);
    if (status != INFILTRATR_FILE_OK) return status;
    uint8_t data[2];
    const auto result = source->read_at(source->context, prefix, data, sizeof data);
    if (result != INFILTRATR_FILE_OK) return result;
    for (auto &reader : readers) {
        if (__atomic_test_and_set(&reader.busy, __ATOMIC_ACQUIRE)) continue;
        reader.data[0] = data[0];
        reader.data[1] = data[1];
        reader.position = 0;
        *info = {8000, 1, 8, 2};
        *out = &reader;
        return INFILTRATR_FILE_OK;
    }
    return INFILTRATR_FILE_LIMIT;
}

int32_t read_audio(void *handle, int32_t *samples, size_t capacity,
                   size_t *frames_read, uint64_t *start_us)
{
    if (!frames_read) return INFILTRATR_FILE_INVALID;
    *frames_read = 0;
    if (!handle || !samples || !capacity || !start_us) return INFILTRATR_FILE_INVALID;
    auto &r = *static_cast<Reader *>(handle);
    if (r.position == 2) return INFILTRATR_FILE_END;
    *start_us = r.position * 125u;
    while (*frames_read < capacity && r.position < 2) {
        const int32_t value = static_cast<int32_t>(r.data[r.position++]) - 128;
        samples[(*frames_read)++] = value * 16777216;
    }
    return INFILTRATR_FILE_OK;
}

constexpr InfiltratrAudioProviderV1 make_table()
{
    InfiltratrAudioProviderV1 api{};
    api.struct_size = sizeof api;
    api.abi_version = INFILTRATR_AUDIO_PROVIDER_ABI;
    api.id = "sample-audio-mp3";
    api.name = "MP3 sample";
    api.extensions = "";
    api.probe = probe;
    api.open = open_reader;
    api.read_audio = read_audio;
    api.close = close_reader;
    return api;
}
constexpr auto table = make_table();
} // namespace

extern "C" __attribute__((visibility("default")))
const InfiltratrAudioProviderV1 *infiltratr_audio_provider_v1(void)
{
    return &table;
}
