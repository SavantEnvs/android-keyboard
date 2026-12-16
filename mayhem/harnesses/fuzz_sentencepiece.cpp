// Fuzz the vendored sentencepiece tokenizer: a ModelProto (the tokenizer embedded in imported GGUF
// models) parsed by protobuf-lite, then text encoded/decoded with it.
// Input: u16 little-endian proto length, proto bytes, remaining bytes = text.
#include <cstdint>
#include <string>
#include <vector>

#include "sentencepiece/sentencepiece_processor.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2) return -1;
    size_t plen = data[0] | (data[1] << 8);
    data += 2;
    size -= 2;
    if (plen > size) plen = size;
    const std::string proto(reinterpret_cast<const char *>(data), plen);
    const std::string text(reinterpret_cast<const char *>(data + plen), size - plen);
    sentencepiece::SentencePieceProcessor spm;
    if (!spm.LoadFromSerializedProto(proto).ok()) return 0;
    std::vector<int> ids;
    if (spm.Encode(text, &ids).ok()) {
        std::string out;
        spm.Decode(ids, &out);
    }
    std::vector<std::string> pieces;
    spm.Encode(text, &pieces);
    return 0;
}
