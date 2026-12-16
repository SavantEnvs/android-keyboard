// Fuzz the GGUF model-metadata reader that runs on every transformer model file the user imports
// (JNI ModelInfoLoader.metadata_open -> loadModelMetadata -> gguf_init_from_file), and, as the
// app does when a model carries an external tokenizer, load the embedded sentencepiece proto.
#include "fuzz_common.h"

#include <vector>

#include "ggml/ModelMeta.h"
#include "sentencepiece/sentencepiece_processor.h"

// Precondition from the app's contract: model files only reach the native loader through
// ModelPaths.importModel (java/src/org/futo/inputmethod/latin/xlm/ModelPaths.kt), which rejects any
// file whose first 4 bytes are not "GGUF" before the native code runs. Such inputs are rejected (-1).
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 4 || memcmp(data, "GGUF", 4) != 0) return -1;
    std::string path = fuzz_write_temp(data, size, ".gguf");
    if (path.empty()) return 0;
    {
        ModelMetadata m = loadModelMetadata(path);
        if (!m.error && m.ext_tokenizer_type == SentencePiece) {
            sentencepiece::SentencePieceProcessor spm;
            if (spm.LoadFromSerializedProto(m.ext_tokenizer_data).ok()) {
                std::vector<int> ids;
                spm.Encode("hello world", &ids);
                std::string out;
                spm.Decode(ids, &out);
            }
        }
    }
    unlink(path.c_str());
    return 0;
}
