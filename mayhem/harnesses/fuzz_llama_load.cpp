// Fuzz the llama.cpp GGUF model loader used for the keyboard's transformer language model
// (LlamaAdapter::createLanguageModel -> llama_load_model_from_file) on a model file the user imports.
// The last input byte's low bit picks vocab-only loading (also a public llama_model_params mode).
#include "fuzz_common.h"

#include "ggml/llama.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
    llama_backend_init(false);
    return 0;
}

// Precondition from the app's contract: model files only reach the native loader through
// ModelPaths.importModel (java/src/org/futo/inputmethod/latin/xlm/ModelPaths.kt), which rejects any
// file whose first 4 bytes are not "GGUF" before the native code runs. Such inputs are rejected (-1).
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 4 || memcmp(data, "GGUF", 4) != 0) return -1;
    std::string path = fuzz_write_temp(data, size, ".gguf");
    if (path.empty()) return 0;
    llama_model_params params = llama_model_default_params();
    params.use_mmap = false;
    params.vocab_only = size > 0 && (data[size - 1] & 1);
    llama_model *model = llama_load_model_from_file(path.c_str(), params);
    if (model) llama_free_model(model);
    unlink(path.c_str());
    return 0;
}
