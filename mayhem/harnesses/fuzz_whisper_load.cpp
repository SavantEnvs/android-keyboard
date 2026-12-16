// Fuzz the whisper.cpp model loader on a voice-input model buffer, as JNI
// WhisperGGML.openFromBuffer does with the model file the app downloads / the user selects.
#include <cstdint>
#include <cstring>
#include <vector>

#include "ggml/whisper.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    // Copy into a buffer that is never null (an empty vector's data() is), as a model buffer is.
    std::vector<uint8_t> buf(size + 1);
    if (size) memcpy(buf.data(), data, size);
    whisper_context_params params;
    params.use_gpu = false;
    whisper_context *ctx = whisper_init_from_buffer_with_params(buf.data(), size, params);
    if (ctx) whisper_free(ctx);
    return 0;
}
